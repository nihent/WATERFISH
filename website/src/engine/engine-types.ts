export interface EngineScore {
  type: 'cp' | 'mate';
  value: number; // White-perspective when normalized, or stm-perspective raw
}

export interface ParsedInfo {
  depth: number;
  seldepth: number;
  multipv: number;
  score: EngineScore;
  nodes: number;
  nps: number;
  hashfull: number;
  timeMs: number;
  pv: string[];
}

export interface ParsedBestMove {
  bestMove: string;
  ponderMove?: string;
}

export interface SearchRequest {
  fen?: string;
  moves?: string[];
  goCommand: string;
  multipv?: number;
  useNnue?: boolean;
}

export type EngineStatus = 'idle' | 'loading' | 'ready' | 'searching' | 'error';
