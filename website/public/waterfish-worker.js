/* WATERFISH Web Worker — executes the real compiled C++20 WATERFISH WASM core. */
let wfModule = null;
let wfSend = null;
let ready = false;
let activeSearchId = 0;

self.onmessage = async (event) => {
  const msg = event.data || {};
  try {
    if (msg.type === 'init') {
      const base = msg.baseUrl || './';
      const scriptUrl = base + 'engines/waterfish.js';
      importScripts(scriptUrl);

      wfModule = await self.createWaterfishModule({
        locateFile: (file) => base + 'engines/' + file,
      });

      wfModule.onWaterfishLine = (line) => {
        self.postMessage({ type: 'line', line, searchId: activeSearchId });
      };

      wfModule._wf_init();
      wfSend = wfModule.cwrap('wf_command', null, ['string']);
      wfSend('uci');

      if (typeof msg.hashMb === 'number' && msg.hashMb >= 8 && msg.hashMb <= 128) {
        wfSend('setoption name Hash value ' + Math.floor(msg.hashMb));
      }

      if (msg.loadNnue) {
        try {
          const resp = await fetch(base + 'networks/wfnn-v1-baseline.wfnn');
          if (resp.ok) {
            const buf = new Uint8Array(await resp.arrayBuffer());
            const ptr = wfModule._malloc(buf.length);
            wfModule.HEAPU8.set(buf, ptr);
            const ok = wfModule._wf_load_nnue_memory(ptr, buf.length);
            wfModule._free(ptr);
            self.postMessage({ type: 'nnue', loaded: ok === 1 });
          } else {
            self.postMessage({ type: 'nnue', loaded: false });
          }
        } catch (err) {
          self.postMessage({ type: 'nnue', loaded: false, error: String(err) });
        }
      }

      ready = true;
      self.postMessage({ type: 'ready' });
      return;
    }

    if (msg.type === 'command') {
      if (!ready || !wfSend) {
        self.postMessage({ type: 'error', error: 'Engine not initialized' });
        return;
      }
      wfSend(String(msg.command));
      return;
    }

    if (msg.type === 'search') {
      if (!ready || !wfSend) {
        self.postMessage({ type: 'error', error: 'Engine not initialized' });
        return;
      }
      const { fen, moves, goCommand, multipv, useNnue, hashMb, searchId } = msg;
      activeSearchId = typeof searchId === 'number' ? searchId : activeSearchId + 1;

      if (typeof hashMb === 'number' && hashMb >= 8 && hashMb <= 128) {
        wfSend('setoption name Hash value ' + Math.floor(hashMb));
      }
      wfSend('setoption name MultiPV value ' + (multipv || 1));
      wfSend('setoption name Use NNUE value ' + (useNnue ? 'true' : 'false'));
      if (fen) {
        let posCmd = 'position fen ' + fen;
        if (Array.isArray(moves) && moves.length > 0) {
          posCmd += ' moves ' + moves.join(' ');
        }
        wfSend(posCmd);
      } else {
        let posCmd = 'position startpos';
        if (Array.isArray(moves) && moves.length > 0) {
          posCmd += ' moves ' + moves.join(' ');
        }
        wfSend(posCmd);
      }
      // Run the exact UCI go command requested (no artificial timeout!)
      wfSend(goCommand || 'go depth 24');
      self.postMessage({ type: 'search_done', searchId: activeSearchId });
    }
  } catch (err) {
    self.postMessage({ type: 'error', error: err instanceof Error ? err.message : String(err) });
  }
};
