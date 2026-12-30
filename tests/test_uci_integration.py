#!/usr/bin/env python3
"""End-to-end UCI integration test suite for WATERFISH."""

from __future__ import annotations

import subprocess
import sys
import time
from typing import List


class UCIClient:
    def __init__(self, engine_path: str) -> None:
        self.proc = subprocess.Popen(
            [engine_path],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
        )

    def send(self, cmd: str) -> None:
        assert self.proc.stdin is not None
        self.proc.stdin.write(cmd + "\n")
        self.proc.stdin.flush()

    def read_until(self, prefix: str, timeout: float = 10.0) -> List[str]:
        assert self.proc.stdout is not None
        lines: List[str] = []
        deadline = time.time() + timeout
        while time.time() < deadline:
            ln = self.proc.stdout.readline()
            if not ln:
                break
            ln = ln.strip()
            lines.append(ln)
            if ln.startswith(prefix):
                return lines
        raise TimeoutError(f"Timed out waiting for '{prefix}', got: {lines[-5:]}")

    def close(self) -> None:
        try:
            self.send("quit")
            self.proc.wait(timeout=5)
        except Exception:
            self.proc.kill()


def run_tests(engine_path: str) -> None:
    c = UCIClient(engine_path)
    try:
        # 1. Startup & UCI handshake
        c.send("uci")
        lines = c.read_until("uciok")
        assert any(l.startswith("id name WATERFISH") for l in lines), f"Bad id name: {lines}"
        assert any("option name Hash" in l for l in lines), "Missing Hash option"
        assert any("option name Threads" in l for l in lines), "Missing Threads option"
        assert any("option name MultiPV" in l for l in lines), "Missing MultiPV option"

        # 2. Readiness
        c.send("isready")
        assert c.read_until("readyok")[-1] == "readyok"

        # 3. Options
        c.send("setoption name Hash value 32")
        c.send("setoption name Threads value 2")
        c.send("setoption name MultiPV value 3")
        c.send("isready")
        c.read_until("readyok")

        # 4. MultiPV search on startpos
        c.send("position startpos")
        c.send("go depth 4")
        out = c.read_until("bestmove")
        mpv1 = [l for l in out if " multipv 1 " in l and " depth 4 " in l]
        mpv2 = [l for l in out if " multipv 2 " in l and " depth 4 " in l]
        mpv3 = [l for l in out if " multipv 3 " in l and " depth 4 " in l]
        assert mpv1 and mpv2 and mpv3, "MultiPV 3 did not emit 3 lines at depth 4"
        best = out[-1].split()[1]
        assert len(best) in (4, 5) and best != "0000", f"Invalid bestmove: {best}"

        # 5. Reset MultiPV & test time management (movetime)
        c.send("setoption name MultiPV value 1")
        c.send("position startpos moves e2e4 c7c5 g1f3 d7d6")
        t0 = time.time()
        c.send("go movetime 150")
        out = c.read_until("bestmove", timeout=5.0)
        dt = time.time() - t0
        assert dt < 1.5, f"movetime 150 took too long: {dt:.2f}s"
        assert out[-1].startswith("bestmove ")

        # 6. Infinite search + immediate stop cancellation
        c.send("position fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1")
        c.send("go infinite")
        time.sleep(0.12)
        c.send("stop")
        out = c.read_until("bestmove", timeout=3.0)
        assert out[-1].startswith("bestmove ") and out[-1].split()[1] != "0000"

        # 7. Second game in same process (ucinewgame + mate-in-1)
        c.send("ucinewgame")
        c.send("isready")
        c.read_until("readyok")
        c.send("position fen 6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1")
        c.send("go depth 3")
        out = c.read_until("bestmove")
        assert out[-1].split()[1] == "a1a8", f"Expected a1a8 mate-in-1, got {out[-1]}"

        # 8. Invalid input resilience (must not crash or corrupt position)
        c.send("position fen INVALID_FEN")
        c.send("go depth 1")
        out = c.read_until("bestmove")
        assert out[-1].startswith("bestmove ")

        # 9. Verify nothing leaked onto stderr
        c.send("quit")
        c.proc.wait(timeout=5)
        stderr_out = c.proc.stderr.read() if c.proc.stderr else ""
        assert stderr_out.strip() == "", f"Unexpected stderr output: {stderr_out}"

        print("PASS: All 9 UCI integration tests passed!")
    finally:
        if c.proc.poll() is None:
            c.close()


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <path-to-waterfish>", file=sys.stderr)
        sys.exit(2)
    run_tests(sys.argv[1])
