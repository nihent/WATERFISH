# WATERFISH Networks (`networks/`)

## `wfnn-v1-baseline.wfnn`
- **Format:** WFNN v1 (`768 -> 256×2 -> SCReLU -> 1`, 394,860 bytes, FNV-1a checksum verified)
- **Flags:** `1` (trained)
- **Training Data Provenance:** 120 self-play games generated exclusively by WATERFISH (`training/generate_data.py`), yielding 8,356 unique `(FEN | cp)` positions labeled by WATERFISH's independent handcrafted tapered evaluation + depth-3 search.
- **License:** Original generated data — Proprietary All Rights Reserved (Copyright © 2026 Nihent • India). See [`../LICENSE`](../LICENSE). Zero Stockfish weights or proprietary datasets.
- **Validation Metrics:** See `wfnn-v1-baseline.wfnn.training.json` (quantized sample MAE ~40.05 cp, Pearson r ~0.9773 against handcrafted teacher).
- **Important Caveat:** Because this baseline is distilled from WATERFISH's own shallow handcrafted search, it validates the end-to-end training/serialization/inference pipeline and gives real NNUE evaluation — it is **not** a grandmaster-strength network. Scaling strength requires much larger high-depth datasets and iterative SPRT-tested training runs.
