import { ParsedBestMove, ParsedInfo } from './engine-types';

export function parseInfoLine(line: string): ParsedInfo | null {
  if (!line.startsWith('info ') || line.startsWith('info string ')) return null;
  const tokens = line.trim().split(/\s+/);
  let depth = 0;
  let seldepth = 0;
  let multipv = 1;
  let scoreType: 'cp' | 'mate' = 'cp';
  let scoreVal = 0;
  let hasScore = false;
  let nodes = 0;
  let nps = 0;
  let hashfull = 0;
  let timeMs = 0;
  let hasStats = false;
  let currmove: string | undefined;
  let currmovenumber: number | undefined;
  const pv: string[] = [];

  for (let i = 1; i < tokens.length; i++) {
    const t = tokens[i];
    if (t === 'depth' && i + 1 < tokens.length) {
      depth = parseInt(tokens[++i], 10) || 0;
      hasStats = true;
    } else if (t === 'seldepth' && i + 1 < tokens.length) {
      seldepth = parseInt(tokens[++i], 10) || 0;
    } else if (t === 'multipv' && i + 1 < tokens.length) {
      multipv = parseInt(tokens[++i], 10) || 1;
    } else if (t === 'score' && i + 2 < tokens.length) {
      const kind = tokens[++i];
      const val = parseInt(tokens[++i], 10) || 0;
      if (kind === 'cp' || kind === 'mate') {
        scoreType = kind;
        scoreVal = val;
        hasScore = true;
      }
    } else if (t === 'nodes' && i + 1 < tokens.length) {
      nodes = parseInt(tokens[++i], 10) || 0;
      hasStats = true;
    } else if (t === 'nps' && i + 1 < tokens.length) {
      nps = parseInt(tokens[++i], 10) || 0;
    } else if (t === 'hashfull' && i + 1 < tokens.length) {
      hashfull = parseInt(tokens[++i], 10) || 0;
    } else if (t === 'time' && i + 1 < tokens.length) {
      timeMs = parseInt(tokens[++i], 10) || 0;
    } else if (t === 'currmove' && i + 1 < tokens.length) {
      currmove = tokens[++i];
    } else if (t === 'currmovenumber' && i + 1 < tokens.length) {
      currmovenumber = parseInt(tokens[++i], 10) || 0;
    } else if (t === 'pv') {
      for (let j = i + 1; j < tokens.length; j++) {
        pv.push(tokens[j]);
      }
      break;
    }
  }

  if (!hasScore && !hasStats) return null;
  return {
    depth,
    seldepth,
    multipv,
    score: hasScore ? { type: scoreType, value: scoreVal } : null,
    nodes,
    nps,
    hashfull,
    timeMs,
    pv,
    currmove,
    currmovenumber,
  };
}

export function parseBestMoveLine(line: string): ParsedBestMove | null {
  if (!line.startsWith('bestmove ')) return null;
  const parts = line.trim().split(/\s+/);
  if (parts.length < 2) return null;
  const bestMove = parts[1];
  const ponderIdx = parts.indexOf('ponder');
  const ponderMove =
    ponderIdx !== -1 && ponderIdx + 1 < parts.length ? parts[ponderIdx + 1] : undefined;
  return { bestMove, ponderMove };
}

export function formatScore(score: { type: 'cp' | 'mate'; value: number }): string {
  if (score.type === 'mate') {
    const sign = score.value > 0 ? '+' : '-';
    return `${sign}M${Math.abs(score.value)}`;
  }
  const pawns = score.value / 100;
  return `${pawns >= 0 ? '+' : ''}${pawns.toFixed(2)}`;
}

export function scoreToWhiteWinPct(score: { type: 'cp' | 'mate'; value: number }): number {
  if (score.type === 'mate') {
    return score.value > 0 ? 99 : 1;
  }
  // Smooth logistic mapping from centipawns to bar fill %
  const pct = 50 + 50 * (2 / (1 + Math.exp(-0.0038 * score.value)) - 1);
  return Math.max(2, Math.min(98, pct));
}

export function formatElapsedMs(ms: number): string {
  if (ms < 1000) return `${Math.max(0, Math.round(ms))} ms`;
  if (ms < 60000) return `${(ms / 1000).toFixed(1)} s`;
  const m = Math.floor(ms / 60000);
  const s = ((ms % 60000) / 1000).toFixed(0).padStart(2, '0');
  return `${m}m ${s}s`;
}

export function formatNodes(n: number): string {
  if (n >= 1_000_000_000) return `${(n / 1_000_000_000).toFixed(2)}B`;
  if (n >= 1_000_000) return `${(n / 1_000_000).toFixed(2)}M`;
  if (n >= 1_000) return `${(n / 1_000).toFixed(1)}k`;
  return String(Math.round(n));
}
