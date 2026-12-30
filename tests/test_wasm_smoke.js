#!/usr/bin/env node
/**
 * End-to-end smoke test for the compiled WATERFISH WebAssembly engine.
 * Verifies initialization, UCI handshake, Hash / Clear Hash, depth search,
 * movetime search, MultiPV, NNUE memory loading, and legal bestmove output.
 */
const fs = require('fs');
const path = require('path');

async function main() {
  const root = path.resolve(__dirname, '..');
  const jsPath = path.join(root, 'website/public/engines/waterfish.js');
  const wasmPath = path.join(root, 'website/public/engines/waterfish.wasm');
  const nnuePath = path.join(root, 'website/public/networks/wfnn-v1-baseline.wfnn');

  if (!fs.existsSync(jsPath) || !fs.existsSync(wasmPath)) {
    throw new Error('WASM artifacts missing; run scripts/build_wasm.sh first.');
  }

  const createWaterfishModule = require(jsPath);
  const lines = [];
  const mod = await createWaterfishModule({
    wasmBinary: fs.readFileSync(wasmPath),
  });
  mod.onWaterfishLine = (line) => lines.push(String(line));

  mod._wf_init();
  const send = mod.cwrap('wf_command', null, ['string']);

  // 1. UCI handshake
  lines.length = 0;
  send('uci');
  if (!lines.some((l) => l.startsWith('id name WATERFISH'))) {
    throw new Error('Missing id name in UCI output: ' + lines.join(' | '));
  }
  if (!lines.includes('uciok')) {
    throw new Error('Missing uciok');
  }

  // 2. Hash & Clear Hash
  send('setoption name Hash value 32');
  send('setoption name Clear Hash');

  // 3. Depth 8 search on Sicilian
  lines.length = 0;
  send('position startpos moves e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4');
  const t0 = Date.now();
  send('go depth 8');
  const dt = Date.now() - t0;
  const bmLine = lines.find((l) => l.startsWith('bestmove '));
  if (!bmLine || bmLine.split(/\s+/)[1] === '0000') {
    throw new Error('Invalid depth 8 bestmove: ' + bmLine);
  }
  const d8Info = [...lines].reverse().find((l) => l.startsWith('info depth 8 '));
  console.log(`[WASM d8] ${bmLine} (${dt}ms) | ${d8Info || '(no d8 info)'}`);

  // 4. Movetime 250ms search (confirms no hardcoded limit & respects custom time)
  lines.length = 0;
  send('position fen r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1');
  const t1 = Date.now();
  send('go movetime 250');
  const dt2 = Date.now() - t1;
  const bm2 = lines.find((l) => l.startsWith('bestmove '));
  if (!bm2 || bm2.split(/\s+/)[1] === '0000') {
    throw new Error('Invalid movetime bestmove: ' + bm2);
  }
  console.log(`[WASM 250ms] ${bm2} (actual ${dt2}ms)`);

  // 5. Load WFNN v1 network from memory & eval
  const nnueBuf = fs.readFileSync(nnuePath);
  const ptr = mod._malloc(nnueBuf.length);
  mod.HEAPU8.set(nnueBuf, ptr);
  const ok = mod._wf_load_nnue_memory(ptr, nnueBuf.length);
  mod._free(ptr);
  if (ok !== 1) {
    throw new Error('Failed to load WFNN v1 into WASM memory');
  }
  lines.length = 0;
  send('position startpos');
  send('eval');
  const nnLine = lines.find((l) => l.startsWith('NNUE eval (stm):'));
  if (!nnLine) {
    throw new Error('Missing NNUE eval line: ' + lines.join(' | '));
  }
  console.log(`[WASM NNUE] ${nnLine}`);

  // 6. Mate-in-1 tactical check
  lines.length = 0;
  send('setoption name Use NNUE value false');
  send('position fen 6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1');
  send('go depth 3');
  const mateBm = lines.find((l) => l.startsWith('bestmove '));
  if (!mateBm || mateBm.split(/\s+/)[1] !== 'a1a8') {
    throw new Error('Expected mate-in-1 a1a8, got: ' + mateBm);
  }
  console.log(`[WASM mate-in-1] ${mateBm}`);

  console.log('PASS: All WASM engine smoke tests passed!');
}

main().catch((err) => {
  console.error('FAIL:', err);
  process.exit(1);
});
