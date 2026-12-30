#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "waterfish/move.h"
#include "waterfish/types.h"

namespace waterfish {

struct TTProbeResult {
    bool hit = false;
    Move best_move = MOVE_NONE;
    Score score = SCORE_NONE;
    Depth depth = 0;
    Bound bound = BOUND_NONE;
};

// Lockless-friendly transposition entry using XOR-folded key verification.
// Safe for Lazy SMP concurrent reads/writes without mutex contention.
struct TTEntry {
    std::atomic<uint64_t> key_xor{0};
    std::atomic<uint64_t> data{0};

    // Pack into 64 bits:
    //   bits  0..15: move (16b)
    //   bits 16..31: score (int16_t)
    //   bits 32..39: depth (int8_t)
    //   bits 40..41: bound (2b)
    //   bits 42..47: age (6b)
    static uint64_t pack(Move m, Score s, Depth d, Bound b, uint8_t age) {
        uint64_t v = 0;
        v |= static_cast<uint64_t>(m.raw());
        v |= static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(s))) << 16;
        v |= static_cast<uint64_t>(static_cast<uint8_t>(static_cast<int8_t>(d))) << 32;
        v |= static_cast<uint64_t>(b & 3) << 40;
        v |= static_cast<uint64_t>(age & 63) << 42;
        return v;
    }

    static Move unpack_move(uint64_t v) { return Move(static_cast<uint16_t>(v & 0xFFFFULL)); }
    static Score unpack_score(uint64_t v) {
        return static_cast<Score>(static_cast<int16_t>((v >> 16) & 0xFFFFULL));
    }
    static Depth unpack_depth(uint64_t v) {
        return static_cast<Depth>(static_cast<int8_t>((v >> 32) & 0xFFULL));
    }
    static Bound unpack_bound(uint64_t v) { return Bound((v >> 40) & 3ULL); }
    static uint8_t unpack_age(uint64_t v) { return static_cast<uint8_t>((v >> 42) & 63ULL); }
};

class TranspositionTable {
public:
    TranspositionTable();

    // Resizes table to the largest power-of-two fitting in size_mb (clamped 1..4096 MiB).
    void resize(size_t size_mb);
    void clear();
    void new_search() { age_ = static_cast<uint8_t>((age_ + 1) & 63); }

    TTProbeResult probe(Key key, int ply) const;
    void store(Key key, Move best_move, Score score, Depth depth, Bound bound, int ply);

    int hashfull() const;
    size_t size_mb() const { return size_mb_; }
    size_t entry_count() const { return entries_.size(); }

    static Score score_to_tt(Score s, int ply);
    static Score score_from_tt(Score s, int ply);

private:
    std::vector<TTEntry> entries_;
    size_t mask_ = 0;
    size_t size_mb_ = 0;
    uint8_t age_ = 0;
};

}  // namespace waterfish
