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
    size_t raw_clusters = bytes / sizeof(TTCluster);
    size_t pow2 = std::bit_floor(raw_clusters);
    if (pow2 < 256) pow2 = 256;

    // Recreate vector cleanly since std::atomic is non-copyable/non-movable.
    std::vector<TTCluster> next(pow2);
    clusters_.swap(next);
    mask_ = pow2 - 1;
    size_mb_ = size_mb;
    age_ = 0;
}

void TranspositionTable::clear() {
    for (auto& c : clusters_) {
        for (auto& e : c.entries) {
            e.key_xor.store(0, std::memory_order_relaxed);
            e.data.store(0, std::memory_order_relaxed);
        }
    }
    age_ = 0;
}

void TranspositionTable::prefetch(Key key) const {
#if defined(__GNUC__) || defined(__clang__)
    if (!clusters_.empty()) {
        __builtin_prefetch(&clusters_[key & mask_], 0, 1);
    }
#else
    (void)key;
#endif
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
    if (clusters_.empty()) return res;

    const TTCluster& cluster = clusters_[key & mask_];
    for (size_t i = 0; i < TTCluster::WAYS; ++i) {
        const TTEntry& e = cluster.entries[i];
        uint64_t data = e.data.load(std::memory_order_relaxed);
        if (data == 0) continue;
        uint64_t key_xor = e.key_xor.load(std::memory_order_relaxed);

        if ((key_xor ^ data) == key) {
            res.hit = true;
            res.best_move = TTEntry::unpack_move(data);
            res.score = score_from_tt(TTEntry::unpack_score(data), ply);
            res.static_eval = TTEntry::unpack_eval(data);
            res.depth = TTEntry::unpack_depth(data);
            res.bound = TTEntry::unpack_bound(data);
            res.tt_pv = TTEntry::unpack_pv(data);
            return res;
        }
    }
    return res;
}

void TranspositionTable::store(Key key, Move best_move, Score score, Depth depth,
                               Bound bound, int ply, Score static_eval, bool tt_pv) {
    if (clusters_.empty()) return;

    TTCluster& cluster = clusters_[key & mask_];
    TTEntry* replace = &cluster.entries[0];
    int worst_score = 1'000'000;
    uint64_t old_data_for_replace = 0;
    bool same_key_found = false;

    for (size_t i = 0; i < TTCluster::WAYS; ++i) {
        TTEntry& e = cluster.entries[i];
        uint64_t data = e.data.load(std::memory_order_relaxed);
        uint64_t key_xor = e.key_xor.load(std::memory_order_relaxed);

        if (data == 0) {
            replace = &e;
            old_data_for_replace = 0;
            break;
        }

        if ((key_xor ^ data) == key) {
            replace = &e;
            old_data_for_replace = data;
            same_key_found = true;
            break;
        }

        uint8_t entry_age = TTEntry::unpack_age(data);
        int age_diff = (static_cast<int>(age_) - static_cast<int>(entry_age)) & 31;
        Depth entry_depth = TTEntry::unpack_depth(data);
        int pv_bonus = TTEntry::unpack_pv(data) ? 2 : 0;
        int bound_bonus = (TTEntry::unpack_bound(data) == BOUND_EXACT) ? 2 : 0;
        int quality = entry_depth - age_diff * 4 + pv_bonus + bound_bonus;

        if (quality < worst_score) {
            worst_score = quality;
            replace = &e;
            old_data_for_replace = data;
        }
    }

    if (same_key_found) {
        Depth old_depth = TTEntry::unpack_depth(old_data_for_replace);
        uint8_t old_age = TTEntry::unpack_age(old_data_for_replace);
        Bound old_bound = TTEntry::unpack_bound(old_data_for_replace);
        bool keep_move = best_move.is_none();
        Move move_to_store = keep_move ? TTEntry::unpack_move(old_data_for_replace) : best_move;
        Score eval_to_store = (static_eval != SCORE_NONE)
                                  ? static_eval
                                  : TTEntry::unpack_eval(old_data_for_replace);
        bool pv_to_store = tt_pv || TTEntry::unpack_pv(old_data_for_replace);

        // Preserve deeper exact/same-generation entries from being clobbered by shallow bounds.
        if (bound != BOUND_EXACT &&
            old_age == age_ &&
            depth < old_depth - 2 &&
            !(old_bound == BOUND_NONE)) {
            return;
        }

        Score packed_score = score_to_tt(score, ply);
        packed_score = std::clamp<Score>(packed_score, -31999, 31999);
        uint64_t data = TTEntry::pack(move_to_store, packed_score, eval_to_store,
                                      depth, bound, pv_to_store, age_);
        replace->data.store(data, std::memory_order_relaxed);
        replace->key_xor.store(key ^ data, std::memory_order_relaxed);
        return;
    }

    Score packed_score = score_to_tt(score, ply);
    packed_score = std::clamp<Score>(packed_score, -31999, 31999);
    uint64_t data = TTEntry::pack(best_move, packed_score, static_eval,
                                  depth, bound, tt_pv, age_);
    replace->data.store(data, std::memory_order_relaxed);
    replace->key_xor.store(key ^ data, std::memory_order_relaxed);
}

int TranspositionTable::hashfull() const {
    if (clusters_.empty()) return 0;
    size_t sample_clusters = std::min<size_t>(250, clusters_.size());
    size_t total_slots = sample_clusters * TTCluster::WAYS;
    size_t used = 0;
    for (size_t c = 0; c < sample_clusters; ++c) {
        for (size_t i = 0; i < TTCluster::WAYS; ++i) {
            uint64_t d = clusters_[c].entries[i].data.load(std::memory_order_relaxed);
            if (d != 0 && TTEntry::unpack_age(d) == age_) {
                ++used;
            }
        }
    }
    return static_cast<int>((used * 1000) / total_slots);
}

}  // namespace waterfish
