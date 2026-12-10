// Builds the WebGPU binding test with Emscripten and runs it in headless Chrome.
// Usage: node webgpu_binding_test.mjs [--closure] [--keep dir]
// em++ must be on PATH. CHROME overrides the browser path. Exits 1 unless the page prints RESULT PASS.
import { spawn, spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const CHROME = process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const here = dirname(fileURLToPath(import.meta.url));
const src = resolve(here, '../../engine/backends/webgpu');
const library = resolve(here, '../../engine/platform/web/js/libs/library_webgpu.js');
const args = process.argv.slice(2);
const closure = args.includes('--closure');
const keep = args.includes('--keep') ? args[args.indexOf('--keep') + 1] : null;
const out = keep ?? mkdtempSync(join(tmpdir(), 'webgpu-test-'));

const build = spawnSync('em++', [
  '-std=c++17', '-O1', '-Wall', '-Wextra', '-sALLOW_MEMORY_GROWTH=1', `-I${resolve(here, '../..')}`,
  '--js-library', library,
  ...(closure ? ['--closure', '1'] : []),
  join(src, 'webgpu_binding.cpp'), join(src, 'webgpu_render_state.cpp'), join(src, 'test/binding_test.cpp'), join(src, 'test/render_test.cpp'), join(src, 'test/cache_test.cpp'), join(src, 'test/canvas_test.cpp'), join(src, 'test/format_test.cpp'), join(src, 'test/wgsl_bindings_test.cpp'), join(src, 'wgsl_bindings.cpp'),
  '-o', join(out, 'index.html'),
], { encoding: 'utf8' });
if (build.status !== 0) {
  console.error(build.stdout, build.stderr);
  process.exit(1);
}
if (build.stderr) {
  console.error(build.stderr);
}

const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = createServer((req, res) => {
  const name = req.url === '/' ? 'index.html' : req.url.slice(1);
  try {
    const ext = name.slice(name.lastIndexOf('.'));
    res.setHeader('content-type', types[ext] ?? 'application/octet-stream');
    res.end(readFileSync(join(out, name)));
  } catch {
    res.statusCode = 404;
    res.end();
  }
}).listen(0);
const port = server.address().port;

const profile = mkdtempSync(join(tmpdir(), 'webgpu-chrome-'));
const chrome = spawn(CHROME, ['--headless=new', '--remote-debugging-port=9340', `--user-data-dir=${profile}`, '--no-first-run', 'about:blank'], { stdio: 'ignore' });
await new Promise((r) => setTimeout(r, 2500));
const tabs = await (await fetch('http://127.0.0.1:9340/json')).json();
const ws = new WebSocket(tabs.find((t) => t.type === 'page').webSocketDebuggerUrl);
await new Promise((r) => (ws.onopen = r));

let result = null;
const finished = new Promise((resolveResult) => {
  ws.onmessage = (e) => {
    const m = JSON.parse(e.data);
    if (m.method === 'Runtime.consoleAPICalled') {
      const text = m.params.args.map((a) => a.value ?? a.description).join(' ');
      console.log(text);
      if (text.startsWith('RESULT')) {
        resolveResult(text);
      }
    } else if (m.method === 'Runtime.exceptionThrown') {
      console.error(m.params.exceptionDetails.exception?.description ?? m.params.exceptionDetails.text);
      resolveResult('RESULT FAIL exception');
    }
  };
});
const send = (id, method, params = {}) => ws.send(JSON.stringify({ id, method, params }));
send(1, 'Runtime.enable');
send(2, 'Page.navigate', { url: `http://localhost:${port}/` });
result = await Promise.race([finished, new Promise((r) => setTimeout(() => r('RESULT FAIL timeout'), 120000))]);

ws.close();
chrome.kill();
server.close();
process.exit(result === 'RESULT PASS' ? 0 : 1);
