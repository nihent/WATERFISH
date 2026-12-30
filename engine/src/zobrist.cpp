#include "waterfish/zobrist.h"

#include <mutex>

namespace waterfish::zobrist {

Key piece_keys[PIECE_NB][SQUARE_NB];
Key castling_keys[16];
Key ep_file_keys[8];
Key side_key;

namespace {
std::once_flag init_flag;

uint64_t next_splitmix(uint64_t& state) {
    uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

void do_init() {
    uint64_t seed = 0x2026123057464953ULL;
    for (int p = 0; p < PIECE_NB; ++p) {
        for (int s = 0; s < SQUARE_NB; ++s) {
            piece_keys[p][s] = next_splitmix(seed);
        }
    }
    for (int c = 0; c < 16; ++c) {
        castling_keys[c] = next_splitmix(seed);
    }
    for (int f = 0; f < 8; ++f) {
        ep_file_keys[f] = next_splitmix(seed);
    }
    side_key = next_splitmix(seed);
}
}  // namespace

void init() {
    std::call_once(init_flag, do_init);
}

}  // namespace waterfish::zobrist
