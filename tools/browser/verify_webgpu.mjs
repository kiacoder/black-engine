// Black Engine — WebGPU backend verification driver (first-party tooling).
//
// Drives the engine's flat C ABI over the Chrome DevTools Protocol in
// real-time headless Chromium. Rationale: virtual-time adapter acquisition is
// racy (GPU-process IPC vs the virtual-time controller) and plain real-time
// headless pumps no tasks without an attached client; an attached CDP client
// wakes the renderer, so promise-based WebGPU startup resolves reliably.
// Verification is therefore engine-driven (BE_* calls), independent of rAF:
// startup → init → 3 frames → async pixel readback → device-error check.
//
// Node stdlib only (fetch + WebSocket, stable in Node 22+). Article Zero
// governs the ENGINE runtime, not verification tooling — same boundary as
// glslc/spirv-val/adb. Usage:
//   node tools/browser/verify_webgpu.mjs <chromePath> <url> [outFile]
// Prints "BE_VERIFY: PASS|FAIL ..." and exits 0/1.

import { spawn } from "node:child_process";
import { mkdtempSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const chromePath = process.argv[2];
const url = process.argv[3];
const outFile = process.argv[4];
const debugPort = 9333;
if (!chromePath || !url) {
  console.error("usage: node verify_webgpu.mjs <chromePath> <url> [outFile]");
  process.exit(2);
}

function finish(text, code) {
  console.log(text);
  if (outFile) writeFileSync(outFile, text + "\n");
  process.exit(code);
}

// 1. Launch Chrome with a throwaway profile and the CDP endpoint.
const profile = mkdtempSync(join(tmpdir(), "be-verify-"));
const chrome = spawn(chromePath, [
  "--headless=new",
  "--remote-debugging-port=" + debugPort,
  "--enable-unsafe-webgpu",
  "--enable-features=Vulkan",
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
  // awaitPromise: the driver pumps the renderer with each evaluate, so
  // promise-based WebGPU startup and mapAsync readback complete in real time.
  const result = await send("Runtime.evaluate", {
    expression,
    awaitPromise: true,
    returnByValue: true,
  });
  if (result.exceptionDetails) {
    throw new Error("page exception: " + JSON.stringify(result.exceptionDetails.exception?.description ?? result.exceptionDetails.text));
  }
  return result.result?.value;
}

try {
  const target = (await (await fetch(`http://127.0.0.1:${debugPort}/json/list`)).json()).find(t => t.type === "page");
  await send("Target.attachToTarget", { targetId: target.targetId, flatten: true });
  await send("Runtime.enable");
  // Set the viewport before navigation; the harness's own resize path then
  // initializes the canvas at the deterministic 320x200 verification size.
  await send("Emulation.setDeviceMetricsOverride", {
    width: 320, height: 200, deviceScaleFactor: 1, mobile: false
  });
  await send("Page.navigate", { url });

  // Wait for the harness to create, start and initialize its single module.
  let initialized = false;
  for (let attempt = 0; attempt < 100; ++attempt) {
    await new Promise(resolve => setTimeout(resolve, 200));
    initialized = await evaluate("window.__beInitialized === true");
    if (initialized) break;
  }
  if (!initialized) {
    const startup = await evaluate("window.__beStartup ?? 'harness still initializing'");
    const status = await evaluate("window.__be && window.__be._BE_Status ? window.__be.UTF8ToString(window.__be._BE_Status()) : 'module unavailable'");
    finish("BE_VERIFY: FAIL (harness initialization timeout) | startup=" + startup + " | status=" + status, 1);
  }

  // Drive extra frames on the same instance owned by the harness.
  for (let frame = 0; frame < 3; ++frame) await evaluate("window.__be._BE_Frame(0.016)");

  // Async readback: first call starts the copy/map chain, then poll.
  const x = Math.floor(320 * 0.39); // 124
  const y = 100;
  await evaluate(`window.__be._BE_ReadPixel(${x}, ${y})`);
  let pixel = -1;
  for (let attempt = 0; attempt < 100; ++attempt) {
    pixel = await evaluate(`window.__be._BE_ReadPixel(${x}, ${y})`);
    if (pixel !== -1) break;
    await new Promise(resolve => setTimeout(resolve, 100));
  }
  const deviceErrors = await evaluate("window.__be._BE_DeviceError()");
  const status = await evaluate("window.__be.UTF8ToString(window.__be._BE_Status())");

  if (pixel === -1) finish(`BE_VERIFY: FAIL (readback never completed) | deviceErrors=${deviceErrors} | status=${status}`, 1);
  const rgba = pixel >>> 0;
  const r = (rgba >>> 24) & 255, g = (rgba >>> 16) & 255, b = (rgba >>> 8) & 255;
  const clearR = 6, clearG = 9, clearB = 14;
  const delta = Math.abs(r - clearR) + Math.abs(g - clearG) + Math.abs(b - clearB);
  const ok = delta > 60 && deviceErrors === 0;
  finish(`BE_VERIFY: ${ok ? "PASS" : "FAIL"} | pixel(${x},${y})=${r},${g},${b} | delta=${delta} | deviceErrors=${deviceErrors} | status=${status}`,
          ok ? 0 : 1);
} catch (error) {
  finish(`BE_VERIFY: FAIL (${error.message})`, 1);
} finally {
  try { ws.close(); } catch { /* already closed */ }
  chrome.kill();
}
