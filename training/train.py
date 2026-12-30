"""Pure NumPy trainer for WATERFISH WFNN v1 (768 -> 256x2 -> SCReLU -> 1).

Trains real quantized weights using Adam on labeled (FEN | cp) datasets,
logs train/val metrics, enforces safe AVX2 int32 lane bounds on out_weight,
and exports a verified .wfnn binary file.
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


def load_dataset(path: str) -> Tuple[List[List[int]], List[List[int]], np.ndarray, np.ndarray]:
    w_all: List[List[int]] = []
    b_all: List[List[int]] = []
    stms: List[int] = []
    cps: List[float] = []

    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#") or "|" not in line:
                continue
            fen, cp_str = line.split("|", 1)
            cp = float(cp_str.strip())
            wf, bf, stm = fen_to_features(fen.strip())
            w_all.append(wf)
            b_all.append(bf)
            stms.append(stm)
            cps.append(cp)

    return w_all, b_all, np.array(stms, dtype=np.int32), np.array(cps, dtype=np.float32)


def encode_sparse_batch(feats_list: List[List[int]], indices: np.ndarray) -> np.ndarray:
    x = np.zeros((len(indices), INPUT_SIZE), dtype=np.float32)
    for row, idx in enumerate(indices):
        x[row, feats_list[int(idx)]] = 1.0
    return x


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
    if np.std(preds_cp) > 1e-6 and np.std(targets_cp) > 1e-6:
        corr = float(np.corrcoef(preds_cp, targets_cp)[0, 1])
    else:
        corr = 0.0
    return {"rmse_cp": round(math.sqrt(mse), 2), "mae_cp": round(mae, 2), "pearson_r": round(corr, 4)}


def main() -> None:
    parser = argparse.ArgumentParser(description="Train WATERFISH WFNN v1 network")
    parser.add_argument("--data", required=True, help="Input dataset file (FEN | cp)")
    parser.add_argument("--out", required=True, help="Output .wfnn binary path")
    parser.add_argument("--epochs", type=int, default=20)
    parser.add_argument("--batch-size", type=int, default=128)
    parser.add_argument("--lr", type=float, default=0.008)
    parser.add_argument("--val-split", type=float, default=0.15)
    parser.add_argument("--seed", type=int, default=42)
    parser.add_argument("--desc", default="WFNN v1 self-play baseline (WATERFISH)")
    args = parser.parse_args()

    rng = np.random.default_rng(args.seed)
    w_all, b_all, stms, cps = load_dataset(args.data)
    n = len(cps)
    if n < 50:
        raise ValueError(f"Need at least 50 positions to train, got {n}")

    # Build stm / nstm feature lists once for speed
    us_feats = [w_all[i] if stms[i] == 0 else b_all[i] for i in range(n)]
    them_feats = [b_all[i] if stms[i] == 0 else w_all[i] for i in range(n)]
    y_norm = np.clip(cps / SCALE, -6.0, 6.0)

    perm = rng.permutation(n)
    val_n = max(10, int(n * args.val_split))
    val_idx = perm[:val_n]
    train_idx = perm[val_n:]

    # Pre-encode validation set
    vx_us = encode_sparse_batch(us_feats, val_idx)
    vx_them = encode_sparse_batch(them_feats, val_idx)
    vy_cp = cps[val_idx]

    # Xavier-scaled small init
    ft_w = rng.normal(0.0, 0.08, size=(INPUT_SIZE, HIDDEN_SIZE)).astype(np.float32)
    ft_b = np.full(HIDDEN_SIZE, 0.05, dtype=np.float32)
    out_w = rng.normal(0.0, 0.08, size=(2 * HIDDEN_SIZE,)).astype(np.float32)
    out_b = np.float32(0.0)

    # Adam state
    params = [ft_w, ft_b, out_w]
    m_state = [np.zeros_like(p) for p in params]
    v_state = [np.zeros_like(p) for p in params]
    mb, vb = np.float32(0.0), np.float32(0.0)
    step = 0
    beta1, beta2, eps = 0.9, 0.999, 1e-8

    history = []
    t0 = time.time()

    for epoch in range(1, args.epochs + 1):
        rng.shuffle(train_idx)
        for start in range(0, len(train_idx), args.batch_size):
            batch_idx = train_idx[start:start + args.batch_size]
            bsz = float(len(batch_idx))
            x_us = encode_sparse_batch(us_feats, batch_idx)
            x_them = encode_sparse_batch(them_feats, batch_idx)
            y = y_norm[batch_idx]

            pred, c_us, c_them, h_us, h_them = forward_float(x_us, x_them, ft_w, ft_b, out_w, float(out_b))
            d_pred = (2.0 / bsz) * (pred - y)

            a_us = c_us * c_us
            a_them = c_them * c_them

            g_out_w = np.empty_like(out_w)
            g_out_w[:HIDDEN_SIZE] = a_us.T @ d_pred
            g_out_w[HIDDEN_SIZE:] = a_them.T @ d_pred
            g_out_b = float(np.sum(d_pred))

            # d/dh of clip(h, 0, 1)^2 is 2 * clip(h, 0, 1) * (0 < h < 1)
            mask_us = ((h_us > 0.0) & (h_us < 1.0)).astype(np.float32)
            mask_them = ((h_them > 0.0) & (h_them < 1.0)).astype(np.float32)

            d_h_us = (d_pred[:, None] * out_w[:HIDDEN_SIZE][None, :]) * (2.0 * c_us * mask_us)
            d_h_them = (d_pred[:, None] * out_w[HIDDEN_SIZE:][None, :]) * (2.0 * c_them * mask_them)

            g_ft_w = x_us.T @ d_h_us + x_them.T @ d_h_them
            g_ft_b = np.sum(d_h_us + d_h_them, axis=0)

            step += 1
            lr = args.lr * (0.97 ** (epoch - 1))
            grads = [g_ft_w, g_ft_b, g_out_w]
            for i, (p, g) in enumerate(zip(params, grads)):
                m_state[i] = beta1 * m_state[i] + (1.0 - beta1) * g
                v_state[i] = beta2 * v_state[i] + (1.0 - beta2) * (g * g)
                m_hat = m_state[i] / (1.0 - beta1 ** step)
                v_hat = v_state[i] / (1.0 - beta2 ** step)
                p -= lr * m_hat / (np.sqrt(v_hat) + eps)

            # Weight clamping guarantees safe integer quantization (no AVX2 int32 overflow!)
            np.clip(ft_w, -1.9, 1.9, out=ft_w)
            np.clip(ft_b, -1.9, 1.9, out=ft_b)
            np.clip(out_w, -1.9, 1.9, out=out_w)

            mb = beta1 * mb + (1.0 - beta1) * g_out_b
            vb = beta2 * vb + (1.0 - beta2) * (g_out_b * g_out_b)
            mb_hat = mb / (1.0 - beta1 ** step)
            vb_hat = vb / (1.0 - beta2 ** step)
            out_b -= lr * mb_hat / (math.sqrt(float(vb_hat)) + eps)

        v_pred, _, _, _, _ = forward_float(vx_us, vx_them, ft_w, ft_b, out_w, float(out_b))
        metrics = eval_metrics(v_pred, vy_cp)
        metrics["epoch"] = epoch
        history.append(metrics)
        if epoch == 1 or epoch % 5 == 0 or epoch == args.epochs:
            print(f"epoch {epoch:2d}/{args.epochs} | val RMSE={metrics['rmse_cp']:6.2f} cp | "
                  f"MAE={metrics['mae_cp']:6.2f} cp | r={metrics['pearson_r']:+.4f}", flush=True)

    # Quantize to exact WFNN v1 int16 / int32
    q_ft_w = np.rint(ft_w * QA).clip(-32767, 32767).astype(np.int16)
    q_ft_b = np.rint(ft_b * QA).clip(-32767, 32767).astype(np.int16)
    q_out_w = np.rint(out_w * QB).clip(-127, 127).astype(np.int16)
    q_out_b = int(round(float(out_b) * QA * QB))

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

    # Evaluate quantized integer accuracy on validation subset
    sample_n = min(len(val_idx), 200)
    q_preds = []
    raw_fens = []
    with open(args.data, "r", encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#") and "|" in line:
                raw_fens.append(line.split("|", 1)[0].strip())
    for idx in val_idx[:sample_n]:
        q_preds.append(weights.evaluate_fen_int(raw_fens[int(idx)]))
    q_arr = np.array(q_preds, dtype=np.float32)
    t_arr = vy_cp[:sample_n]
    q_corr = float(np.corrcoef(q_arr, t_arr)[0, 1]) if np.std(q_arr) > 1e-6 else 0.0
    q_mae = float(np.mean(np.abs(q_arr - t_arr)))

    report = {
        "network_file": args.out,
        "dataset": args.data,
        "total_positions": n,
        "train_positions": len(train_idx),
        "val_positions": len(val_idx),
        "epochs": args.epochs,
        "elapsed_sec": round(time.time() - t0, 2),
        "final_float_val": history[-1],
        "quantized_val_sample": {
            "count": sample_n,
            "mae_cp": round(q_mae, 2),
            "pearson_r": round(q_corr, 4),
        },
        "history": history,
    }
    report_path = args.out + ".training.json"
    with open(report_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    print(f"Saved trained WFNN v1 network to {args.out} ({os.path.getsize(args.out)} bytes)")
    print(f"Quantized validation ({sample_n} pos): MAE={q_mae:.2f} cp, r={q_corr:+.4f}")


if __name__ == "__main__":
    main()
