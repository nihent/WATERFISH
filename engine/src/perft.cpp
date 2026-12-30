#include "waterfish/perft.h"

#include "waterfish/movegen.h"

namespace waterfish::perft {

uint64_t count(Position& pos, int depth) {
    if (depth <= 0) return 1;
    MoveList moves;
    movegen::generate_legal(pos, moves);
    if (depth == 1) return static_cast<uint64_t>(moves.size());

    uint64_t nodes = 0;
    for (Move m : moves) {
        pos.make_move(m);
        nodes += count(pos, depth - 1);
        pos.unmake_move(m);
    }
    return nodes;
}

std::vector<std::pair<std::string, uint64_t>> divide(Position& pos, int depth) {
    std::vector<std::pair<std::string, uint64_t>> out;
    MoveList moves;
    movegen::generate_legal(pos, moves);
    out.reserve(moves.size());
    for (Move m : moves) {
        pos.make_move(m);
        uint64_t n = (depth <= 1) ? 1 : count(pos, depth - 1);
        pos.unmake_move(m);
        out.emplace_back(m.to_uci(), n);
    }
    return out;
}

}  // namespace waterfish::perft
