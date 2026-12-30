#include "waterfish/evaluation.h"

#include <algorithm>
#include <cstdlib>
#include "waterfish/bitboard.h"

namespace waterfish::eval {

namespace {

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

constexpr int PASSED_PAWN_BONUS_MG[8] = {0, 4, 8, 18, 36, 66, 108, 0};
constexpr int PASSED_PAWN_BONUS_EG[8] = {0, 10, 20, 38, 72, 126, 200, 0};

constexpr int KNIGHT_MOBILITY[9] = {-22, -12, -4, 2, 8, 12, 16, 19, 22};
constexpr int BISHOP_MOBILITY[14] = {-24, -14, -6, 0, 6, 11, 15, 19, 22, 25, 27, 29, 30, 31};
constexpr int ROOK_MOBILITY_MG[15] = {-18, -10, -5, -1, 2, 5, 8, 10, 12, 14, 16, 17, 18, 19, 20};
constexpr int ROOK_MOBILITY_EG[15] = {-22, -12, -6,  0, 5, 9, 13, 17, 20, 23, 25, 27, 28, 29, 30};
constexpr int QUEEN_MOBILITY_MG[28] = {
    -20, -14, -10, -6, -3, 0, 2, 4, 6, 8, 9, 11, 12, 13,
     14,  15,  16, 16, 17, 17, 18, 18, 19, 19, 20, 20, 20, 20
};
constexpr int QUEEN_MOBILITY_EG[28] = {
    -24, -16, -12, -8, -4, 0, 3, 6, 9, 11, 13, 15, 17, 19,
     20,  22,  23, 24, 25, 26, 27, 28, 29, 29, 30, 30, 30, 30
};

// King-ring attack weights per piece type
constexpr int ATTACK_WEIGHT[PIECE_TYPE_NB] = {0, 2, 2, 3, 5, 0};

// Light/dark square masks
constexpr Bitboard LIGHT_SQUARES_BB = 0x55AA55AA55AA55AAULL;
constexpr Bitboard DARK_SQUARES_BB = 0xAA55AA55AA55AA55ULL;

inline int pst_index(Color c, Square s) {
    return (c == WHITE) ? static_cast<int>(flip_rank(s)) : static_cast<int>(s);
}

inline int chebyshev_dist(Square a, Square b) {
    int df = std::abs(file_of(a) - file_of(b));
    int dr = std::abs(rank_of(a) - rank_of(b));
    return std::max(df, dr);
}

inline int manhattan_dist(Square a, Square b) {
    return std::abs(file_of(a) - file_of(b)) + std::abs(rank_of(a) - rank_of(b));
}

inline int center_manhattan(Square s) {
    int f = file_of(s);
    int r = rank_of(s);
    int df = std::max(3 - f, f - 4);
    int dr = std::max(3 - r, r - 4);
    return df + dr;
}

inline bool is_light_square(Square s) {
    return ((file_of(s) + rank_of(s)) & 1) != 0;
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
    Square king_sq[COLOR_NB] = {pos.king_square(WHITE), pos.king_square(BLACK)};
    Bitboard king_zone[COLOR_NB] = {
        bitboards::king_attacks(king_sq[WHITE]) | square_bb(king_sq[WHITE]),
        bitboards::king_attacks(king_sq[BLACK]) | square_bb(king_sq[BLACK])
    };
    int attack_units[COLOR_NB] = {0, 0}; // attack_units[c] = danger against king of color c
    int attacker_count[COLOR_NB] = {0, 0};

    // Expand enemy king zone slightly toward the front rank for better attack evaluation
    if (rank_of(king_sq[WHITE]) <= 6) {
        king_zone[WHITE] |= shift_north(king_zone[WHITE]);
    }
    if (rank_of(king_sq[BLACK]) >= 1) {
        king_zone[BLACK] |= shift_south(king_zone[BLACK]);
    }

    for (int ci = 0; ci < COLOR_NB; ++ci) {
        Color c = Color(ci);
        Color them = ~c;
        Bitboard friendly = pos.occupancy(c);
        Bitboard safe_squares = ~friendly & ~pawn_att[them];
        Bitboard enemy_kz = king_zone[them];
        int push = pawn_push(c);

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
                    int r = rank_of(s);
                    int rr = relative_rank(c, r);
                    Bitboard sq_b = square_bb(s);

                    // Pawn phalanx / connected support
                    if (pawn_att[c] & sq_b) {
                        mg[c] += 6 + rr;
                        eg[c] += 6 + rr * 2;
                    }
                    if (bitboards::adjacent_files_mask[f] & rank_bb(r) & pawns[c]) {
                        mg[c] += 5;
                        eg[c] += 6;
                    }

                    // Passed pawn evaluation (with protection, connection, blockage, king proximity)
                    if (!(bitboards::passed_pawn_mask[c][s] & pawns[them])) {
                        int p_mg = PASSED_PAWN_BONUS_MG[rr];
                        int p_eg = PASSED_PAWN_BONUS_EG[rr];

                        // Protected passed pawn
                        if (pawn_att[c] & sq_b) {
                            p_mg = (p_mg * 5) / 4;
                            p_eg = (p_eg * 5) / 4;
                        }
                        // Connected passed pawn (adjacent file friendly pawn on same/behind/ahead rank)
                        if (bitboards::adjacent_files_mask[f] & pawns[c]) {
                            Bitboard near_mask_r = (r > 0 ? rank_bb(r - 1) : 0) | rank_bb(r) |
                                                   (r < 7 ? rank_bb(r + 1) : 0);
                            if (bitboards::adjacent_files_mask[f] & near_mask_r & pawns[c]) {
                                p_mg += 8 + rr * 2;
                                p_eg += 12 + rr * 4;
                            }
                        }

                        // Stop square blocked by opponent piece?
                        Square ahead = Square(static_cast<int>(s) + push);
                        if (is_ok(ahead) && pos.piece_on(ahead) == NO_PIECE) {
                            p_mg += 4 + rr * 2;
                            p_eg += 8 + rr * 4;
                        } else if (is_ok(ahead) && piece_color(pos.piece_on(ahead)) == them) {
                            p_eg = (p_eg * 3) / 4;
                        }

                        // Endgame king proximity to passed pawn (crucial for Rook & Pawn endings)
                        if (rr >= 3 && is_ok(ahead)) {
                            p_eg += chebyshev_dist(king_sq[them], ahead) * (rr * 2);
                            p_eg -= chebyshev_dist(king_sq[c], ahead) * rr;
                        }

                        // Rule of the Square: unstoppable passer when opponent has no non-pawn pieces
                        // Kept strictly below Queen value so engine ALWAYS prefers promoting over stalling!
                        if (!pos.has_non_pawn_material(them) && rr >= 2) {
                            Square promo_sq = make_square(f, c == WHITE ? 7 : 0);
                            int dist_pawn = 7 - rr - (rr == 1 ? 1 : 0);
                            int dist_king = chebyshev_dist(king_sq[them], promo_sq);
                            if (pos.side_to_move() != c) --dist_king;
                            if (dist_pawn < dist_king) {
                                p_eg += 240 + rr * 18;
                            }
                        }

                        mg[c] += p_mg;
                        eg[c] += p_eg;
                    }

                    // Isolated pawn
                    if (!(bitboards::adjacent_files_mask[f] & pawns[c])) {
                        mg[c] -= 13;
                        eg[c] -= 15;
                    }
                    // Doubled pawn
                    if (popcount(file_bb(f) & pawns[c]) > 1) {
                        mg[c] -= 11;
                        eg[c] -= 13;
                    }
                } else if (pt == KNIGHT) {
                    Bitboard att = bitboards::knight_attacks(s);
                    int mob = popcount(att & safe_squares);
                    mg[c] += KNIGHT_MOBILITY[mob];
                    eg[c] += KNIGHT_MOBILITY[mob];

                    // Outpost bonus: ranks 4..6, supported by friendly pawn, safe from enemy pawns
                    int rr = relative_rank(c, rank_of(s));
                    if (rr >= 3 && rr <= 5) {
                        Bitboard adj_ahead = bitboards::passed_pawn_mask[c][s] & bitboards::adjacent_files_mask[file_of(s)];
                        if (!(adj_ahead & pawns[them])) {
                            if (pawn_att[c] & square_bb(s)) {
                                mg[c] += 26;
                                eg[c] += 18;
                            } else {
                                mg[c] += 10;
                                eg[c] += 6;
                            }
                        }
                    }

                    if (att & enemy_kz) {
                        ++attacker_count[them];
                        attack_units[them] += ATTACK_WEIGHT[KNIGHT];
                    }
                } else if (pt == BISHOP) {
                    Bitboard att = bitboards::bishop_attacks(s, occ);
                    int mob = popcount(att & safe_squares);
                    mg[c] += BISHOP_MOBILITY[mob];
                    eg[c] += BISHOP_MOBILITY[mob];

                    // Bad bishop penalty (friendly pawns sitting on same square color)
                    Bitboard same_color = is_light_square(s) ? LIGHT_SQUARES_BB : DARK_SQUARES_BB;
                    int blocked_pawns = popcount(pawns[c] & same_color);
                    if (blocked_pawns > 3) {
                        int pen = (blocked_pawns - 3) * 4;
                        mg[c] -= pen;
                        eg[c] -= pen;
                    }

                    if (att & enemy_kz) {
                        ++attacker_count[them];
                        attack_units[them] += ATTACK_WEIGHT[BISHOP];
                    }
                } else if (pt == ROOK) {
                    Bitboard att = bitboards::rook_attacks(s, occ);
                    int mob = popcount(att & safe_squares);
                    mg[c] += ROOK_MOBILITY_MG[mob];
                    eg[c] += ROOK_MOBILITY_EG[mob];

                    int f = file_of(s);
                    int rr = relative_rank(c, rank_of(s));
                    Bitboard fb = file_bb(f);
                    if (!(fb & pawns[c])) {
                        if (!(fb & pawns[them])) {
                            mg[c] += 24;
                            eg[c] += 14;
                        } else {
                            mg[c] += 12;
                            eg[c] += 7;
                        }
                    }

                    // Rook on 7th rank
                    if (rr == 6) {
                        int enemy_k_rr = relative_rank(c, rank_of(king_sq[them]));
                        Bitboard rank7 = rank_bb(rank_of(s));
                        if (enemy_k_rr == 7 || (rank7 & pawns[them])) {
                            mg[c] += 24;
                            eg[c] += 36;
                        } else {
                            mg[c] += 12;
                            eg[c] += 18;
                        }
                    }

                    // Doubled / battery rooks on same open/semi-open file
                    if (popcount(fb & pos.pieces(c, ROOK)) >= 2) {
                        mg[c] += 8;
                        eg[c] += 6;
                    }

                    if (att & enemy_kz) {
                        ++attacker_count[them];
                        attack_units[them] += ATTACK_WEIGHT[ROOK];
                    }
                } else if (pt == QUEEN) {
                    Bitboard att = bitboards::queen_attacks(s, occ);
                    int mob = std::min(27, popcount(att & safe_squares));
                    mg[c] += QUEEN_MOBILITY_MG[mob];
                    eg[c] += QUEEN_MOBILITY_EG[mob];

                    if (att & enemy_kz) {
                        ++attacker_count[them];
                        attack_units[them] += ATTACK_WEIGHT[QUEEN];
                    }
                }
            }
        }

        // Bishop pair bonus
        if (popcount(pos.pieces(c, BISHOP)) >= 2) {
            mg[c] += 30;
            eg[c] += 48;
        }

        // King pawn shield & open files near king (middlegame)
        Square ksq = king_sq[c];
        int kf = file_of(ksq);
        int kr = rank_of(ksq);
        int shield_r = (c == WHITE) ? kr + 1 : kr - 1;
        if (shield_r >= 0 && shield_r < 8 && relative_rank(c, kr) <= 1) {
            for (int df = -1; df <= 1; ++df) {
                int f = kf + df;
                if (f >= 0 && f < 8) {
                    if (pawns[c] & square_bb(make_square(f, shield_r))) {
                        mg[c] += 13;
                    } else if (!(file_bb(f) & pawns[c])) {
                        mg[c] -= 20;
                    }
                    // Penalty for enemy pawn storm near castled king
                    Bitboard enemy_f = file_bb(f) & pawns[them];
                    if (enemy_f) {
                        Square ep = (c == WHITE) ? lsb(enemy_f) : msb(enemy_f);
                        int dist_from_us = relative_rank(c, rank_of(ep));
                        if (dist_from_us <= 3) {
                            mg[c] -= (4 - dist_from_us) * 8;
                        }
                    }
                }
            }
        }
    }

    // Apply non-linear King Safety Attack Zone penalties (middlegame weighted)
    for (int ci = 0; ci < COLOR_NB; ++ci) {
        Color victim = Color(ci);
        Color attacker = ~victim;
        if (attacker_count[victim] >= 2) {
            int w = attack_units[victim];
            if (pos.pieces(attacker, QUEEN)) w += 3;
            int danger = std::min(420, (w * w * 3) / 4);
            mg[victim] -= danger;
        }
    }

    phase = std::min(phase, 24);
    int mg_score = mg[WHITE] - mg[BLACK];
    int eg_score = eg[WHITE] - eg[BLACK];
    int tapered = (mg_score * phase + eg_score * (24 - phase)) / 24;

    // Endgame scaling: opposite-colored bishops are notoriously drawish
    if (phase <= 2) {
        int wn = popcount(pos.pieces(WHITE, KNIGHT));
        int bn = popcount(pos.pieces(BLACK, KNIGHT));
        int wb = popcount(pos.pieces(WHITE, BISHOP));
        int bb = popcount(pos.pieces(BLACK, BISHOP));
        if (wn == 0 && bn == 0 && wb == 1 && bb == 1) {
            bool w_light = is_light_square(lsb(pos.pieces(WHITE, BISHOP)));
            bool b_light = is_light_square(lsb(pos.pieces(BLACK, BISHOP)));
            if (w_light != b_light) {
                tapered = (tapered * 55) / 100;
            }
        }
    }

    // Mop-up evaluation in winning endgames (drives lone enemy king to corner to convert mates cleanly)
    if (phase <= 8 && std::abs(tapered) >= 420) {
        Color winner = (tapered > 0) ? WHITE : BLACK;
        Color loser = ~winner;
        if (!pawns[loser] || !pos.has_non_pawn_material(loser)) {
            int mop = center_manhattan(king_sq[loser]) * 10 +
                      (14 - manhattan_dist(king_sq[winner], king_sq[loser])) * 6;
            tapered += (winner == WHITE) ? mop : -mop;
        }
    }

    // Small tempo bonus for side to move
    constexpr int TEMPO = 12;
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
