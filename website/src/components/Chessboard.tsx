import React, { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import { Chess, Square } from 'chess.js';
import { Crown } from 'lucide-react';

interface ChessboardProps {
  fen: string;
  orientation?: 'w' | 'b';
  lastMove?: { from: string; to: string } | null;
  interactive?: boolean;
  onMove?: (from: string, to: string, promotion?: string) => boolean;
}

const FILES = ['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'];
const RANKS = ['8', '7', '6', '5', '4', '3', '2', '1'];

// Clean, high-contrast vector piece glyphs rendered in styled SVG
// so there are zero external network asset dependencies and razor-sharp HiDPI rendering.
const PIECE_PATHS: Record<string, string> = {
  p: 'M22.5 9c-2.21 0-4 1.79-4 4 0 .89.29 1.71.78 2.38C17.33 16.5 16 18.59 16 21c0 2.03.94 3.84 2.41 5.03-3 1.06-7.41 5.55-7.41 13.47h23c0-7.92-4.41-12.41-7.41-13.47 1.47-1.19 2.41-3 2.41-5.03 0-2.41-1.33-4.5-3.28-5.62.49-.67.78-1.49.78-2.38 0-2.21-1.79-4-4-4z',
  r: 'M9 39h27v-3H9v3zM12.5 32l1.5-2.5h17l1.5 2.5h-20zM12 36v-4h21v4H12zM14 29.5v-13h17v13H14zM14 16.5L11 14h23l-3 2.5H14zM11 14V9h4v2h5V9h5v2h5V9h4v5H11z',
  n: 'M22 10c10.5 1 16.5 8 16 29H15c0-9 10-6.5 8-21M24 18c.38 2.91-5.55 7.37-8 9-3 2-2.82 4.34-5 4-1.042-.94 1.41-3.04 0-3-1 0 .19 1.23-1 2-1 0-4.003 1-4-4 0-2 6-12 6-12s1.89-1.9 2-3.5c-.73-.994-.5-2-.5-3 1-1 3 2.5 3 2.5h2s.78-1.992 2.5-3c1 0 1 3 1 3',
  b: 'M9 36c3.39-.97 10.11.43 13.5-2 3.39 2.43 10.11 1.03 13.5 2 0 0 1.65.54 3 2-.68.97-1.65.99-3 .5-3.39-.97-10.11.46-13.5-1-3.39 1.46-10.11.03-13.5 1-1.354.49-2.323.47-3-.5 1.354-1.94 3-2 3-2zM15 32c2.5 2.5 12.5 2.5 15 0 .5-1.5 0-2 0-2 0-2.5-2.5-4-2.5-4 5.5-1.5 6-11.5-5-15.5-11 4-10.5 14-5 15.5 0 0-2.5 1.5-2.5 4 0 0-.5.5 0 2zM25 8a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0z',
  q: 'M9 26c8.5-1.5 21-1.5 27 0l2.5-12.5L31 25l-.3-14.1-5.2 13.6-3-14.5-3 14.5-5.2-13.6L14 25 6.5 13.5 9 26zM9 26c0 2 1.5 2 2.5 4 1 1.5 1 1 .5 3.5-1.5 1-1 2.5-1 2.5-1.5 1.5 0 2.5 0 2.5 6.5 1 16.5 1 23 0 0 0 1.5-1 0-2.5 0 0 .5-1.5-1-2.5-.5-2.5-.5-2 .5-3.5 1-2 2.5-2 2.5-4-8.5-1.5-18.5-1.5-27 0z',
  k: 'M22.5 11.63V6M20 8h5M22.5 25s4.5-7.5 3-10.5c0 0-1-2.5-3-2.5s-3 2.5-3 2.5c-1.5 3 3 10.5 3 10.5M12.5 37c5.5 3.5 14.5 3.5 20 0v-7s9-4.5 6-10.5c-4-6.5-13.5-3.5-16 4V27v-3.5c-2.5-7.5-12-10.5-16-4-3 6 6 10.5 6 10.5v7',
};

type SoundKind = 'move' | 'capture' | 'castle' | 'promo' | 'check' | 'checkmate' | 'draw';

let sharedAudioCtx: AudioContext | null = null;
let sharedNoiseBuffer: AudioBuffer | null = null;

function getAudioCtx(): AudioContext | null {
  if (typeof window === 'undefined') return null;
  const Ctx =
    window.AudioContext ||
    (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
  if (!Ctx) return null;
  if (!sharedAudioCtx) {
    sharedAudioCtx = new Ctx();
  }
  if (sharedAudioCtx.state === 'suspended') {
    sharedAudioCtx.resume().catch(() => {});
  }
  return sharedAudioCtx;
}

function getNoiseBuffer(ctx: AudioContext): AudioBuffer {
  if (sharedNoiseBuffer && sharedNoiseBuffer.sampleRate === ctx.sampleRate) {
    return sharedNoiseBuffer;
  }
  const len = Math.floor(ctx.sampleRate * 0.12);
  const buf = ctx.createBuffer(1, len, ctx.sampleRate);
  const data = buf.getChannelData(0);
  for (let i = 0; i < len; i++) {
    data[i] = Math.random() * 2 - 1;
  }
  sharedNoiseBuffer = buf;
  return buf;
}

// Short band-passed noise transient simulating wood-on-wood impact
function playWoodClick(
  ctx: AudioContext,
  filterFreq: number,
  q: number,
  duration: number,
  volume: number,
  delay = 0
) {
  const start = ctx.currentTime + delay;
  const src = ctx.createBufferSource();
  src.buffer = getNoiseBuffer(ctx);

  const filter = ctx.createBiquadFilter();
  filter.type = 'bandpass';
  filter.frequency.setValueAtTime(filterFreq, start);
  filter.Q.setValueAtTime(q, start);

  const gain = ctx.createGain();
  gain.gain.setValueAtTime(0.0001, start);
  gain.gain.linearRampToValueAtTime(volume, start + 0.002);
  gain.gain.exponentialRampToValueAtTime(0.0001, start + duration);

  src.connect(filter);
  filter.connect(gain);
  gain.connect(ctx.destination);
  src.start(start);
  src.stop(start + duration + 0.01);
}

// Damped low-mid body resonance simulating a hollow wooden chess board
function playWoodBody(
  ctx: AudioContext,
  freqStart: number,
  freqEnd: number,
  duration: number,
  volume: number,
  delay = 0,
  type: OscillatorType = 'sine'
) {
  const start = ctx.currentTime + delay;
  const osc = ctx.createOscillator();
  const gain = ctx.createGain();
  osc.type = type;
  osc.frequency.setValueAtTime(freqStart, start);
  if (freqEnd !== freqStart) {
    osc.frequency.exponentialRampToValueAtTime(Math.max(35, freqEnd), start + duration);
  }
  gain.gain.setValueAtTime(0.0001, start);
  gain.gain.linearRampToValueAtTime(volume, start + 0.003);
  gain.gain.exponentialRampToValueAtTime(0.0001, start + duration);
  osc.connect(gain);
  gain.connect(ctx.destination);
  osc.start(start);
  osc.stop(start + duration + 0.015);
}

function playWoodMove(ctx: AudioContext, delay = 0, gainScale = 1) {
  // Crisp Chess.com / Lichess-style wooden piece placement
  playWoodClick(ctx, 1350, 2.2, 0.028, 0.42 * gainScale, delay);
  playWoodClick(ctx, 560, 1.4, 0.042, 0.24 * gainScale, delay);
  playWoodBody(ctx, 195, 92, 0.055, 0.2 * gainScale, delay);
}

function playWoodCapture(ctx: AudioContext, delay = 0) {
  // Slightly sharper, heavier wooden clack on capture
  playWoodClick(ctx, 1950, 2.0, 0.032, 0.52, delay);
  playWoodClick(ctx, 820, 1.5, 0.048, 0.32, delay);
  playWoodBody(ctx, 155, 62, 0.075, 0.28, delay);
  playWoodClick(ctx, 1450, 2.4, 0.022, 0.22, delay + 0.026);
}

function playBoardSound(kind: SoundKind) {
  try {
    const ctx = getAudioCtx();
    if (!ctx) return;

    switch (kind) {
      case 'move':
        playWoodMove(ctx, 0, 1);
        break;
      case 'capture':
        playWoodCapture(ctx, 0);
        break;
      case 'castle':
        playWoodMove(ctx, 0, 0.92);
        playWoodMove(ctx, 0.095, 1.05);
        break;
      case 'promo':
        playWoodMove(ctx, 0, 0.95);
        playWoodBody(ctx, 587.33, 587.33, 0.14, 0.08, 0.055, 'sine');
        playWoodBody(ctx, 880, 880, 0.22, 0.07, 0.115, 'sine');
        break;
      case 'check':
        playWoodMove(ctx, 0, 0.9);
        playWoodClick(ctx, 2600, 3.2, 0.03, 0.16, 0.02);
        playWoodBody(ctx, 520, 460, 0.09, 0.07, 0.035, 'triangle');
        break;
      case 'checkmate':
        playWoodCapture(ctx, 0);
        // Subtle, clean game-end chord
        playWoodBody(ctx, 392.0, 392.0, 0.36, 0.085, 0.07, 'sine');
        playWoodBody(ctx, 493.88, 493.88, 0.4, 0.075, 0.13, 'sine');
        playWoodBody(ctx, 587.33, 587.33, 0.52, 0.08, 0.19, 'sine');
        break;
      case 'draw':
        playWoodMove(ctx, 0, 0.85);
        playWoodBody(ctx, 349.23, 329.63, 0.28, 0.07, 0.07, 'sine');
        break;
    }
  } catch {
    // Ignore audio errors on restricted devices/browsers
  }
}

function countPieces(fen: string): number {
  const boardPart = fen.split(' ')[0] || '';
  let count = 0;
  for (const ch of boardPart) {
    if (/[prnbqkPRNBQK]/.test(ch)) count++;
  }
  return count;
}

function PieceSvg({
  type,
  color,
  className = '',
}: {
  type: string;
  color: 'w' | 'b';
  className?: string;
}) {
  const fill = color === 'w' ? '#f8fafc' : '#181c26';
  const stroke = color === 'w' ? '#0f172a' : '#d4d8e1';
  const detail = color === 'w' ? '#0f172a' : '#e2e8f0';
  return (
    <svg
      viewBox="0 0 45 45"
      className={`h-[88%] w-[88%] select-none drop-shadow-sm ${className}`}
    >
      <path
        d={PIECE_PATHS[type]}
        fill={fill}
        stroke={stroke}
        strokeWidth="1.6"
        strokeLinecap="round"
        strokeLinejoin="round"
      />
      {type === 'k' && (
        <path
          d="M12.5 30c5.5-3 14.5-3 20 0M12.5 33.5c5.5-3 14.5-3 20 0M12.5 37c5.5-3 14.5-3 20 0"
          fill="none"
          stroke={detail}
          strokeWidth="1.3"
        />
      )}
      {type === 'q' && (
        <g fill={fill} stroke={stroke} strokeWidth="1.3">
          <circle cx="6" cy="12" r="2" />
          <circle cx="14" cy="9" r="2" />
          <circle cx="22.5" cy="8" r="2" />
          <circle cx="31" cy="9" r="2" />
          <circle cx="39" cy="12" r="2" />
          <path d="M11.5 30c3.5-1 18.5-1 22 0M12 33.5c6-1 15-1 21 0" fill="none" stroke={detail} />
        </g>
      )}
      {type === 'b' && (
        <path
          d="M17.5 26h10M15 30h15m-7.5-14.5v5M20 18h5"
          fill="none"
          stroke={detail}
          strokeWidth="1.4"
        />
      )}
      {type === 'n' && <circle cx="14.5" cy="15.5" r="0.9" fill={detail} stroke="none" />}
    </svg>
  );
}

export const Chessboard: React.FC<ChessboardProps> = ({
  fen,
  orientation = 'w',
  lastMove = null,
  interactive = true,
  onMove,
}) => {
  const [selected, setSelected] = useState<string | null>(null);
  const [pendingPromo, setPendingPromo] = useState<{
    from: string;
    to: string;
    color: 'w' | 'b';
  } | null>(null);
  const [dragFrom, setDragFrom] = useState<string | null>(null);
  const [dragOver, setDragOver] = useState<string | null>(null);
  const [markedSquares, setMarkedSquares] = useState<Set<string>>(() => new Set());
  const [mateOverlayDismissed, setMateOverlayDismissed] = useState(false);

  const prevFenRef = useRef<string | null>(null);

  const chess = useMemo(() => {
    try {
      return new Chess(fen);
    } catch {
      return new Chess();
    }
  }, [fen]);

  const isCheckmate = chess.isCheckmate();
  const isStalemate = chess.isStalemate();
  const isDraw = chess.isDraw();
  const isInCheck = chess.inCheck();

  const board = chess.board();
  const checkedKingSquare = useMemo(() => {
    if (!isInCheck) return null;
    const turn = chess.turn();
    for (let r = 0; r < 8; r++) {
      for (let f = 0; f < 8; f++) {
        const piece = board[r][f];
        if (piece && piece.type === 'k' && piece.color === turn) {
          return `${FILES[f]}${8 - r}`;
        }
      }
    }
    return null;
  }, [chess, board, isInCheck]);

  // Play sound effects & clear marks when the board position changes
  useEffect(() => {
    const prevFen = prevFenRef.current;
    prevFenRef.current = fen;

    if (prevFen === null || prevFen === fen) return;

    setMarkedSquares(new Set());
    setMateOverlayDismissed(false);

    if (isCheckmate) {
      playBoardSound('checkmate');
    } else if (isStalemate || isDraw) {
      playBoardSound('draw');
    } else if (isInCheck) {
      playBoardSound('check');
    } else if (lastMove) {
      try {
        const prev = new Chess(prevFen);
        const movedPiece = prev.get(lastMove.from as Square);
        const isCastle =
          movedPiece?.type === 'k' &&
          Math.abs(lastMove.from.charCodeAt(0) - lastMove.to.charCodeAt(0)) === 2;
        const currPiece = chess.get(lastMove.to as Square);
        const isPromo =
          movedPiece?.type === 'p' &&
          currPiece?.type !== 'p' &&
          (lastMove.to[1] === '8' || lastMove.to[1] === '1');
        const isCapture = countPieces(fen) < countPieces(prevFen);

        if (isPromo) {
          playBoardSound('promo');
        } else if (isCastle) {
          playBoardSound('castle');
        } else if (isCapture) {
          playBoardSound('capture');
        } else {
          playBoardSound('move');
        }
      } catch {
        playBoardSound('move');
      }
    } else {
      playBoardSound('move');
    }
  }, [fen, lastMove, isCheckmate, isStalemate, isDraw, isInCheck, chess]);

  // Allow Escape key to cancel selection or promotion dialog
  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      if (e.key === 'Escape') {
        setSelected(null);
        setPendingPromo(null);
        setDragFrom(null);
        setDragOver(null);
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, []);

  const activeSource = dragFrom ?? selected;
  const legalTargets = useMemo(() => {
    if (!activeSource || !interactive) return new Set<string>();
    const moves = chess.moves({ square: activeSource as Square, verbose: true });
    return new Set(moves.map((m) => m.to));
  }, [chess, activeSource, interactive]);

  const attemptMove = useCallback(
    (from: string, to: string) => {
      const piece = chess.get(from as Square);
      const isPromo =
        piece &&
        piece.type === 'p' &&
        ((piece.color === 'w' && to[1] === '8') || (piece.color === 'b' && to[1] === '1'));
      if (isPromo) {
        setPendingPromo({ from, to, color: piece.color });
        return true;
      }
      const ok = onMove?.(from, to);
      if (ok) {
        setSelected(null);
        setDragFrom(null);
        setDragOver(null);
        return true;
      }
      return false;
    },
    [chess, onMove]
  );

  const displayRanks = orientation === 'w' ? RANKS : [...RANKS].reverse();
  const displayFiles = orientation === 'w' ? FILES : [...FILES].reverse();

  const handleSquareClick = (sq: string) => {
    if (markedSquares.size > 0) setMarkedSquares(new Set());
    if (!interactive || pendingPromo) return;
    if (selected === sq) {
      setSelected(null);
      return;
    }

    if (selected && legalTargets.has(sq)) {
      if (attemptMove(selected, sq)) return;
    }

    const piece = chess.get(sq as Square);
    if (piece && piece.color === chess.turn()) {
      setSelected(sq);
    } else {
      setSelected(null);
    }
  };

  const handleContextMenu = (e: React.MouseEvent, sq: string) => {
    e.preventDefault();
    setSelected(null);
    setMarkedSquares((prev) => {
      const next = new Set(prev);
      if (next.has(sq)) {
        next.delete(sq);
      } else {
        next.add(sq);
      }
      return next;
    });
  };

  const handleDragStart = (e: React.DragEvent, sq: string) => {
    if (!interactive || pendingPromo) {
      e.preventDefault();
      return;
    }
    const piece = chess.get(sq as Square);
    if (!piece || piece.color !== chess.turn()) {
      e.preventDefault();
      return;
    }
    setDragFrom(sq);
    setSelected(sq);
    e.dataTransfer.effectAllowed = 'move';
    e.dataTransfer.setData('text/plain', sq);
  };

  const handleDragOver = (e: React.DragEvent, sq: string) => {
    if (!interactive || !dragFrom) return;
    if (legalTargets.has(sq)) {
      e.preventDefault();
      e.dataTransfer.dropEffect = 'move';
      if (dragOver !== sq) setDragOver(sq);
    }
  };

  const handleDrop = (e: React.DragEvent, sq: string) => {
    e.preventDefault();
    const from = dragFrom || e.dataTransfer.getData('text/plain');
    setDragOver(null);
    setDragFrom(null);
    if (!interactive || !from || from === sq) return;
    if (legalTargets.has(sq)) {
      attemptMove(from, sq);
    }
  };

  const handleDragEnd = () => {
    setDragFrom(null);
    setDragOver(null);
  };

  const commitPromo = (promo: 'q' | 'r' | 'b' | 'n') => {
    if (!pendingPromo) return;
    onMove?.(pendingPromo.from, pendingPromo.to, promo);
    setPendingPromo(null);
    setSelected(null);
    setDragFrom(null);
    setDragOver(null);
  };

  const winnerLabel = chess.turn() === 'w' ? 'Black wins' : 'White wins';

  return (
    <div className="relative aspect-square w-full select-none overflow-hidden rounded-lg border border-line bg-graphite shadow-2xl">
      <div className="grid h-full w-full grid-cols-8 grid-rows-8">
        {displayRanks.map((rank, rIdx) =>
          displayFiles.map((file, fIdx) => {
            const sq = `${file}${rank}`;
            const fileNum = file.charCodeAt(0) - 97;
            const rankNum = parseInt(rank, 10) - 1;
            const isLight = (fileNum + rankNum) % 2 === 1;
            const boardRow = 7 - rankNum;
            const piece = board[boardRow][fileNum];
            const isSelected = selected === sq;
            const isLast = Boolean(lastMove && (lastMove.from === sq || lastMove.to === sq));
            const isLastTo = Boolean(lastMove && lastMove.to === sq);
            const isTarget = legalTargets.has(sq);
            const isDragHover = dragOver === sq && isTarget;
            const isCheck = checkedKingSquare === sq;
            const isMatedKing = isCheckmate && isCheck;
            const isMarked = markedSquares.has(sq);
            const isDraggable = Boolean(interactive && piece && piece.color === chess.turn());

            let bg = isLight ? 'bg-[#364054]' : 'bg-[#1a202c]';
            if (isLast) bg = isLight ? 'bg-[#3e5880]' : 'bg-[#263b5e]';
            if (isMarked) bg = isLight ? 'bg-amber-500/55' : 'bg-amber-600/50';
            if (isSelected) bg = 'bg-[#2563eb]/75';
            if (isCheck) bg = 'bg-rose-600/80';

            return (
              <button
                key={sq}
                type="button"
                aria-label={`Square ${sq}${piece ? ` ${piece.color === 'w' ? 'White' : 'Black'} ${piece.type}` : ''}`}
                onClick={() => handleSquareClick(sq)}
                onContextMenu={(e) => handleContextMenu(e, sq)}
                onDragOver={(e) => handleDragOver(e, sq)}
                onDrop={(e) => handleDrop(e, sq)}
                className={`relative flex items-center justify-center transition-colors duration-150 focus:outline-none focus:ring-1 focus:ring-inset focus:ring-accentbright ${bg} ${
                  isCheck ? 'wf-check-glow' : ''
                } ${isDragHover ? 'ring-2 ring-inset ring-accentbright/90' : ''} ${
                  interactive ? 'cursor-pointer' : 'cursor-default'
                }`}
              >
                {fIdx === 0 && (
                  <span
                    className={`pointer-events-none absolute left-1 top-0.5 font-mono text-[10px] font-semibold leading-none ${
                      isLight ? 'text-slate-900/75' : 'text-slate-300/70'
                    }`}
                  >
                    {rank}
                  </span>
                )}
                {rIdx === 7 && (
                  <span
                    className={`pointer-events-none absolute bottom-0.5 right-1 font-mono text-[10px] font-semibold leading-none ${
                      isLight ? 'text-slate-900/75' : 'text-slate-300/70'
                    }`}
                  >
                    {file}
                  </span>
                )}

                {isMatedKing && (
                  <>
                    <span className="wf-mate-ring pointer-events-none absolute inset-[12%] rounded-full border-2 border-rose-300/90" />
                    <span
                      className="wf-mate-ring pointer-events-none absolute inset-[12%] rounded-full border-2 border-amber-300/70"
                      style={{ animationDelay: '0.45s' }}
                    />
                  </>
                )}

                {piece && (
                  <div
                    draggable={isDraggable}
                    onDragStart={(e) => handleDragStart(e, sq)}
                    onDragEnd={handleDragEnd}
                    className={`relative z-[1] flex h-full w-full items-center justify-center transition-opacity ${
                      dragFrom === sq ? 'opacity-40' : 'opacity-100'
                    } ${isDraggable ? 'cursor-grab active:cursor-grabbing' : ''} ${
                      isMatedKing ? 'wf-king-mate' : isLastTo ? 'wf-piece-land' : ''
                    }`}
                  >
                    <PieceSvg type={piece.type} color={piece.color} />
                  </div>
                )}

                {isTarget && !piece && (
                  <span
                    className={`pointer-events-none absolute rounded-full transition-transform ${
                      isDragHover
                        ? 'h-[34%] w-[34%] bg-accentbright/90'
                        : 'h-[26%] w-[26%] bg-accentbright/65'
                    }`}
                  />
                )}
                {isTarget && piece && (
                  <span
                    className={`pointer-events-none absolute inset-[6%] rounded-full border-[3px] ${
                      isDragHover ? 'border-accentbright' : 'border-accentbright/80'
                    }`}
                  />
                )}
              </button>
            );
          })
        )}
      </div>

      {/* Animated Checkmate overlay (click to dismiss and inspect board) */}
      {isCheckmate && !mateOverlayDismissed && (
        <div
          role="dialog"
          aria-label="Checkmate"
          onClick={() => setMateOverlayDismissed(true)}
          className="absolute inset-0 z-20 flex cursor-pointer items-center justify-center bg-black/45 backdrop-blur-[1.5px]"
        >
          <div className="wf-fade-scale flex flex-col items-center gap-2 rounded-xl border border-rose-400/50 bg-obsidian/90 px-7 py-5 text-center shadow-2xl">
            <Crown className="h-8 w-8 text-amber-400 drop-shadow-[0_0_8px_rgba(251,191,36,0.65)]" />
            <div className="font-mono text-2xl font-bold tracking-[0.16em] text-white">
              CHECKMATE
            </div>
            <div className="text-sm font-medium text-rose-200">{winnerLabel}</div>
            <span className="mt-1 text-[11px] text-zinc-400">Click anywhere to inspect board</span>
          </div>
        </div>
      )}

      {pendingPromo && (
        <div className="absolute inset-0 z-30 flex items-center justify-center bg-black/60 backdrop-blur-[2px]">
          <div className="panel-elevated wf-fade-scale flex flex-col items-center gap-3 p-4 shadow-2xl">
            <span className="text-xs font-medium uppercase tracking-wider text-zinc-400">
              Choose Promotion
            </span>
            <div className="flex gap-2">
              {(['q', 'r', 'b', 'n'] as const).map((p) => (
                <button
                  key={p}
                  type="button"
                  onClick={() => commitPromo(p)}
                  className="flex h-14 w-14 items-center justify-center rounded-lg border border-line bg-graphite transition hover:scale-105 hover:border-accent hover:bg-slatecard"
                  title={p.toUpperCase()}
                >
                  <PieceSvg type={p} color={pendingPromo.color} />
                </button>
              ))}
            </div>
            <button
              type="button"
              onClick={() => setPendingPromo(null)}
              className="text-xs text-zinc-400 hover:text-zinc-200"
            >
              Cancel
            </button>
          </div>
        </div>
      )}
    </div>
  );
};
