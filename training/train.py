"""Pure NumPy trainer for WATERFISH WFNN v1 (768 -> 256x2 -> SCReLU -> 1).

Upgraded training pipeline supporting:
- WDL sigmoid loss (better positional resolution near equality) or MSE loss
- Duplicate removal & deterministic train/validation separation
- Cosine learning-rate decay with weight decay (AdamW)
- Best validation checkpoint selection
- Safe quantization clamping (guarantees exact AVX2 int16/int32 madd_epi16 parity)
- Detailed JSON metadata & validation metrics
"""

from __future__ import annotations

import argparse
import json
import math
import os
import time
from typing import List, Tuple

import numpy as np

from wfnn import (
    FLAG_TRAINED,
    HIDDEN_SIZE,
    INPUT_SIZE,
    QA,
    QB,
    SCALE,
    WFNNWeights,
    fen_to_features,
)


def load_dataset(path: str) -> Tuple[List[str], List[List[int]], List[List[int]], np.ndarray, np.ndarray]:
    seen = {}
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#") or "|" not in line:
                continue
            fen, cp_str = line.split("|", 1)
            fen = fen.strip()
            try:
                cp = float(cp_str.strip())
            except ValueError:
                continue
            # Deduplicate by board + side + castling + ep
            key = " ".join(fen.split()[:4])
            seen[key] = (fen, cp)

    fens: List[str] = []
    w_all: List[List[int]] = []
    b_all: List[List[int]] = []
    stms: List[int] = []
    cps: List[float] = []

    for fen, cp in seen.values():
        wf, bf, stm = fen_to_features(fen)
        fens.append(fen)
        w_all.append(wf)
        b_all.append(bf)
        stms.append(stm)
        cps.append(cp)

    return fens, w_all, b_all, np.array(stms, dtype=np.int32), np.array(cps, dtype=np.float32)


def encode_sparse_batch(feats_list: List[List[int]], indices: np.ndarray) -> np.ndarray:
    x = np.zeros((len(indices), INPUT_SIZE), dtype=np.float32)
    for row, idx in enumerate(indices):
        x[row, feats_list[int(idx)]] = 1.0
    return x


def sigmoid(x: np.ndarray) -> np.ndarray:
    xc = np.clip(x, -30.0, 30.0)
    return 1.0 / (1.0 + np.exp(-xc))


def forward_float(
    x_us: np.ndarray,
    x_them: np.ndarray,
    ft_w: np.ndarray,
    ft_b: np.ndarray,
    out_w: np.ndarray,
    out_b: float,
) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    h_us = x_us @ ft_w + ft_b
    h_them = x_them @ ft_w + ft_b
    c_us = np.clip(h_us, 0.0, 1.0)
    c_them = np.clip(h_them, 0.0, 1.0)
    a_us = c_us * c_us
    a_them = c_them * c_them
    pred = a_us @ out_w[:HIDDEN_SIZE] + a_them @ out_w[HIDDEN_SIZE:] + out_b
    return pred, c_us, c_them, h_us, h_them


def eval_metrics(preds: np.ndarray, targets_cp: np.ndarray) -> dict:
    preds_cp = preds * SCALE
    diff = preds_cp - targets_cp
    mse = float(np.mean(diff * diff))
    mae = float(np.mean(np.abs(diff)))
    # Also compute quiet-position MAE (|cp| <= 300) where game decisions happen
    quiet_mask = np.abs(targets_cp) <= 300.0
    quiet_mae = float(np.mean(np.abs(diff[quiet_mask]))) if np.any(quiet_mask) else mae
    if np.std(preds_cp) > 1e-6 and np.std(targets_cp) > 1e-6:
        corr = float(np.corrcoef(preds_cp, targets_cp)[0, 1])
    else:
        corr = 0.0
    return {
        "rmse_cp": round(math.sqrt(mse), 2),
        "mae_cp": round(mae, 2),
        "quiet_mae_cp": round(quiet_mae, 2),
        "pearson_r": round(corr, 4),
    }


def main() -> None:
    parser = argparse.ArgumentParser(description="Train WATERFISH WFNN v1 network")
    parser.add_argument("--data", required=True, help="Input dataset file (FEN | cp)")
    parser.add_argument("--out", required=True, help="Output .wfnn binary path")
    parser.add_argument("--epochs", type=int, default=30)
    parser.add_argument("--batch-size", type=int, default=128)
    parser.add_argument("--lr", type=float, default=0.006)
    parser.add_argument("--weight-decay", type=float, default=1e-5)
    parser.add_argument("--loss", choices=["wdl", "mse"], default="wdl")
    parser.add_argument("--wdl-scale", type=float, default=1.0,
                        help="Sigmoid steepness in normalized SCALE units (1.0 = 400cp)")
    parser.add_argument("--val-split", type=float, default=0.15)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--desc", default="WFNN v1 WDL-trained (WATERFISH)")
    args = parser.parse_args()

    rng = np.random.default_rng(args.seed)
    raw_fens, w_all, b_all, stms, cps = load_dataset(args.data)
    n = len(cps)
    if n < 50:
        raise ValueError(f"Need at least 50 positions to train, got {n}")

    print(f"Loaded {n} unique deduplicated positions from {args.data}", flush=True)

    us_feats = [w_all[i] if stms[i] == 0 else b_all[i] for i in range(n)]
    them_feats = [b_all[i] if stms[i] == 0 else w_all[i] for i in range(n)]
    y_norm = np.clip(cps / SCALE, -8.0, 8.0)

    perm = rng.permutation(n)
    val_n = max(20, int(n * args.val_split))
    val_idx = perm[:val_n]
    train_idx = perm[val_n:]

    vx_us = encode_sparse_batch(us_feats, val_idx)
    vx_them = encode_sparse_batch(them_feats, val_idx)
    vy_cp = cps[val_idx]

    ft_w = rng.normal(0.0, 0.06, size=(INPUT_SIZE, HIDDEN_SIZE)).astype(np.float32)
    ft_b = np.full(HIDDEN_SIZE, 0.08, dtype=np.float32)
    out_w = rng.normal(0.0, 0.08, size=(2 * HIDDEN_SIZE,)).astype(np.float32)
    out_b = np.float32(0.0)

    params = [ft_w, ft_b, out_w]
    m_state = [np.zeros_like(p) for p in params]
    v_state = [np.zeros_like(p) for p in params]
    mb, vb = np.float32(0.0), np.float32(0.0)
    step = 0
    beta1, beta2, eps = 0.9, 0.999, 1e-8

    best_score = float("inf")
    best_snapshot = None
    best_epoch = 0

    history = []
    t0 = time.time()
    inv_wdl_scale = 1.0 / max(0.1, args.wdl_scale)

    for epoch in range(1, args.epochs + 1):
        # Cosine annealing learning rate
        cos_mult = 0.5 * (1.0 + math.cos(math.pi * (epoch - 1) / max(1, args.epochs)))
        lr = args.lr * (0.05 + 0.95 * cos_mult)

        rng.shuffle(train_idx)
        for start in range(0, len(train_idx), args.batch_size):
            batch_idx = train_idx[start:start + args.batch_size]
            bsz = float(len(batch_idx))
            x_us = encode_sparse_batch(us_feats, batch_idx)
            x_them = encode_sparse_batch(them_feats, batch_idx)
            y = y_norm[batch_idx]

            pred, c_us, c_them, h_us, h_them = forward_float(x_us, x_them, ft_w, ft_b, out_w, float(out_b))

            if args.loss == "wdl":
                # Smooth WDL squared error (matches modern NNUE practice, prioritizes [-300, +300] cp)
                p_wdl = sigmoid(pred * inv_wdl_scale)
                t_wdl = sigmoid(y * inv_wdl_scale)
                d_pred = (2.0 / bsz) * (p_wdl - t_wdl) * (p_wdl * (1.0 - p_wdl)) * inv_wdl_scale * 16.0
            else:
                d_pred = (2.0 / bsz) * (pred - y)

            a_us = c_us * c_us
            a_them = c_them * c_them

            g_out_w = np.empty_like(out_w)
            g_out_w[:HIDDEN_SIZE] = a_us.T @ d_pred
            g_out_w[HIDDEN_SIZE:] = a_them.T @ d_pred
            g_out_b = float(np.sum(d_pred))

            mask_us = ((h_us > 0.0) & (h_us < 1.0)).astype(np.float32)
            mask_them = ((h_them > 0.0) & (h_them < 1.0)).astype(np.float32)

            d_h_us = (d_pred[:, None] * out_w[:HIDDEN_SIZE][None, :]) * (2.0 * c_us * mask_us)
            d_h_them = (d_pred[:, None] * out_w[HIDDEN_SIZE:][None, :]) * (2.0 * c_them * mask_them)

            g_ft_w = x_us.T @ d_h_us + x_them.T @ d_h_them
            g_ft_b = np.sum(d_h_us + d_h_them, axis=0)

            step += 1
            grads = [g_ft_w, g_ft_b, g_out_w]
            for i, (p, g) in enumerate(zip(params, grads)):
                m_state[i] = beta1 * m_state[i] + (1.0 - beta1) * g
                v_state[i] = beta2 * v_state[i] + (1.0 - beta2) * (g * g)
                m_hat = m_state[i] / (1.0 - beta1 ** step)
                v_hat = v_state[i] / (1.0 - beta2 ** step)
                if args.weight_decay > 0.0 and i != 1:
                    p *= (1.0 - lr * args.weight_decay)
                p -= lr * m_hat / (np.sqrt(v_hat) + eps)

            # Weight clamping guarantees safe exact int16/int32 madd_epi16 AVX2 inference
            np.clip(ft_w, -1.9, 1.9, out=ft_w)
            np.clip(ft_b, -1.9, 1.9, out=ft_b)
            np.clip(out_w, -1.95, 1.95, out=out_w)

            mb = beta1 * mb + (1.0 - beta1) * g_out_b
            vb = beta2 * vb + (1.0 - beta2) * (g_out_b * g_out_b)
            mb_hat = mb / (1.0 - beta1 ** step)
            vb_hat = vb / (1.0 - beta2 ** step)
            out_b -= lr * mb_hat / (math.sqrt(float(vb_hat)) + eps)

        v_pred, _, _, _, _ = forward_float(vx_us, vx_them, ft_w, ft_b, out_w, float(out_b))
        metrics = eval_metrics(v_pred, vy_cp)
        metrics["epoch"] = epoch
        metrics["lr"] = round(lr, 6)
        history.append(metrics)

        sel_metric = metrics["quiet_mae_cp"] if args.loss == "wdl" else metrics["rmse_cp"]
        if sel_metric < best_score:
            best_score = sel_metric
            best_epoch = epoch
            best_snapshot = (ft_w.copy(), ft_b.copy(), out_w.copy(), float(out_b))

        if epoch == 1 or epoch % 5 == 0 or epoch == args.epochs:
            print(
                f"epoch {epoch:2d}/{args.epochs} | lr={lr:.5f} | "
                f"val RMSE={metrics['rmse_cp']:6.2f} | MAE={metrics['mae_cp']:6.2f} | "
                f"quietMAE={metrics['quiet_mae_cp']:6.2f} | r={metrics['pearson_r']:+.4f}",
                flush=True,
            )

    if best_snapshot is not None:
        ft_w, ft_b, out_w, out_b_f = best_snapshot
    else:
        out_b_f = float(out_b)

    # Quantize to exact WFNN v1 int16 / int32 (|out_w| <= 127 required for exact AVX2 madd_epi16)
    q_ft_w = np.rint(ft_w * QA).clip(-32767, 32767).astype(np.int16)
    q_ft_b = np.rint(ft_b * QA).clip(-32767, 32767).astype(np.int16)
    q_out_w = np.rint(out_w * QB).clip(-127, 127).astype(np.int16)
    q_out_b = int(round(out_b_f * QA * QB))

    weights = WFNNWeights(
        ft_weight=q_ft_w,
        ft_bias=q_ft_b,
        out_weight=q_out_w,
        out_bias=q_out_b,
        flags=FLAG_TRAINED,
        description=args.desc,
    )
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    weights.save(args.out)

    sample_n = min(len(val_idx), 300)
    q_preds = [weights.evaluate_fen_int(raw_fens[int(idx)]) for idx in val_idx[:sample_n]]
    q_arr = np.array(q_preds, dtype=np.float32)
    t_arr = vy_cp[:sample_n]
    q_corr = float(np.corrcoef(q_arr, t_arr)[0, 1]) if np.std(q_arr) > 1e-6 else 0.0
    q_mae = float(np.mean(np.abs(q_arr - t_arr)))
    q_mask = np.abs(t_arr) <= 300.0
    q_quiet_mae = float(np.mean(np.abs(q_arr[q_mask] - t_arr[q_mask]))) if np.any(q_mask) else q_mae

    report = {
        "network_file": args.out,
        "dataset": args.data,
        "loss": args.loss,
        "wdl_scale": args.wdl_scale,
        "total_positions": n,
        "train_positions": len(train_idx),
        "val_positions": len(val_idx),
        "epochs": args.epochs,
        "best_epoch": best_epoch,
        "elapsed_sec": round(time.time() - t0, 2),
        "final_float_val": history[best_epoch - 1] if best_epoch > 0 else history[-1],
        "quantized_val_sample": {
            "count": sample_n,
            "mae_cp": round(q_mae, 2),
            "quiet_mae_cp": round(q_quiet_mae, 2),
            "pearson_r": round(q_corr, 4),
        },
        "history": history,
    }
    report_path = args.out + ".training.json"
    with open(report_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    print(
        f"Saved trained WFNN v1 network to {args.out} ({os.path.getsize(args.out)} bytes), "
        f"best_epoch={best_epoch}/{args.epochs}",
        flush=True,
    )
    print(
        f"Quantized validation ({sample_n} pos): MAE={q_mae:.2f} cp, "
        f"quietMAE={q_quiet_mae:.2f} cp, r={q_corr:+.4f}",
        flush=True,
    )


if __name__ == "__main__":
    main()
