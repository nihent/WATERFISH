# WATERFISH NNUE Binary Format (`WFNN v1`)

## Design Goals
- Completely independent format owned by WATERFISH.
- Self-describing header with magic bytes, version, architecture parameters, quantization scales, and checksum so corrupted or incompatible networks are rejected safely.
- Fast memory-aligned loading on desktop CPUs and WebAssembly.

## Network Architecture (`WFNN v1` — `768 -> 256x2 -> 1` with SCReLU)
- **Inputs (768 features per perspective)**:
  - Feature index for perspective `p` (White = 0, Black = 1):
    - `relColor = (pieceColor == p) ? 0 : 1` (0 = friendly, 1 = enemy)
    - `relSquare = (p == WHITE) ? sq : (sq ^ 56)` (rank flip for Black perspective)
    - `featureIndex = relColor * 384 + pieceType * 64 + relSquare`
    - where `pieceType` is `PAWN=0, KNIGHT=1, BISHOP=2, ROOK=3, QUEEN=4, KING=5`.
- **Feature Transformer (`768 -> 256`)**:
  - Shared weights `ft_weight[768][256]` (`int16_t`), bias `ft_bias[256]` (`int16_t`).
  - Both White and Black perspectives accumulate independently and update incrementally on piece moves/captures/castling/promotions.
- **Activation**:
  - **SCReLU** (Squared Clipped ReLU): `v = clamp(acc[i], 0, QA); out = v * v`.
- **Output Layer (`512 -> 1`)**:
  - First 256 units correspond to the **side-to-move** perspective; next 256 units correspond to the **opponent** perspective.
  - Weights `out_weight[512]` (`int16_t`), bias `out_bias` (`int32_t`).
  - Quantization constants: `QA = 255`, `QB = 64`, `SCALE = 400`.
  - Formula:
    ```
    sum = out_bias + sum_{i=0..255} (screlu(stm[i]) * out_weight[i] + screlu(nstm[i]) * out_weight[256 + i])
    eval_cp = (sum / QA) * SCALE / (QA * QB)
    ```
    (Wait: using `int64_t` accumulator for exact integer arithmetic with zero overflow! `screlu(x)` fits in `0..65025`, times `int16_t` fits in `~2^31`, summed over 512 fits easily in `int64_t`.)

## Binary Layout (Little-Endian)
| Offset | Size (bytes) | Field | Description |
|--------|--------------|-------|-------------|
| 0 | 4 | `magic` | ASCII `"WFNN"` (`0x4E4E4657` LE) |
| 4 | 4 | `version` | `uint32_t` = `1` |
| 8 | 4 | `input_size` | `uint32_t` = `768` |
| 12 | 4 | `hidden_size` | `uint32_t` = `256` |
| 16 | 4 | `qa` | `uint32_t` = `255` |
| 20 | 4 | `qb` | `uint32_t` = `64` |
| 24 | 4 | `scale` | `uint32_t` = `400` |
| 28 | 4 | `flags` | `uint32_t` (bit 0 = trained, 0 = untrained/baseline init) |
| 32 | 8 | `payload_fnv1a` | `uint64_t` FNV-1a checksum of payload bytes |
| 40 | 64 | `description` | Null-terminated UTF-8 provenance description |
| 104 | `768*256*2` | `ft_weight` | `int16_t[768 * 256]` (row-major by feature) |
| 393320 | `256*2` | `ft_bias` | `int16_t[256]` |
| 393832 | `512*2` | `out_weight` | `int16_t[512]` |
| 394856 | `4` | `out_bias` | `int32_t` |

Total file size: **394,860 bytes (~385 KiB)** — tiny enough to embed/load instantaneously in both native executables and WebAssembly!

## Provenance & Validation
- The engine verifies magic, version, dimensions, file length, and payload FNV-1a checksum before activating any `.wfnn` file.
- If a file fails validation, the engine logs an error via `info string` (and `stderr` on CLI error) and safely refuses to use the corrupt file.
- The `flags` bitfield explicitly records whether a network was trained vs initialized.
