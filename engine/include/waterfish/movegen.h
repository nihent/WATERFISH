#pragma once

#include "waterfish/move.h"
#include "waterfish/position.h"

namespace waterfish::movegen {

enum GenType {
    GEN_ALL_LEGAL,
    GEN_CAPTURES_AND_PROMOS
};

// Generates strictly legal moves for the side to move.
void generate_legal(const Position& pos, MoveList& moves);

// Generates strictly legal captures (including en passant) and promotions
// (for quiescence search). If in check, generates all legal evasions.
void generate_captures_and_promos(const Position& pos, MoveList& moves);

// Helper used by position validation and move parsing.
bool is_move_legal(const Position& pos, Move m);

}  // namespace waterfish::movegen
