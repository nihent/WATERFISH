#include "waterfish/position.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include "waterfish/movegen.h"
#include "waterfish/zobrist.h"

namespace waterfish {

namespace {

// Precomputed castling-rights mask for each square:
// When any piece moves from or to sq, castling_rights &= castling_mask[sq].
constexpr std::array<uint8_t, SQUARE_NB> make_castling_mask() {
    std::array<uint8_t, SQUARE_NB> m{};
    m.fill(ALL_CASTLING);
    m[SQ_A1] &= ~WHITE_OOO;
    m[SQ_E1] &= ~WHITE_CASTLING;
    m[SQ_H1] &= ~WHITE_OO;
    m[SQ_A8] &= ~BLACK_OOO;
    m[SQ_E8] &= ~BLACK_CASTLING;
    m[SQ_H8] &= ~BLACK_OO;
    return m;
}

constexpr auto CASTLING_MASK = make_castling_mask();

constexpr int SEE_PIECE_VALUE[PIECE_TYPE_NB + 2] = {
    100, 320, 330, 500, 900, 20000, 0, 0
};

inline bool parse_uint(const std::string& s, int& out) {
    if (s.empty()) return false;
    long val = 0;
    for (char ch : s) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) return false;
        val = val * 10 + (ch - '0');
        if (val > 1000000) return false;
    }
    out = static_cast<int>(val);
    return true;
}

}  // namespace

Position::Position() {
    bitboards::init();
    zobrist::init();
    set_fen(STARTPOS_FEN);
}

void Position::clear() {
    board_.fill(NO_PIECE);
    for (int c = 0; c < COLOR_NB; ++c) {
        for (int pt = 0; pt < PIECE_TYPE_NB; ++pt) {
            piece_bb_[c][pt] = 0;
        }
        occ_[c] = 0;
        king_sq_[c] = SQ_NONE;
    }
    occ_all_ = 0;
    side_to_move_ = WHITE;
    fullmove_number_ = 1;
    history_size_ = 1;
    history_[0] = StateInfo{};
}

void Position::put_piece(Piece p, Square s, bool notify) {
    Color c = piece_color(p);
    PieceType pt = piece_type(p);
    Bitboard bb = square_bb(s);
    board_[s] = p;
    piece_bb_[c][pt] |= bb;
    occ_[c] |= bb;
    occ_all_ |= bb;
    if (pt == KING) king_sq_[c] = s;
    StateInfo& st = state();
    st.hash_key ^= zobrist::piece_keys[p][s];
    if (pt == PAWN) st.pawn_key ^= zobrist::piece_keys[p][s];
    if (notify && observer_) observer_->on_piece_add(p, s);
}

void Position::remove_piece(Square s, bool notify) {
    Piece p = board_[s];
    Color c = piece_color(p);
    PieceType pt = piece_type(p);
    Bitboard bb = square_bb(s);
    board_[s] = NO_PIECE;
    piece_bb_[c][pt] &= ~bb;
    occ_[c] &= ~bb;
    occ_all_ &= ~bb;
    StateInfo& st = state();
    st.hash_key ^= zobrist::piece_keys[p][s];
    if (pt == PAWN) st.pawn_key ^= zobrist::piece_keys[p][s];
    if (notify && observer_) observer_->on_piece_remove(p, s);
}

void Position::move_piece(Square from, Square to, bool notify) {
    Piece p = board_[from];
    Color c = piece_color(p);
    PieceType pt = piece_type(p);
    Bitboard from_to = square_bb(from) | square_bb(to);
    board_[from] = NO_PIECE;
    board_[to] = p;
    piece_bb_[c][pt] ^= from_to;
    occ_[c] ^= from_to;
    occ_all_ ^= from_to;
    if (pt == KING) king_sq_[c] = to;
    StateInfo& st = state();
    st.hash_key ^= zobrist::piece_keys[p][from] ^ zobrist::piece_keys[p][to];
    if (pt == PAWN) {
        st.pawn_key ^= zobrist::piece_keys[p][from] ^ zobrist::piece_keys[p][to];
    }
    if (notify && observer_) {
        observer_->on_piece_remove(p, from);
        observer_->on_piece_add(p, to);
    }
}

void Position::update_check_and_pins(StateInfo& st) const {
    Color us = side_to_move_;
    Color them = ~us;
    Square our_k = king_sq_[us];
    st.checkers = is_ok(our_k) ? (attackers_to(our_k, occ_all_) & occ_[them]) : 0;

    st.pinned[them] = 0;
    st.pinned[us] = 0;
    if (!is_ok(our_k)) return;

    Bitboard snipers =
        ((bitboards::rook_attacks(our_k, 0) & (piece_bb_[them][ROOK] | piece_bb_[them][QUEEN])) |
         (bitboards::bishop_attacks(our_k, 0) & (piece_bb_[them][BISHOP] | piece_bb_[them][QUEEN])));
    while (snipers) {
        Square sniper = pop_lsb(snipers);
        Bitboard b = bitboards::between_bb(our_k, sniper) & occ_all_;
        if (b && !more_than_one(b)) {
            st.pinned[us] |= b & occ_[us];
        }
    }
}

bool Position::is_valid_position(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };

    if (popcount(piece_bb_[WHITE][KING]) != 1) return fail("White must have exactly one king");
    if (popcount(piece_bb_[BLACK][KING]) != 1) return fail("Black must have exactly one king");
    if (!is_ok(king_sq_[WHITE]) || !is_ok(king_sq_[BLACK])) return fail("Invalid king square");

    // No pawns on rank 1 or 8
    Bitboard pawns = pieces(PAWN);
    if (pawns & (RANK_1_BB | RANK_8_BB)) return fail("Pawn cannot be on rank 1 or 8");

    // Side not to move cannot be in check
    if (is_square_attacked(king_sq_[~side_to_move_], side_to_move_)) {
        return fail("Opponent king is left in check");
    }

    // Castling consistency
    uint8_t cr = state().castling_rights;
    if ((cr & WHITE_OO) && (board_[SQ_E1] != W_KING || board_[SQ_H1] != W_ROOK))
        return fail("Invalid white kingside castling rights");
    if ((cr & WHITE_OOO) && (board_[SQ_E1] != W_KING || board_[SQ_A1] != W_ROOK))
        return fail("Invalid white queenside castling rights");
    if ((cr & BLACK_OO) && (board_[SQ_E8] != B_KING || board_[SQ_H8] != B_ROOK))
        return fail("Invalid black kingside castling rights");
    if ((cr & BLACK_OOO) && (board_[SQ_E8] != B_KING || board_[SQ_A8] != B_ROOK))
        return fail("Invalid black queenside castling rights");

    // En passant square consistency
    Square ep = state().ep_square;
    if (ep != SQ_NONE) {
        int expected_rank = (side_to_move_ == WHITE) ? 5 : 2;  // rank 6 or 3 (0-indexed)
        if (rank_of(ep) != expected_rank) return fail("Invalid en passant square rank");
        if (board_[ep] != NO_PIECE) return fail("En passant target square is occupied");
        Square behind = Square(static_cast<int>(ep) - pawn_push(side_to_move_));
        if (board_[behind] != make_piece(~side_to_move_, PAWN))
            return fail("En passant pawn is missing");
    }

    return true;
}

bool Position::set_fen(const std::string& fen, std::string* error) {
    // Work on a local scratch Position initialized via clear() (never default Position()!)
    // so invalid FEN leaves existing Position untouched.
    Position next(true);
    next.clear();

    std::istringstream iss(fen);
    std::string board_part, stm_part, castle_part, ep_part, half_part, full_part;
    if (!(iss >> board_part >> stm_part >> castle_part >> ep_part)) {
        if (error) *error = "FEN must contain at least 4 fields";
        return false;
    }

    // Parse board placement
    int rank = 7;
    int file = 0;
    for (char ch : board_part) {
        if (ch == '/') {
            if (file != 8 || rank == 0) {
                if (error) *error = "Malformed rank in FEN board field";
                return false;
            }
            --rank;
            file = 0;
        } else if (ch >= '1' && ch <= '8') {
            file += (ch - '0');
            if (file > 8) {
                if (error) *error = "File overflow in FEN board field";
                return false;
            }
        } else {
            Piece p = char_to_piece(ch);
            if (p == NO_PIECE || file >= 8 || rank < 0) {
                if (error) *error = "Invalid piece character in FEN";
                return false;
            }
            next.put_piece(p, make_square(file, rank), false);
            ++file;
        }
    }
    if (rank != 0 || file != 8) {
        if (error) *error = "Incomplete board placement in FEN";
        return false;
    }

    // Side to move
    if (stm_part == "w") {
        next.side_to_move_ = WHITE;
    } else if (stm_part == "b") {
        next.side_to_move_ = BLACK;
        next.state().hash_key ^= zobrist::side_key;
    } else {
        if (error) *error = "Invalid side to move in FEN";
        return false;
    }

    // Castling rights
    uint8_t cr = 0;
    if (castle_part != "-") {
        for (char ch : castle_part) {
            uint8_t bit = 0;
            switch (ch) {
                case 'K': bit = WHITE_OO; break;
                case 'Q': bit = WHITE_OOO; break;
                case 'k': bit = BLACK_OO; break;
                case 'q': bit = BLACK_OOO; break;
                default:
                    if (error) *error = "Invalid castling character in FEN";
                    return false;
            }
            if (cr & bit) {
                if (error) *error = "Duplicate castling character in FEN";
                return false;
            }
            cr |= bit;
        }
    }
    next.state().castling_rights = cr;
    next.state().hash_key ^= zobrist::castling_keys[cr];

    // En passant
    Square ep = SQ_NONE;
    if (ep_part != "-") {
        ep = string_to_square(ep_part);
        if (!is_ok(ep)) {
            if (error) *error = "Invalid en passant square in FEN";
            return false;
        }
        next.state().hash_key ^= zobrist::ep_file_keys[file_of(ep)];
    }
    next.state().ep_square = ep;

    // Optional halfmove / fullmove clocks
    if (iss >> half_part) {
        int hm = 0;
        if (!parse_uint(half_part, hm) || hm < 0) {
            if (error) *error = "Invalid halfmove clock in FEN";
            return false;
        }
        next.state().halfmove_clock = static_cast<uint16_t>(std::min(hm, 65535));
    }
    if (iss >> full_part) {
        int fm = 1;
        if (!parse_uint(full_part, fm) || fm < 1) {
            if (error) *error = "Invalid fullmove number in FEN";
            return false;
        }
        next.fullmove_number_ = static_cast<uint16_t>(std::min(fm, 65535));
    }

    std::string extra;
    if (iss >> extra) {
        if (error) *error = "Unexpected trailing tokens in FEN";
        return false;
    }

    next.update_check_and_pins(next.state());
    if (!next.is_valid_position(error)) {
        return false;
    }

    // Preserve existing observer pointer
    EvalObserver* obs = observer_;
    *this = next;
    observer_ = obs;
    if (observer_) observer_->on_refresh(*this);
    return true;
}

std::string Position::to_fen() const {
    std::string fen;
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            Piece p = board_[make_square(f, r)];
            if (p == NO_PIECE) {
                ++empty;
            } else {
                if (empty > 0) {
                    fen += static_cast<char>('0' + empty);
                    empty = 0;
                }
                fen += piece_to_char(p);
            }
        }
        if (empty > 0) fen += static_cast<char>('0' + empty);
        if (r > 0) fen += '/';
    }

    fen += (side_to_move_ == WHITE) ? " w " : " b ";

    uint8_t cr = state().castling_rights;
    if (cr == 0) {
        fen += '-';
    } else {
        if (cr & WHITE_OO) fen += 'K';
        if (cr & WHITE_OOO) fen += 'Q';
        if (cr & BLACK_OO) fen += 'k';
        if (cr & BLACK_OOO) fen += 'q';
    }

    fen += ' ';
    fen += (state().ep_square == SQ_NONE) ? "-" : square_to_string(state().ep_square);
    fen += ' ' + std::to_string(state().halfmove_clock);
    fen += ' ' + std::to_string(fullmove_number_);
    return fen;
}

std::string Position::pretty() const {
    std::ostringstream oss;
    oss << "\n +---+---+---+---+---+---+---+---+\n";
    for (int r = 7; r >= 0; --r) {
        oss << " |";
        for (int f = 0; f < 8; ++f) {
            oss << ' ' << piece_to_char(board_[make_square(f, r)]) << " |";
        }
        oss << ' ' << (r + 1) << "\n +---+---+---+---+---+---+---+---+\n";
    }
    oss << "   a   b   c   d   e   f   g   h\n\n";
    oss << "FEN: " << to_fen() << "\n";
    oss << "Key: 0x" << std::hex << hash_key() << std::dec << "\n";
    return oss.str();
}

Bitboard Position::attackers_to(Square s, Bitboard occupied) const {
    return (bitboards::pawn_attacks(BLACK, s) & piece_bb_[WHITE][PAWN]) |
           (bitboards::pawn_attacks(WHITE, s) & piece_bb_[BLACK][PAWN]) |
           (bitboards::knight_attacks(s) & pieces(KNIGHT)) |
           (bitboards::bishop_attacks(s, occupied) & (pieces(BISHOP) | pieces(QUEEN))) |
           (bitboards::rook_attacks(s, occupied) & (pieces(ROOK) | pieces(QUEEN))) |
           (bitboards::king_attacks(s) & pieces(KING));
}

bool Position::is_square_attacked(Square s, Color by) const {
    return is_square_attacked(s, by, occ_all_);
}

bool Position::is_square_attacked(Square s, Color by, Bitboard occupied) const {
    if (bitboards::pawn_attacks(~by, s) & piece_bb_[by][PAWN]) return true;
    if (bitboards::knight_attacks(s) & piece_bb_[by][KNIGHT]) return true;
    if (bitboards::king_attacks(s) & piece_bb_[by][KING]) return true;
    if (bitboards::bishop_attacks(s, occupied) &
        (piece_bb_[by][BISHOP] | piece_bb_[by][QUEEN])) return true;
    if (bitboards::rook_attacks(s, occupied) &
        (piece_bb_[by][ROOK] | piece_bb_[by][QUEEN])) return true;
    return false;
}

void Position::make_move(Move m) {
    if (observer_) observer_->on_push_state();

    const StateInfo& prev = state();
    StateInfo& st = history_[history_size_++];
    st.hash_key = prev.hash_key;
    st.pawn_key = prev.pawn_key;
    st.castling_rights = prev.castling_rights;
    st.ep_square = SQ_NONE;
    st.halfmove_clock = static_cast<uint16_t>(prev.halfmove_clock + 1);
    st.plies_from_null = static_cast<uint16_t>(prev.plies_from_null + 1);
    st.captured_piece = NO_PIECE;
    st.last_move = m;

    // Remove previous en-passant key
    if (prev.ep_square != SQ_NONE) {
        st.hash_key ^= zobrist::ep_file_keys[file_of(prev.ep_square)];
    }

    Color us = side_to_move_;
    Color them = ~us;
    Square from = m.from();
    Square to = m.to();
    MoveFlag flag = m.flags();
    Piece moving = board_[from];
    PieceType pt = piece_type(moving);

    // Capture handling
    if (flag == MF_EP_CAPTURE) {
        Square cap_sq = Square(static_cast<int>(to) - pawn_push(us));
        st.captured_piece = board_[cap_sq];
        remove_piece(cap_sq, true);
        st.halfmove_clock = 0;
    } else if (m.is_capture()) {
        st.captured_piece = board_[to];
        remove_piece(to, true);
        st.halfmove_clock = 0;
    }

    // Move piece
    move_piece(from, to, true);

    if (pt == PAWN) {
        st.halfmove_clock = 0;
        if (flag == MF_DOUBLE_PUSH) {
            Square ep = Square(static_cast<int>(from) + pawn_push(us));
            // Only record EP if an enemy pawn can actually capture? Standard UCI/FEN
            // records the EP square whenever a double push happens, EXCEPT for Zobrist
            // equivalence tests it's cleanest to always set it for exact FEN round-trip.
            st.ep_square = ep;
            st.hash_key ^= zobrist::ep_file_keys[file_of(ep)];
        } else if (m.is_promotion()) {
            remove_piece(to, true);
            put_piece(make_piece(us, m.promo_type()), to, true);
        }
    } else if (flag == MF_KING_CASTLE) {
        if (us == WHITE) move_piece(SQ_H1, SQ_F1, true);
        else             move_piece(SQ_H8, SQ_F8, true);
    } else if (flag == MF_QUEEN_CASTLE) {
        if (us == WHITE) move_piece(SQ_A1, SQ_D1, true);
        else             move_piece(SQ_A8, SQ_D8, true);
    }

    // Update castling rights
    uint8_t new_cr = static_cast<uint8_t>(st.castling_rights & CASTLING_MASK[from] & CASTLING_MASK[to]);
    if (new_cr != st.castling_rights) {
        st.hash_key ^= zobrist::castling_keys[st.castling_rights];
        st.hash_key ^= zobrist::castling_keys[new_cr];
        st.castling_rights = new_cr;
    }

    // Flip side to move
    side_to_move_ = them;
    st.hash_key ^= zobrist::side_key;
    if (us == BLACK) ++fullmove_number_;

    update_check_and_pins(st);
}

void Position::unmake_move(Move m) {
    Color them = side_to_move_;
    Color us = ~them;
    side_to_move_ = us;
    if (us == BLACK) --fullmove_number_;

    Piece captured = state().captured_piece;
    Square from = m.from();
    Square to = m.to();
    MoveFlag flag = m.flags();

    if (m.is_promotion()) {
        remove_piece(to, false);
        put_piece(make_piece(us, PAWN), from, false);
    } else {
        move_piece(to, from, false);
        if (flag == MF_KING_CASTLE) {
            if (us == WHITE) move_piece(SQ_F1, SQ_H1, false);
            else             move_piece(SQ_F8, SQ_H8, false);
        } else if (flag == MF_QUEEN_CASTLE) {
            if (us == WHITE) move_piece(SQ_D1, SQ_A1, false);
            else             move_piece(SQ_D8, SQ_A8, false);
        }
    }

    if (flag == MF_EP_CAPTURE) {
        Square cap_sq = Square(static_cast<int>(to) - pawn_push(us));
        put_piece(captured, cap_sq, false);
    } else if (captured != NO_PIECE) {
        put_piece(captured, to, false);
    }

    --history_size_;
    if (observer_) observer_->on_pop_state();
}

void Position::make_null_move() {
    if (observer_) observer_->on_push_state();

    const StateInfo& prev = state();
    StateInfo& st = history_[history_size_++];
    st.hash_key = prev.hash_key ^ zobrist::side_key;
    st.pawn_key = prev.pawn_key;
    st.castling_rights = prev.castling_rights;
    st.ep_square = SQ_NONE;
    st.halfmove_clock = static_cast<uint16_t>(prev.halfmove_clock + 1);
    st.plies_from_null = 0;
    st.captured_piece = NO_PIECE;
    st.last_move = MOVE_NONE;
    st.checkers = 0;
    st.pinned[WHITE] = prev.pinned[WHITE];
    st.pinned[BLACK] = prev.pinned[BLACK];

    if (prev.ep_square != SQ_NONE) {
        st.hash_key ^= zobrist::ep_file_keys[file_of(prev.ep_square)];
    }

    side_to_move_ = ~side_to_move_;
    if (side_to_move_ == WHITE) ++fullmove_number_;
}

void Position::unmake_null_move() {
    side_to_move_ = ~side_to_move_;
    if (side_to_move_ == BLACK) --fullmove_number_;
    --history_size_;
    if (observer_) observer_->on_pop_state();
}

Move Position::parse_uci_move(const std::string& uci) const {
    if (uci.size() < 4 || uci.size() > 5) return MOVE_NONE;
    Square from = string_to_square(uci.substr(0, 2));
    Square to = string_to_square(uci.substr(2, 2));
    if (!is_ok(from) || !is_ok(to)) return MOVE_NONE;

    PieceType promo = NO_PIECE_TYPE;
    if (uci.size() == 5) {
        switch (static_cast<char>(std::tolower(static_cast<unsigned char>(uci[4])))) {
            case 'n': promo = KNIGHT; break;
            case 'b': promo = BISHOP; break;
            case 'r': promo = ROOK; break;
            case 'q': promo = QUEEN; break;
            default: return MOVE_NONE;
        }
    }

    MoveList legal;
    movegen::generate_legal(*this, legal);
    for (Move m : legal) {
        if (m.from() == from && m.to() == to) {
            if (m.is_promotion()) {
                if (m.promo_type() == promo) return m;
            } else if (promo == NO_PIECE_TYPE) {
                return m;
            }
        }
    }
    return MOVE_NONE;
}

bool Position::is_repetition(int count_needed) const {
    int limit = std::min<int>({
        state().halfmove_clock,
        state().plies_from_null,
        history_size_ - 1
    });
    Key current = state().hash_key;
    int seen = 1;
    for (int i = 2; i <= limit; i += 2) {
        if (history_[history_size_ - 1 - i].hash_key == current) {
            ++seen;
            if (seen >= count_needed) return true;
        }
    }
    return false;
}

bool Position::is_insufficient_material() const {
    // Any pawn, rook, or queen can deliver mate
    if (pieces(PAWN) | pieces(ROOK) | pieces(QUEEN)) return false;

    int w_n = popcount(piece_bb_[WHITE][KNIGHT]);
    int b_n = popcount(piece_bb_[BLACK][KNIGHT]);
    int w_b = popcount(piece_bb_[WHITE][BISHOP]);
    int b_b = popcount(piece_bb_[BLACK][BISHOP]);
    int total_minors = w_n + b_n + w_b + b_b;

    if (total_minors <= 1) return true;  // K vs K, K+N vs K, K+B vs K
    if (total_minors == 2 && w_b == 1 && b_b == 1) {
        // K+B vs K+B on same square color
        Square wb = lsb(piece_bb_[WHITE][BISHOP]);
        Square bb = lsb(piece_bb_[BLACK][BISHOP]);
        bool wb_light = ((file_of(wb) + rank_of(wb)) & 1) != 0;
        bool bb_light = ((file_of(bb) + rank_of(bb)) & 1) != 0;
        return wb_light == bb_light;
    }
    return false;
}

bool Position::is_draw() const {
    return is_fifty_move_draw() || is_repetition(2) || is_insufficient_material();
}

bool Position::has_non_pawn_material(Color c) const {
    return (piece_bb_[c][KNIGHT] | piece_bb_[c][BISHOP] |
            piece_bb_[c][ROOK] | piece_bb_[c][QUEEN]) != 0;
}

Key Position::compute_full_hash() const {
    Key k = 0;
    for (int s = 0; s < SQUARE_NB; ++s) {
        Piece p = board_[s];
        if (p != NO_PIECE) k ^= zobrist::piece_keys[p][s];
    }
    k ^= zobrist::castling_keys[state().castling_rights];
    if (state().ep_square != SQ_NONE) {
        k ^= zobrist::ep_file_keys[file_of(state().ep_square)];
    }
    if (side_to_move_ == BLACK) k ^= zobrist::side_key;
    return k;
}

Key Position::compute_full_pawn_hash() const {
    Key k = 0;
    Bitboard wp = piece_bb_[WHITE][PAWN];
    while (wp) {
        Square s = pop_lsb(wp);
        k ^= zobrist::piece_keys[W_PAWN][s];
    }
    Bitboard bp = piece_bb_[BLACK][PAWN];
    while (bp) {
        Square s = pop_lsb(bp);
        k ^= zobrist::piece_keys[B_PAWN][s];
    }
    return k;
}

bool Position::verify_consistency(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };

    Bitboard occ_check[COLOR_NB] = {0, 0};
    for (int s = 0; s < SQUARE_NB; ++s) {
        Piece p = board_[s];
        if (p != NO_PIECE) {
            Color c = piece_color(p);
            PieceType pt = piece_type(p);
            Bitboard bb = square_bb(Square(s));
            if (!(piece_bb_[c][pt] & bb)) return fail("Mailbox/bitboard mismatch");
            occ_check[c] |= bb;
        }
    }
    if (occ_check[WHITE] != occ_[WHITE] || occ_check[BLACK] != occ_[BLACK]) {
        return fail("Color occupancy mismatch");
    }
    if ((occ_[WHITE] | occ_[BLACK]) != occ_all_ || (occ_[WHITE] & occ_[BLACK]) != 0) {
        return fail("Total occupancy mismatch");
    }
    if (compute_full_hash() != hash_key()) {
        return fail("Incremental Zobrist hash mismatch");
    }
    if (compute_full_pawn_hash() != pawn_key()) {
        return fail("Incremental pawn hash mismatch");
    }
    if (board_[king_sq_[WHITE]] != W_KING || board_[king_sq_[BLACK]] != B_KING) {
        return fail("King square mismatch");
    }
    return true;
}

int Position::see(Move m) const {
    if (m.is_castle()) return 0;
    Square from = m.from();
    Square to = m.to();
    Piece moving = board_[from];
    if (moving == NO_PIECE) return 0;

    int gain[32];
    int d = 0;

    PieceType next_victim = m.is_promotion() ? m.promo_type() : piece_type(moving);
    int captured_val = 0;
    if (m.is_en_passant()) {
        captured_val = SEE_PIECE_VALUE[PAWN];
    } else if (board_[to] != NO_PIECE) {
        captured_val = SEE_PIECE_VALUE[piece_type(board_[to])];
    }
    if (m.is_promotion()) {
        captured_val += SEE_PIECE_VALUE[m.promo_type()] - SEE_PIECE_VALUE[PAWN];
    }
    gain[0] = captured_val;

    Bitboard occ = occ_all_ ^ square_bb(from);
    if (m.is_en_passant()) {
        Square cap_sq = Square(static_cast<int>(to) - pawn_push(side_to_move_));
        occ ^= square_bb(cap_sq);
    }

    Bitboard bishops = pieces(BISHOP) | pieces(QUEEN);
    Bitboard rooks = pieces(ROOK) | pieces(QUEEN);
    Bitboard attackers = attackers_to(to, occ) & occ;
    Color stm = ~side_to_move_;

    while (d < 30) {
        Bitboard my_att = attackers & occ_[stm];
        if (!my_att) break;

        // Pick least valuable attacker
        PieceType lva = NO_PIECE_TYPE;
        Bitboard lva_bb = 0;
        for (int pt = PAWN; pt <= KING; ++pt) {
            Bitboard bb = my_att & piece_bb_[stm][pt];
            if (bb) {
                lva = PieceType(pt);
                lva_bb = bb & (~bb + 1);  // isolate LSB
                break;
            }
        }

        // King cannot capture if opponent still has any attacker left on `to`
        if (lva == KING && (attackers & occ_[~stm])) {
            break;
        }

        ++d;
        gain[d] = SEE_PIECE_VALUE[next_victim] - gain[d - 1];
        next_victim = lva;
        occ ^= lva_bb;

        // Discover x-ray attackers
        if (lva == PAWN || lva == BISHOP || lva == QUEEN) {
            attackers |= bitboards::bishop_attacks(to, occ) & bishops;
        }
        if (lva == ROOK || lva == QUEEN) {
            attackers |= bitboards::rook_attacks(to, occ) & rooks;
        }
        attackers &= occ;
        stm = ~stm;
    }

    while (d > 0) {
        gain[d - 1] = -std::max(-gain[d - 1], gain[d]);
        --d;
    }
    return gain[0];
}

bool Position::see_ge(Move m, int threshold) const {
    if (m.is_castle()) return threshold <= 0;

    Square from = m.from();
    Square to = m.to();
    Piece moving = board_[from];
    if (moving == NO_PIECE) return threshold <= 0;

    int gain = 0;
    if (m.is_en_passant()) {
        gain = SEE_PIECE_VALUE[PAWN];
    } else if (board_[to] != NO_PIECE) {
        gain = SEE_PIECE_VALUE[piece_type(board_[to])];
    }
    if (m.is_promotion()) {
        gain += SEE_PIECE_VALUE[m.promo_type()] - SEE_PIECE_VALUE[PAWN];
    }

    int swap = gain - threshold;
    if (swap < 0) return false;

    PieceType next_victim = m.is_promotion() ? m.promo_type() : piece_type(moving);
    swap = SEE_PIECE_VALUE[next_victim] - swap;
    if (swap <= 0) return true;

    Bitboard occ = occ_all_ ^ square_bb(from) ^ square_bb(to);
    if (m.is_en_passant()) {
        Square cap_sq = Square(static_cast<int>(to) - pawn_push(side_to_move_));
        occ ^= square_bb(cap_sq);
    }

    Bitboard bishops = pieces(BISHOP) | pieces(QUEEN);
    Bitboard rooks = pieces(ROOK) | pieces(QUEEN);
    Bitboard attackers = attackers_to(to, occ);
    Color stm = side_to_move_;
    int res = 1;

    while (true) {
        stm = ~stm;
        attackers &= occ;
        Bitboard my_att = attackers & occ_[stm];
        if (!my_att) break;

        res ^= 1;

        Bitboard bb = my_att & piece_bb_[stm][PAWN];
        if (bb) {
            swap = SEE_PIECE_VALUE[PAWN] - swap;
            if (swap < res) break;
            occ ^= bb & (~bb + 1);
            attackers |= bitboards::bishop_attacks(to, occ) & bishops;
            continue;
        }
        bb = my_att & piece_bb_[stm][KNIGHT];
        if (bb) {
            swap = SEE_PIECE_VALUE[KNIGHT] - swap;
            if (swap < res) break;
            occ ^= bb & (~bb + 1);
            continue;
        }
        bb = my_att & piece_bb_[stm][BISHOP];
        if (bb) {
            swap = SEE_PIECE_VALUE[BISHOP] - swap;
            if (swap < res) break;
            occ ^= bb & (~bb + 1);
            attackers |= bitboards::bishop_attacks(to, occ) & bishops;
            continue;
        }
        bb = my_att & piece_bb_[stm][ROOK];
        if (bb) {
            swap = SEE_PIECE_VALUE[ROOK] - swap;
            if (swap < res) break;
            occ ^= bb & (~bb + 1);
            attackers |= bitboards::rook_attacks(to, occ) & rooks;
            continue;
        }
        bb = my_att & piece_bb_[stm][QUEEN];
        if (bb) {
            swap = SEE_PIECE_VALUE[QUEEN] - swap;
            if (swap < res) break;
            occ ^= bb & (~bb + 1);
            attackers |= (bitboards::bishop_attacks(to, occ) & bishops) |
                         (bitboards::rook_attacks(to, occ) & rooks);
            continue;
        }
        // Only king left to recapture: if opponent still has attackers, recapture loses.
        return (attackers & occ_[~stm]) ? (res ^ 1) != 0 : res != 0;
    }

    return res != 0;
}

}  // namespace waterfish
