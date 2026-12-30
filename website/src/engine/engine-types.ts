export interface EngineScore {
  type: 'cp' | 'mate';
  value: number; // White-perspective when normalized, or stm-perspective raw
}

export interface ParsedInfo {
  depth: number;
  seldepth: number;
  multipv: number;
  score: EngineScore | null;
  nodes: number;
  nps: number;
  hashfull: number;
  timeMs: number;
  pv: string[];
  currmove?: string;
  currmovenumber?: number;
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
  hashMb?: number;
}

export interface EngineCapabilities {
  wasmThreadsSupported: boolean;
  maxThreads: number;
  hardwareConcurrency: number;
  crossOriginIsolated: boolean;
  simdBackend: string;
}

export type EngineStatus = 'idle' | 'loading' | 'ready' | 'searching' | 'error';
