#pragma once

#include <cstdint>
#include <string>

namespace waterfish {

using Bitboard = uint64_t;
using Key = uint64_t;
using Score = int32_t;
using Depth = int32_t;

inline constexpr int MAX_PLY = 128;
inline constexpr int MAX_MOVES = 256;
inline constexpr int MAX_GAME_PLY = 1024;

inline constexpr Score SCORE_ZERO = 0;
inline constexpr Score SCORE_DRAW = 0;
inline constexpr Score SCORE_INFINITE = 32000;
inline constexpr Score SCORE_NONE = 32001;
inline constexpr Score SCORE_MATE = 31000;
inline constexpr Score SCORE_MATE_IN_MAX = SCORE_MATE - MAX_PLY;
inline constexpr Score SCORE_MATED_IN_MAX = -SCORE_MATE + MAX_PLY;

inline constexpr Score mate_in(int ply) { return SCORE_MATE - ply; }
inline constexpr Score mated_in(int ply) { return -SCORE_MATE + ply; }
inline constexpr bool is_mate_score(Score s) {
    return (s >= SCORE_MATE_IN_MAX && s <= SCORE_MATE) ||
           (s <= SCORE_MATED_IN_MAX && s >= -SCORE_MATE);
}

enum Color : int8_t {
    WHITE = 0,
    BLACK = 1,
    COLOR_NB = 2
};

constexpr Color operator~(Color c) { return Color(c ^ 1); }

enum PieceType : int8_t {
    PAWN = 0,
    KNIGHT = 1,
    BISHOP = 2,
    ROOK = 3,
    QUEEN = 4,
    KING = 5,
    PIECE_TYPE_NB = 6,
    NO_PIECE_TYPE = 7
};

enum Piece : int8_t {
    W_PAWN = 0, W_KNIGHT = 1, W_BISHOP = 2, W_ROOK = 3, W_QUEEN = 4, W_KING = 5,
    B_PAWN = 6, B_KNIGHT = 7, B_BISHOP = 8, B_ROOK = 9, B_QUEEN = 10, B_KING = 11,
    PIECE_NB = 12,
    NO_PIECE = 12
};

constexpr Piece make_piece(Color c, PieceType pt) {
    return Piece(c * 6 + pt);
}

constexpr Color piece_color(Piece p) {
    return Color(p / 6);
}

constexpr PieceType piece_type(Piece p) {
    return (p == NO_PIECE) ? NO_PIECE_TYPE : PieceType(p % 6);
}

enum Square : int8_t {
    SQ_A1 = 0, SQ_B1, SQ_C1, SQ_D1, SQ_E1, SQ_F1, SQ_G1, SQ_H1,
    SQ_A2, SQ_B2, SQ_C2, SQ_D2, SQ_E2, SQ_F2, SQ_G2, SQ_H2,
    SQ_A3, SQ_B3, SQ_C3, SQ_D3, SQ_E3, SQ_F3, SQ_G3, SQ_H3,
    SQ_A4, SQ_B4, SQ_C4, SQ_D4, SQ_E4, SQ_F4, SQ_G4, SQ_H4,
    SQ_A5, SQ_B5, SQ_C5, SQ_D5, SQ_E5, SQ_F5, SQ_G5, SQ_H5,
    SQ_A6, SQ_B6, SQ_C6, SQ_D6, SQ_E6, SQ_F6, SQ_G6, SQ_H6,
    SQ_A7, SQ_B7, SQ_C7, SQ_D7, SQ_E7, SQ_F7, SQ_G7, SQ_H7,
    SQ_A8, SQ_B8, SQ_C8, SQ_D8, SQ_E8, SQ_F8, SQ_G8, SQ_H8,
    SQ_NONE = 64,
    SQUARE_NB = 64
};

constexpr Square make_square(int file, int rank) {
    return Square((rank << 3) | file);
}
constexpr int file_of(Square s) { return static_cast<int>(s) & 7; }
constexpr int rank_of(Square s) { return static_cast<int>(s) >> 3; }
constexpr Square flip_rank(Square s) { return Square(static_cast<int>(s) ^ 56); }
constexpr Square relative_square(Color c, Square s) {
    return (c == WHITE) ? s : flip_rank(s);
}
constexpr int relative_rank(Color c, int rank) {
    return (c == WHITE) ? rank : (7 - rank);
}
constexpr int pawn_push(Color c) { return (c == WHITE) ? 8 : -8; }
constexpr bool is_ok(Square s) { return s >= SQ_A1 && s <= SQ_H8; }

inline std::string square_to_string(Square s) {
    if (!is_ok(s)) return "-";
    std::string out(2, ' ');
    out[0] = static_cast<char>('a' + file_of(s));
    out[1] = static_cast<char>('1' + rank_of(s));
    return out;
}

inline Square string_to_square(const std::string& str) {
    if (str.size() != 2) return SQ_NONE;
    char f = str[0], r = str[1];
    if (f < 'a' || f > 'h' || r < '1' || r > '8') return SQ_NONE;
    return make_square(f - 'a', r - '1');
}

inline char piece_to_char(Piece p) {
    static constexpr char chars[] = "PNBRQKpnbrqk.";
    if (p < 0 || p > PIECE_NB) return '.';
    return chars[p];
}

inline Piece char_to_piece(char c) {
    switch (c) {
        case 'P': return W_PAWN;
        case 'N': return W_KNIGHT;
        case 'B': return W_BISHOP;
        case 'R': return W_ROOK;
        case 'Q': return W_QUEEN;
        case 'K': return W_KING;
        case 'p': return B_PAWN;
        case 'n': return B_KNIGHT;
        case 'b': return B_BISHOP;
        case 'r': return B_ROOK;
        case 'q': return B_QUEEN;
        case 'k': return B_KING;
        default: return NO_PIECE;
    }
}

enum CastlingRights : uint8_t {
    NO_CASTLING = 0,
    WHITE_OO = 1,
    WHITE_OOO = 2,
    BLACK_OO = 4,
    BLACK_OOO = 8,
    WHITE_CASTLING = WHITE_OO | WHITE_OOO,
    BLACK_CASTLING = BLACK_OO | BLACK_OOO,
    ALL_CASTLING = WHITE_CASTLING | BLACK_CASTLING
};

enum Bound : uint8_t {
    BOUND_NONE = 0,
    BOUND_UPPER = 1,
    BOUND_LOWER = 2,
    BOUND_EXACT = 3
};

inline constexpr const char* STARTPOS_FEN =
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

inline constexpr const char* ENGINE_NAME = "WATERFISH";
inline constexpr const char* ENGINE_VERSION = "0.3.0";
inline constexpr const char* ENGINE_AUTHOR = "WATERFISH Project";

}  // namespace waterfish
