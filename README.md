# WATERFISH

**WATERFISH** is an independent, high-performance, standalone **C++20 UCI chess engine** with an independently designed NNUE architecture (`WFNN v1`), Lazy SMP multi-threading, a Python training pipeline, a WebAssembly build, and a companion web interface for playing and analyzing positions directly in the browser.

> **Honest Strength Statement:** WATERFISH is a serious, active long-term engineering project. Competing with and surpassing the latest Stockfish is a **long-term research objective**, not a current claim. All speed, validation, and match metrics in this repository come strictly from reproducible commands run on this codebase.

## Deliverables
1. **WATERFISH Native Engine (`engine/`)**: Standalone executable implementing the Universal Chess Interface (UCI). Load it directly into Cute Chess, Arena, BanksiaGUI, En Croissant, Lucas Chess, or any UCI-compatible GUI. No custom desktop app required.
2. **WATERFISH Companion Website (`website/`)**: Static React + TypeScript + Vite + Tailwind CSS site running the exact same C++20 engine compiled to WebAssembly inside a Web Worker (`wasm/`).

## Quick Build (Native Linux / macOS)
```bash
cmake -S engine -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release -DWATERFISH_ARCH=avx2
cmake --build build-native -j
ctest --test-dir build-native --output-on-failure
./build-native/waterfish bench 9
```
Use `-DWATERFISH_ARCH=generic` for maximum CPU compatibility or `-DWATERFISH_ARCH=native` for local tuning.

## Cross-Compile Windows Standalone Executable
```bash
./scripts/build_windows.sh generic   # Safe x86-64 baseline
./scripts/build_windows.sh avx2      # Faster AVX2 build
```

## Build WebAssembly Engine
```bash
./scripts/build_wasm.sh
```

## Run Companion Website
```bash
cd website
npm install
npm run dev       # Local dev server
npm run build     # Production static bundle in website/dist/
```

## Using WATERFISH in an External Chess GUI
1. Download the archive for your OS and CPU tier (generic x86-64 works on all modern CPUs; AVX2 is faster on Haswell/Zen+ and newer).
2. Extract `waterfish.exe` (Windows) or `waterfish` (Linux) and optionally `wfnn-v1-baseline.wfnn`.
3. Open your UCI-compatible GUI (Cute Chess, Arena, BanksiaGUI, En Croissant, Lucas Chess) → **Add Engine** → select the executable.
4. Configure `Hash`, `Threads`, `MultiPV`, and optionally `EvalFile`.

## Verification Suite
- **Unit & Perft tests (GoogleTest)**: `ctest --test-dir build-native --output-on-failure` (25/25 passing)
- **UCI integration suite**: `python3 tests/test_uci_integration.py ./build-native/waterfish` (9/9 passing)
- **WFNN cross-check**: `/usr/bin/python3 training/verify_network.py --engine ./build-native/waterfish --network networks/wfnn-v1-baseline.wfnn`
- **Benchmarks & Tournaments**: `benchmarks/run_bench.py`, `benchmarks/run_tournament.py`

## Repository Layout
```
WATERFISH/
├── engine/         C++20 core, UCI loop, search, NNUE, evaluation, GoogleTest suite
├── networks/       WFNN v1 binary network files & provenance notes
├── training/       Pure NumPy WFNN v1 data generator, trainer & verifier
├── wasm/           Emscripten C API bridge compiling shared engine core
├── website/        React + TypeScript + Vite + Tailwind companion site
├── tests/          Python UCI integration tests
├── benchmarks/     Reproducible benchmark & color-balanced SPRT tournament scripts
├── scripts/        Build & release packaging scripts
├── releases/       Packaged Linux/Windows archives, checksums & manifests
├── documentation/  Architecture, Roadmap, UCI, NNUE format, Benchmarks & Progress
└── .github/        CI workflow definitions
```

## License
All Rights Reserved — Copyright © 2026 **Made and developed by Nihent • India**. See [`LICENSE`](LICENSE). You may play with the engine (app, web, or API) and download the code strictly for personal learning. Modifying, selling, redistributing, claiming ownership, or changing credit is strictly prohibited. Zero Stockfish source code or NNUE weights are included.
