#pragma once

#include <cstdint>
#include <string>
#include "waterfish/types.h"

namespace waterfish {

enum MoveFlag : uint16_t {
    MF_QUIET = 0,
    MF_DOUBLE_PUSH = 1,
    MF_KING_CASTLE = 2,
    MF_QUEEN_CASTLE = 3,
    MF_CAPTURE = 4,
    MF_EP_CAPTURE = 5,
    MF_PROMO_N = 8,
    MF_PROMO_B = 9,
    MF_PROMO_R = 10,
    MF_PROMO_Q = 11,
    MF_PROMO_CAP_N = 12,
    MF_PROMO_CAP_B = 13,
    MF_PROMO_CAP_R = 14,
    MF_PROMO_CAP_Q = 15
};

// Compact 16-bit move encoding:
//   bits  0..5 : from square
//   bits  6..11: to square
//   bits 12..15: flags
class Move {
public:
    constexpr Move() = default;
    constexpr explicit Move(uint16_t raw) : data_(raw) {}
    constexpr Move(Square from, Square to, MoveFlag flag = MF_QUIET)
        : data_(static_cast<uint16_t>(
              static_cast<uint16_t>(from) |
              (static_cast<uint16_t>(to) << 6) |
              (static_cast<uint16_t>(flag) << 12))) {}

    constexpr Square from() const { return Square(data_ & 0x3F); }
    constexpr Square to() const { return Square((data_ >> 6) & 0x3F); }
    constexpr MoveFlag flags() const { return MoveFlag((data_ >> 12) & 0x0F); }
    constexpr uint16_t raw() const { return data_; }

    constexpr bool is_none() const { return data_ == 0; }
    constexpr explicit operator bool() const { return data_ != 0; }
    constexpr bool is_capture() const { return (flags() & 4) != 0; }
    constexpr bool is_promotion() const { return (flags() & 8) != 0; }
    constexpr bool is_en_passant() const { return flags() == MF_EP_CAPTURE; }
    constexpr bool is_castle() const {
        return flags() == MF_KING_CASTLE || flags() == MF_QUEEN_CASTLE;
    }
    constexpr bool is_double_push() const { return flags() == MF_DOUBLE_PUSH; }

    constexpr PieceType promo_type() const {
        return is_promotion() ? PieceType(KNIGHT + (flags() & 3)) : NO_PIECE_TYPE;
    }

    constexpr bool operator==(const Move& other) const { return data_ == other.data_; }
    constexpr bool operator!=(const Move& other) const { return data_ != other.data_; }

    std::string to_uci() const;

private:
    uint16_t data_ = 0;
};

inline constexpr Move MOVE_NONE = Move(0);

struct ScoredMove {
    Move move = MOVE_NONE;
    int32_t score = 0;
};

class MoveList {
public:
    void clear() { count_ = 0; }
    void push_back(Move m) { moves_[count_++] = m; }
    int size() const { return count_; }
    bool empty() const { return count_ == 0; }
    Move operator[](int idx) const { return moves_[idx]; }
    Move& operator[](int idx) { return moves_[idx]; }
    Move* begin() { return moves_; }
    Move* end() { return moves_ + count_; }
    const Move* begin() const { return moves_; }
    const Move* end() const { return moves_ + count_; }

    bool contains(Move m) const {
        for (int i = 0; i < count_; ++i) {
            if (moves_[i] == m) return true;
        }
        return false;
    }

private:
    Move moves_[MAX_MOVES];
    int count_ = 0;
};

}  // namespace waterfish
