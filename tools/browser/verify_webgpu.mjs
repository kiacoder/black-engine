// Black Engine browser harness verification (WebGL1, WebGL2 and WebGPU).
// Reads the harness-owned verification result in real time. No duplicate
// context/device, virtual-time WebGPU race, or fixed remote debugging port.
// Usage: node verify_webgpu.mjs <chromePath> <localHarnessUrl> [outFile]
import { spawn } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const [chromePath, url, outFile] = process.argv.slice(2);
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
let profile, chrome, ws;
let result = "BE_VERIFY: FAIL (verification did not run)";
let passed = false;
let nextId = 1;
const pending = new Map();

function harnessUrl(text) {
  const parsed = new URL(text);
  if (!["http:", "https:"].includes(parsed.protocol)) {
    throw new Error("Use an HTTP(S) Black Engine harness URL");
  }
  return parsed.href;
}

function send(method, params = {}) {
  return new Promise((resolve, reject) => {
    const id = nextId++;
    const timer = setTimeout(() => {
      pending.delete(id); reject(new Error("Browser response timed out: " + method));
    }, 5000);
    pending.set(id, message => {
      clearTimeout(timer);
      if (message.error) reject(new Error(message.error.message));
      else resolve(message.result);
    });
    ws.send(JSON.stringify({ id, method, params }));
  });
}

try {
  if (!chromePath || !url) throw new Error("usage: node verify_webgpu.mjs <chromePath> <localHarnessUrl> [outFile]");
  const harness = harnessUrl(url);
  profile = mkdtempSync(join(tmpdir(), "be-verify-"));
  chrome = spawn(chromePath, [
    "--headless=new", "--remote-debugging-port=0",
    "--no-first-run", "--no-default-browser-check",
    "--disable-background-networking", "--window-size=800,650",
    "--user-data-dir=" + profile, "about:blank"
  ], { stdio: "ignore" });
  let launchError;
  chrome.once("error", error => { launchError = error; });

  let socketUrl;
  for (let attempt = 0; attempt < 60; ++attempt) {
    if (launchError) throw launchError;
    if (chrome.exitCode !== null) throw new Error("Browser exited during startup");
    try {
      const port = Number(readFileSync(join(profile, "DevToolsActivePort"), "utf8").split(/\r?\n/)[0]);
      if (!Number.isInteger(port) || port <= 0 || port > 65535) throw new Error("Invalid port");
      const targets = await (await fetch("http://127.0.0.1:" + port + "/json/list", {
        signal: AbortSignal.timeout(1000)
      })).json();
      socketUrl = targets.find(t => t.type === "page")?.webSocketDebuggerUrl;
      if (socketUrl) break;
    } catch { /* Browser still starting. */ }
    await delay(200);
  }
  if (!socketUrl) throw new Error("Browser endpoint did not start");

  ws = new WebSocket(socketUrl);
  await Promise.race([
    new Promise((resolve, reject) => {
      ws.addEventListener("open", resolve, { once: true });
      ws.addEventListener("error", () => reject(new Error("Browser connection failed")), { once: true });
    }),
    delay(5000).then(() => { throw new Error("Browser connection timed out"); })
  ]);
  ws.addEventListener("message", event => {
    const message = JSON.parse(event.data);
    const callback = pending.get(message.id);
    if (callback) { pending.delete(message.id); callback(message); }
  });
  // Explicit metrics avoid host-window minimum sizes and allow the wide
  // viewport regression to be exercised without virtual-time scheduling.
  const viewport = process.env.BLACK_ENGINE_BROWSER_VERIFY_VIEWPORT ?? "320x200";
  const sizes = /^(\d{1,4})x(\d{1,4})$/.exec(viewport);
  if (!sizes || !Number(sizes[1]) || !Number(sizes[2]) ||
      Number(sizes[1]) > 4096 || Number(sizes[2]) > 4096) {
    throw new Error("Invalid verification viewport");
  }
  await send("Emulation.setDeviceMetricsOverride", {
    width: Number(sizes[1]), height: Number(sizes[2]),
    deviceScaleFactor: 1, mobile: false
  });
  await send("Page.navigate", { url: harness });
  async function waitForVerification(expected) {
    for (let attempt = 0; attempt < 100; ++attempt) {
      await delay(200);
      const evaluation = await send("Runtime.evaluate", {
        expression: "({ verification: document.getElementById('verify')?.textContent, status: document.getElementById('status')?.textContent })",
        returnByValue: true
      });
      const current = evaluation.result?.value;
      if (!current?.verification || current.verification === "BE_VERIFY: pending") continue;
      const message = current.verification + " | status=" + (current.status ?? "unavailable");
      if (current.verification.startsWith("BE_VERIFY: FAIL")) throw new Error(message);
      if (current.verification.startsWith("BE_VERIFY: PASS") &&
          current.status?.includes(" | " + expected + " | ") &&
          /\d+ frames rendered/.test(current.status)) return message;
    }
    throw new Error("harness verification timed out at " + expected);
  }
  const results = [await waitForVerification(viewport)];
  if (process.env.BLACK_ENGINE_BROWSER_VERIFY_RESIZE === "1") {
    // Verify a shrink and a grow on the SAME harness/device, not page reloads.
    for (const [width, height] of [[160, 120], [Number(sizes[1]), Number(sizes[2])]]) {
      const expected = width + "x" + height;
      await send("Emulation.setDeviceMetricsOverride", {
        width, height, deviceScaleFactor: 1, mobile: false
      });
      const check = await waitForVerification(expected);
      if (!check.includes("extent=" + expected) || !check.includes("secondPixel=")) {
        throw new Error("resize did not produce distinct fresh readbacks");
      }
      results.push(check);
    }
  }
  passed = true;
  result = results.join("\n");
} catch (error) {
  passed = false;
  result = "BE_VERIFY: FAIL (" + error.message + ")";
} finally {
  if (ws) { try { ws.close(); } catch {} }
  if (chrome && chrome.exitCode === null) {
    const closed = new Promise(resolve => chrome.once("close", resolve));
    chrome.kill();
    await Promise.race([closed, delay(3000)]);
  }
  if (profile) {
    try { rmSync(profile, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 }); }
    catch { console.warn("Disposable browser profile cleanup deferred"); }
  }
}
console.log(result);
if (outFile) writeFileSync(outFile, result + "\n");
process.exitCode = passed ? 0 : 1;
