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
    bool use_lmr = true;
    bool use_check_ext = true;
    bool use_singular_ext = true;
    bool use_see_pruning = true;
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
};

using InfoCallback = std::function<void(const SearchInfo&)>;
using YieldCallback = std::function<void()>;

// Per-thread search worker state (keeps Lazy SMP threads independent).
class SearchWorker {
public:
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
    uint64_t nodes() const { return nodes_.load(std::memory_order_relaxed); }

    // Exposed for deterministic time control unit tests
    static int64_t compute_soft_limit_ms(const SearchLimits& limits, Color stm, int overhead_ms);
    static int64_t compute_hard_limit_ms(const SearchLimits& limits, Color stm, int overhead_ms);

private:
    bool should_stop();
    Score quiescence(Position& pos, Score alpha, Score beta, int ply);
    Score negamax(Position& pos, Score alpha, Score beta, Depth depth, int ply,
                  bool cut_node, Move excluded_move);

    void order_moves(const Position& pos, MoveList& moves, Move tt_move, int ply,
                     int32_t scores[MAX_MOVES]) const;
    void record_quiet_cutoff(Color stm, Move m, int ply, Depth depth);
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

    std::atomic<uint64_t> nodes_{0};
    Depth seldepth_ = 0;
    int64_t hard_limit_ms_ = 0;
    int64_t soft_limit_ms_ = 0;
    std::chrono::steady_clock::time_point start_time_;
    bool local_stop_ = false;
    YieldCallback yield_cb_;

    // Triangular PV table
    Move pv_table_[MAX_PLY + 1][MAX_PLY + 1]{};
    int pv_len_[MAX_PLY + 1]{};

    // Move-ordering heuristics
    Move killers_[MAX_PLY + 1][2]{};
    int32_t history_[COLOR_NB][SQUARE_NB][SQUARE_NB]{};
    Move countermove_[SQUARE_NB][SQUARE_NB]{};
};

}  // namespace waterfish
