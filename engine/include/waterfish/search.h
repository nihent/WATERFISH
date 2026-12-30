#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "waterfish/move.h"
#include "waterfish/nnue.h"
#include "waterfish/position.h"
#include "waterfish/syzygy.h"
#include "waterfish/transposition.h"
#include "waterfish/types.h"

namespace waterfish {

struct SearchConfig {
    bool use_pvs = true;
    bool use_aspiration = true;
    bool use_nmp = true;
    bool use_rfp = true;
    bool use_fp = true;
    bool use_lmp = true;
    bool use_razoring = true;
    bool use_probcut = true;
    bool use_lmr = true;
    bool use_iir = true;
    bool use_check_ext = true;
    bool use_singular_ext = true;
    bool use_see_pruning = true;
    bool use_corr_hist = true;
    bool use_nnue = false;
    int multipv = 1;
    int move_overhead_ms = 30;
};

struct SearchLimits {
    int depth = 0;
    uint64_t nodes = 0;
    int64_t movetime_ms = 0;
    int64_t time_ms[COLOR_NB] = {0, 0};
    int64_t inc_ms[COLOR_NB] = {0, 0};
    int movestogo = 0;
    bool infinite = false;
    bool ponder = false;
    std::vector<Move> search_moves;
};

struct PVLine {
    int multipv_index = 1;
    Depth depth = 0;
    Depth seldepth = 0;
    Score score = 0;
    std::vector<Move> pv;
};

struct SearchResult {
    Move best_move = MOVE_NONE;
    Move ponder_move = MOVE_NONE;
    Score score = 0;
    Depth depth = 0;
    Depth seldepth = 0;
    uint64_t nodes = 0;
    int64_t elapsed_ms = 0;
    std::vector<PVLine> pvs;
};

struct SearchInfo {
    Depth depth = 0;
    Depth seldepth = 0;
    int multipv = 1;
    Score score = 0;
    Bound bound = BOUND_EXACT;
    uint64_t nodes = 0;
    uint64_t nps = 0;
    int hashfull = 0;
    int64_t time_ms = 0;
    std::vector<Move> pv;
    Move currmove = MOVE_NONE;
    int currmovenumber = 0;
};

using InfoCallback = std::function<void(const SearchInfo&)>;
using YieldCallback = std::function<void()>;

// Per-thread search worker state (keeps Lazy SMP threads independent).
class SearchWorker {
public:
    static constexpr size_t CORR_SIZE = 16384;
    static constexpr size_t CORR_MASK = CORR_SIZE - 1;

    SearchWorker(int thread_id,
                 TranspositionTable& tt,
                 std::atomic<bool>& stop_flag,
                 std::atomic<bool>& ponder_flag,
                 const nnue::Network* nnue_net,
                 const syzygy::Tablebases* tb);

    SearchResult search(const Position& root_pos,
                        const SearchLimits& limits,
                        const SearchConfig& config,
                        InfoCallback info_cb = nullptr,
                        YieldCallback yield_cb = nullptr);

    void clear_heuristics();
    uint64_t nodes() const { return atomic_nodes_.load(std::memory_order_relaxed); }

    // Exposed for deterministic time control unit tests
    static int64_t compute_soft_limit_ms(const SearchLimits& limits, Color stm, int overhead_ms);
    static int64_t compute_hard_limit_ms(const SearchLimits& limits, Color stm, int overhead_ms);

private:
    struct StackEntry {
        Score static_eval = SCORE_NONE;
        Move move = MOVE_NONE;
        Piece moved_piece = NO_PIECE;
        Move excluded_move = MOVE_NONE;
        bool tt_pv = false;
        int move_count = 0;
    };

    bool should_stop();
    void maybe_emit_live_info(Depth depth);
    Score evaluate_position(const Position& pos, Score tt_static_eval);
    Score adjust_eval_with_corr(const Position& pos, Score raw_eval) const;
    void update_corr_history(const Position& pos, Score raw_eval, Score search_score, Depth depth);

    Score quiescence(Position& pos, Score alpha, Score beta, int ply, bool is_pv);
    Score negamax(Position& pos, Score alpha, Score beta, Depth depth, int ply,
                  bool cut_node, Move excluded_move);

    void order_moves(const Position& pos, MoveList& moves, Move tt_move, int ply,
                     int32_t scores[MAX_MOVES], bool see_ok[MAX_MOVES],
                     bool compute_see) const;
    int32_t quiet_history_score(const Position& pos, Move m, int ply) const;
    void update_quiet_history(Color stm, const Position& pos, Move best,
                              const Move* quiets, int quiet_count,
                              int ply, Depth depth);
    void update_capture_history(const Position& pos, Move best,
                                const Move* caps, int cap_count,
                                Depth depth);
    void record_pv_move(int ply, Move m);
    void update_seldepth(int ply);

    int thread_id_ = 0;
    TranspositionTable& tt_;
    std::atomic<bool>& stop_flag_;
    std::atomic<bool>& ponder_flag_;
    const nnue::Network* nnue_net_ = nullptr;
    const syzygy::Tablebases* tb_ = nullptr;
    SearchConfig config_{};
    SearchLimits limits_{};
    nnue::AccumulatorStack acc_stack_;

    uint64_t nodes_local_ = 0;
    std::atomic<uint64_t> atomic_nodes_{0};
    Depth seldepth_ = 0;
    Depth current_root_depth_ = 0;
    Move current_root_move_ = MOVE_NONE;
    int current_root_move_num_ = 0;
    Score current_root_score_ = SCORE_ZERO;
    std::vector<Move> last_completed_pv_;
    int64_t hard_limit_ms_ = 0;
    int64_t soft_limit_ms_ = 0;
    int64_t last_info_emit_ms_ = 0;
    std::chrono::steady_clock::time_point start_time_;
    bool local_stop_ = false;
    bool nmp_verify_ = false;
    InfoCallback info_cb_;
    YieldCallback yield_cb_;

    // Search stack (padded by +4 for ply - 1, ply - 2 safe lookups)
    StackEntry stack_[MAX_PLY + 8]{};

    // Triangular PV table
    Move pv_table_[MAX_PLY + 1][MAX_PLY + 1]{};
    int pv_len_[MAX_PLY + 1]{};

    // Root move node counts for smart time management
    uint64_t root_nodes_[MAX_MOVES]{};

    // Move-ordering heuristics
    Move killers_[MAX_PLY + 1][2]{};
    int32_t history_[COLOR_NB][SQUARE_NB][SQUARE_NB]{};
    Move countermove_[PIECE_NB][SQUARE_NB]{};
    // Continuation history: [prev_piece][prev_to][cur_piece][cur_to]
    // Stored compactly via unique_ptr/vector so stack size stays small for WASM/threads
    std::vector<int16_t> cont_history_;
    // Capture history: [moving_piece][to][captured_piece_type]
    int32_t cap_history_[PIECE_NB][SQUARE_NB][PIECE_TYPE_NB]{};
    // Pawn-structure static eval correction history (fixed-point scaled by 256)
    int32_t pawn_corr_[COLOR_NB][CORR_SIZE]{};

    int16_t& cont_hist_ref(Piece prev_p, Square prev_to, Piece cur_p, Square cur_to) {
        size_t idx = (((static_cast<size_t>(prev_p) * SQUARE_NB + prev_to) * PIECE_NB) + cur_p) * SQUARE_NB + cur_to;
        return cont_history_[idx];
    }
    int16_t cont_hist_get(Piece prev_p, Square prev_to, Piece cur_p, Square cur_to) const {
        if (prev_p == NO_PIECE || cur_p == NO_PIECE) return 0;
        size_t idx = (((static_cast<size_t>(prev_p) * SQUARE_NB + prev_to) * PIECE_NB) + cur_p) * SQUARE_NB + cur_to;
        return cont_history_[idx];
    }
};

}  // namespace waterfish
