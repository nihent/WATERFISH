# WATERFISH — Persistent Engineering Rules (`AGENTS.md`)

## Mission
Build **WATERFISH**, an independent, high-performance, standalone C++20 UCI chess engine and companion browser-based play/analysis website (powered by the same engine core compiled to WebAssembly).

## Non-Negotiable Rules
1. **Complete independence**: Never copy Stockfish source code, NNUE weights, or proprietary assets. Never wrap or delegate search/evaluation to Stockfish or any external engine/API.
2. **No fake implementations**: Never generate random moves, mock evaluations, fake benchmarks, or invented Elo numbers. Every claim about strength or speed must come from reproducible commands run on this codebase.
3. **Correctness before speed**: Every board/movegen change must pass `waterfish_tests` (including perft at verified depths) before proceeding.
4. **Two products only**:
   - Product A: Standalone native UCI executable (`waterfish`) with no required GUI.
   - Product B: Companion static website (`website/`) running WATERFISH via WebAssembly inside a Web Worker.
   - No dedicated desktop GUI, database, auth, payment system, or server-side engine execution.
5. **Clean protocol separation**: UCI communication uses `stdin`/`stdout` exclusively. Diagnostics go to `stderr` or UCI `info string ...`. Never freeze on `stop` or `quit`.
6. **Modular C++20 architecture**: Keep engine code under `engine/include/waterfish/` and `engine/src/`, shared with `wasm/`. Keep compiler-specific SIMD guarded with runtime/compile-time checks and always provide a portable generic fallback.
7. **NNUE honesty**: Document exact network provenance, architecture (`WFNN v1`), training data origin, and validation metrics. Never label a randomly initialized network as trained.
8. **Verify continuously**: After every milestone, compile, run unit tests (`ctest`), run UCI integration tests, and record actual output in `documentation/PROGRESS.md` and `documentation/BENCHMARKS.md`.
9. **Build portability**: Support Linux (`x86-64`, `SSE4.1`, `AVX2`, `BMI2`, `native`), Windows cross-compile (`x86_64-w64-mingw32-g++`), macOS configs (in CMake & CI), and WebAssembly (`emcc`).

## Key Paths
- Engine core: `engine/include/waterfish/`, `engine/src/`, `engine/tests/`
- Networks: `networks/` (`.wfnn` binary format)
- Training pipeline: `training/`
- WASM bridge: `wasm/`
- Companion website: `website/`
- Integration tests: `tests/test_uci_integration.py`
- Benchmarks & tournaments: `benchmarks/`
- Releases: `releases/{windows,linux,macos,checksums,manifests}/`
- Docs: `documentation/`

## Verification Commands
```bash
# Configure & build native engine + tests
cmake -S engine -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-native -j
ctest --test-dir build-native --output-on-failure

# Run built-in perft / bench
./build-native/waterfish perft 5
./build-native/waterfish bench

# UCI integration tests
python3 tests/test_uci_integration.py ./build-native/waterfish
```
