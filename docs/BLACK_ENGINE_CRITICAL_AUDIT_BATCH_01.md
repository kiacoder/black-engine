# Black Engine critical audit batch 01 — WEB-01 and BE-001–003

Date: 2026-12-23. Audited baseline: 149008ec57f0c5cb817a0540076ffe704e9177c3. Scope: the four critical report entries, necessary browser link closure (WEB-02), and their focused regression gates. Do not equate reported severity with demonstrated reproducibility.

## WEB-01 / WEB-02 — browser compile/link recovery

The 33 renderer compiler failures were reproduced with Emscripten 7.0.0. Shared code included a Windows-only environment helper and types, plus incompatible size deduction on 32-bit WASM. The correction uses the portable environment helper and explicit sizes; the missing chrono include in weather code is present. One shared Python build driver replaces divergent PowerShell source manifests and includes full mesh/Horizon/skin dependency closure. The three historical Windows wrappers remain supported.

| Target | Actual full compile/link and WebAssembly module validation | WASM bytes | SHA-256 |
| --- | --- | ---: | --- |
| WebGL 2 | PASS | 3452459 | c6a85fcb39796a1eea2f0cfef0d7500305cb42d1e29930adffc76ce600b76fa8 |
| WebGL 1 | PASS | 3451989 | a6079478a0a761546ecf11e23ce80e5c066a5795594d9ac7001b1a7cbd889dc1 |
| WebGPU | PASS | 3450415 | 1cc692d6329fac91d12537d554b75e59249bd09528e04b53c4d7582a14164b96 |

Evidence is limited to this toolchain, compile/link and WASM validity, not interactive rendering or individually reported web runtime issues. Emscripten 4.0.9 was separately requested: pinned official SDK metadata was obtained but the official prerequisite download returned HTTP 403 (service not available in the location). Do not report 4.0.9 as locally tested. Browser CI provides a regular hosted compilation gate.

## BE-001 — confirmed PSO library lifetime violation

The engine passes a vector's memory to ID3D12Device1::CreatePipelineLibrary. Microsoft documents that the memory is borrowed until the returned library is released, not copied. The old declarations placed the vector after the COM pointer, so reverse member destruction freed the input before the library. It is now declared ahead of native device state, so it survives all native objects. See [Microsoft API contract](https://learn.microsoft.com/windows/win32/api/d3d12/nf-d3d12-id3d12device1-createpipelinelibrary).

A new test uses unique temporary LOCALAPPDATA, creates a graphics PSO, fences retired resources, destroys the device, and repeats using a persisted library (11 proven warm hits across 12 cycles). It never alters the existing user cache. Both adapters passed 12 baseline lifetimes (24 total); the old intermittent access violation was not reproduced in this window. On the fixed build both adapters completed normal and debug/GPU-validation/DRED-requested runs (48 lifetimes, 44 warm hits). Do not confuse a confirmed API contract fix with a proven sole cause of the historical intermittent crash. Keep the prior failure history and do not swallow process exit codes. Full integrated monolithic NVIDIA RHI passed (71.969 s, 30 frames). Intel iGPU failed with Windows access violation 0xC0000005 (77.671 s; last flushed checkpoint was GPU timestamp verification). Windows Application log: fault module ucrtbase.dll, offset 0xeebf1. Buffered output means this does not establish exact crash phase. BE-001 remains open despite the demonstrated cache lifetime correction. The test target is included in Windows CI compilation; actual physical GPU runs are explicit local qualification, not hosted CI evidence.

## BE-002 — D3D12 Horizon startup

See [detailed startup qualification](BLACK_ENGINE_BE002_STARTUP_QUALIFICATION.md) and [proof](BLACK_ENGINE_BE002_STARTUP_PROOF.json). Historical online 131.94 s versus offline 14.05 s. Rebuilt default cold 42.00 s, warm 12.203 s, cloud-off 11.672 s and online control 117.266 s. All three cumulus PPM hashes identical; no deadline extension. Original 55 s gate passed for the three intended fast cases. Final integrated executable again passed 3/3: 39.375 s default, 11.329 s fast, 10.531 s clear, exactly matching previous image hashes. Cold PSO compilation remains hardware dependent.

## BE-003 — Mat4 bounds

Mat4::at originally flattened indices before validation: (0,4) and (1,-1) aliased valid adjacent cells. Both mutable and const overloads now independently check row/column before multiplication and fail fast with a diagnostic; valid row-major layout and noexcept ABI retained. Matrix math fixed-index optimized loops retain vectorization. 140 refusal probes across Windows Debug/Release, Ubuntu Release, ASan/UBSan, and no-exceptions configurations passed. Valid 16-cell test and prior matrix tests passed. Windows and Linux test registration now includes bounds probes. Integrated MSVC and Ubuntu WSL GCC CTest black_math and black_math_bounds: 2/2 pass on each. PortableResearch.cmake explicitly registers and builds both tests so Linux CI can exercise them.

## Remaining scope

New report GPU-12 (infinite staging wait on device removal), GPU-11 (SPIR-V/header mismatch), TEST-03 (uncovered CI scripts), runtime web defects, and RGBE old-format policy are separate findings. No false claim of production readiness. The earlier GLSL 239-pass count is withdrawn pending re-verification. Preserve original audit evidence in the local unified dashboard rather than publishing raw vulnerability findings.

[Machine-readable proof](BLACK_ENGINE_CRITICAL_AUDIT_BATCH_01_PROOF.json)


## Local-main requalification — 2026-12-24

The existing main branch was fast-forwarded to the already-current baseline `149008e` and checked out in the existing engine-only worktree; the historical dirty checkout remains detached with all edits intact. No new folder, branch, checkout or source copy was made. The pending critical-audit repair sources are present on local main; no commit or push was performed.

Rebuilt the existing Release `rhi_d3d12_tests` and `black_math_tests` targets using the existing native build tree. Native Windows CTest `black_math` and `black_math_bounds` both passed (2/2). On Intel UHD Graphics, the full D3D12 suite exited 0 twice: normal 78.86 s, and debug/DRED requested 88.30 s. Both emitted the explicit device teardown completion marker. This is a useful non-reproduction, not proof that the historical intermittent access violation is eliminated. BE-001 remains open. Browser SDK compatibility/hosted CI and broad runtime browser checks remain unverified; the prior three locally verified browser compile/link results and the Horizon 3/3 startup results are unchanged. No fresh browser or Horizon capture run is claimed.


## Lifetime hardening and post-merge browser requalification — 2026-12-24

Directly on unified local main after `fa3c7c6`, the three existing browser output directories were rebuilt sequentially using installed Emscripten 7.0.0. WebGL 2, WebGL 1 and WebGPU each linked and passed WebAssembly.validate. All three SHA-256 values exactly matched the earlier documented audit artifacts (c6a85fcb39796a1eea2f0cfef0d7500305cb42d1e29930adffc76ce600b76fa8, a6079478a0a761546ecf11e23ce80e5c066a5795594d9ac7001b1a7cbd889dc1, 1cc692d6329fac91d12537d554b75e59249bd09528e04b53c4d7582a14164b96). The older 4.0.9 SDK remains unavailable locally after the original official download refusal; no hosted CI or interactive browser claim.

D3D12 cache saving now publishes only a completed, flushed temporary file via replacement, preserving the prior cache on a refused write or replacement. An optional cache failure no longer throws through destruction. Resize refuses a failed queue wait before invalidating swap-chain resources; teardown reports stages with opt-in lifetime tracing, and the full test explicitly cleans up its hidden Win32 window after device destruction.

The existing native Release build rebuilt both D3D12 targets. Each physical adapter (Intel UHD and NVIDIA RTX 4060 Laptop) passed 14 device lifetimes, 12 warm cache hits, and the real locked-publication refusal with the prior cache byte-identical and warm reload verified; no temporary residue. Both monolithic native suites passed their resize failure/recovery, actual rendering/compute assertions, device teardown and hidden-window cleanup, exiting 0 (Intel 194.56 s, NVIDIA 179.762 s; uncontrolled direct-run wall times, not a performance improvement claim). Previous intermittent access violation remains historically unresolved: no recurrence in these runs, no root-cause exclusivity claim. The earlier Horizon startup and matrix qualification scope is unchanged. No new repository, branch or source clone.

## GPU upload lifetime follow-up — 2026-12-24

The remaining staging-ring wait (GPU-12, related reliability work) was removed. The ring now reuses memory only with observed completion; otherwise it uses the existing overflow upload path. Observed device removal refuses the upload. The production scheduling predicate has ten compile-time cases covering completed, queued, in-flight, removed, and invalid states. Both existing native Release targets compiled. A focused hardware test for each adapter queued a ring-sized upload plus a small spill, then proved fence completion and a subsequent ring reuse. Exact GPU readbacks of both ends of the first upload, the spill and the later wrapped upload passed on Intel UHD and NVIDIA RTX 4060 Laptop. Staging trace confirmed one spill in each initial batch and no spill in the subsequent batch. The full cache-lifetime regression also passed on both adapters (28 device lifetimes, 24 warm hits, locked publication and warm reload). No physical device removal was induced; the removed-state predicate is deterministic synthetic coverage. The monolithic D3D12 test compiled but was not re-run in this follow-up. Historical BE-001 intermittent crash remains open and Emscripten 4.0.9 is still unavailable locally. No new checkout or push.

## Browser runtime and historical crash forensics — 2026-12-24

Browser commit `ee3dba5` explicitly requests WebGL1 or WebGL2 in their respective builds and verifies the registered context's major version using Emscripten context attributes (WEB-10/11). All three harnesses now project the sample cube's readback coordinate from vertical FOV and camera distance, rather than using a fixed width fraction that can read the clear color in an ultrawide viewport. The existing verification scripts share one real-time harness-owned verification result, use a disposable browser instance, and close it on completion. No second module is created for WebGL1. The previous fixed-coordinate WebGL1/2 tests actually returned the clear color at 518x101; the corrected tests pass.

| Final browser build | Emscripten 7.0.0 compile/link and WASM validation | Chrome 159, 320x200 | Chrome 159, 518x101 |
| --- | --- | --- | --- |
| WebGL2 | PASS, 3451179 bytes | PASS, pixel 114,109,243, GL errors 0 | PASS, pixel 112,110,243, GL errors 0 |
| WebGL1 | PASS, 3450659 bytes | PASS, pixel 114,109,243, GL errors 0 | PASS, pixel 112,110,243, GL errors 0 |
| WebGPU | PASS, 3450415 bytes | PASS, pixel 111,110,244, device errors 0 | PASS, pixel 112,110,243, device errors 0 |

Final WASM SHA-256: WebGL2 e80096e4a93e164c21c80f4d436f9e9c18ab4804ad1151dd80f147b164bc54a0; WebGL1 df59c90a953fdd122e5c9e17c0e299f1ac943167fff0a9ea315eaf8d45d5545d; WebGPU 1cc692d6329fac91d12537d554b75e59249bd09528e04b53c4d7582a14164b96. Each test served only the three public harness artifacts on loopback. The positive tests cover the exact backend contexts and sample rendering, not deliberate wrong-context injection, interactive resizing or other independent WebGPU runtime findings. WebGPU used normal browser capabilities; older SDK 4.0.9 remains unavailable locally.

The existing Windows crash dump from 2026-12-23 17:53:04 UTC was located and inspected locally. It confirms the historical access violation occurred in a CRT memory-copy function (matching installed CRT image and exported memcpy/memmove interval), called from D3D12Core, followed by an engine frame according to the matching system-image unwind metadata. The old optimized engine image no longer matches the current image, and its dump has no usable RSDS debug record, so the exact engine call cannot be named reliably. This supports investigating D3D12 resource lifetimes but does not prove that the earlier pipeline-library lifetime fix was the sole cause. No raw dump, memory contents or addresses were published.

The existing Windows Release regression targets now generate matching PDBs while retaining optimization and link folding. Both test executables rebuilt successfully; their PE CodeView GUID and age were verified against their PDB info streams. Both physical adapters passed the symbolized staging/cache-lifetime regression (28 device lifetimes, 24 warm hits total). The complete optimized, symbolized Intel UHD regression also passed with debug/DRED requested and lifetime tracing enabled: 30 frames, GPU timestamps, compute readbacks, resize refusal/recovery, explicit device teardown and hidden-window cleanup; exit 0 in 150.15 seconds. Preserve a matching executable/PDB if a new crash occurs; do not overwrite them by rebuilding before diagnosis. BE-001 remains historically unresolved; this non-reproduction does not prove a sole cause.

## WebGPU lifetime, live resize and readback follow-up — 2026-12-24

WEB-03, WEB-04, WEB-07 and WEB-08 received related repairs on local main. Shader-module retirement now drops the WebGPU object reference instead of invoking an unsupported method. Snapshot extent is updated alongside the canvas on resize; old snapshots retire after already-submitted work completes. Frame recording checks attachment extents, and readback refuses an unavailable snapshot or out-of-bounds coordinate. The unsigned RGBA result is now represented exactly as a double across the verification ABI, distinct from negative pending/failure states. After a terminal result the caller can issue a fresh request; an outstanding request retains its coordinates.

The new `node tools/browser/verify_webgpu_shim.mjs` regression passed locally and is registered in the browser CI workflow (hosted matrix not run). It exercises the actual shim with API-shaped mock objects, including shader retirement, white and near-white unsigned words, repeated readbacks, invalid dimensions/coordinates, and deferred retirement of an old snapshot. The separate Chrome harness test creates and retires a real shader module, and verifies two distinct actual GPU pixels per extent. In one browser/device session the initial 320x200, shrink to 160x120, and grow to 320x200 all passed with rendered sample colors differing from the clear pixel (6,9,14) and zero device errors. The 518x101 ultrawide case also passed. The white/near-white results are deterministic shim coverage, not physical white-pixel captures.

All three Emscripten 7.0.0 targets rebuilt and passed WebAssembly.validate. Fresh final WASM size and SHA-256: WebGL2 3451174 bytes, 0117b2a79205b0e5cd558619c8d133060c132a4267935c205db9fb13b7e5d971; WebGL1 3450654 bytes, 24411b0396bd7723583f116034501228613ca78189a67afb679f0be066d13334; WebGPU 3450888 bytes, cc8190f8d017b898585b31a6a7aa84743c0926bbb6ba8944b962993a2d6ac2ae. Both WebGL backends retained their 320x200 and 518x101 sample pixel checks. No new SDK installation, hosted CI, physical device-loss test, or D3D12 requalification is claimed. WEB-01's older SDK and BE-001's exact historical cause remain open. Other WebGPU findings are separate.
