// Deterministic host-side WebGPU shim regressions; no browser or GPU needed.
// Complements verify_webgpu.mjs, which exercises real rendering and resize.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import vm from "node:vm";

const lib = {};
const host = {
  LibraryManager: { library: lib },
  mergeInto: (dst, src) => Object.assign(dst, src),
  GPUTextureUsage: { COPY_SRC: 1, COPY_DST: 2, TEXTURE_BINDING: 4, RENDER_ATTACHMENT: 16 },
  GPUBufferUsage: { MAP_READ: 1, COPY_SRC: 4, COPY_DST: 8, INDEX: 16, VERTEX: 32, UNIFORM: 64, STORAGE: 128, INDIRECT: 256 },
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
for (const name of Object.keys(lib).filter(k=>k.startsWith("BE_WGPU_")&&typeof lib[k]==="function"))
  host["_"+name]=lib[name];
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
state.captureEnabled=true;state.surfaceW=320;state.surfaceH=200;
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
// Independent WGSL stages and entry point names, still the preview layout.
const vs=lib.BE_WGPU_CreateShaderModule(8,sourceBytes.length);
const fs=lib.BE_WGPU_CreateShaderModule(8,sourceBytes.length);
await new Promise(setImmediate);
const vn=new TextEncoder().encode("customVertex"),fn=new TextEncoder().encode("customFragment");
host.HEAPU8.set(vn,8);host.HEAPU8.set(fn,32);
let createdPipeline;
state.device.createPipelineLayout=()=>({});
state.device.createRenderPipeline=desc=>{createdPipeline=desc;return {};};
const customPipeline=lib.BE_WGPU_CreatePipelineStages(vs,fs,8,vn.length,32,fn.length);
assert.ok(customPipeline);
assert.equal(createdPipeline.vertex.module,state.shaders[vs]);
assert.equal(createdPipeline.fragment.module,state.shaders[fs]);
assert.notEqual(createdPipeline.vertex.module,createdPipeline.fragment.module);
assert.equal(createdPipeline.vertex.entryPoint,"customVertex");
assert.equal(createdPipeline.fragment.entryPoint,"customFragment");
assert.equal(lib.BE_WGPU_LastPipelineId(),customPipeline);
assert.equal(lib.BE_WGPU_PipelineValidationState(customPipeline),0);
await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_PipelineValidationState(customPipeline),1);
const instancedPipe=lib.BE_WGPU_CreateInstancePipelineStages(vs,fs,8,vn.length,32,fn.length);
assert.ok(instancedPipe);assert.equal(createdPipeline.vertex.buffers.length,2);
assert.equal(createdPipeline.vertex.buffers[1].arrayStride,64);
assert.equal(createdPipeline.vertex.buffers[1].stepMode,"instance");
assert.deepEqual(Array.from(createdPipeline.vertex.buffers[1].attributes,a=>[a.shaderLocation,a.offset,a.format]),
  [[2,0,"float32x4"],[3,16,"float32x4"],[4,32,"float32x4"],[5,48,"float32x4"]]);
const idraw=[],ibind=[];
state.buffers[600]={size:256,usage:host.GPUBufferUsage.VERTEX};
state.buffers[601]={size:4096,usage:host.GPUBufferUsage.UNIFORM};
state.pass={setPipeline(){},setVertexBuffer(slot,b){ibind.push([slot,b]);},setBindGroup(){},
  drawIndexed(...args){idraw.push(args);},end(){}};
lib.BE_WGPU_SetPipeline(instancedPipe);
assert.equal(lib.BE_WGPU_DrawIndexedInstanced(3,2,1,600,601,0),1);
assert.equal(lib.BE_WGPU_DrawIndexedInstanced(3,1,3,600,601,256),1);
assert.equal(lib.BE_WGPU_DrawIndexedInstanced(3,2,3,600,601,512),0);
assert.equal(lib.BE_WGPU_DrawIndexed(3,601,512),0);
assert.deepEqual(idraw,[[3,2,0,0,1],[3,1,0,0,3]]);
assert.equal(ibind.length,2);assert.equal(ibind[0][0],1);assert.equal(ibind[0][1],state.buffers[600]);
lib.BE_WGPU_SetPipeline(customPipeline);
assert.equal(lib.BE_WGPU_DrawIndexedInstanced(3,1,0,600,601,0),0);
assert.equal(lib.BE_WGPU_DrawIndexedInstanced(3,4,0,0,601,0),1);
assert.deepEqual(idraw.at(-1),[3,4,0,0,0]);assert.equal(ibind.length,2);
lib.BE_WGPU_AbortFrame();
delete state.buffers[600];delete state.buffers[601];delete state.uniformBindGroups[601];
await new Promise(setImmediate);assert.equal(lib.BE_WGPU_PipelineValidationState(instancedPipe),1);
lib.BE_WGPU_DestroyPipeline(instancedPipe);assert.equal(state.pipelineInstances[instancedPipe],undefined);
console.log("PASS: explicit instance layout, native firstInstance/count, invalid range and ordinary fallback");
host.HEAPU8[8]=33; // '!' is not an accepted entry identifier.
assert.equal(lib.BE_WGPU_CreatePipelineStages(vs,fs,8,vn.length,32,fn.length),0);
lib.BE_WGPU_DestroyPipeline(customPipeline);
assert.equal(lib.BE_WGPU_PipelineValidationState(customPipeline),-2);
assert.ok(lib.BE_WGPU_LastResourceId()>=customPipeline);
assert.equal(lib.BE_WGPU_LiveResourcesInRange(customPipeline,customPipeline),0);
const previousNext=state.nextId;
state.nextId=2147483648;
assert.equal(state.allocateResourceId(),0);
state.nextId=previousNext;

lib.BE_WGPU_DestroyShaderModule(vs);lib.BE_WGPU_DestroyShaderModule(fs);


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


// Queue-tail resource retirement is batched, lifetime-safe, and idempotent.
state.submits=0;state.completed=0;
const retirementMarkers=[];
state.device.queue.onSubmittedWorkDone=()=>new Promise((resolve,reject)=>retirementMarkers.push({resolve,reject}));
let destroyedBuffer=0,destroyedDepth=0;
state.buffers[41]={destroy(){++destroyedBuffer;}};
state.depths[42]={destroy(){++destroyedDepth;}};
state.shaders[43]={};state.shaderStates[43]=0;state.pipelines[44]={};
state.uniformBindGroups[41]={};
for(const [kind,id] of [[0,41],[1,42],[2,43],[3,44],[0,41]])lib.BE_WGPU_RetireResource(kind,id);
await new Promise(setImmediate);
assert.equal(retirementMarkers.length,1);
assert.equal(destroyedBuffer,0);assert.equal(destroyedDepth,0);
assert.ok(state.buffers[41]&&state.depths[42]&&state.shaders[43]&&state.pipelines[44]);
retirementMarkers[0].resolve();await new Promise(setImmediate);
assert.equal(destroyedBuffer,1);assert.equal(destroyedDepth,1);
assert.equal(state.buffers[41],undefined);assert.equal(state.uniformBindGroups[41],undefined);
assert.equal(state.depths[42],undefined);assert.equal(state.shaders[43],undefined);
assert.equal(state.shaderStates[43],undefined);assert.equal(state.pipelines[44],undefined);
state.buffers[45]={destroy(){throw Error("uncertain resource must not be destroyed");}};
lib.BE_WGPU_RetireResource(0,45);await new Promise(setImmediate);
retirementMarkers[1].reject(new Error("uncertain completion"));await new Promise(setImmediate);
assert.ok(state.buffers[45]);assert.match(state.lastError,/resource retirement failed/);

// Preferred BGRA format and opt-in verification: no snapshot allocations or
// full copies in play mode; re-enable capture, then translate bytes to RGBA.
state.device.queue.onSubmittedWorkDone=()=>Promise.resolve();
state.context=null;state.snapshot=null;state.captureEnabled=false;state.surfaceW=0;state.surfaceH=0;
let configuration,unconfigured=0,snapshotCreates=0,copies=0;
const context={configure(desc){configuration=desc;},unconfigure(){++unconfigured;}};
host.navigator={gpu:{getPreferredCanvasFormat(){return "bgra8unorm";}}};
host.document={getElementById(){return {width:160,height:120,getContext(){return context;}};}};
state.device.createTexture=desc=>{++snapshotCreates;return {width:desc.size[0],height:desc.size[1],destroy(){}};};
assert.equal(lib.BE_WGPU_Configure(160,120),1);
assert.equal(configuration.format,"bgra8unorm");assert.equal(lib.BE_WGPU_GetCanvasFormat(),"bgra8unorm");
assert.equal(snapshotCreates,0);assert.equal(state.snapshot,null);
const beforeCopies=lib.BE_WGPU_SnapshotCopies();
const play=()=>{state.encoder={copyTextureToTexture(){++copies;},finish(){return {};}};state.pass=null;state.frameTexture={};};
play();assert.ok(lib.BE_WGPU_Submit());play();assert.ok(lib.BE_WGPU_Submit());
assert.equal(copies,0);assert.equal(lib.BE_WGPU_SnapshotCopies(),beforeCopies);
assert.equal(lib.BE_WGPU_RequestReadback(0,0),0);
assert.equal(lib.BE_WGPU_SetVerificationCapture(1),1);assert.equal(snapshotCreates,1);
play();assert.ok(lib.BE_WGPU_Submit());
assert.equal(copies,1);assert.equal(lib.BE_WGPU_SnapshotCopies(),beforeCopies+1);
bytes=new Uint8Array([14,9,6,255]);assert.equal(lib.BE_WGPU_RequestReadback(0,0),1);
await new Promise(setImmediate);assert.equal(lib.BE_WGPU_ReadbackResult(),0x06090eff);
assert.equal(lib.BE_WGPU_SetVerificationCapture(0),1);assert.equal(state.snapshot,null);
play();assert.ok(lib.BE_WGPU_Submit());assert.equal(copies,1);
assert.equal(lib.BE_WGPU_Resize(80,60),1);assert.equal(snapshotCreates,1);
assert.equal(lib.BE_WGPU_SetVerificationCapture(1),1);assert.equal(snapshotCreates,2);
play();assert.ok(lib.BE_WGPU_Submit());assert.equal(copies,2);
// Surface teardown releases its snapshot and staging buffer only after
// queue completion; an active readback may drain before its buffer retires.
let readDestroyed=0;
state.readBuf={destroy(){++readDestroyed;},mapAsync(){return Promise.resolve();},getMappedRange(){return bytes.buffer;},unmap(){}};
assert.equal(lib.BE_WGPU_RequestReadback(0,0),1);
lib.BE_WGPU_ReleaseSurface();assert.equal(readDestroyed,0);assert.equal(state.readRetireRequested,true);
await new Promise(setImmediate);await new Promise(setImmediate);
assert.equal(readDestroyed,1);assert.equal(state.readBuf,null);assert.equal(state.context,null);assert.equal(unconfigured,1);
assert.equal(state.snapshot,null);
console.log("PASS: batched queue-tail retirement, all resource kinds, preferred BGRA exact RGBA readback, snapshot-free play frames and safe surface teardown");
console.log("PASS: checked unsigned wasm32 spans, buffer/error-copy bounds, shader retirement, unsigned readback, deferred resize, 33 paged draws, and shader diagnostics");

// CPU-owned updateable buffer test with byte-addressable, API-shaped storage.
// This proves shadow neighbor preservation and exact writeBuffer transport;
// the browser probe separately copies the real GPU buffer and maps it.
let updateWrites=[], rejectWrite=false, stagingDestroyed=0;
state.device.limits.maxBufferSize=1024;
state.device.createBuffer=desc=>{
  const data=new Uint8Array(desc.size);
  return {size:desc.size,usage:desc.usage,data,
    destroy(){if(this.usage & host.GPUBufferUsage.MAP_READ)++stagingDestroyed;},
    mapAsync(){return Promise.resolve();},
    getMappedRange(){return data.buffer;},unmap(){}};
};
state.device.queue.writeBuffer=(buffer,offset,data)=>{
  assert.equal(offset%4,0);assert.equal(data.byteLength%4,0);
  if(rejectWrite)throw Error("controlled write failure");
  buffer.data.set(data,offset);
  updateWrites.push([offset,Array.from(data)]);
};
state.device.createCommandEncoder=()=>{
  const commands=[];
  return {copyBufferToBuffer(source,sourceOffset,destination,destinationOffset,count){
    commands.push(()=>destination.data.set(source.data.subarray(sourceOffset,sourceOffset+count),destinationOffset));
  },finish(){return commands;}};
};
state.device.queue.submit=commands=>commands.forEach(list=>list.forEach(command=>command()));
state.device.queue.onSubmittedWorkDone=()=>Promise.resolve();
assert.equal(lib.BE_WGPU_CreateUpdateableBuffer(15,8),0);
assert.equal(lib.BE_WGPU_CreateUpdateableBuffer(0,1),0);
assert.equal(lib.BE_WGPU_CreateUpdateableBuffer(65*1024*1024,1),0);
const previousBudget=state.updateShadowBytes;
state.updateShadowBytes=128*1024*1024-2;
assert.equal(lib.BE_WGPU_CreateUpdateableBuffer(3,1),0);
state.updateShadowBytes=previousBudget;
const dynamicId=lib.BE_WGPU_CreateUpdateableBuffer(15,1|32);
assert.ok(dynamicId);assert.equal(state.buffers[dynamicId].size,16);
assert.equal(state.updateShadowBytes,previousBudget+16);
host.HEAPU8.set(Array.from({length:15},(_,i)=>i),1);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,0,1,15),1);
assert.deepEqual(updateWrites[0],[0,[0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,0]]);
host.HEAPU8.set([0xa1,0xa2,0xa3,0xa4,0xa5],20);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,1,20,5),1);
assert.deepEqual(updateWrites[1],[0,[0,0xa1,0xa2,0xa3,0xa4,0xa5,6,7]]);
host.HEAPU8.set([0xb4,0xb5,0xb6,0xb7],20);
rejectWrite=true;
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,4,20,4),0);
rejectWrite=false;
host.HEAPU8.set([0xb5,0xb6,0xb7],20);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,5,20,3),1);
assert.deepEqual(updateWrites[2],[4,[0xa4,0xb5,0xb6,0xb7]]); // failed write left byte 4 intact
host.HEAPU8.set([0xb4,0xb5,0xb6,0xb7],20);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,4,20,4),1);
host.HEAPU8.set([0xc8,0xc9,0xca,0xcb],20);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,8,20,4),1);
host.HEAPU8[20]=0xce;
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,14,20,1),1);
assert.deepEqual(updateWrites.at(-1),[12,[12,13,0xce,0]]);
const beforeRejected=updateWrites.length;
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,14,20,2),0);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,-1,20,1),0);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,0,63,2),0);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,0,20,0),0);
assert.equal(lib.BE_WGPU_WriteBuffer(dynamicId,20,4),0);
assert.equal(updateWrites.length,beforeRejected);
const expectedUpdate=[0,0xa1,0xa2,0xa3,0xb4,0xb5,0xb6,0xb7,0xc8,0xc9,0xca,0xcb,12,13,0xce,0];
assert.deepEqual(Array.from(state.buffers[dynamicId].data),expectedUpdate);
host.HEAPU8.set(expectedUpdate,24);
assert.equal(lib.BE_WGPU_VerifyBufferUpdateStart(dynamicId,24,16),1);
assert.equal(lib.BE_WGPU_VerifyBufferUpdatePoll(),0);
assert.equal(lib.BE_WGPU_VerifyBufferUpdateStart(dynamicId,24,16),0);
await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_VerifyBufferUpdatePoll(),1);assert.equal(stagingDestroyed,1);
host.HEAPU8[24]=255;
assert.equal(lib.BE_WGPU_VerifyBufferUpdateStart(dynamicId,24,16),1);
await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_VerifyBufferUpdatePoll(),-1);assert.equal(stagingDestroyed,2);
lib.BE_WGPU_DestroyBuffer(dynamicId);
assert.equal(state.updateShadowBytes,previousBudget);assert.equal(state.updateableBuffers[dynamicId],undefined);
assert.equal(lib.BE_WGPU_UpdateBufferRange(dynamicId,0,20,1),0);
console.log("PASS: byte-range updates preserve neighbors and zero padding, reject invalid spans/usage/budget, preserve shadow on failure, exact copy verification and shadow retirement");


// Isolated probe surface shares the same queue, never the canvas snapshot.
// Pixel comparison and asynchronous surface destruction are independent of
// the production readback state; this fake only checks orchestration.
let probeTextureDestroys=0,unexpectedCopies=0;
state.device.createTexture=desc=>({width:desc.size[0],height:desc.size[1],
    createView(){return {};},destroy(){++probeTextureDestroys;}});
state.depths[700]={width:64,height:64,createView(){return {};}};
state.device.createCommandEncoder=()=>{
  const commands=[];
  return {beginRenderPass(){return {end(){}};},copyTextureToTexture(){++unexpectedCopies;},
    copyTextureToBuffer(src,dst){commands.push(()=>dst.buffer.data.set(
      src.origin.x===9?[0,0,0,255]:[0,255,0,255],dst.offset));},
    finish(){return commands;}};
};
state.device.queue.submit=commands=>commands.forEach(list=>list.forEach(command=>command()));
state.device.queue.onSubmittedWorkDone=()=>Promise.resolve();
state.captureEnabled=true;state.snapshot={};state.snapshotReady=true;
const oldSnapshot=state.snapshot,oldCopies=state.snapshotCopies,oldDraws=state.lastDrawCount;
host.HEAPF32.set([0,0,0,1],1);
assert.equal(lib.BE_WGPU_CreateInstanceProbeSurface(63,64),0);
assert.equal(lib.BE_WGPU_CreateInstanceProbeSurface(64,64),1);
assert.equal(lib.BE_WGPU_CreateInstanceProbeSurface(64,64),0);
assert.equal(lib.BE_WGPU_BeginInstanceProbeFrame(4,700,64,64),1);
lib.BE_WGPU_EndFrame();assert.ok(lib.BE_WGPU_Submit());
assert.equal(state.snapshot,oldSnapshot);assert.equal(state.snapshotReady,true);
assert.equal(state.snapshotCopies,oldCopies);assert.equal(state.lastDrawCount,oldDraws);
assert.equal(unexpectedCopies,0);
assert.equal(lib.BE_WGPU_VerifyInstancePixelsStart(),1);
assert.equal(lib.BE_WGPU_VerifyInstancePixelsPoll(),0);
await new Promise(setImmediate);assert.equal(lib.BE_WGPU_VerifyInstancePixelsPoll(),1);
lib.BE_WGPU_ReleaseInstanceProbeSurface();
assert.equal(lib.BE_WGPU_InstanceProbeSurfaceRetired(),0);assert.equal(probeTextureDestroys,0);
await new Promise(setImmediate);assert.equal(lib.BE_WGPU_InstanceProbeSurfaceRetired(),1);
assert.equal(probeTextureDestroys,1);assert.equal(state.probeColor,null);
assert.equal(state.snapshot,oldSnapshot);
delete state.depths[700];
console.log("PASS: isolated offscreen probe queue, no canvas snapshot mutation, exact fake pixels and asynchronous surface retirement");


// Storage compute ABI host fake: descriptor snapshots and command ordering,
// not evidence of physical GPU execution. The CDP verifier tests real bytes.
host.HEAPU8=new Uint8Array(256);host.HEAPU32=new Uint32Array(host.HEAPU8.buffer);
host.GPUShaderStage={COMPUTE:4};
Object.assign(state.device.limits,{maxBufferSize:4096,maxComputeWorkgroupsPerDimension:16,
  minStorageBufferOffsetAlignment:256,maxStorageBufferBindingSize:4096});
state.device.createBindGroupLayout=desc=>desc;
state.device.createPipelineLayout=desc=>desc;
state.device.createComputePipeline=desc=>desc;
state.device.createBindGroup=desc=>desc;
state.device.pushErrorScope=()=>{};state.device.popErrorScope=()=>Promise.resolve(null);
let recordedCompute=[];
state.device.createCommandEncoder=()=>{
  const commands=[];
  return {
    beginComputePass(){
      let group;
      return { setPipeline(){},setBindGroup(_,value){group=value;},
        dispatchWorkgroups(x,y,z){const snapshot=group;commands.push(()=>recordedCompute.push([x,y,z,snapshot.entries]));},
        end(){} };
    },
    finish(){return commands;}
  };
};
state.device.queue.submit=commands=>commands.forEach(list=>list.forEach(command=>command()));
state.device.queue.onSubmittedWorkDone=()=>Promise.resolve();
state.shaders[800]={};state.shaderStates[800]=1;
host.HEAPU8.set(new TextEncoder().encode("transform"),4);
host.HEAPU32.set([1,0,4,1],4);
const compute=lib.BE_WGPU_CreateStorageComputePipeline(800,4,9,16,2);
assert.ok(compute);
await new Promise(setImmediate);assert.equal(lib.BE_WGPU_PipelineValidationState(compute),1);
host.HEAPU32.set([1,0,1,1],4);assert.equal(lib.BE_WGPU_CreateStorageComputePipeline(800,4,9,16,2),0);
const storageInput=lib.BE_WGPU_CreateBuffer(64,128);
const intermediate=lib.BE_WGPU_CreateBuffer(64,8);
const storageOutput=lib.BE_WGPU_CreateBuffer(64,8|32);
assert.ok(storageInput&&intermediate&&storageOutput);
assert.ok(state.buffers[storageInput].usage&host.GPUBufferUsage.STORAGE);
host.HEAPU32.set([intermediate,0,64,storageInput,0,64],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(compute,48,2,4,1,1),0);
host.HEAPU32.set([storageInput,0,64,intermediate,0,64],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(compute,48,2,17,1,1),0);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(compute,48,2,4,1,1),1);
assert.equal(lib.BE_WGPU_Signal(),0);
host.HEAPU32.set([intermediate,0,64,intermediate,0,64],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(compute,48,2,4,1,1),0);
host.HEAPU32.set([intermediate,0,64,storageOutput,0,64],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(compute,48,2,4,1,1),1);
assert.equal(recordedCompute.length,0);
const computeBaseline=state.submits;
assert.equal(lib.BE_WGPU_SubmitStorageCompute(),computeBaseline+1);
assert.equal(recordedCompute.length,2);
assert.equal(recordedCompute[0][3][0].resource.buffer,state.buffers[storageInput]);
assert.equal(recordedCompute[0][3][1].resource.buffer,state.buffers[intermediate]);
assert.equal(recordedCompute[1][3][0].resource.buffer,state.buffers[intermediate]);
assert.equal(recordedCompute[1][3][1].resource.buffer,state.buffers[storageOutput]);
assert.equal(state.snapshot,oldSnapshot);assert.equal(state.lastDrawCount,oldDraws);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(compute,48,2,4,1,1),1);
lib.BE_WGPU_AbortFrame();
assert.equal(lib.BE_WGPU_SubmitStorageCompute(),0);
assert.equal(recordedCompute.length,2);
lib.BE_WGPU_DestroyPipeline(compute);assert.equal(state.computeLayouts[compute],undefined);
for(const id of [storageInput,intermediate,storageOutput])lib.BE_WGPU_DestroyBuffer(id);
console.log("PASS: storage compute layout, readonly usage, per-dispatch snapshots, bounds/alias refusal, abort and independent queue ordinal");


// Mock command encoder verifies *one* mixed compute/render recording and
// native indirect calls with immutable offsets. Real pixels are tested in CDP.
state.shaders[801]={};state.shaderStates[801]=1;
host.HEAPU8.set(new TextEncoder().encode("transform"),4);
host.HEAPU32.set([1,1],4);
const mixedPipeline=lib.BE_WGPU_CreateStorageComputePipeline(801,4,9,16,1);
assert.ok(mixedPipeline);
await new Promise(setImmediate);
const dims=lib.BE_WGPU_CreateBuffer(16,8|16), drawArgs=lib.BE_WGPU_CreateBuffer(84,8|16);
const uniform=lib.BE_WGPU_CreateBuffer(256,4);
assert.ok(dims&&drawArgs&&uniform);
assert.ok(state.buffers[dims].usage&host.GPUBufferUsage.INDIRECT);
let mixedEncoders=0;const commands=[];
state.device.createCommandEncoder=()=>{
  ++mixedEncoders;let steps=[];
  return {
    beginComputePass(){return {setPipeline(){},setBindGroup(){},
      dispatchWorkgroups(x,y,z){steps.push(()=>commands.push(["direct",x,y,z]));},
      dispatchWorkgroupsIndirect(buffer,offset){steps.push(()=>commands.push(["dispatchIndirect",buffer,offset]));},
      end(){}};},
    beginRenderPass(){return {setPipeline(){},setBindGroup(){},drawIndexedIndirect(buffer,offset){
      steps.push(()=>commands.push(["drawIndirect",buffer,offset]));},end(){}};},
    finish(){return steps;}
  };
};
state.uniformLayout={};
host.HEAPU32.set([dims,0,16],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(mixedPipeline,48,1,1,1,1),1);
host.HEAPU32.set([drawArgs,0,84],12);
assert.equal(lib.BE_WGPU_DispatchStorageComputeIndirect(mixedPipeline,48,1,dims,2),0);
assert.equal(lib.BE_WGPU_DispatchStorageComputeIndirect(mixedPipeline,48,1,dims,8),0);
assert.equal(lib.BE_WGPU_DispatchStorageComputeIndirect(mixedPipeline,48,1,dims,4),1);
const dummyTexture={createView(){return {};}};
assert.equal(lib.BE_WGPU_BeginRenderFrame(dummyTexture,dummyTexture,0,0,0,1,1),1);
state.pipelines[802]={};lib.BE_WGPU_SetPipeline(802);
assert.equal(lib.BE_WGPU_DrawIndexedIndirect(drawArgs,2,4,uniform,0),0);
assert.equal(lib.BE_WGPU_DrawIndexedIndirect(drawArgs,4,5,uniform,0),0);
assert.equal(lib.BE_WGPU_DrawIndexedIndirect(drawArgs,4,4,uniform,0),1);
assert.equal(lib.BE_WGPU_DispatchStorageComputeIndirect(mixedPipeline,48,1,dims,4),0);
lib.BE_WGPU_EndFrame();
assert.equal(mixedEncoders,1);assert.equal(commands.length,0);
const serial=state.submits;
assert.equal(lib.BE_WGPU_Submit(),serial+1);
assert.deepEqual(commands.map(x=>[x[0],x[0]==="direct"?x[1]:x[2]]),[
  ["direct",1],["dispatchIndirect",4],["drawIndirect",4],["drawIndirect",24],["drawIndirect",44],["drawIndirect",64]]);
assert.equal(state.snapshot,oldSnapshot);assert.equal(state.lastDrawCount,oldDraws);
for(const id of [dims,drawArgs,uniform])lib.BE_WGPU_DestroyBuffer(id);
lib.BE_WGPU_DestroyPipeline(mixedPipeline);lib.BE_WGPU_DestroyPipeline(802);
console.log("PASS: GPU-indirect dispatch and indexed draw offsets, one mixed encoder, invalid spans, snapshot preservation");


// Explicit uniform binding, copy-only command encoder and poll-based host
// readback. The fake independently checks bytes and retention, while CDP
// verifies actual GPU-generated output when a browser adapter is available.
state.device.limits.maxUniformBufferBindingSize=4096;
state.shaders[803]={};state.shaderStates[803]=1;
host.HEAPU8.set(new TextEncoder().encode("transform"),4);
host.HEAPU32.set([6,2],4);
const uniformPipeline=lib.BE_WGPU_CreateStorageComputePipeline(803,4,9,16,1);
assert.ok(uniformPipeline);
await new Promise(setImmediate);
const cpuUniform=lib.BE_WGPU_CreateUpdateableBuffer(16,4|32|64);
const transferBuffer=lib.BE_WGPU_CreateBuffer(32,32|64);
assert.ok(cpuUniform&&transferBuffer);
const values=Array.from({length:16},(_,i)=>i*7+1);
host.HEAPU8.set(values,128);
assert.equal(lib.BE_WGPU_UpdateBufferRange(cpuUniform,0,128,16),1);
state.buffers[transferBuffer].data.fill(0x5a);
let boundUniform=null;
state.device.createCommandEncoder=()=>{
  const steps=[];
  return {
    beginComputePass(){return {setPipeline(){},setBindGroup(_,group){boundUniform=group.entries[0];},dispatchWorkgroups(){},end(){}};},
    copyBufferToBuffer(src,so,dst,doff,n){steps.push(()=>dst.data.set(src.data.subarray(so,so+n),doff));},
    finish(){return steps;}
  };
};
host.HEAPU32.set([cpuUniform,0,16],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(uniformPipeline,48,1,1,1,1),1);
assert.equal(boundUniform.binding,6);assert.equal(boundUniform.resource.buffer,state.buffers[cpuUniform]);
assert.equal(lib.BE_WGPU_CopyBufferRange(cpuUniform,2,transferBuffer,8,12),0);
assert.equal(lib.BE_WGPU_CopyBufferRange(transferBuffer,0,cpuUniform,0,16),0);
const implicitUploadOnly=lib.BE_WGPU_CreateBuffer(32,1);
assert.ok(implicitUploadOnly);
assert.equal(lib.BE_WGPU_CopyBufferRange(cpuUniform,0,implicitUploadOnly,0,16),0);
lib.BE_WGPU_DestroyBuffer(implicitUploadOnly);
assert.equal(lib.BE_WGPU_CopyBufferRange(cpuUniform,0,transferBuffer,8,16),1);
assert.equal(lib.BE_WGPU_BeginBufferReadback(transferBuffer,0,32),0);
assert.ok(lib.BE_WGPU_SubmitStorageCompute());
const expectedTransfer=[...Array(8).fill(0x5a),...values,...Array(8).fill(0x5a)];
assert.deepEqual(Array.from(state.buffers[transferBuffer].data),expectedTransfer);
const readbackBefore=state.submits;
const read=lib.BE_WGPU_BeginBufferReadback(transferBuffer,0,32);
assert.ok(read);assert.equal(state.submits,readbackBefore+1);assert.equal(state.asyncReadbackBytes,32);
assert.equal(lib.BE_WGPU_PollBufferReadback(read,160,28),-2);
assert.equal(lib.BE_WGPU_PollBufferReadback(read,160,32),0);
await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_PollBufferReadback(read,160,32),1);
assert.deepEqual(Array.from(host.HEAPU8.subarray(160,192)),expectedTransfer);
assert.equal(lib.BE_WGPU_PollBufferReadback(read,160,32),-2);assert.equal(state.asyncReadbackBytes,0);
const cancelled=lib.BE_WGPU_BeginBufferReadback(transferBuffer,8,16);
assert.ok(cancelled);lib.BE_WGPU_CancelBufferReadback(cancelled);
assert.equal(state.asyncReadbackBytes,16);
await new Promise(setImmediate);
assert.equal(state.asyncReadbackBytes,0);assert.equal(state.asyncReadbacks[cancelled],undefined);
const readyCancel=lib.BE_WGPU_BeginBufferReadback(transferBuffer,0,32);
await new Promise(setImmediate);lib.BE_WGPU_CancelBufferReadback(readyCancel);
assert.equal(state.asyncReadbackBytes,0);assert.equal(state.asyncReadbacks[readyCancel],undefined);
const createReadbackBuffer=state.device.createBuffer;
state.device.createBuffer=desc=>{
  const b=createReadbackBuffer(desc);
  if(desc.usage&host.GPUBufferUsage.MAP_READ)b.mapAsync=()=>Promise.reject(new Error("intentional map failure"));
  return b;
};
const failedRead=lib.BE_WGPU_BeginBufferReadback(transferBuffer,0,16);
assert.ok(failedRead);await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_PollBufferReadback(failedRead,160,16),-1);
assert.equal(state.asyncReadbacks[failedRead],undefined);assert.equal(state.asyncReadbackBytes,0);
state.device.createBuffer=createReadbackBuffer;
for(const id of [cpuUniform,transferBuffer])lib.BE_WGPU_DestroyBuffer(id);
lib.BE_WGPU_DestroyPipeline(uniformPipeline);
console.log("PASS: compute uniform binding, GPU copy ranges, exact poll delivery, pending/ready cancellation and staging accounting");


// Sampled texture ABI fake checks odd row pitch, mip boundaries, typed bind
// groups, command ordering and actual queue-tail retirement. Real SRGB
// conversion and textureLoad are independently exercised in the CDP probe.
state.device.limits.maxTextureDimension2D=4096;
let sampledDestroyed=0;
state.device.createTexture=desc=>{
  const tex={desc,levels:Array.from({length:desc.mipLevelCount},(_,i)=>
    new Uint8Array(Math.max(1,desc.size[0]>>i)*Math.max(1,desc.size[1]>>i)*4)),
    createView(view){return {texture:tex,view};},destroy(){++sampledDestroyed;}};
  return tex;
};
assert.equal(lib.BE_WGPU_CreateSampledTexture2D(3,2,3,0),0);
assert.equal(lib.BE_WGPU_CreateSampledTexture2D(0,2,1,0),0);
const linTex=lib.BE_WGPU_CreateSampledTexture2D(3,2,2,0),srgbTex=lib.BE_WGPU_CreateSampledTexture2D(3,2,2,1);
assert.ok(linTex&&srgbTex);
assert.equal(state.sampledTextures[linTex].texture.desc.format,"rgba8unorm");
assert.equal(state.sampledTextures[srgbTex].texture.desc.format,"rgba8unorm-srgb");
const uploadTexture=lib.BE_WGPU_CreateBuffer(768,32);
assert.ok(uploadTexture);const uploadBytes=state.buffers[uploadTexture].data;
uploadBytes.fill(0xe7);
uploadBytes.set(Array.from({length:12},(_,i)=>i),0);uploadBytes.set(Array.from({length:12},(_,i)=>i+12),256);
uploadBytes.set([31,32,33,34],512);
state.shaders[804]={};state.shaderStates[804]=1;
host.HEAPU8.set(new TextEncoder().encode("transform"),4);host.HEAPU32.set([0,3,3,3],4);
const sampledPipeline=lib.BE_WGPU_CreateStorageComputePipeline(804,4,9,16,2);
assert.ok(sampledPipeline);await new Promise(setImmediate);
let sampledGroup;
state.device.createCommandEncoder=()=>{
  const steps=[];
  return {
    copyBufferToTexture(src,dst,extent){steps.push(()=>{
      const level=dst.texture.levels[dst.mipLevel];
      for(let y=0;y<extent[1];++y)level.set(src.buffer.data.subarray(src.offset+y*src.bytesPerRow,
        src.offset+y*src.bytesPerRow+extent[0]*4),y*extent[0]*4);
    });},
    beginComputePass(){return {setPipeline(){},setBindGroup(_,group){sampledGroup=group;},dispatchWorkgroups(){},end(){}};},
    finish(){return steps;}
  };
};
assert.equal(lib.BE_WGPU_CopyBufferToSampledTexture2D(uploadTexture,4,256,linTex,0),0);
assert.equal(lib.BE_WGPU_CopyBufferToSampledTexture2D(uploadTexture,0,128,linTex,0),0);
assert.equal(lib.BE_WGPU_CopyBufferToSampledTexture2D(uploadTexture,0,256,linTex,2),0);
for(const id of [linTex,srgbTex]){
  assert.equal(lib.BE_WGPU_CopyBufferToSampledTexture2D(uploadTexture,0,256,id,0),1);
  assert.equal(lib.BE_WGPU_CopyBufferToSampledTexture2D(uploadTexture,512,256,id,1),1);
}
host.HEAPU32.set([linTex,0,4,srgbTex,0,0],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(sampledPipeline,48,2,7,1,1),0);
host.HEAPU32.set([linTex,0,0,srgbTex,0,0],12);
assert.equal(lib.BE_WGPU_DispatchStorageCompute(sampledPipeline,48,2,7,1,1),1);
assert.equal(sampledGroup.entries[0].resource,state.sampledTextures[linTex].view);
assert.equal(sampledGroup.entries[1].resource,state.sampledTextures[srgbTex].view);
assert.ok(lib.BE_WGPU_SubmitStorageCompute());
for(const id of [linTex,srgbTex]){
  assert.deepEqual(Array.from(state.sampledTextures[id].texture.levels[0]),Array.from({length:24},(_,i)=>i));
  assert.deepEqual(Array.from(state.sampledTextures[id].texture.levels[1]),[31,32,33,34]);
  lib.BE_WGPU_RetireResource(4,id);
}
assert.equal(sampledDestroyed,0);await new Promise(setImmediate);assert.equal(sampledDestroyed,2);
assert.equal(state.sampledTextures[linTex],undefined);assert.equal(state.sampledTextures[srgbTex],undefined);
lib.BE_WGPU_DestroyBuffer(uploadTexture);lib.BE_WGPU_DestroyPipeline(sampledPipeline);
console.log("PASS: typed sampled texture bindings, odd pitched mip uploads, exact host fixture bytes and queue-tail texture retirement");


// Ordinary textured graphics path: fixed UV stream at shader location six,
// shared linear clamp sampler, alternating immutable texture bind groups.
Object.assign(host.GPUShaderStage,{VERTEX:1,FRAGMENT:2,COMPUTE:4});
state.shaders[805]={};state.shaders[806]={};state.shaderStates[805]=1;state.shaderStates[806]=1;
host.HEAPU8.set(new TextEncoder().encode("vert"),4);host.HEAPU8.set(new TextEncoder().encode("frag"),16);
state.device.createSampler=desc=>desc;
state.device.createRenderPipeline=desc=>desc;
const texturedPipeline=lib.BE_WGPU_CreateTexturedPipelineStages(805,806,4,4,16,4);
assert.ok(texturedPipeline);await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_PipelineValidationState(texturedPipeline),1);
const vertexLayouts=state.pipelines[texturedPipeline].vertex.buffers;
assert.equal(vertexLayouts.length,2);assert.equal(vertexLayouts[1].arrayStride,8);
assert.equal(vertexLayouts[1].attributes[0].shaderLocation,6);
assert.equal(state.previewSampler.minFilter,"linear");assert.equal(state.previewSampler.mipmapFilter,"linear");
assert.equal(state.previewSampler.addressModeU,"clamp-to-edge");
const drawLin=lib.BE_WGPU_CreateSampledTexture2D(2,2,2,0),drawSrgb=lib.BE_WGPU_CreateSampledTexture2D(2,2,2,1);
const drawUV=lib.BE_WGPU_CreateBuffer(24,1),drawUniform=lib.BE_WGPU_CreateBuffer(256,4);
assert.ok(drawLin&&drawSrgb&&drawUV&&drawUniform);
const texturedBinds=[],texturedDraws=[],uvBinds=[];
state.pass={setPipeline(){},setVertexBuffer(slot,buffer){uvBinds.push([slot,buffer]);},
  setBindGroup(slot,group,offset){if(slot===1)texturedBinds.push(group);},drawIndexed(...args){texturedDraws.push(args);}};
lib.BE_WGPU_SetPipeline(texturedPipeline);
assert.equal(lib.BE_WGPU_DrawIndexed(3,drawUniform,0),0);
assert.equal(lib.BE_WGPU_DrawIndexedTextured(3,drawUniform,drawLin,drawUniform,0),0);
assert.equal(lib.BE_WGPU_DrawIndexedTextured(3,drawUV,drawLin,drawUniform,0),1);
assert.equal(lib.BE_WGPU_DrawIndexedTextured(3,drawUV,drawSrgb,drawUniform,0),1);
assert.equal(lib.BE_WGPU_DrawIndexedTextured(3,drawUV,drawLin,drawUniform,0),1);
assert.equal(texturedDraws.length,3);assert.equal(uvBinds[0][0],1);
assert.equal(texturedBinds[0].entries[0].resource,state.sampledTextures[drawLin].view);
assert.equal(texturedBinds[1].entries[0].resource,state.sampledTextures[drawSrgb].view);
assert.equal(texturedBinds[0],texturedBinds[2]);assert.notEqual(texturedBinds[0],texturedBinds[1]);
state.pass=null;state.currentTextured=false;state.currentPipeline=null;
for(const id of [drawLin,drawSrgb])lib.BE_WGPU_DestroySampledTexture2D(id);
for(const id of [drawUV,drawUniform])lib.BE_WGPU_DestroyBuffer(id);
lib.BE_WGPU_DestroyPipeline(texturedPipeline);
assert.equal(state.pipelineTextured[texturedPipeline],undefined);
// Exact sampled pixels must convert preferred BGRA to independent RGBA.
state.format="bgra8unorm";state.probeColor={};state.probePixelsState=-2;
const expectedRGBA=[[252,0,0,255],[55,13,255,255],[126,126,126,255],[255,0,55,255]];
state.device.createCommandEncoder=()=>{
  const steps=[];
  return {copyTextureToBuffer(src,dst){const index=[9,24,39,54].indexOf(src.origin.x);const c=expectedRGBA[index];
    steps.push(()=>dst.buffer.data.set([c[2],c[1],c[0],c[3]],dst.offset));},finish(){return steps;}};
};
host.HEAPU8.set(expectedRGBA.flat(),128);
assert.equal(lib.BE_WGPU_VerifyTexturedPixelsStart(128,12),0);
assert.equal(lib.BE_WGPU_VerifyTexturedPixelsStart(128,16),1);
host.HEAPU8.fill(0,128,144);
await new Promise(setImmediate);
assert.equal(lib.BE_WGPU_VerifyInstancePixelsPoll(),1);
state.probeColor=null;
console.log("PASS: fixed UV stream, linear clamp sampler, alternating texture snapshots, exact BGRA-to-RGBA pixel proof");
