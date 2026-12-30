#pragma once

#include <array>
#include <cstdint>
#include <string>
#include "waterfish/bitboard.h"
#include "waterfish/move.h"
#include "waterfish/types.h"

namespace waterfish {

struct StateInfo {
    Key hash_key = 0;
    Key pawn_key = 0;
    uint8_t castling_rights = 0;
    Square ep_square = SQ_NONE;
    uint16_t halfmove_clock = 0;
    uint16_t plies_from_null = 0;
    Piece captured_piece = NO_PIECE;
    Move last_move = MOVE_NONE;
    Bitboard checkers = 0;
    Bitboard pinned[COLOR_NB] = {0, 0};
};

// Lightweight observer hook for incremental NNUE accumulator updates.
// When attached to a Position during search, Position updates remain fast.
struct EvalObserver {
    virtual ~EvalObserver() = default;
    virtual void on_refresh(const class Position& pos) = 0;
    virtual void on_piece_add(Piece p, Square sq) = 0;
    virtual void on_piece_remove(Piece p, Square sq) = 0;
    virtual void on_push_state() = 0;
    virtual void on_pop_state() = 0;
};

class Position {
public:
    Position();

    // Sets position from FEN. Returns false and leaves previous state unchanged
    // if the FEN is syntactically or structurally invalid.
    bool set_fen(const std::string& fen, std::string* error = nullptr);
    std::string to_fen() const;
    std::string pretty() const;

    // Accessors
    Color side_to_move() const { return side_to_move_; }
    uint8_t castling_rights() const { return state().castling_rights; }
    Square ep_square() const { return state().ep_square; }
    uint16_t halfmove_clock() const { return state().halfmove_clock; }
    uint16_t fullmove_number() const { return fullmove_number_; }
    Key hash_key() const { return state().hash_key; }
    Key pawn_key() const { return state().pawn_key; }
    Bitboard checkers() const { return state().checkers; }
    bool in_check() const { return state().checkers != 0; }
    int game_ply() const { return history_size_ - 1; }
    Move last_move() const { return state().last_move; }
    Piece captured_piece() const { return state().captured_piece; }

    Piece piece_on(Square s) const { return board_[s]; }
    Bitboard pieces(Color c, PieceType pt) const { return piece_bb_[c][pt]; }
    Bitboard pieces(PieceType pt) const { return piece_bb_[WHITE][pt] | piece_bb_[BLACK][pt]; }
    Bitboard occupancy(Color c) const { return occ_[c]; }
    Bitboard occupancy() const { return occ_all_; }
    Square king_square(Color c) const { return king_sq_[c]; }
    Bitboard pinned(Color c) const { return state().pinned[c]; }

    // Attack queries
    Bitboard attackers_to(Square s, Bitboard occupied) const;
    Bitboard attackers_to(Square s) const { return attackers_to(s, occ_all_); }
    bool is_square_attacked(Square s, Color by) const;
    bool is_square_attacked(Square s, Color by, Bitboard occupied) const;

    // Move application / reversal
    void make_move(Move m);
    void unmake_move(Move m);
    void make_null_move();
    void unmake_null_move();

    // Parse UCI move string (e.g. "e2e4", "e7e8q"). Returns MOVE_NONE if illegal.
    Move parse_uci_move(const std::string& uci) const;

    // Draw / terminal helpers
    bool is_repetition(int count_needed = 2) const;
    bool is_threefold_repetition() const { return is_repetition(3); }
    bool is_fifty_move_draw() const { return state().halfmove_clock >= 100; }
    bool is_insufficient_material() const;
    bool is_draw() const;
    bool has_non_pawn_material(Color c) const;

    // Validation & recomputation (used in tests and FEN loading)
    Key compute_full_hash() const;
    Key compute_full_pawn_hash() const;
    bool verify_consistency(std::string* error = nullptr) const;

    // Static Exchange Evaluation (centipawn approximation for move ordering/pruning)
    int see(Move m) const;
    bool see_ge(Move m, int threshold) const;

    // Optional NNUE observer (not owned by Position)
    void set_observer(EvalObserver* obs) { observer_ = obs; }
    EvalObserver* observer() const { return observer_; }

private:
    explicit Position(bool) {}
    StateInfo& state() { return history_[history_size_ - 1]; }
    const StateInfo& state() const { return history_[history_size_ - 1]; }

    void clear();
    void put_piece(Piece p, Square s, bool notify = false);
    void remove_piece(Square s, bool notify = false);
    void move_piece(Square from, Square to, bool notify = false);
    void update_check_and_pins(StateInfo& st) const;
    bool is_valid_position(std::string* error) const;

    std::array<Piece, SQUARE_NB> board_{};
    Bitboard piece_bb_[COLOR_NB][PIECE_TYPE_NB]{};
    Bitboard occ_[COLOR_NB]{};
    Bitboard occ_all_ = 0;
    Square king_sq_[COLOR_NB] = {SQ_NONE, SQ_NONE};
    Color side_to_move_ = WHITE;
    uint16_t fullmove_number_ = 1;

    std::array<StateInfo, MAX_GAME_PLY + MAX_PLY> history_{};
    int history_size_ = 0;

    EvalObserver* observer_ = nullptr;
};

}  // namespace waterfish
