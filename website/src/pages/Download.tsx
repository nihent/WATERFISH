import React from 'react';
import { Check, Download as DownloadIcon, FileCheck, HardDrive, Layers } from 'lucide-react';

interface BuildItem {
  id: string;
  platform: string;
  tier: string;
  filename: string;
  href: string;
  size: string;
  sha256: string;
  notes: string;
}

const VERIFIED_BUILDS: BuildItem[] = [
  {
    id: 'win-avx2',
    platform: 'Windows x86-64',
    tier: 'AVX2',
    filename: 'waterfish-0.2.0-windows-x86_64-avx2.zip',
    href: './releases/waterfish-0.2.0-windows-x86_64-avx2.zip',
    size: '1.1 MB',
    sha256: '6bb2273a02ff0ae01cc5b774106771c796ff5f8744a2c27afd455f04f7eda5a4',
    notes: 'Recommended for Intel Haswell (2013+) / AMD Zen+ and newer CPUs. Static MinGW-w64 binary.',
  },
  {
    id: 'win-generic',
    platform: 'Windows x86-64',
    tier: 'Generic',
    filename: 'waterfish-0.2.0-windows-x86_64-generic.zip',
    href: './releases/waterfish-0.2.0-windows-x86_64-generic.zip',
    size: '1.1 MB',
    sha256: '006fd06b1c536f0ca7d929aa7dfa2869ff487aabf4ca91d208405237f463e2f0',
    notes: 'Maximum compatibility fallback for older x86-64 processors without AVX2.',
  },
  {
    id: 'linux-avx2',
    platform: 'Linux x86-64',
    tier: 'AVX2',
    filename: 'waterfish-0.2.0-linux-x86_64-avx2.tar.gz',
    href: './releases/waterfish-0.2.0-linux-x86_64-avx2.tar.gz',
    size: '342 KB',
    sha256: '3d3a93757ae4f2cd4e1cece0f4a2732c20fa1122583260392c410041b54c085c',
    notes: 'Optimized GCC 13 build with SSE4.1 + AVX2 + POPCNT. Includes WFNN v1 baseline network.',
  },
  {
    id: 'linux-generic',
    platform: 'Linux x86-64',
    tier: 'Generic',
    filename: 'waterfish-0.2.0-linux-x86_64-generic.tar.gz',
    href: './releases/waterfish-0.2.0-linux-x86_64-generic.tar.gz',
    size: '339 KB',
    sha256: '2f375b75db6bce63fb19b9df89bffa9b40188f307aa663d03300fbb5aeee110e',
    notes: 'Portable x86-64 fallback build for older Linux hosts and virtual machines.',
  },
  {
    id: 'android-oex',
    platform: 'Android (OEX Engine APK)',
    tier: 'Universal',
    filename: 'waterfish-0.2.0-android-oex.apk',
    href: './releases/waterfish-0.2.0-android-oex.apk',
    size: '25 MB',
    sha256: 'd909f12b02810c5e305841a0849b9362756f513fe8686dde207eea40bfa886a3',
    notes: 'Recommended for Android (works like Stockfish OEX). Install directly for DroidFish, Chess for Android, Chessis, and Acid Ape Chess. Bundles arm64-v8a, armeabi-v7a, x86_64, and WFNN v1.',
  },
  {
    id: 'android-arm64',
    platform: 'Android (Standalone UCI)',
    tier: 'arm64-v8a',
    filename: 'waterfish-0.2.0-android-arm64-v8a.tar.gz',
    href: './releases/waterfish-0.2.0-android-arm64-v8a.tar.gz',
    size: '2.5 MB',
    sha256: '011876585b349f6e276ea046d9078e987201446410ea718262bace92565dc6cd',
    notes: 'Standalone 64-bit ARM UCI binary for Termux or manual chess GUI import on modern Android devices.',
  },
  {
    id: 'android-armv7',
    platform: 'Android (Standalone UCI)',
    tier: 'armeabi-v7a',
    filename: 'waterfish-0.2.0-android-armeabi-v7a.tar.gz',
    href: './releases/waterfish-0.2.0-android-armeabi-v7a.tar.gz',
    size: '2.4 MB',
    sha256: 'a08c8ba8c77df444bc6fbde85e10ae15696db1ee7ea82aacab9dafcfa47bc776',
    notes: 'Standalone 32-bit ARM UCI binary for older Android phones and tablets.',
  },
  {
    id: 'android-x86_64',
    platform: 'Android (Standalone UCI)',
    tier: 'x86_64',
    filename: 'waterfish-0.2.0-android-x86_64.tar.gz',
    href: './releases/waterfish-0.2.0-android-x86_64.tar.gz',
    size: '2.5 MB',
    sha256: '861db53c4c4f335457cbe91e89999cba3e4d4fc00d99d8727406909edb20534b',
    notes: 'Standalone x86-64 UCI binary for Android emulators and Chromebooks.',
  },
];

export const Download: React.FC = () => {
  return (
    <div className="mx-auto max-w-5xl space-y-10 px-4 py-10 sm:px-6">
      <header className="space-y-2 border-b border-line pb-6">
        <div className="inline-flex items-center gap-2 font-mono text-xs text-accentbright">
          <HardDrive className="h-3.5 w-3.5" /> Release v0.2.0 — Standalone UCI Executables &amp; Android OEX
        </div>
        <h1 className="text-3xl font-semibold tracking-tight text-white">Download WATERFISH</h1>
        <p className="text-sm text-zinc-400">
          Every archive below was built directly from this repository, includes the WATERFISH License (All Rights Reserved — Nihent • India),
          build metadata, README, and baseline WFNN v1 network, and is verified with SHA-256.
        </p>
      </header>

      <div className="grid gap-4 md:grid-cols-2">
        {VERIFIED_BUILDS.map((b) => (
          <div key={b.id} className="panel flex flex-col justify-between gap-4 p-5">
            <div className="space-y-2">
              <div className="flex items-center justify-between">
                <span className="font-medium text-white">{b.platform}</span>
                <span className="rounded-md border border-line bg-obsidian px-2 py-0.5 font-mono text-[11px] text-accentbright">
                  {b.tier} · {b.size}
                </span>
              </div>
              <p className="text-xs leading-relaxed text-zinc-400">{b.notes}</p>
              <div className="rounded-lg border border-line bg-obsidian px-2.5 py-2 font-mono text-[10px] text-zinc-400 break-all">
                <span className="text-zinc-500">SHA-256: </span>
                {b.sha256}
              </div>
            </div>
            <a href={b.href} download={b.filename} className="btn-primary w-full py-2 text-xs">
              <DownloadIcon className="h-3.5 w-3.5" /> Download {b.filename}
            </a>
          </div>
        ))}
      </div>

      <section className="grid gap-4 md:grid-cols-2">
        <div className="panel space-y-2 p-5">
          <h2 className="flex items-center gap-2 text-sm font-medium text-white">
            <Layers className="h-4 w-4 text-accentbright" /> Standalone WFNN v1 Network
          </h2>
          <p className="text-xs leading-relaxed text-zinc-400">
            <code className="text-zinc-200">wfnn-v1-baseline.wfnn</code> (394,860 bytes) is already
            bundled inside each release archive and can also be downloaded individually. Trained
            strictly on 120 WATERFISH self-play games (bootstrap validation network).
          </p>
          <a
            href="./releases/wfnn-v1-baseline.wfnn"
            download="wfnn-v1-baseline.wfnn"
            className="btn-secondary mt-2 py-1.5 text-xs"
          >
            <DownloadIcon className="h-3.5 w-3.5" /> Download .wfnn
          </a>
        </div>

        <div className="panel space-y-2 p-5">
          <h2 className="flex items-center gap-2 text-sm font-medium text-white">
            <FileCheck className="h-4 w-4 text-accentbright" /> macOS (Intel / Apple Silicon) &amp; Checksums
          </h2>
          <p className="text-xs leading-relaxed text-zinc-400">
            Prebuilt macOS binaries are produced via the included GitHub Actions CI workflow
            (<code className="text-zinc-200">.github/workflows/ci.yml</code>) because cross-signing
            is not bundled on Linux. Verify downloaded archives against{' '}
            <a href="./releases/SHA256SUMS.txt" className="text-accentbright hover:underline">
              SHA256SUMS.txt
            </a>
            .
          </p>
          <div className="flex items-center gap-2 pt-1 font-mono text-[11px] text-emerald-400">
            <Check className="h-3.5 w-3.5" /> All 8 Windows/Linux/Android packages checksum-verified
          </div>
        </div>
      </section>
    </div>
  );
};
