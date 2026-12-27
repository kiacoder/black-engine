// Black Engine browser harness verification (WebGL1, WebGL2 and WebGPU).
// Reads the harness-owned verification result in real time. No duplicate
// context/device, virtual-time WebGPU race, or fixed remote debugging port.
// Usage: node verify_webgpu.mjs <chromePath> <localHarnessUrl> [outFile]
import { spawn } from "node:child_process";
import assert from "node:assert/strict";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const [chromePath, url, outFile] = process.argv.slice(2);
const delay = ms => new Promise(resolve => setTimeout(resolve, ms));
let profile, chrome, ws;
let result = "BE_VERIFY: FAIL (verification did not run)";
let passed = false;
let unavailable = false;
let nextId = 1;
const pending = new Map();

function harnessUrl(text) {
  const parsed = new URL(text);
  if (!["http:", "https:"].includes(parsed.protocol)) {
    throw new Error("Use an HTTP(S) Black Engine harness URL");
  }
  return parsed.href;
}

// CDP can send unsolicited notifications as well as command responses.
// Only settle a locally created request, and only for its exact numeric ID.
// Iterate the internal records rather than using a wire-provided value to
// select a callable. The settlement methods below are fixed, not dispatched
// by a name supplied in the browser response.
function dispatchResponse(data, requests) {
  if (typeof data !== "string") return false;
  let message;
  try { message = JSON.parse(data); }
  catch { return false; }
  if (!message || typeof message !== "object" || Array.isArray(message) ||
      !Object.hasOwn(message, "id") || !Number.isSafeInteger(message.id) ||
      message.id <= 0) return false;

  for (const [id, request] of requests) {
    if (id !== message.id) continue;
    requests.delete(id);
    clearTimeout(request.timer);
    if (Object.hasOwn(message, "error") && message.error != null) {
      const detail = message.error;
      request.reject(new Error(typeof detail?.message === "string"
        ? detail.message : "Malformed browser error response"));
    } else if (Object.hasOwn(message, "result")) {
      request.resolve(message.result);
    } else {
      request.reject(new Error("Malformed browser response"));
    }
    return true;
  }
  return false;
}

function send(method, params = {}) {
  return new Promise((resolve, reject) => {
    const id = nextId++;
    const timer = setTimeout(() => {
      pending.delete(id); reject(new Error("Browser response timed out: " + method));
    }, 5000);
    pending.set(id, { resolve, reject, timer });
    try { ws.send(JSON.stringify({ id, method, params })); }
    catch (error) {
      pending.delete(id);
      clearTimeout(timer);
      reject(error);
    }
  });
}

async function selfTestDispatch() {
  const requests = new Map();
  function track(id) {
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error("Test timed out")), 1000);
      requests.set(id, { resolve, reject, timer });
    });
  }
  const first = track(1);
  const second = track(2);
  const secondRejected = assert.rejects(second, /Command failed/);
  assert.equal(dispatchResponse("not JSON", requests), false);
  assert.equal(dispatchResponse(JSON.stringify({ method: "Page.loadEventFired" }), requests), false);
  assert.equal(dispatchResponse(JSON.stringify({ id: "1", result: {} }), requests), false);
  assert.equal(dispatchResponse(JSON.stringify({ id: 3, result: {} }), requests), false);
  assert.equal(requests.size, 2);
  assert.equal(dispatchResponse(JSON.stringify({ id: 2, error: { message: "Command failed" } }), requests), true);
  await secondRejected;
  assert.equal(dispatchResponse(JSON.stringify({ id: 1, result: { value: 42 } }), requests), true);
  assert.deepEqual(await first, { value: 42 });
  assert.equal(dispatchResponse(JSON.stringify({ id: 1, result: {} }), requests), false);
  const malformed = assert.rejects(track(4), /Malformed browser response/);
  assert.equal(dispatchResponse(JSON.stringify({ id: 4 }), requests), true);
  await malformed;
  assert.equal(requests.size, 0);
  console.log("Browser response dispatch self-test passed");
}

if (chromePath === "--self-test-dispatch" && !url) {
  await selfTestDispatch();
} else {
try {
  if (!chromePath || !url) throw new Error("usage: node verify_webgpu.mjs <chromePath> <localHarnessUrl> [outFile]");
  const harness = new URL(harnessUrl(url));
  if (process.env.BLACK_ENGINE_BROWSER_VERIFY_BACKEND === "WebGPU") harness.searchParams.set("verifyCapture","1");
  const drawProbe = process.env.BLACK_ENGINE_BROWSER_VERIFY_DRAWS === "1";
  if (drawProbe) harness.searchParams.set("drawPages", "1");
  const pendingInputProbe = process.env.BLACK_ENGINE_BROWSER_VERIFY_PENDING_INPUT === "1";
  if (pendingInputProbe) harness.searchParams.set("pendingInput", "1");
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
  // Busy hosted runners may take longer than the old ~12-second endpoint
  // window. Bound startup separately; real render checks remain strict.
  const startupDeadline = Date.now() + 30000;
  while (Date.now() < startupDeadline) {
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
    dispatchResponse(event.data, pending);
  });
  if (process.env.BLACK_ENGINE_BROWSER_PROBE_WEBGPU === "1") {
    await send("Page.navigate", { url: harness.href });
    let capability;
    for (let attempt = 0; attempt < 50; ++attempt) {
      await delay(100);
      const response = await send("Runtime.evaluate", {
        expression: 'location.href === ' + JSON.stringify(harness.href) +
          ' && document.readyState === "complete" ? ({ secure: isSecureContext, api: !!navigator.gpu }) : null',
        returnByValue: true
      });
      if (response.exceptionDetails) throw new Error("WebGPU capability probe threw");
      capability = response.result?.value;
      if (capability) break;
    }
    if (!capability?.secure) throw new Error("WebGPU capability probe did not reach secure loopback");
    if (capability.api) {
      const adapter = await send("Runtime.evaluate", {
        expression: "navigator.gpu.requestAdapter().then(adapter => !!adapter)",
        awaitPromise: true, returnByValue: true
      });
      if (adapter.exceptionDetails || typeof adapter.result?.value !== "boolean") {
        throw new Error("WebGPU adapter capability probe failed");
      }
      unavailable = !adapter.result.value;
    } else {
      unavailable = true;
    }
    passed = !unavailable;
    result = unavailable
      ? "BE_CAPABILITY: UNAVAILABLE (" + (capability.api ? "no adapter" : "navigator.gpu absent") + ")"
      : "BE_CAPABILITY: AVAILABLE (adapter found; rendering not yet tested)";
  } else {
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
  await send("Page.navigate", { url: harness.href });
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
  const expectedBackend = process.env.BLACK_ENGINE_BROWSER_VERIFY_BACKEND;
  async function checkBackend(check) {
    if (expectedBackend && !check.includes("status=Black Engine [" + expectedBackend + "] |")) {
      throw new Error("Wrong backend: expected " + expectedBackend + "; " + check);
    }
    return check;
  }
  async function checkPendingInput() {
    // The test page dispatches synthetic input precisely on the initial
    // pending copy. Wait for the real production drain, then prove a second
    // request can be started and completed through the same ABI.
    let status;
    for (let attempt=0;attempt<100;++attempt) {
      await delay(100);
      const probe = await send("Runtime.evaluate", {
        expression: '({verification:document.getElementById("verify")?.textContent,drained:document.getElementById("verify")?.dataset.pendingReadbackDrained,status:document.getElementById("status")?.textContent})',
        returnByValue:true
      });
      const value = probe.result?.value;
      if (value?.verification?.startsWith("BE_VERIFY: FAIL")) throw new Error(value.verification);
      if (value?.drained === "1" && value.verification.startsWith("BE_VERIFY: SKIP") &&
          value.status?.includes(" | " + viewport + " | ")) { status=value.status;break; }
    }
    if (!status) throw new Error("interactive pending readback did not drain");
    const pixel = async () => (await send("Runtime.evaluate", {
      expression: "window.__be._BE_ReadPixel(0,0)",returnByValue:true
    })).result?.value;
    if (await pixel() !== -1) throw new Error("fresh clear pixel copy did not begin");
    let rgba = -1;
    for (let attempt=0;attempt<100;++attempt) {
      await delay(50); rgba=await pixel();
      if (rgba !== -1) break;
    }
    const error = (await send("Runtime.evaluate", {
      expression: "window.__be._BE_DeviceError()",returnByValue:true
    })).result?.value;
    if (rgba !== 0x06090eff || error !== 0) throw new Error("fresh clear readback after input failed");
    return "BE_VERIFY: PASS | input during pending copy drained it; fresh clear pixel=6,9,14,255 | deviceErrors=0 | status=" + status;
  }
  const results = [await checkBackend(pendingInputProbe ? await checkPendingInput() : await waitForVerification(viewport))];
  if (process.env.BLACK_ENGINE_BROWSER_VERIFY_COLLAPSE === "1") {
    // Collapse the isolated page canvas without resizing the browser or
    // destroying its context. Retain the last valid buffer and pause frames.
    const collapsed = await send("Runtime.evaluate", {
      expression: '(() => {const c=document.getElementById("be-canvas");const old={width:c.width,height:c.height,display:c.style.display};c.style.display="none";return old;})()',
      returnByValue: true
    });
    const old = collapsed.result?.value;
    if (!old || !old.width || !old.height) throw new Error("collapse probe missing canvas");
    const inspect = async () => (await send("Runtime.evaluate", {
      expression: '(() => {const c=document.getElementById("be-canvas");return {width:c.width,height:c.height,clientWidth:c.clientWidth,clientHeight:c.clientHeight,status:document.getElementById("status").textContent};})()', returnByValue:true
    })).result?.value;
    await delay(150);
    const before = await inspect();
    await delay(250);
    const after = await inspect();
    if (!before || !after || before.clientWidth || before.clientHeight ||
        after.width !== old.width || after.height !== old.height ||
        before.width !== old.width || before.height !== old.height ||
        before.status !== after.status) {
      throw new Error("collapsed canvas lost its valid extent or kept rendering");
    }
    await send("Runtime.evaluate", {
      expression: "document.getElementById('be-canvas').style.display = " + JSON.stringify(old.display),
      returnByValue: true
    });
    results.push("BE_VERIFY: PASS | collapsed canvas retained valid extent and paused frames");
  }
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
      results.push(await checkBackend(check));
    }
  }
  if (drawProbe && results.some(check => {
    const marker = /marker=(\d+),(\d+),(\d+)/.exec(check);
    return !marker || Number(marker[1]) > 45 || Number(marker[2]) < 200 ||
      Number(marker[3]) > 45 || !(Number(/draws=(\d+)/.exec(check)?.[1]) >= 33);
  })) {
    throw new Error("draw page marker or draw-count proof missing");
  }
  if (expectedBackend === "WebGL 1.0" || expectedBackend === "WebGL 2.0") {
    // Instrument only this isolated test task: actual WASM calls must issue
    // frames without a synchronous finish. WebGL2 must create and poll real
    // GPU sync markers; WebGL1 must not attempt unsupported sync calls.
    const response = await send("Runtime.evaluate", {
      expression: '(() => {const two=' + JSON.stringify(expectedBackend === "WebGL 2.0") + ';const p=(two?WebGL2RenderingContext:WebGLRenderingContext).prototype;const counts={finish:0,fenceSync:0,clientWaitSync:0};const installed=[];try{for(const name of Object.keys(counts)){if(typeof p[name]!=="function")continue;const own=Object.getOwnPropertyDescriptor(p,name),original=p[name];Object.defineProperty(p,name,{configurable:true,writable:true,value:function(...args){counts[name]++;return original.apply(this,args);}});installed.push([name,own]);}const m=window.__be;const frame=()=>Number(/(\\d+) frames rendered/.exec(m.UTF8ToString(m._BE_Status()))?.[1]);const before=frame(),waitBefore=m._BE_VerifyGLExplicitFinishes()>>>0;m._BE_Frame(0);m._BE_Frame(0);m._BE_Frame(0);return {counts,before,after:frame(),error:m._BE_GlError(),explicit:((m._BE_VerifyGLExplicitFinishes()>>>0)-waitBefore)>>>0,instanced:m._BE_VerifyRendererInstancing()};}finally{for(const [name,own] of installed){if(own)Object.defineProperty(p,name,own);else delete p[name];}}})()',
      returnByValue:true
    });
    const checked=response.result?.value;
    if (!checked || !Number.isInteger(checked.before) || checked.after!==checked.before+3 || checked.error!==0 || checked.counts.finish!==checked.explicit ||
        (expectedBackend==="WebGL 2.0" && (checked.counts.fenceSync<3 || checked.counts.clientWaitSync<1 || checked.instanced!==1)) ||
        (expectedBackend==="WebGL 1.0" && (checked.counts.fenceSync!==0 || checked.counts.clientWaitSync!==0 || checked.explicit!==0 || checked.instanced!==0)))
      throw new Error("GL completion instrumentation failed: "+JSON.stringify(response));
    results.push("BE_VERIFY: PASS | three real GL frames, zero non-explicit glFinish calls, explicit waits="+checked.explicit+", sync markers="+checked.counts.fenceSync+", nonblocking polls="+checked.counts.clientWaitSync+", renderer instancing="+checked.instanced);
    const updates=await send("Runtime.evaluate",{
      expression: '(() => {const two='+JSON.stringify(expectedBackend==="WebGL 2.0")+';const m=window.__be,c=document.getElementById("be-canvas"),p=two?WebGL2RenderingContext.prototype:WebGLRenderingContext.prototype;const pixels=()=>[0,.25,.35,.5,.65,.75].map(x=>m._BE_ReadPixel(Math.min(c.width-1,Math.floor(c.width*x)),Math.floor(c.height*.5)));m._BE_Frame(0);const before=pixels();let uniform=null,probeFinishes=0;const own=Object.getOwnPropertyDescriptor(p,"bufferSubData"),original=p.bufferSubData,finishOwn=Object.getOwnPropertyDescriptor(p,"finish"),finish=p.finish;let probe;try{Object.defineProperty(p,"finish",{configurable:true,writable:true,value:function(...args){probeFinishes++;return finish.apply(this,args);}});Object.defineProperty(p,"bufferSubData",{configurable:true,writable:true,value:function(target,offset,...args){const result=original.call(this,target,offset,...args);if(two&&target===this.UNIFORM_BUFFER&&offset===3){const actual=new Uint8Array(15);this.getBufferSubData(target,0,actual);uniform=Array.from(actual);}return result;}});probe=m._BE_VerifyGLBufferUpdates();}finally{if(own)Object.defineProperty(p,"bufferSubData",own);else delete p.bufferSubData;if(finishOwn)Object.defineProperty(p,"finish",finishOwn);else delete p.finish;}const probeError=m._BE_GlError();m._BE_Frame(0);const after=pixels();return {probe,probeError,probeFinishes,error:m._BE_GlError(),before,after,uniform,status:m.UTF8ToString(m._BE_Status()),instanced:m._BE_VerifyRendererInstancing()};})()',
      returnByValue:true
    });
    const u=updates.result?.value;
    if(!u||u.probe!==1||u.probeError!==0||u.probeFinishes!==0||u.error!==0||!u.status?.includes("frames rendered")||
       JSON.stringify(u.before)!==JSON.stringify(u.after)||
       (expectedBackend==="WebGL 2.0" && (u.instanced!==1||JSON.stringify(u.uniform)!==JSON.stringify([0,1,2,71,72,73,74,75,8,9,10,11,12,13,14])))||
       (expectedBackend==="WebGL 1.0" && (u.instanced!==0||u.uniform!==null)))
      throw new Error("GL buffer update pixel/binding/readback probe failed: "+JSON.stringify(updates));
    results.push("BE_VERIFY: PASS | real GL buffer updates: zero-index clear, byte-index red triangle, dynamic-vertex green triangle, rejected invalid update, preserved bindings and recovered original pixels, zero RHI probe glFinish calls"+(expectedBackend==="WebGL 2.0"?"; exact 15-byte uniform readback; actual firstInstance 1/3 multi-run pixels, bad range/stride/stale handle rejection and direct draw after unbind":"; rejected R32 index above 65535"));
  }
  if (expectedBackend === "WebGPU") {
    const auto=await send("Runtime.evaluate",{expression:'({instanced:window.__be._BE_VerifyRendererInstancing(),draws:window.__be._BE_DrawCount(),error:window.__be._BE_DeviceError()})',returnByValue:true});
    const automatic=auto.result?.value;
    if(!automatic||automatic.instanced!==1||automatic.error!==0||
       (!drawProbe&&automatic.draws!==1))
      throw new Error("actual WebGPU renderer automatic instancing not active: "+JSON.stringify(auto));
    results.push("BE_VERIFY: PASS | actual WebGPU renderer automatic instancing, draws="+automatic.draws);
    const start = await send("Runtime.evaluate", {
      expression: "window.__be._BE_VerifyQueueSignalStart()", returnByValue:true
    });
    const ordinal = start.result?.value;
    if (!Number.isInteger(ordinal) || ordinal <= 0) throw new Error("actual WebGPU RHI Signal probe did not issue an ordinal");
    let completed = false;
    for (let attempt=0;attempt<50;++attempt) {
      await delay(50);
      const poll=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyQueueSignalPoll()",returnByValue:true});
      if (poll.result?.value === 1) { completed=true; break; }
      if (poll.result?.value !== 0) throw new Error("actual WebGPU Signal completion/retirement failed");
    }
    let retired=false;
    for(let attempt=0;attempt<50;++attempt) {
      await delay(50);
      const poll=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyQueueSignalRetired()",returnByValue:true});
      if(poll.result?.value===1){retired=true;break;}
      if(poll.result?.value!==0)throw new Error("actual WebGPU live resource retirement probe invalid");
    }
    const error=await send("Runtime.evaluate",{expression:"window.__be._BE_DeviceError()",returnByValue:true});
    if(!completed || !retired || error.result?.value!==0) throw new Error("WebGPU Signal did not complete cleanly");
    const started=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyInstanceStreamStart()",returnByValue:true});
    if(started.result?.value!==1)throw new Error("actual WebGPU instance stream probe did not start");
    let instancePixels=false,instanceRetired=false;
    for(let i=0;i<60;++i){
      await delay(50);
      const poll=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyInstanceStreamPoll()",returnByValue:true});
      if(poll.result?.value===1){instancePixels=true;break;}
      if(poll.result?.value!==0)throw new Error("actual WebGPU instance pixels/pipeline failed");
    }
    for(let i=0;i<60&&instancePixels;++i){
      await delay(50);
      const poll=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyInstanceStreamRetired()",returnByValue:true});
      if(poll.result?.value===1){instanceRetired=true;break;}
      if(poll.result?.value!==0)throw new Error("actual WebGPU instance resources failed retirement");
    }
    const instanceErrors=await send("Runtime.evaluate",{expression:"window.__be._BE_DeviceError()",returnByValue:true});
    if(!instancePixels||!instanceRetired||instanceErrors.result?.value!==0)
      throw new Error("actual WebGPU instance stream not qualified");
    results.push("BE_VERIFY: PASS | actual WebGPU firstInstance 1/3 offscreen pixels after pre-use queue write with prior frame in flight, late-write/range/stale refusal, zero live probe objects and surface retired");
    const compute=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyStorageComputeStart()",returnByValue:true});
    if(compute.result?.value!==1)throw new Error("actual WebGPU storage compute did not start");
    for(const name of ["Poll","Retired"]){
      let done=false;
      for(let i=0;i<60;++i){
        await delay(50);
        const probe=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyStorageCompute"+name+"()",returnByValue:true});
        if(probe.result?.value===1){done=true;break;}
        if(probe.result?.value!==0)throw new Error("actual WebGPU storage compute "+name+" failed");
      }
      if(!done)throw new Error("actual WebGPU storage compute "+name+" timed out");
    }
    const computeErrors=await send("Runtime.evaluate",{expression:"window.__be._BE_DeviceError()",returnByValue:true});
    if(computeErrors.result?.value!==0)throw new Error("WebGPU compute device errors");
    results.push("BE_VERIFY: PASS | actual WebGPU two uniform-driven storage compute dispatches, GPU buffer copy, 80 exact async readback bytes including 16-byte sentinel, immutable bindings, stale/range/alias refusal, zero live probe objects");
    const indirect=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyIndirectComputeDrawStart()",returnByValue:true});
    if(indirect.result?.value!==1)throw new Error("actual WebGPU indirect compute/draw probe did not start");
    for(const name of ["Poll","Retired"]){
      let done=false;
      for(let i=0;i<60;++i){
        await delay(50);
        const probe=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyIndirectComputeDraw"+name+"()",returnByValue:true});
        if(probe.result?.value===1){done=true;break;}
        if(probe.result?.value!==0)throw new Error("actual WebGPU indirect "+name+" failed");
      }
      if(!done)throw new Error("actual WebGPU indirect "+name+" timed out");
    }
    const indirectErrors=await send("Runtime.evaluate",{expression:"window.__be._BE_DeviceError()",returnByValue:true});
    if(indirectErrors.result?.value!==0)throw new Error("WebGPU indirect device errors");
    results.push("BE_VERIFY: PASS | actual GPU-generated indirect dispatch and 4 indexed indirect records in one mixed encoder, 3 green/1 clear exact pixels, argument-state/range/stride refusal, all resources retired");
    const sampled=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifySampledComputeStart()",returnByValue:true});
    if(sampled.result?.value!==1)throw new Error("actual WebGPU sampled compute did not start");
    for(const name of ["Poll","Retired"]){
      let done=false;
      for(let i=0;i<60;++i){
        await delay(50);
        const probe=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifySampledCompute"+name+"()",returnByValue:true});
        if(probe.result?.value===1){done=true;break;}
        if(probe.result?.value!==0)throw new Error("actual WebGPU sampled compute "+name+" failed");
      }
      if(!done)throw new Error("actual WebGPU sampled compute "+name+" timed out");
    }
    const sampledErrors=await send("Runtime.evaluate",{expression:"window.__be._BE_DeviceError()",returnByValue:true});
    if(sampledErrors.result?.value!==0)throw new Error("WebGPU sampled compute device errors");
    results.push("BE_VERIFY: PASS | actual WebGPU odd-width RGBA8 and SRGB mip uploads, samplerless textureLoad, 14 exact GPU uint32 texels, all resources retired");
    const textured=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyTexturedPreviewStart()",returnByValue:true});
    if(textured.result?.value!==1)throw new Error("actual WebGPU textured preview did not start");
    for(const name of ["Poll","Retired"]){
      let done=false;
      for(let i=0;i<60;++i){
        await delay(50);
        const probe=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyTexturedPreview"+name+"()",returnByValue:true});
        if(probe.result?.value===1){done=true;break;}
        if(probe.result?.value!==0)throw new Error("actual WebGPU textured preview "+name+" failed");
      }
      if(!done)throw new Error("actual WebGPU textured preview "+name+" timed out");
    }
    const texturedErrors=await send("Runtime.evaluate",{expression:"window.__be._BE_DeviceError()",returnByValue:true});
    if(texturedErrors.result?.value!==0)throw new Error("WebGPU textured preview device errors");
    results.push("BE_VERIFY: PASS | actual four textured draw pixels, linear/sRGB, bilinear filtering, mip selection, alternating binding snapshots, all resources retired");


    results.push("BE_VERIFY: PASS | actual RHI Signal ordinal="+ordinal+" completed with exact 16-byte real GPU readback after aligned, unaligned and overlapping updates, zero surviving probe resources and validated independent WGSL stage pipeline");
    const capture = await send("Runtime.evaluate", {
      expression: '(() => {const m=window.__be, format=m._BE_WGPU_GetCanvasFormat(), preferred=navigator.gpu.getPreferredCanvasFormat();const before=m._BE_VerificationSnapshotCopies();const off=m._BE_SetVerificationCapture(0);m._BE_Frame(0);m._BE_Frame(0);const disabled=m._BE_VerificationSnapshotCopies();const noRead=m._BE_ReadPixel(0,0);const on=m._BE_SetVerificationCapture(1);m._BE_Frame(0);return {format,preferred,before,disabled,after:m._BE_VerificationSnapshotCopies(),off,on,noRead};})()',
      returnByValue:true
    });
    const cv=capture.result?.value;
    if(!cv||cv.format!==cv.preferred||!["rgba8unorm","bgra8unorm"].includes(cv.format)||
       cv.off!==1||cv.on!==1||cv.disabled!==cv.before||cv.after!==cv.disabled+1||cv.noRead!==-2)
      throw new Error("preferred canvas / opt-in snapshot regression: "+JSON.stringify(cv));
    const read=async()=> (await send("Runtime.evaluate",{expression:"window.__be._BE_ReadPixel(0,0)",returnByValue:true})).result?.value;
    if(await read()!==-1)throw new Error("re-enabled verification pixel did not start");
    let clear=-1;
    for(let attempt=0;attempt<50;++attempt) {
      await delay(50);clear=await read();if(clear!==-1)break;
    }
    if(clear!==0x06090eff)throw new Error("preferred format RGBA readback mismatch: "+clear);
    results.push("BE_VERIFY: PASS | preferred "+cv.format+", zero snapshots across two play frames, opt-in capture restored exact RGBA clear pixel");

    // Exercise every ring slot plus reuse, with a real scene transform edit
    // and exact framebuffer evidence. The normal two cubes share one mesh.
    // The draw-page and interactive-pending scenarios have different samples.
    if(!drawProbe&&!pendingInputProbe){
      const xy=/pixel\((\d+),(\d+)\)=/.exec(results[0]);
      if(!xy)throw new Error("renderer instance transform sample coordinates missing");
      const x=Number(xy[1]),y=Number(xy[2]);
      const pixel=async()=>{
        const query=async()=> (await send("Runtime.evaluate",{expression:"window.__be._BE_ReadPixel("+x+","+y+")",returnByValue:true})).result?.value;
        if(await query()!==-1)throw new Error("dirty instance pixel request did not start");
        for(let i=0;i<60;++i){await delay(50);const rgba=await query();if(rgba!==-1)return rgba;}
        throw new Error("dirty instance pixel readback timed out");
      };
      const move=async phase=>(await send("Runtime.evaluate",{
        expression:'(() => {const m=window.__be;if(m._BE_VerifyRendererMoveInstance('+phase+')!==1)return null;const uploads=[],instancing=[];for(let i=0;i<4;i++){m._BE_Frame(0);uploads.push(m._BE_VerifyRendererInstanceUpdateBytes());instancing.push(m._BE_VerifyRendererInstancing());}return {uploads,instancing,draws:m._BE_DrawCount(),error:m._BE_DeviceError(),status:m.UTF8ToString(m._BE_Status())};})()',returnByValue:true
      })).result?.value;
      const good=u=>u&&u.error===0&&u.draws===1&&u.status?.includes("frames rendered")&&
        u.instancing.every(v=>v===1)&&u.uploads.slice(0,3).every(v=>v>=64)&&u.uploads[3]===0;
      const before=await pixel();
      if(before<0||before===0x06090eff)throw new Error("original renderer instance sample was not geometry");
      let moved,restored,removed,after;
      try{
        moved=await move(1);
        if(!good(moved))throw new Error("dirty instance upload or slot reuse failed: "+JSON.stringify(moved));
        removed=await pixel();
        if(removed!==0x06090eff)throw new Error("moved renderer instance did not clear original pixel: "+removed);
      }finally{
        restored=await move(0);
      }
      if(!good(restored))throw new Error("restored instance slot reuse failed: "+JSON.stringify(restored));
      after=await pixel();
      if(after!==before)throw new Error("restored renderer instance pixel did not match exactly: "+before+" / "+after);
      results.push("BE_VERIFY: PASS | automatic WebGPU dirty instances: three slot uploads "+moved.uploads.join(",")+
        ", restored "+restored.uploads.join(",")+", original pixel cleared and exactly restored, one draw");
    }

  }
  if (process.env.BLACK_ENGINE_BROWSER_VERIFY_INPUT === "1") {
    const hostGuard = await send("Runtime.evaluate", {
      expression: `(() => {
        const m=window.__be;
        const pos=()=>[0,1,2].map(axis=>m._BE_CameraCoordinate(axis));
        const status=()=>m.UTF8ToString(m._BE_Status());
        const rejected=[[-1,200],[320,0],[2147483647,200]].map(([w,h])=>
          m._BE_Init(w,h)===0&&status().includes("invalid initial surface extent"));
        const before=pos();m._BE_Key(87,1);
        const invalid=[-0.05,NaN,Infinity,-Infinity].map(dt=>{
          m._BE_Frame(dt);
          return status().includes("invalid frame timestep")&&pos().every((v,i)=>v===before[i]);
        });
        m._BE_Key(87,0);m._BE_Frame(0);
        const recovered=status().includes(" | ${viewport} | ")&&/frames rendered/.test(status());
        return {rejected,invalid,recovered,position:pos(),before};
      })()`,returnByValue:true
    });
    const guard=hostGuard.result?.value;
    if(!guard || !guard.rejected.every(Boolean) || !guard.invalid.every(Boolean) ||
       !guard.recovered || !guard.position.every((v,i)=>v===guard.before[i]))
      throw new Error("signed extent/timestep guard failed: "+JSON.stringify(guard));
    results.push("BE_VERIFY: PASS | three invalid initial extents, four invalid timesteps, unchanged camera and recovered frame");
    // Use synthetic page events: never send a real browser-close shortcut.
    // Read the engine's own camera coordinates before and after each step.
    const input = await send("Runtime.evaluate", {
      expression: `(() => {
        const m = window.__be;
        if (!m || !m._BE_CameraCoordinate) throw new Error("camera diagnostic unavailable");
        const pos = () => [0,1,2].map(axis => m._BE_CameraCoordinate(axis));
        const key = (type, code, extra = {}) => !window.dispatchEvent(
          new KeyboardEvent(type, {code, bubbles:true, cancelable:true, ...extra}));
        const step = () => { for (let i=0;i<4;i++) m._BE_Frame(0.05); };
        const before = pos();
        const qHandled = key("keydown","KeyQ");
        const wHandled = key("keydown","KeyW");
        step();
        const flying = pos();
        window.dispatchEvent(new Event("blur"));
        step();
        const blurred = pos();
        const shortcutHandled = key("keydown","KeyW",{ctrlKey:true});
        step();
        const shortcut = pos();
        key("keyup","KeyW",{ctrlKey:true});
        const spaceHandled = key("keydown","Space");
        step();
        const ascending = pos();
        key("keyup","Space");
        step();
        const released = pos();
        return {before,flying,blurred,shortcut,ascending,released,
          qHandled,wHandled,shortcutHandled,spaceHandled};
      })()`,
      returnByValue: true
    });
    if (input.exceptionDetails) throw new Error("browser input regression threw an exception");
    const v = input.result?.value;
    const near = (a,b) => Math.abs(a-b) < 0.01;
    const same = (a,b) => a.every((value,i) => near(value,b[i]));
    const diagonal = 0.6 / Math.sqrt(2);
    if (!v || !v.qHandled || !v.wHandled || !v.spaceHandled || v.shortcutHandled ||
        !near(v.flying[0],v.before[0]) ||
        !near(v.before[1]-v.flying[1],diagonal) ||
        !near(v.before[2]-v.flying[2],diagonal) ||
        !same(v.flying,v.blurred) || !same(v.blurred,v.shortcut) ||
        !near(v.ascending[1]-v.shortcut[1],0.6) ||
        !near(v.ascending[0],v.shortcut[0]) || !near(v.ascending[2],v.shortcut[2]) ||
        !same(v.ascending,v.released)) {
      throw new Error("movement/release assertion failed: " + JSON.stringify(v));
    }
    await delay(200);
    const errors = await send("Runtime.evaluate", {
      expression: "(window.__be._BE_DeviceError || window.__be._BE_GlError)()",
      returnByValue: true
    });
    if (errors.result?.value !== 0) throw new Error("input movement produced a graphics error");
    results.push("BE_VERIFY: PASS | Q+W diagonal movement, Space ascent, zero drift after blur/keyup, modified browser shortcut not intercepted");
    if (process.env.BLACK_ENGINE_BROWSER_VERIFY_COLLAPSE === "1") {
      // The renderer must still run after camera movement; the fixed sample
      // diagnostic is no longer applicable and must not report a false fail.
      await send("Emulation.setDeviceMetricsOverride", {
        width:300,height:190,deviceScaleFactor:1,mobile:false
      });
      let ok = false;
      for (let attempt=0;attempt<50;++attempt) {
        await delay(100);
        const probe = await send("Runtime.evaluate", {
          expression: '({status:document.getElementById("status").textContent,verification:document.getElementById("verify").textContent,err:(window.__be._BE_DeviceError || window.__be._BE_GlError)()})',
          returnByValue:true
        });
        const value = probe.result?.value;
        if (value?.status.includes(" | 300x190 | ") && value.verification.startsWith("BE_VERIFY: SKIP") && value.err === 0) { ok=true;break; }
      }
      if (!ok) throw new Error("interactive camera resize did not render or incorrectly verified fixed sample pixels");
      results.push("BE_VERIFY: PASS | interactive camera resize rendered without false sample failure");
    }
  }
  if (process.env.BLACK_ENGINE_BROWSER_VERIFY_SHADER_DIAGNOSTICS === "1") {
    const start = await send("Runtime.evaluate", {
      expression: "({ before: window.__be._BE_WGPU_ShaderDiagnosticCount(), started: window.__be._BE_VerifyShaderDiagnostics() })",
      returnByValue: true
    });
    const baseline = start.result?.value;
    if (!baseline || !Number.isInteger(baseline.started) || baseline.started <= 0) throw new Error("shader diagnostic probe did not start");
    let diagnostic = "";
    for (let attempt = 0; attempt < 50; ++attempt) {
      await delay(100);
      const poll = await send("Runtime.evaluate", {
        expression: "({ count: window.__be._BE_WGPU_ShaderDiagnosticCount(), text: window.__be._BE_WGPU_GetLastShaderDiagnostic() })",
        returnByValue: true
      });
      const value = poll.result?.value;
      if (value && value.count > baseline.before) { diagnostic = value.text; break; }
    }
    if (!diagnostic.startsWith("WGSL compile error:") || !/line \d+, column \d+/.test(diagnostic) ||
        !diagnostic.includes("[shader module "+baseline.started+"]")) {
      throw new Error("expected module-specific shader compilation diagnostic not observed: " + diagnostic);
    }
    const settled=await send("Runtime.evaluate",{expression:"window.__be._BE_VerifyShaderDiagnosticPoll()",returnByValue:true});
    if(settled.result?.value!==1)throw new Error("failed shader module was not explicitly rejected by pipeline creation");
    results.push("BE_VERIFY: PASS | intentional invalid-shader diagnostic and failed module pipeline rejection: " + diagnostic);
  }
  passed = true;
  result = results.join("\n");
  }
} catch (error) {
  passed = false;
  unavailable = false;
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
process.exitCode = unavailable ? 77 : (passed ? 0 : 1);
}
