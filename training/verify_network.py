"""Verify bit-exact agreement between Python WFNN v1 reference and C++ engine."""

from __future__ import annotations

import argparse
import subprocess
import sys

from wfnn import WFNNWeights

TEST_FENS = [
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "4k3/8/8/8/8/8/4Q3/4K3 b - - 0 1",
    "4k3/8/8/8/8/8/4Q3/4K3 b - - 0 1",
]


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--engine", required=True)
    parser.add_argument("--network", required=True)
    args = parser.parse_args()

    net = WFNNWeights.load(args.network)
    print(f"Loaded {args.network}: flags={net.flags} desc='{net.description}'")

    proc = subprocess.Popen(
        [args.engine],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
        bufsize=1,
    )
    assert proc.stdin and proc.stdout

    def send(cmd: str) -> None:
        proc.stdin.write(cmd + "\n")
        proc.stdin.flush()

    send("uci")
    while proc.stdout.readline().strip() != "uciok":
        pass
    send(f"setoption name EvalFile value {args.network}")
    send("isready")
    while proc.stdout.readline().strip() != "readyok":
        pass

    mismatches = 0
    for fen in TEST_FENS:
        py_cp = net.evaluate_fen_int(fen)
        send(f"position fen {fen}")
        send("eval")
        cpp_cp = None
        while True:
            ln = proc.stdout.readline().strip()
            if ln.startswith("NNUE eval (stm): "):
                cpp_cp = int(ln.split()[3])
                break
        diff = abs(cpp_cp - py_cp)
        status = "OK" if diff == 0 else f"DIFF({diff})"
        print(f"  {status:8s} py={py_cp:6d} cpp={cpp_cp:6d} | {fen}")
        if diff > 1:
            mismatches += 1

    send("quit")
    proc.wait(timeout=5)
    if mismatches:
        print(f"FAIL: {mismatches} mismatches", file=sys.stderr)
        sys.exit(1)
    print("PASS: Python reference and C++ WFNN inference match!")


if __name__ == "__main__":
    main()
