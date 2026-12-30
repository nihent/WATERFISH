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
import { LiveSearchStats, ThinkingSettingsPanel } from '../components/ThinkingSettingsPanel';
import { EngineCapabilities, EngineStatus, ParsedInfo } from '../engine/engine-types';
import {
  DEFAULT_ANALYSIS_SETTINGS,
  ThinkingSettings,
  buildGoCommand,
  loadSavedSettings,
  saveSettings,
} from '../engine/thinking-modes';
import { formatScore } from '../engine/uci-parser';
import { WaterfishClient } from '../engine/waterfish.client';

const STORAGE_KEY = 'waterfish.analysis.settings.v1';

const EMPTY_STATS: LiveSearchStats = {
  depth: 0,
  seldepth: 0,
  nodes: 0,
  nps: 0,
  elapsedMs: 0,
  score: null,
  bestMove: '',
  pvSan: '',
  hashfull: 0,
};

function renderPvSan(fen: string, pv: string[]): string {
  try {
    const c = new Chess(fen);
    const out: string[] = [];
    for (const u of pv.slice(0, 10)) {
      const mv = c.move({ from: u.slice(0, 2), to: u.slice(2, 4), promotion: u[4] || undefined });
      if (!mv) break;
      out.push(mv.san);
    }
    return out.join(' ');
  } catch {
    return pv.slice(0, 10).join(' ');
  }
}

export const Analysis: React.FC = () => {
  const [fens, setFens] = useState<string[]>([new Chess().fen()]);
  const [sans, setSans] = useState<string[]>([]);
  const [lastMoves, setLastMoves] = useState<Array<{ from: string; to: string } | null>>([null]);
  const [plyIndex, setPlyIndex] = useState(0);
  const [orientation, setOrientation] = useState<'w' | 'b'>('w');
  const [fenInput, setFenInput] = useState(new Chess().fen());
  const [pgnInput, setPgnInput] = useState('');
  const [inputErr, setInputErr] = useState<string | null>(null);

  const [settings, setSettings] = useState<ThinkingSettings>(() =>
    loadSavedSettings(STORAGE_KEY, DEFAULT_ANALYSIS_SETTINGS)
  );
  const [nnueAvailable, setNnueAvailable] = useState(false);
  const [status, setStatus] = useState<EngineStatus>('loading');
  const [lines, setLines] = useState<Record<number, ParsedInfo>>({});
  const [stats, setStats] = useState<LiveSearchStats>(EMPTY_STATS);
  const [capabilities, setCapabilities] = useState<EngineCapabilities>({
    wasmThreadsSupported: false,
    maxThreads: 1,
    hardwareConcurrency: typeof navigator !== 'undefined' ? navigator.hardwareConcurrency || 1 : 1,
    crossOriginIsolated: false,
    simdBackend: 'SCALAR (WASM)',
  });
  const [evalHistory, setEvalHistory] = useState<Array<number | null>>([null]);
  const [copyMsg, setCopyMsg] = useState<string | null>(null);

  const clientRef = useRef<WaterfishClient | null>(null);
  const currentFenRef = useRef(fens[0]);
  const plyRef = useRef(0);
  const searchStartRef = useRef(0);
  const activeSearchIdRef = useRef(0);

  const currentFen = fens[plyIndex] ?? new Chess().fen();
  currentFenRef.current = currentFen;
  plyRef.current = plyIndex;

  useEffect(() => {
    saveSettings(STORAGE_KEY, settings);
    clientRef.current?.setHash(settings.hashMb);
  }, [settings]);

  useEffect(() => {
    const client = new WaterfishClient({
      onStatus: setStatus,
      onNnueStatus: setNnueAvailable,
      onCapabilities: setCapabilities,
      onInfo: (info, searchId) => {
        if (searchId !== activeSearchIdRef.current) return;
        const curFen = currentFenRef.current;
        const turn = new Chess(curFen).turn();
        const sign = turn === 'w' ? 1 : -1;
        const normScore = info.score
          ? { type: info.score.type, value: info.score.value * sign }
          : null;
        const normalized: ParsedInfo = {
          ...info,
          score: normScore,
        };
        if (normScore && info.pv.length > 0) {
          setLines((prev) => ({ ...prev, [info.multipv]: normalized }));
        }
        if (info.multipv === 1) {
          setStats((prev) => ({
            depth: info.depth || prev.depth,
            seldepth: info.seldepth || prev.seldepth,
            nodes: info.nodes || prev.nodes,
            nps: info.nps || prev.nps,
            elapsedMs: info.timeMs || Math.max(0, performance.now() - searchStartRef.current),
            score: normScore ?? prev.score,
            bestMove: info.pv[0] ?? prev.bestMove,
            pvSan: info.pv.length > 0 ? renderPvSan(curFen, info.pv) : prev.pvSan,
            hashfull: info.hashfull,
            currmove: info.currmove,
          }));
          if (normScore) {
            const cp =
              normScore.type === 'mate'
                ? normScore.value > 0
                  ? 600
                  : -600
                : normScore.value;
            const idx = plyRef.current;
            setEvalHistory((prev) => {
              const next = [...prev];
              next[idx] = cp;
              return next;
            });
          }
        }
      },
      onError: (e) => setInputErr(e),
    });
    clientRef.current = client;
    client.init(true, settings.hashMb).catch((e) => setInputErr(String(e)));
    return () => {
      activeSearchIdRef.current++;
      client.dispose();
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, []);

  // Smooth elapsed wall-clock timer during analysis
  useEffect(() => {
    if (status !== 'searching') return;
    const id = window.setInterval(() => {
      const elapsed = Math.max(0, performance.now() - searchStartRef.current);
      setStats((prev) => ({ ...prev, elapsedMs: elapsed }));
    }, 200);
    return () => window.clearInterval(id);
  }, [status]);

  const stopAnalysis = useCallback(async () => {
    activeSearchIdRef.current++;
    await clientRef.current?.stop();
  }, []);

  const runAnalysis = useCallback(
    async (fen: string) => {
      setLines({});
      setStats(EMPTY_STATS);
      setInputErr(null);
      activeSearchIdRef.current++;
      await clientRef.current?.stop();
      searchStartRef.current = performance.now();
      const goCommand = buildGoCommand(settings);
      const sid = await clientRef.current?.search({
        fen,
        goCommand,
        multipv: settings.multipv,
        useNnue: settings.useNnue && nnueAvailable,
        hashMb: settings.hashMb,
      });
      if (typeof sid === 'number') activeSearchIdRef.current = sid;
    },
    [settings, nnueAvailable]
  );

  const handleBoardMove = (from: string, to: string, promotion?: string): boolean => {
    const c = new Chess(currentFen);
    const mv = c.move({ from, to, promotion: promotion || undefined });
    if (!mv) return false;
    if (status === 'searching') void stopAnalysis();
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
    setStats(EMPTY_STATS);
    return true;
  };

  const loadFen = async () => {
    try {
      const c = new Chess(fenInput.trim());
      if (status === 'searching') await stopAnalysis();
      setFens([c.fen()]);
      setSans([]);
      setLastMoves([null]);
      setEvalHistory([null]);
      setPlyIndex(0);
      setInputErr(null);
      setLines({});
      setStats(EMPTY_STATS);
    } catch {
      setInputErr('Invalid FEN string. Check piece placement, side, castling, and en-passant fields.');
    }
  };

  const loadPgn = async () => {
    try {
      const c = new Chess();
      c.loadPgn(pgnInput.trim());
      if (status === 'searching') await stopAnalysis();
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
      setStats(EMPTY_STATS);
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

  const goTo = async (idx: number) => {
    if (status === 'searching') await stopAnalysis();
    const clamped = Math.max(0, Math.min(fens.length - 1, idx));
    setPlyIndex(clamped);
    setFenInput(fens[clamped]);
    setLines({});
    setStats(EMPTY_STATS);
  };

  const topLine = lines[1];
  const sortedLines = useMemo(
    () => Object.values(lines).sort((a, b) => a.multipv - b.multipv),
    [lines]
  );

  return (
    <div className="mx-auto max-w-6xl px-4 py-8 sm:px-6">
      <div className="mb-5 flex flex-wrap items-center justify-between gap-3">
        <div>
          <h1 className="text-2xl font-semibold tracking-tight text-white">Analysis Board</h1>
          <p className="text-sm text-zinc-400">
            Depth 1–24, custom time/node limits, infinite analysis, MultiPV, and live search statistics.
          </p>
        </div>
        <div className="flex gap-2">
          {status === 'searching' ? (
            <button onClick={stopAnalysis} className="btn-secondary border-rose-500/40 bg-rose-950/30 text-rose-200 hover:bg-rose-900/40">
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
            <EvaluationBar score={topLine?.score ?? null} orientation={orientation} />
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
            <EvalGraph values={evalHistory} activeIndex={plyIndex} onSelect={(i) => void goTo(i)} />
          </div>
        </div>

        {/* Engine Panel */}
        <div className="space-y-4 lg:col-span-6">
          <ThinkingSettingsPanel
            settings={settings}
            onChange={setSettings}
            status={status}
            capabilities={capabilities}
            nnueAvailable={nnueAvailable}
            stats={stats}
            onStop={stopAnalysis}
            onClearHash={() => clientRef.current?.clearHash()}
            showMultiPv={true}
            allowInfiniteToggle={true}
          />

          <div className="panel space-y-2.5 p-4">
            <span className="text-xs font-medium uppercase tracking-wider text-zinc-400">
              Principal Variations (MultiPV {settings.multipv})
            </span>

            <div className="space-y-1.5">
              {sortedLines.length === 0 ? (
                <p className="py-2 text-xs text-zinc-500">
                  Press Analyze to compute WATERFISH evaluations and candidate lines.
                </p>
              ) : (
                sortedLines.map((ln) => (
                  <div
                    key={ln.multipv}
                    className="flex items-start gap-3 rounded-lg border border-line bg-obsidian px-3 py-2 font-mono text-xs"
                  >
                    <span className="min-w-[3.4rem] font-semibold text-accentbright">
                      {ln.score ? formatScore(ln.score) : '—'}
                    </span>
                    <span className="min-w-[2.4rem] text-zinc-500">d{ln.depth}</span>
                    <span className="text-zinc-200">{renderPvSan(currentFen, ln.pv)}</span>
                  </div>
                ))
              )}
            </div>
          </div>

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
                <button onClick={() => void loadFen()} className="btn-secondary py-1.5 text-xs">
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
              <button onClick={() => void loadPgn()} className="btn-secondary py-1.5 text-xs">
                Import PGN
              </button>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};
