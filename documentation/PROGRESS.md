# WATERFISH Progress Report

Updated: 2026-12-30

## Completed Milestones
- [x] **Phase 0 — Research & Planning**: `AGENTS.md`, `ARCHITECTURE.md`, `ROADMAP.md`, `NNUE_FORMAT.md`, `UCI_REFERENCE.md`, `.gitignore`, `LICENSE`, `README.md`.
- [x] **Phase 1 — Chess Foundation**: 64-bit bitboards, deterministic magic sliding attacks (optional BMI2 PEXT), Zobrist hashing, strict FEN validation, exact make/unmake, check/pin/evasion legal move generator, repetition/50-move/insufficient-material draw detection, SEE. **Verified:** 6/6 perft suites pass (Startpos d5, Kiwipete d4, Pos 3 d5, Pos 4 d4, Pos 5 d4, Pos 6 d4).
- [x] **Phase 2 — Working UCI Engine**: Full UCI protocol (`uci`, `isready`, `ucinewgame`, `position`, `go`, `stop`, `ponderhit`, `setoption`, `debug`, `quit`), options (`Hash`, `Threads`, `MultiPV`, `Move Overhead`, `Clear Hash`, `Use NNUE`, `EvalFile`, `SyzygyPath`, `UCI_Chess960`), async search, safe stop. **Verified:** 9/9 UCI integration tests pass with clean stderr.
- [x] **Phase 3 — Search Engine**: Iterative deepening, negamax, PVS, aspiration windows, lockless-friendly TT with mate ply adjustment, quiescence search with delta/SEE pruning, MVV-LVA + killer + history + countermove ordering, NMP, RFP, FP, LMR, check & singular extensions, MultiPV, time management.
- [x] **Phase 4 — NNUE (`WFNN v1`) & Training Pipeline**: Independent `768 -> 256x2 -> SCReLU -> 1` architecture, AVX2/SSE4.1/scalar SIMD paths, strict FNV-1a checksum & header validation, incremental dual-perspective accumulator stack matching full refresh bit-for-bit, pure NumPy self-play data generator (`generate_data.py`), Adam trainer (`train.py`), baseline trained network (`networks/wfnn-v1-baseline.wfnn`), and Python↔C++ cross-verifier (`verify_network.py`).
- [x] **Phase 5 — Multi-Threading & CPU Tiers**: Lazy SMP `ThreadPool` (1–64 threads) + Linux/Windows builds for `generic` x86-64 and `avx2` tiers.
- [x] **Phase 6 — Strength Testing & Benchmarks**: Reproducible `run_bench.py`, color-balanced UCI tournament & SPRT runner (`run_tournament.py`), real recorded matches (`WFNNv1 vs Handcrafted`, `WATERFISH vs Stockfish 16`).
- [x] **Phase 7 — WebAssembly Build**: Shared C++20 core compiled via Emscripten to `242 KB` `waterfish.wasm` + `81 KB` `waterfish.js`, smoke-tested in Node.js (811k NPS depth 5 Sicilian), wired into classic Web Worker (`waterfish-worker.js`).
- [x] **Phase 8 — Companion Website**: React + TypeScript + Vite + Tailwind CSS site with obsidian/graphite/electric-blue theme (`Home`, `Play`, `Analysis`, `Download`, `Documentation`). Production build (`tsc && vite build`) verified green.
- [x] **Phase 9 — Native Releases**: Packaged `waterfish-0.2.0-windows-x86_64-{generic,avx2}.zip` (static MinGW-w64 PE32+ `.exe`) and `waterfish-0.2.0-linux-x86_64-{generic,avx2}.tar.gz` with `SHA256SUMS.txt` and `release-0.2.0.json` manifest; GitHub Actions CI workflow (`.github/workflows/ci.yml`) configured for Linux, Windows, and macOS ARM64.

## Next Steps (Phase 10 — Continuous Improvement)
1. Scale NNUE training data from 120 shallow self-play games to 100k–1M+ positions (high-depth self-play or permissively licensed datasets) and validate via multi-hundred-game SPRT runs.
2. Add optional Fathom backend integration for active Syzygy WDL/DTZ probing (currently directory detection + honest graceful fallback).
3. Implement full UCI_Chess960 castling support.
4. Profile and tune LMR, NMP, RFP, history gravity, and time management via SPSA/SPRT.
5. Upgrade WFNN architecture (HalfKAv2-style king-bucketed features + deeper hidden layers) once training dataset scales.
