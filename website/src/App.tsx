import React, { useState } from 'react';
import { Download as DownloadIcon, Home as HomeIcon, Microscope, Play as PlayIcon, BookOpen } from 'lucide-react';
import { Home } from './pages/Home';
import { Play } from './pages/Play';
import { Analysis } from './pages/Analysis';
import { Download } from './pages/Download';
import { Documentation } from './pages/Documentation';

type PageId = 'home' | 'play' | 'analysis' | 'download' | 'docs';

const NAV_ITEMS: Array<{ id: PageId; label: string; icon: React.ComponentType<{ className?: string }> }> = [
  { id: 'home', label: 'Home', icon: HomeIcon },
  { id: 'play', label: 'Play', icon: PlayIcon },
  { id: 'analysis', label: 'Analysis', icon: Microscope },
  { id: 'download', label: 'Download', icon: DownloadIcon },
  { id: 'docs', label: 'Docs', icon: BookOpen },
];

export const App: React.FC = () => {
  const [page, setPage] = useState<PageId>('home');

  return (
    <div className="flex min-h-screen flex-col bg-obsidian text-zinc-100">
      <header className="sticky top-0 z-30 border-b border-line bg-obsidian/90 backdrop-blur">
        <div className="mx-auto flex h-14 max-w-6xl items-center justify-between px-4 sm:px-6">
          <button
            onClick={() => setPage('home')}
            className="flex items-center gap-2.5 text-left focus:outline-none"
          >
            <svg viewBox="0 0 28 28" className="h-7 w-7" aria-hidden="true">
              <rect width="28" height="28" rx="6" fill="#151a24" stroke="#232a38" />
              <path
                d="M6 15.5c3.5-4.5 8-6 13-3.5 1.8.9 3 1.8 3.5 2.5-.9.9-2.2 1.7-3.5 2.4C14 19.5 9.5 19.5 6 15.5z"
                fill="none"
                stroke="#60a5fa"
                strokeWidth="1.8"
                strokeLinejoin="round"
              />
              <circle cx="17.5" cy="14" r="1.2" fill="#f8fafc" />
            </svg>
            <span className="font-mono text-sm font-semibold tracking-[0.14em] text-white">
              WATERFISH
            </span>
          </button>

          <nav className="flex items-center gap-1" aria-label="Main navigation">
            {NAV_ITEMS.map((item) => {
              const Icon = item.icon;
              const active = page === item.id;
              return (
                <button
                  key={item.id}
                  onClick={() => setPage(item.id)}
                  className={`inline-flex items-center gap-1.5 rounded-lg px-2.5 py-1.5 text-xs font-medium transition sm:px-3 sm:text-sm ${
                    active
                      ? 'bg-slatecard text-white'
                      : 'text-zinc-400 hover:bg-graphite hover:text-zinc-100'
                  }`}
                >
                  <Icon className={`h-3.5 w-3.5 ${active ? 'text-accentbright' : ''}`} />
                  <span className="hidden sm:inline">{item.label}</span>
                </button>
              );
            })}
          </nav>
        </div>
      </header>

      <main className="flex-1">
        {page === 'home' && <Home onNavigate={setPage} />}
        {page === 'play' && <Play />}
        {page === 'analysis' && <Analysis />}
        {page === 'download' && <Download />}
        {page === 'docs' && <Documentation />}
      </main>

      <footer className="border-t border-line bg-obsidian py-6">
        <div className="mx-auto flex max-w-6xl flex-col items-center justify-between gap-2 px-4 text-xs text-zinc-500 sm:flex-row sm:px-6">
          <span>Copyright © 2026 Made and developed by Nihent • India</span>
          <span>All Rights Reserved · Zero external engine delegation</span>
        </div>
      </footer>
    </div>
  );
};
