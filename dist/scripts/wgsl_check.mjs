// Checks every .wgsl file in a folder with the browser's own WGSL compiler.
// Usage: node wgsl_check.mjs <folder>
// The WGSL_SHADER_DIR sweep in the wgsl_translator tests writes such a folder when WGSL_DUMP_DIR is set.
// CHROME overrides the browser path. Exits 1 unless every file compiles without an error.
import { spawn } from 'node:child_process';
import { mkdtempSync, readFileSync, readdirSync } from 'node:fs';
import { createServer } from 'node:http';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';

const CHROME = process.env.CHROME ?? '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const folder = resolve(process.argv[2] ?? '.');
const names = readdirSync(folder).filter((n) => n.endsWith('.wgsl')).sort();

const page = `<!doctype html><script>
(async () => {
  const adapter = await navigator.gpu.requestAdapter();
  const features = ['texture-formats-tier1'].filter((f) => adapter.features.has(f));
  const device = await adapter.requestDevice({ requiredFeatures: features });
  console.log('FEATURES ' + features.join(','));
  const names = await (await fetch('/files.json')).json();
  let good = 0;
  for (const name of names) {
    const code = await (await fetch('/f/' + name)).text();
    const info = await device.createShaderModule({ code }).getCompilationInfo();
    const errors = info.messages.filter((m) => m.type === 'error');
    if (errors.length === 0) {
      good++;
      continue;
    }
    console.log('FAIL ' + name + ' ' + errors.length + ' error(s)');
    for (const m of errors.slice(0, 3)) {
      console.log('  ' + m.lineNum + ':' + m.linePos + ' ' + m.message);
    }
  }
  console.log('RESULT ' + good + '/' + names.length);
})().catch((e) => console.log('RESULT 0/0 ' + e));
</script>`;

const server = createServer((req, res) => {
  if (req.url === '/') {
    res.setHeader('content-type', 'text/html');
    res.end(page);
  } else if (req.url === '/files.json') {
    res.end(JSON.stringify(names));
  } else if (req.url.startsWith('/f/') && names.includes(req.url.slice(3))) {
    res.end(readFileSync(join(folder, req.url.slice(3))));
  } else {
    res.statusCode = 404;
    res.end();
  }
}).listen(0);
const port = server.address().port;

const profile = mkdtempSync(join(tmpdir(), 'wgsl-check-'));
const chrome = spawn(CHROME, ['--headless=new', '--remote-debugging-port=9341', `--user-data-dir=${profile}`, '--no-first-run', 'about:blank'], { stdio: 'ignore' });
await new Promise((r) => setTimeout(r, 2500));
const tabs = await (await fetch('http://127.0.0.1:9341/json')).json();
const ws = new WebSocket(tabs.find((t) => t.type === 'page').webSocketDebuggerUrl);
await new Promise((r) => (ws.onopen = r));

const finished = new Promise((resolveResult) => {
  ws.onmessage = (e) => {
    const m = JSON.parse(e.data);
    if (m.method === 'Runtime.consoleAPICalled') {
      const text = m.params.args.map((a) => a.value ?? a.description).join(' ');
      console.log(text);
      if (text.startsWith('RESULT')) {
        resolveResult(text);
      }
    }
  };
});
const send = (id, method, params = {}) => ws.send(JSON.stringify({ id, method, params }));
send(1, 'Runtime.enable');
send(2, 'Page.navigate', { url: `http://localhost:${port}/` });
const result = await Promise.race([finished, new Promise((r) => setTimeout(() => r('RESULT 0/0 timeout'), 300000))]);

ws.close();
chrome.kill();
server.close();
const [good, total] = result.split(' ')[1].split('/').map(Number);
process.exit(total > 0 && good === total ? 0 : 1);
