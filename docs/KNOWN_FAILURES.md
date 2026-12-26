# Black Engine — known failures, caveats and unverified areas

## Current audit reconciliation (2026-12-25)

At [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8), 100/179 scoped findings were verified and retired from the active view. The 79 carry-over records are GPU/Core only. BE-001 historical D3D12 cause, physical Linux native graphics, broader renderer and interchange gates remain open. BE-029 minimal native editor and BE-030 Windows accessibility were verified; nested/persistent authoring, formal whole-product accessibility compliance, and physical controller are not claimed. Older dated notes below retain their original scope. [Full audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

## Material mip/upload, page reader and sampler optimization (2026-12-26)

- A6-F-31 (verified scoped repair): the 256 possible sRGB decode inputs are evaluated once with the original float transfer; native large mip levels use at most four independent row workers (single-threaded WASM retains the same reduction order), and bounded per-texel normal lengths use sqrt. The 1031x1025 fixture compared serial and parallel RGBA8 bytes exactly for both color and normal chains. Each new authored material now stages its maps before recording, submits one command list for all maps, then publishes only after successful upload and parameter creation. Actual D3D12/Vulkan material contracts each produced 24 image uploads in six material submissions instead of 24 per-image submissions, with no repeat uploads and byte-identical mode/view replays. Scene-wide batching and a shared staging ring remain future work; no cold-scene timing claim.
- A6-F-42 (partial): the native worker or cooperative browser Poll now owns one lazy-open stream per Start/Stop lifetime, clears EOF before seeking, and closes after worker join. The regression verified three exact reads (including backwards seek) with one file open, short-read recovery without reopening, cancellation, limits, and restart. GPU eviction uses hashed protected IDs; the native D3D12 and Vulkan page-cache/runtime tests passed (1.80s and 0.98s). Per-page buffer packing and multi-page submissions remain unresolved.
- A6-F-40 (partial): all graphics pipeline samplers borrow device-owned cache entries using two address modes per axis and five validated anisotropy levels (20 maximum). Cache entries outlive pipeline and descriptor retirement; failed pipeline creation leaves only valid bounded cache entries. Actual Vulkan contract measured four sampler creates and 29 cache hits while rendering eight material PSO variants, identical repeat and changing-view pixels. Signal fences and live-object retirement lookup remain unresolved; no timeline-semaphore or full finding closure claim.
- Native material and page-reader CPU CTests passed; strict GCC 15 syntax and Emscripten 7.0.0 syntax passed for affected units. GPU tests were individually gated; no unsafe hardware stress was added.

## Material startup, snapshots and render work buffers (2026-12-26)

- **A3-PERF-01 (verified scoped repair):** Per-renderer caller-owned packed light, axis-layout, update and transaction scratch buffers now retain capacity and swap the accepted snapshot only on success. Both warm CPU oracles made 64 exact repeated calls with only their two preallocated buffers, preserved output on invalid input and rejected scratch aliasing. Semantic finite world/view-projection comparisons use typed float arrays; serialized shader/pixel and other exact-byte cache comparisons remain deliberately bitwise. Material pipeline lookup is a hashed sparse cache. Native D3D12/Vulkan material tests with local lights and changing views returned to byte-identical reference pixels on all three material patterns. No unmeasured universal frame-time claim.
- **A6-F-28 (verified eager-startup repair):** Removed the four eager material PSO cross-product loops (16 + 64 + 64 + 256). Shader families still initialize, and the same immutable sampler/raster/layout resolver creates only used variants before encoder recording. Native material contracts observed 0 material PSOs after initialization, four first-use variants for repeated materials, eight with an additional authored sampler combination, and no new variants on rerender. Observed initialization 787.234 ms D3D12 / 1335.89 ms Vulkan in the local environment, not a controlled cold-cache speedup comparison. The D3D12 PSO library key now includes serialized root signature and named raster/blend/depth/input fields, not just shader/format fields; four live-resource lifetimes and three warm-cache hits passed. Static samplers are retained; a separate dynamic sampler architecture is not claimed.
- **A6-F-30 (verified descriptor overhead repair):** Native default snapshot reuse is mode 2 (explicit 0 off, 1 single, 2 multi). 128 two-way sets (256 entries plus last-entry shortcut) use command-list epochs for O(1) metadata invalidation. D3D12 groups all validated pixel SRV/CBV ranges into one contiguous descriptor table per draw, preserving immutable descriptor storage and the original shader registers; Vulkan binds one immutable set. Actual D3D12/Vulkan contracts passed exact RGBA for off/default/explicit multi: four repeated draws built 4/1/1 snapshots, alternating draws 4/2/2, unique draws 4/4/4, one native table/set bind per request. Local-light moving-view replay also remained byte-identical. Root-CBV-specific and dynamic-sampler redesign or universal FPS gains are not claimed. Historical BEP-009/010 opt-in findings are superseded by this scoped default, not retroactively changed.
- **CI correction:** Previous 4184b54 passed six hosted workflows but both Linux compilers rejected an unused disabled-producer variable in the new frame-graph test. The test now checks the producer handle; local strict GCC syntax and native frame graph regression passed. Hosted confirmation follows the new push.

## Conditional schedules, scene orientation and limit telemetry (2026-12-26)

- **BE-039 (verified scoped repair):** Required passes remain mandatory; optional passes can be explicitly toggled before compilation with fresh hazards, lifetime/alias and cache planning. Execution can skip the body of an opted-in non-writing/non-present pass with no explicit dependents, while keeping its planned transitions and not timing nonexistent work. Missing required passes and invalid dependencies identify the pass by name. CPU recording-interface oracle passed actual schedule transitions, disabled output and read-only skip, missing required refusal, required dependency rejection and cache toggling; the 20,000-iteration existing schedule cache regression passed. [Frame graph contract](FRAME_GRAPH_CONTRACT.md).
- **A3-LIMIT-01 (verified scoped repair):** Ten named audited limits preserve current ceilings and now expose an exact consumable per-thread LimitExceeded record, shared count and largest rejected observation. Local lights 65,537 rejected transactionally; a generated small 4,097-part OBJ was refused without touching accepted output, and a JPEG header mutated to 8,193 pixels wide was rejected without replacing its prior decoded image. All ten boundary/telemetry checks passed, including constexpr and saturated arithmetic. Vendor-internal failures with no observable size are not fabricated as limit telemetry. [RHI contract](RHI_CONTRACT.md).
- **BE-058 (code and native visual requalification verified):** Seven scene projection, ray and winding consumers now use a single policy. Exact CPU matrix/sky/winding checks passed for all six API families; the raw cross-API image gate is unchanged and no fullscreen or readback inversion was added. Native engine and Black-Lab rebuilt, Emscripten 7.0.0 syntax checks passed for four affected translation units. The first replay was deferred on the thermal/use gate. Subsequently, on exact 4184b54, separately gated native D3D12 and Vulkan showcase captures were raw-pixel identical at 624x441 (mean absolute channel difference 0, max 0, changed fraction 0); the deliberately vertically flipped diagnostic differed (mean 30.041124, max 221, changed fraction 0.41431188). No normalization was used for acceptance.

## D3D9 lost-device recovery (2026-12-26)

- **GPU-08 (scoped repair):** D3D9 now handles lost Present with a failed frame and pre-frame cooperative-level polling. Reset only occurs when permitted, on the owning thread, with no persistent explicit default-pool surfaces and with cached bindings invalidated. Failed resize does not commit its requested extent; the app defers the latest D3D9 resize from WM_SIZE and retries transient failures without the generic retry ceiling. The recovery probe injects a lost Present, two blocked cooperative polls, then a recoverable Reset failure; the next poll calls the real Intel UHD D3D9 Reset. It reused the same existing buffers/pipeline, verified 1,100,736 identical framebuffer bytes before/after, presented successfully, and rendered another 30 frames with five successful reference pixel checks (0.42 s). The normal factory D3D9 test separately passed 30 frames/five pixel checks (0.32 s); the native engine rebuilt. The CPU application policy regression passed 80 deterministic 250 ms lost-device polls (20 simulated seconds) without exhausting ordinary retries, and verified the ordinary bounded retry budget resumes after a non-transient failure. This is synthetic lost-state sequencing with actual native Reset and pixels; no workstation lock or real driver/power event was induced. [Microsoft Reset contract](https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3ddevice9-reset).

## Typed RHI resource slots (2026-12-26)

- **A3-RHI-02 / A4-F-20 (contract and consolidation repairs):** Nine typed resource handle families now reject implicit conversion/assignment from the raw base and from other families. Eight duplicate backend tables (D3D9/11/12, OpenGL, Vulkan, WebGL1/2, WebGPU) now use one typed generation-checked implementation. Null/error returns remain null, the two-word ABI is unchanged, and an exhausted generation permanently retires its slot. The native contract regression passed, including type rejection, stale lookup refusal, reuse, forced generation exhaustion via a bounded test limit, typed lookup, live iteration and teardown. All five native backend translation units built; all three WASM backend units passed Emscripten 7.0.0 syntax checks. The initial test tried an ambiguous direct conversion from the invalid-only sentinel; corrected it to exercise the actual implicit null-return path. The native engine application also rebuilt. Once the GPU-use gate was idle, native NVIDIA Vulkan lifecycle (27 resize/present frames, 3.24 s), NVIDIA D3D12 ordered teardown (four device lifetimes, three warm hits, actual exact readback, 3.11 s), and Intel UHD D3D9 (30 frames, five pixel checks, 0.39 s) passed. The first NVIDIA-hinted D3D9 attempt skipped because the adapter was not exposed; the default-adapter run was real. This is scoped regression evidence, not comprehensive production parity or resolution of BE-001. See [RHI contract](RHI_CONTRACT.md).

## GI exception diagnostics (2026-12-26)

- **BE-036 (scoped repair):** All twenty previously silent catch-all handlers in eight Black-Horizon GI source/header files now emit a component, operation, and standard exception message (or explicit unknown-exception category) to stderr. The existing noexcept and transactional failure return contracts are unchanged; validation-only refusals remain quiet. Deterministic next-allocation failure at BVH build and GPU trace packing preserved the accepted BVH/output, emitted both diagnostics, and then recovered; the unknown-exception path also emitted a diagnostic. Native Release CPU GI reference, probes, scene, and surface-table tests passed 4/4. The native regional atlas test built successfully. This does not claim all GI quality or hardware qualification gaps are closed.

## Test and diagnostic qualification boundary (2026-12-25)

- [CPU parser tests](CPU_PARSER_TESTING.md) cover bounded ordinary invalid-format refusals and ASan/UBSan CPU regressions. This is not exhaustive fuzz coverage or an isolation guarantee for untrusted files.
- [Windows crash diagnostics](CRASH_DIAGNOSTICS.md) are opt-in local evidence only. A dedicated noncrashing CPU snapshot verified the bounded dump writer; a real exception-context capture and the exact historic teardown cause remain unqualified. BE-001 is still open.
- RHI full-suite mode is retained and independently selectable phases expose failed phase and runtime. All native test binaries compile and invalid-argument failures propagate; do not infer fresh GPU runtime/driver qualification from CPU-only tests. On 2026-12-25, six individual native shard runs passed: NVIDIA D3D12 surface 1.41s, sampling 73.30s, lifecycle 0.41s; NVIDIA Vulkan surface 2.56s, lifecycle 1.22s; Intel D3D12 surface 1.26s. Sampling remains the slowest observed phase; remaining 12 shards are not yet qualified. GPU active-use gate prevented further runs. Subsequent individually gated tests passed Intel lifecycle (0.48s), NVIDIA D3D12 compute (0.56s), Intel compute (0.39s), Vulkan material (1.04s). Vulkan compute initially failed because it harvested a timestamp generated only by the surface fixture; moved the unchanged check beside its producer. Rebuilt and Vulkan compute (0.96s) and surface (1.28s, 22048 ns serial 52) passed. 11/18 unique phases pass; seven remain. Active utilization 48-51% blocked further runs.
- [Black-Lab BE-048 scoped diagnostic repair](BLACK_LAB.md#be-048-acceptance-evidence): native simulated loss and four queue hazard probes, complete seven-plane two-object GPU lineage fixture and independent CPU oracle are verified. Comprehensive GPU/driver races, physical device removal and arbitrary production shader ancestry remain research scope.
- Linux production native GPU rendering is explicitly unsupported in this preview; [platform scope](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md) distinguishes standalone software WSI from native physical hardware qualification.

## Native GPU allocator and scene observers (2026-12-25)

- **A6-F-26:** Device-local arenas now preserve split remainders, coalesce only adjacent completion-proven ranges, and roll back known unsubmitted reservations. Vulkan protects queued upload destinations through earlier submissions and aborts; both backends retain uncertain native ownership. The D3D12 copy path now translates logical subresource offsets into native arena offsets on both sides, a defect exposed by the new real readback regression. Oversized single-slab requests are explicitly refused rather than silently exceeding their physical backing. A fixed-size logical test arena (one 4 KiB logical region in an ordinary native backing) verifies bounded allocation, rollback, queued-copy lifetime, nonzero source and destination readback and neighboring allocation preservation. Native focused tests passed on NVIDIA Vulkan and Intel/NVIDIA D3D12 (debug, DRED and GPU validation enabled). No VRAM exhaustion or physical device-loss stress test. Full native RHI regression passed on NVIDIA Vulkan (27.56s, 27/27 WSI frames), Intel D3D12 (104.91s) and NVIDIA D3D12 (89.95s), including actual pixels, HDR and ordered teardown; D3D12 debug/DRED enabled, no retry.
- **A6-F-27:** Scene transform revisions are now non-consuming per-renderer observations. A bounded 4096-entry revision journal supports incremental observers; latest per-slot stamps recover lagging observers, and legacy dirty-list consumers do not steal other views' updates. Structure, mesh, LOD and revision domain changes still require reconciliation. Native Scene CPU tests passed. Actual two-renderer 160x120 pixel tests passed D3D11, NVIDIA D3D12 and NVIDIA Vulkan (direct/instanced paths), including changed/transformed pixels, no-change fast path, lagging observer, independent legacy consumption, const Scene, abandoned encoder and fresh renderer recovery. All three local Emscripten 7.0.0 previews rebuilt, validated as WASM and passed eight real Chrome smoke scenarios (WebGL1/2 normal/ultrawide, WebGPU normal/ultrawide, 34-draw pages and pending-copy input), resize/movement and expected shader diagnostic. Both pinned SDK versions (4.0.9 and 7.0.0) later compiled/linked all three previews in hosted CI; actual hosted WebGL previews passed. Hosted WebGPU graphics remains unqualified because the hosted runners lack an adapter, but the original BE-053 experimental-preview finding was subsequently verified with actual local replay of both exact CI-built SDK artifacts (see below).

## Native GPU reliability repair batch (2026-12-25)

- **GPU-09 (verified scoped repair):** D3D11 now queries the actual created device's DXGI adapter, validates descriptor conversion, and uses the selected adapter only when explicitly selected. Default hardware and explicit Intel UHD/NVIDIA RTX 4060 Laptop names matched an independent DXGI oracle. Default native Release RHI test rendered 30 frames with five successful pixel checks. Invalid explicit hints were refused.
- **GPU-06 / third-audit RHI-01 (scoped explicit-wait repair):** Vulkan frame/readback/signal fence and acquire waits have a 10-second budget; D3D12 fence waits use a 10-second monotonic total deadline. Failed or uncertain submissions do not publish completion; temporary native readback resources are retained until safe teardown. A live D3D12 queue whose idle state cannot be proved retains its ownership graph until process exit and refuses new D3D12 creation in that process. This is a conservative restart-required failure, not transparent recovery.
- **Verification:** Four native NVIDIA Vulkan focused CTests passed (begin refusal, offscreen abort and same-serial timeout retry, post-reset failed-submit without actual queue submission, WSI acquire-timeout/abort and actual pixels/present). Native renderer abort/recreation passed on Vulkan and D3D12. Both Intel UHD and NVIDIA D3D12 passed 4 ordered device lifetimes each with 3 warm-cache hits each, debug/DRED/GPU validation enabled, simulated timeout retry and exact staged readback. Full D3D12 30-frame/pixel/HDR/resize/teardown passed on Intel (90.70s) and NVIDIA (92.06s), debug/DRED on, no retry. Full NVIDIA Vulkan native RHI suite passed in 21.23s including exact readbacks, HDR/PBR, transient resources, timestamps and 27/27 WSI resize/present frames.
- **Remaining limitation:** The driver calls themselves can block, especially Vulkan's inherently unbounded vkDeviceWaitIdle for WSI retirement and teardown. No arbitrary driver-hang guarantee or forced device-removal test is claimed. Historical BE-001 root cause remains unconfirmed; Intel Vulkan graphics remains unqualified. The 10-second explicit wait contract does not establish a process-wide watchdog or timeout guarantee for opaque driver calls.

## Critical audit repair batch (2026-12-23)

- **WEB-01/WEB-02:** all three browser compile/link targets passed with Emscripten 7.0.0 after portable renderer changes and a shared source manifest. At the initial checkpoint, Emscripten 4.0.9 was not installed locally (official download service unavailable in this location); hosted builds and actual local replay of CI artifacts later qualified both SDK preview profiles. All nine reported browser runtime defects (WEB-03 through WEB-11) now have local Chrome regression evidence. Browser support is experimental: sample scene, not native renderer parity. Hosted browser CI on fb0ad72 (run 51778110196) passed 7/7 lanes: both pinned SDKs 4.0.9 and 7.0.0 compiled/linked all three previews, four actual hosted WebGL previews passed, and WebGPU shim contracts plus the Windows 7.0.0 compile/qualification checks passed. All three hosted WebGPU graphics steps were explicitly skipped after capability probes. Later [e1d3afd browser CI](https://github.com/kiacoder/black-engine/actions/runs/51797577059) passed 7/7 lanes; exact artifact IDs 17853381274 (4.0.9) and 17853226533 (7.0.0) were hash-verified and passed all eight real local Chrome WebGPU scenarios with zero uncaptured device errors. BE-053's explicitly experimental preview plus CI acceptance is verified. Full native renderer parity and hosted WebGPU hardware availability are not claimed. A6-F-44 checked unsigned wasm32 heap spans and deterministic boundary fixtures are also verified without allocating a massive test heap.
- **BE-001:** corrected a D3D12 PSO library backing-store lifetime violation: the library borrows the serialized blob, and the previous declaration order destroyed that backing storage before its COM library. A focused cold/warm-cache lifetime regression now exercises real adapters. The historical intermittent crash did not reproduce during baseline cache tests, but the integrated monolithic Intel iGPU run reproduced an access violation (0xC0000005) after the last flushed GPU timestamp checkpoint; NVIDIA passed. BE-001 remains open; the confirmed cache lifetime repair does not close the crash class.
- **BE-002:** exact-matched offline DXBC is now default for Horizon on D3D12, preserving opt-out and identical captures. See the startup qualification below.
- **BE-003:** both Mat4::at overloads check row and column before indexing, including Release and exception-disabled builds, with fail-fast diagnostics on invalid coordinates. Valid matrix layout and noexcept contract remain unchanged.

[Critical audit repair report](BLACK_ENGINE_CRITICAL_AUDIT_BATCH_01.md)

## Native interchange lessons and reusable qualification (2026-12-22)

The native interchange retrospective retains the observed Clang recursive JSON failure, Clang FBX initialization warnings, incorrect Vulkan clip-Y adaptation, cold D3D12 startup timeout, GPU bounds rejection/recovery, cross-platform manifest sort, and missing Fox normals (draft 54/58 to final 58/58). These were corrected in scoped regressions. Remaining explicit gaps: advanced material/format semantics, full topology/rig authoring, clean retail GUI, native physical Linux GPU; bounded parsers are not isolated hostile-input workers.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Current sky and game caveats (2026-12-20)

- **Project Horizon Direct3D 12 (BE-002, corrected 2026-12-23):** historical 55 s startup timeout reproduced as a slow online shader path. D3D12 Horizon defaults to exact-matched offline DXBC with explicit opt-out. Integrated default/fast/clear captures completed in 39.375/11.329/10.531 s; earlier explicit online control 117.266 s, exact cumulus output parity. Cold PSO creation remains a separate hardware/driver-dependent risk. [Qualification](BLACK_ENGINE_BE002_STARTUP_QUALIFICATION.md).
- **Rendering scope:** native HDR with the standard composite is verified. Alternate compositing, other backends, clouds in reflections and cloud-projected shadows are not verified.
- **Bad profile:** startup falls back to original atmosphere and logs the error; a bad editor-side setter value leaves the accepted settings intact.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

## Public preview status (2026-12-08)

Public visibility does not qualify the engine as production-ready. Treat dated observations below as specific to their test builds. [Public preview guide](PUBLIC_PREVIEW.md).
## Current BVG checkpoint (2026-12-08)

**Current-scene V58: 60/68 original, 61/71 expanded.** Best archived result: 61/68 and 62/71. V46 remains the accepted experimental baseline. Open on the current capture: BVG-PERF-002 plus seven original lighting masks; the expanded suite adds two more lighting masks. The previous manifest mismatch no longer blocks this diagnostic pair. [Current evidence and gate ledger](BVG_CURRENT_EVIDENCE.md).


## Current reconciliation — 2026-11-29

**v0.27 open:** first moving-camera Vulkan envelope comparison failed strict HDR equality on one of six frames while LDR matched all six. Subsequent full two-API four-mode run exact. Preserve initial evidence, repeat references and retain raw failing baseline before promotion.

Open: intermittent D3D12 teardown, strict cold Vulkan HDR PR005-T blocker, unqualified native weather speed, transparency policy, no true scene GI/reflections, incomplete native PBR streamed LOD, residual outpost shadow artifacts, stylized/sparse foliage and mountains. v0.14 fixed a controlled receiver-plane case but not all outpost artifacts. v0.23 fine ranges inflate draws; envelope timings/motion unqualified. Historical rejected sky-only prototype is not the current depth-aware renderer. [Current status](CURRENT_STATUS.md) · [Demo findings](PROJECT_HORIZON_FINDINGS.md).

---

## Historical material (retained; not current status)

**H3.6B-007 (2026-11-24):** Opt-in opaque sky/geometry discrimination no longer relies on z=1; RGBA16F Scene HDR alpha=0 sky, alpha=1 opaque mesh, RGB-only atmosphere pipeline. D3D12/Vulkan GPU readback passed sky and synthetic opaque far-plane with identical z=1. **Limit:** blended/translucent surfaces do not yet have an explicit independent coverage policy, and material-family alpha behavior beyond opaque must be audited. Runtime performance of monolithic RHI Release tests was abnormally long (~93s Vulkan, ~97s D3D12), even though both passed. Do not treat this as proof earlier intermittent D3D12 teardown issue is permanently resolved. [Record](BLACK_HORIZON_H3_6B_SKY_COVERAGE.md).

**H3.6B-006 live renderer (2026-11-23):** New opt-in HDR weather pass passes independent D3D12/Vulkan live Renderer GPU tests with actual swapchain readback, moving camera, resize and Scene-weather edits. **But** the separate pre-existing/earlier monolithic D3D12 RHI test intermittently terminates with access violation during process teardown even after correct GPU assertions. That underlying RHI cleanup bug is still open; new live renderer test success does not close it. New fog has only homogeneous extinction, provisional depth=1 sky heuristic, and no production visual quality acceptance. [Live renderer record](BLACK_HORIZON_H3_6B_LIVE_RENDERER.md).

**H3.6B-006 fresh evidence (2026-11-23):** New per-pixel HDR+D32 native GPU oracle matches the CPU reference for six samples on the RTX 4060 (both APIs). Vulkan full Release RHI passes; D3D12 **fails after outputting passing GPU assertions** due to intermittent Windows access violation during teardown, and a direct exe also exited with `-1073741819` (`0xC0000005`). A prior H3.6B-005 CTest run passed, so treat this as nondeterministic unresolved reliability. Need D3D12 lifetime debugging, not another silent retry; do not claim all native regressions passed. [Details](BLACK_HORIZON_H3_6B_PER_PIXEL_GPU.md).

**Reconciled 2026-11-23 for the live uncommitted worktree.** Prior H3.4 67/67 counts describe the [last committed checkpoint](REPOSITORY_CHECKPOINT_2026-11-23.md), not the latest registry. [CURRENT_STATUS](CURRENT_STATUS.md) is the current implementation/QA authority.

## Top unresolved problems

1. **Intel D3D12 RHI teardown:** isolated test reported successful GPU assertions and frames, but process terminated with Windows access violation on first attempt; immediate rerun passed. This remains a live, **intermittent** teardown issue. Do NOT report clean 80/80 on first attempt.
2. **Black-Horizon weather visuals rejected:** H3.6A.1 clouds look like flat cut-out/patchy forms and background fog is an approximation; current result is not visually approved. No actual scene-wide HDR depth fog, accurate cloud self-shadowing, world-space weather, or physically calibrated sky/environment lighting. [H3.6 evidence](BLACK_HORIZON_H3_6_WEATHER.md).
3. **Modular weather not yet implemented:** approved [ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) calls for interchangeable fog optical models, cloud density/lighting providers and layered HDR Scene composition. These are research/design goals, **not existing runtime modules**.
4. **User-rejected terrain workaround remains removed**, and must not return to conceal the black lower-hemisphere issue.
5. **Black-Lab is bounded:** the historical 22 first-slice probes are supplemented by opt-in completed-fence loss, queue hazards and full controlled fixture HDR/depth/normal/object-ID lineage. Arbitrary production pixel ancestry and exhaustive physical driver/race coverage remain unsupported; see [BE-048 acceptance](BLACK_LAB.md#be-048-acceptance-evidence).
6. **Real performance not established at 3200×1859:** on-demand/idle frame labels are not a sustainable throughput benchmark. A six-step cloud shader does not alone prove a GPU FPS improvement.
7. **NVIDIA D3D12 HZB compatibility reserve** remains needed on some driver-sensitive paths; no hidden per-frame readback (details below).

## Most recent test result — QUALIFIED

The live worktree registers **81 CTests: 80 enabled, one deliberately disabled Vulkan-iGPU**. Release full-tree build passed; 78/78 enabled non-wrapper tests passed; separate NVIDIA D3D12 passed; Intel D3D12 failed at teardown first attempt and passed on retry. Most recent Debug five focused H3.5/H3.6/atmosphere tests passed; **no full Debug rerun claim**. See [CURRENT_STATUS](CURRENT_STATUS.md).

## D3D12 HZB compatibility path

Production-scale multi-atlas testing exposed an NVIDIA/D3D12 device removal in the copied-depth HZB SRV path when HZB readback was disabled. DRED and GPU validation isolated the failure to the first HZB reduction dispatch.

The retained compatibility reserve keeps one pyramid-sized readback-heap resource resident on D3D12. No frame copies into it and no frame maps it; it remains an allocation/residency compatibility measure, not a hidden readback.

A post-1.0 high-resolution fix removes the failing first dispatch from normal tight-pitch D3D12 resolutions: when the D32 texture-copy row pitch equals `width * 4`, the depth bits copy directly into HZB level 0 and compute reduction starts at level 1. The depth texture is also restored to `DepthAttachment` immediately after the copy. Full-HZB 10.48M acceptance now passes at 1280x720, 1920x1080 and 2560x1440 on the RTX 4060 Laptop GPU.

Padded-row widths still use the generic copied-depth-buffer reduction path, which remains covered by the odd-size hardware oracle test. Future work may replace that fallback with a direct texture-SRV path or another driver-independent row-compaction path and may then re-evaluate whether the compatibility reserve is still necessary.

## Importer supported profiles and limits

The essential native interoperability milestone (GLB, glTF, FBX, OBJ and MTL) is complete for the declared profile, not full specification conformance. Native JPEG image decoding and bounded skeletal/morph animation are implemented; FBX and MTL are not missing importers. The old one-primitive/no-transforms GLB description referred to the raw single-mesh API; it no longer describes the scene import path. See [Batch 10 acceptance and evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md), [qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md), and [asset roadmap](BLACK_ASSET_PIPELINE_ROADMAP.md).

| Format and route | Supported, qualified native profile | Explicitly outside the profile |
| --- | --- | --- |
| GLB 2.0 / glTF 2.0, scene parts and skin/motion lanes | Multiple meshes and indexed/non-indexed TRIANGLES primitives, selected scene and baked node/world transforms including mirrored winding, normals/tangents, bounded sparse/quantized attributes, one effective UV chart from TEXCOORD_0/1, common PBR maps, PNG/JPEG via bufferView, relative local or data URI, bounded native skinning (up to 8 influences), morph targets and native LINEAR/STEP/CUBICSPLINE curves. | Points/lines/non-triangle primitives, Draco/meshopt, independent per-map UV streams, mirrored repeat, unsupported material extensions and broader shading/anisotropic filtering. The raw `ImportGlbMeshV1`/`ImportGltfMeshV1` API deliberately remains a single primitive without scene transform baking; use `ImportGltfStaticParts` or the explicit animated lane instead. |
| FBX (native binary/ASCII supported profile) | Bounded rigid and skinned polygon geometry, material partitions, supported maps, morphs, geometry transforms and source event-aware animation. | Unsupported NURBS/line geometry, deformers, DQ/cache and arbitrary layered/cubic semantics are not universal native conformance. |
| OBJ/MTL | Polygon meshes, positive/relative-negative indices, normals/UVs/tangents, object/group/material partitions, supported MTL maps and shared planar UV transforms. | Freeform geometry, divergent per-map transforms and unsupported shading properties. |

Use `black_asset_inspect --parts` for static scenes, `--skin` or `--motion` for animated lanes, and `--materials` for standalone MTL. Unsupported required glTF extensions and unsupported features that cannot be represented still fail closed. When a declared unknown optional glTF extension is ignored and the supported lane validates its fallback, the importer now returns a structured warning (extension name); `black_asset_inspect` reports it on standard error in raw/parts/motion/skin modes. Warnings are not a claim that the ignored semantics were decoded.

Batch 10 recorded 58/58 fresh-package entry checks, 18/18 native tests, 33/33 CPU cases on each of Windows and Linux, and green Windows/Linux hosted CI at commit 65197e3. Windows ordinary Scene PBR playback was verified on Vulkan and D3D12 with CPU/GPU paths; this is not physical Linux GPU qualification. The later BE-061 repair (commit b32e0bb) added optional-glTF-extension fallback warnings and regression coverage. These are bounded qualification results, not full-format conformance.

Existing independent Khronos Box/Fox/TextureTransformTest and Blender-authored panel/rig fixtures already exercise supported import paths (see [corpus provenance](../tests/assets/interchange_corpus/README.md)); the small OBJ representative fixture is not a photogrammetry corpus. Prioritize future expansion from observed artist/corpus failures: first measure unsupported primitive, compression, per-map UV and material/rig requests, then promote bounded features with independent oracles. No representative frequency data justifies ranking unsupported vendor extensions yet.

Physical Linux GPU, diverse-driver/clean retail GUI execution, broader format conformance, source isolation and additional authoring features remain separate release gates. Successful portable CPU/headless CI does not qualify those gates.

## Material and deformation limits

Black-Mesh now preserves and GPU-resides normals, tangents, UV0, four-influence joint indices/weights and per-triangle material IDs with virtual pages. These streams are exposed with streamed draw batches.

Black-Mesh 1.0 is a static virtualized-geometry milestone: streamed deformation within that subsystem is not qualified. Separate native character import, CPU deformation and D3D12/Vulkan GPU skinning and ordinary Scene PBR playback are already implemented and verified for bounded assets (see Batch 10 above); those results do not establish animated virtualized geometry or a complete production material/shading system.

## Geometry and image-quality limits

Still useful for future hardening:

- more imported real-world topology, CAD and photogrammetry corpora;
- alpha-tested/thin foliage geometry;
- displacement-specific policy;
- temporal/image-quality evaluation under difficult subpixel geometry;
- more complex open-boundary/non-manifold rejection corpora.

These are broader robustness or later-scope goals, not blockers for the accepted static 1.0 milestone.

## Scale evidence limits

The accepted internal shared-static instancing workload is:

- one 32,768-triangle asset;
- 320 instances;
- 10,485,760 **effective** source triangles.

The effective source count is 32,768 x 320 = 10,485,760, before runtime visibility and LOD selection. It is **not** 10M distinct source triangles or 10M triangles necessarily rasterized in a frame. Shared geometry storage is not replicated 320 times merely because there are 320 instances. This fixture does not establish photogrammetry-scale unique-data behavior; acceptance of a separate large unique-geometry corpus remains an open qualification gate. No speed or memory claim for that untested corpus follows from the instanced measurement.

The benchmark reports GPU timing for the accepted machine/workload, but CPU frame time is substantial at 320 entities and should not be generalized as a production performance claim. Reported dedicated-GPU telemetry may also be incomplete on the current diagnostics path and is not evidence of a VRAM-saving claim.

## Comparative claims

No fair equivalent-workload Unreal Nanite comparison has been completed. Nanite is a research reference for the virtualized-geometry product vision, not a measured equivalence, performance target already met, or marketing claim.

Therefore the project must not claim:

- Nanite parity;
- Nanite superiority;
- universal performance advantage;
- universal memory advantage;
- production readiness across arbitrary hardware/assets.

A defensible comparison requires equivalent imported assets and instance/unique geometry counts, camera paths, output resolution and matched image quality, hardware/driver configuration, preprocessing and streaming conditions, CPU/GPU frame-time distributions, memory accounting, and reproducible capture methodology. Until such evidence exists, comparative parity, superiority and memory-saving claims remain unqualified.

## Backend caveats

- D3D12 and Vulkan are the verified full GPU virtual-geometry backends.
- The Intel Vulkan-iGPU test is disabled on this host because of a driver-internal failure; it remains unverified.
- Older/native and browser backends have reduced feature paths and must not be described as equivalent to the D3D12/Vulkan Black-Mesh pipeline.
- Vulkan uses registered canonical shader/SPIR-V paths; arbitrary runtime shader compilation is not a general engine feature.

## Publishing state

The repository is public as a development preview; active local work remains separate. Completion of the Black-Mesh 1.0 engineering milestone is not authorization to publish, change repository visibility, commit, push or enable Pages.

## 2026-11-23 — Black-Lab cross-backend capture orientation discrepancy (resolved; historical evidence retained)

The new real D3D12/Vulkan Black-Horizon showcase captures differ by a vertical flip. Baseline unaligned mean absolute RGB channel error is 30.041125 with ~41.43% pixels different (624x441). Vertically reversing the Vulkan image reduces mean absolute error to roughly 0.000001, i.e. almost exactly the same rendered pixels. Reproduction: python tools/black_lab.py suite --modules twin --backend d3d12. Raw comparison intentionally FAILS; diagnostic images are written to build/black_lab_runs/<run>/twin. Investigate whether this is actual Vulkan presentation orientation or an RHI swapchain-readback convention mismatch before attempting renderer fixes. Do not mark the test green simply by suppressing this signal.

**Resolution (2026-11-23):** Fixed, not suppressed. The high-level Renderer now flips *scene camera clip-space Y* for Vulkan's deliberately positive-height viewport while retaining the raw RHI readback/viewport contract and fullscreen LUT passes. Scene material pipeline front-face is corrected for Vulkan + reflected transforms; all four prebuilt no-cull double-sided material families also get the matching front-face convention, restoring shader `gl_FrontFacing` normal flipping. After the fix, the D3D12/Vulkan Black-Horizon showcase is **byte-identical at 624x441** (mean RGB error 0; no image normalization). New `black_lab_cross_api_visual` CTest fails if raw captured images differ. `renderer_hdr_material_vulkan` initially exposed a double-sided regression during this fix; it was corrected and the Release targeted 17/17 CTest suite passed. The section above is retained as historical bug evidence; this issue is **resolved**.

## Resolved 2026-11-23 — fly-camera below atmosphere planet ground

Free-flight into lower portions of the five-sphere showcase triggered `Black-Horizon atmosphere camera altitude must be inside the atmosphere` because the scene's atmospheric world ground was y=0 while sphere geometry extends beneath it. Fixed in Renderer by clamping atmosphere-only sampling altitude while preserving actual camera transforms. Added CPU and cross-API five-frame GPU regression CTest `renderer_horizon_camera_boundary_flight`, including returning to original view. The historical dialog is not a valid camera restriction; a free-flight camera may move into mesh geometry. **Known boundary:** below-ground atmosphere uses a sea-level approximation until true below-ground/interior environment lighting exists. See `BLACK_HORIZON_H3_5.md`.

## Intermittent Intel D3D12 shutdown access violation (2026-11-23)

On the H3.6A.1 Release all-tests checkpoint, the isolated
`rhi_d3d12_igpu` CTest printed its complete successful GPU pixel/HDR/texture
aliasing/timestamp assertions and all 30 frames, but the child process
returned **Windows access violation** during shutdown. The existing
`tests/run_d3d12_ctest.cmake` wrapper surfaced the exception correctly and
the test failed. An immediate isolated rerun succeeded (14.09s); NVIDIA
`rhi_d3d12` passed (14.12s), and all 78 other enabled tests in the main
batch passed. This is an **intermittent RHI teardown/driver process-lifetime
issue, not a fixed or intentionally skipped test**. Preserve the failure in
QA history; do not alter the wrapper to swallow access violations. A future
dedicated fault-hunter milestone should collect minidumps/driver versions,
isolate device/resource destructor order, and repeat teardown under GPU
validation before claiming a fix.

**H3.6B-005 new observation (2026-11-23):** The NVIDIA RTX 4060 native D3D12 RHI test with new dual HDR+D32 weather probe passed all shader/pixel assertions but the CTest isolation wrapper reported an access-violation **twice at teardown**. The same test returned 0 in direct native process execution and passed later CTest reruns with the new probe enabled. Temporarily disabling only the new probe also passed, but the diagnostic opt-out was removed from source. This is **intermittent and unresolved**, and the mere presence of correct GPU pixels must not be reported as a clean run when process shutdown fails. Vulkan full Release RHI test passed.

**H3.6B-008 observation:** Initial native D3D12/Vulkan monolithic tests both failed in expanded height-fog fixture due to non-mapped HostVisible uniform update. Corrected fixture with persistentMap=true; the actual live renderer already used mapped fence-protected ring and passed both APIs. D3D12 also repeated intermittent teardown access violation. Do not interpret a fixture failure as a live fog shader math failure; do not claim full native green without retest.

**H3.6B-008 final native QA (2026-11-24):** After correcting the test-only UBO allocation to persistentMap=true, rebuilt both native RHI Release targets. Combined CTest D3D12 + Vulkan **2/2 PASS** (89.41s / 87.60s; total 177.08s). Both logs contain passing 21-sample HDR CPU oracle (7 cases x 3 pixels, RGB checked). Different fixture centroid Y across backends yields different height-dependent values; do not claim those isolated values are identical across APIs. The separate live-renderer 9-pixel tests do produce identical RGB. Shader sync + live 3/3 PASS; main Release target PASS; git diff --check exit 0. Initial UBO fixture failures resolved on retest; intermittent D3D12 teardown issue remains open. Full registry and Debug not rerun, no full interactive visual signoff.

**H3.6B-010:** Initial volume tests exposed hardcoded 256-byte graphics uniform descriptor ranges and HLSL eager evaluation of mutating clipping functions. Fixed both, final focused 10/10 PASS, no weakened oracle. Earlier D3D12 teardown instability still open. Static fog bounds/shared light source only, no translucent coverage/visual signoff.

**Visual quality pass 001 (2026-11-24, user screenshot feedback):** Corrected missing Lambertian planet-boundary solar reflection in both sky-view shaders and CPU full/LUT references; zero-length downward rays now retain physical ground reflection. New sky-view shader regeneration/check script, Vulkan SPIR-V synchronized. CPU daylight/night/absorbing albedo tests and actual lower-corner GPU checks added. Main Release executable rebuilt, focused 11/11 PASS, git diff --check exit 0. Actual prior/new D3D12 gallery RGB (0,0,0)->(39,36,30), identical Vulkan after; whole-frame cross-API max channel difference 1. Before/after comparison `build/Testing/HorizonBefore/horizon_comparison.png` inspected; dark uniform lower surface remains, no terrain workaround. Cloud density/lighting unchanged; visual signoff not granted. Next prioritize coherent multiscale cloud noise/erosion and lighting quality, actual captures and user feedback before further breadth. Joint fog/cloud H3.6B-015 pending. [Record](BLACK_HORIZON_VISUAL_QUALITY_001.md). No commit/push/reset/clean.

**Visual quality pass 002 (2026-11-24, user requested Epic's approach):** Epic official Sky Atmosphere FAQ confirms Exponential Height Fog as lower-hemisphere filler. Original opt-in sky-lit exponential height fog using cached representative horizon radiance from Black-Horizon CPU atmosphere, and first depth-ordered joint one-unbounded-fog/one-cloud view integration, preserving other paths. `run-black-horizon-sky-fog.cmd` adds .012/m fog, .10/m falloff, 4000m range to animated cloud profile. Main Release rebuilt; new two native tests + shader sync 3/3 PASS, independent CPU quadrature, actual showcase comparison `build/Testing/SkyFogCaptures/sky_fog_comparison.png` inspected: lower pixel (100,92,80)->(164,176,183), dark horizon visibly blends into sky. Both showcase cross-API max channel difference 1; fogless controlled fixtures max 22, precision investigation open. 102 tests registered, diff check exit 0; no full sweep/visual acceptance. Cloud detail unchanged; next coherent noise/erosion and lighting improvement. See [record](BLACK_HORIZON_VISUAL_QUALITY_002.md). No commit/push/reset/clean.

**Visual quality pass 003 (2026-11-24):** New opt-in cloud.density.gradient v1 with two-scale 3D gradient noise, core density remap and erosion, matching view/solar GPU and CPU density. New `run-black-horizon-detailed-cloud.cmd` preserves sky-lit height fog and animated clouds. Main Release rebuilt, shader sync PASS. Initial D3D12 timeout 180s resolved in retest by replacing forced lattice unroll with compact 8-corner loop (8.84s PASS), Vulkan detailed test PASS. Final regressions 9/9 PASS, 13 distinct focused tests ultimately passed across batches, registry 106 not fully run. Actual comparisons `build/Testing/DetailedCloudCaptures/density_comparison.png`, `build/Testing/DetailedSkyCaptures/cloud_detail_comparison.png`, inspected: denser silhouette but still gray/smooth; no visual signoff. Combined showcase changed 11141 pixels >3 channel levels, D3D12/Vulkan max diff 1. No Worley or lighting/multiple scattering change yet. Next stronger cellular morphology, illumination and GPU timing budget. Git diff check exit 0. [Record](BLACK_HORIZON_VISUAL_QUALITY_003.md). No commit/push/reset/clean.

## Scene interchange geometry cache Batch 1 (2026-12-22)

New scene routes are explicitly bounded and not hostile-file sandboxes. Real independent Blender animation oracle caught ~0.0995m midpoint drift from frame-one export offset, fixed by slide-to-zero; GCC strict cache writer/test warnings fixed using pre-sized checked serialization and bounds-checked corruption. Alembic topology exact hold supported; USD topology animation not supported. No assumption of continuous interpolation, source scene editability or physical Linux graphics. [Technical evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).

## Scene interchange Batch 6 (2026-12-22)

Batch 6 adds bounded worker launch/cancellation, strict Linux isolation for self-contained USD and native Alembic, explicitly refused unsupported strict routes, upgraded Pillow 13.0.0, libjpeg-turbo 3.2.2 and Alembic 1.8.13, malformed-file and exact cooked replay verification. Blender 5.2.2/5.3.0 remains verified in trusted authoring mode; actual strict Blender background startup is not qualified. The Windows worker is not an OS filesystem/network sandbox. All three production rows stay open for security/platform, semantic coverage, reimport and final release gates. [Batch 6 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md).

## Scene interchange Batch 7 (2026-12-23)

Batch 7 adds the editor-facing scene asset registry with stable UUID, content-addressed cooked revisions, source/dependency/tool provenance, stale detection, bounded transactional reimport and rollback, cooperative cancellation and revision-bound character overlay namespaces. Twelve unit checks and seven real workflow scenarios per Windows/WSL passed, including strict-positive WSL USDZ/Alembic and intentional Windows strict refusals. Native Vulkan editor handoff restored all three original images bit-for-bit after source removal. All three format production rows remain open for full final qualification, broader semantics, host security, complete GUI and physical Linux graphics. [Batch 7 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md).

## Scene interchange Batch 8 (2026-12-23)

Batch 8 final planned qualification verifies an independently authored Blender DCC workload (36 parts, 33,152 triangles) through all six source extensions, three repeat cooks per OS, exact cross-platform asset hashes, exact 36 per-authored-path USD mesh/material payloads, strict WSL closed USDZ/native ABC, and 19-asset fresh packages (86/86 Windows, 28/28 WSL Linux CPU). Six public USD cases include four intentional unsupported refusals; two genuine upstream Alembic HDF5 archives refuse. Bounded trusted workflows are qualified, but all three production rows remain open because broader semantics, full host isolation, GUI, p99/physical Linux GPU and exact-revision hosted gates remain. Do not equate finishing planned batches with full production ready. [Batch 8 qualification](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md).

## Scene interchange Batch 9 (2026-12-23)

Batch 9 adds explicit USD Skel classicLinear animation baking through pinned 26.11 SDK into native source-free geometry caches. Genuine RiggedSimple (50 authored poses) and RiggedFigure (2 authored, 31 resampled poses) pass independent position/normal oracles on Windows and WSL including strict Linux with exact cooked hashes; two-root local composition, source-free registry rollback and actual native Vulkan/D3D12 render verified. Default unsupported rig refusal remains. This is a baked animation lane, not native editable USD joints or arbitrary UsdSkel. Full production rows stay open. [Batch 9 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md).

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


## Scene interchange Batch 23 (2026-12-23)

Bounded static USD texture-coordinate graphs and material-specific UV charts are implemented and qualified: up to eight chained transforms and eight named charts across partitions, one effective chart/transform per native material part, positive-axis-aligned normal-map scale/translation. 24 real four-container imports across Windows/WSL, 18 malformed refusals, 24 tangent checks, 10 legacy regression passes, 12 native Vulkan/D3D12 renders with six graph/control pairs and six cross-backend pairs all pixel-identical; maximum UV error 2.9496e-8. Strict WSL self-contained USDZ qualified; arbitrary shader networks, animated/per-map UVs, physical Linux GPU and final full-format production gates remain open. See [Batch 23 report](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) and [proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json).


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.

## Scene interchange Batch 26 (2026-12-23)

Corrected a full Windows renderer link regression by making the renderer own its DQS deformation library dependency. The full Windows CI-equivalent build and 40/40 smoke tests, full Ubuntu WSL CPU build and 42/42 tests, static-CRT audit, 13 source-free headless assets and package/corpus checks pass locally. Strict Linux worker monitoring now continues after stdout/stderr close until process exit; pre-fix regression reproduced, 9/9 isolation tests on each Ubuntu/Kali WSL, actual pinned USD supervisor and Alembic visibility tests passed. Windows strict mode still refuses; periodic staged-output cap is not a disk quota. Exact new hosted CI and broader production gates remain open. [Detailed Batch 26 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md).

## Scene interchange Batch 27 (2026-12-23)

Fresh, manifest-verified ZIP release candidates cover 30 native cooked assets, retaining the 19-asset prior corpus and adding 11 recent DQS, indexed morph, material-UV, Blender shape-key and Alembic instance assets. Every asset is tested by the corrected inventory-driven verifier; same-stem cache/character launchers now have unique names. 131/131 Windows checks (including real Vulkan and D3D12 playback) and 44/44 Ubuntu WSL CPU checks pass. Both .bchar and .bgcache corruption are refused; 27/30 cross-platform cooked hashes match, with the three prior DQS numeric-equivalent but nonidentical outputs retained explicitly. Packages are source-free, not a clean independent physical hardware deployment. Full production gates remain open for strict Windows/Blender source isolation, breadth of unsupported source semantics, physical Linux graphics, independent clean-machine/performance qualification and upcoming exact-revision hosted CI. [Detailed Batch 27 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md).

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).

## BE-026 Native RHI shard qualification

On 2026-12-25, all 18 individually gated Release phases completed on THINKCOCO under the existing split test configuration (unchanged D3D12 source and corrected Vulkan source at a6e351b). Seconds per CTest:

| Adapter / API | Surface | Sampling | Environment | Material | Compute | Lifecycle |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| NVIDIA RTX 4060 / D3D12 | 1.41 | 73.30 | 31.01 | 1.32 | 0.56 | 0.41 |
| NVIDIA RTX 4060 / Vulkan | 1.28 | 1.12 | 24.22 | 1.04 | 0.96 | 1.22 |
| Intel UHD / D3D12 | 1.26 | 80.13 | 28.52 | 1.28 | 0.39 | 0.48 |

Both invalid shard CLI checks also passed. Vulkan compute initially failed in 2.13s because it was harvesting a timestamp created only by the surface alias fixture. After moving the same timestamp assertion into the producer phase, compute passed independently in 0.96s and surface passed in 1.28s including a real 22,048 ns timestamp at serial 52. This is a reported repair/retest, not a silently retried pass. The final Intel sampling case passed the actual sampled-depth, HDR/fog and pixel oracles and orderly device and hidden-window teardown. The slowest observed phases are D3D12 sampling (73.30/80.13s) and environment (31.01/28.52s); the independent phases localize these costs. Summed shard times are not an end-to-end benchmark or a speedup claim.

For a failed phase, preserve its original CTest output and exit status; after a reviewed fix, invoke that exact named CTest separately with verbose output, recording both attempts. Do not retry until pass, suppress failures, or count skipped tests as passed. Whole-suite no-argument mode remains available.

### Tracked disabled Intel Vulkan graphics case

The registered full `rhi_vulkan_igpu` test is deliberately disabled in CMake. Historical driver-internal first-acquire/render failure remains an explicit separate adapter qualification issue; do not enable or reproduce it without a documented driver change and separately authorized safe hardware qualification. The intermittent D3D12 teardown issue BE-001 remains open. These exclusions are not counted in the 18 verified phases. The sharding/reporting remedy for BE-026 is verified; historical driver and teardown risks are not claimed solved.

## APP startup, movement and diagnostics repair (2026-12-25)

- APP-01/02: corrected the GPU Engine name to Utilization Percentage, enumerated actual instance names (not counter names), used a sorted distinct combined engine/memory signature and validated PDH status. Actual Windows schema passed; the default NVIDIA D3D12 desktop app produced three consecutive valid title samples with 109 MiB process VRAM and a legitimate 0.0% on-demand idle rate. This does not claim an active-work utilization benchmark.
- A5-F-40: serialized shared PDH and DXGI samplers, closed PDH query at teardown; four concurrent CPU callers returned valid RAM and stable signature test passed.
- APP-03: independent bounded failure retry and exact error title/log; real hidden app tests on NVIDIA D3D12/Vulkan passed once each after an explicit safe completion-proven simulated device-loss report, same renderer and pixel-identical before/after. No actual driver fault.
- APP-04: airborne lateral entry requires feet to clear destination terrain; CPU fixture blocked a tall cliff then crossed and landed from above a reachable ledge.
- APP-05: existing packaged executable-adjacent root and explicit override/development fallback retained. Current native preflight passed from an unrelated working directory using both explicit root and source fallback; previously published Horizon package was separately verified extracted.
- APP-06/07/BE-032: actual invalid backend exit 2 with accepted list in fresh private per-run log, no working-directory boot log, no dialog with opt-out. Scene-loader uses caller-owned log. Renderer no longer produces modal error dialogs; startup app dialogs honor opt-out; runtime frame errors use title/log and raw mouse warning is nonmodal. CPU app-policy test covers default/backend selection, invalid values and trailing whitespace, retry timing and terminal/reset behavior.
- BE-057 and A3-INPUT-01: pole-safe existing direction-based view verified at direct +/- pole and large coordinates; reject nonfinite/invalid sensitivity, bound extreme raw events with double intermediate and saturating inverted signed minimum; camera regressions pass.

Native Release black_engine and focused camera, process diagnostics and Project Horizon grounding CTests built and passed 3/3. Other APP tower requests (editor, full accessibility, remappable/gamepad input, configuration inventory, portable tooling/launchers and mobile support labels) remain separate work.

## APP portability, configuration and input follow-up (2026-12-25)

- BE-014: removed all seven hardcoded Windows font call sites in the cited scripts; common portable helper, explicit override and Pillow fallback. Windows real drawing/fallback tests 4/4 passed; Ubuntu local DejaVu installed but Pillow absent, so full Linux Pillow execution is hosted qualification.
- BE-056: unified profile registry and Windows/POSIX entry wrappers; all 20 legacy native launch profiles remain compatible and match the registry exactly. Windows and Ubuntu launcher tests 4/4 per OS; both wrappers dry-run, and current native unified Project Horizon CPU preflight exited 0. Native Linux/macOS graphics explicitly refused; browser smoke entry uses existing WASM artifacts.
- BE-065: Android/iOS native support explicitly planned/unimplemented, Linux graphics unqualified; capability enum/tier ABI unchanged and actual Windows RHI contract test passed.
- BE-040: 123 native/preview option names inventoried with sources; guarded generated reference, typed EnvFlag and finite float helpers, validated public startup switches and input mapping, actual invalid reduced-motion flag rejected with exit 2 and private diagnostic. Experimental option semantics preserved and not masqueraded as production support. Inventory guard passed on Windows and Ubuntu.
- BE-031: message-owned keyboard state replaces async key polling, IME is preserved and composition/focus release held controls; configurable unique action bindings, keyboard look and optional system XInput with disconnect clearing. Native CPU app policy and actual hidden-window WM_KEYDOWN/UP, focus and IME probe passed without a GPU. Physical controller and comprehensive IME/device coverage remain unqualified.
- BE-030 remains open for formal assistive-technology audit and complete GUI accessibility. Keyboard look/remap and reduced idle/weather motion are implemented; no screen-reader or high-contrast UI conformance claim. BE-029 retail scene editor remains open.

## Native APP editor qualification (2026-12-25)

- BE-029: minimal visible scene editor implemented on the actual Scene setter API, including entity list, translation, material, atmosphere and baked-sky controls. CPU model and native control probe passed; both D3D12 and Vulkan native framebuffer probes verified changed pixels after an actual editor edit. This does not claim nested parenting or persistent project authoring.
- BE-030: Windows editor audit verified 26/26 MSAA names/roles, 26 forward and reverse keyboard stops, and 21:1 current window text contrast. Independent cross-process UI Automation discovered 26 named focusable controls and exercised the value, invoke and toggle patterns. Input remapping/reduced idle motion already verified. Named NVDA/VoiceOver testing and a live high-contrast-mode audit remain pending, not a formal accessibility-conformance claim.
- Camera, process diagnostics, baked-sky editor and Horizon grounding CPU CTests passed 4/4. The earlier portable font Linux path subsequently passed the hosted native cache and SDK regression step.

### BE-030 final Windows accessibility qualification (2026-12-25)

The editor now raises explicit UI Automation focus and live status events. Reusable cross-process UI Automation probe passed 26/26 focusable names, selected list value, edit/invoke/toggle, success/error feedback and rejected-edit preservation in both normal and active Windows high-contrast modes (21:1 and 16.2933:1 system window text contrast). MSAA and forward/reverse keyboard audits passed in both modes. Actual signed official portable NVDA 2026.3.3 logged speech for all 26 named controls while all 26 received keyboard focus; NVDA was stopped, original Windows contrast mode and colors restored, and temporary reader artifacts removed. This closes the reported native Windows app accessibility gap, not an independent formal conformance certification. VoiceOver is not applicable to the Windows-only native editor; future native macOS/accessibility across other tools require their own qualification.
