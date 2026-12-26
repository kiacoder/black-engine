// Deterministic host-side WebGPU shim regressions; no browser or GPU needed.
// Complements verify_webgpu.mjs, which exercises real rendering and resize.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";

const lib = {};
const host = {
  LibraryManager: { library: lib },
  mergeInto: (dst, src) => Object.assign(dst, src),
  GPUTextureUsage: { COPY_SRC: 1, COPY_DST: 2 },
  GPUBufferUsage: { COPY_DST: 1, MAP_READ: 2 },
  GPUMapMode: { READ: 1 },
  Uint8Array, Promise, Math, TextEncoder, TextDecoder,
  HEAPU8: new Uint8Array(64), HEAPF32: new Float32Array(16),
};
vm.createContext(host);
vm.runInContext(readFileSync(new URL("./webgpu_shim.js", import.meta.url), "utf8"), host);
// Emscripten 4.0.9 needs explicit library dependencies to emit the state
// shared by these functions. Do not rely on newer toolchain auto-discovery.
for (const name of Object.keys(lib).filter(key => key.startsWith("BE_WGPU_") && typeof lib[key] === "function")) {
  assert.ok(lib[name + "__deps"]?.includes("$BE_WGPU"), name + " requires explicit shim state dependency");
}
const state = lib.$BE_WGPU;
host.BE_WGPU = state;
// Pure numeric span-policy tests: no large heap allocation. Wasm32 JS i32
// values and the same unsigned values must represent identical byte indices.
const signedBoundary = state.checkedRange(-2147483648, 16, 4294967296, 4);
const unsignedBoundary = state.checkedRange(2147483648, 16, 4294967296, 4);
assert.equal(signedBoundary.start, unsignedBoundary.start);
assert.equal(signedBoundary.end, 2147483664);
assert.equal(state.checkedRange(-16, 16, 4294967296, 4).end, 4294967296);
assert.equal(state.checkedRange(8, 16, 24, 4).end, 24);
assert.equal(state.checkedRange(9, 4, 24, 4), null);
assert.equal(state.checkedRange(8, 20, 24, 4), null);
assert.equal(state.checkedRange(8, 4, 4, 4), null);
assert.equal(state.checkedRange(0, 4, 24, 4), null);
let bytes = new Uint8Array(4), oldDestroyed = false, completeQueue;
const old = { destroy() { oldDestroyed = true; } };
state.ready = 1;
state.canvas = { width: 320, height: 200 };
state.context = {};
state.snapshot = old;
state.snapshotW = 320;
state.snapshotH = 200;
state.snapshotReady = true;
state.device = {
  limits: { maxTextureDimension2D: 4096 },
  queue: {
    submit() {},
    onSubmittedWorkDone() { return new Promise(resolve => { completeQueue = resolve; }); },
  },
  createTexture(desc) {
    return { width: desc.size[0], height: desc.size[1], destroy() {} };
  },
  createBuffer() {
    return {
      mapAsync() { return Promise.resolve(); },
      getMappedRange() { return bytes.buffer; },
      unmap() {},
    };
  },
  createCommandEncoder() {
    return { copyTextureToBuffer() {}, finish() { return {}; } };
  },
};

// Actual WebGPU GPUShaderModule objects intentionally lack destroy().
state.shaders[5] = {};
lib.BE_WGPU_DestroyShaderModule(5);
lib.BE_WGPU_DestroyShaderModule(5);
assert.equal(state.shaders[5], undefined);

// Every unsigned RGBA word must coexist with the negative status sentinels.
for (const [input, expected] of [
  [[255, 255, 255, 255], 0xffffffff],
  [[255, 255, 255, 254], 0xfffffffe],
  [[6, 9, 14, 255], 0x06090eff],
]) {
  bytes = new Uint8Array(input);
  assert.equal(lib.BE_WGPU_RequestReadback(0, 0), 1);
  assert.equal(lib.BE_WGPU_ReadbackResult(), -1);
  await Promise.resolve();
  await Promise.resolve();
  assert.equal(lib.BE_WGPU_ReadbackResult(), expected);
}
assert.equal(lib.BE_WGPU_RequestReadback(320, 0), 0);
assert.equal(lib.BE_WGPU_Resize(0, 120), 0);
assert.equal(state.snapshot, old);
assert.equal(lib.BE_WGPU_Resize(160, 120), 1);
assert.equal(state.snapshot.width, 160);
assert.equal(state.snapshot.height, 120);
assert.equal(state.snapshotReady, false);
assert.equal(oldDestroyed, false);
completeQueue();
await Promise.resolve();
await Promise.resolve();
assert.equal(oldDestroyed, true);
assert.equal(lib.BE_WGPU_RequestReadback(0, 0), 0);

// The 17th and 33rd draws enter new pages at offset zero. Offsets and
// bindings must correspond to the same page; an out-of-page draw is refused.
state.device.limits.minUniformBufferOffsetAlignment = 256;
state.uniformLayout = {};
state.currentPipeline = {};
const bindings = [];
const draws = [];
state.pass = {
  setBindGroup(index, group, offsets) { bindings.push([index, group.buffer, offsets[0]]); },
  drawIndexed(count) { draws.push(count); },
  end() {},
};
state.device.createBindGroup = desc => ({ buffer: desc.entries[0].resource.buffer });
for (let id = 10; id <= 12; ++id) state.buffers[id] = { size: 4096 };
for (let draw = 0; draw < 33; ++draw) {
  const page = 10 + Math.floor(draw / 16);
  const offset = (draw % 16) * 256;
  assert.equal(lib.BE_WGPU_DrawIndexed(3, page, offset), 1);
  assert.equal(bindings[draw][1], state.buffers[page]);
  assert.equal(bindings[draw][2], offset);
}
assert.equal(draws.length, 33);
assert.equal(lib.BE_WGPU_DrawIndexed(3, 10, 4096), 0);
assert.equal(draws.length, 33);
lib.BE_WGPU_AbortFrame();
assert.equal(state.pass, null);
assert.equal(state.encoder, null);

// Exercise the real diagnostics flow with API-shaped compiler messages.
// Correct API spelling, message type, and balanced validation scopes matter.
const sourceBytes = new TextEncoder().encode("test WGSL");
host.HEAPU8.set(sourceBytes, 8);
assert.equal(lib.BE_WGPU_CreateShaderModule(60, sourceBytes.length), 0);
state.buffers[25] = { size: 16 };
let upload;
state.device.queue.writeBuffer = (buffer, offset, data) => { upload = Array.from(data); };
assert.equal(lib.BE_WGPU_WriteBuffer(25, 8, 4), 1);
assert.deepEqual(upload, Array.from(sourceBytes.subarray(0, 4)));
assert.equal(lib.BE_WGPU_WriteBuffer(25, 60, 8), 0);
assert.deepEqual(upload, Array.from(sourceBytes.subarray(0, 4)));
state.lastError = "wide error";
assert.equal(lib.BE_WGPU_CopyLastError(48, 5), 5);
assert.deepEqual(Array.from(host.HEAPU8.subarray(48, 53)), [119, 105, 100, 101, 0]);
assert.equal(lib.BE_WGPU_CopyLastError(62, 5), 0);
let scopes = 0;
state.device.pushErrorScope = () => { ++scopes; };
state.device.popErrorScope = () => { --scopes; return Promise.resolve(null); };
state.device.createShaderModule = () => ({
  getCompilationInfo: () => Promise.resolve({ messages: [
    { type: "error", message: "expected test diagnostic", lineNum: 3, linePos: 2 },
    { type: "warning", message: "not an error", lineNum: 1, linePos: 1 },
  ] }),
});
const before = state.shaderDiagnosticCount;
const invalidModule=lib.BE_WGPU_CreateShaderModule(8, sourceBytes.length);
assert.ok(invalidModule);
assert.equal(lib.BE_WGPU_ShaderValidationState(invalidModule),0);
await new Promise(setImmediate);
assert.equal(scopes, 0);
assert.equal(state.shaderDiagnosticCount, before + 1);
assert.match(state.lastShaderDiagnostic, /expected test diagnostic.*line 3, column 2/);
assert.ok(state.lastShaderDiagnostic.includes('[shader module '+invalidModule+']'));
assert.equal(lib.BE_WGPU_ShaderValidationState(invalidModule),-1);
assert.equal(lib.BE_WGPU_CreatePipeline(invalidModule),0); // refuses before API creation
lib.BE_WGPU_DestroyShaderModule(invalidModule);
assert.equal(lib.BE_WGPU_ShaderValidationState(invalidModule),-2);
state.device.createShaderModule=()=>({getCompilationInfo:()=>Promise.resolve({messages:[{type:"warning",message:"warning only"}]})});
const validModule=lib.BE_WGPU_CreateShaderModule(8,sourceBytes.length);
assert.equal(lib.BE_WGPU_ShaderValidationState(validModule),0);
await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_ShaderValidationState(validModule),1);
assert.equal(state.shaderDiagnosticCount,before+1);
lib.BE_WGPU_DestroyShaderModule(validModule);

// Actual shim entry points use one queue ordinal for frame submission and
// signal markers. Promise callbacks must not fabricate completion or regress.
state.submits=0;state.completed=0;
const completions=[];
let submits=0;
state.device.queue.submit=()=>{++submits;};
state.device.queue.onSubmittedWorkDone=()=>new Promise((resolve,reject)=>completions.push({resolve,reject}));
const frame=()=>{state.encoder={copyTextureToTexture(){},finish(){return {};}};state.pass=null;state.frameTexture={};state.snapshot={};};
frame();
assert.equal(lib.BE_WGPU_Signal(),0); // unsubmitted recording
assert.equal(lib.BE_WGPU_Submit(),1);
assert.equal(lib.BE_WGPU_Signal(),2);
frame();
assert.equal(lib.BE_WGPU_Submit(),3);
assert.equal(submits,2);
assert.equal(lib.BE_WGPU_SubmittedFrames(),3);
assert.equal(lib.BE_WGPU_CompletedFrames(),0);
completions[2].resolve();await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_CompletedFrames(),3);
completions[0].resolve();completions[1].resolve();await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_CompletedFrames(),3);
assert.equal(lib.BE_WGPU_Signal(),4);
completions[3].reject(new Error("test completion failure"));await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_CompletedFrames(),3);
assert.match(state.lastError,/queue completion failed/);
assert.equal(lib.BE_WGPU_Signal(),5);
completions[4].resolve();await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_CompletedFrames(),5);
state.device.queue.onSubmittedWorkDone=()=>{throw new Error("test registration failure");};
assert.equal(lib.BE_WGPU_Signal(),0);
assert.equal(lib.BE_WGPU_SubmittedFrames(),5);
frame();
assert.equal(lib.BE_WGPU_Submit(),6); // actual commands issued, do not report false failure
assert.equal(lib.BE_WGPU_CompletedFrames(),5);
state.device.queue.onSubmittedWorkDone=()=>Promise.resolve();
assert.equal(lib.BE_WGPU_Signal(),7);await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_CompletedFrames(),7);
state.submits=2147483647;
assert.equal(lib.BE_WGPU_Signal(),0);
frame();
const beforeOverflow=submits;
assert.equal(lib.BE_WGPU_Submit(),0);
assert.equal(submits,beforeOverflow);
lib.BE_WGPU_AbortFrame();
assert.equal(lib.BE_WGPU_SubmittedFrames(),2147483647);
console.log("PASS: common submit/signal ordinals, async completion monotonicity, failure/no-wrap, per-module validation identity/state");

console.log("PASS: checked unsigned wasm32 spans, buffer/error-copy bounds, shader retirement, unsigned readback, deferred resize, 33 paged draws, and shader diagnostics");
