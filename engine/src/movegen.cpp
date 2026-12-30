#include "waterfish/movegen.h"

namespace waterfish::movegen {

namespace {

inline void add_promotions(MoveList& moves, Square from, Square to, bool capture) {
    if (capture) {
        moves.push_back(Move(from, to, MF_PROMO_CAP_Q));
        moves.push_back(Move(from, to, MF_PROMO_CAP_R));
        moves.push_back(Move(from, to, MF_PROMO_CAP_B));
        moves.push_back(Move(from, to, MF_PROMO_CAP_N));
    } else {
        moves.push_back(Move(from, to, MF_PROMO_Q));
        moves.push_back(Move(from, to, MF_PROMO_R));
        moves.push_back(Move(from, to, MF_PROMO_B));
        moves.push_back(Move(from, to, MF_PROMO_N));
    }
}

bool is_ep_legal(const Position& pos, Square from, Square to, Color us) {
    Square ksq = pos.king_square(us);
    Square cap_sq = Square(static_cast<int>(to) - pawn_push(us));
    Bitboard occ = (pos.occupancy() ^ square_bb(from) ^ square_bb(cap_sq)) | square_bb(to);
    Bitboard enemies_without_cap = pos.occupancy(~us) ^ square_bb(cap_sq);
    return (pos.attackers_to(ksq, occ) & enemies_without_cap) == 0;
}

void generate_king_moves(const Position& pos, MoveList& moves, Bitboard target, bool include_castle) {
    Color us = pos.side_to_move();
    Color them = ~us;
    Square ksq = pos.king_square(us);
    Bitboard occ_without_king = pos.occupancy() ^ square_bb(ksq);

    Bitboard attacks = bitboards::king_attacks(ksq) & target;
    while (attacks) {
        Square to = pop_lsb(attacks);
        if (!pos.is_square_attacked(to, them, occ_without_king)) {
            MoveFlag f = (pos.piece_on(to) != NO_PIECE) ? MF_CAPTURE : MF_QUIET;
            moves.push_back(Move(ksq, to, f));
        }
    }

    if (!include_castle || pos.in_check()) return;

    uint8_t cr = pos.castling_rights();
    Bitboard occ = pos.occupancy();
    if (us == WHITE) {
        if ((cr & WHITE_OO) &&
            !(occ & (square_bb(SQ_F1) | square_bb(SQ_G1))) &&
            !pos.is_square_attacked(SQ_F1, them) &&
            !pos.is_square_attacked(SQ_G1, them)) {
            moves.push_back(Move(SQ_E1, SQ_G1, MF_KING_CASTLE));
        }
        if ((cr & WHITE_OOO) &&
            !(occ & (square_bb(SQ_B1) | square_bb(SQ_C1) | square_bb(SQ_D1))) &&
            !pos.is_square_attacked(SQ_D1, them) &&
            !pos.is_square_attacked(SQ_C1, them)) {
            moves.push_back(Move(SQ_E1, SQ_C1, MF_QUEEN_CASTLE));
        }
    } else {
        if ((cr & BLACK_OO) &&
            !(occ & (square_bb(SQ_F8) | square_bb(SQ_G8))) &&
            !pos.is_square_attacked(SQ_F8, them) &&
            !pos.is_square_attacked(SQ_G8, them)) {
            moves.push_back(Move(SQ_E8, SQ_G8, MF_KING_CASTLE));
        }
        if ((cr & BLACK_OOO) &&
            !(occ & (square_bb(SQ_B8) | square_bb(SQ_C8) | square_bb(SQ_D8))) &&
            !pos.is_square_attacked(SQ_D8, them) &&
            !pos.is_square_attacked(SQ_C8, them)) {
            moves.push_back(Move(SQ_E8, SQ_C8, MF_QUEEN_CASTLE));
        }
    }
}

void generate_pawn_moves(const Position& pos, MoveList& moves, Bitboard target,
                         bool caps_only, Bitboard pinned) {
    Color us = pos.side_to_move();
    Color them = ~us;
    Square ksq = pos.king_square(us);
    Bitboard occ = pos.occupancy();
    Bitboard empty = ~occ;
    Bitboard enemies = pos.occupancy(them);
    Square ep = pos.ep_square();

    Bitboard pawns = pos.pieces(us, PAWN);
    Bitboard promo_rank = (us == WHITE) ? RANK_7_BB : RANK_2_BB;
    Bitboard start_rank = (us == WHITE) ? RANK_2_BB : RANK_7_BB;
    int push = pawn_push(us);

    auto pin_ok = [&](Square from, Square to) -> bool {
        if (!(pinned & square_bb(from))) return true;
        return (bitboards::line_bb(ksq, from) & square_bb(to)) != 0;
    };

    // Single pushes & promotions
    Bitboard p_list = pawns;
    while (p_list) {
        Square from = pop_lsb(p_list);
        bool is_promo = (square_bb(from) & promo_rank) != 0;

        // Pushes
        Square to1 = Square(static_cast<int>(from) + push);
        if (is_ok(to1) && (empty & square_bb(to1))) {
            if (is_promo) {
                if ((target & square_bb(to1)) && pin_ok(from, to1)) {
                    add_promotions(moves, from, to1, false);
                }
            } else if (!caps_only) {
                if ((target & square_bb(to1)) && pin_ok(from, to1)) {
                    moves.push_back(Move(from, to1, MF_QUIET));
                }
                if (square_bb(from) & start_rank) {
                    Square to2 = Square(static_cast<int>(from) + 2 * push);
                    if ((empty & square_bb(to2)) && (target & square_bb(to2)) && pin_ok(from, to2)) {
                        moves.push_back(Move(from, to2, MF_DOUBLE_PUSH));
                    }
                }
            }
        }

        // Captures
        Bitboard caps = bitboards::pawn_attacks(us, from) & enemies & target;
        while (caps) {
            Square to = pop_lsb(caps);
            if (!pin_ok(from, to)) continue;
            if (is_promo) {
                add_promotions(moves, from, to, true);
            } else {
                moves.push_back(Move(from, to, MF_CAPTURE));
            }
        }

        // En passant
        if (ep != SQ_NONE && (bitboards::pawn_attacks(us, from) & square_bb(ep))) {
            Square cap_sq = Square(static_cast<int>(ep) - push);
            if ((target & (square_bb(ep) | square_bb(cap_sq))) && is_ep_legal(pos, from, ep, us)) {
                moves.push_back(Move(from, ep, MF_EP_CAPTURE));
            }
        }
    }
}

void generate_piece_moves(const Position& pos, MoveList& moves, PieceType pt,
                          Bitboard target, Bitboard pinned) {
    Color us = pos.side_to_move();
    Square ksq = pos.king_square(us);
    Bitboard occ = pos.occupancy();
    Bitboard pieces = pos.pieces(us, pt);

    while (pieces) {
        Square from = pop_lsb(pieces);
        if (pt == KNIGHT && (pinned & square_bb(from))) continue;

        Bitboard attacks = bitboards::attacks_bb(pt, from, occ) & target;
        if (pinned & square_bb(from)) {
            attacks &= bitboards::line_bb(ksq, from);
        }
        while (attacks) {
            Square to = pop_lsb(attacks);
            MoveFlag f = (pos.piece_on(to) != NO_PIECE) ? MF_CAPTURE : MF_QUIET;
            moves.push_back(Move(from, to, f));
        }
    }
}

void generate_impl(const Position& pos, MoveList& moves, bool caps_only) {
    moves.clear();
    Color us = pos.side_to_move();
    Bitboard our_occ = pos.occupancy(us);
    Bitboard enemy_occ = pos.occupancy(~us);
    Bitboard checkers = pos.checkers();
    Bitboard pinned = pos.pinned(us);

    if (more_than_one(checkers)) {
        // Double check: only king moves are legal.
        generate_king_moves(pos, moves, ~our_occ, false);
        return;
    }

    Bitboard king_target = caps_only ? enemy_occ : ~our_occ;
    generate_king_moves(pos, moves, king_target, !caps_only && !checkers);

    Bitboard target;
    bool effective_caps_only = caps_only;
    if (checkers) {
        Square checker_sq = lsb(checkers);
        target = bitboards::between_bb(pos.king_square(us), checker_sq) | checkers;
        // When in check, quiescence still needs all legal evasions.
        if (caps_only) effective_caps_only = false;
    } else {
        target = caps_only ? enemy_occ : ~our_occ;
    }

    // For promotions in quiescence, empty squares on the promo rank are also allowed.
    Bitboard pawn_target = target;
    if (caps_only && !checkers) {
        Bitboard promo_rank_dst = (us == WHITE) ? RANK_8_BB : RANK_1_BB;
        pawn_target |= (~pos.occupancy() & promo_rank_dst);
    }

    generate_pawn_moves(pos, moves, pawn_target, effective_caps_only, pinned);
    generate_piece_moves(pos, moves, KNIGHT, target, pinned);
    generate_piece_moves(pos, moves, BISHOP, target, pinned);
    generate_piece_moves(pos, moves, ROOK, target, pinned);
    generate_piece_moves(pos, moves, QUEEN, target, pinned);
}

}  // namespace

void generate_legal(const Position& pos, MoveList& moves) {
    generate_impl(pos, moves, false);
}

void generate_captures_and_promos(const Position& pos, MoveList& moves) {
    generate_impl(pos, moves, true);
}

bool is_move_legal(const Position& pos, Move m) {
    if (m.is_none()) return false;
    MoveList legal;
    generate_legal(pos, legal);
    return legal.contains(m);
}

}  // namespace waterfish::movegen
