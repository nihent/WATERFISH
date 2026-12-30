# WATERFISH Development Roadmap

| Phase | Milestone | Verification Gate |
|-------|-----------|-------------------|
| 0 | Research, architecture, AGENTS.md, skeleton | Docs created, toolchain verified |
| 1 | Chess foundation (bitboards, position, movegen, perft) | All GoogleTest unit tests + perft pass |
| 2 | First working UCI engine | UCI handshake, legal moves, stop/quit tested |
| 3 | Alpha-beta search engine (PVS, TT, LMR, NMP, SEE, history) | Tactical suite + deterministic depth tests |
| 4 | NNUE inference (`WFNN v1`) + Python training pipeline | Loader validation, incremental==refresh test, real training run |
| 5 | Performance (AVX2/SSE4.1 SIMD, Lazy SMP threads, TT tuning) | Bench comparison without correctness regression |
| 6 | Strength testing (tournament runner, SPRT, Stockfish baseline) | Real recorded match logs & Elo CI |
| 7 | WebAssembly build (shared C++ core + Web Worker bridge) | Node/browser WASM test returning legal moves & PV |
| 8 | Companion website (Home, Play, Analysis, Download, Docs) | Production Vite build + verified real WASM integration |
| 9 | Native releases (Linux + Windows cross-compile + macOS CI) | Packaged archives + SHA-256 checksums + manifests |
| 10 | Continuous research & improvement | Measurable SPRT-validated patches |

## Long-Term Research Objective
Compete with and eventually exceed Stockfish through disciplined, measured engineering:
1. Scale NNUE training data via self-play + verified public games (documented licensing).
2. Explore HalfKP / HalfKAv2_hm bucketed feature transformers and multi-layer architectures.
3. Tune search parameters (LMR, RFP, NMP, history gravity, time management) with SPSA/SPRT.
4. Expand endgame tablebase probing (optional Syzygy via Fathom when integrated).
5. Continuously benchmark on fixed hardware with color-balanced openings.
