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
  Uint8Array, Promise, Math,
};
vm.createContext(host);
vm.runInContext(readFileSync(new URL("./webgpu_shim.js", import.meta.url), "utf8"), host);
const state = lib.$BE_WGPU;
host.BE_WGPU = state;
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
host.UTF8ToString = () => "test WGSL";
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
assert.ok(lib.BE_WGPU_CreateShaderModule(1));
await new Promise(setImmediate);
assert.equal(scopes, 0);
assert.equal(state.shaderDiagnosticCount, before + 1);
assert.match(state.lastShaderDiagnostic, /expected test diagnostic.*line 3, column 2/);

console.log("PASS: shader retirement, unsigned readback, deferred resize, 33 paged draws, and shader diagnostics");
