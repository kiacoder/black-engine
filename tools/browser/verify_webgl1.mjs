// Black Engine — WebGL1 backend verification driver (first-party tooling).
// Same CDP pattern as verify_webgpu.mjs: drives the flat C ABI in real-time
// headless Chromium (virtual-time adapter acquisition racy; real-time pumps
// no tasks unattached). Node stdlib only. Usage:
//   node tools/browser/verify_webgl1.mjs <chromePath> <url> [outFile]

import { spawn } from "node:child_process";
import { mkdtempSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const chromePath = process.argv[2];
const url = process.argv[3];
const outFile = process.argv[4];
const debugPort = 9334;
if (!chromePath || !url) {
  console.error("usage: node verify_webgl1.mjs <chromePath> <url> [outFile]");
  process.exit(2);
}

function finish(text, code) {
  console.log(text);
  if (outFile) writeFileSync(outFile, text + "\n");
  process.exit(code);
}

const profile = mkdtempSync(join(tmpdir(), "be-verify-"));
const chrome = spawn(chromePath, [
  "--headless=new",
  "--remote-debugging-port=" + debugPort,
  "--no-first-run",
  "--no-default-browser-check",
  "--user-data-dir=" + profile,
  "about:blank",
], { stdio: "ignore" });

async function findTarget() {
  for (let attempt = 0; attempt < 50; ++attempt) {
    try {
      const response = await fetch(`http://127.0.0.1:${debugPort}/json/list`);
      const targets = await response.json();
      const page = targets.find(t => t.type === "page");
      if (page) return page.webSocketDebuggerUrl;
    } catch { /* Chrome not up yet */ }
    await new Promise(resolve => setTimeout(resolve, 200));
  }
  throw new Error("Chrome DevTools endpoint never became reachable");
}

const wsUrl = await findTarget();
const ws = new WebSocket(wsUrl);
await new Promise((resolve, reject) => {
  ws.addEventListener("open", resolve);
  ws.addEventListener("error", () => reject(new Error("CDP websocket failed")));
});

let nextId = 1;
const pending = new Map();
ws.addEventListener("message", event => {
  const message = JSON.parse(event.data);
  if (message.id && pending.has(message.id)) {
    const entry = pending.get(message.id);
    pending.delete(message.id);
    entry(message);
  }
});

function send(method, params = {}) {
  return new Promise(resolve => {
    const id = nextId++;
    pending.set(id, message => resolve(message.result ?? message.error));
    ws.send(JSON.stringify({ id, method, params }));
  });
}

async function evaluate(expression) {
  const result = await send("Runtime.evaluate", { expression, awaitPromise: true, returnByValue: true });
  if (result.exceptionDetails) {
    throw new Error("page exception: " + JSON.stringify(result.exceptionDetails.exception?.description ?? result.exceptionDetails.text));
  }
  return result.result?.value;
}

try {
  const target = (await (await fetch(`http://127.0.0.1:${debugPort}/json/list`)).json()).find(t => t.type === "page");
  await send("Target.attachToTarget", { targetId: target.targetId, flatten: true });
  await send("Runtime.enable");
  await send("Page.navigate", { url });

  let factoryType = "";
  for (let attempt = 0; attempt < 60; ++attempt) {
    await new Promise(resolve => setTimeout(resolve, 300));
    factoryType = await evaluate("typeof createBlackEngine");
    if (factoryType === "function") break;
  }
  if (factoryType !== "function") finish(`BE_VERIFY: FAIL (WASM factory missing: ${factoryType})`, 1);

  const init = await evaluate(`(async () => {
    const canvas = document.getElementById("be-canvas");
    canvas.width = 320; canvas.height = 200;
    const m = await createBlackEngine({ canvas });
    window.__be = m;
    return m._BE_Init(320, 200);
  })()`);
  if (init !== 1) finish(`BE_VERIFY: FAIL (${await evaluate("window.__be.UTF8ToString(window.__be._BE_Status())")})`, 1);

  for (let frame = 0; frame < 3; ++frame) await evaluate("window.__be._BE_Frame(0.016)");

  const x = Math.floor(320 * 0.39); // 124
  const y = 100;
  const pixel = await evaluate(`window.__be._BE_ReadPixel(${x}, ${y})`) >>> 0;
  const r = (pixel >>> 24) & 255, g = (pixel >>> 16) & 255, b = (pixel >>> 8) & 255;
  const clearR = 6, clearG = 9, clearB = 14;
  const delta = Math.abs(r - clearR) + Math.abs(g - clearG) + Math.abs(b - clearB);
  const glErr = await evaluate("window.__be._BE_GlError()");
  const status = await evaluate("window.__be.UTF8ToString(window.__be._BE_Status())");
  const ok = delta > 60 && glErr === 0;
  finish(`BE_VERIFY: ${ok ? "PASS" : "FAIL"} | pixel(${x},${y})=${r},${g},${b} | delta=${delta} | glError=${glErr} | status=${status}`,
          ok ? 0 : 1);
} catch (error) {
  finish(`BE_VERIFY: FAIL (${error.message})`, 1);
} finally {
  try { ws.close(); } catch { /* already closed */ }
  chrome.kill();
}
