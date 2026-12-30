#include "waterfish/search.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include "waterfish/evaluation.h"
#include "waterfish/movegen.h"

namespace waterfish {

namespace {

constexpr int32_t SCORE_TT_MOVE = 20'000'000;
constexpr int32_t SCORE_GOOD_CAPTURE = 10'000'000;
constexpr int32_t SCORE_PROMO = 9'000'000;
constexpr int32_t SCORE_KILLER_1 = 7'000'000;
constexpr int32_t SCORE_KILLER_2 = 6'900'000;
constexpr int32_t SCORE_COUNTERMOVE = 6'500'000;
constexpr int32_t SCORE_BAD_CAPTURE = -2'000'000;

constexpr int32_t MAX_HISTORY = 16384;
constexpr int32_t MAX_CAP_HISTORY = 16384;
constexpr int32_t MAX_CONT_HISTORY = 16384;
constexpr int32_t CORR_UNIT = 256;
constexpr int32_t CORR_MAX = 1024 * CORR_UNIT / 4; // +/- 256 cp max correction

constexpr int MVV_VALUE[PIECE_TYPE_NB + 2] = {100, 320, 330, 500, 900, 20000, 0, 0};

// Precomputed logarithmic LMR reduction table (scaled in plies)
std::array<std::array<int, MAX_MOVES>, 64> make_lmr_table() {
    std::array<std::array<int, MAX_MOVES>, 64> t{};
    for (int d = 1; d < 64; ++d) {
        for (int m = 1; m < MAX_MOVES; ++m) {
            double r = 0.77 + std::log(static_cast<double>(d)) * std::log(static_cast<double>(m)) / 2.36;
            t[d][m] = std::max(0, static_cast<int>(r));
        }
    }
    return t;
}

const auto LMR_TABLE = make_lmr_table();

// Late Move Pruning thresholds by depth [improving][depth]
constexpr int LMP_TABLE[2][6] = {
    {0, 4, 7, 11, 17, 25}, // not improving
    {0, 6, 11, 17, 26, 38} // improving
};

inline int64_t elapsed_ms_since(std::chrono::steady_clock::time_point start) {
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count();
}

inline int32_t gravity_update(int32_t& entry, int32_t bonus, int32_t max_val) {
    int32_t clamped = std::clamp(bonus, -max_val, max_val);
    entry += clamped - (entry * std::abs(clamped)) / max_val;
    return entry;
}

inline int16_t gravity_update_i16(int16_t& entry, int32_t bonus, int32_t max_val) {
    int32_t clamped = std::clamp(bonus, -max_val, max_val);
    int32_t v = static_cast<int32_t>(entry);
    v += clamped - (v * std::abs(clamped)) / max_val;
    entry = static_cast<int16_t>(std::clamp(v, -max_val, max_val));
    return entry;
}

inline int32_t history_bonus(Depth depth) {
    return std::min(1600, 16 * depth * depth + 64 * depth);
}

inline Piece captured_piece_of(const Position& pos, Move m) {
    if (m.is_en_passant()) return make_piece(~pos.side_to_move(), PAWN);
    return pos.piece_on(m.to());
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
      acc_stack_(nnue_net),
      cont_history_(static_cast<size_t>(PIECE_NB) * SQUARE_NB * PIECE_NB * SQUARE_NB, 0) {
    clear_heuristics();
}

void SearchWorker::clear_heuristics() {
    std::memset(killers_, 0, sizeof(killers_));
    std::memset(history_, 0, sizeof(history_));
    std::memset(countermove_, 0, sizeof(countermove_));
    std::memset(cap_history_, 0, sizeof(cap_history_));
    std::memset(pawn_corr_, 0, sizeof(pawn_corr_));
    std::fill(cont_history_.begin(), cont_history_.end(), static_cast<int16_t>(0));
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
    int64_t divider = (limits.movestogo > 0) ? (limits.movestogo + 2) : 26;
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

void SearchWorker::maybe_emit_live_info(Depth depth) {
    if (!info_cb_ || thread_id_ != 0) return;
    int64_t now_ms = elapsed_ms_since(start_time_);
    if (now_ms - last_info_emit_ms_ < 250) return;
    last_info_emit_ms_ = now_ms;

    SearchInfo info;
    info.depth = depth;
    info.seldepth = seldepth_;
    info.multipv = 1;
    info.score = current_root_score_;
    info.bound = BOUND_EXACT;
    info.nodes = nodes_local_;
    info.nps = (now_ms > 0) ? (nodes_local_ * 1000ULL) / static_cast<uint64_t>(now_ms) : nodes_local_;
    info.hashfull = tt_.hashfull();
    info.time_ms = now_ms;
    info.pv = last_completed_pv_;
    info.currmove = current_root_move_;
    info.currmovenumber = current_root_move_num_;
    info_cb_(info);
}

bool SearchWorker::should_stop() {
    if (local_stop_) return true;
    if ((nodes_local_ & 2047ULL) == 0) {
        atomic_nodes_.store(nodes_local_, std::memory_order_relaxed);
        if (stop_flag_.load(std::memory_order_relaxed)) {
            local_stop_ = true;
            return true;
        }
        if (limits_.nodes > 0 && nodes_local_ >= limits_.nodes) {
            local_stop_ = true;
            return true;
        }
        if (yield_cb_) yield_cb_();
        if (hard_limit_ms_ > 0 && !ponder_flag_.load(std::memory_order_relaxed)) {
            if (elapsed_ms_since(start_time_) >= hard_limit_ms_) {
                local_stop_ = true;
                return true;
            }
        }
        maybe_emit_live_info(current_root_depth_);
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

Score SearchWorker::adjust_eval_with_corr(const Position& pos, Score raw_eval) const {
    if (!config_.use_corr_hist || is_mate_score(raw_eval)) return raw_eval;
    Color stm = pos.side_to_move();
    int32_t corr = pawn_corr_[stm][pos.pawn_key() & CORR_MASK] / CORR_UNIT;
    return std::clamp<Score>(raw_eval + corr, -SCORE_MATE_IN_MAX + 1, SCORE_MATE_IN_MAX - 1);
}

void SearchWorker::update_corr_history(const Position& pos, Score raw_eval,
                                       Score search_score, Depth depth) {
    if (!config_.use_corr_hist || depth < 2 ||
        is_mate_score(raw_eval) || is_mate_score(search_score)) {
        return;
    }
    Color stm = pos.side_to_move();
    int32_t& entry = pawn_corr_[stm][pos.pawn_key() & CORR_MASK];
    int32_t diff = static_cast<int32_t>(search_score - raw_eval) * CORR_UNIT;
    int32_t weight = std::min<int32_t>(depth * depth + 1, 16);
    int32_t next = (entry * (128 - weight) + diff * weight) / 128;
    entry = std::clamp(next, -CORR_MAX, CORR_MAX);
}

Score SearchWorker::evaluate_position(const Position& pos, Score tt_static_eval) {
    Score raw = (tt_static_eval != SCORE_NONE)
                    ? tt_static_eval
                    : eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
    return adjust_eval_with_corr(pos, raw);
}

int32_t SearchWorker::quiet_history_score(const Position& pos, Move m, int ply) const {
    Color stm = pos.side_to_move();
    Piece moving = pos.piece_on(m.from());
    int32_t s = history_[stm][m.from()][m.to()];
    const StackEntry* ss = &stack_[ply + 4];
    if (ss[-1].moved_piece != NO_PIECE && !ss[-1].move.is_none()) {
        s += cont_hist_get(ss[-1].moved_piece, ss[-1].move.to(), moving, m.to());
    }
    if (ss[-2].moved_piece != NO_PIECE && !ss[-2].move.is_none()) {
        s += cont_hist_get(ss[-2].moved_piece, ss[-2].move.to(), moving, m.to());
    }
    return s;
}

void SearchWorker::update_quiet_history(Color stm, const Position& pos, Move best,
                                        const Move* quiets, int quiet_count,
                                        int ply, Depth depth) {
    if (ply < MAX_PLY) {
        if (killers_[ply][0] != best) {
            killers_[ply][1] = killers_[ply][0];
            killers_[ply][0] = best;
        }
    }

    const StackEntry* ss = &stack_[ply + 4];
    Piece prev1_p = ss[-1].moved_piece;
    Square prev1_to = ss[-1].move.is_none() ? SQ_NONE : ss[-1].move.to();
    Piece prev2_p = ss[-2].moved_piece;
    Square prev2_to = ss[-2].move.is_none() ? SQ_NONE : ss[-2].move.to();

    if (prev1_p != NO_PIECE && prev1_to != SQ_NONE) {
        countermove_[prev1_p][prev1_to] = best;
    }

    int32_t bonus = history_bonus(depth);
    Piece best_p = pos.piece_on(best.from());

    gravity_update(history_[stm][best.from()][best.to()], bonus, MAX_HISTORY);
    if (prev1_p != NO_PIECE && best_p != NO_PIECE) {
        gravity_update_i16(cont_hist_ref(prev1_p, prev1_to, best_p, best.to()), bonus, MAX_CONT_HISTORY);
    }
    if (prev2_p != NO_PIECE && best_p != NO_PIECE) {
        gravity_update_i16(cont_hist_ref(prev2_p, prev2_to, best_p, best.to()), bonus, MAX_CONT_HISTORY);
    }

    // Apply malus penalty to quiet moves that failed low before the cutoff
    for (int i = 0; i < quiet_count; ++i) {
        Move q = quiets[i];
        if (q == best) continue;
        Piece qp = pos.piece_on(q.from());
        gravity_update(history_[stm][q.from()][q.to()], -bonus, MAX_HISTORY);
        if (prev1_p != NO_PIECE && qp != NO_PIECE) {
            gravity_update_i16(cont_hist_ref(prev1_p, prev1_to, qp, q.to()), -bonus, MAX_CONT_HISTORY);
        }
        if (prev2_p != NO_PIECE && qp != NO_PIECE) {
            gravity_update_i16(cont_hist_ref(prev2_p, prev2_to, qp, q.to()), -bonus, MAX_CONT_HISTORY);
        }
    }
}

void SearchWorker::update_capture_history(const Position& pos, Move best,
                                          const Move* caps, int cap_count,
                                          Depth depth) {
    int32_t bonus = history_bonus(depth);
    auto update_one = [&](Move m, int32_t b) {
        Piece moving = pos.piece_on(m.from());
        Piece cap = captured_piece_of(pos, m);
        PieceType cap_pt = (cap == NO_PIECE) ? PAWN : piece_type(cap);
        if (moving != NO_PIECE && cap_pt < PIECE_TYPE_NB) {
            gravity_update(cap_history_[moving][m.to()][cap_pt], b, MAX_CAP_HISTORY);
        }
    };
    update_one(best, bonus);
    for (int i = 0; i < cap_count; ++i) {
        if (caps[i] != best) update_one(caps[i], -bonus);
    }
}

void SearchWorker::order_moves(const Position& pos, MoveList& moves, Move tt_move,
                               int ply, int32_t scores[MAX_MOVES],
                               bool see_ok[MAX_MOVES], bool compute_see) const {
    const StackEntry* ss = &stack_[ply + 4];
    Move cm = (ss[-1].moved_piece != NO_PIECE && !ss[-1].move.is_none())
                  ? countermove_[ss[-1].moved_piece][ss[-1].move.to()]
                  : MOVE_NONE;
    Move k1 = (ply < MAX_PLY) ? killers_[ply][0] : MOVE_NONE;
    Move k2 = (ply < MAX_PLY) ? killers_[ply][1] : MOVE_NONE;

    for (int i = 0; i < moves.size(); ++i) {
        Move m = moves[i];
        see_ok[i] = true;
        if (m == tt_move) {
            scores[i] = SCORE_TT_MOVE;
        } else if (m.is_capture()) {
            Piece captured = captured_piece_of(pos, m);
            Piece attacker = pos.piece_on(m.from());
            PieceType cap_pt = (captured == NO_PIECE) ? PAWN : piece_type(captured);
            int mvv_lva = MVV_VALUE[cap_pt] * 16 - MVV_VALUE[piece_type(attacker)];
            if (m.is_promotion()) {
                mvv_lva += MVV_VALUE[m.promo_type()] * 16;
            }
            int32_t ch = (attacker != NO_PIECE) ? cap_history_[attacker][m.to()][cap_pt] : 0;
            bool ok = (!compute_see || !config_.use_see_pruning) ? true : pos.see_ge(m, 0);
            see_ok[i] = ok;
            if (!ok) {
                scores[i] = SCORE_BAD_CAPTURE + mvv_lva + ch / 4;
            } else {
                scores[i] = SCORE_GOOD_CAPTURE + mvv_lva * 4 + ch;
            }
        } else if (m.is_promotion()) {
            scores[i] = SCORE_PROMO + MVV_VALUE[m.promo_type()] * 4;
        } else if (m == k1) {
            scores[i] = SCORE_KILLER_1;
        } else if (m == k2) {
            scores[i] = SCORE_KILLER_2;
        } else if (m == cm) {
            scores[i] = SCORE_COUNTERMOVE;
        } else {
            scores[i] = quiet_history_score(pos, m, ply);
        }
    }
}

Score SearchWorker::quiescence(Position& pos, Score alpha, Score beta, int ply, bool is_pv) {
    ++nodes_local_;
    update_seldepth(ply);
    if (should_stop()) return SCORE_ZERO;

    if (pos.is_draw()) return SCORE_DRAW;
    if (ply >= MAX_PLY - 1) {
        return eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
    }

    Score orig_alpha = alpha;
    bool in_check = pos.in_check();
    Key key = pos.hash_key();

    // TT probe inside quiescence
    TTProbeResult tt_res = tt_.probe(key, ply);
    Move tt_move = tt_res.hit ? tt_res.best_move : MOVE_NONE;
    if (tt_res.hit && !is_pv && pos.halfmove_clock() < 90) {
        if (tt_res.bound == BOUND_EXACT) return tt_res.score;
        if (tt_res.bound == BOUND_LOWER && tt_res.score >= beta) return tt_res.score;
        if (tt_res.bound == BOUND_UPPER && tt_res.score <= alpha) return tt_res.score;
    }

    Score raw_eval = SCORE_NONE;
    Score stand_pat = -SCORE_INFINITE;

    if (!in_check) {
        raw_eval = (tt_res.hit && tt_res.static_eval != SCORE_NONE)
                       ? tt_res.static_eval
                       : eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
        stand_pat = adjust_eval_with_corr(pos, raw_eval);
        if (tt_res.hit && !is_mate_score(tt_res.score)) {
            if ((tt_res.bound == BOUND_LOWER && tt_res.score > stand_pat) ||
                (tt_res.bound == BOUND_UPPER && tt_res.score < stand_pat) ||
                (tt_res.bound == BOUND_EXACT)) {
                stand_pat = tt_res.score;
            }
        }
        if (stand_pat >= beta) return beta;
        if (stand_pat > alpha) alpha = stand_pat;
    }

    MoveList moves;
    movegen::generate_captures_and_promos(pos, moves);

    if (moves.empty()) {
        return in_check ? mated_in(ply) : stand_pat;
    }

    int32_t scores[MAX_MOVES];
    bool see_ok[MAX_MOVES];
    order_moves(pos, moves, tt_move, ply, scores, see_ok, !in_check);

    bool has_non_pawn = pos.has_non_pawn_material(pos.side_to_move());
    Score best_score = in_check ? -SCORE_INFINITE : stand_pat;
    Move best_move = MOVE_NONE;
    StackEntry* ss = &stack_[ply + 4];

    for (int i = 0; i < moves.size(); ++i) {
        int best_idx = i;
        for (int j = i + 1; j < moves.size(); ++j) {
            if (scores[j] > scores[best_idx]) best_idx = j;
        }
        std::swap(moves[i], moves[best_idx]);
        std::swap(scores[i], scores[best_idx]);
        std::swap(see_ok[i], see_ok[best_idx]);

        Move m = moves[i];

        if (!in_check) {
            // Skip losing captures (already evaluated in order_moves — no duplicate SEE!)
            if (config_.use_see_pruning && m.is_capture() && !m.is_promotion() && !see_ok[i]) {
                continue;
            }
            // Delta pruning (disabled in pure pawn endgames to protect promotion races)
            if (has_non_pawn && m.is_capture() && !m.is_promotion()) {
                Piece cap = captured_piece_of(pos, m);
                int delta = MVV_VALUE[piece_type(cap)] + 180;
                if (stand_pat + delta < alpha) continue;
            }
        }

        ss->move = m;
        ss->moved_piece = pos.piece_on(m.from());

        pos.make_move(m);
        tt_.prefetch(pos.hash_key());
        Score score = -quiescence(pos, -beta, -alpha, ply + 1, is_pv);
        pos.unmake_move(m);

        if (local_stop_) return SCORE_ZERO;
        if (score > best_score) {
            best_score = score;
            best_move = m;
            if (score > alpha) {
                alpha = score;
                if (score >= beta) break;
            }
        }
    }

    if (!local_stop_) {
        Bound b = (best_score >= beta) ? BOUND_LOWER
                  : (best_score <= orig_alpha) ? BOUND_UPPER
                                               : BOUND_EXACT;
        tt_.store(key, best_move, best_score, 0, b, ply, raw_eval, is_pv || (tt_res.hit && tt_res.tt_pv));
    }

    return best_score;
}

Score SearchWorker::negamax(Position& pos, Score alpha, Score beta, Depth depth,
                            int ply, bool cut_node, Move excluded_move) {
    if (ply < MAX_PLY) pv_len_[ply] = ply;
    update_seldepth(ply);

    bool is_root = (ply == 0);
    bool is_pv = (beta - alpha) > 1;
    bool in_check = pos.in_check();
    StackEntry* ss = &stack_[ply + 4];
    ss->excluded_move = excluded_move;
    ss->move_count = 0;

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

    // Check extension (avoid runaway check chains)
    if (config_.use_check_ext && in_check && depth < MAX_PLY - 2) {
        ++depth;
    }

    if (depth <= 0) {
        return quiescence(pos, alpha, beta, ply, is_pv);
    }

    ++nodes_local_;

    // Transposition Table probe (skip when verifying singular extension exclusion)
    Key key = pos.hash_key();
    TTProbeResult tt_res;
    Move tt_move = MOVE_NONE;
    bool tt_hit = false;
    bool tt_pv = is_pv;

    if (excluded_move.is_none()) {
        tt_res = tt_.probe(key, ply);
        tt_hit = tt_res.hit;
        if (tt_hit) {
            tt_move = tt_res.best_move;
            tt_pv = tt_pv || tt_res.tt_pv;
            if (!is_root && !is_pv && tt_res.depth >= depth && pos.halfmove_clock() < 90) {
                if (tt_res.bound == BOUND_EXACT) return tt_res.score;
                if (tt_res.bound == BOUND_LOWER && tt_res.score >= beta) return tt_res.score;
                if (tt_res.bound == BOUND_UPPER && tt_res.score <= alpha) return tt_res.score;
            }
        }
    }
    ss->tt_pv = tt_pv;

    // Static evaluation (reusing cached TT eval when available)
    Score raw_eval = SCORE_NONE;
    Score static_eval = SCORE_NONE;
    bool improving = false;

    if (!in_check) {
        raw_eval = (tt_hit && tt_res.static_eval != SCORE_NONE)
                       ? tt_res.static_eval
                       : eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
        static_eval = adjust_eval_with_corr(pos, raw_eval);
        ss->static_eval = static_eval;

        // Refine static eval using TT score bound
        if (tt_hit && !is_mate_score(tt_res.score) && !is_mate_score(static_eval)) {
            if ((tt_res.bound == BOUND_LOWER && tt_res.score > static_eval) ||
                (tt_res.bound == BOUND_UPPER && tt_res.score < static_eval) ||
                (tt_res.bound == BOUND_EXACT)) {
                static_eval = tt_res.score;
            }
        }

        if (ply >= 2 && ss[-2].static_eval != SCORE_NONE) {
            improving = ss->static_eval > ss[-2].static_eval;
        } else if (ply >= 4 && ss[-4].static_eval != SCORE_NONE) {
            improving = ss->static_eval > ss[-4].static_eval;
        } else {
            improving = true;
        }
    } else {
        ss->static_eval = SCORE_NONE;
    }

    // Internal Iterative Reduction (IIR): reduce depth when no TT move is available
    if (config_.use_iir && !is_root && !in_check && excluded_move.is_none() &&
        depth >= 4 && tt_move.is_none()) {
        --depth;
    }

    // Razoring: drop into quiescence if static eval is far below alpha at low depth
    if (config_.use_razoring && !is_root && !is_pv && !in_check && excluded_move.is_none() &&
        depth <= 2 && !is_mate_score(alpha)) {
        Score margin = 220 + 180 * depth;
        if (static_eval + margin < alpha) {
            Score q_score = quiescence(pos, alpha, beta, ply, false);
            if (local_stop_) return SCORE_ZERO;
            if (q_score <= alpha) return q_score;
        }
    }

    // Reverse Futility Pruning (static null move pruning)
    if (config_.use_rfp && !is_root && !is_pv && !in_check && excluded_move.is_none() &&
        depth <= 7 && !is_mate_score(beta)) {
        Score margin = 75 * (depth - (improving ? 1 : 0)) + (improving ? 20 : 60);
        if (static_eval - margin >= beta) {
            return static_eval;
        }
    }

    // Null Move Pruning (with zugzwang protection + high-depth verification)
    if (config_.use_nmp && !is_root && !is_pv && !in_check && excluded_move.is_none() &&
        !nmp_verify_ && depth >= 3 && !is_mate_score(beta) &&
        pos.has_non_pawn_material(pos.side_to_move()) &&
        static_eval >= beta) {
        Depth r = 3 + depth / 4 + std::min(3, (static_eval - beta) / 200);
        ss->move = MOVE_NONE;
        ss->moved_piece = NO_PIECE;
        pos.make_null_move();
        tt_.prefetch(pos.hash_key());
        Score null_score = -negamax(pos, -beta, -beta + 1, depth - r, ply + 1, !cut_node, MOVE_NONE);
        pos.unmake_null_move();
        if (local_stop_) return SCORE_ZERO;

        if (null_score >= beta) {
            if (is_mate_score(null_score)) null_score = beta;
            if (depth < 12) {
                return null_score;
            }
            // Verification search at high depth guards against zugzwang blunders
            nmp_verify_ = true;
            Score v_score = negamax(pos, beta - 1, beta, depth - r, ply, false, MOVE_NONE);
            nmp_verify_ = false;
            if (local_stop_) return SCORE_ZERO;
            if (v_score >= beta) return null_score;
        }
    }

    // ProbCut: if a good capture beats beta + margin at reduced depth, prune
    if (config_.use_probcut && !is_root && !is_pv && !in_check && excluded_move.is_none() &&
        depth >= 5 && !is_mate_score(beta)) {
        Score pb_beta = beta + 200;
        Depth pb_depth = depth - 4;
        if (!(tt_hit && tt_res.depth >= pb_depth && tt_res.score < pb_beta && !is_mate_score(tt_res.score))) {
            MoveList caps;
            movegen::generate_captures_and_promos(pos, caps);
            int32_t cscores[MAX_MOVES];
            bool csee[MAX_MOVES];
            order_moves(pos, caps, tt_move, ply, cscores, csee, false);
            int threshold = pb_beta - static_eval;
            for (int i = 0; i < caps.size(); ++i) {
                int best_idx = i;
                for (int j = i + 1; j < caps.size(); ++j) {
                    if (cscores[j] > cscores[best_idx]) best_idx = j;
                }
                std::swap(caps[i], caps[best_idx]);
                std::swap(cscores[i], cscores[best_idx]);
                Move m = caps[i];
                if (!pos.see_ge(m, std::max(0, threshold))) continue;

                ss->move = m;
                ss->moved_piece = pos.piece_on(m.from());
                pos.make_move(m);
                Score s = -quiescence(pos, -pb_beta, -pb_beta + 1, ply + 1, false);
                if (s >= pb_beta && !local_stop_) {
                    s = -negamax(pos, -pb_beta, -pb_beta + 1, pb_depth, ply + 1, !cut_node, MOVE_NONE);
                }
                pos.unmake_move(m);
                if (local_stop_) return SCORE_ZERO;
                if (s >= pb_beta) {
                    tt_.store(key, m, s, pb_depth + 1, BOUND_LOWER, ply, raw_eval, tt_pv);
                    return s;
                }
            }
        }
    }

    MoveList moves;
    movegen::generate_legal(pos, moves);

    if (moves.empty()) {
        if (!excluded_move.is_none()) return alpha;
        return in_check ? mated_in(ply) : SCORE_DRAW;
    }

    bool tt_move_is_capture = !tt_move.is_none() && (tt_move.is_capture() || tt_move.is_promotion());
    int32_t scores[MAX_MOVES];
    bool see_ok[MAX_MOVES];
    order_moves(pos, moves, tt_move, ply, scores, see_ok, true);

    Score orig_alpha = alpha;
    Score best_score = -SCORE_INFINITE;
    Move best_move = MOVE_NONE;
    int searched_count = 0;

    Move quiets_tried[MAX_MOVES];
    int quiets_count = 0;
    Move caps_tried[MAX_MOVES];
    int caps_count = 0;

    bool can_futility_prune = config_.use_fp && !is_root && !is_pv && !in_check &&
                              excluded_move.is_none() && depth <= 4 &&
                              !is_mate_score(alpha) && !is_mate_score(beta);
    Score futility_margin = 95 * depth + (improving ? 95 : 55);

    bool can_lmp = config_.use_lmp && !is_root && !is_pv && !in_check &&
                   excluded_move.is_none() && depth <= 5 &&
                   !is_mate_score(alpha) && !is_mate_score(beta);
    int lmp_limit = can_lmp ? LMP_TABLE[improving ? 1 : 0][depth] : 1000;

    for (int i = 0; i < moves.size(); ++i) {
        int best_idx = i;
        for (int j = i + 1; j < moves.size(); ++j) {
            if (scores[j] > scores[best_idx]) best_idx = j;
        }
        std::swap(moves[i], moves[best_idx]);
        std::swap(scores[i], scores[best_idx]);
        std::swap(see_ok[i], see_ok[best_idx]);

        Move m = moves[i];
        if (m == excluded_move) continue;

        bool is_quiet = !m.is_capture() && !m.is_promotion();
        int32_t qhist = is_quiet ? quiet_history_score(pos, m, ply) : 0;

        // Pruning for non-root, non-PV moves once at least one move is searched
        if (!is_root && !is_pv && searched_count > 0 && best_score > SCORE_MATED_IN_MAX) {
            if (is_quiet) {
                // Late Move Pruning (move count pruning)
                if (can_lmp && searched_count >= lmp_limit) {
                    continue;
                }
                // Futility pruning for quiet moves at low depth
                if (can_futility_prune && static_eval + futility_margin <= alpha && qhist < 8000) {
                    continue;
                }
                // SEE pruning for quiet moves that walk into losing captures
                if (config_.use_see_pruning && depth <= 6 && !in_check &&
                    !pos.see_ge(m, -20 * depth * depth)) {
                    continue;
                }
            } else if (config_.use_see_pruning && depth <= 4 && !in_check && !m.is_promotion() &&
                       !see_ok[i] && !pos.see_ge(m, -90 * depth)) {
                continue;
            }
        }

        // Singular Extensions (+ Multi-Cut + Double Extension + Negative Extension)
        Depth extension = 0;
        if (config_.use_singular_ext && !is_root && excluded_move.is_none() &&
            depth >= 7 && m == tt_move && tt_hit &&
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
                if (!is_pv && s_score < singular_beta - 25 && depth < MAX_PLY - 4) {
                    extension = 2; // Double extension for decisively singular move
                }
            } else if (singular_beta >= beta && !is_pv) {
                return singular_beta; // Multi-Cut pruning
            } else if (tt_res.score >= beta) {
                extension = -1; // Negative extension when another move also fails high
            } else if (cut_node) {
                extension = -1;
            }
        }

        uint64_t nodes_before = nodes_local_;
        ss->move = m;
        ss->moved_piece = pos.piece_on(m.from());
        ss->move_count = searched_count + 1;

        if (is_root && thread_id_ == 0) {
            current_root_move_ = m;
            current_root_move_num_ = searched_count + 1;
        }

        pos.make_move(m);
        tt_.prefetch(pos.hash_key());
        bool gives_check = pos.in_check();
        Depth new_depth = depth - 1 + extension;

        Score score;
        if (searched_count == 0 || !config_.use_pvs) {
            score = -negamax(pos, -beta, -alpha, new_depth, ply + 1, false, MOVE_NONE);
        } else {
            // Late Move Reductions (LMR)
            Depth reduction = 0;
            if (config_.use_lmr && depth >= 3 && searched_count >= (is_pv ? 2 : 1) &&
                !in_check && !gives_check) {
                if (is_quiet) {
                    reduction = LMR_TABLE[std::min(depth, 63)][std::min(searched_count, MAX_MOVES - 1)];
                    if (is_pv) --reduction;
                    if (tt_pv && !is_pv) --reduction;
                    if (cut_node) ++reduction;
                    if (!improving) ++reduction;
                    if (tt_move_is_capture) ++reduction;
                    if (ply < MAX_PLY && (m == killers_[ply][0] || m == killers_[ply][1])) --reduction;
                    reduction -= std::clamp(qhist / 6000, -2, 2);
                } else if (!see_ok[i]) {
                    // Bad captures also get modest reduction
                    reduction = 1 + (depth >= 6 ? 1 : 0);
                }
                reduction = std::clamp(reduction, 0, std::max(0, new_depth - 1));
            }

            // Null-window scout search
            score = -negamax(pos, -alpha - 1, -alpha, new_depth - reduction, ply + 1, true, MOVE_NONE);

            // Re-search at full depth if reduced search beat alpha
            if (score > alpha && reduction > 0 && !local_stop_) {
                bool deeper = score > best_score + 60 + 10 * new_depth;
                Depth rs_depth = new_depth + (deeper && new_depth < MAX_PLY - 4 ? 1 : 0);
                score = -negamax(pos, -alpha - 1, -alpha, rs_depth, ply + 1, !cut_node, MOVE_NONE);
            }
            // Re-search with full window on PV node fail-high
            if (score > alpha && score < beta && !local_stop_) {
                score = -negamax(pos, -beta, -alpha, new_depth, ply + 1, false, MOVE_NONE);
            }
        }

        pos.unmake_move(m);
        if (is_root && searched_count < MAX_MOVES) {
            root_nodes_[(static_cast<int>(m.from()) * 64 + static_cast<int>(m.to())) & (MAX_MOVES - 1)] +=
                (nodes_local_ - nodes_before);
        }
        ++searched_count;

        if (local_stop_) return SCORE_ZERO;

        if (score > best_score) {
            best_score = score;
            best_move = m;
            if (score > alpha) {
                alpha = score;
                record_pv_move(ply, m);
                if (alpha >= beta) {
                    if (is_quiet) {
                        update_quiet_history(pos.side_to_move(), pos, m,
                                             quiets_tried, quiets_count, ply, depth);
                    } else if (m.is_capture()) {
                        update_capture_history(pos, m, caps_tried, caps_count, depth);
                    }
                    break;
                }
            }
        }

        if (is_quiet && quiets_count < MAX_MOVES) {
            quiets_tried[quiets_count++] = m;
        } else if (m.is_capture() && caps_count < MAX_MOVES) {
            caps_tried[caps_count++] = m;
        }
    }

    if (excluded_move.is_none() && !local_stop_) {
        Bound b = BOUND_EXACT;
        if (best_score <= orig_alpha) b = BOUND_UPPER;
        else if (best_score >= beta) b = BOUND_LOWER;

        if (!in_check && (best_move.is_none() || (!best_move.is_capture() && !best_move.is_promotion()))) {
            bool update_corr =
                (b == BOUND_EXACT) ||
                (b == BOUND_LOWER && best_score > ss->static_eval) ||
                (b == BOUND_UPPER && best_score < ss->static_eval);
            if (update_corr && raw_eval != SCORE_NONE) {
                update_corr_history(pos, raw_eval, best_score, depth);
            }
        }

        tt_.store(key, best_move, best_score, depth, b, ply, raw_eval, tt_pv);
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
    info_cb_ = std::move(info_cb);
    yield_cb_ = std::move(yield_cb);
    nodes_local_ = 0;
    atomic_nodes_.store(0, std::memory_order_relaxed);
    seldepth_ = 0;
    current_root_depth_ = 0;
    current_root_move_ = MOVE_NONE;
    current_root_move_num_ = 0;
    current_root_score_ = SCORE_ZERO;
    last_completed_pv_.clear();
    local_stop_ = false;
    nmp_verify_ = false;
    last_info_emit_ms_ = 0;
    std::memset(root_nodes_, 0, sizeof(root_nodes_));
    for (int i = 0; i < MAX_PLY + 8; ++i) {
        stack_[i] = StackEntry{};
    }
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

    // If only one legal move in timed game (not infinite/ponder), play immediately!
    if (root_candidates.size() == 1 && !limits_.infinite && !limits_.ponder &&
        (limits_.time_ms[pos.side_to_move()] > 0 || limits_.movetime_ms > 0)) {
        result.depth = 1;
        result.nodes = 1;
        result.elapsed_ms = elapsed_ms_since(start_time_);
        PVLine single;
        single.multipv_index = 1;
        single.depth = 1;
        single.seldepth = 1;
        single.score = eval::evaluate(pos, nnue_net_, &acc_stack_, config_.use_nnue);
        single.pv.push_back(root_candidates[0]);
        result.score = single.score;
        result.pvs.push_back(single);
        if (info_cb_ && thread_id_ == 0) {
            SearchInfo info;
            info.depth = 1;
            info.seldepth = 1;
            info.multipv = 1;
            info.score = single.score;
            info.nodes = 1;
            info.nps = 1;
            info.hashfull = tt_.hashfull();
            info.time_ms = result.elapsed_ms;
            info.pv = single.pv;
            info_cb_(info);
        }
        pos.set_observer(nullptr);
        return result;
    }

    int max_depth = (limits_.depth > 0) ? std::min(limits_.depth, MAX_PLY - 2) : (MAX_PLY - 2);
    int multipv_count = std::clamp(config_.multipv, 1, root_candidates.size());

    // Gentle diversity for Lazy SMP helper threads
    int start_depth = 1;
    if (thread_id_ > 0 && max_depth > 2) {
        start_depth = 1 + (thread_id_ % 2);
    }

    Score prev_score = SCORE_ZERO;
    Move prev_best_move = MOVE_NONE;
    int best_move_stability = 0;

    // Persistent root move order across iterations for MultiPV / searchmoves
    std::vector<std::pair<Move, Score>> root_order;
    root_order.reserve(root_candidates.size());
    for (Move m : root_candidates) root_order.emplace_back(m, 0);

    for (Depth depth = start_depth; depth <= max_depth; ++depth) {
        current_root_depth_ = depth;
        std::vector<PVLine> iter_pvs;
        std::vector<Move> excluded_roots;
        bool depth_completed = true;

        for (int pv_idx = 1; pv_idx <= multipv_count; ++pv_idx) {
            pv_len_[0] = 0;

            Score score = SCORE_ZERO;
            if (multipv_count == 1 && limits_.search_moves.empty()) {
                // Single PV: progressive aspiration windows around previous score
                Score delta = 18;
                Score alpha = -SCORE_INFINITE;
                Score beta = SCORE_INFINITE;
                Depth asp_depth = depth;

                if (config_.use_aspiration && depth >= 4 && !is_mate_score(prev_score)) {
                    alpha = std::max(-SCORE_INFINITE, prev_score - delta);
                    beta = std::min(SCORE_INFINITE, prev_score + delta);
                }

                while (true) {
                    score = negamax(pos, alpha, beta, asp_depth, 0, false, MOVE_NONE);
                    if (local_stop_) break;
                    if (score <= alpha) {
                        beta = (alpha + beta) / 2;
                        alpha = std::max(-SCORE_INFINITE, score - delta);
                        asp_depth = depth;
                        delta += delta / 2 + 12;
                    } else if (score >= beta) {
                        beta = std::min(SCORE_INFINITE, score + delta);
                        delta += delta / 2 + 12;
                        if (asp_depth > 1 && !is_mate_score(score)) --asp_depth;
                    } else {
                        break;
                    }
                    if (delta > 1200) {
                        alpha = -SCORE_INFINITE;
                        beta = SCORE_INFINITE;
                        asp_depth = depth;
                    }
                }
            } else {
                // MultiPV or restricted searchmoves: iterate in previous-iteration score order
                Score alpha = -SCORE_INFINITE;
                Score beta = SCORE_INFINITE;
                Move pv_best = MOVE_NONE;
                Score pv_best_score = -SCORE_INFINITE;
                std::vector<Move> best_pv_line;
                int move_num = 0;

                for (auto& [m, prev_s] : root_order) {
                    if (std::find(excluded_roots.begin(), excluded_roots.end(), m) != excluded_roots.end()) {
                        continue;
                    }
                    ++move_num;
                    if (thread_id_ == 0) {
                        current_root_move_ = m;
                        current_root_move_num_ = move_num;
                    }
                    pv_len_[1] = 1;
                    stack_[4].move = m;
                    stack_[4].moved_piece = pos.piece_on(m.from());
                    pos.make_move(m);
                    Score s;
                    if (move_num == 1 || !config_.use_pvs) {
                        s = -negamax(pos, -beta, -alpha, depth - 1, 1, false, MOVE_NONE);
                    } else {
                        s = -negamax(pos, -alpha - 1, -alpha, depth - 1, 1, true, MOVE_NONE);
                        if (s > alpha && s < beta && !local_stop_) {
                            s = -negamax(pos, -beta, -alpha, depth - 1, 1, false, MOVE_NONE);
                        }
                    }
                    pos.unmake_move(m);
                    if (local_stop_) break;
                    prev_s = s;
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

        if (multipv_count > 1 || !limits_.search_moves.empty()) {
            std::stable_sort(root_order.begin(), root_order.end(),
                             [](const auto& a, const auto& b) { return a.second > b.second; });
        }

        if (!iter_pvs.empty()) {
            Score new_score = iter_pvs[0].score;
            Move new_best = (!iter_pvs[0].pv.empty()) ? iter_pvs[0].pv[0] : result.best_move;

            if (new_best == prev_best_move) {
                ++best_move_stability;
            } else {
                best_move_stability = 0;
                prev_best_move = new_best;
            }

            Score score_drop = prev_score - new_score;
            prev_score = new_score;
            current_root_score_ = new_score;
            last_completed_pv_ = iter_pvs[0].pv;

            result.pvs = iter_pvs;
            result.depth = depth;
            result.seldepth = seldepth_;
            result.score = new_score;
            if (!iter_pvs[0].pv.empty()) {
                result.best_move = iter_pvs[0].pv[0];
                result.ponder_move = (iter_pvs[0].pv.size() >= 2) ? iter_pvs[0].pv[1] : MOVE_NONE;
            }

            atomic_nodes_.store(nodes_local_, std::memory_order_relaxed);
            if (info_cb_ && thread_id_ == 0) {
                int64_t t_ms = std::max<int64_t>(0, elapsed_ms_since(start_time_));
                last_info_emit_ms_ = t_ms;
                uint64_t nps = (t_ms > 0) ? (nodes_local_ * 1000ULL) / static_cast<uint64_t>(t_ms) : nodes_local_;
                int hf = tt_.hashfull();
                for (const auto& pv : iter_pvs) {
                    SearchInfo info;
                    info.depth = pv.depth;
                    info.seldepth = pv.seldepth;
                    info.multipv = pv.multipv_index;
                    info.score = pv.score;
                    info.bound = BOUND_EXACT;
                    info.nodes = nodes_local_;
                    info.nps = nps;
                    info.hashfull = hf;
                    info.time_ms = t_ms;
                    info.pv = pv.pv;
                    info_cb_(info);
                }
            }

            // Smart dynamic soft time management (only for clock-based games, never movetime/infinite/ponder)
            if (soft_limit_ms_ > 0 && !ponder_flag_.load(std::memory_order_relaxed)) {
                int64_t elapsed = elapsed_ms_since(start_time_);
                if (limits_.movetime_ms > 0) {
                    if (elapsed >= soft_limit_ms_) break;
                } else {
                    double factor = 1.0;
                    if (depth >= 6) {
                        if (best_move_stability >= 6) factor *= 0.72;
                        else if (best_move_stability >= 4) factor *= 0.85;
                        else if (best_move_stability == 0) factor *= 1.25;
                        if (score_drop > 30) factor *= 1.30;
                    }
                    int64_t adj_soft = std::min<int64_t>(
                        hard_limit_ms_ > 0 ? hard_limit_ms_ : soft_limit_ms_,
                        static_cast<int64_t>(static_cast<double>(soft_limit_ms_) * factor));
                    if (elapsed >= std::max<int64_t>(1, adj_soft)) {
                        break;
                    }
                }
            }
        }
    }

    pos.set_observer(nullptr);
    atomic_nodes_.store(nodes_local_, std::memory_order_relaxed);
    result.nodes = nodes_local_;
    result.elapsed_ms = elapsed_ms_since(start_time_);
    return result;
}

}  // namespace waterfish
