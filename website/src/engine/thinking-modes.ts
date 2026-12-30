export type ThinkingModeId = 'low' | 'medium' | 'hard' | 'hardest' | 'max';

export type TimeLimitMode = 'unlimited' | 'ms' | 'sec';

export interface ThinkingSettings {
  mode: ThinkingModeId;
  maxDepth: number; // 1..24
  timeMode: TimeLimitMode;
  timeValue: number; // ms if timeMode === 'ms', sec if timeMode === 'sec'
  nodeLimit: number; // 0 = unlimited
  hashMb: number; // 8..128 for safe browser usage
  threads: number; // 1 for single-threaded WASM
  infinite: boolean; // true = go infinite (overrides depth/time/nodes until Stop)
  multipv: number; // 1..8
  useNnue: boolean;
}

export interface ThinkingModePreset {
  id: ThinkingModeId;
  label: string;
  shortLabel: string;
  description: string;
  defaults: Partial<ThinkingSettings>;
  /** Fixed search profile description shown in UI */
  badge: string;
}

export const MIN_DEPTH = 1;
export const MAX_DEPTH = 24;
export const DEFAULT_MAX_DEPTH = 24;

export const HASH_OPTIONS_MB = [8, 16, 32, 64, 128] as const;

export const THINKING_MODES: ThinkingModePreset[] = [
  {
    id: 'low',
    label: 'LOW',
    shortLabel: 'LOW',
    badge: 'Depth 6 · 0.4s',
    description: 'Fast move generation with a compact search budget. Ideal for quick casual games.',
    defaults: {
      mode: 'low',
      maxDepth: 6,
      timeMode: 'ms',
      timeValue: 400,
      nodeLimit: 0,
      infinite: false,
    },
  },
  {
    id: 'medium',
    label: 'MEDIUM',
    shortLabel: 'MEDIUM',
    badge: 'Depth 10 · 1.5s',
    description: 'Balanced thinking time and depth for solid everyday tactical reliability.',
    defaults: {
      mode: 'medium',
      maxDepth: 10,
      timeMode: 'ms',
      timeValue: 1500,
      nodeLimit: 0,
      infinite: false,
    },
  },
  {
    id: 'hard',
    label: 'HARD',
    shortLabel: 'HARD',
    badge: 'Depth 14 · 4s',
    description: 'Deeper search with stronger tactical verification and positional planning.',
    defaults: {
      mode: 'hard',
      maxDepth: 14,
      timeMode: 'sec',
      timeValue: 4,
      nodeLimit: 0,
      infinite: false,
    },
  },
  {
    id: 'hardest',
    label: 'HARDEST',
    shortLabel: 'HARDEST',
    badge: 'Depth 18 · 10s',
    description: 'High search budget for deep calculation and challenging competitive play.',
    defaults: {
      mode: 'hardest',
      maxDepth: 18,
      timeMode: 'sec',
      timeValue: 10,
      nodeLimit: 0,
      infinite: false,
    },
  },
  {
    id: 'max',
    label: 'MAXIMUM POWER',
    shortLabel: 'MAX POWER',
    badge: 'Depth 24 · Unlimited',
    description:
      'Strongest available mode. Removes artificial time limits and searches iteratively up to the configured depth (default 24) using full browser engine resources.',
    defaults: {
      mode: 'max',
      maxDepth: 24,
      timeMode: 'unlimited',
      timeValue: 0,
      nodeLimit: 0,
      infinite: false,
    },
  },
];

export const DEFAULT_PLAY_SETTINGS: ThinkingSettings = {
  mode: 'max',
  maxDepth: 24,
  timeMode: 'unlimited',
  timeValue: 0,
  nodeLimit: 0,
  hashMb: 32,
  threads: 1,
  infinite: false,
  multipv: 1,
  useNnue: false,
};

export const DEFAULT_ANALYSIS_SETTINGS: ThinkingSettings = {
  mode: 'max',
  maxDepth: 24,
  timeMode: 'unlimited',
  timeValue: 0,
  nodeLimit: 0,
  hashMb: 64,
  threads: 1,
  infinite: false,
  multipv: 3,
  useNnue: false,
};

export function getModePreset(id: ThinkingModeId): ThinkingModePreset {
  return THINKING_MODES.find((m) => m.id === id) ?? THINKING_MODES[THINKING_MODES.length - 1];
}

export function applyModePreset(
  current: ThinkingSettings,
  modeId: ThinkingModeId
): ThinkingSettings {
  const preset = getModePreset(modeId);
  return {
    ...current,
    ...preset.defaults,
    mode: modeId,
  };
}

/**
 * Generates an exact, unambiguous UCI `go` command from the active settings.
 * Rules:
 *  - If infinite mode is on -> `go infinite`
 *  - Else if explicit node limit > 0 -> `go nodes N` (optionally combine? UCI supports both,
 *    keep primary limit clean so depth/time/nodes are never confused).
 *  - Else if fixed thinking time is configured -> `go movetime MS`
 *  - Else -> `go depth D` (D clamped 1..24)
 */
export function buildGoCommand(settings: ThinkingSettings): string {
  if (settings.infinite) {
    return 'go infinite';
  }
  if (settings.nodeLimit > 0) {
    const nodes = Math.max(100, Math.floor(settings.nodeLimit));
    return `go nodes ${nodes}`;
  }
  if (settings.timeMode === 'ms' && settings.timeValue > 0) {
    const ms = Math.max(50, Math.floor(settings.timeValue));
    return `go movetime ${ms}`;
  }
  if (settings.timeMode === 'sec' && settings.timeValue > 0) {
    const ms = Math.max(50, Math.floor(settings.timeValue * 1000));
    return `go movetime ${ms}`;
  }
  const depth = Math.max(MIN_DEPTH, Math.min(MAX_DEPTH, Math.floor(settings.maxDepth)));
  return `go depth ${depth}`;
}

export function describeActiveLimit(settings: ThinkingSettings): string {
  if (settings.infinite) return 'Infinite (until Stop)';
  if (settings.nodeLimit > 0) return `${settings.nodeLimit.toLocaleString()} nodes`;
  if (settings.timeMode === 'ms' && settings.timeValue > 0) return `${Math.floor(settings.timeValue)} ms/move`;
  if (settings.timeMode === 'sec' && settings.timeValue > 0) return `${settings.timeValue} s/move`;
  return `Depth ${settings.maxDepth} (Unlimited time)`;
}

export function loadSavedSettings(key: string, fallback: ThinkingSettings): ThinkingSettings {
  try {
    const raw = window.localStorage.getItem(key);
    if (!raw) return fallback;
    const parsed = JSON.parse(raw) as Partial<ThinkingSettings>;
    const validModes: ThinkingModeId[] = ['low', 'medium', 'hard', 'hardest', 'max'];
    const mode: ThinkingModeId = validModes.includes(parsed.mode as ThinkingModeId)
      ? (parsed.mode as ThinkingModeId)
      : fallback.mode;
    const maxDepth =
      typeof parsed.maxDepth === 'number' && Number.isFinite(parsed.maxDepth)
        ? Math.max(MIN_DEPTH, Math.min(MAX_DEPTH, Math.floor(parsed.maxDepth)))
        : fallback.maxDepth;
    const timeMode: TimeLimitMode =
      parsed.timeMode === 'ms' || parsed.timeMode === 'sec' || parsed.timeMode === 'unlimited'
        ? parsed.timeMode
        : fallback.timeMode;
    const timeValue =
      typeof parsed.timeValue === 'number' && Number.isFinite(parsed.timeValue) && parsed.timeValue >= 0
        ? parsed.timeValue
        : fallback.timeValue;
    const nodeLimit =
      typeof parsed.nodeLimit === 'number' && Number.isFinite(parsed.nodeLimit) && parsed.nodeLimit >= 0
        ? Math.floor(parsed.nodeLimit)
        : fallback.nodeLimit;
    const hashMb =
      typeof parsed.hashMb === 'number' && Number.isFinite(parsed.hashMb)
        ? Math.max(8, Math.min(128, Math.floor(parsed.hashMb)))
        : fallback.hashMb;
    const multipv =
      typeof parsed.multipv === 'number' && Number.isFinite(parsed.multipv)
        ? Math.max(1, Math.min(8, Math.floor(parsed.multipv)))
        : fallback.multipv;
    return {
      mode,
      maxDepth,
      timeMode,
      timeValue,
      nodeLimit,
      hashMb,
      threads: 1, // Single-threaded WASM honestly enforced unless pthreads build is loaded
      infinite: Boolean(parsed.infinite),
      multipv,
      useNnue: Boolean(parsed.useNnue),
    };
  } catch {
    return fallback;
  }
}

export function saveSettings(key: string, settings: ThinkingSettings): void {
  try {
    window.localStorage.setItem(key, JSON.stringify(settings));
  } catch {
    // Ignore storage quota or private mode failures
  }
}
