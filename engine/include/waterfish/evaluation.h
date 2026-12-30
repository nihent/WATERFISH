#pragma once

#include "waterfish/nnue.h"
#include "waterfish/position.h"
#include "waterfish/types.h"

namespace waterfish::eval {

// Handcrafted tapered middlegame/endgame evaluation (side-to-move centipawns).
// Independent WATERFISH baseline using material, PSTs, pawn structure, mobility,
// bishop pair, open-file rooks, and king pawn shield.
Score evaluate_handcrafted(const Position& pos);

// Unified evaluation entry point: uses NNUE when use_nnue is true and a valid
// network is loaded, otherwise uses evaluate_handcrafted.
Score evaluate(const Position& pos,
               const nnue::Network* nnue_net = nullptr,
               const nnue::AccumulatorStack* acc_stack = nullptr,
               bool use_nnue = false);

// Helper returning phase in [0..24] (24 = full opening material, 0 = pawns/kings only).
int game_phase(const Position& pos);

// Approximate piece values in centipawns (MG/EG averaged) for ordering/pruning.
int piece_value(PieceType pt);

}  // namespace waterfish::eval
