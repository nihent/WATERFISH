#include "waterfish/threading.h"

#include <algorithm>

namespace waterfish {

ThreadPool::ThreadPool() = default;

ThreadPool::~ThreadPool() {
    stop();
    wait();
}

void ThreadPool::set_thread_count(int n) {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    (void)n;
    num_threads_ = 1;
#else
    num_threads_ = std::clamp(n, 1, 64);
#endif
}

void ThreadPool::set_hash_size_mb(size_t mb) {
    wait();
    tt_.resize(mb);
}

void ThreadPool::clear_heuristics() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& w : active_workers_) {
        if (w) w->clear_heuristics();
    }
}

uint64_t ThreadPool::total_nodes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    uint64_t sum = 0;
    for (const auto& w : active_workers_) {
        if (w) sum += w->nodes();
    }
    return sum;
}

SearchResult ThreadPool::search_sync(const Position& pos,
                                     const SearchLimits& limits,
                                     const SearchConfig& config,
                                     InfoCallback info_cb,
                                     YieldCallback yield_cb) {
    wait();
    stop_flag_.store(false, std::memory_order_relaxed);
    ponder_flag_.store(limits.ponder, std::memory_order_relaxed);
    tt_.new_search();

    SearchWorker worker(0, tt_, stop_flag_, ponder_flag_, nnue_net_, tb_);
    return worker.search(pos, limits, config, std::move(info_cb), std::move(yield_cb));
}

void ThreadPool::start_search(const Position& pos,
                              const SearchLimits& limits,
                              const SearchConfig& config,
                              InfoCallback info_cb,
                              BestMoveCallback bestmove_cb) {
    stop();
    wait();

    stop_flag_.store(false, std::memory_order_relaxed);
    ponder_flag_.store(limits.ponder, std::memory_order_relaxed);
    searching_.store(true, std::memory_order_release);
    tt_.new_search();

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
    SearchWorker worker(0, tt_, stop_flag_, ponder_flag_, nnue_net_, tb_);
    SearchResult res = worker.search(pos, limits, config, info_cb);
    searching_.store(false, std::memory_order_release);
    if (bestmove_cb) bestmove_cb(res.best_move, res.ponder_move);
#else
    int threads = num_threads_;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        active_workers_.clear();
        active_workers_.reserve(static_cast<size_t>(threads));
        for (int i = 0; i < threads; ++i) {
            active_workers_.push_back(std::make_unique<SearchWorker>(
                i, tt_, stop_flag_, ponder_flag_, nnue_net_, tb_));
        }
    }

    main_thread_ = std::thread([this, pos, limits, config, info_cb, bestmove_cb, threads]() {
        // Launch Lazy SMP helper threads
        helper_threads_.clear();
        for (int i = 1; i < threads; ++i) {
            SearchWorker* helper = active_workers_[static_cast<size_t>(i)].get();
            SearchLimits helper_limits = limits;
            helper_limits.nodes = 0;  // helpers stop with stop_flag_
            helper_threads_.emplace_back([helper, pos, helper_limits, config]() {
                helper->search(pos, helper_limits, config, nullptr);
            });
        }

        // Main thread search
        SearchWorker* main_worker = active_workers_[0].get();
        SearchResult res = main_worker->search(pos, limits, config, info_cb);

        // Wait if UCI asked for infinite/ponder and search ended at MAX_PLY naturally
        // BEFORE setting stop_flag_ = true (otherwise we would exit immediately!).
        if ((limits.infinite || ponder_flag_.load(std::memory_order_relaxed)) &&
            !stop_flag_.load(std::memory_order_relaxed)) {
            while (!stop_flag_.load(std::memory_order_relaxed) &&
                   (limits.infinite || ponder_flag_.load(std::memory_order_relaxed))) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        }

        // Stop and join helper threads
        stop_flag_.store(true, std::memory_order_relaxed);
        for (auto& t : helper_threads_) {
            if (t.joinable()) t.join();
        }
        helper_threads_.clear();

        searching_.store(false, std::memory_order_release);
        if (bestmove_cb) bestmove_cb(res.best_move, res.ponder_move);
    });
#endif
}

void ThreadPool::stop() {
    stop_flag_.store(true, std::memory_order_relaxed);
    ponder_flag_.store(false, std::memory_order_relaxed);
}

void ThreadPool::ponderhit() {
    ponder_flag_.store(false, std::memory_order_relaxed);
}

void ThreadPool::wait() {
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
    if (main_thread_.joinable()) {
        main_thread_.join();
    }
#endif
}

}  // namespace waterfish
