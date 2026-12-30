#include <gtest/gtest.h>
#include "waterfish/bitboard.h"

using namespace waterfish;

TEST(BitboardTest, InitializationAndBasicAttacks) {
    bitboards::init();

    EXPECT_EQ(popcount(bitboards::knight_attacks(SQ_A1)), 2);
    EXPECT_EQ(popcount(bitboards::knight_attacks(SQ_E4)), 8);
    EXPECT_EQ(popcount(bitboards::king_attacks(SQ_A1)), 3);
    EXPECT_EQ(popcount(bitboards::king_attacks(SQ_E4)), 8);
    EXPECT_EQ(popcount(bitboards::pawn_attacks(WHITE, SQ_E4)), 2);
    EXPECT_EQ(popcount(bitboards::pawn_attacks(WHITE, SQ_A2)), 1);
    EXPECT_EQ(popcount(bitboards::pawn_attacks(BLACK, SQ_H7)), 1);
}

TEST(BitboardTest, SlidingAttacksBlockedAndUnblocked) {
    bitboards::init();

    EXPECT_EQ(popcount(bitboards::rook_attacks(SQ_A1, 0)), 14);
    EXPECT_EQ(popcount(bitboards::rook_attacks(SQ_D4, 0)), 14);
    EXPECT_EQ(popcount(bitboards::bishop_attacks(SQ_D4, 0)), 13);

    Bitboard occ = square_bb(SQ_D6) | square_bb(SQ_F4) | square_bb(SQ_D2) | square_bb(SQ_B4);
    Bitboard r_att = bitboards::rook_attacks(SQ_D4, occ);
    EXPECT_EQ(r_att, square_bb(SQ_D5) | square_bb(SQ_D6) |
                     square_bb(SQ_E4) | square_bb(SQ_F4) |
                     square_bb(SQ_D3) | square_bb(SQ_D2) |
                     square_bb(SQ_C4) | square_bb(SQ_B4));

    EXPECT_EQ(bitboards::between_bb(SQ_A1, SQ_A4), square_bb(SQ_A2) | square_bb(SQ_A3));
    EXPECT_EQ(bitboards::between_bb(SQ_A1, SQ_D4), square_bb(SQ_B2) | square_bb(SQ_C3));
    EXPECT_EQ(bitboards::between_bb(SQ_A1, SQ_B3), 0ULL);
}
