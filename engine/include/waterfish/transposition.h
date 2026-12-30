#pragma once

#include <array>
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
    Score static_eval = SCORE_NONE;
    Depth depth = 0;
    Bound bound = BOUND_NONE;
    bool tt_pv = false;
};

// Lockless 16-byte transposition entry using XOR-folded key verification.
// Safe for Lazy SMP concurrent reads/writes without mutex contention.
struct TTEntry {
    std::atomic<uint64_t> key_xor{0};
    std::atomic<uint64_t> data{0};

    // Pack into 64 bits:
    //   bits  0..15: move (16b)
    //   bits 16..31: score (int16_t)
    //   bits 32..47: static_eval (int16_t, 32001/SCORE_NONE mapped to 32767 sentinel)
    //   bits 48..55: depth (int8_t)
    //   bits 56..57: bound (2b)
    //   bit  58    : tt_pv (1b)
    //   bits 59..63: age (5b, 0..31)
    static constexpr int16_t EVAL_NONE_PACKED = 32767;

    static uint64_t pack(Move m, Score s, Score eval, Depth d, Bound b, bool pv, uint8_t age) {
        int16_t eval_i16 = (eval == SCORE_NONE)
                               ? EVAL_NONE_PACKED
                               : static_cast<int16_t>(std::max<Score>(-32000, std::min<Score>(32000, eval)));
        uint64_t v = 0;
        v |= static_cast<uint64_t>(m.raw());
        v |= static_cast<uint64_t>(static_cast<uint16_t>(static_cast<int16_t>(s))) << 16;
        v |= static_cast<uint64_t>(static_cast<uint16_t>(eval_i16)) << 32;
        v |= static_cast<uint64_t>(static_cast<uint8_t>(static_cast<int8_t>(d))) << 48;
        v |= static_cast<uint64_t>(b & 3) << 56;
        v |= static_cast<uint64_t>(pv ? 1 : 0) << 58;
        v |= static_cast<uint64_t>(age & 31) << 59;
        return v;
    }

    static Move unpack_move(uint64_t v) { return Move(static_cast<uint16_t>(v & 0xFFFFULL)); }
    static Score unpack_score(uint64_t v) {
        return static_cast<Score>(static_cast<int16_t>((v >> 16) & 0xFFFFULL));
    }
    static Score unpack_eval(uint64_t v) {
        int16_t raw = static_cast<int16_t>((v >> 32) & 0xFFFFULL);
        return (raw == EVAL_NONE_PACKED) ? SCORE_NONE : static_cast<Score>(raw);
    }
    static Depth unpack_depth(uint64_t v) {
        return static_cast<Depth>(static_cast<int8_t>((v >> 48) & 0xFFULL));
    }
    static Bound unpack_bound(uint64_t v) { return Bound((v >> 56) & 3ULL); }
    static bool unpack_pv(uint64_t v) { return ((v >> 58) & 1ULL) != 0; }
    static uint8_t unpack_age(uint64_t v) { return static_cast<uint8_t>((v >> 59) & 31ULL); }
};

// 4-entry cluster fits inside a single 64-byte CPU cache line.
struct alignas(64) TTCluster {
    static constexpr size_t WAYS = 4;
    std::array<TTEntry, WAYS> entries;
};

static_assert(sizeof(TTCluster) == 64, "TTCluster must match 64-byte cache line");

class TranspositionTable {
public:
    TranspositionTable();

    // Resizes table to the largest power-of-two cluster count fitting in size_mb (clamped 1..4096 MiB).
    void resize(size_t size_mb);
    void clear();
    void new_search() { age_ = static_cast<uint8_t>((age_ + 1) & 31); }

    TTProbeResult probe(Key key, int ply) const;
    void store(Key key, Move best_move, Score score, Depth depth, Bound bound, int ply,
               Score static_eval = SCORE_NONE, bool tt_pv = false);

    // Optional CPU prefetch hint for hot search loops
    void prefetch(Key key) const;

    int hashfull() const;
    size_t size_mb() const { return size_mb_; }
    size_t entry_count() const { return clusters_.size() * TTCluster::WAYS; }

    static Score score_to_tt(Score s, int ply);
    static Score score_from_tt(Score s, int ply);

private:
    std::vector<TTCluster> clusters_;
    size_t mask_ = 0;
    size_t size_mb_ = 0;
    uint8_t age_ = 0;
};

}  // namespace waterfish
