#include <gtest/gtest.h>
#include "waterfish/movegen.h"
#include "waterfish/threading.h"

using namespace waterfish;

TEST(SearchTest, FindsMateInOne) {
    Position pos;
    // White Queen + King vs Black King back-rank mate: Qg7# or Qa8#
    ASSERT_TRUE(pos.set_fen("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1"));

    ThreadPool pool;
    SearchLimits limits;
    limits.depth = 3;
    SearchConfig cfg;

    auto res = pool.search_sync(pos, limits, cfg);
    EXPECT_EQ(res.best_move.to_uci(), "a1a8");
    EXPECT_GT(res.score, SCORE_MATE_IN_MAX);
}

TEST(SearchTest, FindsMateInTwo) {
    Position pos;
    // 1. Qxf7+ Kh8 2. Qf8# or similar: Black Kf8, Rh8? Classic Anastasia/forced mate:
    ASSERT_TRUE(pos.set_fen("r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4"));
    ThreadPool pool;
    SearchLimits limits;
    limits.depth = 3;
    SearchConfig cfg;
    auto res = pool.search_sync(pos, limits, cfg);
    EXPECT_EQ(res.best_move.to_uci(), "h5f7");
    EXPECT_GT(res.score, SCORE_MATE_IN_MAX);
}

TEST(SearchTest, MultiPVReturnsDistinctLegalMoves) {
    Position pos;
    ASSERT_TRUE(pos.set_fen(STARTPOS_FEN));

    ThreadPool pool;
    SearchLimits limits;
    limits.depth = 4;
    SearchConfig cfg;
    cfg.multipv = 3;

    auto res = pool.search_sync(pos, limits, cfg);
    ASSERT_EQ(res.pvs.size(), 3u);
    EXPECT_NE(res.pvs[0].pv[0], res.pvs[1].pv[0]);
    EXPECT_NE(res.pvs[1].pv[0], res.pvs[2].pv[0]);
    EXPECT_NE(res.pvs[0].pv[0], res.pvs[2].pv[0]);
    for (const auto& pv : res.pvs) {
        ASSERT_FALSE(pv.pv.empty());
        EXPECT_TRUE(movegen::is_move_legal(pos, pv.pv[0]));
    }
}

TEST(SearchTest, TimeControlRespectsHardLimit) {
    SearchLimits limits;
    limits.time_ms[WHITE] = 10000;
    limits.inc_ms[WHITE] = 100;
    int64_t soft = SearchWorker::compute_soft_limit_ms(limits, WHITE, 30);
    int64_t hard = SearchWorker::compute_hard_limit_ms(limits, WHITE, 30);
    EXPECT_GT(soft, 0);
    EXPECT_GE(hard, soft);
    EXPECT_LT(hard, 10000);
}

TEST(SearchTest, LazySMPMultiThreadReturnsLegalMove) {
    Position pos;
    ASSERT_TRUE(pos.set_fen("r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/2NP1N2/PPP2PPP/R1BQK2R b KQkq - 0 5"));
    ThreadPool pool;
    pool.set_thread_count(2);
    SearchLimits limits;
    limits.depth = 5;
    SearchConfig cfg;

    Move best = MOVE_NONE;
    std::atomic<bool> done{false};
    pool.start_search(pos, limits, cfg, nullptr, [&](Move m, Move) {
        best = m;
        done.store(true);
    });
    pool.wait();
    ASSERT_TRUE(done.load());
    EXPECT_TRUE(movegen::is_move_legal(pos, best));
}

TEST(SearchTest, InfiniteWaitsUntilStop) {
    Position pos;
    // Trivial mate-in-1 where search finishes quickly even at high depth
    ASSERT_TRUE(pos.set_fen("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1"));
    ThreadPool pool;
    SearchLimits limits;
    limits.infinite = true;
    limits.depth = 6;
    SearchConfig cfg;

    std::atomic<bool> done{false};
    Move best = MOVE_NONE;
    pool.start_search(pos, limits, cfg, nullptr, [&](Move m, Move) {
        best = m;
        done.store(true);
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    EXPECT_FALSE(done.load()) << "go infinite must wait for explicit stop before emitting bestmove";
    pool.stop();
    pool.wait();
    ASSERT_TRUE(done.load());
    EXPECT_EQ(best.to_uci(), "a1a8");
}

TEST(SearchTest, TacticalPromotionAndStalemateAvoidance) {
    Position pos;
    // White to promote pawn d7-d8=Q (avoiding stalemate / winning cleanly)
    ASSERT_TRUE(pos.set_fen("8/3P3k/8/8/8/8/8/4K3 w - - 0 1"));
    ThreadPool pool;
    SearchLimits limits;
    limits.depth = 5;
    SearchConfig cfg;
    auto res = pool.search_sync(pos, limits, cfg);
    EXPECT_TRUE(movegen::is_move_legal(pos, res.best_move));
    EXPECT_TRUE(res.best_move.to_uci() == "d7d8q" || res.best_move.to_uci() == "d7d8r");
    EXPECT_GT(res.score, 400);
}

