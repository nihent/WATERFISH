#include <gtest/gtest.h>
#include "waterfish/movegen.h"
#include "waterfish/nnue.h"
#include "waterfish/position.h"

using namespace waterfish;

TEST(NNUETest, SerializeLoadAndRejectCorruption) {
    nnue::Network net;
    net.init_untrained_test_network();
    EXPECT_TRUE(net.is_loaded());
    EXPECT_FALSE(net.is_trained());

    auto bytes = net.serialize();
    EXPECT_EQ(bytes.size(), nnue::TOTAL_FILE_BYTES);

    nnue::Network loaded;
    std::string err;
    ASSERT_TRUE(loaded.load_from_memory(bytes.data(), bytes.size(), &err)) << err;
    EXPECT_TRUE(loaded.is_loaded());
    EXPECT_FALSE(loaded.is_trained());

    // Corrupt a payload byte -> checksum must reject
    auto bad = bytes;
    bad[bad.size() - 10] ^= 0xFF;
    nnue::Network rejected;
    EXPECT_FALSE(rejected.load_from_memory(bad.data(), bad.size(), &err));
    EXPECT_FALSE(rejected.is_loaded());

    // Corrupt magic header -> must reject
    auto bad_magic = bytes;
    bad_magic[0] = 'X';
    EXPECT_FALSE(rejected.load_from_memory(bad_magic.data(), bad_magic.size(), &err));

    // Truncated buffer -> must reject
    EXPECT_FALSE(rejected.load_from_memory(bytes.data(), bytes.size() - 4, &err));
}

TEST(NNUETest, IncrementalAccumulatorMatchesFullRefresh) {
    nnue::Network net;
    net.init_untrained_test_network();

    nnue::AccumulatorStack stack(&net);
    Position pos;
    ASSERT_TRUE(pos.set_fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1"));
    stack.sync(pos);
    pos.set_observer(&stack);

    MoveList moves;
    movegen::generate_legal(pos, moves);
    ASSERT_GT(moves.size(), 0);

    for (Move m : moves) {
        pos.make_move(m);
        Score inc_eval = net.evaluate(stack.current(), pos.side_to_move());
        Score fresh_eval = net.evaluate_fresh(pos);
        EXPECT_EQ(inc_eval, fresh_eval) << "Mismatch after move " << m.to_uci();

        // Check one more ply deep (including captures/promotions/castling)
        MoveList replies;
        movegen::generate_legal(pos, replies);
        for (int i = 0; i < std::min(replies.size(), 5); ++i) {
            pos.make_move(replies[i]);
            EXPECT_EQ(net.evaluate(stack.current(), pos.side_to_move()),
                      net.evaluate_fresh(pos))
                << "Mismatch after " << m.to_uci() << " " << replies[i].to_uci();
            pos.unmake_move(replies[i]);
        }

        pos.unmake_move(m);
        EXPECT_EQ(net.evaluate(stack.current(), pos.side_to_move()),
                  net.evaluate_fresh(pos))
            << "Mismatch after unmake " << m.to_uci();
    }

    pos.set_observer(nullptr);
}

TEST(NNUETest, StartposSymmetry) {
    nnue::Network net;
    net.init_untrained_test_network();
    Position pos;
    ASSERT_TRUE(pos.set_fen(STARTPOS_FEN));
    EXPECT_EQ(net.evaluate_fresh(pos), 0);
}
