// Serves an exported Web build and records start-up and frame numbers in headless Chrome.
// Usage: node web_baseline.mjs <export dir> <page name> [--frames 600] [--runs 3] [--min-draws 30] [--timeout 240]
import { spawn } from 'node:child_process';
import { mkdtempSync, readFileSync, statSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { extname, join, normalize } from 'node:path';
import { gzipSync } from 'node:zlib';

const CHROME = process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };

// Runs before the page's own scripts. A wrapped GL call costs a little itself, so glMs is an upper bound.
const PROBE = `(() => {
  const m = { frames: [], glMs: 0, draws: 0, compileMs: 0 };
  window.__m = m;
  const instantiate = WebAssembly.instantiateStreaming.bind(WebAssembly);
  WebAssembly.instantiateStreaming = async (...a) => {
    const s = performance.now();
    try { return await instantiate(...a); } finally { m.compileMs += performance.now() - s; }
  };
  for (const proto of [WebGLRenderingContext.prototype, WebGL2RenderingContext.prototype]) {
    for (const k of Object.getOwnPropertyNames(proto)) {
      const f = Object.getOwnPropertyDescriptor(proto, k).value;
      if (typeof f !== 'function' || k === 'constructor') continue;
      proto[k] = function (...a) {
        const s = performance.now();
        const r = f.apply(this, a);
        m.glMs += performance.now() - s;
        if (k.startsWith('draw')) m.draws++;
        return r;
      };
    }
  }
  const raf = window.requestAnimationFrame.bind(window);
  window.requestAnimationFrame = (cb) => raf((t) => {
    const s = performance.now(), gl = m.glMs, d = m.draws;
    cb(t);
    m.frames.push({ at: s, work: performance.now() - s, gl: m.glMs - gl, draws: m.draws - d });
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
    workMedianMs: pct(work, 0.5), workP99Ms: pct(work, 0.99),
    gapMedianMs: pct(gaps, 0.5), gapP99Ms: pct(gaps, 0.99),
    glShare: steady.reduce((a, f) => a + f.gl, 0) / work.reduce((a, b) => a + b, 0),
    drawsPerFrame: steady.reduce((a, f) => a + f.draws, 0) / steady.length,
  };
}

async function runOnce(url, frames, minDraws, timeoutMs) {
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
  await cdp.send('Page.addScriptToEvaluateOnNewDocument', { source: PROBE });
  await cdp.send('Page.navigate', { url });
  const deadline = Date.now() + timeoutMs;
  let m;
  for (;;) {
    m = (await cdp.send('Runtime.evaluate', { expression: 'JSON.stringify(window.__m)', returnByValue: true })).result?.result?.value;
    m = m && JSON.parse(m);
    const first = m ? m.frames.findIndex((f) => f.draws >= minDraws) : -1;
    if (errors.length || (first >= 0 && m.frames.length - first >= frames)) break;
    if (Date.now() > deadline) break;
    await sleep(500);
  }
  cdp.close();
  chrome.kill();
  if (errors.length) throw new Error(`the page logged an engine error: ${errors[0]}`);
  if (!m || m.frames.findIndex((f) => f.draws >= minDraws) < 0) {
    const most = m ? Math.max(0, ...m.frames.map((f) => f.draws)) : 0;
    throw new Error(`the page drew no scene frame (${m?.frames.length ?? 0} frames, at most ${most} draws in one). Last log: ${logs.slice(-6).join(' | ')}`);
  }
  return summarize(m, frames, minDraws);
}

const [dir, page, ...rest] = process.argv.slice(2);
const opt = (name, def) => Number(rest[rest.indexOf(`--${name}`) + 1] || def);
const frames = opt('frames', 600), runs = opt('runs', 3), minDraws = opt('min-draws', 30), timeoutMs = opt('timeout', 240) * 1000;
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
  try { results.push(await runOnce(`http://127.0.0.1:${server.address().port}/${page}`, frames, minDraws, timeoutMs)); } catch (e) { console.error(e.message); failed = true; }
}
server.close();
console.log(JSON.stringify({ sizes, results }, null, 2));
process.exit(failed ? 1 : 0);
