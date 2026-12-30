import React from 'react';
import { ArrowRight, Cpu, Download, Layers, Microscope, Play, ShieldCheck, Terminal } from 'lucide-react';

interface HomeProps {
  onNavigate: (page: 'home' | 'play' | 'analysis' | 'download' | 'docs') => void;
}

export const Home: React.FC<HomeProps> = ({ onNavigate }) => {
  return (
    <div className="mx-auto max-w-6xl space-y-20 px-4 py-14 sm:px-6">
      {/* Hero */}
      <section className="grid items-center gap-10 lg:grid-cols-12">
        <div className="space-y-6 lg:col-span-7">
          <div className="inline-flex items-center gap-2 rounded-full border border-line bg-graphite px-3 py-1 font-mono text-xs text-accentbright">
            <span>WATERFISH v0.2.0</span>
            <span className="text-zinc-600">•</span>
            <span className="text-zinc-400">C++20 · UCI · WFNN v1</span>
          </div>

          <h1 className="text-4xl font-semibold tracking-tight text-white sm:text-5xl lg:text-[3.4rem] lg:leading-[1.08]">
            An independent chess engine built for real UCI strength research.
          </h1>

          <p className="max-w-2xl text-base leading-relaxed text-zinc-400 sm:text-lg">
            WATERFISH is a standalone native C++20 chess engine designed to plug directly into
            UCI-compatible GUIs like Cute Chess, Arena, BanksiaGUI, and En Croissant — with a
            companion WebAssembly build running inside this browser.
          </p>

          <div className="flex flex-wrap gap-3 pt-2">
            <button onClick={() => onNavigate('play')} className="btn-primary px-5 py-2.5">
              <Play className="h-4 w-4" /> Play WATERFISH
            </button>
            <button onClick={() => onNavigate('analysis')} className="btn-secondary px-5 py-2.5">
              <Microscope className="h-4 w-4" /> Open Analysis
            </button>
            <button onClick={() => onNavigate('download')} className="btn-secondary px-5 py-2.5">
              <Download className="h-4 w-4" /> Downloads
            </button>
          </div>
        </div>

        {/* Technical Snapshot Card */}
        <div className="panel space-y-4 p-6 lg:col-span-5">
          <div className="flex items-center justify-between border-b border-line pb-3">
            <span className="font-mono text-xs uppercase tracking-wider text-zinc-400">
              Verified Engine Profile
            </span>
            <span className="font-mono text-xs text-emerald-400">Perft 6/6 Pass</span>
          </div>
          <dl className="grid grid-cols-2 gap-4 text-sm">
            <div>
              <dt className="text-xs text-zinc-500">Core Language</dt>
              <dd className="mt-0.5 font-mono font-medium text-zinc-100">C++20 / CMake</dd>
            </div>
            <div>
              <dt className="text-xs text-zinc-500">Protocol</dt>
              <dd className="mt-0.5 font-mono font-medium text-zinc-100">Full UCI</dd>
            </div>
            <div>
              <dt className="text-xs text-zinc-500">NNUE Format</dt>
              <dd className="mt-0.5 font-mono font-medium text-zinc-100">WFNN v1 (768→256×2→1)</dd>
            </div>
            <div>
              <dt className="text-xs text-zinc-500">Browser Core</dt>
              <dd className="mt-0.5 font-mono font-medium text-zinc-100">WASM (242 KB)</dd>
            </div>
            <div>
              <dt className="text-xs text-zinc-500">Native Bench (AVX2 d9)</dt>
              <dd className="mt-0.5 font-mono font-medium text-accentbright">2.53M NPS</dd>
            </div>
            <div>
              <dt className="text-xs text-zinc-500">Parallel Search</dt>
              <dd className="mt-0.5 font-mono font-medium text-zinc-100">Lazy SMP (1–64T)</dd>
            </div>
          </dl>
          <div className="rounded-lg border border-line bg-obsidian px-3 py-2 font-mono text-[11px] text-zinc-400">
            Zero Stockfish code or weights. Strength claims require controlled SPRT / tournament logs.
          </div>
        </div>
      </section>

      {/* Capabilities */}
      <section className="grid gap-5 md:grid-cols-2 lg:grid-cols-4">
        <div className="panel space-y-2.5 p-5">
          <Terminal className="h-5 w-5 text-accentbright" />
          <h2 className="font-medium text-white">Standalone UCI Binary</h2>
          <p className="text-sm leading-relaxed text-zinc-400">
            Download native executables for Windows and Linux (generic &amp; AVX2), or build on
            macOS and ARM64. No custom desktop app required.
          </p>
        </div>
        <div className="panel space-y-2.5 p-5">
          <Cpu className="h-5 w-5 text-accentbright" />
          <h2 className="font-medium text-white">Modern Alpha-Beta Search</h2>
          <p className="text-sm leading-relaxed text-zinc-400">
            PVS, aspiration windows, lockless TT, quiescence, SEE, NMP, RFP, FP, LMR, check &amp;
            singular extensions, MultiPV, and Lazy SMP.
          </p>
        </div>
        <div className="panel space-y-2.5 p-5">
          <Layers className="h-5 w-5 text-accentbright" />
          <h2 className="font-medium text-white">Independent WFNN v1 NNUE</h2>
          <p className="text-sm leading-relaxed text-zinc-400">
            Incremental dual-perspective SCReLU feature transformer with AVX2/SSE4.1/scalar paths
            and FNV-1a checksum validation.
          </p>
        </div>
        <div className="panel space-y-2.5 p-5">
          <ShieldCheck className="h-5 w-5 text-accentbright" />
          <h2 className="font-medium text-white">Honest Verification</h2>
          <p className="text-sm leading-relaxed text-zinc-400">
            25 GoogleTest unit &amp; perft suites, 9 UCI integration tests, reproducible benchmarks,
            and color-balanced SPRT tournament scripts.
          </p>
        </div>
      </section>

      {/* Docs CTA */}
      <section className="panel flex flex-col items-start justify-between gap-4 p-6 sm:flex-row sm:items-center">
        <div>
          <h2 className="text-lg font-medium text-white">Ready to add WATERFISH to your GUI?</h2>
          <p className="mt-1 text-sm text-zinc-400">
            Follow our platform-specific UCI installation guide for Cute Chess, Arena, BanksiaGUI, and En Croissant.
          </p>
        </div>
        <button onClick={() => onNavigate('docs')} className="btn-secondary shrink-0">
          Installation Guide <ArrowRight className="h-4 w-4" />
        </button>
      </section>
    </div>
  );
};
