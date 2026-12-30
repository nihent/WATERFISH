#include "waterfish/evaluation.h"

#include <algorithm>
#include "waterfish/bitboard.h"

namespace waterfish::eval {

namespace {

// Independent tapered middlegame/endgame evaluation tables (from White's perspective,
// indexed with rank 8 = index 0..7? No, we'll flip sq ^= 56 for White so tables read
// naturally top-to-bottom rank 8 -> rank 1, and directly use sq for Black!).
constexpr int MG_VALUE[PIECE_TYPE_NB] = {82, 337, 365, 477, 1025, 0};
constexpr int EG_VALUE[PIECE_TYPE_NB] = {94, 281, 297, 512, 936, 0};
constexpr int PHASE_INC[PIECE_TYPE_NB] = {0, 1, 1, 2, 4, 0};

constexpr int MG_PAWN_PST[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
     90, 110,  85,  80,  80,  85, 110,  90,
      8,  14,  28,  44,  44,  28,  14,   8,
     -4,   6,  14,  26,  26,  14,   6,  -4,
     -8,   0,  10,  22,  22,  10,   0,  -8,
    -12,  -4,   2,   8,   8,   2,  -4, -12,
    -14,  -8,  -6, -16, -16,  -6,  -8, -14,
      0,   0,   0,   0,   0,   0,   0,   0
};

constexpr int EG_PAWN_PST[64] = {
      0,   0,   0,   0,   0,   0,   0,   0,
    170, 165, 160, 155, 155, 160, 165, 170,
     90,  88,  82,  76,  76,  82,  88,  90,
     48,  42,  36,  32,  32,  36,  42,  48,
     22,  18,  14,  10,  10,  14,  18,  22,
      8,   4,   2,   0,   0,   2,   4,   8,
      6,   4,   2,   0,   0,   2,   4,   6,
      0,   0,   0,   0,   0,   0,   0,   0
};

constexpr int MG_KNIGHT_PST[64] = {
    -50, -36, -28, -24, -24, -28, -36, -50,
    -32, -16,   4,  12,  12,   4, -16, -32,
    -24,   6,  24,  30,  30,  24,   6, -24,
    -16,  12,  24,  34,  34,  24,  12, -16,
    -16,   8,  18,  26,  26,  18,   8, -16,
    -24,   0,  14,  18,  18,  14,   0, -24,
    -32, -14,  -2,   4,   4,  -2, -14, -32,
    -48, -30, -20, -14, -14, -20, -30, -48
};

constexpr int EG_KNIGHT_PST[64] = {
    -40, -26, -18, -14, -14, -18, -26, -40,
    -24, -10,   0,   8,   8,   0, -10, -24,
    -16,  -2,  12,  18,  18,  12,  -2, -16,
    -12,   4,  16,  24,  24,  16,   4, -12,
    -12,   4,  16,  24,  24,  16,   4, -12,
    -16,  -2,  12,  16,  16,  12,  -2, -16,
    -24, -10,  -2,   2,   2,  -2, -10, -24,
    -40, -26, -18, -14, -14, -18, -26, -40
};

constexpr int MG_BISHOP_PST[64] = {
    -20, -12, -10, -10, -10, -10, -12, -20,
    -10,   6,   4,   8,   8,   4,   6, -10,
     -8,  10,  14,  16,  16,  14,  10,  -8,
     -6,  12,  12,  20,  20,  12,  12,  -6,
     -6,   8,  16,  18,  18,  16,   8,  -6,
     -8,  14,  12,  12,  12,  12,  14,  -8,
    -10,  16,   6,   6,   6,   6,  16, -10,
    -20, -12, -12, -10, -10, -12, -12, -20
};

constexpr int EG_BISHOP_PST[64] = {
    -16, -10,  -6,  -6,  -6,  -6, -10, -16,
     -8,   0,   2,   4,   4,   2,   0,  -8,
     -6,   2,   8,  10,  10,   8,   2,  -6,
     -4,   4,  10,  14,  14,  10,   4,  -4,
     -4,   4,  10,  14,  14,  10,   4,  -4,
     -6,   2,   8,  10,  10,   8,   2,  -6,
     -8,   0,   2,   4,   4,   2,   0,  -8,
    -16, -10,  -6,  -6,  -6,  -6, -10, -16
};

constexpr int MG_ROOK_PST[64] = {
      8,  12,  14,  18,  18,  14,  12,   8,
     16,  22,  24,  28,  28,  24,  22,  16,
     -4,   2,   4,   8,   8,   4,   2,  -4,
     -8,   0,   2,   6,   6,   2,   0,  -8,
    -10,  -2,   0,   4,   4,   0,  -2, -10,
    -10,  -2,   0,   4,   4,   0,  -2, -10,
    -10,  -2,   2,   6,   6,   2,  -2, -10,
     -6,   0,   6,  12,  12,   6,   0,  -6
};

constexpr int EG_ROOK_PST[64] = {
     10,  12,  14,  14,  14,  14,  12,  10,
     12,  14,  16,  16,  16,  16,  14,  12,
      4,   6,   8,   8,   8,   8,   6,   4,
      0,   2,   4,   4,   4,   4,   2,   0,
     -2,   0,   2,   2,   2,   2,   0,  -2,
     -4,  -2,   0,   0,   0,   0,  -2,  -4,
     -6,  -4,  -2,  -2,  -2,  -2,  -4,  -6,
     -6,  -4,  -2,  -2,  -2,  -2,  -4,  -6
};

constexpr int MG_QUEEN_PST[64] = {
    -18, -10,  -8,  -4,  -4,  -8, -10, -18,
    -10,   0,   4,   4,   4,   4,   0, -10,
     -8,   4,   6,   8,   8,   6,   4,  -8,
     -4,   4,   6,   8,   8,   6,   4,  -4,
     -4,   2,   6,   8,   8,   6,   2,  -4,
     -8,   4,   4,   4,   4,   4,   4,  -8,
    -10,   0,   4,   4,   4,   4,   0, -10,
    -18, -10,  -8,  -4,  -4,  -8, -10, -18
};

constexpr int EG_QUEEN_PST[64] = {
    -24, -14, -10,  -8,  -8, -10, -14, -24,
    -14,  -4,   0,   4,   4,   0,  -4, -14,
    -10,   0,   8,  10,  10,   8,   0, -10,
     -8,   4,  10,  16,  16,  10,   4,  -8,
     -8,   4,  10,  16,  16,  10,   4,  -8,
    -10,   0,   8,  10,  10,   8,   0, -10,
    -14,  -4,   0,   4,   4,   0,  -4, -14,
    -24, -14, -10,  -8,  -8, -10, -14, -24
};

constexpr int MG_KING_PST[64] = {
    -48, -40, -40, -48, -48, -40, -40, -48,
    -40, -32, -32, -40, -40, -32, -32, -40,
    -32, -24, -24, -32, -32, -24, -24, -32,
    -24, -18, -18, -24, -24, -18, -18, -24,
    -16, -12, -12, -16, -16, -12, -12, -16,
     -8,  -6,  -8, -12, -12,  -8,  -6,  -8,
     14,  16,  -2,  -8,  -8,  -2,  16,  14,
     18,  28,  10,  -4,  -4,   6,  30,  20
};

constexpr int EG_KING_PST[64] = {
    -44, -26, -18, -14, -14, -18, -26, -44,
    -26,  -8,   4,   8,   8,   4,  -8, -26,
    -18,   4,  18,  24,  24,  18,   4, -18,
    -14,   8,  24,  34,  34,  24,   8, -14,
    -14,   8,  24,  34,  34,  24,   8, -14,
    -18,   4,  18,  24,  24,  18,   4, -18,
    -26,  -8,   4,   8,   8,   4,  -8, -26,
    -44, -26, -18, -14, -14, -18, -26, -44
};

constexpr const int* MG_PST[PIECE_TYPE_NB] = {
    MG_PAWN_PST, MG_KNIGHT_PST, MG_BISHOP_PST, MG_ROOK_PST, MG_QUEEN_PST, MG_KING_PST
};
constexpr const int* EG_PST[PIECE_TYPE_NB] = {
    EG_PAWN_PST, EG_KNIGHT_PST, EG_BISHOP_PST, EG_ROOK_PST, EG_QUEEN_PST, EG_KING_PST
};

constexpr int PASSED_PAWN_BONUS_MG[8] = {0, 4, 8, 18, 34, 62, 100, 0};
constexpr int PASSED_PAWN_BONUS_EG[8] = {0, 10, 18, 36, 68, 118, 185, 0};

constexpr int KNIGHT_MOBILITY[9] = {-22, -12, -4, 2, 8, 12, 16, 19, 22};
constexpr int BISHOP_MOBILITY[14] = {-24, -14, -6, 0, 6, 11, 15, 19, 22, 25, 27, 29, 30, 31};
constexpr int ROOK_MOBILITY_MG[15] = {-18, -10, -5, -1, 2, 5, 8, 10, 12, 14, 16, 17, 18, 19, 20};
constexpr int ROOK_MOBILITY_EG[15] = {-22, -12, -6,  0, 5, 9, 13, 17, 20, 23, 25, 27, 28, 29, 30};

inline int pst_index(Color c, Square s) {
    return (c == WHITE) ? static_cast<int>(flip_rank(s)) : static_cast<int>(s);
}

}  // namespace

int piece_value(PieceType pt) {
    if (pt < 0 || pt >= PIECE_TYPE_NB) return 0;
    return (MG_VALUE[pt] + EG_VALUE[pt]) / 2;
}

int game_phase(const Position& pos) {
    int phase = 0;
    for (int pt = KNIGHT; pt <= QUEEN; ++pt) {
        phase += popcount(pos.pieces(PieceType(pt))) * PHASE_INC[pt];
    }
    return std::min(phase, 24);
}

Score evaluate_handcrafted(const Position& pos) {
    int mg[COLOR_NB] = {0, 0};
    int eg[COLOR_NB] = {0, 0};
    int phase = 0;

    Bitboard occ = pos.occupancy();
    Bitboard pawns[COLOR_NB] = {pos.pieces(WHITE, PAWN), pos.pieces(BLACK, PAWN)};
    Bitboard pawn_att[COLOR_NB] = {
        bitboards::pawn_attacks_bb(WHITE, pawns[WHITE]),
        bitboards::pawn_attacks_bb(BLACK, pawns[BLACK])
    };

    for (int ci = 0; ci < COLOR_NB; ++ci) {
        Color c = Color(ci);
        Color them = ~c;
        Bitboard friendly = pos.occupancy(c);
        Bitboard safe_squares = ~friendly & ~pawn_att[them];

        for (int pti = 0; pti < PIECE_TYPE_NB; ++pti) {
            PieceType pt = PieceType(pti);
            Bitboard bb = pos.pieces(c, pt);
            while (bb) {
                Square s = pop_lsb(bb);
                int idx = pst_index(c, s);
                mg[c] += MG_VALUE[pt] + MG_PST[pt][idx];
                eg[c] += EG_VALUE[pt] + EG_PST[pt][idx];
                phase += PHASE_INC[pt];

                if (pt == PAWN) {
                    int f = file_of(s);
                    int rr = relative_rank(c, rank_of(s));
                    // Passed pawn
                    if (!(bitboards::passed_pawn_mask[c][s] & pawns[them])) {
                        mg[c] += PASSED_PAWN_BONUS_MG[rr];
                        eg[c] += PASSED_PAWN_BONUS_EG[rr];
                    }
                    // Isolated pawn
                    if (!(bitboards::adjacent_files_mask[f] & pawns[c])) {
                        mg[c] -= 12;
                        eg[c] -= 14;
                    }
                    // Doubled pawn
                    if (popcount(file_bb(f) & pawns[c]) > 1) {
                        mg[c] -= 10;
                        eg[c] -= 12;
                    }
                } else if (pt == KNIGHT) {
                    int mob = popcount(bitboards::knight_attacks(s) & safe_squares);
                    mg[c] += KNIGHT_MOBILITY[mob];
                    eg[c] += KNIGHT_MOBILITY[mob];
                } else if (pt == BISHOP) {
                    int mob = popcount(bitboards::bishop_attacks(s, occ) & safe_squares);
                    mg[c] += BISHOP_MOBILITY[mob];
                    eg[c] += BISHOP_MOBILITY[mob];
                } else if (pt == ROOK) {
                    int mob = popcount(bitboards::rook_attacks(s, occ) & safe_squares);
                    mg[c] += ROOK_MOBILITY_MG[mob];
                    eg[c] += ROOK_MOBILITY_EG[mob];

                    Bitboard fb = file_bb(file_of(s));
                    if (!(fb & pawns[c])) {
                        if (!(fb & pawns[them])) {
                            mg[c] += 22;
                            eg[c] += 12;
                        } else {
                            mg[c] += 11;
                            eg[c] += 6;
                        }
                    }
                }
            }
        }

        // Bishop pair bonus
        if (popcount(pos.pieces(c, BISHOP)) >= 2) {
            mg[c] += 28;
            eg[c] += 44;
        }

        // Basic king pawn shield (middlegame)
        Square ksq = pos.king_square(c);
        int kf = file_of(ksq);
        int kr = rank_of(ksq);
        int shield_r = (c == WHITE) ? kr + 1 : kr - 1;
        if (shield_r >= 0 && shield_r < 8 && relative_rank(c, kr) <= 1) {
            for (int df = -1; df <= 1; ++df) {
                int f = kf + df;
                if (f >= 0 && f < 8) {
                    if (pawns[c] & square_bb(make_square(f, shield_r))) {
                        mg[c] += 12;
                    } else if (!(file_bb(f) & pawns[c])) {
                        mg[c] -= 18;
                    }
                }
            }
        }
    }

    phase = std::min(phase, 24);
    int mg_score = mg[WHITE] - mg[BLACK];
    int eg_score = eg[WHITE] - eg[BLACK];
    int tapered = (mg_score * phase + eg_score * (24 - phase)) / 24;

    // Small tempo bonus for side to move
    constexpr int TEMPO = 10;
    return static_cast<Score>(pos.side_to_move() == WHITE ? (tapered + TEMPO) : (-tapered + TEMPO));
}

Score evaluate(const Position& pos,
               const nnue::Network* nnue_net,
               const nnue::AccumulatorStack* acc_stack,
               bool use_nnue) {
    if (use_nnue && nnue_net && nnue_net->is_loaded()) {
        if (acc_stack && acc_stack->is_valid() && acc_stack->network() == nnue_net) {
            return nnue_net->evaluate(acc_stack->current(), pos.side_to_move());
        }
        return nnue_net->evaluate_fresh(pos);
    }
    return evaluate_handcrafted(pos);
}

}  // namespace waterfish::eval
