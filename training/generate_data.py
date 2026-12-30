"""Generate genuine labeled chess training positions from WATERFISH self-play.

Every position is played and scored strictly by WATERFISH itself (handcrafted
tapered evaluation + shallow search). Zero external engines or copied datasets.
"""

from __future__ import annotations

import argparse
import json
import os
import random
import subprocess
import sys
import time
from typing import List, Tuple


def uci_query(proc: subprocess.Popen, cmd: str, wait_prefix: str) -> List[str]:
    assert proc.stdin and proc.stdout
    proc.stdin.write(cmd + "\n")
    proc.stdin.flush()
    lines: List[str] = []
    while True:
        line = proc.stdout.readline()
        if not line:
            break
        line = line.strip()
        lines.append(line)
        if line.startswith(wait_prefix):
            break
    return lines


def generate_dataset(engine_path: str, out_path: str, games: int, depth: int,
                     seed: int, max_plies: int = 80) -> dict:
    rng = random.Random(seed)
    proc = subprocess.Popen(
        [engine_path],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1,
    )
    uci_query(proc, "uci", "uciok")
    uci_query(proc, "setoption name Hash value 16", "") if False else None
    proc.stdin.write("setoption name Hash value 16\n")
    proc.stdin.flush()
    uci_query(proc, "isready", "readyok")

    samples: List[Tuple[str, int]] = []
    t0 = time.time()

    try:
        for g in range(games):
            proc.stdin.write("ucinewgame\n")
            proc.stdin.flush()
            uci_query(proc, "isready", "readyok")

            moves: List[str] = []
            # Play 4-8 random opening plies using MultiPV to diversify positions
            rand_plies = rng.randint(4, 8)
            for ply in range(max_plies):
                pos_cmd = "position startpos" if not moves else "position startpos moves " + " ".join(moves)
                proc.stdin.write(pos_cmd + "\n")
                proc.stdin.flush()

                if ply < rand_plies:
                    proc.stdin.write("setoption name MultiPV value 6\n")
                    proc.stdin.flush()
                    lines = uci_query(proc, "go depth 2", "bestmove")
                    proc.stdin.write("setoption name MultiPV value 1\n")
                    proc.stdin.flush()
                    candidates = []
                    for ln in lines:
                        if " pv " in ln:
                            pv_part = ln.split(" pv ", 1)[1].strip().split()
                            if pv_part:
                                candidates.append(pv_part[0])
                    if not candidates:
                        break
                    chosen = rng.choice(candidates)
                    if chosen == "0000":
                        break
                    moves.append(chosen)
                    continue

                lines = uci_query(proc, f"go depth {depth}", "bestmove")
                bestmove = "0000"
                score_cp = None
                for ln in reversed(lines):
                    if ln.startswith("bestmove "):
                        bestmove = ln.split()[1]
                    elif score_cp is None and " score cp " in ln:
                        parts = ln.split()
                        idx = parts.index("cp")
                        score_cp = int(parts[idx + 1])
                    elif score_cp is None and " score mate " in ln:
                        break

                if bestmove == "0000":
                    break

                # Record FEN + score_cp (side-to-move) for quiet non-mate scores
                if score_cp is not None and abs(score_cp) <= 2500:
                    d_lines = uci_query(proc, "d", "Key:")
                    fen = None
                    for dl in d_lines:
                        if dl.startswith("FEN: "):
                            fen = dl[5:].strip()
                            break
                    if fen:
                        samples.append((fen, score_cp))

                moves.append(bestmove)

            if (g + 1) % max(1, games // 10) == 0 or (g + 1) == games:
                print(f"[generate_data] game {g+1}/{games}, samples={len(samples)}, elapsed={time.time()-t0:.1f}s",
                      file=sys.stderr, flush=True)
    finally:
        if proc.stdin:
            proc.stdin.write("quit\n")
            proc.stdin.flush()
        proc.wait(timeout=5)

    # Deduplicate by FEN keeping last score
    dedup = {}
    for fen, cp in samples:
        dedup[fen] = cp
    items = list(dedup.items())
    rng.shuffle(items)

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w", encoding="utf-8") as f:
        for fen, cp in items:
            f.write(f"{fen} | {cp}\n")

    meta = {
        "source": "WATERFISH self-play (handcrafted tapered eval + search)",
        "engine_path": engine_path,
        "games": games,
        "search_depth": depth,
        "seed": seed,
        "raw_samples": len(samples),
        "unique_positions": len(items),
        "elapsed_sec": round(time.time() - t0, 2),
        "license": "Original generated data — MIT License (WATERFISH Project)",
    }
    meta_path = out_path + ".meta.json"
    with open(meta_path, "w", encoding="utf-8") as f:
        json.dump(meta, f, indent=2)
    return meta


def main() -> None:
    parser = argparse.ArgumentParser(description="Generate WATERFISH self-play training positions")
    parser.add_argument("--engine", required=True, help="Path to native waterfish executable")
    parser.add_argument("--out", required=True, help="Output dataset file (FEN | cp)")
    parser.add_argument("--games", type=int, default=40)
    parser.add_argument("--depth", type=int, default=3)
    parser.add_argument("--seed", type=int, default=20261230)
    args = parser.parse_args()

    meta = generate_dataset(args.engine, args.out, args.games, args.depth, args.seed)
    print(json.dumps(meta, indent=2))


if __name__ == "__main__":
    main()
