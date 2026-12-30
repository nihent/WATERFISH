import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Chess } from 'chess.js';
import { FlipVertical2, RotateCcw, Undo2, Cpu } from 'lucide-react';
import { Chessboard } from '../components/Chessboard';
import { EvaluationBar } from '../components/EvaluationBar';
import { LiveSearchStats, ThinkingSettingsPanel } from '../components/ThinkingSettingsPanel';
import { EngineCapabilities, EngineScore, EngineStatus } from '../engine/engine-types';
import {
  DEFAULT_PLAY_SETTINGS,
  ThinkingSettings,
  buildGoCommand,
  getModePreset,
  loadSavedSettings,
  saveSettings,
} from '../engine/thinking-modes';
import { WaterfishClient } from '../engine/waterfish.client';

type PlayerSide = 'w' | 'b';

const STORAGE_KEY = 'waterfish.play.settings.v1';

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

function pvToSan(fen: string, pv: string[]): string {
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
}

export const Play: React.FC = () => {
  const [fen, setFen] = useState<string>(() => new Chess().fen());
  const [uciMoves, setUciMoves] = useState<string[]>([]);
  const [sanMoves, setSanMoves] = useState<string[]>([]);
  const [lastMove, setLastMove] = useState<{ from: string; to: string } | null>(null);
  const [humanSide, setHumanSide] = useState<PlayerSide>('w');
  const [orientation, setOrientation] = useState<PlayerSide>('w');
  const [settings, setSettings] = useState<ThinkingSettings>(() =>
    loadSavedSettings(STORAGE_KEY, DEFAULT_PLAY_SETTINGS)
  );
  const [nnueAvailable, setNnueAvailable] = useState(false);
  const [status, setStatus] = useState<EngineStatus>('loading');
  const [evalScore, setEvalScore] = useState<EngineScore | null>(null);
  const [stats, setStats] = useState<LiveSearchStats>(EMPTY_STATS);
  const [capabilities, setCapabilities] = useState<EngineCapabilities>({
    wasmThreadsSupported: false,
    maxThreads: 1,
    hardwareConcurrency: typeof navigator !== 'undefined' ? navigator.hardwareConcurrency || 1 : 1,
    crossOriginIsolated: false,
    simdBackend: 'SCALAR (WASM)',
  });
  const [clocks, setClocks] = useState<{ w: number; b: number }>({ w: 1800, b: 1800 });
  const [error, setError] = useState<string | null>(null);

  const clientRef = useRef<WaterfishClient | null>(null);
  const uciMovesRef = useRef<string[]>([]);
  const fenRef = useRef<string>(fen);
  const humanSideRef = useRef<PlayerSide>(humanSide);
  const searchStartRef = useRef<number>(0);
  const searchMoveCountRef = useRef<number>(0);
  const activeSearchIdRef = useRef<number>(0);

  uciMovesRef.current = uciMoves;
  fenRef.current = fen;
  humanSideRef.current = humanSide;

  useEffect(() => {
    saveSettings(STORAGE_KEY, settings);
    clientRef.current?.setHash(settings.hashMb);
  }, [settings]);

  const chess = useMemo(() => new Chess(fen), [fen]);
  const gameOverText = useMemo(() => {
    if (chess.isCheckmate()) return chess.turn() === 'w' ? 'Black wins by checkmate' : 'White wins by checkmate';
    if (chess.isStalemate()) return 'Draw by stalemate';
    if (chess.isThreefoldRepetition()) return 'Draw by threefold repetition';
    if (chess.isInsufficientMaterial()) return 'Draw by insufficient material';
    if (chess.isDraw()) return 'Draw (50-move rule)';
    if (clocks.w <= 0) return 'Black wins on time';
    if (clocks.b <= 0) return 'White wins on time';
    return null;
  }, [chess, clocks]);

  const applyUciMove = useCallback((uci: string) => {
    const c = new Chess();
    for (const m of uciMovesRef.current) {
      c.move({ from: m.slice(0, 2), to: m.slice(2, 4), promotion: m[4] || undefined });
    }
    const moveObj = c.move({
      from: uci.slice(0, 2),
      to: uci.slice(2, 4),
      promotion: uci[4] || undefined,
    });
    if (!moveObj) return;
    setFen(c.fen());
    setUciMoves((prev) => [...prev, uci]);
    setSanMoves((prev) => [...prev, moveObj.san]);
    setLastMove({ from: moveObj.from, to: moveObj.to });
  }, []);

  useEffect(() => {
    const client = new WaterfishClient({
      onStatus: setStatus,
      onNnueStatus: setNnueAvailable,
      onCapabilities: setCapabilities,
      onInfo: (info, searchId) => {
        if (searchId !== activeSearchIdRef.current) return;
        if (info.multipv !== 1) return;
        const curFen = fenRef.current;
        const turn = new Chess(curFen).turn();
        const sign = turn === 'w' ? 1 : -1;
        const normScore = info.score
          ? { type: info.score.type, value: info.score.value * sign }
          : null;
        if (normScore) setEvalScore(normScore);
        setStats((prev) => ({
          depth: info.depth || prev.depth,
          seldepth: info.seldepth || prev.seldepth,
          nodes: info.nodes || prev.nodes,
          nps: info.nps || prev.nps,
          elapsedMs: info.timeMs || Math.max(0, performance.now() - searchStartRef.current),
          score: normScore ?? prev.score,
          bestMove: info.pv[0] ?? prev.bestMove,
          pvSan: info.pv.length > 0 ? pvToSan(curFen, info.pv) : prev.pvSan,
          hashfull: info.hashfull,
          currmove: info.currmove,
        }));
      },
      onBestMove: (bm, searchId) => {
        // Ignore stale bestmove from an earlier position or cancelled search
        if (searchId !== activeSearchIdRef.current) return;
        if (uciMovesRef.current.length !== searchMoveCountRef.current) return;
        if (bm.bestMove && bm.bestMove !== '0000') {
          applyUciMove(bm.bestMove);
        }
      },
      onError: (err) => setError(err),
    });
    clientRef.current = client;
    client.init(true, settings.hashMb).catch((e) => setError(String(e)));

    return () => {
      activeSearchIdRef.current++;
      client.dispose();
    };
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [applyUciMove]);

  // Smooth live elapsed wall-clock timer while engine thinks
  useEffect(() => {
    if (status !== 'searching') return;
    const id = window.setInterval(() => {
      const elapsed = Math.max(0, performance.now() - searchStartRef.current);
      setStats((prev) => ({ ...prev, elapsedMs: elapsed }));
    }, 200);
    return () => window.clearInterval(id);
  }, [status]);

  // Trigger engine move when it is WATERFISH's turn
  useEffect(() => {
    if (status !== 'ready' || gameOverText) return;
    if (chess.turn() === humanSide) return;
    const goCommand = buildGoCommand(settings);
    searchStartRef.current = performance.now();
    searchMoveCountRef.current = uciMoves.length;
    setStats(EMPTY_STATS);
    clientRef.current
      ?.search({
        moves: uciMoves,
        goCommand,
        multipv: 1,
        useNnue: settings.useNnue && nnueAvailable,
        hashMb: settings.hashMb,
      })
      .then((sid) => {
        if (typeof sid === 'number') activeSearchIdRef.current = sid;
      })
      .catch((e) => setError(String(e)));
  }, [status, chess, humanSide, uciMoves, settings, gameOverText, nnueAvailable]);

  // Simple game clock (counts only in non-unlimited play)
  useEffect(() => {
    if (gameOverText || sanMoves.length === 0) return;
    const timer = window.setInterval(() => {
      setClocks((prev) => ({
        ...prev,
        [chess.turn()]: Math.max(0, prev[chess.turn()] - 1),
      }));
    }, 1000);
    return () => window.clearInterval(timer);
  }, [chess, gameOverText, sanMoves.length]);

  const handleHumanMove = (from: string, to: string, promotion?: string): boolean => {
    if (gameOverText || status === 'searching' || chess.turn() !== humanSide) return false;
    const c = new Chess(fen);
    const res = c.move({ from, to, promotion: promotion || undefined });
    if (!res) return false;
    const uci = `${from}${to}${promotion ?? ''}`;
    setFen(c.fen());
    setUciMoves((prev) => [...prev, uci]);
    setSanMoves((prev) => [...prev, res.san]);
    setLastMove({ from, to });
    return true;
  };

  const stopAndPlayBestMove = async () => {
    activeSearchIdRef.current++;
    const saved = await clientRef.current?.stop();
    if (saved && saved !== '0000' && uciMovesRef.current.length === searchMoveCountRef.current) {
      applyUciMove(saved);
    }
  };

  const resetGame = async (newSide?: PlayerSide) => {
    activeSearchIdRef.current++;
    await clientRef.current?.stop();
    clientRef.current?.newGame();
    const chosen = newSide ?? humanSide;
    setHumanSide(chosen);
    setOrientation(chosen);
    setFen(new Chess().fen());
    setUciMoves([]);
    setSanMoves([]);
    setLastMove(null);
    setEvalScore(null);
    setStats(EMPTY_STATS);
    setClocks({ w: 1800, b: 1800 });
    setError(null);
  };

  const undoTurn = async () => {
    if (uciMoves.length === 0) return;
    activeSearchIdRef.current++;
    await clientRef.current?.stop();
    const back = uciMoves.length >= 2 && chess.turn() === humanSide ? 2 : 1;
    const nextUci = uciMoves.slice(0, -back);
    const c = new Chess();
    const nextSan: string[] = [];
    let lm: { from: string; to: string } | null = null;
    for (const m of nextUci) {
      const mv = c.move({ from: m.slice(0, 2), to: m.slice(2, 4), promotion: m[4] || undefined });
      if (mv) {
        nextSan.push(mv.san);
        lm = { from: mv.from, to: mv.to };
      }
    }
    setFen(c.fen());
    setUciMoves(nextUci);
    setSanMoves(nextSan);
    setLastMove(lm);
    setStats(EMPTY_STATS);
  };

  const fmtClock = (sec: number) => {
    const m = Math.floor(sec / 60);
    const s = sec % 60;
    return `${m}:${String(s).padStart(2, '0')}`;
  };

  const pairedMoves: Array<{ num: number; w: string; b?: string }> = [];
  for (let i = 0; i < sanMoves.length; i += 2) {
    pairedMoves.push({ num: i / 2 + 1, w: sanMoves[i], b: sanMoves[i + 1] });
  }

  const preset = getModePreset(settings.mode);

  return (
    <div className="mx-auto max-w-6xl px-4 py-8 sm:px-6">
      <div className="mb-5 flex flex-wrap items-center justify-between gap-3">
        <div>
          <h1 className="text-2xl font-semibold tracking-tight text-white">Play WATERFISH</h1>
          <p className="text-sm text-zinc-400">
            Powered by the native C++20 WATERFISH engine compiled to WebAssembly. Default:{' '}
            <span className="font-mono font-semibold text-accentbright">{preset.label}</span> (no
            1.5s limit).
          </p>
        </div>
        <div className="flex items-center gap-2 rounded-lg border border-line bg-graphite px-3 py-1.5 font-mono text-xs">
          <Cpu
            className={`h-3.5 w-3.5 ${
              status === 'searching' ? 'animate-pulse text-accentbright' : 'text-emerald-400'
            }`}
          />
          <span className="text-zinc-300">
            {status === 'loading'
              ? 'Loading WASM...'
              : status === 'searching'
                ? `Thinking (${preset.shortLabel})...`
                : status === 'error'
                  ? 'Engine error'
                  : `Ready · ${preset.shortLabel}`}
          </span>
        </div>
      </div>

      {error && (
        <div className="mb-4 rounded-lg border border-rose-500/40 bg-rose-950/30 px-4 py-2 text-sm text-rose-200">
          {error}
        </div>
      )}

      <div className="grid gap-6 lg:grid-cols-12">
        {/* Board column */}
        <div className="flex gap-3 lg:col-span-7">
          <div className="hidden sm:block">
            <EvaluationBar score={evalScore} orientation={orientation} />
          </div>
          <div className="flex-1 space-y-2">
            {/* Top player bar */}
            <div className="flex items-center justify-between rounded-lg border border-line bg-graphite px-3 py-2 text-sm">
              <span className="font-medium text-zinc-200">
                {orientation === 'w'
                  ? humanSide === 'b' ? 'You (Black)' : `WATERFISH (${preset.shortLabel})`
                  : humanSide === 'w' ? 'You (White)' : `WATERFISH (${preset.shortLabel})`}
              </span>
              <span className="font-mono text-sm font-semibold text-zinc-100">
                {fmtClock(orientation === 'w' ? clocks.b : clocks.w)}
              </span>
            </div>

            <Chessboard
              fen={fen}
              orientation={orientation}
              lastMove={lastMove}
              interactive={!gameOverText && chess.turn() === humanSide && status === 'ready'}
              onMove={handleHumanMove}
            />

            {/* Bottom player bar */}
            <div className="flex items-center justify-between rounded-lg border border-line bg-graphite px-3 py-2 text-sm">
              <span className="font-medium text-zinc-200">
                {orientation === 'w'
                  ? humanSide === 'w' ? 'You (White)' : `WATERFISH (${preset.shortLabel})`
                  : humanSide === 'b' ? 'You (Black)' : `WATERFISH (${preset.shortLabel})`}
              </span>
              <span className="font-mono text-sm font-semibold text-zinc-100">
                {fmtClock(orientation === 'w' ? clocks.w : clocks.b)}
              </span>
            </div>

            {gameOverText && (
              <div className="flex items-center justify-between rounded-lg border border-accent/40 bg-accent/10 px-4 py-3 text-sm text-white">
                <span className="font-medium">{gameOverText}</span>
                <button onClick={() => resetGame()} className="btn-primary py-1.5 text-xs">
                  New Game
                </button>
              </div>
            )}
          </div>
        </div>

        {/* Controls & moves */}
        <div className="space-y-4 lg:col-span-5">
          <div className="panel space-y-3 p-4">
            <div className="grid grid-cols-3 gap-2">
              <button onClick={() => resetGame('w')} className="btn-secondary py-1.5 text-xs">
                Play White
              </button>
              <button onClick={() => resetGame('b')} className="btn-secondary py-1.5 text-xs">
                Play Black
              </button>
              <button
                onClick={() => resetGame(Math.random() < 0.5 ? 'w' : 'b')}
                className="btn-secondary py-1.5 text-xs"
              >
                Random
              </button>
            </div>

            <div className="flex gap-2">
              <button onClick={undoTurn} disabled={uciMoves.length === 0} className="btn-secondary flex-1 py-1.5 text-xs">
                <Undo2 className="h-3.5 w-3.5" /> Undo
              </button>
              <button
                onClick={() => setOrientation((o) => (o === 'w' ? 'b' : 'w'))}
                className="btn-secondary flex-1 py-1.5 text-xs"
              >
                <FlipVertical2 className="h-3.5 w-3.5" /> Flip
              </button>
              <button onClick={() => resetGame()} className="btn-secondary flex-1 py-1.5 text-xs">
                <RotateCcw className="h-3.5 w-3.5" /> Restart
              </button>
            </div>
          </div>

          <ThinkingSettingsPanel
            settings={settings}
            onChange={setSettings}
            status={status}
            capabilities={capabilities}
            nnueAvailable={nnueAvailable}
            stats={stats}
            onStop={stopAndPlayBestMove}
            onClearHash={() => clientRef.current?.clearHash()}
            stopLabel="Stop & Move Now"
            allowInfiniteToggle={false}
          />

          <div className="panel p-4">
            <h2 className="mb-2 text-xs font-medium uppercase tracking-wider text-zinc-400">
              Move History
            </h2>
            <div className="max-h-52 overflow-y-auto font-mono text-xs">
              {pairedMoves.length === 0 ? (
                <p className="text-zinc-500">No moves played yet.</p>
              ) : (
                <table className="w-full">
                  <tbody>
                    {pairedMoves.map((row) => (
                      <tr key={row.num} className="border-b border-line/50 last:border-0">
                        <td className="w-10 py-1 text-zinc-500">{row.num}.</td>
                        <td className="py-1 text-zinc-100">{row.w}</td>
                        <td className="py-1 text-zinc-100">{row.b ?? ''}</td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              )}
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};
