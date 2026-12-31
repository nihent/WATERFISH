import React from 'react';
import { BookOpen, Cpu, Layers, Shield, Terminal } from 'lucide-react';

export const Documentation: React.FC = () => {
  return (
    <div className="mx-auto max-w-4xl space-y-10 px-4 py-10 sm:px-6">
      <header className="space-y-2 border-b border-line pb-6">
        <div className="inline-flex items-center gap-2 font-mono text-xs text-accentbright">
          <BookOpen className="h-3.5 w-3.5" /> Documentation &amp; Installation Guide
        </div>
        <h1 className="text-3xl font-semibold tracking-tight text-white">
          Importing WATERFISH into UCI Chess GUIs
        </h1>
        <p className="text-sm text-zinc-400">
          WATERFISH is a standalone UCI executable. It works inside any chess application that
          supports external Universal Chess Interface (UCI) engines.
        </p>
      </header>

      <section className="space-y-4">
        <h2 className="flex items-center gap-2 text-lg font-medium text-white">
          <Terminal className="h-4 w-4 text-accentbright" /> Platform Installation Steps
        </h2>
        <div className="grid gap-4 md:grid-cols-2">
          <div className="panel space-y-2 p-5 text-sm">
            <h3 className="font-medium text-white">Windows (x86-64)</h3>
            <ol className="list-inside list-decimal space-y-1.5 text-zinc-400">
              <li>Download the Windows zip (use <code className="text-zinc-200">generic</code> if unsure about AVX2).</li>
              <li>Extract to a permanent folder, e.g. <code className="text-zinc-200">C:\Engines\WATERFISH\</code>.</li>
              <li>Open Cute Chess, Arena, BanksiaGUI, En Croissant, or Lucas Chess.</li>
              <li>Choose <strong>Add / Install UCI Engine</strong> and select <code className="text-zinc-200">waterfish.exe</code>.</li>
              <li>Optionally set <code className="text-zinc-200">EvalFile</code> to the extracted <code className="text-zinc-200">wfnn-v1-baseline.wfnn</code>.</li>
            </ol>
          </div>
          <div className="panel space-y-2 p-5 text-sm">
            <h3 className="font-medium text-white">Linux (x86-64) &amp; macOS</h3>
            <ol className="list-inside list-decimal space-y-1.5 text-zinc-400">
              <li>Extract the archive: <code className="text-zinc-200">tar -xzf waterfish-*.tar.gz</code>.</li>
              <li>Ensure executable permission: <code className="text-zinc-200">chmod +x waterfish</code>.</li>
              <li>Test in terminal: <code className="text-zinc-200">./waterfish bench 7</code>.</li>
              <li>Add the absolute path to <code className="text-zinc-200">waterfish</code> in your UCI GUI.</li>
              <li>On macOS Intel/Apple Silicon, build natively from source via CMake or GitHub Actions CI.</li>
            </ol>
          </div>
        </div>
      </section>

      <section className="space-y-3">
        <h2 className="flex items-center gap-2 text-lg font-medium text-white">
          <Cpu className="h-4 w-4 text-accentbright" /> UCI Options Reference
        </h2>
        <div className="panel overflow-x-auto">
          <table className="w-full text-left text-sm">
            <thead className="border-b border-line bg-obsidian font-mono text-xs uppercase text-zinc-400">
              <tr>
                <th className="px-4 py-2.5">Option</th>
                <th className="px-4 py-2.5">Type</th>
                <th className="px-4 py-2.5">Default</th>
                <th className="px-4 py-2.5">Range</th>
                <th className="px-4 py-2.5">Description</th>
              </tr>
            </thead>
            <tbody className="divide-y divide-line font-mono text-xs text-zinc-300">
              <tr><td className="px-4 py-2.5 text-white">Hash</td><td className="px-4 py-2.5">spin</td><td className="px-4 py-2.5">64</td><td className="px-4 py-2.5">1–4096</td><td className="px-4 py-2.5 font-sans text-zinc-400">Transposition table memory in MiB</td></tr>
              <tr><td className="px-4 py-2.5 text-white">Threads</td><td className="px-4 py-2.5">spin</td><td className="px-4 py-2.5">1</td><td className="px-4 py-2.5">1–64</td><td className="px-4 py-2.5 font-sans text-zinc-400">Parallel Lazy SMP search threads</td></tr>
              <tr><td className="px-4 py-2.5 text-white">MultiPV</td><td className="px-4 py-2.5">spin</td><td className="px-4 py-2.5">1</td><td className="px-4 py-2.5">1–16</td><td className="px-4 py-2.5 font-sans text-zinc-400">Number of candidate variations</td></tr>
              <tr><td className="px-4 py-2.5 text-white">Move Overhead</td><td className="px-4 py-2.5">spin</td><td className="px-4 py-2.5">30</td><td className="px-4 py-2.5">0–5000</td><td className="px-4 py-2.5 font-sans text-zinc-400">Time safety margin in milliseconds</td></tr>
              <tr><td className="px-4 py-2.5 text-white">Clear Hash</td><td className="px-4 py-2.5">button</td><td className="px-4 py-2.5">—</td><td className="px-4 py-2.5">—</td><td className="px-4 py-2.5 font-sans text-zinc-400">Resets transposition table &amp; heuristics</td></tr>
              <tr><td className="px-4 py-2.5 text-white">Use NNUE</td><td className="px-4 py-2.5">check</td><td className="px-4 py-2.5">false</td><td className="px-4 py-2.5">true/false</td><td className="px-4 py-2.5 font-sans text-zinc-400">Toggle loaded WFNN v1 network</td></tr>
              <tr><td className="px-4 py-2.5 text-white">EvalFile</td><td className="px-4 py-2.5">string</td><td className="px-4 py-2.5">&lt;empty&gt;</td><td className="px-4 py-2.5">path</td><td className="px-4 py-2.5 font-sans text-zinc-400">Path to verified .wfnn binary</td></tr>
              <tr><td className="px-4 py-2.5 text-white">SyzygyPath</td><td className="px-4 py-2.5">string</td><td className="px-4 py-2.5">&lt;empty&gt;</td><td className="px-4 py-2.5">path</td><td className="px-4 py-2.5 font-sans text-zinc-400">Optional Syzygy folder (graceful fallback)</td></tr>
            </tbody>
          </table>
        </div>
      </section>

      <section className="space-y-3">
        <h2 className="flex items-center gap-2 text-lg font-medium text-white">
          <Layers className="h-4 w-4 text-accentbright" /> Build From Source &amp; WFNN v1 Format
        </h2>
        <pre className="panel overflow-x-auto p-4 font-mono text-xs leading-relaxed text-zinc-300">
{`# Native C++20 engine + GoogleTest suite
cmake -S engine -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release -DWATERFISH_ARCH=avx2
cmake --build build-native -j
ctest --test-dir build-native --output-on-failure

# End-to-end UCI integration tests
python3 tests/test_uci_integration.py ./build-native/waterfish

# WebAssembly build (Emscripten)
./scripts/build_wasm.sh`}
        </pre>
        <p className="text-sm text-zinc-400">
          The WFNN v1 binary format is 394,860 bytes (<code className="text-zinc-200">768 → 256×2 → SCReLU → 1</code>)
          with a 104-byte header, architecture validation, quantization metadata (<code className="text-zinc-200">QA=255, QB=64, SCALE=400</code>),
          and an FNV-1a payload checksum. The included baseline network was trained strictly on WATERFISH self-play games.
        </p>
      </section>

      <section className="space-y-2 border-t border-line pt-6 text-sm text-zinc-400">
        <h2 className="flex items-center gap-2 text-base font-medium text-white">
          <Shield className="h-4 w-4 text-accentbright" /> Troubleshooting &amp; License
        </h2>
        <p>
          If an executable fails immediately on an older CPU with an illegal instruction error,
          switch from the <strong>AVX2</strong> build to the <strong>generic x86-64</strong> build.
          Copyright © 2026 Made and developed by Nihent • India. All Rights Reserved — playing with WATERFISH (app, web, or API) and downloading the code for personal learning are allowed; modifying, selling, redistributing, claiming ownership, or changing credit is strictly prohibited. Zero Stockfish code or neural network weights.
        </p>
      </section>
    </div>
  );
};
