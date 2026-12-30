# WATERFISH UCI Reference

## Supported Commands
- `uci` — Identifies engine name/author and lists all options, ends with `uciok`.
- `debug [on | off]` — Enables/disables extra `info string` debug messages.
- `isready` — Synchronizes with engine, responds `readyok`.
- `setoption name <id> [value <x>]` — Configures engine options.
- `ucinewgame` — Resets transposition table, history heuristics, and search state.
- `position [fen <fenstring> | startpos] [moves <move1> ... <movei>]` — Sets position; rejects illegal FENs/moves with `info string error ...`.
- `go [depth <x>] [nodes <x>] [movetime <x>] [wtime <x>] [btime <x>] [winc <x>] [binc <x>] [movestogo <x>] [infinite] [ponder] [searchmoves <m1> ...]` — Starts search asynchronously.
- `stop` — Stops search cleanly and emits `bestmove`.
- `ponderhit` — Transitions from ponder mode into timed search.
- `quit` — Stops any active search and exits immediately.

## Utility Commands (CLI / UCI diagnostics)
- `d` — Prints ASCII board, FEN, Zobrist hash, and static evaluation to stdout.
- `eval` — Prints tapered handcrafted evaluation and NNUE evaluation (if loaded).
- `perft <depth>` — Runs perft divide from current position.
- `bench [depth]` — Runs deterministic multi-position benchmark and prints total nodes & NPS.

## Supported Options
| Option | Type | Default | Range | Description |
|--------|------|---------|-------|-------------|
| `Hash` | spin | `64` | `1..4096` | Transposition table size in MiB |
| `Threads` | spin | `1` | `1..64` | Search threads (Lazy SMP) |
| `MultiPV` | spin | `1` | `1..16` | Number of principal variations |
| `Move Overhead` | spin | `30` | `0..5000` | Safety margin in milliseconds |
| `Clear Hash` | button | - | - | Clears the transposition table |
| `Use NNUE` | check | `false` (or `true` when valid network loaded) | `true/false` | Enable WFNN v1 NNUE evaluation |
| `EvalFile` | string | `<empty>` | path | Path to `.wfnn` NNUE network file |
| `SyzygyPath` | string | `<empty>` | path | Optional directory path for Syzygy tablebases |
| `UCI_Chess960` | check | `false` | `true/false` | Reserved flag (standard chess active; warns if enabled) |
