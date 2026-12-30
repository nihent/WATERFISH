# WATERFISH Benchmarks & Strength Testing Log

All numbers below were generated directly on this repository's binaries and scripts. Zero invented Elo estimates or synthetic data.

## Hardware & Environment
- **CPU:** Intel Xeon Platinum 8581C @ 2.10 GHz (4 vCPUs, AVX2/BMI2/AVX-512)
- **OS:** Ubuntu 24.04 (`Linux 6.18.65 x86_64`)
- **Compiler:** GCC 13.3.0 (`-O3 -std=c++20 -msse4.1 -mavx2 -mpopcnt`)
- **WASM Toolchain:** Emscripten 3.1.6 (`waterfish.wasm` = 242 KB, `waterfish.js` = 81 KB)

## Speed Benchmarks (8-position `bench 9`, 1 thread, 64 MiB Hash)
| Build / Eval Mode | SIMD | Depth | Nodes | Time (ms) | NPS |
|-------------------|------|-------|-------|-----------|-----|
| Native AVX2 — Handcrafted tapered eval | AVX2 | 9 | 1,054,328 | 417 | **2,528,364** |
| Native AVX2 — WFNN v1 NNUE baseline | AVX2 | 9 | 12,408,235 | 4,721 | **2,628,306** |
| Native AVX2 — Handcrafted tapered eval | AVX2 | 8 | 418,726 | 150 | **2,791,506** |
| WebAssembly — Sicilian depth 5 (`go depth 5`) | SCALAR | 5 | 8,114 | 10 | **811,400** |
| Native AVX2 — Perft (`startpos` + pos3 d5) | AVX2 | 5 | 674,624 | 6 | **112,423,833** |

*Observation:* The incremental AVX2 `WFNN v1` evaluator achieves higher raw NPS (2.63M vs 2.53M), while searching more nodes at depth 9 because the tiny 120-game bootstrap network produces less sharp move differentiation than the handcrafted tapered evaluator.

Raw JSON artifacts:
- `benchmarks/baseline_avx2_d9.json`
- `benchmarks/baseline_nnue_avx2_d9.json`

## WFNN v1 Training Validation (`networks/wfnn-v1-baseline.wfnn`)
- **Dataset:** 120 WATERFISH self-play games, depth 3, 8,356 unique positions (`training/data/selfplay_v1.epd`)
- **Float Validation (15% holdout):** RMSE = 77.25 cp, MAE = 44.13 cp, Pearson r = +0.9706
- **Quantized Validation (200-pos sample):** MAE = 40.05 cp, Pearson r = +0.9773
- **Python ↔ C++ Inference Check (`training/verify_network.py`):** 0 cp diff across all legal test positions

## Color-Balanced Tournament Baselines (1 thread, 80 ms/move)
| Match | Games | W–D–L (Engine 1) | Draw Rate | Notes |
|-------|-------|------------------|-----------|-------|
| `WATERFISH-WFNNv1` vs `WATERFISH-Handcrafted` | 8 | 0–0–8 | 0.0% | Expected: 120-game shallow bootstrap network trails handcrafted eval; handcrafted remains default until WFNN scales. |
| `WATERFISH 0.2.0` vs `Stockfish 16` | 4 | 0–0–4 | 0.0% | Baseline survival lengths: 80, 123, 114, 43 plies. Competing with Stockfish remains the long-term research target. |

Raw JSON artifacts:
- `benchmarks/wfnn_vs_handcrafted.json`
- `benchmarks/waterfish_vs_stockfish16.json`
