#pragma once

#include <functional>
#include <string>
#include "waterfish/nnue.h"
#include "waterfish/position.h"
#include "waterfish/search.h"
#include "waterfish/syzygy.h"
#include "waterfish/threading.h"

namespace waterfish {

using OutputCallback = std::function<void(const std::string&)>;

class UCI {
public:
    explicit UCI(OutputCallback out_cb = nullptr);
    ~UCI();

    // Blocking stdin loop (used by native executable).
    void loop();

    // Process a single UCI line. Returns false when "quit" is received.
    bool process_command(const std::string& line, bool sync_search = false);

    // Expose internals for integration/unit tests
    const Position& position() const { return pos_; }
    const SearchConfig& config() const { return config_; }
    const nnue::Network& nnue() const { return nnue_; }

    void set_output_callback(OutputCallback cb) { out_cb_ = std::move(cb); }
    void stop_search();

    // Built-in benchmark suite returning total nodes searched.
    uint64_t run_bench(int depth = 7);

    // Static helpers for parsing (unit-tested directly)
    static bool parse_go_limits(const std::string& args, const Position& pos,
                                SearchLimits& limits, std::string* error = nullptr);
    static std::string format_score(Score s);
    static std::string format_info(const SearchInfo& info);

private:
    void emit(const std::string& line);
    void emit_debug(const std::string& msg);
    void handle_uci();
    void handle_setoption(const std::string& args);
    void handle_position(const std::string& args);
    void handle_go(const std::string& args, bool sync_search);
    void handle_perft(const std::string& args);

    OutputCallback out_cb_;
    Position pos_;
    SearchConfig config_{};
    nnue::Network nnue_;
    syzygy::Tablebases tb_;
    ThreadPool pool_;
    bool debug_ = false;
    bool uci_chess960_ = false;
    std::string eval_file_;
    std::string syzygy_path_;
};

}  // namespace waterfish
