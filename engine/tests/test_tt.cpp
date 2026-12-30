#include <gtest/gtest.h>
#include "waterfish/transposition.h"

using namespace waterfish;

TEST(TranspositionTableTest, StoreProbeAndMateAdjustment) {
    TranspositionTable tt;
    tt.resize(2);
    EXPECT_EQ(tt.size_mb(), 2u);

    Key k = 0x123456789ABCDEF0ULL;
    Move m(SQ_E2, SQ_E4, MF_DOUBLE_PUSH);

    tt.store(k, m, 150, 6, BOUND_EXACT, 0);
    auto r = tt.probe(k, 0);
    ASSERT_TRUE(r.hit);
    EXPECT_EQ(r.best_move, m);
    EXPECT_EQ(r.score, 150);
    EXPECT_EQ(r.depth, 6);
    EXPECT_EQ(r.bound, BOUND_EXACT);

    // Mate score ply round-trip
    Key km = 0xFEDCBA9876543210ULL;
    tt.store(km, m, mate_in(5), 10, BOUND_EXACT, 5);
    auto rm = tt.probe(km, 2);
    ASSERT_TRUE(rm.hit);
    EXPECT_EQ(rm.score, mate_in(2));

    tt.clear();
    EXPECT_FALSE(tt.probe(k, 0).hit);
    EXPECT_EQ(tt.hashfull(), 0);
}
