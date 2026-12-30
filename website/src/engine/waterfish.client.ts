import {
  EngineCapabilities,
  EngineStatus,
  ParsedBestMove,
  ParsedInfo,
  SearchRequest,
} from './engine-types';
import { parseBestMoveLine, parseInfoLine } from './uci-parser';

export interface WaterfishClientCallbacks {
  onStatus?: (status: EngineStatus) => void;
  onInfo?: (info: ParsedInfo, searchId: number) => void;
  onBestMove?: (bm: ParsedBestMove, searchId: number) => void;
  onNnueStatus?: (loaded: boolean) => void;
  onCapabilities?: (caps: EngineCapabilities) => void;
  onLog?: (line: string) => void;
  onError?: (err: string) => void;
}

export class WaterfishClient {
  private worker: Worker | null = null;
  private status: EngineStatus = 'idle';
  private callbacks: WaterfishClientCallbacks;
  private readyPromise: Promise<void> | null = null;
  private nnueLoaded = false;
  private activeSearchId = 0;
  private currentHashMb = 32;
  private simdBackend = 'SCALAR (WASM)';
  private lastCompletedBestMove: string | null = null;

  constructor(callbacks: WaterfishClientCallbacks = {}) {
    this.callbacks = callbacks;
  }

  public getStatus(): EngineStatus {
    return this.status;
  }

  public isNnueLoaded(): boolean {
    return this.nnueLoaded;
  }

  public getActiveSearchId(): number {
    return this.activeSearchId;
  }

  public getLastCompletedBestMove(): string | null {
    return this.lastCompletedBestMove;
  }

  public getCapabilities(): EngineCapabilities {
    const hw = typeof navigator !== 'undefined' && navigator.hardwareConcurrency
      ? navigator.hardwareConcurrency
      : 1;
    const coi = typeof globalThis !== 'undefined' ? Boolean((globalThis as { crossOriginIsolated?: boolean }).crossOriginIsolated) : false;
    // Current compiled WASM target is single-threaded (no __EMSCRIPTEN_PTHREADS__).
    // Report honestly — never silently claim multiple threads are active when single-threaded.
    return {
      wasmThreadsSupported: false,
      maxThreads: 1,
      hardwareConcurrency: hw,
      crossOriginIsolated: coi,
      simdBackend: this.simdBackend,
    };
  }

  private setStatus(s: EngineStatus) {
    this.status = s;
    this.callbacks.onStatus?.(s);
  }

  private baseUrl(): string {
    const u = new URL('.', window.location.href);
    return u.href;
  }

  public init(loadNnue = true, hashMb?: number): Promise<void> {
    if (typeof hashMb === 'number') {
      this.currentHashMb = Math.max(8, Math.min(128, Math.floor(hashMb)));
    }
    if (this.worker && this.readyPromise) return this.readyPromise;
    this.setStatus('loading');
    const workerUrl = this.baseUrl() + 'waterfish-worker.js';
    const worker = new Worker(workerUrl);
    this.worker = worker;

    this.readyPromise = new Promise<void>((resolve, reject) => {
      worker.onmessage = (event) => {
        // Ignore messages from an old terminated worker instance
        if (this.worker !== worker) return;

        const msg = event.data || {};
        if (msg.type === 'ready') {
          this.setStatus('ready');
          this.callbacks.onCapabilities?.(this.getCapabilities());
          resolve();
        } else if (msg.type === 'nnue') {
          this.nnueLoaded = Boolean(msg.loaded);
          this.callbacks.onNnueStatus?.(this.nnueLoaded);
        } else if (msg.type === 'line') {
          const line = String(msg.line || '');
          const msgSearchId = typeof msg.searchId === 'number' ? msg.searchId : this.activeSearchId;

          if (line.startsWith('info string SIMD backend:')) {
            const backend = line.split('SIMD backend:')[1]?.trim() || 'SCALAR';
            this.simdBackend = `${backend} (WASM)`;
            this.callbacks.onCapabilities?.(this.getCapabilities());
          }

          this.callbacks.onLog?.(line);

          // Guard against stale search results from previous positions!
          if (this.status === 'searching' && msgSearchId !== this.activeSearchId) {
            return;
          }

          const info = parseInfoLine(line);
          if (info && this.status === 'searching') {
            if (info.multipv === 1 && info.pv.length > 0 && info.pv[0] !== '0000') {
              this.lastCompletedBestMove = info.pv[0];
            }
            this.callbacks.onInfo?.(info, msgSearchId);
          }

          const bm = parseBestMoveLine(line);
          if (bm) {
            if (msgSearchId === this.activeSearchId) {
              this.setStatus('ready');
              this.callbacks.onBestMove?.(bm, msgSearchId);
            }
          }
        } else if (msg.type === 'search_done') {
          // Ensure status returns to ready even if worker exited without bestmove
          if (msg.searchId === this.activeSearchId && this.status === 'searching') {
            this.setStatus('ready');
          }
        } else if (msg.type === 'error') {
          const err = String(msg.error || 'Unknown worker error');
          this.setStatus('error');
          this.callbacks.onError?.(err);
          reject(new Error(err));
        }
      };

      worker.onerror = (err) => {
        if (this.worker !== worker) return;
        const message = err.message || 'Worker failed to load';
        this.setStatus('error');
        this.callbacks.onError?.(message);
        reject(new Error(message));
      };

      worker.postMessage({
        type: 'init',
        baseUrl: this.baseUrl(),
        loadNnue,
        hashMb: this.currentHashMb,
      });
    });

    return this.readyPromise;
  }

  public async search(req: SearchRequest): Promise<number> {
    if (typeof req.hashMb === 'number') {
      this.currentHashMb = Math.max(8, Math.min(128, Math.floor(req.hashMb)));
    }
    await this.init(true, this.currentHashMb);
    if (!this.worker) return this.activeSearchId;

    const searchId = ++this.activeSearchId;
    this.lastCompletedBestMove = null;
    this.setStatus('searching');
    this.worker.postMessage({
      type: 'search',
      searchId,
      fen: req.fen,
      moves: req.moves,
      goCommand: req.goCommand,
      multipv: req.multipv ?? 1,
      useNnue: req.useNnue ?? false,
      hashMb: this.currentHashMb,
    });
    return searchId;
  }

  /**
   * Stops the active search cleanly, restarts the worker with the configured Hash/NNUE,
   * and returns the last fully completed legal best move (if any) from that search.
   */
  public async stop(): Promise<string | null> {
    const savedBest = this.lastCompletedBestMove;
    if (this.status !== 'searching') return savedBest;

    // Bump searchId so no stale message can ever be accepted
    this.activeSearchId++;
    this.lastCompletedBestMove = null;
    this.dispose();
    await this.init(true, this.currentHashMb);
    return savedBest;
  }

  public setHash(mb: number): void {
    const clamped = Math.max(8, Math.min(128, Math.floor(mb)));
    this.currentHashMb = clamped;
    if (this.worker && this.status === 'ready') {
      this.worker.postMessage({ type: 'command', command: `setoption name Hash value ${clamped}` });
    }
  }

  public clearHash(): void {
    if (this.worker && this.status === 'ready') {
      this.worker.postMessage({ type: 'command', command: 'setoption name Clear Hash' });
    }
  }

  public newGame(): void {
    this.activeSearchId++;
    this.lastCompletedBestMove = null;
    if (this.worker && this.status === 'ready') {
      this.worker.postMessage({ type: 'command', command: 'ucinewgame' });
    }
  }

  public dispose(): void {
    if (this.worker) {
      this.worker.terminate();
      this.worker = null;
    }
    this.readyPromise = null;
    this.setStatus('idle');
  }
}
