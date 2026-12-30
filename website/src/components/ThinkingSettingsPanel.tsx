import React, { useState } from 'react';
import {
  Activity,
  ChevronDown,
  ChevronUp,
  Cpu,
  Gauge,
  HardDrive,
  Infinity as InfinityIcon,
  Settings2,
  Square,
  Trash2,
  Zap,
} from 'lucide-react';
import { EngineCapabilities, EngineScore, EngineStatus } from '../engine/engine-types';
import {
  HASH_OPTIONS_MB,
  MAX_DEPTH,
  MIN_DEPTH,
  THINKING_MODES,
  ThinkingModeId,
  ThinkingSettings,
  TimeLimitMode,
  applyModePreset,
  describeActiveLimit,
  getModePreset,
} from '../engine/thinking-modes';
import { formatElapsedMs, formatNodes, formatScore } from '../engine/uci-parser';

export interface LiveSearchStats {
  depth: number;
  seldepth: number;
  nodes: number;
  nps: number;
  elapsedMs: number;
  score: EngineScore | null;
  bestMove: string;
  pvSan: string;
  hashfull: number;
  currmove?: string;
}

interface ThinkingSettingsPanelProps {
  settings: ThinkingSettings;
  onChange: (next: ThinkingSettings) => void;
  status: EngineStatus;
  capabilities: EngineCapabilities;
  nnueAvailable: boolean;
  stats: LiveSearchStats;
  onStop?: () => void;
  onClearHash?: () => void;
  stopLabel?: string;
  showMultiPv?: boolean;
  allowInfiniteToggle?: boolean;
}

export const ThinkingSettingsPanel: React.FC<ThinkingSettingsPanelProps> = ({
  settings,
  onChange,
  status,
  capabilities,
  nnueAvailable,
  stats,
  onStop,
  onClearHash,
  stopLabel = 'Stop Analysis',
  showMultiPv = false,
  allowInfiniteToggle = true,
}) => {
  const [advancedOpen, setAdvancedOpen] = useState(false);
  const [clearMsg, setClearMsg] = useState<string | null>(null);
  const activePreset = getModePreset(settings.mode);
  const isSearching = status === 'searching';

  const handleModeSelect = (id: ThinkingModeId) => {
    onChange(applyModePreset(settings, id));
  };

  const handleClearHash = () => {
    onClearHash?.();
    setClearMsg('Hash cleared');
    window.setTimeout(() => setClearMsg(null), 1600);
  };

  const statusText =
    status === 'loading'
      ? 'Loading WASM...'
      : status === 'searching'
        ? 'Thinking...'
        : status === 'error'
          ? 'Error'
          : 'Ready';

  return (
    <div className="space-y-3">
      {/* Mode selector card */}
      <div className="panel space-y-3 p-4">
        <div className="flex flex-wrap items-center justify-between gap-2">
          <div className="flex items-center gap-2">
            <Zap className="h-4 w-4 text-accentbright" />
            <span className="text-xs font-medium uppercase tracking-wider text-zinc-300">
              Thinking Mode
            </span>
          </div>
          <span
            className={`rounded-md border px-2 py-0.5 font-mono text-[11px] font-semibold ${
              settings.mode === 'max'
                ? 'border-accent/60 bg-accent/15 text-accentbright'
                : 'border-line bg-obsidian text-zinc-300'
            }`}
          >
            {activePreset.label}
          </span>
        </div>

        <div className="grid grid-cols-2 gap-1.5 sm:grid-cols-5">
          {THINKING_MODES.map((m) => {
            const active = settings.mode === m.id;
            return (
              <button
                key={m.id}
                type="button"
                onClick={() => handleModeSelect(m.id)}
                className={`rounded-lg border px-2 py-2 text-center transition focus:outline-none focus:ring-1 focus:ring-accentbright ${
                  active
                    ? m.id === 'max'
                      ? 'border-accent bg-accent/20 text-white shadow-sm'
                      : 'border-accent/80 bg-slatecard text-white'
                    : 'border-line bg-obsidian text-zinc-400 hover:border-zinc-600 hover:text-zinc-200'
                }`}
                title={m.description}
              >
                <div className="font-mono text-[10px] font-semibold leading-tight tracking-wide">
                  {m.shortLabel}
                </div>
              </button>
            );
          })}
        </div>

        <p className="text-[11px] leading-relaxed text-zinc-400">{activePreset.description}</p>

        {/* Active effective summary */}
        <div className="grid grid-cols-2 gap-x-3 gap-y-1.5 rounded-lg border border-line bg-obsidian px-3 py-2 font-mono text-[11px] sm:grid-cols-4">
          <div>
            <span className="text-zinc-500">Depth: </span>
            <span className="text-zinc-100">{settings.infinite ? '∞' : settings.maxDepth}</span>
          </div>
          <div>
            <span className="text-zinc-500">Limit: </span>
            <span className="text-zinc-100">
              {settings.infinite
                ? 'Unlimited'
                : settings.nodeLimit > 0
                  ? formatNodes(settings.nodeLimit)
                  : settings.timeMode === 'unlimited'
                    ? 'Unlimited'
                    : settings.timeMode === 'ms'
                      ? `${settings.timeValue}ms`
                      : `${settings.timeValue}s`}
            </span>
          </div>
          <div>
            <span className="text-zinc-500">Hash: </span>
            <span className="text-zinc-100">{settings.hashMb} MB</span>
          </div>
          <div>
            <span className="text-zinc-500">Threads: </span>
            <span className="text-zinc-100">1</span>
          </div>
        </div>

        {/* Action controls: Stop / Infinite / Toggle Advanced */}
        <div className="flex flex-wrap items-center gap-2">
          {isSearching && onStop && (
            <button
              type="button"
              onClick={onStop}
              className="btn-secondary flex-1 border-rose-500/40 bg-rose-950/30 py-1.5 text-xs text-rose-200 hover:bg-rose-900/40"
            >
              <Square className="h-3.5 w-3.5 fill-current" /> {stopLabel}
            </button>
          )}
          <button
            type="button"
            onClick={() => setAdvancedOpen((o) => !o)}
            className="btn-secondary flex-1 py-1.5 text-xs"
            aria-expanded={advancedOpen}
          >
            <Settings2 className="h-3.5 w-3.5" />
            Advanced Settings
            {advancedOpen ? (
              <ChevronUp className="h-3.5 w-3.5" />
            ) : (
              <ChevronDown className="h-3.5 w-3.5" />
            )}
          </button>
        </div>

        {/* Collapsible Advanced Settings */}
        {advancedOpen && (
          <div className="space-y-3 border-t border-line pt-3 text-xs">
            {/* Search Depth 1..24 */}
            <div className="space-y-1">
              <div className="flex items-center justify-between">
                <label className="text-zinc-300">Maximum Search Depth</label>
                <span className="font-mono font-semibold text-accentbright">
                  {settings.infinite ? 'Unlimited (∞)' : `${settings.maxDepth} plies`}
                </span>
              </div>
              <input
                type="range"
                min={MIN_DEPTH}
                max={MAX_DEPTH}
                step={1}
                disabled={settings.infinite}
                value={settings.maxDepth}
                onChange={(e) =>
                  onChange({
                    ...settings,
                    maxDepth: Number(e.target.value),
                    timeMode: 'unlimited',
                    timeValue: 0,
                    nodeLimit: 0,
                  })
                }
                className="w-full accent-blue-500 disabled:opacity-40"
              />
              <div className="flex justify-between font-mono text-[10px] text-zinc-500">
                <span>1</span>
                <span>6</span>
                <span>12</span>
                <span>18</span>
                <span>24</span>
              </div>
            </div>

            {/* Thinking Time */}
            <div className="space-y-1.5">
              <label className="text-zinc-300">Thinking Time Limit</label>
              <div className="grid grid-cols-3 gap-2">
                <select
                  value={settings.timeMode}
                  disabled={settings.infinite}
                  onChange={(e) => {
                    const tm = e.target.value as TimeLimitMode;
                    const defaultVal = tm === 'ms' ? 2000 : tm === 'sec' ? 5 : 0;
                    onChange({
                      ...settings,
                      timeMode: tm,
                      timeValue: tm === 'unlimited' ? 0 : settings.timeValue || defaultVal,
                      nodeLimit: tm === 'unlimited' ? settings.nodeLimit : 0,
                    });
                  }}
                  className="rounded-lg border border-line bg-obsidian px-2.5 py-1.5 font-mono text-xs text-zinc-100 focus:border-accent focus:outline-none disabled:opacity-40"
                >
                  <option value="unlimited">Unlimited</option>
                  <option value="sec">Seconds</option>
                  <option value="ms">Milliseconds</option>
                </select>
                <input
                  type="number"
                  min={settings.timeMode === 'ms' ? 50 : 1}
                  max={settings.timeMode === 'ms' ? 600000 : 600}
                  step={settings.timeMode === 'ms' ? 100 : 1}
                  disabled={settings.infinite || settings.timeMode === 'unlimited'}
                  value={settings.timeMode === 'unlimited' ? '' : settings.timeValue}
                  placeholder={settings.timeMode === 'unlimited' ? 'No limit' : 'Value'}
                  onChange={(e) =>
                    onChange({
                      ...settings,
                      timeValue: Math.max(0, Number(e.target.value) || 0),
                    })
                  }
                  className="col-span-2 rounded-lg border border-line bg-obsidian px-2.5 py-1.5 font-mono text-xs text-zinc-100 focus:border-accent focus:outline-none disabled:opacity-40"
                />
              </div>
              <p className="text-[10px] text-zinc-500">
                Active UCI limit: <span className="font-mono text-zinc-300">{describeActiveLimit(settings)}</span>
              </p>
            </div>

            {/* Node Limit */}
            <div className="space-y-1">
              <div className="flex items-center justify-between">
                <label className="text-zinc-300">Node Limit (0 = Unlimited)</label>
                <span className="font-mono text-[11px] text-zinc-400">
                  {settings.nodeLimit > 0 ? formatNodes(settings.nodeLimit) : 'Unlimited'}
                </span>
              </div>
              <input
                type="number"
                min={0}
                step={10000}
                disabled={settings.infinite}
                value={settings.nodeLimit}
                onChange={(e) =>
                  onChange({
                    ...settings,
                    nodeLimit: Math.max(0, Math.floor(Number(e.target.value) || 0)),
                    ...(Number(e.target.value) > 0 ? { timeMode: 'unlimited' as TimeLimitMode, timeValue: 0 } : {}),
                  })
                }
                className="w-full rounded-lg border border-line bg-obsidian px-2.5 py-1.5 font-mono text-xs text-zinc-100 focus:border-accent focus:outline-none disabled:opacity-40"
              />
            </div>

            {/* Hash, Threads, MultiPV */}
            <div className="grid grid-cols-2 gap-2">
              <div className="space-y-1">
                <label className="flex items-center gap-1 text-zinc-300">
                  <HardDrive className="h-3 w-3 text-zinc-400" /> Hash Memory
                </label>
                <select
                  value={settings.hashMb}
                  onChange={(e) => onChange({ ...settings, hashMb: Number(e.target.value) })}
                  className="w-full rounded-lg border border-line bg-obsidian px-2.5 py-1.5 font-mono text-xs text-zinc-100 focus:border-accent focus:outline-none"
                >
                  {HASH_OPTIONS_MB.map((mb) => (
                    <option key={mb} value={mb}>
                      {mb} MiB
                    </option>
                  ))}
                </select>
              </div>
              <div className="space-y-1">
                <label className="flex items-center gap-1 text-zinc-300">
                  <Cpu className="h-3 w-3 text-zinc-400" /> CPU Threads
                </label>
                <div
                  className="rounded-lg border border-line bg-obsidian px-2.5 py-1.5 font-mono text-[11px] text-zinc-300"
                  title={`Browser reports ${capabilities.hardwareConcurrency} logical CPU(s). crossOriginIsolated=${capabilities.crossOriginIsolated}. Single-threaded WASM build executes 1 thread honestly.`}
                >
                  1 / 1 <span className="text-zinc-500">(WASM)</span>
                </div>
              </div>
            </div>
            <p className="text-[10px] leading-relaxed text-zinc-500">
              Single-threaded WASM backend active ({capabilities.simdBackend}). Your browser exposes{' '}
              {capabilities.hardwareConcurrency} CPU thread(s); native desktop binaries support 1–64 Lazy SMP threads.
            </p>

            {showMultiPv && (
              <div className="flex items-center justify-between">
                <label className="text-zinc-300">MultiPV Lines</label>
                <select
                  value={settings.multipv}
                  onChange={(e) => onChange({ ...settings, multipv: Number(e.target.value) })}
                  className="rounded-lg border border-line bg-obsidian px-2.5 py-1 font-mono text-xs text-zinc-100"
                >
                  {[1, 2, 3, 4, 5, 6].map((n) => (
                    <option key={n} value={n}>
                      {n}
                    </option>
                  ))}
                </select>
              </div>
            )}

            {/* Infinite & NNUE toggles */}
            <div className="space-y-2">
              {allowInfiniteToggle && (
                <label className="flex items-center justify-between rounded-lg border border-line bg-obsidian px-3 py-2">
                  <span className="flex items-center gap-1.5 text-zinc-300">
                    <InfinityIcon className="h-3.5 w-3.5 text-accentbright" /> Infinite Analysis
                  </span>
                  <input
                    type="checkbox"
                    checked={settings.infinite}
                    onChange={(e) => onChange({ ...settings, infinite: e.target.checked })}
                    className="h-4 w-4 accent-blue-500"
                  />
                </label>
              )}

              <label className="flex items-center justify-between rounded-lg border border-line bg-obsidian px-3 py-2">
                <span className="text-zinc-300">
                  Use WFNN v1 NNUE {nnueAvailable ? '' : '(loading...)'}
                </span>
                <input
                  type="checkbox"
                  checked={settings.useNnue}
                  disabled={!nnueAvailable}
                  onChange={(e) => onChange({ ...settings, useNnue: e.target.checked })}
                  className="h-4 w-4 accent-blue-500"
                />
              </label>
            </div>

            {/* Clear Hash */}
            <div className="flex items-center gap-2">
              <button
                type="button"
                onClick={handleClearHash}
                disabled={isSearching || status !== 'ready'}
                className="btn-secondary flex-1 py-1.5 text-xs disabled:opacity-50"
              >
                <Trash2 className="h-3.5 w-3.5" /> {clearMsg ?? 'Clear Hash'}
              </button>
              {onStop && (
                <button
                  type="button"
                  onClick={onStop}
                  disabled={!isSearching}
                  className="btn-secondary flex-1 py-1.5 text-xs disabled:opacity-50"
                >
                  <Square className="h-3 w-3 fill-current" /> Stop
                </button>
              )}
            </div>
          </div>
        )}
      </div>

      {/* Live Search Statistics Card */}
      <div className="panel space-y-2.5 p-4">
        <div className="flex items-center justify-between border-b border-line pb-2">
          <div className="flex items-center gap-2">
            <Activity
              className={`h-3.5 w-3.5 ${
                isSearching ? 'animate-pulse text-accentbright' : 'text-emerald-400'
              }`}
            />
            <span className="text-xs font-medium uppercase tracking-wider text-zinc-400">
              Search Statistics
            </span>
          </div>
          <span
            className={`font-mono text-[11px] font-medium ${
              isSearching ? 'text-accentbright' : status === 'error' ? 'text-rose-400' : 'text-zinc-400'
            }`}
          >
            {statusText}
          </span>
        </div>

        <div className="grid grid-cols-3 gap-2.5 font-mono text-xs sm:grid-cols-4">
          <div>
            <div className="text-[10px] text-zinc-500">Depth / Sel</div>
            <div className="mt-0.5 font-semibold text-white">
              {stats.depth > 0 ? `${stats.depth}/${stats.seldepth}` : '—'}
            </div>
          </div>
          <div>
            <div className="text-[10px] text-zinc-500">Eval</div>
            <div className="mt-0.5 font-semibold text-white">
              {stats.score ? formatScore(stats.score) : '—'}
            </div>
          </div>
          <div>
            <div className="text-[10px] text-zinc-500">Nodes</div>
            <div className="mt-0.5 font-semibold text-white">
              {stats.nodes > 0 ? formatNodes(stats.nodes) : '—'}
            </div>
          </div>
          <div>
            <div className="text-[10px] text-zinc-500">NPS</div>
            <div className="mt-0.5 font-semibold text-accentbright">
              {stats.nps > 0 ? formatNodes(stats.nps) : '—'}
            </div>
          </div>
          <div>
            <div className="text-[10px] text-zinc-500">Elapsed</div>
            <div className="mt-0.5 font-semibold text-zinc-200">
              {stats.elapsedMs > 0 || isSearching ? formatElapsedMs(stats.elapsedMs) : '—'}
            </div>
          </div>
          <div>
            <div className="text-[10px] text-zinc-500">Best Move</div>
            <div className="mt-0.5 font-semibold text-emerald-400">
              {stats.bestMove || '—'}
            </div>
          </div>
          <div>
            <div className="text-[10px] text-zinc-500">Hash Use</div>
            <div className="mt-0.5 font-semibold text-zinc-200">
              {stats.hashfull > 0 ? `${(stats.hashfull / 10).toFixed(1)}%` : '0.0%'}
            </div>
          </div>
          <div>
            <div className="text-[10px] text-zinc-500">Mode</div>
            <div className="mt-0.5 truncate font-semibold text-accentbright" title={activePreset.label}>
              <Gauge className="mr-0.5 inline h-3 w-3" />
              {activePreset.shortLabel}
            </div>
          </div>
        </div>

        {(stats.pvSan || stats.currmove) && (
          <div className="rounded-lg border border-line bg-obsidian px-2.5 py-1.5 font-mono text-[11px] text-zinc-300">
            {stats.pvSan && (
              <div className="truncate" title={stats.pvSan}>
                <span className="text-zinc-500">PV: </span>
                {stats.pvSan}
              </div>
            )}
            {isSearching && stats.currmove && (
              <div className="mt-0.5 text-[10px] text-zinc-500">
                Searching move: <span className="text-zinc-300">{stats.currmove}</span>
              </div>
            )}
          </div>
        )}
      </div>
    </div>
  );
};
