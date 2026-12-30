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

TEST(TranspositionTableTest, ClusteredCollisionsAndMetadata) {
    TranspositionTable tt;
    tt.resize(1);
    // Construct 4 keys that all collide to the same cluster index (low 16 bits identical)
    Key base = 0x1000000000000042ULL;
    Move m(SQ_E2, SQ_E4, MF_DOUBLE_PUSH);
    for (int i = 0; i < 4; ++i) {
        Key k = base + (static_cast<Key>(i) << 32);
        tt.store(k, m, 50 + i * 10, 4 + i, BOUND_EXACT, 0, -25 + i * 5, (i % 2) == 0);
    }
    for (int i = 0; i < 4; ++i) {
        Key k = base + (static_cast<Key>(i) << 32);
        auto r = tt.probe(k, 0);
        ASSERT_TRUE(r.hit) << "Cluster should hold all 4 colliding entries";
        EXPECT_EQ(r.score, 50 + i * 10);
        EXPECT_EQ(r.static_eval, -25 + i * 5);
        EXPECT_EQ(r.tt_pv, (i % 2) == 0);
        EXPECT_EQ(r.depth, 4 + i);
    }
}

