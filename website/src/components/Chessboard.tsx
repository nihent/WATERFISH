import React, { useMemo, useState } from 'react';
import { Chess, Square } from 'chess.js';

interface ChessboardProps {
  fen: string;
  orientation?: 'w' | 'b';
  lastMove?: { from: string; to: string } | null;
  interactive?: boolean;
  onMove?: (from: string, to: string, promotion?: string) => boolean;
}

const FILES = ['a', 'b', 'c', 'd', 'e', 'f', 'g', 'h'];
const RANKS = ['8', '7', '6', '5', '4', '3', '2', '1'];

// Clean, high-contrast minimalist Unicode/vector piece glyphs rendered in styled SVG
// so there are zero external network asset dependencies and razor-sharp HiDPI rendering.
const PIECE_PATHS: Record<string, string> = {
  p: 'M22.5 9c-2.21 0-4 1.79-4 4 0 .89.29 1.71.78 2.38C17.33 16.5 16 18.59 16 21c0 2.03.94 3.84 2.41 5.03-3 1.06-7.41 5.55-7.41 13.47h23c0-7.92-4.41-12.41-7.41-13.47 1.47-1.19 2.41-3 2.41-5.03 0-2.41-1.33-4.5-3.28-5.62.49-.67.78-1.49.78-2.38 0-2.21-1.79-4-4-4z',
  r: 'M9 39h27v-3H9v3zM12.5 32l1.5-2.5h17l1.5 2.5h-20zM12 36v-4h21v4H12zM14 29.5v-13h17v13H14zM14 16.5L11 14h23l-3 2.5H14zM11 14V9h4v2h5V9h5v2h5V9h4v5H11z',
  n: 'M22 10c10.5 1 16.5 8 16 29H15c0-9 10-6.5 8-21M24 18c.38 2.91-5.55 7.37-8 9-3 2-2.82 4.34-5 4-1.042-.94 1.41-3.04 0-3-1 0 .19 1.23-1 2-1 0-4.003 1-4-4 0-2 6-12 6-12s1.89-1.9 2-3.5c-.73-.994-.5-2-.5-3 1-1 3 2.5 3 2.5h2s.78-1.992 2.5-3c1 0 1 3 1 3',
  b: 'M9 36c3.39-.97 10.11.43 13.5-2 3.39 2.43 10.11 1.03 13.5 2 0 0 1.65.54 3 2-.68.97-1.65.99-3 .5-3.39-.97-10.11.46-13.5-1-3.39 1.46-10.11.03-13.5 1-1.354.49-2.323.47-3-.5 1.354-1.94 3-2 3-2zM15 32c2.5 2.5 12.5 2.5 15 0 .5-1.5 0-2 0-2 0-2.5-2.5-4-2.5-4 5.5-1.5 6-11.5-5-15.5-11 4-10.5 14-5 15.5 0 0-2.5 1.5-2.5 4 0 0-.5.5 0 2zM25 8a2.5 2.5 0 1 1-5 0 2.5 2.5 0 1 1 5 0z',
  q: 'M9 26c8.5-1.5 21-1.5 27 0l2.5-12.5L31 25l-.3-14.1-5.2 13.6-3-14.5-3 14.5-5.2-13.6L14 25 6.5 13.5 9 26zM9 26c0 2 1.5 2 2.5 4 1 1.5 1 1 .5 3.5-1.5 1-1 2.5-1 2.5-1.5 1.5 0 2.5 0 2.5 6.5 1 16.5 1 23 0 0 0 1.5-1 0-2.5 0 0 .5-1.5-1-2.5-.5-2.5-.5-2 .5-3.5 1-2 2.5-2 2.5-4-8.5-1.5-18.5-1.5-27 0z',
  k: 'M22.5 11.63V6M20 8h5M22.5 25s4.5-7.5 3-10.5c0 0-1-2.5-3-2.5s-3 2.5-3 2.5c-1.5 3 3 10.5 3 10.5M12.5 37c5.5 3.5 14.5 3.5 20 0v-7s9-4.5 6-10.5c-4-6.5-13.5-3.5-16 4V27v-3.5c-2.5-7.5-12-10.5-16-4-3 6 6 10.5 6 10.5v7',
};

function PieceSvg({ type, color }: { type: string; color: 'w' | 'b' }) {
  const fill = color === 'w' ? '#f8fafc' : '#181c26';
  const stroke = color === 'w' ? '#0f172a' : '#d4d8e1';
  const detail = color === 'w' ? '#0f172a' : '#e2e8f0';
  return (
    <svg viewBox="0 0 45 45" className="h-[88%] w-[88%] select-none drop-shadow-sm">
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
        <path d="M17.5 26h10M15 30h15m-7.5-14.5v5M20 18h5" fill="none" stroke={detail} strokeWidth="1.4" />
      )}
      {type === 'n' && (
        <circle cx="14.5" cy="15.5" r="0.9" fill={detail} stroke="none" />
      )}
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
  const [pendingPromo, setPendingPromo] = useState<{ from: string; to: string; color: 'w' | 'b' } | null>(null);

  const chess = useMemo(() => {
    try {
      return new Chess(fen);
    } catch {
      return new Chess();
    }
  }, [fen]);

  const board = chess.board();
  const checkedKingSquare = useMemo(() => {
    if (!chess.inCheck()) return null;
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
  }, [chess, board]);

  const legalTargets = useMemo(() => {
    if (!selected || !interactive) return new Set<string>();
    const moves = chess.moves({ square: selected as Square, verbose: true });
    return new Set(moves.map((m) => m.to));
  }, [chess, selected, interactive]);

  const displayRanks = orientation === 'w' ? RANKS : [...RANKS].reverse();
  const displayFiles = orientation === 'w' ? FILES : [...FILES].reverse();

  const handleSquareClick = (sq: string) => {
    if (!interactive || pendingPromo) return;
    if (selected === sq) {
      setSelected(null);
      return;
    }

    if (selected && legalTargets.has(sq)) {
      const piece = chess.get(selected as Square);
      const isPromo =
        piece &&
        piece.type === 'p' &&
        ((piece.color === 'w' && sq[1] === '8') || (piece.color === 'b' && sq[1] === '1'));
      if (isPromo) {
        setPendingPromo({ from: selected, to: sq, color: piece.color });
        return;
      }
      const ok = onMove?.(selected, sq);
      if (ok) {
        setSelected(null);
        return;
      }
    }

    const piece = chess.get(sq as Square);
    if (piece && piece.color === chess.turn()) {
      setSelected(sq);
    } else {
      setSelected(null);
    }
  };

  const commitPromo = (promo: 'q' | 'r' | 'b' | 'n') => {
    if (!pendingPromo) return;
    onMove?.(pendingPromo.from, pendingPromo.to, promo);
    setPendingPromo(null);
    setSelected(null);
  };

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
            const isLast = lastMove && (lastMove.from === sq || lastMove.to === sq);
            const isTarget = legalTargets.has(sq);
            const isCheck = checkedKingSquare === sq;

            let bg = isLight ? 'bg-[#333c4d]' : 'bg-[#1a202c]';
            if (isLast) bg = isLight ? 'bg-[#3b5276]' : 'bg-[#253858]';
            if (isSelected) bg = 'bg-[#2563eb]/70';
            if (isCheck) bg = 'bg-rose-600/75';

            return (
              <button
                key={sq}
                type="button"
                aria-label={`Square ${sq}${piece ? ` ${piece.color === 'w' ? 'White' : 'Black'} ${piece.type}` : ''}`}
                onClick={() => handleSquareClick(sq)}
                className={`relative flex items-center justify-center transition-colors focus:outline-none focus:ring-1 focus:ring-inset focus:ring-accentbright ${bg} ${
                  interactive ? 'cursor-pointer' : 'cursor-default'
                }`}
              >
                {fIdx === 0 && (
                  <span
                    className={`pointer-events-none absolute left-1 top-0.5 font-mono text-[10px] font-semibold leading-none ${
                      isLight ? 'text-slate-800/70' : 'text-slate-400/70'
                    }`}
                  >
                    {rank}
                  </span>
                )}
                {rIdx === 7 && (
                  <span
                    className={`pointer-events-none absolute bottom-0.5 right-1 font-mono text-[10px] font-semibold leading-none ${
                      isLight ? 'text-slate-800/70' : 'text-slate-400/70'
                    }`}
                  >
                    {file}
                  </span>
                )}

                {piece && <PieceSvg type={piece.type} color={piece.color} />}

                {isTarget && !piece && (
                  <span className="pointer-events-none absolute h-[26%] w-[26%] rounded-full bg-accentbright/65" />
                )}
                {isTarget && piece && (
                  <span className="pointer-events-none absolute inset-[6%] rounded-full border-[3px] border-accentbright/75" />
                )}
              </button>
            );
          })
        )}
      </div>

      {pendingPromo && (
        <div className="absolute inset-0 z-20 flex items-center justify-center bg-black/60 backdrop-blur-[2px]">
          <div className="panel-elevated flex flex-col items-center gap-3 p-4 shadow-2xl">
            <span className="text-xs font-medium uppercase tracking-wider text-zinc-400">
              Choose Promotion
            </span>
            <div className="flex gap-2">
              {(['q', 'r', 'b', 'n'] as const).map((p) => (
                <button
                  key={p}
                  type="button"
                  onClick={() => commitPromo(p)}
                  className="flex h-14 w-14 items-center justify-center rounded-lg border border-line bg-graphite transition hover:border-accent hover:bg-slatecard"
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
