import React from 'react';

interface EvalGraphProps {
  values: Array<number | null>; // White-perspective centipawns, clamped
  activeIndex: number;
  onSelect?: (index: number) => void;
}

export const EvalGraph: React.FC<EvalGraphProps> = ({ values, activeIndex, onSelect }) => {
  const width = 400;
  const height = 96;
  const mid = height / 2;

  const valid = values
    .map((v, i) => ({ v, i }))
    .filter((pt): pt is { v: number; i: number } => pt.v !== null);

  if (valid.length === 0) {
    return (
      <div className="flex h-24 items-center justify-center rounded-lg border border-line bg-obsidian text-xs text-zinc-500">
        Evaluation history appears as positions are analyzed.
      </div>
    );
  }

  const maxIdx = Math.max(1, values.length - 1);
  const clampCp = (cp: number) => Math.max(-600, Math.min(600, cp));
  const xOf = (i: number) => (i / maxIdx) * width;
  const yOf = (cp: number) => mid - (clampCp(cp) / 600) * (mid - 8);

  const linePath = valid
    .map((pt, idx) => `${idx === 0 ? 'M' : 'L'} ${xOf(pt.i).toFixed(1)} ${yOf(pt.v).toFixed(1)}`)
    .join(' ');

  const areaPath = `${linePath} L ${xOf(valid[valid.length - 1].i).toFixed(1)} ${mid} L ${xOf(valid[0].i).toFixed(1)} ${mid} Z`;

  return (
    <div className="rounded-lg border border-line bg-obsidian p-2">
      <svg viewBox={`0 0 ${width} ${height}`} className="h-24 w-full overflow-visible">
        <line x1={0} y1={mid} x2={width} y2={mid} stroke="#232a38" strokeWidth={1} strokeDasharray="3 3" />
        <path d={areaPath} fill="rgba(59,130,246,0.16)" />
        <path d={linePath} fill="none" stroke="#60a5fa" strokeWidth={2} />
        {valid.map((pt) => (
          <circle
            key={pt.i}
            cx={xOf(pt.i)}
            cy={yOf(pt.v)}
            r={pt.i === activeIndex ? 4 : 2.5}
            fill={pt.i === activeIndex ? '#ffffff' : '#3b82f6'}
            className="cursor-pointer"
            onClick={() => onSelect?.(pt.i)}
          />
        ))}
      </svg>
    </div>
  );
};
