#include <gtest/gtest.h>
#include "waterfish/perft.h"
#include "waterfish/position.h"

using namespace waterfish;

namespace {
void expect_perft(const char* fen, int depth, uint64_t expected) {
    Position pos;
    std::string err;
    ASSERT_TRUE(pos.set_fen(fen, &err)) << err;
    EXPECT_EQ(perft::count(pos, depth), expected)
        << "Perft mismatch at depth " << depth << " for FEN: " << fen;
}
}  // namespace

// Standard verified chess programming wiki perft node counts
TEST(PerftTest, StartPosition) {
    expect_perft(STARTPOS_FEN, 1, 20);
    expect_perft(STARTPOS_FEN, 2, 400);
    expect_perft(STARTPOS_FEN, 3, 8902);
    expect_perft(STARTPOS_FEN, 4, 197281);
    expect_perft(STARTPOS_FEN, 5, 4865609);
}

TEST(PerftTest, KiwipeteCastlingAndTactics) {
    const char* fen = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
    expect_perft(fen, 1, 48);
    expect_perft(fen, 2, 2039);
    expect_perft(fen, 3, 97862);
    expect_perft(fen, 4, 4085603);
}

TEST(PerftTest, Position3EnPassantEndgame) {
    const char* fen = "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1";
    expect_perft(fen, 1, 14);
    expect_perft(fen, 2, 191);
    expect_perft(fen, 3, 2812);
    expect_perft(fen, 4, 43238);
    expect_perft(fen, 5, 674624);
}

TEST(PerftTest, Position4PromotionsAndChecks) {
    const char* fen = "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1";
    expect_perft(fen, 1, 6);
    expect_perft(fen, 2, 264);
    expect_perft(fen, 3, 9467);
    expect_perft(fen, 4, 422333);
}

TEST(PerftTest, Position5) {
    const char* fen = "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8";
    expect_perft(fen, 1, 44);
    expect_perft(fen, 2, 1486);
    expect_perft(fen, 3, 62379);
    expect_perft(fen, 4, 2103487);
}

TEST(PerftTest, Position6) {
    const char* fen = "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10";
    expect_perft(fen, 1, 46);
    expect_perft(fen, 2, 2079);
    expect_perft(fen, 3, 89890);
    expect_perft(fen, 4, 3894594);
}
