import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Chess } from 'chess.js';
import { FlipVertical2, RotateCcw, Undo2, Cpu } from 'lucide-react';
import { Chessboard } from '../components/Chessboard';
import { EvaluationBar } from '../components/EvaluationBar';
import { EngineScore, EngineStatus } from '../engine/engine-types';
import { formatScore } from '../engine/uci-parser';
import { WaterfishClient } from '../engine/waterfish.client';

type PlayerSide = 'w' | 'b';

const TIME_PRESETS = [
  { id: 'd4', label: 'Casual (Depth 4)', go: 'go depth 4', clockSec: 600 },
  { id: 'd6', label: 'Club (Depth 6)', go: 'go depth 6', clockSec: 600 },
  { id: 't500', label: 'Fast (0.5s/move)', go: 'go movetime 500', clockSec: 300 },
  { id: 't1500', label: 'Strong (1.5s/move)', go: 'go movetime 1500', clockSec: 300 },
];

export const Play: React.FC = () => {
  const [fen, setFen] = useState<string>(() => new Chess().fen());
  const [uciMoves, setUciMoves] = useState<string[]>([]);
  const [sanMoves, setSanMoves] = useState<string[]>([]);
  const [lastMove, setLastMove] = useState<{ from: string; to: string } | null>(null);
  const [humanSide, setHumanSide] = useState<PlayerSide>('w');
  const [orientation, setOrientation] = useState<PlayerSide>('w');
  const [presetId, setPresetId] = useState('d6');
  const [useNnue, setUseNnue] = useState(false);
  const [nnueAvailable, setNnueAvailable] = useState(false);
  const [status, setStatus] = useState<EngineStatus>('loading');
  const [evalScore, setEvalScore] = useState<EngineScore | null>(null);
  const [engineDepth, setEngineDepth] = useState(0);
  const [engineNps, setEngineNps] = useState(0);
  const [clocks, setClocks] = useState<{ w: number; b: number }>({ w: 600, b: 600 });
  const [error, setError] = useState<string | null>(null);

  const clientRef = useRef<WaterfishClient | null>(null);
  const uciMovesRef = useRef<string[]>([]);
  const fenRef = useRef<string>(fen);
  const humanSideRef = useRef<PlayerSide>(humanSide);

  uciMovesRef.current = uciMoves;
  fenRef.current = fen;
  humanSideRef.current = humanSide;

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
      onInfo: (info) => {
        if (info.multipv !== 1) return;
        const turn = new Chess(fenRef.current).turn();
        const sign = turn === 'w' ? 1 : -1;
        setEvalScore({ type: info.score.type, value: info.score.value * sign });
        setEngineDepth(info.depth);
        setEngineNps(info.nps);
      },
      onBestMove: (bm) => {
        if (bm.bestMove && bm.bestMove !== '0000') {
          applyUciMove(bm.bestMove);
        }
      },
      onError: (err) => setError(err),
    });
    clientRef.current = client;
    client.init(true).catch((e) => setError(String(e)));

    return () => {
      client.dispose();
    };
  }, [applyUciMove]);

  // Trigger engine move when it is WATERFISH's turn
  useEffect(() => {
    if (status !== 'ready' || gameOverText) return;
    if (chess.turn() === humanSide) return;
    const preset = TIME_PRESETS.find((p) => p.id === presetId) ?? TIME_PRESETS[1];
    clientRef.current?.search({
      moves: uciMoves,
      goCommand: preset.go,
      multipv: 1,
      useNnue: useNnue && nnueAvailable,
    });
  }, [status, chess, humanSide, uciMoves, presetId, gameOverText, useNnue, nnueAvailable]);

  // Simple game clock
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

  const resetGame = async (newSide?: PlayerSide) => {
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
    setEngineDepth(0);
    setEngineNps(0);
    const preset = TIME_PRESETS.find((p) => p.id === presetId) ?? TIME_PRESETS[1];
    setClocks({ w: preset.clockSec, b: preset.clockSec });
  };

  const undoTurn = async () => {
    if (uciMoves.length === 0) return;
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

  return (
    <div className="mx-auto max-w-6xl px-4 py-8 sm:px-6">
      <div className="mb-5 flex flex-wrap items-center justify-between gap-3">
        <div>
          <h1 className="text-2xl font-semibold tracking-tight text-white">Play WATERFISH</h1>
          <p className="text-sm text-zinc-400">
            Powered directly by the WATERFISH C++20 WebAssembly engine running in a Web Worker.
          </p>
        </div>
        <div className="flex items-center gap-2 rounded-lg border border-line bg-graphite px-3 py-1.5 font-mono text-xs">
          <Cpu className={`h-3.5 w-3.5 ${status === 'searching' ? 'animate-pulse text-accentbright' : 'text-emerald-400'}`} />
          <span className="text-zinc-300">
            {status === 'loading'
              ? 'Loading WASM...'
              : status === 'searching'
                ? 'WATERFISH thinking...'
                : status === 'error'
                  ? 'Engine error'
                  : 'WASM Ready'}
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
                  ? humanSide === 'b' ? 'You (Black)' : 'WATERFISH (Black)'
                  : humanSide === 'w' ? 'You (White)' : 'WATERFISH (White)'}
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
                  ? humanSide === 'w' ? 'You (White)' : 'WATERFISH (White)'
                  : humanSide === 'b' ? 'You (Black)' : 'WATERFISH (Black)'}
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
          <div className="panel space-y-4 p-4">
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

            <div className="space-y-1.5">
              <label className="text-xs font-medium text-zinc-400">Strength / Time Control</label>
              <select
                value={presetId}
                onChange={(e) => setPresetId(e.target.value)}
                className="w-full rounded-lg border border-line bg-obsidian px-3 py-2 text-sm text-zinc-100 focus:border-accent focus:outline-none"
              >
                {TIME_PRESETS.map((p) => (
                  <option key={p.id} value={p.id}>
                    {p.label}
                  </option>
                ))}
              </select>
            </div>

            <label className="flex items-center justify-between rounded-lg border border-line bg-obsidian px-3 py-2 text-xs">
              <span className="text-zinc-300">
                Use WFNN v1 NNUE baseline {nnueAvailable ? '' : '(loading...)'}
              </span>
              <input
                type="checkbox"
                checked={useNnue}
                disabled={!nnueAvailable}
                onChange={(e) => setUseNnue(e.target.checked)}
                className="h-4 w-4 accent-blue-500"
              />
            </label>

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

          <div className="panel grid grid-cols-3 gap-3 p-4 font-mono text-xs">
            <div>
              <div className="text-zinc-500">Eval</div>
              <div className="mt-0.5 text-sm font-semibold text-white">
                {evalScore ? formatScore(evalScore) : '—'}
              </div>
            </div>
            <div>
              <div className="text-zinc-500">Depth</div>
              <div className="mt-0.5 text-sm font-semibold text-white">{engineDepth || '—'}</div>
            </div>
            <div>
              <div className="text-zinc-500">NPS</div>
              <div className="mt-0.5 text-sm font-semibold text-accentbright">
                {engineNps ? `${(engineNps / 1000).toFixed(0)}k` : '—'}
              </div>
            </div>
          </div>

          <div className="panel p-4">
            <h2 className="mb-2 text-xs font-medium uppercase tracking-wider text-zinc-400">
              Move History
            </h2>
            <div className="max-h-60 overflow-y-auto font-mono text-xs">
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
