#include <gtest/gtest.h>
#include "waterfish/movegen.h"
#include "waterfish/position.h"

using namespace waterfish;

TEST(PositionTest, FenRoundTripAndConsistency) {
    const char* fens[] = {
        STARTPOS_FEN,
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "rnbqkbnr/ppp1pppp/8/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 2"
    };

    for (const char* fen : fens) {
        Position pos;
        std::string err;
        ASSERT_TRUE(pos.set_fen(fen, &err)) << err;
        EXPECT_EQ(pos.to_fen(), fen);
        EXPECT_TRUE(pos.verify_consistency(&err)) << err;
    }
}

TEST(PositionTest, RejectsInvalidFens) {
    Position pos;
    ASSERT_TRUE(pos.set_fen(STARTPOS_FEN));
    Key orig_key = pos.hash_key();

    const char* bad_fens[] = {
        "",
        "8/8/8/8/8/8/8/8 w - - 0 1",                           // missing kings
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR x KQkq - 0 1",  // bad side
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQXX - 0 1",  // bad castle
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq e4 0 1", // bad ep rank
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNP w KQkq - 0 1",  // pawn on rank 1
        "4k3/8/8/8/8/8/4R3/4K3 w - - 0 1"                             // opponent in check
    };

    for (const char* fen : bad_fens) {
        std::string err;
        EXPECT_FALSE(pos.set_fen(fen, &err)) << "Should reject: " << fen;
        EXPECT_EQ(pos.hash_key(), orig_key) << "Failed FEN must not mutate Position";
    }
}

TEST(PositionTest, MakeUnmakePreservesHashAndState) {
    Position pos;
    ASSERT_TRUE(pos.set_fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    std::string start_fen = pos.to_fen();
    Key start_key = pos.hash_key();

    MoveList moves;
    movegen::generate_legal(pos, moves);
    ASSERT_GT(moves.size(), 0);

    for (Move m : moves) {
        pos.make_move(m);
        std::string err;
        EXPECT_TRUE(pos.verify_consistency(&err)) << m.to_uci() << ": " << err;
        pos.unmake_move(m);
        EXPECT_EQ(pos.to_fen(), start_fen) << m.to_uci();
        EXPECT_EQ(pos.hash_key(), start_key) << m.to_uci();
    }
}

TEST(PositionTest, IllegalMovesRejected) {
    Position pos;
    EXPECT_TRUE(pos.parse_uci_move("e2e4").raw() != 0);
    EXPECT_TRUE(pos.parse_uci_move("e2e5").is_none());
    EXPECT_TRUE(pos.parse_uci_move("e1e8").is_none());
    EXPECT_TRUE(pos.parse_uci_move("zzzz").is_none());

    // En passant pinned horizontally cannot capture
    ASSERT_TRUE(pos.set_fen("8/8/8/K2pP2r/8/8/8/4k3 w - d6 0 1"));
    EXPECT_TRUE(pos.parse_uci_move("e5d6").is_none());
}

TEST(PositionTest, DrawDetection) {
    Position pos;

    // Insufficient material
    ASSERT_TRUE(pos.set_fen("4k3/8/8/8/8/8/8/4K3 w - - 0 1"));
    EXPECT_TRUE(pos.is_insufficient_material());
    ASSERT_TRUE(pos.set_fen("4k3/8/8/8/8/8/5N2/4K3 w - - 0 1"));
    EXPECT_TRUE(pos.is_insufficient_material());
    ASSERT_TRUE(pos.set_fen("4k3/8/8/8/8/8/5R2/4K3 w - - 0 1"));
    EXPECT_FALSE(pos.is_insufficient_material());

    // Fifty-move rule
    ASSERT_TRUE(pos.set_fen("4k3/8/8/8/8/8/5R2/4K3 w - - 100 60"));
    EXPECT_TRUE(pos.is_fifty_move_draw());

    // Threefold repetition
    ASSERT_TRUE(pos.set_fen(STARTPOS_FEN));
    const char* seq[] = {"g1f3", "g8f6", "f3g1", "f6g8", "g1f3", "g8f6", "f3g1", "f6g8"};
    for (const char* u : seq) {
        Move m = pos.parse_uci_move(u);
        ASSERT_FALSE(m.is_none());
        pos.make_move(m);
    }
    EXPECT_TRUE(pos.is_threefold_repetition());
}

TEST(PositionTest, StaticExchangeEvaluation) {
    Position pos;
    // Pawn takes undefended pawn -> +100
    ASSERT_TRUE(pos.set_fen("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1"));
    Move e4d5 = pos.parse_uci_move("e4d5");
    ASSERT_FALSE(e4d5.is_none());
    EXPECT_EQ(pos.see(e4d5), 100);

    // Queen takes defended pawn -> losing (-800)
    ASSERT_TRUE(pos.set_fen("4k3/8/2p5/3p4/8/8/3Q4/4K3 w - - 0 1"));
    Move d2d5 = pos.parse_uci_move("d2d5");
    ASSERT_FALSE(d2d5.is_none());
    EXPECT_LT(pos.see(d2d5), 0);
}

TEST(PositionTest, SeeGeMatchesSeeAcrossPositions) {
    const char* fens[] = {
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1"
    };
    const int thresholds[] = {-900, -500, -200, -100, -1, 0, 1, 100, 320, 500, 900};
    for (const char* fen : fens) {
        Position pos;
        ASSERT_TRUE(pos.set_fen(fen));
        MoveList moves;
        movegen::generate_legal(pos, moves);
        for (Move m : moves) {
            int exact = pos.see(m);
            for (int th : thresholds) {
                EXPECT_EQ(pos.see_ge(m, th), exact >= th)
                    << "see_ge mismatch on " << fen << " move " << m.to_uci()
                    << " th=" << th << " see=" << exact;
            }
        }
    }
}

