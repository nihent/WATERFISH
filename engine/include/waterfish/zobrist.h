#pragma once

#include "waterfish/types.h"

namespace waterfish::zobrist {

extern Key piece_keys[PIECE_NB][SQUARE_NB];
extern Key castling_keys[16];
extern Key ep_file_keys[8];
extern Key side_key;

// Safe to call multiple times; deterministic SplitMix64 initialization.
void init();

}  // namespace waterfish::zobrist
