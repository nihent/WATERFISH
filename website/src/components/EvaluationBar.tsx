import React from 'react';
import { EngineScore } from '../engine/engine-types';
import { formatScore, scoreToWhiteWinPct } from '../engine/uci-parser';

interface EvaluationBarProps {
  score: EngineScore | null; // White perspective
  orientation?: 'w' | 'b';
}

export const EvaluationBar: React.FC<EvaluationBarProps> = ({ score, orientation = 'w' }) => {
  const whitePct = score ? scoreToWhiteWinPct(score) : 50;
  const label = score ? formatScore(score) : '0.00';
  const topIsWhite = orientation === 'b';

  return (
    <div className="flex h-full w-8 flex-col items-center justify-between overflow-hidden rounded-lg border border-line bg-[#11151d] py-1">
      <div className="relative h-full w-4 overflow-hidden rounded-full bg-[#1b2230]">
        <div
          className="absolute left-0 right-0 bg-zinc-100 transition-all duration-300 ease-out"
          style={
            topIsWhite
              ? { top: 0, height: `${whitePct}%` }
              : { bottom: 0, height: `${whitePct}%` }
          }
        />
        <div className="pointer-events-none absolute left-0 right-0 top-1/2 h-px bg-accent/60" />
      </div>
      <span className="mt-1 font-mono text-[9px] font-semibold tracking-tighter text-zinc-300">
        {label}
      </span>
    </div>
  );
};
