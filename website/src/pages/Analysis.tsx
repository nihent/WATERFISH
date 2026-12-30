import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Chess } from 'chess.js';
import {
  ChevronFirst,
  ChevronLast,
  ChevronLeft,
  ChevronRight,
  Copy,
  FlipVertical2,
  Play,
  Square,
} from 'lucide-react';
import { Chessboard } from '../components/Chessboard';
import { EvalGraph } from '../components/EvalGraph';
import { EvaluationBar } from '../components/EvaluationBar';
import { EngineStatus, ParsedInfo } from '../engine/engine-types';
import { formatScore } from '../engine/uci-parser';
import { WaterfishClient } from '../engine/waterfish.client';

export const Analysis: React.FC = () => {
  const [fens, setFens] = useState<string[]>([new Chess().fen()]);
  const [sans, setSans] = useState<string[]>([]);
  const [lastMoves, setLastMoves] = useState<Array<{ from: string; to: string } | null>>([null]);
  const [plyIndex, setPlyIndex] = useState(0);
  const [orientation, setOrientation] = useState<'w' | 'b'>('w');
  const [fenInput, setFenInput] = useState(new Chess().fen());
  const [pgnInput, setPgnInput] = useState('');
  const [inputErr, setInputErr] = useState<string | null>(null);

  const [multipv, setMultipv] = useState(3);
  const [searchDepth, setSearchDepth] = useState(8);
  const [useNnue, setUseNnue] = useState(false);
  const [nnueAvailable, setNnueAvailable] = useState(false);
  const [status, setStatus] = useState<EngineStatus>('loading');
  const [lines, setLines] = useState<Record<number, ParsedInfo>>({});
  const [evalHistory, setEvalHistory] = useState<Array<number | null>>([null]);
  const [copyMsg, setCopyMsg] = useState<string | null>(null);

  const clientRef = useRef<WaterfishClient | null>(null);
  const currentFenRef = useRef(fens[0]);
  const plyRef = useRef(0);

  const currentFen = fens[plyIndex] ?? new Chess().fen();
  currentFenRef.current = currentFen;
  plyRef.current = plyIndex;

  useEffect(() => {
    const client = new WaterfishClient({
      onStatus: setStatus,
      onNnueStatus: setNnueAvailable,
      onInfo: (info) => {
        const turn = new Chess(currentFenRef.current).turn();
        const sign = turn === 'w' ? 1 : -1;
        const normalized: ParsedInfo = {
          ...info,
          score: { type: info.score.type, value: info.score.value * sign },
        };
        setLines((prev) => ({ ...prev, [info.multipv]: normalized }));
        if (info.multipv === 1) {
          const cp =
            normalized.score.type === 'mate'
              ? normalized.score.value > 0
                ? 600
                : -600
              : normalized.score.value;
          const idx = plyRef.current;
          setEvalHistory((prev) => {
            const next = [...prev];
            next[idx] = cp;
            return next;
          });
        }
      },
      onError: (e) => setInputErr(e),
    });
    clientRef.current = client;
    client.init(true).catch((e) => setInputErr(String(e)));
    return () => client.dispose();
  }, []);

  const runAnalysis = useCallback(
    async (fen: string) => {
      setLines({});
      setInputErr(null);
      await clientRef.current?.stop();
      clientRef.current?.search({
        fen,
        goCommand: `go depth ${searchDepth}`,
        multipv,
        useNnue: useNnue && nnueAvailable,
      });
    },
    [searchDepth, multipv, useNnue, nnueAvailable]
  );

  const stopAnalysis = async () => {
    await clientRef.current?.stop();
  };

  const handleBoardMove = (from: string, to: string, promotion?: string): boolean => {
    const c = new Chess(currentFen);
    const mv = c.move({ from, to, promotion: promotion || undefined });
    if (!mv) return false;
    const nextFens = [...fens.slice(0, plyIndex + 1), c.fen()];
    const nextSans = [...sans.slice(0, plyIndex), mv.san];
    const nextLast = [...lastMoves.slice(0, plyIndex + 1), { from, to }];
    const nextEvals = [...evalHistory.slice(0, plyIndex + 1), null];
    setFens(nextFens);
    setSans(nextSans);
    setLastMoves(nextLast);
    setEvalHistory(nextEvals);
    setPlyIndex(nextFens.length - 1);
    setFenInput(c.fen());
    setLines({});
    return true;
  };

  const loadFen = () => {
    try {
      const c = new Chess(fenInput.trim());
      setFens([c.fen()]);
      setSans([]);
      setLastMoves([null]);
      setEvalHistory([null]);
      setPlyIndex(0);
      setInputErr(null);
      setLines({});
    } catch {
      setInputErr('Invalid FEN string. Check piece placement, side, castling, and en-passant fields.');
    }
  };

  const loadPgn = () => {
    try {
      const c = new Chess();
      c.loadPgn(pgnInput.trim());
      const verbose = c.history({ verbose: true });
      const replay = new Chess();
      const newFens = [replay.fen()];
      const newSans: string[] = [];
      const newLast: Array<{ from: string; to: string } | null> = [null];
      for (const m of verbose) {
        replay.move(m);
        newFens.push(replay.fen());
        newSans.push(m.san);
        newLast.push({ from: m.from, to: m.to });
      }
      setFens(newFens);
      setSans(newSans);
      setLastMoves(newLast);
      setEvalHistory(new Array(newFens.length).fill(null));
      setPlyIndex(newFens.length - 1);
      setFenInput(replay.fen());
      setInputErr(null);
      setLines({});
    } catch {
      setInputErr('Failed to parse PGN. Paste standard algebraic notation with valid moves.');
    }
  };

  const exportPgn = async () => {
    const c = new Chess(fens[0]);
    for (const s of sans) c.move(s);
    const pgn = c.pgn();
    await navigator.clipboard.writeText(pgn).catch(() => {});
    setCopyMsg('PGN copied to clipboard');
    setTimeout(() => setCopyMsg(null), 2000);
  };

  const goTo = (idx: number) => {
    const clamped = Math.max(0, Math.min(fens.length - 1, idx));
    setPlyIndex(clamped);
    setFenInput(fens[clamped]);
    setLines({});
  };

  const topLine = lines[1];
  const sortedLines = useMemo(
    () => Object.values(lines).sort((a, b) => a.multipv - b.multipv),
    [lines]
  );

  const renderPvSan = (fen: string, pv: string[]) => {
    try {
      const c = new Chess(fen);
      const out: string[] = [];
      for (const u of pv.slice(0, 8)) {
        const mv = c.move({ from: u.slice(0, 2), to: u.slice(2, 4), promotion: u[4] || undefined });
        if (!mv) break;
        out.push(mv.san);
      }
      return out.join(' ');
    } catch {
      return pv.slice(0, 8).join(' ');
    }
  };

  return (
    <div className="mx-auto max-w-6xl px-4 py-8 sm:px-6">
      <div className="mb-5 flex flex-wrap items-center justify-between gap-3">
        <div>
          <h1 className="text-2xl font-semibold tracking-tight text-white">Analysis Board</h1>
          <p className="text-sm text-zinc-400">
            MultiPV search, principal variations, FEN/PGN import-export, and evaluation history.
          </p>
        </div>
        <div className="flex gap-2">
          {status === 'searching' ? (
            <button onClick={stopAnalysis} className="btn-secondary">
              <Square className="h-3.5 w-3.5 fill-current" /> Stop
            </button>
          ) : (
            <button
              onClick={() => runAnalysis(currentFen)}
              disabled={status !== 'ready'}
              className="btn-primary"
            >
              <Play className="h-3.5 w-3.5" /> Analyze
            </button>
          )}
          <button
            onClick={() => setOrientation((o) => (o === 'w' ? 'b' : 'w'))}
            className="btn-secondary"
            title="Flip board"
          >
            <FlipVertical2 className="h-4 w-4" />
          </button>
        </div>
      </div>

      {inputErr && (
        <div className="mb-4 rounded-lg border border-rose-500/40 bg-rose-950/30 px-4 py-2 text-sm text-rose-200">
          {inputErr}
        </div>
      )}

      <div className="grid gap-6 lg:grid-cols-12">
        {/* Board */}
        <div className="flex gap-3 lg:col-span-6">
          <div className="hidden sm:block">
            <EvaluationBar score={topLine ? topLine.score : null} orientation={orientation} />
          </div>
          <div className="flex-1 space-y-3">
            <Chessboard
              fen={currentFen}
              orientation={orientation}
              lastMove={lastMoves[plyIndex]}
              onMove={handleBoardMove}
            />
            <div className="flex items-center justify-center gap-2">
              <button onClick={() => goTo(0)} className="btn-secondary p-2" aria-label="First move">
                <ChevronFirst className="h-4 w-4" />
              </button>
              <button onClick={() => goTo(plyIndex - 1)} className="btn-secondary p-2" aria-label="Previous move">
                <ChevronLeft className="h-4 w-4" />
              </button>
              <span className="min-w-[4rem] text-center font-mono text-xs text-zinc-400">
                {plyIndex} / {fens.length - 1}
              </span>
              <button onClick={() => goTo(plyIndex + 1)} className="btn-secondary p-2" aria-label="Next move">
                <ChevronRight className="h-4 w-4" />
              </button>
              <button onClick={() => goTo(fens.length - 1)} className="btn-secondary p-2" aria-label="Last move">
                <ChevronLast className="h-4 w-4" />
              </button>
            </div>
          </div>
        </div>

        {/* Engine Panel */}
        <div className="space-y-4 lg:col-span-6">
          <div className="panel grid grid-cols-2 gap-3 p-4 sm:grid-cols-4 font-mono text-xs">
            <div>
              <div className="text-zinc-500">Depth / Sel</div>
              <div className="mt-0.5 text-sm font-semibold text-white">
                {topLine ? `${topLine.depth}/${topLine.seldepth}` : '—'}
              </div>
            </div>
            <div>
              <div className="text-zinc-500">Nodes</div>
              <div className="mt-0.5 text-sm font-semibold text-white">
                {topLine ? topLine.nodes.toLocaleString() : '—'}
              </div>
            </div>
            <div>
              <div className="text-zinc-500">NPS</div>
              <div className="mt-0.5 text-sm font-semibold text-accentbright">
                {topLine ? `${(topLine.nps / 1000).toFixed(0)}k` : '—'}
              </div>
            </div>
            <div>
              <div className="text-zinc-500">Time</div>
              <div className="mt-0.5 text-sm font-semibold text-white">
                {topLine ? `${topLine.timeMs}ms` : '—'}
              </div>
            </div>
          </div>

          <div className="panel space-y-3 p-4">
            <div className="flex flex-wrap items-center justify-between gap-2">
              <span className="text-xs font-medium uppercase tracking-wider text-zinc-400">
                Principal Variations
              </span>
              <div className="flex items-center gap-3 text-xs text-zinc-300">
                <label className="flex items-center gap-1.5">
                  MultiPV
                  <select
                    value={multipv}
                    onChange={(e) => setMultipv(Number(e.target.value))}
                    className="rounded border border-line bg-obsidian px-2 py-0.5 font-mono"
                  >
                    {[1, 2, 3, 4, 5].map((n) => (
                      <option key={n} value={n}>{n}</option>
                    ))}
                  </select>
                </label>
                <label className="flex items-center gap-1.5">
                  Depth
                  <select
                    value={searchDepth}
                    onChange={(e) => setSearchDepth(Number(e.target.value))}
                    className="rounded border border-line bg-obsidian px-2 py-0.5 font-mono"
                  >
                    {[4, 6, 8, 10, 12].map((d) => (
                      <option key={d} value={d}>{d}</option>
                    ))}
                  </select>
                </label>
                <label className="flex items-center gap-1.5">
                  <input
                    type="checkbox"
                    checked={useNnue}
                    disabled={!nnueAvailable}
                    onChange={(e) => setUseNnue(e.target.checked)}
                    className="accent-blue-500"
                  />
                  NNUE
                </label>
              </div>
            </div>

            <div className="space-y-1.5">
              {sortedLines.length === 0 ? (
                <p className="py-3 text-xs text-zinc-500">
                  Press Analyze to compute WATERFISH evaluations and candidate lines.
                </p>
              ) : (
                sortedLines.map((ln) => (
                  <div
                    key={ln.multipv}
                    className="flex items-start gap-3 rounded-lg border border-line bg-obsidian px-3 py-2 font-mono text-xs"
                  >
                    <span className="min-w-[3.2rem] font-semibold text-accentbright">
                      {formatScore(ln.score)}
                    </span>
                    <span className="text-zinc-200">{renderPvSan(currentFen, ln.pv)}</span>
                  </div>
                ))
              )}
            </div>
          </div>

          <EvalGraph values={evalHistory} activeIndex={plyIndex} onSelect={goTo} />

          {/* FEN & PGN */}
          <div className="panel space-y-3 p-4">
            <div className="space-y-1.5">
              <label className="text-xs font-medium text-zinc-400">Position FEN</label>
              <div className="flex gap-2">
                <input
                  value={fenInput}
                  onChange={(e) => setFenInput(e.target.value)}
                  className="flex-1 rounded-lg border border-line bg-obsidian px-3 py-1.5 font-mono text-xs text-zinc-100 focus:border-accent focus:outline-none"
                />
                <button onClick={loadFen} className="btn-secondary py-1.5 text-xs">
                  Load
                </button>
              </div>
            </div>
            <div className="space-y-1.5">
              <div className="flex items-center justify-between">
                <label className="text-xs font-medium text-zinc-400">PGN Import / Export</label>
                <button onClick={exportPgn} className="inline-flex items-center gap-1 text-xs text-accentbright hover:underline">
                  <Copy className="h-3 w-3" /> {copyMsg ?? 'Copy PGN'}
                </button>
              </div>
              <textarea
                rows={2}
                value={pgnInput}
                onChange={(e) => setPgnInput(e.target.value)}
                placeholder="1. e4 e5 2. Nf3 Nc6 3. Bb5 ..."
                className="w-full rounded-lg border border-line bg-obsidian px-3 py-1.5 font-mono text-xs text-zinc-100 focus:border-accent focus:outline-none"
              />
              <button onClick={loadPgn} className="btn-secondary py-1.5 text-xs">
                Import PGN
              </button>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};
