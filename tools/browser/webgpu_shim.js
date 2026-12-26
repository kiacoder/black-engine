// Black Engine — first-party WebGPU JS shim (--js-library, Article Zero).
//
// Implements the C ABI declared in engine/rhi/rhi_webgpu_abi.h directly on
// navigator.gpu. The hosting contract forbids the emdawnwebgpu port (Dawn-
// derived third-party runtime); this file is the compliant path. Zero
// libraries: everything here is first-party and the only toolchain output is
// emcc's own glue.
//
// Asynchrony policy: adapter/device acquisition (BE_WGPU_Startup) and pixel
// readback (mapAsync) are promise-based in JS; the C surface is poll-based so
// the engine stays synchronous. Fence completion uses queue.onSubmittedWorkDone
// — real async retirement, no host blocking (stronger than the WebGL
// glFinish emulation, still honest per RHI contract §5/§6).

mergeInto(LibraryManager.library, {

  $BE_WGPU: {
    adapter: null,
    device: null,
    ready: 0, // -1 permanent failure, 0 pending, 1 ready
    lastError: '',
    deviceErrors: 0,
    shaderDiagnosticCount: 0,
    lastShaderDiagnostic: '',
    nextId: 1, // resource ids; 0 means "invalid"
    canvas: null,
    context: null,
    format: 'rgba8unorm', // matches the v1 pipeline target (RGBA8_Unorm)
    buffers: {},
    shaders: {},
    shaderStates: {},
    pipelines: {},
    depths: {},
    uniformLayout: null,
    uniformBindGroups: {},
    lastDrawCount: 0,
    encoder: null,
    pass: null,
    currentPipeline: null,
    vertexBufferId: 0,
    indexBufferId: 0,
    drawIndex: 0,
    submits: 0,
    completed: 0,
    // One monotonically increasing, positive i32 ordinal for both actual
    // submissions and queue completion markers. Reserve zero for failure.
    canIssueOrdinal: function() {
      if (this.ready !== 1 || !this.device ||
          !Number.isInteger(this.submits) || this.submits < 0 || this.submits >= 2147483647) {
        this.lastError = 'WebGPU queue ordinal unavailable or exhausted';
        return false;
      }
      return true;
    },
    issueOrdinal: function(alreadySubmitted) {
      var s = this, device = s.device, ordinal = s.submits + 1;
      // A real command already queued must get its serial even if observing
      // completion fails. Never falsely report a failed submit or retire it.
      if (alreadySubmitted) s.submits = ordinal;
      var completion;
      try {
        completion = device.queue.onSubmittedWorkDone();
      } catch (error) {
        s.deviceErrors++;
        s.lastError = 'queue completion registration failed: ' + String(error);
        return alreadySubmitted ? ordinal : 0;
      }
      s.submits = ordinal;
      Promise.resolve(completion).then(function() {
        // A later marker covers all earlier queued work, even if promise
        // callbacks arrive out of order. An old device cannot advance ours.
        if (s.device === device) s.completed = Math.max(s.completed, ordinal);
      }).catch(function(error) {
        if (s.device === device) {
          s.deviceErrors++;
          s.lastError = 'queue completion failed: ' + String(error);
        }
      });
      return ordinal;
    },
    readBuf: null,
    readPending: false,
    readResult: -1,
    snapshot: null, // persistent copy of the last submitted frame (readback source)
    snapshotW: 0,
    snapshotH: 0,
    snapshotReady: false,
    frameTexture: null,
    // WASM i32 arguments arrive as signed JS numbers. Normalize only
    // representable wasm32 values and prove the entire byte span before any
    // typed-array indexing; arithmetic is ordinary JS Number, never signed shifts.
    u32: function(value) {
      if (!Number.isInteger(value) || value < -2147483648 || value > 4294967295) return null;
      return value >>> 0;
    },
    checkedRange: function(ptr, byteCount, heapBytes, alignment) {
      var start = BE_WGPU.u32(ptr), size = BE_WGPU.u32(byteCount);
      if (start === null || size === null || !start || !size ||
          !Number.isSafeInteger(heapBytes) || heapBytes < 0 || heapBytes > 4294967296 ||
          start % alignment !== 0 || start > heapBytes || size > heapBytes - start) return null;
      return { start: start, end: start + size, size: size };
    },
  },

  // JS-side async startup, awaited by the harness BEFORE BE_Init. Exported.
  BE_WGPU_Startup__async: true,
  BE_WGPU_Startup__deps: ['$BE_WGPU'],
  BE_WGPU_Startup: function() {
    var s = BE_WGPU;
    return new Promise(function(resolve) {
      if (!navigator.gpu) {
        s.ready = -1;
        s.lastError = 'navigator.gpu unavailable in this browser (WebGPU not enabled)';
        resolve('fail');
        return;
      }
      navigator.gpu.requestAdapter().then(function(adapter) {
        if (!adapter) {
          s.ready = -1;
          s.lastError = 'navigator.gpu.requestAdapter returned no adapter';
          resolve('fail');
          return;
        }
        return adapter.requestDevice().then(function(device) {
          s.adapter = adapter;
          s.device = device;
          device.addEventListener('uncapturederror', function(event) {
            s.deviceErrors++;
            s.lastError = (event.error && event.error.message) ? String(event.error.message) : 'uncaptured WebGPU device error';
          });
          device.lost.then(function(info) {
            s.ready = -1;
            s.lastError = 'WebGPU device lost: ' + String(info.reason || 'unknown');
          });
          s.ready = 1;
          resolve('ready');
        });
      }).catch(function(error) {
        s.ready = -1;
        s.lastError = 'WebGPU startup failed: ' + String(error && error.message ? error.message : error);
        resolve('fail');
      });
    });
  },

  BE_WGPU_Ready__deps: ['$BE_WGPU'],
  BE_WGPU_Ready: function() {
    return BE_WGPU.ready;
  },

  BE_WGPU_Configure__deps: ['$BE_WGPU', 'BE_WGPU_Resize'],
  BE_WGPU_Configure: function(width, height) {
    var s = BE_WGPU;
    if (s.ready !== 1 || width <= 0 || height <= 0 ||
        width > s.device.limits.maxTextureDimension2D ||
        height > s.device.limits.maxTextureDimension2D) {
      s.lastError = 'BE_WGPU_Configure: device or extent invalid'; return 0;
    }
    s.canvas = document.getElementById('be-canvas');
    if (!s.canvas) { s.lastError = 'BE_WGPU_Configure: #be-canvas not found'; return 0; }
    s.canvas.width = width;
    s.canvas.height = height;
    s.context = s.canvas.getContext('webgpu');
    if (!s.context) { s.lastError = 'canvas.getContext("webgpu") returned null'; return 0; }
    try {
      // COPY_SRC so the verification readback can copy from the canvas texture.
      s.context.configure({
        device: s.device,
        format: s.format,
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC,
        alphaMode: 'opaque',
      });
    } catch (error) {
      s.lastError = 'context.configure failed: ' + String(error && error.message ? error.message : error);
      return 0;
    }
    return _BE_WGPU_Resize(width, height);
  },

  BE_WGPU_Resize__deps: ['$BE_WGPU'],
  BE_WGPU_Resize: function(width, height) {
    var s = BE_WGPU;
    if (s.ready !== 1 || !s.context || !s.canvas || s.encoder ||
        width <= 0 || height <= 0 ||
        width > s.device.limits.maxTextureDimension2D ||
        height > s.device.limits.maxTextureDimension2D) {
      s.lastError = 'BE_WGPU_Resize: invalid extent, context or open encoder';
      return 0;
    }
    if (s.snapshot && s.snapshotW === width && s.snapshotH === height &&
        s.canvas.width === width && s.canvas.height === height) return 1;
    try {
      var replacement = s.device.createTexture({
        size: [width, height], format: s.format,
        usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC,
      });
      var old = s.snapshot;
      if (s.canvas.width !== width) s.canvas.width = width;
      if (s.canvas.height !== height) s.canvas.height = height;
      s.snapshot = replacement;
      s.snapshotW = width;
      s.snapshotH = height;
      s.snapshotReady = false;
      if (old) {
        // Keep the old snapshot alive through all previously submitted
        // frame copies and pending readback copies.
        s.device.queue.onSubmittedWorkDone().then(function() {
          old.destroy();
        }).catch(function(error) {
          s.lastError = 'snapshot retirement failed: ' + String(error);
        });
      }
      return 1;
    } catch (error) {
      s.lastError = 'snapshot resize failed: ' + String(error);
      return 0;
    }
  },

  BE_WGPU_CopyLastError__deps: ['$BE_WGPU'],
  BE_WGPU_CopyLastError: function(out, capacity) {
    var s = BE_WGPU;
    if (!s.lastError || capacity <= 0) return 0;
    var span = s.checkedRange(out, capacity, HEAPU8.byteLength, 1);
    if (!span) return 0;
    var encoded = new TextEncoder().encodeInto(s.lastError, HEAPU8.subarray(span.start, span.end - 1));
    HEAPU8[span.start + encoded.written] = 0;
    return encoded.written + 1;
  },

  BE_WGPU_DeviceErrorCount__deps: ['$BE_WGPU'],
  BE_WGPU_DeviceErrorCount: function() {
    return BE_WGPU.deviceErrors;
  },

  // Verification/debug export: returns the shim's last error as a JS string.
  BE_WGPU_GetLastError__deps: ['$BE_WGPU'],
  BE_WGPU_GetLastError: function() {
    return BE_WGPU.lastError;
  },

  BE_WGPU_CreateBuffer__deps: ['$BE_WGPU'],
  BE_WGPU_CreateBuffer: function(sizeBytes, usageFlags) {
    var s = BE_WGPU;
    if (s.ready !== 1) { s.lastError = 'BE_WGPU_CreateBuffer: device not ready'; return 0; }
    sizeBytes = s.u32(sizeBytes);
    if (!sizeBytes || sizeBytes > s.device.limits.maxBufferSize) {
      s.lastError = 'BE_WGPU_CreateBuffer: size outside device limits'; return 0;
    }
    if (usageFlags & 16 /* IndirectArgs */) { s.lastError = 'BE_WGPU_CreateBuffer: IndirectArgs exceeds the Modern tier'; return 0; }
    var usage = GPUBufferUsage.COPY_DST;
    if (usageFlags & 1) usage |= GPUBufferUsage.VERTEX;
    if (usageFlags & 2) usage |= GPUBufferUsage.INDEX;
    if (usageFlags & 4) usage |= GPUBufferUsage.UNIFORM;
    if (usageFlags & 8) usage |= GPUBufferUsage.STORAGE;
    if (usageFlags & 32) usage |= GPUBufferUsage.COPY_SRC;
    if (usageFlags & 64) usage |= GPUBufferUsage.COPY_DST;
    var id = s.nextId++;
    try {
      s.buffers[id] = s.device.createBuffer({ size: sizeBytes, usage: usage });
    } catch (error) {
      s.lastError = 'createBuffer failed: ' + String(error && error.message ? error.message : error);
      return 0;
    }
    return id;
  },

  BE_WGPU_WriteBuffer__deps: ['$BE_WGPU'],
  BE_WGPU_WriteBuffer: function(bufferId, ptr, sizeBytes) {
    var s = BE_WGPU;
    var buffer = s.buffers[bufferId];
    if (!buffer || !s.device) { s.lastError = 'BE_WGPU_WriteBuffer: invalid buffer'; return 0; }
    var span = s.checkedRange(ptr, sizeBytes, HEAPU8.byteLength, 1);
    if (!span || span.size > buffer.size || span.size % 4 !== 0) {
      s.lastError = 'BE_WGPU_WriteBuffer: invalid source span or destination size'; return 0;
    }
    // queue.writeBuffer is enqueued before the next submit (contract ordering).
    try {
      s.device.queue.writeBuffer(buffer, 0, HEAPU8.subarray(span.start, span.end));
      return 1;
    } catch (error) {
      s.lastError = 'BE_WGPU_WriteBuffer: ' + String(error && error.message ? error.message : error);
      return 0;
    }
  },

  BE_WGPU_CreateShaderModule__deps: ['$BE_WGPU'],
  BE_WGPU_CreateShaderModule: function(codePtr, codeBytes) {
    var s = BE_WGPU;
    if (s.ready !== 1) { s.lastError = 'BE_WGPU_CreateShaderModule: device not ready'; return 0; }
    var span = s.checkedRange(codePtr, codeBytes, HEAPU8.byteLength, 1);
    if (!span) { s.lastError = 'BE_WGPU_CreateShaderModule: invalid source span'; return 0; }
    var code;
    try {
      code = new TextDecoder('utf-8', { fatal: true }).decode(HEAPU8.subarray(span.start, span.end));
    } catch (error) {
      s.lastError = 'BE_WGPU_CreateShaderModule: invalid UTF-8 source'; return 0;
    }
    var id = s.nextId++;
    var module = null;
    var scope;
    var creationError = '';
    s.device.pushErrorScope('validation');
    try {
      module = s.device.createShaderModule({ code: code });
      s.shaders[id] = module;
      s.shaderStates[id] = 0;
    } catch (error) {
      creationError = 'createShaderModule failed: ' + String(error);
      s.lastError = creationError;
    } finally {
      scope = s.device.popErrorScope();
    }
    // GPUShaderModule.getCompilationInfo() is asynchronous. Message.type
    // (not severity) identifies compiler errors. Consume the validation
    // scope too, without double-counting the same compilation failure.
    var infoPromise = module ? Promise.resolve().then(function() {
      return module.getCompilationInfo();
    }) : Promise.resolve({messages: []});
    Promise.allSettled([infoPromise, scope]).then(function(results) {
      var messages = [];
      if (results[0].status === 'fulfilled') {
        for (var message of results[0].value.messages) {
          if (message.type === 'error') messages.push('WGSL compile error: ' + message.message +
            ' (line ' + message.lineNum + ', column ' + message.linePos + ')');
        }
      } else {
        messages.push('WGSL compilation info failed: ' + String(results[0].reason));
      }
      if (!messages.length) {
        if (creationError) messages.push(creationError);
        else if (results[1].status === 'rejected') messages.push('WGSL validation scope failed: ' + String(results[1].reason));
        else if (results[1].value) messages.push('WGSL validation error: ' + String(results[1].value.message));
      }
      if (module && s.shaders[id] === module) s.shaderStates[id] = messages.length ? -1 : 1;
      for (var diagnostic of messages) {
        s.shaderDiagnosticCount++;
        s.deviceErrors++;
        s.lastShaderDiagnostic = diagnostic + ' [shader module ' + id + ']';
        s.lastError = s.lastShaderDiagnostic;
      }
    });
    return module ? id : 0;
  },

  // 0 pending, 1 validated, -1 rejected, -2 missing/retired.
  BE_WGPU_ShaderValidationState__deps: ['$BE_WGPU'],
  BE_WGPU_ShaderValidationState: function(shaderModuleId) {
    var state = BE_WGPU.shaderStates[shaderModuleId];
    return state === undefined ? -2 : state;
  },

  BE_WGPU_ShaderDiagnosticCount__deps: ['$BE_WGPU'],
  BE_WGPU_ShaderDiagnosticCount: function() { return BE_WGPU.shaderDiagnosticCount; },
  BE_WGPU_GetLastShaderDiagnostic__deps: ['$BE_WGPU'],
  BE_WGPU_GetLastShaderDiagnostic: function() { return BE_WGPU.lastShaderDiagnostic; },

  BE_WGPU_CreatePipeline__deps: ['$BE_WGPU'],
  BE_WGPU_CreatePipeline: function(shaderModuleId) {
    var s = BE_WGPU;
    if (s.ready !== 1) { s.lastError = 'BE_WGPU_CreatePipeline: device not ready'; return 0; }
    var module = s.shaders[shaderModuleId];
    if (!module) { s.lastError = 'BE_WGPU_CreatePipeline: invalid shader module'; return 0; }
    if (s.shaderStates[shaderModuleId] === -1) {
      s.lastError = 'BE_WGPU_CreatePipeline: shader module ' + shaderModuleId + ' failed deferred validation';
      return 0;
    }
    if (!s.uniformLayout) {
      s.uniformLayout = s.device.createBindGroupLayout({
        entries: [{
          binding: 0,
          visibility: GPUShaderStage.VERTEX,
          buffer: { type: 'uniform', hasDynamicOffset: true, minBindingSize: 64 },
        }],
      });
    }
    var layout = s.uniformLayout;
    var id = s.nextId++;
    s.device.pushErrorScope('validation');
    try {
      s.pipelines[id] = s.device.createRenderPipeline({
        layout: s.device.createPipelineLayout({ bindGroupLayouts: [layout] }),
        vertex: {
          module: module,
          entryPoint: 'VSMain',
          buffers: [{
            arrayStride: 24,
            attributes: [
              { shaderLocation: 0, format: 'float32x3', offset: 0 },
              { shaderLocation: 1, format: 'float32x3', offset: 12 },
            ],
          }],
        },
        fragment: {
          module: module,
          entryPoint: 'FSMain',
          targets: [{ format: s.format }],
        },
        primitive: { topology: 'triangle-list' },
        depthStencil: {
          format: 'depth32float',
          depthWriteEnabled: true,
          depthCompare: 'less',
        },
        multisample: { count: 1 },
      });
    } catch (error) {
      s.lastError = 'createRenderPipeline failed: ' + String(error && error.message ? error.message : error);
      delete s.pipelines[id];
    } finally {
      s.device.popErrorScope().then(function(error) {
        if (error) {
          s.deviceErrors++;
          s.lastError = 'pipeline validation error: ' + String(error.message);
        }
      }).catch(function(error) {
        s.deviceErrors++;
        s.lastError = 'pipeline validation scope failed: ' + String(error);
      });
    }
    return s.pipelines[id] ? id : 0;
  },

  BE_WGPU_DestroyDepth__deps: ['$BE_WGPU'],
  BE_WGPU_DestroyDepth: function(depthId) {
    var depth = BE_WGPU.depths[depthId];
    if (depth) { depth.destroy(); delete BE_WGPU.depths[depthId]; }
  },

  BE_WGPU_DestroyBuffer__deps: ['$BE_WGPU'],
  BE_WGPU_DestroyBuffer: function(bufferId) {
    var buffer = BE_WGPU.buffers[bufferId];
    if (buffer) { buffer.destroy(); delete BE_WGPU.buffers[bufferId]; }
    delete BE_WGPU.uniformBindGroups[bufferId];
  },

  BE_WGPU_DestroyShaderModule__deps: ['$BE_WGPU'],
  BE_WGPU_DestroyShaderModule: function(shaderModuleId) {
    // GPUShaderModule has no destroy() method. Dropping the shim's strong
    // reference is the WebGPU lifetime operation; pipelines retain what they need.
    delete BE_WGPU.shaders[shaderModuleId];
    delete BE_WGPU.shaderStates[shaderModuleId];
  },

  BE_WGPU_DestroyPipeline__deps: ['$BE_WGPU'],
  BE_WGPU_DestroyPipeline: function(pipelineId) {
    var pipeline = BE_WGPU.pipelines[pipelineId];
    if (pipeline) { delete BE_WGPU.pipelines[pipelineId]; }
  },

  BE_WGPU_CreateDepth__deps: ['$BE_WGPU'],
  BE_WGPU_CreateDepth: function(width, height) {
    var s = BE_WGPU;
    if (s.ready !== 1) { s.lastError = 'BE_WGPU_CreateDepth: device not ready'; return 0; }
    var id = s.nextId++;
    try {
      s.depths[id] = s.device.createTexture({
        size: [width, height],
        format: 'depth32float',
        usage: GPUTextureUsage.RENDER_ATTACHMENT,
      });
    } catch (error) {
      s.lastError = 'createTexture(depth) failed: ' + String(error && error.message ? error.message : error);
      return 0;
    }
    return id;
  },

  BE_WGPU_RetireUniformPage__deps: ['$BE_WGPU', 'BE_WGPU_DestroyBuffer'],
  BE_WGPU_RetireUniformPage: function(bufferId) {
    var s = BE_WGPU;
    if (!s.buffers[bufferId] || !s.device) return;
    s.device.queue.onSubmittedWorkDone().then(function() {
      _BE_WGPU_DestroyBuffer(bufferId);
    }).catch(function(error) {
      s.lastError = 'uniform page retirement failed: ' + String(error);
    });
  },

  BE_WGPU_BeginFrame__deps: ['$BE_WGPU'],
  BE_WGPU_BeginFrame: function(clearColorPtr, depthId, width, height) {
    var s = BE_WGPU;
    if (s.ready !== 1 || !s.context || !s.snapshot || s.encoder ||
        s.snapshotW !== width || s.snapshotH !== height ||
        s.canvas.width !== width || s.canvas.height !== height) {
      s.lastError = 'BE_WGPU_BeginFrame: surface extent or state mismatch'; return 0;
    }
    var depth = s.depths[depthId];
    if (!depth || depth.width !== width || depth.height !== height) {
      s.lastError = 'BE_WGPU_BeginFrame: depth extent mismatch'; return 0;
    }
    var span = s.checkedRange(clearColorPtr, 16, HEAPF32.byteLength, 4);
    if (!span) { s.lastError = 'BE_WGPU_BeginFrame: invalid clear color span'; return 0; }
    var word = span.start / 4;
    var r = HEAPF32[word];
    var g = HEAPF32[word + 1];
    var b = HEAPF32[word + 2];
    var a = HEAPF32[word + 3];
    s.frameTexture = s.context.getCurrentTexture();
    s.encoder = s.device.createCommandEncoder();
    s.pass = s.encoder.beginRenderPass({
      colorAttachments: [{
        view: s.frameTexture.createView(),
        clearValue: { r: r, g: g, b: b, a: a },
        loadOp: 'clear',
        storeOp: 'store',
      }],
      depthStencilAttachment: {
        view: depth.createView(),
        depthClearValue: 1.0,
        depthLoadOp: 'clear',
        depthStoreOp: 'store',
      },
    });
    s.drawIndex = 0;
    s.currentPipeline = null;
    return 1;
  },

  BE_WGPU_SetPipeline__deps: ['$BE_WGPU'],
  BE_WGPU_SetPipeline: function(pipelineId) {
    var s = BE_WGPU;
    var pipeline = s.pipelines[pipelineId];
    if (!s.pass || !pipeline) { s.lastError = 'BE_WGPU_SetPipeline: invalid pass or pipeline'; return; }
    s.pass.setPipeline(pipeline);
    s.currentPipeline = pipeline;
  },

  BE_WGPU_SetVertexBuffer__deps: ['$BE_WGPU'],
  BE_WGPU_SetVertexBuffer: function(bufferId) {
    var s = BE_WGPU;
    var buffer = s.buffers[bufferId];
    if (!s.pass || !buffer) { s.lastError = 'BE_WGPU_SetVertexBuffer: invalid pass or buffer'; return; }
    s.pass.setVertexBuffer(0, buffer);
  },

  BE_WGPU_SetIndexBuffer__deps: ['$BE_WGPU'],
  BE_WGPU_SetIndexBuffer: function(bufferId) {
    var s = BE_WGPU;
    var buffer = s.buffers[bufferId];
    if (!s.pass || !buffer) { s.lastError = 'BE_WGPU_SetIndexBuffer: invalid pass or buffer'; return; }
    s.pass.setIndexBuffer(buffer, 'uint32');
  },

  BE_WGPU_DrawIndexed__deps: ['$BE_WGPU'],
  BE_WGPU_DrawIndexed: function(indexCount, bufferId, offset) {
    var s = BE_WGPU;
    var buffer = s.buffers[bufferId];
    if (!s.pass || !s.currentPipeline || !s.uniformLayout || !buffer ||
        indexCount <= 0 || offset < 0 ||
        offset % s.device.limits.minUniformBufferOffsetAlignment !== 0 ||
        offset + 64 > buffer.size) {
      s.lastError = 'BE_WGPU_DrawIndexed: invalid uniform page or draw state';
      return 0;
    }
    try {
      if (!s.uniformBindGroups[bufferId]) {
        s.uniformBindGroups[bufferId] = s.device.createBindGroup({
          layout: s.uniformLayout,
          entries: [{ binding: 0, resource: { buffer: buffer, offset: 0, size: 64 } }],
        });
      }
      s.pass.setBindGroup(0, s.uniformBindGroups[bufferId], [offset]);
      s.pass.drawIndexed(indexCount);
      s.drawIndex++;
      return 1;
    } catch (error) {
      s.lastError = 'draw recording failed: ' + String(error);
      return 0;
    }
  },

  BE_WGPU_AbortFrame__deps: ['$BE_WGPU'],
  BE_WGPU_AbortFrame: function() {
    var s = BE_WGPU;
    if (s.pass) {
      try { s.pass.end(); } catch (_) { /* discard the incomplete encoder */ }
    }
    s.pass = null;
    s.encoder = null;
    s.frameTexture = null;
    s.currentPipeline = null;
  },

  BE_WGPU_LastDrawCount__deps: ['$BE_WGPU'],
  BE_WGPU_LastDrawCount: function() { return BE_WGPU.lastDrawCount; },

  BE_WGPU_EndFrame__deps: ['$BE_WGPU'],
  BE_WGPU_EndFrame: function() {
    var s = BE_WGPU;
    if (!s.pass) { s.lastError = 'BE_WGPU_EndFrame: no render pass'; return; }
    s.pass.end();
    s.pass = null;
  },

  BE_WGPU_Submit__deps: ['$BE_WGPU'],
  BE_WGPU_Submit: function() {
    var s = BE_WGPU;
    if (!s.encoder || s.pass || !s.frameTexture || !s.snapshot) {
      s.lastError = 'BE_WGPU_Submit: invalid frame state'; return 0;
    }
    if (!s.canIssueOrdinal()) return 0;
    try {
      s.encoder.copyTextureToTexture(
        { texture: s.frameTexture },
        { texture: s.snapshot },
        [s.snapshotW, s.snapshotH, 1]);
      s.device.queue.submit([s.encoder.finish()]);
      s.snapshotReady = true;
      s.lastDrawCount = s.drawIndex;
    } catch (error) {
      s.lastError = 'frame submit failed: ' + String(error);
      s.snapshotReady = false;
      return 0;
    } finally {
      s.encoder = null;
      s.frameTexture = null;
    }
    return s.issueOrdinal(true);
  },

  // A queue marker observes already-enqueued writes/submissions; it does not
  // finish an open recording or fabricate a completed GPU serial.
  BE_WGPU_Signal__deps: ['$BE_WGPU'],
  BE_WGPU_Signal: function() {
    var s = BE_WGPU;
    if (s.encoder || s.pass) {
      s.lastError = 'BE_WGPU_Signal: unsubmitted frame recording';
      return 0;
    }
    if (!s.canIssueOrdinal()) return 0;
    return s.issueOrdinal(false);
  },

  BE_WGPU_SubmittedFrames__deps: ['$BE_WGPU'],
  BE_WGPU_SubmittedFrames: function() { return BE_WGPU.submits; },

  BE_WGPU_CompletedFrames__deps: ['$BE_WGPU'],
  BE_WGPU_CompletedFrames: function() {
    return BE_WGPU.completed;
  },

  BE_WGPU_RequestReadback__deps: ['$BE_WGPU'],
  BE_WGPU_RequestReadback: function(x, y) {
    var s = BE_WGPU;
    if (s.ready !== 1 || !s.context || !s.snapshotReady || !s.snapshot ||
        x < 0 || y < 0 || x >= s.snapshotW || y >= s.snapshotH) {
      s.lastError = 'BE_WGPU_RequestReadback: no completed frame snapshot or coordinates outside extent';
      return 0;
    }
    if (s.readPending) { s.lastError = 'BE_WGPU_RequestReadback: readback already pending'; return 0; }
    try {
      if (!s.readBuf) {
        s.readBuf = s.device.createBuffer({
          size: 256, // one texel + bytesPerRow alignment
          usage: GPUBufferUsage.COPY_DST | GPUBufferUsage.MAP_READ,
        });
      }
      var encoder = s.device.createCommandEncoder();
      encoder.copyTextureToBuffer(
        { texture: s.snapshot, origin: { x: x, y: y } },
        { buffer: s.readBuf, bytesPerRow: 256, rowsPerImage: 1 },
        { width: 1, height: 1, depthOrArrayLayers: 1 });
      s.device.queue.submit([encoder.finish()]);
      s.readPending = true;
      s.readResult = -1;
      s.readBuf.mapAsync(GPUMapMode.READ).then(function() {
        var data = new Uint8Array(s.readBuf.getMappedRange());
        // Keep all RGBA words unsigned; negative values are reserved for
        // pending and failed states in the double-valued C ABI.
        s.readResult = ((data[0] << 24) | (data[1] << 16) | (data[2] << 8) | data[3]) >>> 0;
        s.readBuf.unmap();
        s.readPending = false;
      }).catch(function(error) {
        s.deviceErrors++;
        s.lastError = 'readback mapAsync failed: ' + String(error && error.message ? error.message : error);
        s.readResult = -2;
        s.readPending = false;
      });
      return 1;
    } catch (error) {
      s.lastError = 'readback failed: ' + String(error && error.message ? error.message : error);
      return 0;
    }
  },

  BE_WGPU_ReadbackResult__deps: ['$BE_WGPU'],
  BE_WGPU_ReadbackResult: function() {
    var s = BE_WGPU;
    if (s.readPending) return -1;
    return s.readResult;
  },

});

// Dependency note for emcc: the library uses HEAPU8/HEAPF32 and standard
// TextEncoder/TextDecoder; the canvas element is supplied by the DOM.
