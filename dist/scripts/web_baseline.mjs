// Serves an exported Web build and records start-up and frame numbers in headless Chrome.
// Usage: node web_baseline.mjs <export dir> <page name> [--frames 600] [--runs 3] [--min-draws 30] [--mbit 0] [--timeout 240] [--mode frames|calls|profile|load] [--shot out.png]
// frames wraps only the draw calls. calls counts every GL call. profile samples the CPU and splits engine, glue and browser time.
// load does the same from page start to the first scene frame, so idle there is time spent waiting.
import { spawn } from 'node:child_process';
import { mkdtempSync, readFileSync, statSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { extname, join, normalize } from 'node:path';
import { gzipSync } from 'node:zlib';

const CHROME = process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };

// Runs before the page's own scripts. Wrapping a GL call costs time of its own, so frames mode wraps
// only the draw calls and calls mode counts without reading the clock.
const probe = (mode) => `(() => {
  const mode = ${JSON.stringify(mode)};
  const m = { frames: [], draws: 0, compileMs: 0, calls: {}, blockMs: {} };
  window.__m = m;
  // Wasm memory only grows, so its size at the end is the peak the allocator asked the browser for.
  window.__mems = [];
  WebAssembly.Memory = new Proxy(WebAssembly.Memory, { construct(target, args) { const mem = new target(...args); window.__mems.push(mem); return mem; } });
  const instantiate = WebAssembly.instantiateStreaming.bind(WebAssembly);
  WebAssembly.instantiateStreaming = async (...a) => {
    const s = performance.now();
    try { return await instantiate(...a); } finally { m.compileMs += performance.now() - s; }
  };
  // A key starting with ~ counts the calls that repeat what the context already holds.
  const held = new Map(), loc = new WeakMap();
  let unit = 0;
  const same = (key, v) => { const r = held.get(key) === v; held.set(key, v); return r; };
  // Emscripten passes the whole heap view with an offset and a length, so compare only that slice.
  const uniformBits = (a) => {
    const i = a.findIndex((x, n) => n > 0 && typeof x === 'object');
    if (i < 0) return a.slice(1).join('|');
    const len = a[i + 2], view = len ? a[i].subarray(a[i + 1] ?? 0, (a[i + 1] ?? 0) + len) : a[i];
    return a.slice(1, i).join('|') + '|' + Array.from(view).join();
  };
  const repeats = (k, ctx, a) => {
    if (k === 'activeTexture') { const r = unit === a[0]; unit = a[0]; return r; }
    if (k === 'bindTexture') {
      const r = same('t' + unit + ':' + a[0], a[1]), u = unit - 33984;
      m.calls['~all@' + u] = (m.calls['~all@' + u] ?? 0) + 1;
      if (r) m.calls['~same@' + u] = (m.calls['~same@' + u] ?? 0) + 1;
      return r;
    }
    if (k === 'useProgram' || k === 'bindVertexArray') return same(k, a[0]);
    if (k === 'bindBuffer') return same('b' + a[0], a[1]);
    if (k === 'blendEquation' || k === 'blendFuncSeparate') return same(k, a.join());
    if (k === 'enable' || k === 'disable') return same('e' + a[0], k);
    if (!k.startsWith('uniform') || !a[0]) return false;
    const v = uniformBits(a);
    const r = loc.get(a[0]) === v; loc.set(a[0], v); return r;
  };
  for (const proto of [WebGLRenderingContext.prototype, WebGL2RenderingContext.prototype]) {
    for (const k of Object.getOwnPropertyNames(proto)) {
      const f = Object.getOwnPropertyDescriptor(proto, k).value;
      if (typeof f !== 'function' || k === 'constructor') continue;
      const draw = /^(draw|multiDraw)/.test(k);
      if (!draw && mode !== 'calls') continue;
      proto[k] = function (...a) {
        if (draw) m.draws++;
        if (mode !== 'calls') return f.apply(this, a);
        const key = k.startsWith('get') ? k + '(' + a[0] + ')' : k;
        m.calls[key] = (m.calls[key] ?? 0) + 1;
        if (repeats(k, this, a)) m.calls['~' + k] = (m.calls['~' + k] ?? 0) + 1;
        if (!/^(get|finish|flush|readPixels|clientWait|waitSync)/.test(k)) return f.apply(this, a);
        const s = performance.now();
        const r = f.apply(this, a);
        m.blockMs[key] = (m.blockMs[key] ?? 0) + performance.now() - s;
        return r;
      };
    }
  }
  const raf = window.requestAnimationFrame.bind(window);
  window.requestAnimationFrame = (cb) => raf((t) => {
    const s = performance.now(), d = m.draws;
    cb(t);
    m.frames.push({ at: s, work: performance.now() - s, draws: m.draws - d, calls: mode === 'calls' ? Object.entries(m.calls).reduce((a, [k, v]) => a + (k[0] === '~' ? 0 : v), 0) : 0 });
  });
})();`;

function serve(root) {
  const server = createServer((req, res) => {
    const path = normalize(join(root, decodeURIComponent(new URL(req.url, 'http://x').pathname)));
    if (!path.startsWith(root)) { res.writeHead(403).end(); return; }
    let body;
    try { body = readFileSync(path); } catch { res.writeHead(404).end(); return; }
    res.writeHead(200, {
      'Content-Type': TYPES[extname(path)] ?? 'application/octet-stream',
      'Cross-Origin-Opener-Policy': 'same-origin',
      'Cross-Origin-Embedder-Policy': 'require-corp',
    });
    res.end(body);
  });
  return new Promise((resolve) => server.listen(0, '127.0.0.1', () => resolve(server)));
}

function launchChrome() {
  const args = ['--headless=new', '--remote-debugging-port=0', `--user-data-dir=${mkdtempSync(join(tmpdir(), 'web-baseline-'))}`,
    '--use-angle=metal', '--ignore-gpu-blocklist', '--window-size=1280,720', '--autoplay-policy=no-user-gesture-required', 'about:blank'];
  const chrome = spawn(CHROME, args, { stdio: ['ignore', 'ignore', 'pipe'] });
  const port = new Promise((resolve, reject) => {
    chrome.stderr.on('data', (d) => { const m = /ws:\/\/127\.0\.0\.1:(\d+)\//.exec(String(d)); if (m) resolve(Number(m[1])); });
    chrome.on('exit', () => reject(new Error('Chrome exited before it listened')));
  });
  return { chrome, port };
}

async function connect(port) {
  const targets = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
  const ws = new WebSocket(targets.find((t) => t.type === 'page').webSocketDebuggerUrl);
  await new Promise((resolve) => ws.addEventListener('open', resolve));
  let id = 0;
  const pending = new Map();
  const listeners = [];
  ws.addEventListener('message', (e) => {
    const msg = JSON.parse(e.data);
    if (msg.id && pending.has(msg.id)) { pending.get(msg.id)(msg); pending.delete(msg.id); } else listeners.forEach((l) => l(msg));
  });
  const send = (method, params = {}) => new Promise((resolve) => { pending.set(++id, resolve); ws.send(JSON.stringify({ id, method, params })); });
  return { send, on: (l) => listeners.push(l), close: () => ws.close() };
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const pct = (xs, p) => [...xs].sort((a, b) => a - b)[Math.min(xs.length - 1, Math.floor(xs.length * p))];

function summarize(m, frames, minDraws) {
  const first = m.frames.findIndex((f) => f.draws >= minDraws);
  const steady = m.frames.slice(first, first + frames);
  const gaps = steady.slice(1).map((f, i) => f.at - steady[i].at);
  const work = steady.map((f) => f.work);
  return {
    compileMs: m.compileMs,
    firstFrameMs: m.frames.find((f) => f.draws > 0).at,
    sceneFrameMs: m.frames[first].at,
    sceneFrameWorkMs: m.frames[first].work,
    longestFrameMs: Math.max(...m.frames.slice(0, first + frames).map((f) => f.work)),
    workMedianMs: pct(work, 0.5), workP99Ms: pct(work, 0.99),
    gapMedianMs: pct(gaps, 0.5), gapP99Ms: pct(gaps, 0.99),
    callsPerFrame: steady.reduce((a, f) => a + f.calls, 0) / steady.length,
    drawsPerFrame: steady.reduce((a, f) => a + f.draws, 0) / steady.length,
  };
}

const WARMUP_FRAMES = 60;

// Self time per category from a V8 CPU profile. Wasm is the engine, js is Emscripten glue and page code,
// native is the browser's own code such as WebGL calls, idle is time between frames.
function splitProfile(profile) {
  const byId = new Map(profile.nodes.map((n) => [n.id, n]));
  const self = new Map();
  profile.samples.forEach((id, i) => self.set(id, (self.get(id) ?? 0) + (profile.timeDeltas[i] ?? 0)));
  const total = { wasm: 0, js: 0, native: 0, idle: 0, gc: 0 };
  const top = new Map();
  for (const [id, us] of self) {
    const { functionName: fn, url } = byId.get(id).callFrame;
    let cat = 'native';
    if (url.startsWith('wasm://')) cat = 'wasm';
    else if (url) cat = 'js';
    else if (fn === '(idle)') cat = 'idle';
    else if (fn === '(garbage collector)') cat = 'gc';
    total[cat] += us / 1000;
    const key = `${cat}:${fn || '(anonymous)'}`;
    top.set(key, (top.get(key) ?? 0) + us / 1000);
  }
  const busy = total.wasm + total.js + total.native + total.gc;
  const rows = [...top].sort((a, b) => b[1] - a[1]).slice(0, 25).map(([k, ms]) => [k, Number((ms / busy).toFixed(4))]);
  return { totalMs: busy, share: Object.fromEntries(Object.entries(total).map(([k, v]) => [k, Number((v / busy).toFixed(4))])), top: rows };
}

const evaluate = async (cdp, expression) => (await cdp.send('Runtime.evaluate', { expression, returnByValue: true })).result?.result?.value;

async function runOnce(url, o) {
  const { chrome, port } = launchChrome();
  const cdp = await connect(await port);
  const errors = [];
  const logs = [];
  cdp.on((msg) => {
    if (msg.method === 'Runtime.exceptionThrown') errors.push(msg.params.exceptionDetails.text);
    if (msg.method === 'Log.entryAdded') logs.push(`${msg.params.entry.level}: ${msg.params.entry.text} ${msg.params.entry.url ?? ''}`);
    if (msg.method === 'Runtime.consoleAPICalled') {
      const text = msg.params.args.map((a) => a.value ?? a.description ?? '').join(' ');
      logs.push(text);
      if (/\bERROR:|SCRIPT ERROR:/.test(text)) errors.push(text);
    }
  });
  await cdp.send('Runtime.enable');
  await cdp.send('Log.enable');
  await cdp.send('Page.enable');
  await cdp.send('Page.addScriptToEvaluateOnNewDocument', { source: probe(o.mode) });
  if (o.mbit) {
    await cdp.send('Network.enable');
    await cdp.send('Network.emulateNetworkConditions', { offline: false, latency: 40, downloadThroughput: o.mbit * 125000, uploadThroughput: o.mbit * 125000 });
  }
  if (o.mode === 'load') {
    await cdp.send('Profiler.enable');
    await cdp.send('Profiler.setSamplingInterval', { interval: 200 });
    await cdp.send('Profiler.start');
  }
  await cdp.send('Page.navigate', { url });
  const deadline = Date.now() + o.timeoutMs;
  const read = async () => JSON.parse((await evaluate(cdp, 'JSON.stringify(window.__m)')) ?? 'null');
  const sceneFrame = (m) => (m ? m.frames.findIndex((f) => f.draws >= o.minDraws) : -1);
  const waitFor = async (done) => {
    for (;;) {
      const m = await read();
      if (errors.length || (m && done(m)) || Date.now() > deadline) return m;
      await sleep(250);
    }
  };
  const loading = o.mode === 'load';
  let m = await waitFor((x) => sceneFrame(x) >= 0 && (loading || x.frames.length - sceneFrame(x) >= WARMUP_FRAMES));
  let extra = {};
  if (loading) {
    extra = { profile: splitProfile((await cdp.send('Profiler.stop')).result.profile) };
  } else if (!errors.length && sceneFrame(m) >= 0 && o.mode !== 'frames') {
    const before = m;
    if (o.mode === 'profile') {
      await cdp.send('Profiler.enable');
      await cdp.send('Profiler.setSamplingInterval', { interval: 100 });
      await cdp.send('Profiler.start');
    }
    m = await waitFor((x) => x.frames.length - before.frames.length >= o.frames);
    if (o.mode === 'profile') extra = { profile: splitProfile((await cdp.send('Profiler.stop')).result.profile) };
    else {
      const n = m.frames.length - before.frames.length;
      const per = Object.entries(m.calls).map(([k, v]) => [k, (v - (before.calls[k] ?? 0)) / n]).filter(([, v]) => v > 0.01);
      const blocked = Object.fromEntries(Object.entries(m.blockMs).map(([k, v]) => [k, Number(((v - (before.blockMs[k] ?? 0)) / n).toFixed(3))]));
      extra = { blockedMsPerFrame: blocked, callsPerFrame: Object.fromEntries(per.sort((a, b) => b[1] - a[1]).slice(0, 70).map(([k, v]) => [k, Number(v.toFixed(2))])) };
    }
  } else if (!errors.length) {
    m = await waitFor((x) => sceneFrame(x) >= 0 && x.frames.length - sceneFrame(x) >= o.frames);
  }
  // Null when no memory was created, so a missing reading never shows as zero megabytes.
  const memoryMb = await evaluate(cdp, 'window.__mems.length ? Math.max(...window.__mems.map((x) => x.buffer.byteLength)) / 1048576 : null');
  if (o.shot) writeFileSync(o.shot, Buffer.from((await cdp.send('Page.captureScreenshot')).result.data, 'base64'));
  cdp.close();
  chrome.kill();
  if (errors.length) throw new Error(`the page logged an engine error: ${errors[0]}`);
  if (!m || sceneFrame(m) < 0) {
    const most = m ? Math.max(0, ...m.frames.map((f) => f.draws)) : 0;
    throw new Error(`the page drew no scene frame (${m?.frames.length ?? 0} frames, at most ${most} draws in one). Last log: ${logs.slice(-6).join(' | ')}`);
  }
  return { ...summarize(m, o.frames, o.minDraws), memoryMb, ...extra };
}

const [dir, page, ...rest] = process.argv.slice(2);
const opt = (name, def) => Number(rest[rest.indexOf(`--${name}`) + 1] || def);
const mode = rest.includes('--mode') ? rest[rest.indexOf('--mode') + 1] : 'frames';
const o = { frames: opt('frames', 600), minDraws: opt('min-draws', 30), mbit: opt('mbit', 0), timeoutMs: opt('timeout', 240) * 1000, mode, shot: rest.includes('--shot') ? rest[rest.indexOf('--shot') + 1] : undefined };
const runs = opt('runs', 3);
const root = normalize(dir);
const server = await serve(root);
const base = page.replace(/\.html$/, '');
const sizes = Object.fromEntries(['wasm', 'opack'].flatMap((ext) => {
  try {
    const file = join(root, `${base}.${ext}`);
    return [[ext, { raw: statSync(file).size, gzip: gzipSync(readFileSync(file)).length }]];
  } catch { return []; }
}));
const results = [];
let failed = false;
for (let i = 0; i < runs && !failed; i++) {
  try { results.push(await runOnce(`http://127.0.0.1:${server.address().port}/${page}`, o)); } catch (e) { console.error(e.message); failed = true; }
}
server.close();
console.log(JSON.stringify({ sizes, results }, null, 2));
process.exit(failed ? 1 : 0);
