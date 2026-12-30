#include "waterfish/bitboard.h"

#include <cstring>
#include <mutex>
#include <vector>

#if defined(__BMI2__) && defined(WATERFISH_USE_PEXT)
#include <immintrin.h>
#endif

namespace waterfish::bitboards {

Bitboard pawn_attacks_table[COLOR_NB][SQUARE_NB];
Bitboard knight_attacks_table[SQUARE_NB];
Bitboard king_attacks_table[SQUARE_NB];
Bitboard between_table[SQUARE_NB][SQUARE_NB];
Bitboard line_table[SQUARE_NB][SQUARE_NB];
Bitboard passed_pawn_mask[COLOR_NB][SQUARE_NB];
Bitboard adjacent_files_mask[8];

Magic rook_magics[SQUARE_NB];
Magic bishop_magics[SQUARE_NB];

namespace {

Bitboard rook_table[0x19000];
Bitboard bishop_table[0x1480];
std::once_flag init_flag;

struct Rng {
    uint64_t state;
    explicit Rng(uint64_t seed) : state(seed) {}
    uint64_t next() {
        uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31);
    }
    uint64_t sparse() { return next() & next() & next(); }
};

Bitboard sliding_attacks_slow(Square sq, Bitboard occ, const int df[4], const int dr[4]) {
    Bitboard attacks = 0;
    int f0 = file_of(sq);
    int r0 = rank_of(sq);
    for (int d = 0; d < 4; ++d) {
        int f = f0 + df[d];
        int r = r0 + dr[d];
        while (f >= 0 && f < 8 && r >= 0 && r < 8) {
            Bitboard sqb = square_bb(make_square(f, r));
            attacks |= sqb;
            if (occ & sqb) break;
            f += df[d];
            r += dr[d];
        }
    }
    return attacks;
}

Bitboard rook_attacks_slow(Square sq, Bitboard occ) {
    static constexpr int df[4] = {1, -1, 0, 0};
    static constexpr int dr[4] = {0, 0, 1, -1};
    return sliding_attacks_slow(sq, occ, df, dr);
}

Bitboard bishop_attacks_slow(Square sq, Bitboard occ) {
    static constexpr int df[4] = {1, 1, -1, -1};
    static constexpr int dr[4] = {1, -1, 1, -1};
    return sliding_attacks_slow(sq, occ, df, dr);
}

Bitboard rook_mask(Square sq) {
    Bitboard m = 0;
    int f0 = file_of(sq), r0 = rank_of(sq);
    for (int r = r0 + 1; r <= 6; ++r) m |= square_bb(make_square(f0, r));
    for (int r = r0 - 1; r >= 1; --r) m |= square_bb(make_square(f0, r));
    for (int f = f0 + 1; f <= 6; ++f) m |= square_bb(make_square(f, r0));
    for (int f = f0 - 1; f >= 1; --f) m |= square_bb(make_square(f, r0));
    return m;
}

Bitboard bishop_mask(Square sq) {
    Bitboard m = 0;
    int f0 = file_of(sq), r0 = rank_of(sq);
    for (int f = f0 + 1, r = r0 + 1; f <= 6 && r <= 6; ++f, ++r) m |= square_bb(make_square(f, r));
    for (int f = f0 - 1, r = r0 + 1; f >= 1 && r <= 6; --f, ++r) m |= square_bb(make_square(f, r));
    for (int f = f0 + 1, r = r0 - 1; f <= 6 && r >= 1; ++f, --r) m |= square_bb(make_square(f, r));
    for (int f = f0 - 1, r = r0 - 1; f >= 1 && r >= 1; --f, --r) m |= square_bb(make_square(f, r));
    return m;
}

void init_magics(bool is_rook, Magic magics[SQUARE_NB], Bitboard* table) {
    Rng rng(is_rook ? 0x5741544552464953ULL : 0x464953484D414749ULL);
    Bitboard* cursor = table;

    for (int s = 0; s < SQUARE_NB; ++s) {
        Square sq = Square(s);
        Bitboard mask = is_rook ? rook_mask(sq) : bishop_mask(sq);
        int bits = popcount(mask);
        unsigned shift = static_cast<unsigned>(64 - bits);
        size_t size = 1ULL << bits;

        magics[s].mask = mask;
        magics[s].shift = shift;
        magics[s].attacks = cursor;

        std::vector<Bitboard> occupancies(size);
        std::vector<Bitboard> reference(size);

        // Carry-Rippler enumeration of all subsets of mask
        Bitboard sub = 0;
        size_t idx = 0;
        do {
            occupancies[idx] = sub;
            reference[idx] = is_rook ? rook_attacks_slow(sq, sub) : bishop_attacks_slow(sq, sub);
            ++idx;
            sub = (sub - mask) & mask;
        } while (sub != 0);

#if defined(__BMI2__) && defined(WATERFISH_USE_PEXT)
        magics[s].magic = 0;
        for (size_t i = 0; i < size; ++i) {
            unsigned pidx = static_cast<unsigned>(_pext_u64(occupancies[i], mask));
            cursor[pidx] = reference[i];
        }
#else
        std::vector<uint32_t> epoch(size, 0);
        uint32_t cur_epoch = 0;
        bool found = false;

        while (!found) {
            Bitboard candidate = rng.sparse();
            if (popcount((mask * candidate) & 0xFF00000000000000ULL) < 6 && bits > 6) {
                continue;
            }
            ++cur_epoch;
            if (cur_epoch == 0) {
                std::fill(epoch.begin(), epoch.end(), 0);
                cur_epoch = 1;
            }

            found = true;
            for (size_t i = 0; i < size; ++i) {
                unsigned midx = static_cast<unsigned>((occupancies[i] * candidate) >> shift);
                if (epoch[midx] != cur_epoch) {
                    epoch[midx] = cur_epoch;
                    cursor[midx] = reference[i];
                } else if (cursor[midx] != reference[i]) {
                    found = false;
                    break;
                }
            }
            if (found) {
                magics[s].magic = candidate;
            }
        }
#endif
        cursor += size;
    }
}

void do_init() {
    // Adjacent files & passed pawn masks
    for (int f = 0; f < 8; ++f) {
        Bitboard adj = 0;
        if (f > 0) adj |= file_bb(f - 1);
        if (f < 7) adj |= file_bb(f + 1);
        adjacent_files_mask[f] = adj;
    }

    for (int s = 0; s < SQUARE_NB; ++s) {
        Square sq = Square(s);
        Bitboard b = square_bb(sq);
        int f = file_of(sq), r = rank_of(sq);

        // Pawn attacks
        pawn_attacks_table[WHITE][s] = shift_ne(b) | shift_nw(b);
        pawn_attacks_table[BLACK][s] = shift_se(b) | shift_sw(b);

        // Knight attacks
        Bitboard n = 0;
        static constexpr int ndf[8] = {1, 2, 2, 1, -1, -2, -2, -1};
        static constexpr int ndr[8] = {2, 1, -1, -2, -2, -1, 1, 2};
        for (int i = 0; i < 8; ++i) {
            int nf = f + ndf[i], nr = r + ndr[i];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8) {
                n |= square_bb(make_square(nf, nr));
            }
        }
        knight_attacks_table[s] = n;

        // King attacks
        Bitboard k = 0;
        for (int df = -1; df <= 1; ++df) {
            for (int dr = -1; dr <= 1; ++dr) {
                if (df == 0 && dr == 0) continue;
                int kf = f + df, kr = r + dr;
                if (kf >= 0 && kf < 8 && kr >= 0 && kr < 8) {
                    k |= square_bb(make_square(kf, kr));
                }
            }
        }
        king_attacks_table[s] = k;

        // Passed pawn masks
        Bitboard files = file_bb(f) | adjacent_files_mask[f];
        Bitboard w_ahead = 0, b_ahead = 0;
        for (int rr = r + 1; rr < 8; ++rr) w_ahead |= rank_bb(rr);
        for (int rr = r - 1; rr >= 0; --rr) b_ahead |= rank_bb(rr);
        passed_pawn_mask[WHITE][s] = files & w_ahead;
        passed_pawn_mask[BLACK][s] = files & b_ahead;
    }

    init_magics(true, rook_magics, rook_table);
    init_magics(false, bishop_magics, bishop_table);

    // Line & between tables
    std::memset(between_table, 0, sizeof(between_table));
    std::memset(line_table, 0, sizeof(line_table));

    for (int s1 = 0; s1 < SQUARE_NB; ++s1) {
        for (int s2 = 0; s2 < SQUARE_NB; ++s2) {
            if (s1 == s2) continue;
            Square a = Square(s1), b = Square(s2);
            Bitboard bb_a = square_bb(a), bb_b = square_bb(b);
            if (bishop_attacks(a, 0) & bb_b) {
                line_table[s1][s2] = (bishop_attacks(a, 0) & bishop_attacks(b, 0)) | bb_a | bb_b;
                between_table[s1][s2] = bishop_attacks(a, bb_b) & bishop_attacks(b, bb_a);
            } else if (rook_attacks(a, 0) & bb_b) {
                line_table[s1][s2] = (rook_attacks(a, 0) & rook_attacks(b, 0)) | bb_a | bb_b;
                between_table[s1][s2] = rook_attacks(a, bb_b) & rook_attacks(b, bb_a);
            }
        }
    }
}

}  // namespace

unsigned Magic::index(Bitboard occupied) const {
#if defined(__BMI2__) && defined(WATERFISH_USE_PEXT)
    return static_cast<unsigned>(_pext_u64(occupied, mask));
#else
    return static_cast<unsigned>(((occupied & mask) * magic) >> shift);
#endif
}

void init() {
    std::call_once(init_flag, do_init);
}

}  // namespace waterfish::bitboards
