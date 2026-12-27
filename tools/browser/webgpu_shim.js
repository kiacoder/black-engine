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
    startupPromise: null,
    lastError: '',
    deviceErrors: 0,
    shaderDiagnosticCount: 0,
    lastShaderDiagnostic: '',
    nextId: 1, // resource ids; 0 means "invalid"
    allocateResourceId: function() {
      if (!Number.isInteger(this.nextId) || this.nextId <= 0 || this.nextId > 2147483647) {
        this.lastError = 'WebGPU resource ID exhausted'; return 0;
      }
      return this.nextId++;
    },
    canvas: null,
    context: null,
    format: 'rgba8unorm', // selected from the browser's preferred canvas format
    surfaceW: 0,
    surfaceH: 0,
    surfaceEpoch: 0,
    captureEnabled: false,
    snapshotCopies: 0,
    retireQueue: [],
    retireScheduled: false,
    unprovenRetirements: [],
    readRetireRequested: false,
    buffers: {},
    updateableBuffers: {},
    updateShadowBytes: 0,
    bufferVerificationState: -2,
    shaders: {},
    shaderStates: {},
    pipelines: {},
    pipelineStates: {},
    pipelineInstances: {},
    pipelineTextured: {},
    currentInstanced: false,
    currentTextured: false,
    previewTextureLayout:null,
    previewSampler:null,
    probeColor: null,
    frameIsProbe: false,
    probePixelsState: -2,
    probeSurfaceRetired: 1,
    lastPipelineId: 0,
    depths: {},
    sampledTextures: {},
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
    // Detached textures/staging buffers still belong to queued work. Keep
    // them until the queue tail resolves; quarantine uncertainty, never guess.
    retireDetached: function(object, label) {
      if (!object) return;
      var s = this, device = s.device;
      if (!device) { s.unprovenRetirements.push(object); return; }
      try {
        Promise.resolve(device.queue.onSubmittedWorkDone()).then(function() {
          object.destroy();
        }).catch(function(error) {
          s.unprovenRetirements.push(object);
          if (s.device === device) { s.deviceErrors++; s.lastError = label + ' retirement failed: ' + String(error); }
        });
      } catch (error) {
        s.unprovenRetirements.push(object);
        if (s.device === device) { s.deviceErrors++; s.lastError = label + ' retirement registration failed: ' + String(error); }
      }
    },
    finishReadback: function(buffer) {
      var s = this;
      s.readPending = false;
      if (s.readRetireRequested && s.readBuf === buffer) {
        s.readBuf = null;
        s.readRetireRequested = false;
        s.retireDetached(buffer, 'readback buffer');
      }
    },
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
    // The global shim owns one GPUDevice for this page/module lifetime.
    if (s.ready === -1) return Promise.resolve('fail');
    if (s.startupPromise) return s.startupPromise;
    s.startupPromise = new Promise(function(resolve) {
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
    return s.startupPromise;
  },

  BE_WGPU_Ready__deps: ['$BE_WGPU'],
  BE_WGPU_Ready: function() {
    return BE_WGPU.ready;
  },

  BE_WGPU_Configure__deps: ['$BE_WGPU', 'BE_WGPU_Resize', 'BE_WGPU_ReleaseSurface'],
  BE_WGPU_Configure: function(width, height) {
    var s = BE_WGPU;
    if (s.ready !== 1 || s.context || width <= 0 || height <= 0 ||
        width > s.device.limits.maxTextureDimension2D ||
        height > s.device.limits.maxTextureDimension2D) {
      s.lastError = 'BE_WGPU_Configure: device, ownership or extent invalid'; return 0;
    }
    var canvas = document.getElementById('be-canvas');
    if (!canvas) { s.lastError = 'BE_WGPU_Configure: #be-canvas not found'; return 0; }
    var context = canvas.getContext('webgpu');
    if (!context) { s.lastError = 'canvas.getContext("webgpu") returned null'; return 0; }
    try {
      var preferred = navigator.gpu.getPreferredCanvasFormat();
      if (preferred !== 'rgba8unorm' && preferred !== 'bgra8unorm') {
        s.lastError = 'BE_WGPU_Configure: unsupported preferred canvas format ' + preferred;
        return 0;
      }
      context.configure({
        device: s.device,
        format: preferred,
        usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC,
        alphaMode: 'opaque',
      });
      s.canvas = canvas; s.context = context; s.format = preferred;
      ++s.surfaceEpoch;
    } catch (error) {
      s.lastError = 'context.configure failed: ' + String(error && error.message ? error.message : error);
      return 0;
    }
    if (_BE_WGPU_Resize(width, height)) return 1;
    _BE_WGPU_ReleaseSurface();
    return 0;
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
    if (s.surfaceW === width && s.surfaceH === height &&
        s.canvas.width === width && s.canvas.height === height &&
        (!s.captureEnabled || (s.snapshot && s.snapshotW === width && s.snapshotH === height))) return 1;
    var replacement = null;
    try {
      // The play path allocates no full-frame verification snapshot.
      if (s.captureEnabled) replacement = s.device.createTexture({
        size: [width, height], format: s.format,
        usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC,
      });
      var old = s.snapshot;
      if (s.canvas.width !== width) s.canvas.width = width;
      if (s.canvas.height !== height) s.canvas.height = height;
      s.surfaceW = width; s.surfaceH = height;
      s.snapshot = replacement;
      s.snapshotW = replacement ? width : 0;
      s.snapshotH = replacement ? height : 0;
      s.snapshotReady = false;
      s.retireDetached(old, 'snapshot');
      return 1;
    } catch (error) {
      if (replacement && replacement !== s.snapshot) s.retireDetached(replacement,'replacement snapshot');
      s.lastError = 'surface resize failed: ' + String(error);
      return 0;
    }
  },

  // Verification is explicit and opt-in. The last captured frame is not
  // exposed after disabling; an already-started one-pixel copy may drain.
  BE_WGPU_SetVerificationCapture__deps: ['$BE_WGPU'],
  BE_WGPU_SetVerificationCapture: function(enabled) {
    var s = BE_WGPU, want = enabled !== 0;
    if (s.ready !== 1 || s.encoder || s.pass) {
      s.lastError = 'verification capture: device not ready or frame open'; return 0;
    }
    if (want === s.captureEnabled) return 1;
    if (!want) {
      var old = s.snapshot;
      s.snapshot = null; s.snapshotW = 0; s.snapshotH = 0;
      s.snapshotReady = false; s.captureEnabled = false;
      s.retireDetached(old, 'snapshot');
      return 1;
    }
    try {
      if (s.context && s.surfaceW > 0 && s.surfaceH > 0) {
        s.snapshot = s.device.createTexture({
          size: [s.surfaceW, s.surfaceH], format: s.format,
          usage: GPUTextureUsage.COPY_DST | GPUTextureUsage.COPY_SRC,
        });
        s.snapshotW = s.surfaceW; s.snapshotH = s.surfaceH;
      }
      s.snapshotReady = false; s.captureEnabled = true;
      return 1;
    } catch (error) {
      s.lastError = 'verification snapshot allocation failed: ' + String(error); return 0;
    }
  },
  BE_WGPU_SnapshotCopies__deps: ['$BE_WGPU'],
  BE_WGPU_SnapshotCopies: function() { return BE_WGPU.snapshotCopies; },
  BE_WGPU_GetCanvasFormat__deps: ['$BE_WGPU'],
  BE_WGPU_GetCanvasFormat: function() { return BE_WGPU.format; },

  BE_WGPU_ReleaseSurface__deps: ['$BE_WGPU'],
  BE_WGPU_ReleaseSurface: function() {
    var s = BE_WGPU, context = s.context, device = s.device, epoch = ++s.surfaceEpoch;
    var snapshot = s.snapshot;
    s.context = null; s.canvas = null; s.surfaceW = 0; s.surfaceH = 0;
    s.snapshot = null; s.snapshotReady = false; s.snapshotW = 0; s.snapshotH = 0; s.captureEnabled = false;
    s.retireDetached(snapshot, 'snapshot');
    if (s.readPending) s.readRetireRequested = true;
    else {
      var read = s.readBuf; s.readBuf = null; s.readRetireRequested = false;
      s.retireDetached(read, 'readback buffer');
    }
    if (!context || !device) return;
    try {
      Promise.resolve(device.queue.onSubmittedWorkDone()).then(function() {
        // A newly configured surface may reuse this very same context.
        if (s.surfaceEpoch === epoch && !s.context) context.unconfigure();
      }).catch(function(error) {
        if (s.device === device) { s.deviceErrors++; s.lastError = 'surface retirement failed: ' + String(error); }
      });
    } catch (error) {
      if (s.device === device) { s.deviceErrors++; s.lastError = 'surface retirement registration failed: ' + String(error); }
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
    if (!usageFlags || (usageFlags & ~255)) { s.lastError = 'BE_WGPU_CreateBuffer: unknown usage'; return 0; }
    if ((usageFlags&(8|16|128))&&sizeBytes%4) {s.lastError='storage/indirect size must be aligned';return 0;}
    var usage = GPUBufferUsage.COPY_DST;
    if (usageFlags & 1) usage |= GPUBufferUsage.VERTEX;
    if (usageFlags & 2) usage |= GPUBufferUsage.INDEX;
    if (usageFlags & 4) usage |= GPUBufferUsage.UNIFORM;
    if (usageFlags & (8|128)) usage |= GPUBufferUsage.STORAGE;
    if (usageFlags & 16) usage |= GPUBufferUsage.INDIRECT;
    if (usageFlags & 32) usage |= GPUBufferUsage.COPY_SRC;
    if (usageFlags & 64) usage |= GPUBufferUsage.COPY_DST;
    var id = s.allocateResourceId();
    if (!id) return 0;
    try {
      s.buffers[id] = s.device.createBuffer({ size: sizeBytes, usage: usage });
      if(!s.bufferUsageFlags)s.bufferUsageFlags={};s.bufferUsageFlags[id]=usageFlags;
      if (usageFlags&(8|128)) {
        if(!s.storageFlags)s.storageFlags={};
        s.storageFlags[id]=usageFlags;
      }
    } catch (error) {
      s.lastError = 'createBuffer failed: ' + String(error && error.message ? error.message : error);
      return 0;
    }
    return id;
  },

  BE_WGPU_CreateUpdateableBuffer__deps: ['$BE_WGPU', 'BE_WGPU_CreateBuffer'],
  BE_WGPU_CreateUpdateableBuffer: function(logicalBytes, usageFlags) {
    var s = BE_WGPU;
    logicalBytes = s.u32(logicalBytes);
    // Read-only GPU consumers; copies *from* this buffer are permitted.
    // No GPU write path may bypass the CPU shadow in this preview profile.
    var consumers = 1 | 2 | 4, allowed = consumers | 32 | 64;
    var padded = Math.ceil(logicalBytes / 4) * 4;
    // Explicit memory budget: 64 MiB per buffer, 128 MiB across live shadows.
    if (!logicalBytes || !(usageFlags & consumers) || (usageFlags & ~allowed) ||
        padded > 64*1024*1024 || padded > 128*1024*1024-s.updateShadowBytes ||
        s.ready !== 1 || !s.device || padded > s.device.limits.maxBufferSize) {
      s.lastError = 'CreateUpdateableBuffer: unsupported usage or shadow/device budget'; return 0;
    }
    var shadow;
    try { shadow = new Uint8Array(padded); }
    catch (error) { s.lastError = 'CreateUpdateableBuffer: shadow allocation failed'; return 0; }
    var id = _BE_WGPU_CreateBuffer(padded, usageFlags);
    if (!id) return 0;
    s.updateableBuffers[id] = {buffer:s.buffers[id], logicalBytes:logicalBytes, shadow:shadow};
    s.updateShadowBytes += padded;
    return id;
  },

  BE_WGPU_UpdateBufferRange__deps: ['$BE_WGPU'],
  BE_WGPU_UpdateBufferRange: function(bufferId, offsetBytes, ptr, sizeBytes) {
    var s = BE_WGPU, entry = s.updateableBuffers[bufferId];
    offsetBytes = s.u32(offsetBytes);
    var span = s.checkedRange(ptr,sizeBytes,HEAPU8.byteLength,1);
    if (s.ready !== 1 || !s.device || !entry || s.buffers[bufferId] !== entry.buffer ||
        !span || offsetBytes > entry.logicalBytes || span.size > entry.logicalBytes-offsetBytes) {
      s.lastError = 'UpdateBufferRange: invalid handle or byte range'; return 0;
    }
    var start = Math.floor(offsetBytes/4)*4, end = Math.ceil((offsetBytes+span.size)/4)*4;
    var bytes = HEAPU8.subarray(span.start,span.end);
    try {
      // Aligned updates need no extra staging. Unaligned updates preserve
      // both neighboring words from the last successful CPU-owned contents.
      var aligned = bytes;
      if (start !== offsetBytes || end-start !== span.size) {
        aligned = entry.shadow.slice(start,end);
        aligned.set(bytes,offsetBytes-start);
      }
      s.device.queue.writeBuffer(entry.buffer,start,aligned);
      entry.shadow.set(aligned,start);
      return 1;
    } catch (error) {
      s.lastError = 'UpdateBufferRange: '+String(error && error.message ? error.message : error);
      return 0;
    }
  },

  // Verification only, restricted to a tiny CPU-owned COPY_SRC fixture.
  // Read actual GPU bytes after queue ordering, not the CPU shadow.
  BE_WGPU_VerifyBufferUpdateStart__deps: ['$BE_WGPU','BE_WGPU_VerifySmallBufferStart'],
  BE_WGPU_VerifyBufferUpdateStart: function(bufferId, expectedPtr, expectedBytes) {
    var s=BE_WGPU, entry=s.updateableBuffers[bufferId];
    if(!entry || entry.buffer!==s.buffers[bufferId] || s.u32(expectedBytes)!==entry.shadow.byteLength) return 0;
    return _BE_WGPU_VerifySmallBufferStart(bufferId,expectedPtr,expectedBytes);
  },
  BE_WGPU_VerifyStorageBufferStart__deps: ['$BE_WGPU','BE_WGPU_VerifySmallBufferStart'],
  BE_WGPU_VerifyStorageBufferStart: function(bufferId,expectedPtr,expectedBytes) {
    var s=BE_WGPU, buffer=s.buffers[bufferId];
    if(!buffer || !(buffer.usage&GPUBufferUsage.STORAGE) || s.updateableBuffers[bufferId])return 0;
    return _BE_WGPU_VerifySmallBufferStart(bufferId,expectedPtr,expectedBytes);
  },
  BE_WGPU_VerifySmallBufferStart__deps: ['$BE_WGPU'],
  BE_WGPU_VerifySmallBufferStart: function(bufferId,expectedPtr,expectedBytes) {
    var s=BE_WGPU, buffer=s.buffers[bufferId], device=s.device;
    var span=s.checkedRange(expectedPtr,expectedBytes,HEAPU8.byteLength,1);
    if(s.bufferVerificationState===0||s.ready!==1||!device||!buffer||!(buffer.usage&GPUBufferUsage.COPY_SRC)||
       !span||span.size!==buffer.size||span.size>64||span.size%4||s.encoder||s.pass)return 0;
    var expected = HEAPU8.slice(span.start,span.end), staging = null;
    s.bufferVerificationState = 0;
    function fail(error) {
      s.bufferVerificationState = -1;
      s.lastError = 'buffer update verification failed: '+String(error);
      if (staging) s.retireDetached(staging,'buffer verification staging');
    }
    try {
      staging = device.createBuffer({size:span.size,usage:GPUBufferUsage.COPY_DST|GPUBufferUsage.MAP_READ});
      var encoder = device.createCommandEncoder();
      encoder.copyBufferToBuffer(buffer,0,staging,0,span.size);
      device.queue.submit([encoder.finish()]);
      staging.mapAsync(GPUMapMode.READ).then(function() {
        var actual = new Uint8Array(staging.getMappedRange());
        var matches = s.device === device && actual.byteLength === expected.byteLength;
        for (var i=0;matches && i<expected.byteLength;++i) matches = actual[i] === expected[i];
        staging.unmap();
        staging.destroy();
        staging = null;
        s.bufferVerificationState = matches ? 1 : -1;
        if (!matches) s.lastError = 'buffer update verification bytes did not match';
      }).catch(fail);
      return 1;
    } catch (error) { fail(error); return 0; }
  },

  BE_WGPU_VerifyBufferUpdatePoll__deps: ['$BE_WGPU'],
  BE_WGPU_VerifyBufferUpdatePoll: function() { return BE_WGPU.bufferVerificationState; },

  BE_WGPU_WriteBuffer__deps: ['$BE_WGPU'],
  BE_WGPU_WriteBuffer: function(bufferId, ptr, sizeBytes) {
    var s = BE_WGPU;
    var buffer = s.buffers[bufferId];
    if (!buffer || !s.device || s.updateableBuffers[bufferId]) { s.lastError = 'BE_WGPU_WriteBuffer: invalid or CPU-shadowed buffer'; return 0; }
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
    var id = s.allocateResourceId();
    if (!id) return 0;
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

  // Legacy canonical helper remains for the direct shader diagnostic probe.
  BE_WGPU_CreatePipeline__deps: ['$BE_WGPU', 'BE_WGPU_CreatePipelineStages'],
  BE_WGPU_CreatePipeline: function(shaderModuleId) {
    return _BE_WGPU_CreatePipelineStages(shaderModuleId,shaderModuleId,0,0,0,0);
  },

  BE_WGPU_CreatePipelineStages__deps: ['$BE_WGPU','BE_WGPU_CreatePreviewPipelineStages'],
  BE_WGPU_CreatePipelineStages: function(vertexId,fragmentId,vertexPtr,vertexBytes,fragmentPtr,fragmentBytes) {
    return _BE_WGPU_CreatePreviewPipelineStages(vertexId,fragmentId,vertexPtr,vertexBytes,fragmentPtr,fragmentBytes,0);
  },
  BE_WGPU_CreateInstancePipelineStages__deps: ['$BE_WGPU','BE_WGPU_CreatePreviewPipelineStages'],
  BE_WGPU_CreateInstancePipelineStages: function(vertexId,fragmentId,vertexPtr,vertexBytes,fragmentPtr,fragmentBytes) {
    return _BE_WGPU_CreatePreviewPipelineStages(vertexId,fragmentId,vertexPtr,vertexBytes,fragmentPtr,fragmentBytes,1);
  },
  BE_WGPU_CreateTexturedPipelineStages__deps: ['$BE_WGPU','BE_WGPU_CreatePreviewPipelineStages'],
  BE_WGPU_CreateTexturedPipelineStages: function(vertexId,fragmentId,vertexPtr,vertexBytes,fragmentPtr,fragmentBytes) {
    return _BE_WGPU_CreatePreviewPipelineStages(vertexId,fragmentId,vertexPtr,vertexBytes,fragmentPtr,fragmentBytes,2);
  },
  BE_WGPU_CreatePreviewPipelineStages__deps: ['$BE_WGPU'],
  BE_WGPU_CreatePreviewPipelineStages: function(vertexId,fragmentId,vertexPtr,vertexBytes,fragmentPtr,fragmentBytes,instanced) {
    var s = BE_WGPU;
    if(instanced!==0&&instanced!==1&&instanced!==2){s.lastError='invalid preview layout';return 0;}
    var textured=instanced===2;
    if (s.ready !== 1) { s.lastError = 'BE_WGPU_CreatePipeline: device not ready'; return 0; }
    var vertexModule = s.shaders[vertexId], fragmentModule = s.shaders[fragmentId];
    if (!vertexModule || !fragmentModule) { s.lastError = 'BE_WGPU_CreatePipeline: invalid shader module'; return 0; }
    if (s.shaderStates[vertexId] === -1 || s.shaderStates[fragmentId] === -1) {
      s.lastError = 'BE_WGPU_CreatePipeline: shader module ' +
        (s.shaderStates[vertexId] === -1 ? vertexId : fragmentId) + ' failed deferred validation';
      return 0;
    }
    function entry(ptr,bytes,legacyDefault) {
      if (ptr === 0 && bytes === 0) return legacyDefault;
      if (bytes <= 0 || bytes > 127) return null;
      var span = s.checkedRange(ptr,bytes,HEAPU8.byteLength,1);
      if (!span) return null;
      try {
        var name = new TextDecoder('utf-8',{fatal:true}).decode(HEAPU8.subarray(span.start,span.end));
        return /^[A-Za-z_][A-Za-z0-9_]{0,126}$/.test(name) ? name : null;
      } catch (_) { return null; }
    }
    var vertexEntry=entry(vertexPtr,vertexBytes,'VSMain'),fragmentEntry=entry(fragmentPtr,fragmentBytes,'FSMain');
    if (!vertexEntry || !fragmentEntry) { s.lastError = 'BE_WGPU_CreatePipeline: invalid WGSL entry name'; return 0; }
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
    var vertexBuffers=[{arrayStride:24,attributes:[
      {shaderLocation:0,format:'float32x3',offset:0},
      {shaderLocation:1,format:'float32x3',offset:12}
    ]}];
    if(instanced===1)vertexBuffers.push({arrayStride:64,stepMode:'instance',attributes:[
      {shaderLocation:2,format:'float32x4',offset:0},
      {shaderLocation:3,format:'float32x4',offset:16},
      {shaderLocation:4,format:'float32x4',offset:32},
      {shaderLocation:5,format:'float32x4',offset:48}
    ]});
    var groupLayouts=[layout];
    if(textured){
      vertexBuffers.push({arrayStride:8,attributes:[{shaderLocation:6,format:'float32x2',offset:0}]});
      if(!s.previewTextureLayout)s.previewTextureLayout=s.device.createBindGroupLayout({entries:[
        {binding:0,visibility:GPUShaderStage.FRAGMENT,texture:{sampleType:'float',viewDimension:'2d'}},
        {binding:1,visibility:GPUShaderStage.FRAGMENT,sampler:{type:'filtering'}}]});
      if(!s.previewSampler)s.previewSampler=s.device.createSampler({addressModeU:'clamp-to-edge',addressModeV:'clamp-to-edge',
        minFilter:'linear',magFilter:'linear',mipmapFilter:'linear'});
      groupLayouts.push(s.previewTextureLayout);
    }
    var id = s.allocateResourceId();
    if (!id) return 0;
    s.device.pushErrorScope('validation');
    try {
      s.pipelines[id] = s.device.createRenderPipeline({
        layout: s.device.createPipelineLayout({ bindGroupLayouts: groupLayouts }),
        vertex: {
          module: vertexModule,
          entryPoint: vertexEntry,
          buffers: vertexBuffers,
        },
        fragment: {
          module: fragmentModule,
          entryPoint: fragmentEntry,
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
      s.pipelineStates[id] = 0;
      s.pipelineInstances[id] = instanced===1;s.pipelineTextured[id]=textured;
      s.lastPipelineId = id;
    } catch (error) {
      s.lastError = 'createRenderPipeline failed: ' + String(error && error.message ? error.message : error);
      delete s.pipelines[id];
    } finally {
      s.device.popErrorScope().then(function(error) {
        if (s.pipelines[id]) s.pipelineStates[id] = error ? -1 : 1;
        if (error) {
          s.deviceErrors++;
          s.lastError = 'pipeline ' + id + ' validation error: ' + String(error.message);
        }
      }).catch(function(error) {
        if (s.pipelines[id]) s.pipelineStates[id] = -1;
        s.deviceErrors++;
        s.lastError = 'pipeline ' + id + ' validation scope failed: ' + String(error);
      });
    }
    return s.pipelines[id] ? id : 0;
  },

  BE_WGPU_LastPipelineId__deps: ['$BE_WGPU'],
  BE_WGPU_LastPipelineId: function() { return BE_WGPU.lastPipelineId; },
  // Standalone storage compute shares the device, resource IDs, validation
  // scopes and queue-tail retirement, but never changes the canvas snapshot.
  BE_WGPU_CreateStorageComputePipeline__deps: ['$BE_WGPU'],
  BE_WGPU_CreateStorageComputePipeline: function(moduleId,entryPtr,entryBytes,layoutPtr,count) {
    var s=BE_WGPU, module=s.shaders[moduleId], device=s.device;
    count=s.u32(count);
    var entry=s.checkedRange(entryPtr,entryBytes,HEAPU8.byteLength,1);
    var layout=s.checkedRange(layoutPtr,count*8,HEAPU8.byteLength,4);
    if(s.ready!==1||!device||!module||s.shaderStates[moduleId]===-1||!entry||entry.size>127||!layout||!count||count>8)return 0;
    var name=String.fromCharCode.apply(null,HEAPU8.subarray(entry.start,entry.end));
    if(!/^[A-Za-z_][A-Za-z0-9_]*$/.test(name))return 0;
    var entries=[], seen={};
    for(var i=0;i<count;++i){
      var binding=HEAPU32[layout.start/4+i*2],access=HEAPU32[layout.start/4+i*2+1];
      if(binding>=8||seen[binding]||access>3)return 0;
      seen[binding]=true;
      entries.push(access===3?{binding:binding,visibility:GPUShaderStage.COMPUTE,
        texture:{sampleType:'float',viewDimension:'2d',multisampled:false}}:
        {binding:binding,visibility:GPUShaderStage.COMPUTE,buffer:{type:access===2?'uniform':access?'storage':'read-only-storage'}});
    }
    var id=s.allocateResourceId();if(!id)return 0;
    if(!s.computeLayouts)s.computeLayouts={};
    device.pushErrorScope('validation');
    try {
      var group=device.createBindGroupLayout({entries:entries});
      s.pipelines[id]=device.createComputePipeline({layout:device.createPipelineLayout({bindGroupLayouts:[group]}),
        compute:{module:module,entryPoint:name}});
      s.computeLayouts[id]={group:group,entries:entries};s.pipelineStates[id]=0;s.lastPipelineId=id;
    } catch(error) {
      s.lastError='createComputePipeline failed: '+String(error);
      delete s.pipelines[id];delete s.computeLayouts[id];
    } finally {
      device.popErrorScope().then(function(error){
        if(s.pipelines[id])s.pipelineStates[id]=error?-1:1;
        if(error){++s.deviceErrors;s.lastError='compute pipeline '+id+' validation error: '+String(error.message);}
      }).catch(function(error){
        if(s.pipelines[id])s.pipelineStates[id]=-1;
        ++s.deviceErrors;s.lastError='compute pipeline validation failed: '+String(error);
      });
    }
    return s.pipelines[id]?id:0;
  },
  BE_WGPU_DispatchStorageCompute__deps: ['$BE_WGPU','BE_WGPU_RecordStorageCompute'],
  BE_WGPU_DispatchStorageCompute: function(id,ptr,count,x,y,z) {
    return _BE_WGPU_RecordStorageCompute(id,ptr,count,x,y,z,0,0);
  },
  BE_WGPU_DispatchStorageComputeIndirect__deps: ['$BE_WGPU','BE_WGPU_RecordStorageCompute'],
  BE_WGPU_DispatchStorageComputeIndirect: function(id,ptr,count,argsId,argsOffset) {
    if(!argsId)return 0;
    return _BE_WGPU_RecordStorageCompute(id,ptr,count,0,0,0,argsId,argsOffset);
  },
  BE_WGPU_RecordStorageCompute__deps: ['$BE_WGPU'],
  BE_WGPU_RecordStorageCompute: function(id,ptr,count,x,y,z,argsId,argsOffset) {
    var s=BE_WGPU, device=s.device, layout=s.computeLayouts&&s.computeLayouts[id];
    count=s.u32(count);x=s.u32(x);y=s.u32(y);z=s.u32(z);
    var span=s.checkedRange(ptr,count*12,HEAPU8.byteLength,4);
    var args=s.buffers[argsId];argsOffset=s.u32(argsOffset);
    if(s.ready!==1||!device||!layout||!s.pipelines[id]||s.pipelineStates[id]===-1||
       !span||count!==layout.entries.length||
       (argsId?(!args||!(args.usage&GPUBufferUsage.INDIRECT)||argsOffset%4||
         argsOffset>args.size||12>args.size-argsOffset):
         (!x||!y||!z||Math.max(x,y,z)>device.limits.maxComputeWorkgroupsPerDimension))||
       s.pass||(s.encoder&&!s.computeRecording))return 0;
    var bindings=[], used=[];
    for(var i=0;i<count;++i){
      var word=span.start/4+i*3,bufferId=HEAPU32[word],offset=HEAPU32[word+1],size=HEAPU32[word+2];
      if(layout.entries[i].texture){
        var tex=s.sampledTextures[bufferId];
        if(!tex||offset||size)return 0;
        bindings.push({binding:layout.entries[i].binding,resource:tex.view});continue;
      }
      var buffer=s.buffers[bufferId],kind=layout.entries[i].buffer.type,writable=kind==='storage',uniform=kind==='uniform';
      var logical=s.updateableBuffers[bufferId]?s.updateableBuffers[bufferId].logicalBytes:buffer&&buffer.size;
      if(!buffer||!size||size%4||offset>logical||size>logical-offset||
         (uniform?(!(buffer.usage&GPUBufferUsage.UNIFORM)||offset!==0||
           size>device.limits.maxUniformBufferBindingSize):
           (s.updateableBuffers[bufferId]||!(buffer.usage&GPUBufferUsage.STORAGE)||
            !s.storageFlags||!(s.storageFlags[bufferId]&(writable?8:136))||
            offset%device.limits.minStorageBufferOffsetAlignment||size>device.limits.maxStorageBufferBindingSize))||
         (argsId===bufferId&&writable)||used.some(function(b){return b.id===bufferId&&(b.writable||writable);}))return 0;
      used.push({id:bufferId,writable:writable});
      bindings.push({binding:layout.entries[i].binding,resource:{buffer:buffer,offset:offset,size:size}});
    }
    try {
      var group=device.createBindGroup({layout:layout.group,entries:bindings});
      if(!s.encoder){s.encoder=device.createCommandEncoder();s.computeRecording=true;}
      var pass=s.encoder.beginComputePass();
      try{pass.setPipeline(s.pipelines[id]);pass.setBindGroup(0,group);
        if(argsId)pass.dispatchWorkgroupsIndirect(args,argsOffset);else pass.dispatchWorkgroups(x,y,z);}
      finally{pass.end();}
      return 1;
    }catch(error){s.lastError='storage compute dispatch failed: '+String(error);return 0;}
  },
  BE_WGPU_CopyBufferRange__deps: ['$BE_WGPU'],
  BE_WGPU_CopyBufferRange: function(srcId,srcOffset,dstId,dstOffset,bytes) {
    var s=BE_WGPU,src=s.buffers[srcId],dst=s.buffers[dstId],shadow=s.updateableBuffers[srcId];
    srcOffset=s.u32(srcOffset);dstOffset=s.u32(dstOffset);bytes=s.u32(bytes);
    var logical=shadow?shadow.logicalBytes:src&&src.size;
    if(s.ready!==1||!s.device||!src||!dst||src===dst||s.updateableBuffers[dstId]||
       !(src.usage&GPUBufferUsage.COPY_SRC)||!(dst.usage&GPUBufferUsage.COPY_DST)||
       !s.bufferUsageFlags||!(s.bufferUsageFlags[dstId]&64)||
       !bytes||bytes%4||srcOffset%4||dstOffset%4||srcOffset>logical||bytes>logical-srcOffset||
       dstOffset>dst.size||bytes>dst.size-dstOffset||s.pass||(s.encoder&&!s.computeRecording))return 0;
    try{
      if(!s.encoder){s.encoder=s.device.createCommandEncoder();s.computeRecording=true;}
      s.encoder.copyBufferToBuffer(src,srcOffset,dst,dstOffset,bytes);return 1;
    }catch(error){s.lastError='buffer copy failed: '+String(error);return 0;}
  },
  // One bounded asynchronous staging request per logical C++ device; global
  // budget remains charged until the real GPU staging buffer is destroyed.
  BE_WGPU_BeginBufferReadback__deps: ['$BE_WGPU'],
  BE_WGPU_BeginBufferReadback: function(srcId,offset,bytes) {
    var s=BE_WGPU,device=s.device,src=s.buffers[srcId],shadow=s.updateableBuffers[srcId];
    offset=s.u32(offset);bytes=s.u32(bytes);var logical=shadow?shadow.logicalBytes:src&&src.size;
    if(!s.asyncReadbacks){s.asyncReadbacks={};s.asyncReadbackBytes=0;}
    if(!src||!(src.usage&GPUBufferUsage.COPY_SRC)||s.encoder||s.pass||!s.canIssueOrdinal()||
       !bytes||bytes%4||offset%4||offset>logical||bytes>logical-offset||
       bytes>16*1024*1024||bytes>32*1024*1024-s.asyncReadbackBytes||Object.keys(s.asyncReadbacks).length>=16)return 0;
    var id=s.allocateResourceId();if(!id)return 0;
    var entry={bytes:bytes,state:0,staging:null,cancelled:false,device:device};
    s.asyncReadbacks[id]=entry;s.asyncReadbackBytes+=bytes;
    entry.release=function(mapped,remove){
      try{
        if(entry.staging){if(mapped)entry.staging.unmap();entry.staging.destroy();}
        entry.staging=null;s.asyncReadbackBytes-=bytes;
        if(remove)delete s.asyncReadbacks[id];return true;
      }catch(error){
        ++s.deviceErrors;s.lastError='asynchronous staging release failed: '+String(error);
        entry.state=-1;entry.cancelled=true;return false;
      }
    };
    function fail(error){
      entry.state=-1;s.lastError='asynchronous buffer readback failed: '+String(error);
      if(!entry.staging){entry.release(false,entry.cancelled);return;}
      try{
        Promise.resolve(device.queue.onSubmittedWorkDone()).then(function(){entry.release(false,entry.cancelled);})
          .catch(function(e){++s.deviceErrors;s.lastError='readback staging retirement unproven: '+String(e);});
      }catch(e){++s.deviceErrors;s.lastError='readback staging retirement unproven: '+String(e);}
    }
    try{
      entry.staging=device.createBuffer({size:bytes,usage:GPUBufferUsage.COPY_DST|GPUBufferUsage.MAP_READ});
      var encoder=device.createCommandEncoder();encoder.copyBufferToBuffer(src,offset,entry.staging,0,bytes);
      device.queue.submit([encoder.finish()]);s.issueOrdinal(true);
      Promise.resolve(entry.staging.mapAsync(GPUMapMode.READ)).then(function(){
        entry.state=1;
        if(entry.cancelled)entry.release(true,true);
        else if(s.device!==device){entry.state=-1;entry.release(true,false);}
      }).catch(fail);
      return id;
    }catch(error){entry.cancelled=true;fail(error);return 0;}
  },
  BE_WGPU_PollBufferReadback__deps: ['$BE_WGPU'],
  BE_WGPU_PollBufferReadback: function(id,dst,bytes) {
    var s=BE_WGPU,entry=s.asyncReadbacks&&s.asyncReadbacks[id];
    var span=s.checkedRange(dst,bytes,HEAPU8.byteLength,1);
    if(!entry||entry.cancelled||!span||span.size!==entry.bytes)return -2;
    if(entry.state===0)return 0;
    if(entry.state<0){entry.cancelled=true;if(!entry.staging)delete s.asyncReadbacks[id];return -1;}
    try{
      var actual=new Uint8Array(entry.staging.getMappedRange());
      if(actual.byteLength!==span.size)throw new Error('readback extent mismatch');
      HEAPU8.set(actual,span.start);
      return entry.release(true,true)?1:-1;
    }catch(error){
      s.lastError='buffer readback delivery failed: '+String(error);entry.release(true,true);return -1;
    }
  },
  BE_WGPU_CancelBufferReadback__deps: ['$BE_WGPU'],
  BE_WGPU_CancelBufferReadback: function(id) {
    var s=BE_WGPU,entry=s.asyncReadbacks&&s.asyncReadbacks[id];
    if(!entry||entry.cancelled)return;
    entry.cancelled=true;
    if(entry.state===1)entry.release(true,true);
    else if(entry.state<0&&!entry.staging)delete s.asyncReadbacks[id];
  },
  BE_WGPU_SubmitStorageCompute__deps: ['$BE_WGPU'],
  BE_WGPU_SubmitStorageCompute: function() {
    var s=BE_WGPU;
    if(!s.computeRecording||!s.encoder||s.pass||s.frameTexture||!s.canIssueOrdinal())return 0;
    try{s.device.queue.submit([s.encoder.finish()]);}
    catch(error){s.lastError='storage compute submit failed: '+String(error);return 0;}
    finally{s.encoder=null;s.computeRecording=false;}
    return s.issueOrdinal(true);
  },

  BE_WGPU_PipelineValidationState__deps: ['$BE_WGPU'],
  BE_WGPU_PipelineValidationState: function(pipelineId) {
    var state = BE_WGPU.pipelineStates[pipelineId];
    return state === undefined ? -2 : state;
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
    var entry = BE_WGPU.updateableBuffers[bufferId];
    if (entry) {
      BE_WGPU.updateShadowBytes -= entry.shadow.byteLength;
      delete BE_WGPU.updateableBuffers[bufferId];
    }
    delete BE_WGPU.uniformBindGroups[bufferId];
    if(BE_WGPU.storageFlags)delete BE_WGPU.storageFlags[bufferId];
    if(BE_WGPU.bufferUsageFlags)delete BE_WGPU.bufferUsageFlags[bufferId];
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
    delete BE_WGPU.pipelineStates[pipelineId];
    delete BE_WGPU.pipelineInstances[pipelineId];
    delete BE_WGPU.pipelineTextured[pipelineId];
    if(BE_WGPU.computeLayouts)delete BE_WGPU.computeLayouts[pipelineId];
  },

  BE_WGPU_CreateDepth__deps: ['$BE_WGPU'],
  BE_WGPU_CreateDepth: function(width, height) {
    var s = BE_WGPU;
    if (s.ready !== 1) { s.lastError = 'BE_WGPU_CreateDepth: device not ready'; return 0; }
    var id = s.allocateResourceId();
    if (!id) return 0;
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

  BE_WGPU_CreateSampledTexture2D__deps: ['$BE_WGPU'],
  BE_WGPU_CreateSampledTexture2D: function(width,height,mips,srgb) {
    var s=BE_WGPU,device=s.device;
    width=s.u32(width);height=s.u32(height);mips=s.u32(mips);
    if(s.ready!==1||!device||!width||!height||!mips||mips>1+Math.floor(Math.log2(Math.max(width,height)))||
       Math.max(width,height)>device.limits.maxTextureDimension2D||(srgb!==0&&srgb!==1))return 0;
    var id=s.allocateResourceId();if(!id)return 0;
    var texture=null;
    try{
      texture=device.createTexture({size:[width,height],mipLevelCount:mips,format:srgb?'rgba8unorm-srgb':'rgba8unorm',
        usage:GPUTextureUsage.COPY_DST|GPUTextureUsage.TEXTURE_BINDING});
      var view=texture.createView({dimension:'2d',baseMipLevel:0,mipLevelCount:mips});
      s.sampledTextures[id]={texture:texture,view:view,width:width,height:height,mips:mips};return id;
    }catch(error){if(texture)texture.destroy();s.lastError='sampled texture creation failed: '+String(error);return 0;}
  },
  BE_WGPU_CopyBufferToSampledTexture2D__deps: ['$BE_WGPU'],
  BE_WGPU_CopyBufferToSampledTexture2D: function(srcId,offset,pitch,textureId,mip) {
    var s=BE_WGPU,src=s.buffers[srcId],entry=s.sampledTextures[textureId],shadow=s.updateableBuffers[srcId];
    offset=s.u32(offset);pitch=s.u32(pitch);mip=s.u32(mip);
    if(s.ready!==1||!s.device||!src||!entry||!(src.usage&GPUBufferUsage.COPY_SRC)||mip>=entry.mips||
       offset%512||pitch%256||s.pass||(s.encoder&&!s.computeRecording))return 0;
    var width=Math.max(1,Math.floor(entry.width/Math.pow(2,mip))),height=Math.max(1,Math.floor(entry.height/Math.pow(2,mip)));
    var logical=shadow?shadow.logicalBytes:src.size;
    if(pitch<width*4||offset>logical||pitch*height>logical-offset)return 0;
    try{
      if(!s.encoder){s.encoder=s.device.createCommandEncoder();s.computeRecording=true;}
      s.encoder.copyBufferToTexture({buffer:src,offset:offset,bytesPerRow:pitch,rowsPerImage:height},
        {texture:entry.texture,mipLevel:mip},[width,height,1]);return 1;
    }catch(error){s.lastError='sampled texture upload failed: '+String(error);return 0;}
  },
  BE_WGPU_DestroySampledTexture2D__deps: ['$BE_WGPU'],
  BE_WGPU_DestroySampledTexture2D: function(id) {
    var entry=BE_WGPU.sampledTextures[id];
    if(entry){entry.texture.destroy();delete BE_WGPU.sampledTextures[id];}
  },
  BE_WGPU_RetireResource__deps: ['$BE_WGPU', 'BE_WGPU_DestroyBuffer', 'BE_WGPU_DestroyDepth',
    'BE_WGPU_DestroyShaderModule', 'BE_WGPU_DestroyPipeline','BE_WGPU_DestroySampledTexture2D'],
  BE_WGPU_RetireResource: function(kind, resourceId) {
    var s = BE_WGPU;
    var tables = [s.buffers,s.depths,s.shaders,s.pipelines,s.sampledTextures];
    var table = tables[kind], resource = table && table[resourceId];
    if (!resource || !s.device) return;
    s.retireQueue.push({kind:kind,id:resourceId,table:table,resource:resource,device:s.device});
    if (s.retireScheduled) return;
    s.retireScheduled = true;
    Promise.resolve().then(function() {
      s.retireScheduled = false;
      var queue = s.retireQueue; s.retireQueue = [];
      var groups = new Map();
      for (var item of queue) {
        if (!groups.has(item.device)) groups.set(item.device, []);
        groups.get(item.device).push(item);
      }
      groups.forEach(function(items, device) {
        function release() {
          for (var item of items) {
            // The object must still be the same. In particular, repeat
            // retirement requests cannot destroy anything twice.
            if (item.table[item.id] !== item.resource) continue;
            if (item.kind === 0) _BE_WGPU_DestroyBuffer(item.id);
            else if (item.kind === 1) _BE_WGPU_DestroyDepth(item.id);
            else if (item.kind === 2) _BE_WGPU_DestroyShaderModule(item.id);
            else if (item.kind === 3) _BE_WGPU_DestroyPipeline(item.id);
            else if (item.kind === 4) _BE_WGPU_DestroySampledTexture2D(item.id);
          }
        }
        function failed(error) {
          // The live maps retain uncertain objects; do not destroy them.
          if (s.device === device) { s.deviceErrors++; s.lastError = 'resource retirement failed: ' + String(error); }
        }
        try { Promise.resolve(device.queue.onSubmittedWorkDone()).then(release).catch(failed); }
        catch(error) { failed(error); }
      });
    });
  },

  BE_WGPU_LastResourceId__deps: ['$BE_WGPU'],
  BE_WGPU_LastResourceId: function() { return BE_WGPU.nextId-1; },
  BE_WGPU_LiveResourcesInRange__deps: ['$BE_WGPU'],
  BE_WGPU_LiveResourcesInRange: function(first,last) {
    var s = BE_WGPU;
    if (!Number.isInteger(first)||!Number.isInteger(last)||first<=0||last<first||last>=s.nextId) return -1;
    var count=0;
    for (var table of [s.buffers,s.depths,s.shaders,s.pipelines,s.sampledTextures,s.asyncReadbacks||{}])
      for (var raw of Object.keys(table)) {
        var id=Number(raw);
        if (id>=first && id<=last) ++count;
      }
    return count;
  },

  BE_WGPU_RetireUniformPage__deps: ['$BE_WGPU', 'BE_WGPU_RetireResource'],
  BE_WGPU_RetireUniformPage: function(bufferId) {
    _BE_WGPU_RetireResource(0, bufferId);
  },

  BE_WGPU_BeginFrame__deps: ['$BE_WGPU','BE_WGPU_BeginRenderFrame'],
  BE_WGPU_BeginFrame: function(clearColorPtr, depthId, width, height) {
    var s = BE_WGPU;
    if (s.ready !== 1 || !s.context || (s.encoder&&!s.computeRecording) || s.pass ||
        s.surfaceW !== width || s.surfaceH !== height ||
        (s.captureEnabled && (!s.snapshot || s.snapshotW !== width || s.snapshotH !== height)) ||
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
    return _BE_WGPU_BeginRenderFrame(s.context.getCurrentTexture(),depth,r,g,b,a,0);
  },

  // Both production canvas and isolated verification use this exact encoder.
  BE_WGPU_BeginRenderFrame__deps: ['$BE_WGPU'],
  BE_WGPU_BeginRenderFrame: function(texture,depth,r,g,b,a,probe) {
    var s=BE_WGPU;
    if(s.pass||(s.encoder&&!s.computeRecording))return 0;
    try {
      s.frameTexture=texture;
      s.frameIsProbe=!!probe;
      if(!s.encoder)s.encoder = s.device.createCommandEncoder();
      s.computeRecording=false;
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
      s.currentInstanced=false;s.currentTextured=false;
      return 1;
    } catch(error) {
      s.lastError='begin render frame failed: '+String(error);
      s.pass=null;s.encoder=null;s.frameTexture=null;s.frameIsProbe=false;s.computeRecording=false;
      return 0;
    }
  },

  BE_WGPU_CreateInstanceProbeSurface__deps: ['$BE_WGPU'],
  BE_WGPU_CreateInstanceProbeSurface: function(width,height) {
    var s=BE_WGPU;
    if(s.ready!==1||!s.device||s.probeColor||s.probeSurfaceRetired!==1||s.encoder||width!==64||height!==64)return 0;
    try {
      s.probeColor=s.device.createTexture({size:[64,64],format:s.format,
        usage:GPUTextureUsage.RENDER_ATTACHMENT|GPUTextureUsage.COPY_SRC});
      s.probeSurfaceRetired=0;
      return 1;
    } catch(error){s.lastError='instance probe surface: '+String(error);return 0;}
  },
  BE_WGPU_ReleaseInstanceProbeSurface__deps: ['$BE_WGPU'],
  BE_WGPU_ReleaseInstanceProbeSurface: function() {
    var s=BE_WGPU,t=s.probeColor;
    if(s.encoder&&s.frameIsProbe)return;
    s.probeColor=null;
    if(!t)return;
    var device=s.device;
    function fail(error){
      s.probeSurfaceRetired=-1;s.unprovenRetirements.push(t);
      s.lastError='instance probe surface retirement failed: '+String(error);
    }
    try {
      Promise.resolve(device.queue.onSubmittedWorkDone()).then(function(){
        t.destroy();s.probeSurfaceRetired=1;
      }).catch(fail);
    } catch(error){fail(error);}
  },
  BE_WGPU_InstanceProbeSurfaceRetired__deps: ['$BE_WGPU'],
  BE_WGPU_InstanceProbeSurfaceRetired: function(){return BE_WGPU.probeSurfaceRetired;},
  BE_WGPU_BeginInstanceProbeFrame__deps: ['$BE_WGPU','BE_WGPU_BeginRenderFrame'],
  BE_WGPU_BeginInstanceProbeFrame: function(clearColorPtr,depthId,width,height) {
    var s=BE_WGPU,depth=s.depths[depthId];
    var span=s.checkedRange(clearColorPtr,16,HEAPF32.byteLength,4);
    if(s.ready!==1||!s.probeColor||(s.encoder&&!s.computeRecording)||s.pass||width!==64||height!==64||
       !depth||depth.width!==64||depth.height!==64||!span)return 0;
    var i=span.start/4;
    return _BE_WGPU_BeginRenderFrame(s.probeColor,depth,HEAPF32[i],HEAPF32[i+1],
                                     HEAPF32[i+2],HEAPF32[i+3],1);
  },

  BE_WGPU_SetPipeline__deps: ['$BE_WGPU'],
  BE_WGPU_SetPipeline: function(pipelineId) {
    var s = BE_WGPU;
    var pipeline = s.pipelines[pipelineId];
    if (!s.pass || !pipeline || (s.computeLayouts&&s.computeLayouts[pipelineId])) { s.lastError = 'BE_WGPU_SetPipeline: invalid pass or graphics pipeline'; return; }
    s.pass.setPipeline(pipeline);
    s.currentPipeline = pipeline;
    s.currentInstanced=!!s.pipelineInstances[pipelineId];s.currentTextured=!!s.pipelineTextured[pipelineId];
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

  BE_WGPU_DrawIndexed__deps: ['$BE_WGPU','BE_WGPU_RecordPreviewDraw'],
  BE_WGPU_DrawIndexed: function(indexCount, bufferId, offset) {
    return _BE_WGPU_RecordPreviewDraw(indexCount,1,0,0,bufferId,offset,0,0);
  },
  BE_WGPU_DrawIndexedInstanced__deps: ['$BE_WGPU','BE_WGPU_RecordPreviewDraw'],
  BE_WGPU_DrawIndexedInstanced: function(indexCount,instanceCount,firstInstance,instanceId,bufferId,offset) {
    return _BE_WGPU_RecordPreviewDraw(indexCount,instanceCount,firstInstance,instanceId,bufferId,offset,0,0);
  },
  BE_WGPU_DrawIndexedTextured__deps: ['$BE_WGPU','BE_WGPU_RecordPreviewDraw'],
  BE_WGPU_DrawIndexedTextured: function(indexCount,uvId,textureId,bufferId,offset) {
    return _BE_WGPU_RecordPreviewDraw(indexCount,1,0,0,bufferId,offset,uvId,textureId);
  },
  BE_WGPU_RecordPreviewDraw__deps: ['$BE_WGPU'],
  BE_WGPU_RecordPreviewDraw: function(indexCount,instanceCount,firstInstance,instanceId,bufferId,offset,uvId,textureId) {
    var s = BE_WGPU;
    var buffer = s.buffers[bufferId];
    if (!s.pass || !s.currentPipeline || !s.uniformLayout || !buffer ||
        indexCount <= 0 || instanceCount<=0 || firstInstance<0 || offset < 0 ||
        offset % s.device.limits.minUniformBufferOffsetAlignment !== 0 ||
        offset + 64 > buffer.size) {
      s.lastError = 'BE_WGPU_DrawIndexed: invalid uniform page or draw state';
      return 0;
    }
    var instanceBuffer=s.buffers[instanceId],shadow=s.updateableBuffers[instanceId];
    if(s.currentInstanced) {
      var records=instanceBuffer?Math.floor((shadow?shadow.logicalBytes:instanceBuffer.size)/64):0;
      if(!instanceBuffer||!(instanceBuffer.usage&GPUBufferUsage.VERTEX)||
         firstInstance>=records||instanceCount>records-firstInstance) {
        s.lastError='WebGPU instance range or usage invalid';return 0;
      }
    } else if(instanceId||firstInstance) {
      s.lastError='WebGPU explicit matrix pipeline required';return 0;
    }
    var uv=s.buffers[uvId],texture=s.sampledTextures[textureId];
    if(s.currentTextured){
      if(!uv||!(uv.usage&GPUBufferUsage.VERTEX)||uv.size<8||!texture||instanceCount!==1||firstInstance||instanceId||
         !s.previewTextureLayout||!s.previewSampler)return 0;
    }else if(uvId||textureId)return 0;
    try {
      if(s.currentInstanced)s.pass.setVertexBuffer(1,instanceBuffer);
      if(s.currentTextured){
        s.pass.setVertexBuffer(1,uv);
        if(!texture.graphicsBindGroup)texture.graphicsBindGroup=s.device.createBindGroup({
          layout:s.previewTextureLayout,entries:[{binding:0,resource:texture.view},{binding:1,resource:s.previewSampler}]});
        s.pass.setBindGroup(1,texture.graphicsBindGroup);
      }
      if (!s.uniformBindGroups[bufferId]) {
        s.uniformBindGroups[bufferId] = s.device.createBindGroup({
          layout: s.uniformLayout,
          entries: [{ binding: 0, resource: { buffer: buffer, offset: 0, size: 64 } }],
        });
      }
      s.pass.setBindGroup(0, s.uniformBindGroups[bufferId], [offset]);
      s.pass.drawIndexed(indexCount,instanceCount,0,0,firstInstance);
      s.drawIndex++;
      return 1;
    } catch (error) {
      s.lastError = 'draw recording failed: ' + String(error);
      return 0;
    }
  },

  // Draw only ordinary preview layouts: nonzero GPU-generated firstInstance
  // is outside this scope (the optional WebGPU feature is not negotiated).
  BE_WGPU_DrawIndexedIndirect__deps: ['$BE_WGPU'],
  BE_WGPU_DrawIndexedIndirect: function(argsId,argsOffset,count,bufferId,offset) {
    var s=BE_WGPU,args=s.buffers[argsId],buffer=s.buffers[bufferId];
    argsOffset=s.u32(argsOffset);count=s.u32(count);
    if(!s.pass||!s.currentPipeline||s.currentInstanced||s.currentTextured||!s.uniformLayout||!buffer||!args||
       !(args.usage&GPUBufferUsage.INDIRECT)||!count||count>1024||argsOffset%4||
       argsOffset>args.size||count*20>args.size-argsOffset||offset<0||
       offset%s.device.limits.minUniformBufferOffsetAlignment||offset+64>buffer.size)return 0;
    try{
      if(!s.uniformBindGroups[bufferId])s.uniformBindGroups[bufferId]=s.device.createBindGroup({
        layout:s.uniformLayout,entries:[{binding:0,resource:{buffer:buffer,offset:0,size:64}}]});
      s.pass.setBindGroup(0,s.uniformBindGroups[bufferId],[offset]);
      for(var i=0;i<count;++i)s.pass.drawIndexedIndirect(args,argsOffset+i*20);
      s.drawIndex+=count;return 1;
    } catch(error){s.lastError='indirect draw recording failed: '+String(error);return 0;}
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
    s.currentInstanced=false;s.currentTextured=false;
    s.frameIsProbe=false;
    s.computeRecording=false;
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
    if (!s.encoder || s.pass || !s.frameTexture || (!s.frameIsProbe && s.captureEnabled && !s.snapshot)) {
      s.lastError = 'BE_WGPU_Submit: invalid frame state'; return 0;
    }
    if (!s.canIssueOrdinal()) return 0;
    try {
      if (!s.frameIsProbe && s.captureEnabled) s.encoder.copyTextureToTexture(
        { texture: s.frameTexture },
        { texture: s.snapshot },
        [s.snapshotW, s.snapshotH, 1]);
      s.device.queue.submit([s.encoder.finish()]);
      if (!s.frameIsProbe) {
        if(s.captureEnabled)++s.snapshotCopies;
        s.snapshotReady=s.captureEnabled;
        s.lastDrawCount=s.drawIndex;
      }
    } catch (error) {
      s.lastError = 'frame submit failed: ' + String(error);
      if(!s.frameIsProbe)s.snapshotReady = false;
      return 0;
    } finally {
      s.encoder = null;
      s.frameTexture = null;
      s.frameIsProbe=false;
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

  // Four disjoint sample positions: record zero must be clear, records 1/2/3
  // green. Read real offscreen texture after submission, not CPU geometry.
  BE_WGPU_VerifyInstancePixelsStart__deps: ['$BE_WGPU','BE_WGPU_VerifyProbePixelsStart'],
  BE_WGPU_VerifyInstancePixelsStart: function() {return _BE_WGPU_VerifyProbePixelsStart(0,0,0);},
  BE_WGPU_VerifyIndirectPixelsStart__deps: ['$BE_WGPU','BE_WGPU_VerifyProbePixelsStart'],
  BE_WGPU_VerifyIndirectPixelsStart: function() {return _BE_WGPU_VerifyProbePixelsStart(1,0,0);},
  BE_WGPU_VerifyTexturedPixelsStart__deps: ['$BE_WGPU','BE_WGPU_VerifyProbePixelsStart'],
  BE_WGPU_VerifyTexturedPixelsStart: function(ptr,bytes) {return _BE_WGPU_VerifyProbePixelsStart(2,ptr,bytes);},
  BE_WGPU_VerifyProbePixelsStart__deps: ['$BE_WGPU'],
  BE_WGPU_VerifyProbePixelsStart: function(strict,ptr,bytes) {
    var s=BE_WGPU,device=s.device,texture=s.probeColor,staging=null;
    if(s.ready!==1||!device||!texture||s.encoder||s.probePixelsState===0)return 0;
    var span=strict===2?s.checkedRange(ptr,bytes,HEAPU8.byteLength,1):null;
    if(strict===2&&(!span||span.size!==16))return 0;
    var expected=span?HEAPU8.slice(span.start,span.end):null,bgra=s.format==='bgra8unorm';
    s.probePixelsState=0;
    function fail(error){
      s.probePixelsState=-1;s.lastError='instance pixel verification: '+String(error);
      if(staging)s.retireDetached(staging,'instance pixel staging');
    }
    try {
      staging=device.createBuffer({size:1024,usage:GPUBufferUsage.COPY_DST|GPUBufferUsage.MAP_READ});
      var encoder=device.createCommandEncoder(),xs=[9,24,39,54];
      for(var i=0;i<4;i++)encoder.copyTextureToBuffer(
        {texture:texture,origin:{x:xs[i],y:32}},
        {buffer:staging,offset:i*256,bytesPerRow:256,rowsPerImage:1},[1,1,1]);
      device.queue.submit([encoder.finish()]);
      staging.mapAsync(GPUMapMode.READ).then(function(){
        var pixels=new Uint8Array(staging.getMappedRange()),ok=s.device===device;
        for(var i=0;i<4&&ok;i++){
          var o=i*256;
          ok=expected?pixels[o+(bgra?2:0)]===expected[i*4]&&pixels[o+1]===expected[i*4+1]&&
              pixels[o+(bgra?0:2)]===expected[i*4+2]&&pixels[o+3]===expected[i*4+3]:
              strict?pixels[o]===0&&pixels[o+2]===0&&pixels[o+3]===255&&pixels[o+1]===(i===0?0:255):
              pixels[o]<=5&&pixels[o+2]<=5&&pixels[o+3]>=240&&(i===0?pixels[o+1]<=5:pixels[o+1]>=240);
        }
        staging.unmap();staging.destroy();staging=null;
        s.probePixelsState=ok?1:-1;
        if(!ok)s.lastError='instance probe pixels mismatched expected clear/green pattern';
      }).catch(fail);
      return 1;
    } catch(error){fail(error);return 0;}
  },
  BE_WGPU_VerifyInstancePixelsPoll__deps: ['$BE_WGPU'],
  BE_WGPU_VerifyInstancePixelsPoll: function(){return BE_WGPU.probePixelsState;},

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
      var buffer = s.readBuf, format = s.format;
      buffer.mapAsync(GPUMapMode.READ).then(function() {
        var data = new Uint8Array(buffer.getMappedRange());
        // Canvas prefers RGBA or BGRA; the public pixel ABI always returns
        // RGBA unsigned, including when a resize/reconfigure is in flight.
        var red = format === 'bgra8unorm' ? data[2] : data[0];
        var blue = format === 'bgra8unorm' ? data[0] : data[2];
        s.readResult = ((red << 24) | (data[1] << 16) | (blue << 8) | data[3]) >>> 0;
        buffer.unmap();
        s.finishReadback(buffer);
      }).catch(function(error) {
        s.deviceErrors++;
        s.lastError = 'readback mapAsync failed: ' + String(error && error.message ? error.message : error);
        s.readResult = -2;
        s.finishReadback(buffer);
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
