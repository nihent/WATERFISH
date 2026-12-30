#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "waterfish/nnue.h"
#include "waterfish/position.h"
#include "waterfish/search.h"
#include "waterfish/syzygy.h"
#include "waterfish/transposition.h"

namespace waterfish {

using BestMoveCallback = std::function<void(Move best, Move ponder)>;

class ThreadPool {
public:
    ThreadPool();
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    void set_thread_count(int n);
    int thread_count() const { return num_threads_; }

    void set_hash_size_mb(size_t mb);
    size_t hash_size_mb() const { return tt_.size_mb(); }
    void clear_hash() { tt_.clear(); }
    void clear_heuristics();

    void set_nnue_network(const nnue::Network* net) { nnue_net_ = net; }
    void set_tablebases(const syzygy::Tablebases* tb) { tb_ = tb; }

    // Runs search synchronously on calling thread (used by tests, bench, WASM).
    SearchResult search_sync(const Position& pos,
                             const SearchLimits& limits,
                             const SearchConfig& config,
                             InfoCallback info_cb = nullptr,
                             YieldCallback yield_cb = nullptr);

    // Starts an asynchronous search (main thread + Lazy SMP helper threads).
    void start_search(const Position& pos,
                      const SearchLimits& limits,
                      const SearchConfig& config,
                      InfoCallback info_cb,
                      BestMoveCallback bestmove_cb);

    void stop();
    void ponderhit();
    void wait();
    bool is_searching() const { return searching_.load(std::memory_order_acquire); }

    uint64_t total_nodes() const;
    TranspositionTable& tt() { return tt_; }

private:
    int num_threads_ = 1;
    TranspositionTable tt_;
    const nnue::Network* nnue_net_ = nullptr;
    const syzygy::Tablebases* tb_ = nullptr;

    std::atomic<bool> stop_flag_{false};
    std::atomic<bool> ponder_flag_{false};
    std::atomic<bool> searching_{false};

    mutable std::mutex mutex_;
    std::thread main_thread_;
    std::vector<std::thread> helper_threads_;
    std::vector<std::unique_ptr<SearchWorker>> active_workers_;
};

}  // namespace waterfish
