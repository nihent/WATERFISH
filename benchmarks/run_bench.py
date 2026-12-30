#!/usr/bin/env python3
"""Reproducible benchmark & feature-ablation runner for WATERFISH."""

from __future__ import annotations

import argparse
import json
import platform
import subprocess
import time
from datetime import datetime, timezone


def run_bench(engine: str, depth: int, extra_cmds: list[str] | None = None) -> dict:
    cmds = ["uci"]
    if extra_cmds:
        cmds.extend(extra_cmds)
    cmds.extend(["isready", f"bench {depth}", "quit"])
    t0 = time.time()
    out = subprocess.check_output(
        [engine], input="\n".join(cmds) + "\n", text=True, timeout=120
    )
    wall_ms = round((time.time() - t0) * 1000, 1)

    total_ms = 0
    nodes = 0
    nps = 0
    simd = "unknown"
    version = "unknown"
    for ln in out.splitlines():
        if ln.startswith("id name "):
            version = ln[len("id name "):].strip()
        elif "SIMD backend:" in ln:
            simd = ln.split("SIMD backend:", 1)[1].strip()
        elif ln.startswith("Total time (ms) :"):
            total_ms = int(ln.split(":", 1)[1].strip())
        elif ln.startswith("Nodes searched  :"):
            nodes = int(ln.split(":", 1)[1].strip())
        elif ln.startswith("Nodes/second    :"):
            nps = int(ln.split(":", 1)[1].strip())

    return {
        "timestamp_utc": datetime.now(timezone.utc).isoformat(),
        "engine": engine,
        "version": version,
        "simd": simd,
        "platform": platform.platform(),
        "processor": platform.processor(),
        "depth": depth,
        "bench_time_ms": total_ms,
        "wall_time_ms": wall_ms,
        "nodes": nodes,
        "nps": nps,
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine", required=True)
    parser.add_argument("--depth", type=int, default=8)
    parser.add_argument("--nnue", default="", help="Optional .wfnn path to benchmark NNUE eval")
    parser.add_argument("--out", default="", help="Optional JSON output path")
    args = parser.parse_args()

    extra = []
    if args.nnue:
        extra.append(f"setoption name EvalFile value {args.nnue}")
    res = run_bench(args.engine, args.depth, extra)
    text = json.dumps(res, indent=2)
    print(text)
    if args.out:
        with open(args.out, "w", encoding="utf-8") as f:
            f.write(text + "\n")


if __name__ == "__main__":
    main()
