#include "waterfish/transposition.h"

#include <algorithm>
#include <bit>

namespace waterfish {

TranspositionTable::TranspositionTable() {
    resize(64);
}

void TranspositionTable::resize(size_t size_mb) {
    size_mb = std::clamp<size_t>(size_mb, 1, 4096);
    size_t bytes = size_mb * 1024ULL * 1024ULL;
    size_t raw_entries = bytes / sizeof(TTEntry);
    size_t pow2 = std::bit_floor(raw_entries);
    if (pow2 < 1024) pow2 = 1024;

    // Recreate vector cleanly since std::atomic is non-copyable/non-movable
    std::vector<TTEntry> next(pow2);
    entries_.swap(next);
    mask_ = pow2 - 1;
    size_mb_ = size_mb;
    age_ = 0;
}

void TranspositionTable::clear() {
    for (auto& e : entries_) {
        e.key_xor.store(0, std::memory_order_relaxed);
        e.data.store(0, std::memory_order_relaxed);
    }
    age_ = 0;
}

Score TranspositionTable::score_to_tt(Score s, int ply) {
    if (s == SCORE_NONE) return SCORE_NONE;
    if (s >= SCORE_MATE_IN_MAX) return s + ply;
    if (s <= SCORE_MATED_IN_MAX) return s - ply;
    return s;
}

Score TranspositionTable::score_from_tt(Score s, int ply) {
    if (s == SCORE_NONE) return SCORE_NONE;
    if (s >= SCORE_MATE_IN_MAX) return s - ply;
    if (s <= SCORE_MATED_IN_MAX) return s + ply;
    return s;
}

TTProbeResult TranspositionTable::probe(Key key, int ply) const {
    TTProbeResult res;
    if (entries_.empty()) return res;

    const TTEntry& e = entries_[key & mask_];
    uint64_t data = e.data.load(std::memory_order_relaxed);
    uint64_t key_xor = e.key_xor.load(std::memory_order_relaxed);

    if ((key_xor ^ data) == key && data != 0) {
        res.hit = true;
        res.best_move = TTEntry::unpack_move(data);
        res.score = score_from_tt(TTEntry::unpack_score(data), ply);
        res.depth = TTEntry::unpack_depth(data);
        res.bound = TTEntry::unpack_bound(data);
    }
    return res;
}

void TranspositionTable::store(Key key, Move best_move, Score score, Depth depth,
                               Bound bound, int ply) {
    if (entries_.empty()) return;

    TTEntry& e = entries_[key & mask_];
    uint64_t old_data = e.data.load(std::memory_order_relaxed);
    uint64_t old_key_xor = e.key_xor.load(std::memory_order_relaxed);

    bool same_key = ((old_key_xor ^ old_data) == key) && (old_data != 0);
    Depth old_depth = TTEntry::unpack_depth(old_data);
    uint8_t old_age = TTEntry::unpack_age(old_data);

    // Replace if empty, older generation, exact bound, or sufficiently deeper.
    if (old_data == 0 ||
        old_age != age_ ||
        bound == BOUND_EXACT ||
        !same_key ||
        depth >= old_depth - 2) {
        Move move_to_store = best_move;
        if (move_to_store.is_none() && same_key) {
            move_to_store = TTEntry::unpack_move(old_data);
        }
        Score packed_score = score_to_tt(score, ply);
        // Clamp to int16_t safe bounds just in case
        packed_score = std::clamp<Score>(packed_score, -31999, 31999);
        uint64_t data = TTEntry::pack(move_to_store, packed_score, depth, bound, age_);
        e.data.store(data, std::memory_order_relaxed);
        e.key_xor.store(key ^ data, std::memory_order_relaxed);
    }
}

int TranspositionTable::hashfull() const {
    if (entries_.empty()) return 0;
    size_t sample = std::min<size_t>(1000, entries_.size());
    size_t used = 0;
    for (size_t i = 0; i < sample; ++i) {
        uint64_t d = entries_[i].data.load(std::memory_order_relaxed);
        if (d != 0 && TTEntry::unpack_age(d) == age_) {
            ++used;
        }
    }
    return static_cast<int>((used * 1000) / sample);
}

}  // namespace waterfish
