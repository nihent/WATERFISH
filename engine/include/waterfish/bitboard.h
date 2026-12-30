#pragma once

#include <bit>
#include <cstdint>
#include "waterfish/types.h"

namespace waterfish {

constexpr Bitboard FILE_A_BB = 0x0101010101010101ULL;
constexpr Bitboard FILE_B_BB = FILE_A_BB << 1;
constexpr Bitboard FILE_C_BB = FILE_A_BB << 2;
constexpr Bitboard FILE_D_BB = FILE_A_BB << 3;
constexpr Bitboard FILE_E_BB = FILE_A_BB << 4;
constexpr Bitboard FILE_F_BB = FILE_A_BB << 5;
constexpr Bitboard FILE_G_BB = FILE_A_BB << 6;
constexpr Bitboard FILE_H_BB = FILE_A_BB << 7;

constexpr Bitboard RANK_1_BB = 0x00000000000000FFULL;
constexpr Bitboard RANK_2_BB = RANK_1_BB << 8;
constexpr Bitboard RANK_3_BB = RANK_1_BB << 16;
constexpr Bitboard RANK_4_BB = RANK_1_BB << 24;
constexpr Bitboard RANK_5_BB = RANK_1_BB << 32;
constexpr Bitboard RANK_6_BB = RANK_1_BB << 40;
constexpr Bitboard RANK_7_BB = RANK_1_BB << 48;
constexpr Bitboard RANK_8_BB = RANK_1_BB << 56;

constexpr Bitboard square_bb(Square s) {
    return 1ULL << static_cast<int>(s);
}
constexpr Bitboard file_bb(int f) { return FILE_A_BB << f; }
constexpr Bitboard rank_bb(int r) { return RANK_1_BB << (8 * r); }

inline int popcount(Bitboard b) { return std::popcount(b); }
inline Square lsb(Bitboard b) { return Square(std::countr_zero(b)); }
inline Square msb(Bitboard b) { return Square(63 - std::countl_zero(b)); }
inline Square pop_lsb(Bitboard& b) {
    Square s = lsb(b);
    b &= b - 1;
    return s;
}
inline bool more_than_one(Bitboard b) { return (b & (b - 1)) != 0; }

constexpr Bitboard shift_north(Bitboard b) { return b << 8; }
constexpr Bitboard shift_south(Bitboard b) { return b >> 8; }
constexpr Bitboard shift_east(Bitboard b) { return (b & ~FILE_H_BB) << 1; }
constexpr Bitboard shift_west(Bitboard b) { return (b & ~FILE_A_BB) >> 1; }
constexpr Bitboard shift_ne(Bitboard b) { return (b & ~FILE_H_BB) << 9; }
constexpr Bitboard shift_nw(Bitboard b) { return (b & ~FILE_A_BB) << 7; }
constexpr Bitboard shift_se(Bitboard b) { return (b & ~FILE_H_BB) >> 7; }
constexpr Bitboard shift_sw(Bitboard b) { return (b & ~FILE_A_BB) >> 9; }

namespace bitboards {

extern Bitboard pawn_attacks_table[COLOR_NB][SQUARE_NB];
extern Bitboard knight_attacks_table[SQUARE_NB];
extern Bitboard king_attacks_table[SQUARE_NB];
extern Bitboard between_table[SQUARE_NB][SQUARE_NB];
extern Bitboard line_table[SQUARE_NB][SQUARE_NB];
extern Bitboard passed_pawn_mask[COLOR_NB][SQUARE_NB];
extern Bitboard adjacent_files_mask[8];

struct Magic {
    Bitboard mask = 0;
    Bitboard magic = 0;
    Bitboard* attacks = nullptr;
    unsigned shift = 0;

    unsigned index(Bitboard occupied) const;
};

extern Magic rook_magics[SQUARE_NB];
extern Magic bishop_magics[SQUARE_NB];

// Safe to call multiple times; deterministic initialization.
void init();

inline Bitboard pawn_attacks(Color c, Square s) {
    return pawn_attacks_table[c][s];
}

inline Bitboard pawn_attacks_bb(Color c, Bitboard pawns) {
    return (c == WHITE) ? (shift_ne(pawns) | shift_nw(pawns))
                        : (shift_se(pawns) | shift_sw(pawns));
}

inline Bitboard knight_attacks(Square s) {
    return knight_attacks_table[s];
}

inline Bitboard king_attacks(Square s) {
    return king_attacks_table[s];
}

inline Bitboard bishop_attacks(Square s, Bitboard occupied) {
    const Magic& m = bishop_magics[s];
    return m.attacks[m.index(occupied)];
}

inline Bitboard rook_attacks(Square s, Bitboard occupied) {
    const Magic& m = rook_magics[s];
    return m.attacks[m.index(occupied)];
}

inline Bitboard queen_attacks(Square s, Bitboard occupied) {
    return bishop_attacks(s, occupied) | rook_attacks(s, occupied);
}

inline Bitboard between_bb(Square s1, Square s2) {
    return between_table[s1][s2];
}

inline Bitboard line_bb(Square s1, Square s2) {
    return line_table[s1][s2];
}

inline Bitboard attacks_bb(PieceType pt, Square s, Bitboard occupied) {
    switch (pt) {
        case KNIGHT: return knight_attacks(s);
        case BISHOP: return bishop_attacks(s, occupied);
        case ROOK:   return rook_attacks(s, occupied);
        case QUEEN:  return queen_attacks(s, occupied);
        case KING:   return king_attacks(s);
        default:     return 0;
    }
}

}  // namespace bitboards

}  // namespace waterfish
