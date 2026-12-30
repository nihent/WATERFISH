# WATERFISH — Architecture Document

## Overview
WATERFISH is an independent C++20 chess engine designed around a clean, modular core shared between the native UCI executable and the Emscripten WebAssembly build.

## High-Level Module Graph

```
                    +-------------------+
                    |   UCI / WASM API  |
                    |  (uci.h / wasm/)  |
                    +---------+---------+
                              |
                    +---------v---------+
                    |  Engine / Threads |
                    |   (threading.h)   |
                    +---------+---------+
                              |
          +-------------------+-------------------+
          |                                       |
+---------v---------+                   +---------v---------+
|   Search Engine   |                   | Transposition Tbl |
|    (search.h)     |<----------------->| (transposition.h) |
+----+----+----+----+                   +-------------------+
     |    |    |
     |    |    +--------------+
     |    |                   |
+----v----v----+    +---------v---------+    +--------------+
|   Position   |    |    Evaluation     |    |   Syzygy TB  |
| (position.h) |    | (evaluation.h)    |    |  (syzygy.h)  |
+----+----+----+    +---------+---------+    +--------------+
     |    |                   |
     |    |         +---------v---------+
+----v----v----+    |    NNUE (WFNN)    |
|   MoveGen    |    |     (nnue.h)      |
| (movegen.h)  |    +-------------------+
+----+----+----+
     |    |
+----v----v----+
|  Bitboards   |
| (bitboard.h) |
+--------------+
```

## Board Representation
- 64-bit bitboards (`uint64_t`), little-endian rank-file mapping (`a1 = 0`, `h8 = 63`).
- `pieceBB[color][pieceType]` (2 x 6) and `occ[color]` + `occAll`.
- Mailbox `board[64]` storing `Piece` for O(1) piece lookup during captures, make/unmake, and SEE.
- Pre-sized state history (`StateInfo`) storing exact reversible metadata: castling rights, en-passant square, halfmove clock, captured piece, Zobrist key, pawn key, pinned/checkers bitboards, and repetition counter.
- Incremental Zobrist hashing with deterministic SplitMix64 seed.

## Sliding Attack Generation
- Compile-free magic bitboards initialized deterministically at startup (`bitboards::init()`), using validated magic multipliers and minimal shift tables for rooks and bishops.
- Optionally uses hardware BMI2 `_pext_u64` only on builds compiled with `-DUSE_PEXT` on supported CPUs.
- Generic portable fallback works on every x86-64, ARM64, and WASM target.

## Search Engine Architecture
All heuristics are gated by `SearchConfig` flags so individual ideas can be toggled, benchmarked, and SPRT-tested:
- Iterative deepening with aspiration windows
- Principal Variation Search (PVS) over Negamax alpha-beta
- Transposition Table (Zobrist key verification, replacement by depth/age, exact/lower/upper bounds, mate-score ply adjustment)
- Quiescence search with stand-pat, delta pruning, capture/promotion ordering, and SEE filtering
- Move ordering: TT move -> good captures (MVV-LVA + SEE) -> promotions -> killer moves -> countermove -> quiet history heuristic -> bad captures
- Null Move Pruning (NMP) with zugzwang protection (requires non-pawn material)
- Reverse Futility Pruning (RFP)
- Futility Pruning (FP)
- Late Move Reductions (LMR) with logarithmic reduction table and re-search on fail-high
- Check extensions (+1 ply when in check)
- Singular extensions (toggleable, implemented cleanly at non-root TT nodes)
- MultiPV loop with excluded root moves
- Lazy SMP parallel search (shared lockless-friendly TT with XOR key verification, per-thread history/killers/accumulators)

## Evaluation
1. **Handcrafted Tapered Eval (PeSTO-inspired independent baseline)**:
   - Middlegame/Endgame phase interpolation based on remaining non-pawn material
   - Material + piece-square tables, bishop pair, passed pawns, doubled/isolated pawns, rook on open/semi-open file, king safety pawn shield, basic mobility
   - Strictly deterministic, zero external dependencies
2. **NNUE (`WFNN v1`)**:
   - Independent architecture: `768 -> 256 (per side) -> SCReLU -> 1` (compact, fast, exact integer accumulator)
   - Dual-perspective accumulator (`int16_t[256]` for White and Black) maintained incrementally on every `make_move`/`unmake_move`
   - Optional hidden layer version (`WFNN v1` supports `768 -> 256x2 -> 32 -> 1` or direct `768 -> 256x2 -> 1`; see `NNUE_FORMAT.md`)
   - SIMD-accelerated inference (AVX2 / SSE4.1 / portable scalar fallback)
   - Strict binary header validation (`WFNN` magic, version, architecture hash, FNV-1a checksum)

## WebAssembly Architecture
- Compiles the exact same C++ `waterfish_core` library with Emscripten.
- Exposes a minimal C API (`wf_init`, `wf_command`, `wf_set_output_cb`, `wf_stop`) wrapped by a Web Worker (`website/src/engine/waterfish.worker.ts`).
- Single-threaded baseline requires no special COOP/COEP headers, ensuring universal static hosting compatibility.
- Search chunks yield periodically or run cleanly inside the dedicated Web Worker so the browser UI thread never freezes.
