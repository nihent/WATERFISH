#include "waterfish/uci.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <iostream>
#include <sstream>
#include "waterfish/evaluation.h"
#include "waterfish/perft.h"
#include "waterfish/zobrist.h"

namespace waterfish {

namespace {

std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool parse_i64(const std::string& s, int64_t& out) {
    if (s.empty()) return false;
    try {
        size_t pos = 0;
        long long v = std::stoll(s, &pos);
        if (pos != s.size()) return false;
        out = static_cast<int64_t>(v);
        return true;
    } catch (...) {
        return false;
    }
}

}  // namespace

UCI::UCI(OutputCallback out_cb) : out_cb_(std::move(out_cb)) {
    bitboards::init();
    zobrist::init();
    if (!out_cb_) {
        out_cb_ = [](const std::string& line) {
            std::cout << line << std::endl;
        };
    }
    pool_.set_tablebases(&tb_);
    pool_.set_nnue_network(&nnue_);
}

UCI::~UCI() {
    stop_search();
    pool_.wait();
}

void UCI::emit(const std::string& line) {
    if (out_cb_) out_cb_(line);
}

void UCI::emit_debug(const std::string& msg) {
    if (debug_) emit("info string debug " + msg);
}

void UCI::stop_search() {
    pool_.stop();
}

std::string UCI::format_score(Score s) {
    if (s >= SCORE_MATE_IN_MAX) {
        int plies = SCORE_MATE - s;
        int moves = (plies + 1) / 2;
        return "mate " + std::to_string(std::max(1, moves));
    }
    if (s <= SCORE_MATED_IN_MAX) {
        int plies = s + SCORE_MATE;
        int moves = (plies + 1) / 2;
        return "mate -" + std::to_string(std::max(1, moves));
    }
    return "cp " + std::to_string(s);
}

std::string UCI::format_info(const SearchInfo& info) {
    std::ostringstream oss;
    oss << "info depth " << info.depth
        << " seldepth " << info.seldepth
        << " multipv " << info.multipv
        << " score " << format_score(info.score);
    if (info.bound == BOUND_LOWER) oss << " lowerbound";
    else if (info.bound == BOUND_UPPER) oss << " upperbound";
    oss << " nodes " << info.nodes
        << " nps " << info.nps
        << " hashfull " << info.hashfull
        << " time " << info.time_ms;
    if (!info.currmove.is_none()) {
        oss << " currmove " << info.currmove.to_uci();
        if (info.currmovenumber > 0) {
            oss << " currmovenumber " << info.currmovenumber;
        }
    }
    if (!info.pv.empty()) {
        oss << " pv";
        for (Move m : info.pv) {
            oss << ' ' << m.to_uci();
        }
    }
    return oss.str();
}

void UCI::handle_uci() {
    emit(std::string("id name ") + ENGINE_NAME + " " + ENGINE_VERSION);
    emit(std::string("id author ") + ENGINE_AUTHOR);
    emit("option name Hash type spin default 64 min 1 max 4096");
    emit("option name Threads type spin default 1 min 1 max 64");
    emit("option name MultiPV type spin default 1 min 1 max 16");
    emit("option name Move Overhead type spin default 30 min 0 max 5000");
    emit("option name Clear Hash type button");
    emit("option name Use NNUE type check default false");
    emit("option name EvalFile type string default <empty>");
    emit("option name SyzygyPath type string default <empty>");
    emit("option name UCI_Chess960 type check default false");
    emit("info string SIMD backend: " + std::string(nnue::Network::simd_backend()));
    emit("uciok");
}

void UCI::handle_setoption(const std::string& args) {
    std::string lower = to_lower(args);
    size_t name_pos = lower.find("name ");
    if (name_pos == std::string::npos) {
        emit("info string error setoption missing name");
        return;
    }

    size_t val_pos = lower.find(" value ", name_pos + 5);
    std::string name;
    std::string value;
    if (val_pos != std::string::npos) {
        name = trim(args.substr(name_pos + 5, val_pos - (name_pos + 5)));
        value = trim(args.substr(val_pos + 7));
    } else {
        name = trim(args.substr(name_pos + 5));
    }

    std::string lname = to_lower(name);
    if (lname == "hash") {
        int64_t v = 64;
        if (!parse_i64(value, v) || v < 1 || v > 4096) {
            emit("info string error invalid Hash value: " + value);
            return;
        }
        pool_.set_hash_size_mb(static_cast<size_t>(v));
        emit_debug("Hash set to " + std::to_string(pool_.hash_size_mb()) + " MiB");
    } else if (lname == "threads") {
        int64_t v = 1;
        if (!parse_i64(value, v) || v < 1 || v > 64) {
            emit("info string error invalid Threads value: " + value);
            return;
        }
        pool_.wait();
        pool_.set_thread_count(static_cast<int>(v));
        emit_debug("Threads set to " + std::to_string(pool_.thread_count()));
    } else if (lname == "multipv") {
        int64_t v = 1;
        if (!parse_i64(value, v) || v < 1 || v > 16) {
            emit("info string error invalid MultiPV value: " + value);
            return;
        }
        config_.multipv = static_cast<int>(v);
    } else if (lname == "move overhead") {
        int64_t v = 30;
        if (!parse_i64(value, v) || v < 0 || v > 5000) {
            emit("info string error invalid Move Overhead value: " + value);
            return;
        }
        config_.move_overhead_ms = static_cast<int>(v);
    } else if (lname == "clear hash") {
        pool_.wait();
        pool_.clear_hash();
        pool_.clear_heuristics();
        emit_debug("Hash cleared");
    } else if (lname == "use nnue") {
        std::string lv = to_lower(value);
        if (lv == "true") {
            if (!nnue_.is_loaded()) {
                emit("info string warning Use NNUE enabled but no valid EvalFile loaded; using handcrafted eval");
                config_.use_nnue = false;
            } else {
                config_.use_nnue = true;
            }
        } else if (lv == "false") {
            config_.use_nnue = false;
        } else {
            emit("info string error invalid Use NNUE value: " + value);
        }
    } else if (lname == "evalfile") {
        eval_file_ = value;
        if (value.empty() || value == "<empty>") {
            config_.use_nnue = false;
            emit("info string EvalFile cleared; using handcrafted eval");
        } else {
            std::string err;
            if (nnue_.load_from_file(value, &err)) {
                pool_.set_nnue_network(&nnue_);
                config_.use_nnue = true;
                emit("info string Loaded WFNN network: " + nnue_.description() +
                     (nnue_.is_trained() ? " [trained]" : " [untrained]"));
            } else {
                config_.use_nnue = false;
                emit("info string error " + err);
            }
        }
    } else if (lname == "syzygypath") {
        syzygy_path_ = value;
        std::string msg;
        tb_.init(value, &msg);
        emit("info string " + msg);
    } else if (lname == "uci_chess960") {
        uci_chess960_ = (to_lower(value) == "true");
        if (uci_chess960_) {
            emit("info string warning UCI_Chess960 is not yet implemented; standard chess rules apply");
        }
    } else {
        emit_debug("Ignoring unknown option: " + name);
    }
}

void UCI::handle_position(const std::string& args) {
    pool_.stop();
    pool_.wait();

    std::istringstream iss(args);
    std::string token;
    if (!(iss >> token)) {
        emit("info string error position command missing arguments");
        return;
    }

    std::string fen;
    std::string next_tok;
    bool has_moves = false;

    if (token == "startpos") {
        fen = STARTPOS_FEN;
        if (iss >> next_tok) {
            if (next_tok == "moves") has_moves = true;
        }
    } else if (token == "fen") {
        std::vector<std::string> fen_parts;
        while (iss >> next_tok) {
            if (next_tok == "moves") {
                has_moves = true;
                break;
            }
            fen_parts.push_back(next_tok);
        }
        for (size_t i = 0; i < fen_parts.size(); ++i) {
            if (i > 0) fen += ' ';
            fen += fen_parts[i];
        }
    } else {
        emit("info string error unknown position type: " + token);
        return;
    }

    Position candidate;
    std::string err;
    if (!candidate.set_fen(fen, &err)) {
        emit("info string error invalid FEN: " + err);
        return;
    }

    if (has_moves) {
        std::string move_str;
        while (iss >> move_str) {
            Move m = candidate.parse_uci_move(move_str);
            if (m.is_none()) {
                emit("info string error illegal move in position: " + move_str);
                return;
            }
            candidate.make_move(m);
        }
    }

    pos_ = candidate;
}

bool UCI::parse_go_limits(const std::string& args, const Position& pos,
                          SearchLimits& limits, std::string* error) {
    limits = SearchLimits{};
    std::istringstream iss(args);
    std::string tok;

    while (iss >> tok) {
        int64_t val = 0;
        if (tok == "depth") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 1) {
                if (error) *error = "invalid depth";
                return false;
            }
            limits.depth = static_cast<int>(std::min<int64_t>(val, MAX_PLY - 2));
        } else if (tok == "nodes") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 1) {
                if (error) *error = "invalid nodes";
                return false;
            }
            limits.nodes = static_cast<uint64_t>(val);
        } else if (tok == "movetime") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 0) {
                if (error) *error = "invalid movetime";
                return false;
            }
            limits.movetime_ms = val;
        } else if (tok == "wtime") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 0) {
                if (error) *error = "invalid wtime";
                return false;
            }
            limits.time_ms[WHITE] = val;
        } else if (tok == "btime") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 0) {
                if (error) *error = "invalid btime";
                return false;
            }
            limits.time_ms[BLACK] = val;
        } else if (tok == "winc") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 0) {
                if (error) *error = "invalid winc";
                return false;
            }
            limits.inc_ms[WHITE] = val;
        } else if (tok == "binc") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 0) {
                if (error) *error = "invalid binc";
                return false;
            }
            limits.inc_ms[BLACK] = val;
        } else if (tok == "movestogo") {
            if (!(iss >> tok) || !parse_i64(tok, val) || val < 1) {
                if (error) *error = "invalid movestogo";
                return false;
            }
            limits.movestogo = static_cast<int>(val);
        } else if (tok == "infinite") {
            limits.infinite = true;
        } else if (tok == "ponder") {
            limits.ponder = true;
        } else if (tok == "searchmoves") {
            while (iss >> tok) {
                Move m = pos.parse_uci_move(tok);
                if (!m.is_none()) {
                    limits.search_moves.push_back(m);
                } else {
                    break;
                }
            }
        }
    }
    return true;
}

void UCI::handle_go(const std::string& args, bool sync_search) {
    SearchLimits limits;
    std::string err;
    if (!parse_go_limits(args, pos_, limits, &err)) {
        emit("info string error go " + err);
        emit("bestmove 0000");
        return;
    }

    auto info_cb = [this](const SearchInfo& info) {
        emit(format_info(info));
    };

    auto bestmove_cb = [this](Move best, Move ponder) {
        std::string line = "bestmove " + best.to_uci();
        if (!ponder.is_none()) {
            line += " ponder " + ponder.to_uci();
        }
        emit(line);
    };

    if (sync_search) {
        SearchResult res = pool_.search_sync(pos_, limits, config_, info_cb);
        bestmove_cb(res.best_move, res.ponder_move);
    } else {
        pool_.start_search(pos_, limits, config_, info_cb, bestmove_cb);
    }
}

void UCI::handle_perft(const std::string& args) {
    int64_t depth = 1;
    std::istringstream iss(args);
    std::string tok;
    if (iss >> tok) parse_i64(tok, depth);
    depth = std::clamp<int64_t>(depth, 0, 8);

    auto t0 = std::chrono::steady_clock::now();
    Position p = pos_;
    auto rows = perft::divide(p, static_cast<int>(depth));
    uint64_t total = 0;
    for (const auto& [m, n] : rows) {
        emit(m + ": " + std::to_string(n));
        total += n;
    }
    auto t1 = std::chrono::steady_clock::now();
    int64_t ms = std::max<int64_t>(
        1, std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count());
    uint64_t nps = (total * 1000ULL) / static_cast<uint64_t>(ms);
    emit("");
    emit("Nodes searched: " + std::to_string(total));
    emit("Time ms: " + std::to_string(ms) + " (" + std::to_string(nps) + " nps)");
}

uint64_t UCI::run_bench(int depth) {
    static constexpr const char* BENCH_FENS[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        "2rq1rk1/pp1bppbp/2np1np1/8/3NP3/1BN1BP2/PPPQ2PP/R3K2R w KQ - 3 10",
        "r1bqk2r/pp2bppp/2n1pn2/2pp4/2PP4/2N1PN2/PP3PPP/R1BQKB1R w KQkq - 0 6"
    };

    pool_.clear_hash();
    pool_.clear_heuristics();

    auto t0 = std::chrono::steady_clock::now();
    uint64_t total_nodes = 0;
    SearchLimits limits;
    limits.depth = std::clamp(depth, 1, 14);

    for (const char* fen : BENCH_FENS) {
        Position p;
        if (!p.set_fen(fen)) continue;
        SearchResult r = pool_.search_sync(p, limits, config_, nullptr);
        total_nodes += r.nodes;
        emit("bench pos " + std::to_string(r.nodes) + " nodes bestmove " +
             r.best_move.to_uci() + " score " + format_score(r.score));
    }

    auto t1 = std::chrono::steady_clock::now();
    int64_t ms = std::max<int64_t>(
        1, std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count());
    uint64_t nps = (total_nodes * 1000ULL) / static_cast<uint64_t>(ms);

    emit("===========================");
    emit("Total time (ms) : " + std::to_string(ms));
    emit("Nodes searched  : " + std::to_string(total_nodes));
    emit("Nodes/second    : " + std::to_string(nps));
    return total_nodes;
}

bool UCI::process_command(const std::string& raw_line, bool sync_search) {
    std::string line = trim(raw_line);
    if (line.empty()) return true;

    size_t sp = line.find(' ');
    std::string cmd = (sp == std::string::npos) ? line : line.substr(0, sp);
    std::string args = (sp == std::string::npos) ? "" : trim(line.substr(sp + 1));

    if (cmd == "uci") {
        handle_uci();
    } else if (cmd == "isready") {
        emit("readyok");
    } else if (cmd == "ucinewgame") {
        pool_.stop();
        pool_.wait();
        pool_.clear_hash();
        pool_.clear_heuristics();
    } else if (cmd == "setoption") {
        handle_setoption(args);
    } else if (cmd == "position") {
        handle_position(args);
    } else if (cmd == "go") {
        handle_go(args, sync_search);
    } else if (cmd == "stop") {
        pool_.stop();
        pool_.wait();
    } else if (cmd == "ponderhit") {
        pool_.ponderhit();
    } else if (cmd == "debug") {
        std::string v = to_lower(args);
        if (v == "on") debug_ = true;
        else if (v == "off") debug_ = false;
    } else if (cmd == "quit") {
        pool_.stop();
        pool_.wait();
        return false;
    } else if (cmd == "d") {
        emit(pos_.pretty());
    } else if (cmd == "eval") {
        Score hc = eval::evaluate_handcrafted(pos_);
        emit("Handcrafted eval (stm): " + std::to_string(hc) + " cp");
        if (nnue_.is_loaded()) {
            Score nn = nnue_.evaluate_fresh(pos_);
            emit("NNUE eval (stm): " + std::to_string(nn) + " cp (" +
                 (nnue_.is_trained() ? "trained" : "untrained") + ")");
        } else {
            emit("NNUE: not loaded");
        }
    } else if (cmd == "perft") {
        handle_perft(args);
    } else if (cmd == "bench") {
        int64_t d = 7;
        if (!args.empty()) parse_i64(args, d);
        run_bench(static_cast<int>(d));
    } else {
        emit("info string unknown command: " + cmd);
    }
    return true;
}

void UCI::loop() {
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!process_command(line, false)) break;
    }
}

}  // namespace waterfish
