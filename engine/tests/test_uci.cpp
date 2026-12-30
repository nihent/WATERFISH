#include <gtest/gtest.h>
#include <vector>
#include "waterfish/uci.h"

using namespace waterfish;

TEST(UCITest, HandshakeAndOptions) {
    std::vector<std::string> out;
    UCI uci([&](const std::string& line) { out.push_back(line); });

    EXPECT_TRUE(uci.process_command("uci"));
    ASSERT_FALSE(out.empty());
    EXPECT_EQ(out.back(), "uciok");

    out.clear();
    EXPECT_TRUE(uci.process_command("isready"));
    ASSERT_EQ(out.size(), 1u);
    EXPECT_EQ(out[0], "readyok");

    out.clear();
    EXPECT_TRUE(uci.process_command("setoption name Hash value 16"));
    EXPECT_TRUE(uci.process_command("setoption name MultiPV value 2"));
    EXPECT_EQ(uci.config().multipv, 2);

    EXPECT_TRUE(uci.process_command("position startpos moves e2e4 e7e5"));
    EXPECT_EQ(uci.position().side_to_move(), WHITE);

    out.clear();
    EXPECT_TRUE(uci.process_command("go depth 3", true));
    ASSERT_FALSE(out.empty());
    EXPECT_EQ(out.back().substr(0, 9), "bestmove ");

    EXPECT_FALSE(uci.process_command("quit"));
}

TEST(UCITest, RejectsIllegalPositionAndMove) {
    std::vector<std::string> out;
    UCI uci([&](const std::string& line) { out.push_back(line); });

    std::string orig_fen = uci.position().to_fen();
    uci.process_command("position fen 8/8/8/8/8/8/8/8 w - - 0 1");
    EXPECT_EQ(uci.position().to_fen(), orig_fen);
    ASSERT_FALSE(out.empty());
    EXPECT_NE(out.back().find("error"), std::string::npos);

    out.clear();
    uci.process_command("position startpos moves e2e5");
    EXPECT_EQ(uci.position().to_fen(), orig_fen);
    EXPECT_NE(out.back().find("error"), std::string::npos);
}
