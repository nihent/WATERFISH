import { EngineStatus, ParsedBestMove, ParsedInfo, SearchRequest } from './engine-types';
import { parseBestMoveLine, parseInfoLine } from './uci-parser';

export interface WaterfishClientCallbacks {
  onStatus?: (status: EngineStatus) => void;
  onInfo?: (info: ParsedInfo) => void;
  onBestMove?: (bm: ParsedBestMove) => void;
  onNnueStatus?: (loaded: boolean) => void;
  onLog?: (line: string) => void;
  onError?: (err: string) => void;
}

export class WaterfishClient {
  private worker: Worker | null = null;
  private status: EngineStatus = 'idle';
  private callbacks: WaterfishClientCallbacks;
  private readyPromise: Promise<void> | null = null;
  private nnueLoaded = false;

  constructor(callbacks: WaterfishClientCallbacks = {}) {
    this.callbacks = callbacks;
  }

  public getStatus(): EngineStatus {
    return this.status;
  }

  public isNnueLoaded(): boolean {
    return this.nnueLoaded;
  }

  private setStatus(s: EngineStatus) {
    this.status = s;
    this.callbacks.onStatus?.(s);
  }

  private baseUrl(): string {
    const u = new URL('.', window.location.href);
    return u.href;
  }

  public init(loadNnue = true): Promise<void> {
    if (this.worker && this.readyPromise) return this.readyPromise;
    this.setStatus('loading');
    const workerUrl = this.baseUrl() + 'waterfish-worker.js';
    const worker = new Worker(workerUrl);
    this.worker = worker;

    this.readyPromise = new Promise<void>((resolve, reject) => {
      worker.onmessage = (event) => {
        const msg = event.data || {};
        if (msg.type === 'ready') {
          this.setStatus('ready');
          resolve();
        } else if (msg.type === 'nnue') {
          this.nnueLoaded = Boolean(msg.loaded);
          this.callbacks.onNnueStatus?.(this.nnueLoaded);
        } else if (msg.type === 'line') {
          const line = String(msg.line || '');
          this.callbacks.onLog?.(line);
          const info = parseInfoLine(line);
          if (info) this.callbacks.onInfo?.(info);
          const bm = parseBestMoveLine(line);
          if (bm) {
            this.setStatus('ready');
            this.callbacks.onBestMove?.(bm);
          }
        } else if (msg.type === 'error') {
          const err = String(msg.error || 'Unknown worker error');
          this.setStatus('error');
          this.callbacks.onError?.(err);
          reject(new Error(err));
        }
      };

      worker.onerror = (err) => {
        const message = err.message || 'Worker failed to load';
        this.setStatus('error');
        this.callbacks.onError?.(message);
        reject(new Error(message));
      };

      worker.postMessage({ type: 'init', baseUrl: this.baseUrl(), loadNnue });
    });

    return this.readyPromise;
  }

  public async search(req: SearchRequest): Promise<void> {
    await this.init(true);
    if (!this.worker) return;
    this.setStatus('searching');
    this.worker.postMessage({
      type: 'search',
      fen: req.fen,
      moves: req.moves,
      goCommand: req.goCommand,
      multipv: req.multipv ?? 1,
      useNnue: req.useNnue ?? false,
    });
  }

  public async stop(): Promise<void> {
    if (this.status !== 'searching') return;
    // Cleanly cancel single-threaded WASM by recreating the tiny 242KB worker.
    this.dispose();
    await this.init(true);
  }

  public newGame(): void {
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
