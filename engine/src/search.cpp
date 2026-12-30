#include "waterfish/search.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include "waterfish/evaluation.h"
#include "waterfish/movegen.h"

namespace waterfish {

namespace {

constexpr int32_t SCORE_TT_MOVE = 10'000'000;
constexpr int32_t SCORE_GOOD_CAPTURE = 5'000'000;
constexpr int32_t SCORE_PROMO = 4'500'000;
constexpr int32_t SCORE_KILLER_1 = 3'000'000;
constexpr int32_t SCORE_KILLER_2 = 2'900'000;
constexpr int32_t SCORE_COUNTERMOVE = 2'500'000;
constexpr int32_t SCORE_BAD_CAPTURE = -1'000'000;
constexpr int32_t MAX_HISTORY = 1'000'000;

constexpr int MVV_VALUE[PIECE_TYPE_NB + 2] = {100, 320, 330, 500, 900, 20000, 0, 0};

// Precomputed logarithmic LMR reduction table
std::array<std::array<int, MAX_MOVES>, 64> make_lmr_table() {
    std::array<std::array<int, MAX_MOVES>, 64> t{};
    for (int d = 1; d < 64; ++d) {
        for (int m = 1; m < MAX_MOVES; ++m) {
            double r = 0.75 + std::log(static_cast<double>(d)) * std::log(static_cast<double>(m)) / 2.25;
            t[d][m] = std::max(0, static_cast<int>(r));
        }
    }
    return t;
}

const auto LMR_TABLE = make_lmr_table();

inline int64_t elapsed_ms_since(std::chrono::steady_clock::time_point start) {
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count();
}

}  // namespace

SearchWorker::SearchWorker(int thread_id,
                           TranspositionTable& tt,
                           std::atomic<bool>& stop_flag,
                           std::atomic<bool>& ponder_flag,
                           const nnue::Network* nnue_net,
                           const syzygy::Tablebases* tb)
    : thread_id_(thread_id),
      tt_(tt),
      stop_flag_(stop_flag),
      ponder_flag_(ponder_flag),
      nnue_net_(nnue_net),
      tb_(tb),
      acc_stack_(nnue_net) {
    clear_heuristics();
}

void SearchWorker::clear_heuristics() {
    std::memset(killers_, 0, sizeof(killers_));
    std::memset(history_, 0, sizeof(history_));
    std::memset(countermove_, 0, sizeof(countermove_));
}

int64_t SearchWorker::compute_soft_limit_ms(const SearchLimits& limits, Color stm, int overhead_ms) {
    if (limits.infinite) return 0;
    if (limits.movetime_ms > 0) {
        return std::max<int64_t>(1, limits.movetime_ms - overhead_ms);
    }
    int64_t remaining = limits.time_ms[stm];
    if (remaining <= 0) return 0;

    int64_t inc = limits.inc_ms[stm];
    int64_t usable = std::max<int64_t>(1, remaining - overhead_ms);
    int64_t divider = (limits.movestogo > 0) ? (limits.movestogo + 2) : 28;
    int64_t target = usable / divider + (inc * 3) / 4;
    return std::clamp<int64_t>(target, 1, usable);
}

int64_t SearchWorker::compute_hard_limit_ms(const SearchLimits& limits, Color stm, int overhead_ms) {
    if (limits.infinite) return 0;
    if (limits.movetime_ms > 0) {
        return std::max<int64_t>(1, limits.movetime_ms - overhead_ms);
    }
    int64_t remaining = limits.time_ms[stm];
    if (remaining <= 0) return 0;

    int64_t usable = std::max<int64_t>(1, remaining - overhead_ms);
    int64_t soft = compute_soft_limit_ms(limits, stm, overhead_ms);
    return std::clamp<int64_t>(soft * 3, 1, std::max<int64_t>(1, (usable * 4) / 5));
}

bool SearchWorker::should_stop() {
    if (local_stop_) return true;
    if (stop_flag_.load(std::memory_order_relaxed)) {
        local_stop_ = true;
        return true;
    }
    uint64_t n = nodes_.load(std::memory_order_relaxed);
    if (limits_.nodes > 0 && n >= limits_.nodes) {
        local_stop_ = true;
        return true;
    }
    if ((n & 2047ULL) == 0) {
        if (yield_cb_) yield_cb_();
        if (hard_limit_ms_ > 0 && !ponder_flag_.load(std::memory_order_relaxed)) {
            if (elapsed_ms_since(start_time_) >= hard_limit_ms_) {
                local_stop_ = true;
                return true;
            }
        }
    }
    return false;
}

void SearchWorker::update_seldepth(int ply) {
    if (ply > seldepth_) seldepth_ = ply;
}

void SearchWorker::record_pv_move(int ply, Move m) {
    pv_table_[ply][ply] = m;
    for (int next = ply + 1; next < pv_len_[ply + 1]; ++next) {
        pv_table_[ply][next] = pv_table_[ply + 1][next];
    }
    pv_len_[ply] = std::max(ply + 1, pv_len_[ply + 1]);
}

void SearchWorker::record_quiet_cutoff(Color stm, Move m, int ply, Depth depth) {
    if (m.is_capture() || m.is_promotion() || ply >= MAX_PLY) return;
    if (killers_[ply][0] != m) {
        killers_[ply][1] = killers_[ply][0];
        killers_[ply][0] = m;
    }
    int32_t bonus = depth * depth;
    int32_t& h = history_[stm][m.from()][m.to()];
    h += bonus - (h * bonus) / MAX_HISTORY;
}

void SearchWorker::order_moves(const Position& pos, MoveList& moves, Move tt_move,
                               int ply, int32_t scores[MAX_MOVES]) const {
    Color stm = pos.side_to_move();
    Move prev = pos.last_move();
    Move cm = (!prev.is_none()) ? countermove_[prev.from()][prev.to()] : MOVE_NONE;
    Move k1 = (ply < MAX_PLY) ? killers_[ply][0] : MOVE_NONE;
    Move k2 = (ply < MAX_PLY) ? killers_[ply][1] : MOVE_NONE;

    for (int i = 0; i < moves.size(); ++i) {
        Move m = moves[i];
        if (m == tt_move) {
            scores[i] = SCORE_TT_MOVE;
        } else if (m.is_capture()) {
            Piece captured = m.is_en_passant() ? make_piece(~stm, PAWN) : pos.piece_on(m.to());
            Piece attacker = pos.piece_on(m.from());
            int mvv_lva = MVV_VALUE[piece_type(captured)] * 16 - MVV_VALUE[piece_type(attacker)];
            if (m.is_promotion()) {
                mvv_lva += MVV_VALUE[m.promo_type()] * 16;
            }
            if (config_.use_see_pruning && !pos.see_ge(m, 0)) {
                scores[i] = SCORE_BAD_CAPTURE + mvv_lva;
            } else {
                scores[i] = SCORE_GOOD_CAPTURE + mvv_lva;
            }
        } else if (m.is_promotion()) {
            scores[i] = SCORE_PROMO + MVV_VALUE[m.promo_type()];
        } else if (m == k1) {
            scores[i] = SCORE_KILLER_1;
        } else if (m == k2) {
            scores[i] = SCORE_KILLER_2;
        } else if (m == cm) {
            scores[i] = SCORE_COUNTERMOVE;
        } else {
            scores[i] = history_[stm][m.from()][m.to()];
        }
    }
}

Score SearchWorker::quiescence(Position& pos, Score alpha, Score beta, int ply) {
    nodes_.fetch_add(1, std::memory_order_relaxed);
    update_seldepth(ply);
    if (should_stop()) return SCORE_ZERO;

    if (pos.is_draw()) return SCORE_DRAW;
    if (ply >= MAX_PLY - 1) {
        return eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
    }

    bool in_check = pos.in_check();
    Score stand_pat = -SCORE_INFINITE;

    if (!in_check) {
        stand_pat = eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
        if (stand_pat >= beta) return beta;
        if (stand_pat > alpha) alpha = stand_pat;
    }

    MoveList moves;
    movegen::generate_captures_and_promos(pos, moves);

    if (moves.empty()) {
        return in_check ? mated_in(ply) : stand_pat;
    }

    int32_t scores[MAX_MOVES];
    order_moves(pos, moves, MOVE_NONE, ply, scores);

    for (int i = 0; i < moves.size(); ++i) {
        // Selection sort pick next best move
        int best_idx = i;
        for (int j = i + 1; j < moves.size(); ++j) {
            if (scores[j] > scores[best_idx]) best_idx = j;
        }
        std::swap(moves[i], moves[best_idx]);
        std::swap(scores[i], scores[best_idx]);

        Move m = moves[i];

        if (!in_check) {
            // Delta pruning
            if (m.is_capture() && !m.is_promotion()) {
                Piece cap = m.is_en_passant() ? make_piece(~pos.side_to_move(), PAWN)
                                              : pos.piece_on(m.to());
                int delta = MVV_VALUE[piece_type(cap)] + 200;
                if (stand_pat + delta < alpha) continue;
            }
            // SEE pruning for clearly losing captures in quiescence
            if (config_.use_see_pruning && m.is_capture() && !pos.see_ge(m, 0)) {
                continue;
            }
        }

        pos.make_move(m);
        Score score = -quiescence(pos, -beta, -alpha, ply + 1);
        pos.unmake_move(m);

        if (local_stop_) return SCORE_ZERO;
        if (score >= beta) return beta;
        if (score > alpha) alpha = score;
    }

    return alpha;
}

Score SearchWorker::negamax(Position& pos, Score alpha, Score beta, Depth depth,
                            int ply, bool cut_node, Move excluded_move) {
    if (ply < MAX_PLY) pv_len_[ply] = ply;
    update_seldepth(ply);

    bool is_root = (ply == 0);
    bool is_pv = (beta - alpha) > 1;

    if (!is_root) {
        if (should_stop()) return SCORE_ZERO;
        if (pos.is_draw()) return SCORE_DRAW;
        if (ply >= MAX_PLY - 1) {
            return eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
        }

        // Mate distance pruning
        alpha = std::max(alpha, mated_in(ply));
        beta = std::min(beta, mate_in(ply + 1));
        if (alpha >= beta) return alpha;
    }

    bool in_check = pos.in_check();

    // Check extension
    if (config_.use_check_ext && in_check && depth < MAX_PLY - 1) {
        ++depth;
    }

    if (depth <= 0) {
        return quiescence(pos, alpha, beta, ply);
    }

    nodes_.fetch_add(1, std::memory_order_relaxed);

    // Transposition Table probe (skip when testing singular extension exclusion)
    TTProbeResult tt_res;
    Move tt_move = MOVE_NONE;
    if (excluded_move.is_none()) {
        tt_res = tt_.probe(pos.hash_key(), ply);
        if (tt_res.hit) {
            tt_move = tt_res.best_move;
            if (!is_root && !is_pv && tt_res.depth >= depth) {
                if (tt_res.bound == BOUND_EXACT) return tt_res.score;
                if (tt_res.bound == BOUND_LOWER && tt_res.score >= beta) return tt_res.score;
                if (tt_res.bound == BOUND_UPPER && tt_res.score <= alpha) return tt_res.score;
            }
        }
    }

    Score static_eval = SCORE_NONE;
    if (!in_check) {
        static_eval = eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
    }

    // Reverse Futility Pruning (static null move pruning)
    if (config_.use_rfp && !is_root && !is_pv && !in_check && excluded_move.is_none() &&
        depth <= 6 && !is_mate_score(beta)) {
        Score margin = 80 * depth;
        if (static_eval - margin >= beta) {
            return static_eval;
        }
    }

    // Null Move Pruning (with zugzwang protection)
    if (config_.use_nmp && !is_root && !is_pv && !in_check && excluded_move.is_none() &&
        depth >= 3 && !is_mate_score(beta) &&
        pos.has_non_pawn_material(pos.side_to_move()) &&
        static_eval >= beta) {
        Depth r = 2 + depth / 4 + std::min(3, (static_eval - beta) / 200);
        pos.make_null_move();
        Score null_score = -negamax(pos, -beta, -beta + 1, depth - 1 - r, ply + 1, !cut_node, MOVE_NONE);
        pos.unmake_null_move();
        if (local_stop_) return SCORE_ZERO;
        if (null_score >= beta && !is_mate_score(null_score)) {
            return beta;
        }
    }

    MoveList moves;
    movegen::generate_legal(pos, moves);

    if (moves.empty()) {
        if (!excluded_move.is_none()) return alpha;
        return in_check ? mated_in(ply) : SCORE_DRAW;
    }

    int32_t scores[MAX_MOVES];
    order_moves(pos, moves, tt_move, ply, scores);

    Score orig_alpha = alpha;
    Score best_score = -SCORE_INFINITE;
    Move best_move = MOVE_NONE;
    int searched_count = 0;

    bool can_futility_prune = config_.use_fp && !is_root && !is_pv && !in_check &&
                              excluded_move.is_none() && depth <= 3 &&
                              !is_mate_score(alpha) && !is_mate_score(beta);
    Score futility_margin = 120 * depth + 80;

    for (int i = 0; i < moves.size(); ++i) {
        int best_idx = i;
        for (int j = i + 1; j < moves.size(); ++j) {
            if (scores[j] > scores[best_idx]) best_idx = j;
        }
        std::swap(moves[i], moves[best_idx]);
        std::swap(scores[i], scores[best_idx]);

        Move m = moves[i];
        if (m == excluded_move) continue;

        bool is_quiet = !m.is_capture() && !m.is_promotion();

        // Futility pruning for quiet moves at low depth
        if (can_futility_prune && is_quiet && searched_count > 0 &&
            static_eval + futility_margin <= alpha) {
            continue;
        }

        // Extension calculation (singular extension on TT move when justified)
        Depth extension = 0;
        if (config_.use_singular_ext && !is_root && excluded_move.is_none() &&
            depth >= 8 && m == tt_move &&
            (tt_res.bound & BOUND_LOWER) &&
            tt_res.depth >= depth - 3 &&
            !is_mate_score(tt_res.score)) {
            Score singular_beta = tt_res.score - 2 * depth;
            Depth singular_depth = (depth - 1) / 2;
            Score s_score = negamax(pos, singular_beta - 1, singular_beta, singular_depth,
                                    ply, cut_node, m);
            if (local_stop_) return SCORE_ZERO;
            if (s_score < singular_beta) {
                extension = 1;
            }
        }

        pos.make_move(m);
        bool gives_check = pos.in_check();
        Depth new_depth = depth - 1 + extension;

        Score score;
        if (searched_count == 0 || !config_.use_pvs) {
            score = -negamax(pos, -beta, -alpha, new_depth, ply + 1, false, MOVE_NONE);
        } else {
            // Late Move Reductions (LMR)
            Depth reduction = 0;
            if (config_.use_lmr && depth >= 3 && searched_count >= 3 &&
                is_quiet && !in_check && !gives_check) {
                reduction = LMR_TABLE[std::min(depth, 63)][std::min(searched_count, MAX_MOVES - 1)];
                if (is_pv) --reduction;
                if (cut_node) ++reduction;
                if (m == killers_[ply][0] || m == killers_[ply][1]) --reduction;
                reduction = std::clamp(reduction, 0, std::max(0, new_depth - 1));
            }

            // Null-window scout search
            score = -negamax(pos, -alpha - 1, -alpha, new_depth - reduction, ply + 1, true, MOVE_NONE);

            // Re-search at full depth if reduced search beat alpha
            if (score > alpha && reduction > 0 && !local_stop_) {
                score = -negamax(pos, -alpha - 1, -alpha, new_depth, ply + 1, !cut_node, MOVE_NONE);
            }
            // Re-search with full window on PV node fail-high
            if (score > alpha && score < beta && !local_stop_) {
                score = -negamax(pos, -beta, -alpha, new_depth, ply + 1, false, MOVE_NONE);
            }
        }

        pos.unmake_move(m);
        ++searched_count;

        if (local_stop_) return SCORE_ZERO;

        if (score > best_score) {
            best_score = score;
            best_move = m;
        }
        if (score > alpha) {
            alpha = score;
            record_pv_move(ply, m);
            if (alpha >= beta) {
                if (is_quiet) {
                    record_quiet_cutoff(pos.side_to_move(), m, ply, depth);
                    Move prev = pos.last_move();
                    if (!prev.is_none()) {
                        countermove_[prev.from()][prev.to()] = m;
                    }
                }
                break;
            }
        }
    }

    if (excluded_move.is_none() && !local_stop_) {
        Bound b = BOUND_EXACT;
        if (best_score <= orig_alpha) b = BOUND_UPPER;
        else if (best_score >= beta) b = BOUND_LOWER;
        tt_.store(pos.hash_key(), best_move, best_score, depth, b, ply);
    }

    return best_score;
}

SearchResult SearchWorker::search(const Position& root_pos,
                                  const SearchLimits& limits,
                                  const SearchConfig& config,
                                  InfoCallback info_cb,
                                  YieldCallback yield_cb) {
    config_ = config;
    limits_ = limits;
    yield_cb_ = std::move(yield_cb);
    nodes_.store(0, std::memory_order_relaxed);
    seldepth_ = 0;
    local_stop_ = false;
    start_time_ = std::chrono::steady_clock::now();

    soft_limit_ms_ = compute_soft_limit_ms(limits, root_pos.side_to_move(), config.move_overhead_ms);
    hard_limit_ms_ = compute_hard_limit_ms(limits, root_pos.side_to_move(), config.move_overhead_ms);

    Position pos = root_pos;
    if (config_.use_nnue && nnue_net_ && nnue_net_->is_loaded()) {
        acc_stack_.set_network(nnue_net_);
        acc_stack_.sync(pos);
        pos.set_observer(&acc_stack_);
    } else {
        pos.set_observer(nullptr);
    }

    MoveList root_legal;
    movegen::generate_legal(pos, root_legal);

    SearchResult result;
    if (root_legal.empty()) {
        result.elapsed_ms = elapsed_ms_since(start_time_);
        result.score = pos.in_check() ? mated_in(0) : SCORE_DRAW;
        return result;
    }

    // Filter root moves if searchmoves specified
    MoveList root_candidates;
    if (!limits_.search_moves.empty()) {
        for (Move m : limits_.search_moves) {
            if (root_legal.contains(m)) root_candidates.push_back(m);
        }
    }
    if (root_candidates.empty()) root_candidates = root_legal;

    // Guaranteed legal fallback immediately
    result.best_move = root_candidates[0];

    int max_depth = (limits_.depth > 0) ? std::min(limits_.depth, MAX_PLY - 2) : (MAX_PLY - 2);
    int multipv_count = std::clamp(config_.multipv, 1, root_candidates.size());

    // Gentle diversity for Lazy SMP helper threads
    int start_depth = 1;
    if (thread_id_ > 0 && max_depth > 2) {
        start_depth = 1 + (thread_id_ % 2);
    }

    Score prev_score = SCORE_ZERO;

    for (Depth depth = start_depth; depth <= max_depth; ++depth) {
        std::vector<PVLine> iter_pvs;
        std::vector<Move> excluded_roots;
        bool depth_completed = true;

        for (int pv_idx = 1; pv_idx <= multipv_count; ++pv_idx) {
            pv_len_[0] = 0;

            Score score = SCORE_ZERO;
            if (multipv_count == 1 && limits_.search_moves.empty()) {
                // Single PV: use aspiration windows around previous iteration score
                Score delta = 40;
                Score alpha = -SCORE_INFINITE;
                Score beta = SCORE_INFINITE;
                if (config_.use_aspiration && depth >= 4 && !is_mate_score(prev_score)) {
                    alpha = std::max(-SCORE_INFINITE, prev_score - delta);
                    beta = std::min(SCORE_INFINITE, prev_score + delta);
                }

                while (true) {
                    score = negamax(pos, alpha, beta, depth, 0, false, MOVE_NONE);
                    if (local_stop_) break;
                    if (score <= alpha) {
                        alpha = std::max(-SCORE_INFINITE, alpha - delta);
                        delta *= 2;
                    } else if (score >= beta) {
                        beta = std::min(SCORE_INFINITE, beta + delta);
                        delta *= 2;
                    } else {
                        break;
                    }
                    if (delta > 1000) {
                        alpha = -SCORE_INFINITE;
                        beta = SCORE_INFINITE;
                    }
                }
            } else {
                // MultiPV or restricted searchmoves: search remaining candidates directly
                Score alpha = -SCORE_INFINITE;
                Score beta = SCORE_INFINITE;
                Move pv_best = MOVE_NONE;
                Score pv_best_score = -SCORE_INFINITE;
                std::vector<Move> best_pv_line;

                for (Move m : root_candidates) {
                    if (std::find(excluded_roots.begin(), excluded_roots.end(), m) != excluded_roots.end()) {
                        continue;
                    }
                    pv_len_[1] = 1;
                    pos.make_move(m);
                    Score s = -negamax(pos, -beta, -alpha, depth - 1, 1, false, MOVE_NONE);
                    pos.unmake_move(m);
                    if (local_stop_) break;
                    if (s > pv_best_score) {
                        pv_best_score = s;
                        pv_best = m;
                        best_pv_line.clear();
                        best_pv_line.push_back(m);
                        for (int k = 1; k < pv_len_[1]; ++k) {
                            best_pv_line.push_back(pv_table_[1][k]);
                        }
                    }
                    if (s > alpha) alpha = s;
                }

                if (!local_stop_ && !pv_best.is_none()) {
                    score = pv_best_score;
                    pv_len_[0] = static_cast<int>(best_pv_line.size());
                    for (size_t k = 0; k < best_pv_line.size(); ++k) {
                        pv_table_[0][k] = best_pv_line[k];
                    }
                }
            }

            if (local_stop_) {
                depth_completed = false;
                break;
            }

            PVLine line;
            line.multipv_index = pv_idx;
            line.depth = depth;
            line.seldepth = seldepth_;
            line.score = score;
            for (int k = 0; k < pv_len_[0]; ++k) {
                if (!pv_table_[0][k].is_none()) line.pv.push_back(pv_table_[0][k]);
            }

            if (!line.pv.empty()) {
                excluded_roots.push_back(line.pv[0]);
            }
            iter_pvs.push_back(line);
        }

        if (!depth_completed) break;

        if (!iter_pvs.empty()) {
            prev_score = iter_pvs[0].score;
            result.pvs = iter_pvs;
            result.depth = depth;
            result.seldepth = seldepth_;
            result.score = iter_pvs[0].score;
            if (!iter_pvs[0].pv.empty()) {
                result.best_move = iter_pvs[0].pv[0];
                result.ponder_move = (iter_pvs[0].pv.size() >= 2) ? iter_pvs[0].pv[1] : MOVE_NONE;
            }

            if (info_cb && thread_id_ == 0) {
                int64_t t_ms = std::max<int64_t>(0, elapsed_ms_since(start_time_));
                uint64_t n = nodes_.load(std::memory_order_relaxed);
                uint64_t nps = (t_ms > 0) ? (n * 1000ULL) / static_cast<uint64_t>(t_ms) : n;
                int hf = tt_.hashfull();
                for (const auto& pv : iter_pvs) {
                    SearchInfo info;
                    info.depth = pv.depth;
                    info.seldepth = pv.seldepth;
                    info.multipv = pv.multipv_index;
                    info.score = pv.score;
                    info.bound = BOUND_EXACT;
                    info.nodes = n;
                    info.nps = nps;
                    info.hashfull = hf;
                    info.time_ms = t_ms;
                    info.pv = pv.pv;
                    info_cb(info);
                }
            }
        }

        // Stop early on soft time limit (unless pondering or infinite)
        if (soft_limit_ms_ > 0 && !ponder_flag_.load(std::memory_order_relaxed)) {
            if (elapsed_ms_since(start_time_) >= soft_limit_ms_) {
                break;
            }
        }
    }

    pos.set_observer(nullptr);
    result.nodes = nodes_.load(std::memory_order_relaxed);
    result.elapsed_ms = elapsed_ms_since(start_time_);
    return result;
}

}  // namespace waterfish
