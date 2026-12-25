# Black-Lab: Native Renderer QA Laboratory

> **2026-11-23 documentation navigation note:** This is **dated milestone / test-probe evidence**, not the latest whole-engine status. Use [CURRENT_STATUS](CURRENT_STATUS.md) for versions and qualified 81-test registry, [NEXT](NEXT.md) for active research, and the [modular-weather ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) for approved **design only**. Earlier pass counts are valid for their dated checkpoint, not automatically for the current worktree.


**State: first working slices. Full product-grade implementations of all twelve ideas are NOT yet complete.**

Black-Lab uses the actual Black Engine Scene and Renderer APIs, D3D12 or Vulkan, swapchain readback, and CPU/GPU diagnostic counters. It writes per-run manifests, frame captures and comparison reports to build/black_lab_runs. It does not modify production rendering code, autonomously rewrite source, or approve new visual baselines.

## Setup

Windows with an available D3D12/Vulkan device. Python 3.10+ and Pillow. Build the CMake targets black_lab_native (and renderer_hdr_scene_verify for the physics module).

In PowerShell from the repository root:

    cmake --build build --config Release --target black_lab_native renderer_hdr_scene_verify
    python -m unittest discover -s tests -p test_black_lab_python.py -v
    python tools/black_lab.py suite --modules all --backend d3d12
    python tools/black_lab.py suite --modules pixel,disaster,author,metamorphic,replay,mutation
    python tools/black_lab.py suite --modules twin,ghost --backend vulkan --output build/black_lab_runs/manual
    python tools/black_lab.py pixel build/black_lab_runs/manual/ghost/camera_path/capture-0.bmp
    python tools/black_lab.py compare first.bmp second.bmp --difference diff.png
    python tools/black_lab.py replay build/black_lab_runs/manual/ghost/camera_path/manifest.json

If cmake is not on PATH, use the CMake executable recorded in build/CMakeCache.txt.

## Current diagnostic evidence contract (2026-12-25)

The 22 native/research first-slice modules remain intact; a diagnostic receipt is not a new native renderer module or a new GPU pass. Native capture invocations now require fresh output evidence paths (old captures/manifests/logs are refused, never reused or deleted). A successful process exit alone is insufficient: each frame's ordered index, requested mode/backend and expected capture filename must match; present renderer frame serials must increase, and each capture must have a complete native 24-bit BMP header and payload size before hashing. Older archived probes without frame serials explicitly report that this check was not available. Malformed or duplicate frame data, explicit native failure markers, missing/truncated captures, unsuccessful launch, process timeout and nonzero native exits never yield a successful manifest. The failure receipt records a classification and protocol issues, while preserving the original local log and partial completed capture evidence. The suite summary includes the structured failure classification and manifest path. Timeout retains available partial child output; no failure is diagnosed as a GPU race or hardware device loss solely from a process return code.

The additional offline command reviews a saved, explicitly selected local D3D12 RHI test log without starting any process:

    python tools/black_lab.py review-rhi-log path/to/existing-test.log --return-code 0

Use the actual observed process return code from that run, not an assumed zero. The receipt checks the exact simulated resize-wait-failure/recovery PASS marker, native suite success, device teardown begin/complete and hidden-window cleanup begin/complete in order, exactly once. Failure markers, nonzero exits, skipped adapters, ambiguous/repeated/missing or out-of-order checkpoints, and timeouts cannot pass. It returns JSON and a SHA-256 identity of the supplied text (0 pass, 1 fail, 2 incomplete/usage), not raw log contents. This checks evidence completeness, not authenticity or root-cause attribution. The existing RHI C++ seam reports failure after real fence completion and tests refusal/recovery; Black-Lab does not introduce or trigger actual driver loss.

Hermetic regression command:

    python -B tests/test_black_lab_python.py -v

The new tests use synthetic image fixtures, mocked process results and scripted marker receipts only. They exercise success, launch/timeout/native exit, stale/truncated/missing evidence, malformed and duplicate records, wrong backend/image identity, nonmonotonic frame serials, skipped and failed RHI receipts and incomplete teardown. Existing native/visual probes are unchanged. Full queue-race detection, forced real device-loss qualification, comprehensive HDR/depth/normal/object-ID exports and shader-to-pixel ancestry remain separate outstanding renderer/instrumentation work. No new GPU stress or device-loss injection is performed here.

## Current scope: precise breakdown

| Module | Implemented first slice | Production scope still missing |
|---|---|---|
| Chaos Monkey | Bounded seeded boxes, moving camera, actual native render and readback | Arbitrary scenes, materials and streaming fuzzing |
| Intelligent Bug Hunter | Seeded cases with bounded procedural geometry counts; minimizes count after failure | Coverage-guided exploration and robust scene reduction |
| Ghost Camera | Real moving camera with multiple captured GPU frames | Collision-aware navigation, automated temporal artifact detection |
| Twin Universe | Real D3D12/Vulkan image difference on same scene | Isolated old/new engine binaries with equivalent quality settings |
| Pixel Detective | Actual post-tonemap RGB pixel, neighbors, image statistics | Light/material/pass causal trace and HDR/depth/ID exports |
| Performance Surgeon | Renderer-reported CPU/GPU times for different object counts | Frame-level attribution, carefully controlled A/B benchmarks |
| Disaster Simulator | Invalid mesh rejected and valid scene still renders | Device-loss/VRAM/I/O fault injection and recovery |
| Physics Judge | Existing real HDR renderer CPU/GPU atmosphere oracle run | More BRDF, shadows and offline reference ground truth |
| Metamorphic Tester | Opaque scene output compared across reversed draw insertion order | More invariants and mathematically appropriate tolerances |
| Time Machine | Manifest captures seed, backend, object count and frames; replay checks image hashes | Full asynchronous scheduling and input/event trace |
| Mutation Lab | Deliberate image corruption detected by comparison pipeline | Disposable shader/source-code mutation builds |
| Virtual Developer | Real scene API add/edit/remove and rendering | Actual GUI scripting, asset save/reopen, human workflow automation |

## Validation and limitations

Every native invocation saves manifest.json, native.log and capture-N.bmp. Manifests contain the command arguments, result code, duration, frame counters, and SHA-256 image hashes. Each module writes its evidence. Suite summary.json updates after every completed module, so an interrupted run preserves results.

The image comparison uses mean absolute RGB channel difference, fraction of changed pixels, maximum difference, and difference heatmap. D3D12/Vulkan tolerances are provisional and should be calibrated per hardware/backend. The performance path explicitly enables verification readback, which adds synchronization and must not be used as a standalone production speed claim.

A green result means the specific bounded scenario passed, not that the engine is bug-free. The mutation module currently proves image-detector sensitivity, not source fault sensitivity. The editor does not exist yet; the author module only tests Scene APIs. The pixel diagnostic does not yet expose individual lighting/shader contributions. Failure reduction currently tries smaller object counts using the same seed, not full general delta debugging. Never auto-update golden images without review.

## Next engineering work

1. Add HDR/depth/normal/object-ID export and frame/pass lineage for Pixel Detective.
2. Add arbitrary-asset and streaming scene stress adapters with reproducible camera/scene event manifests.
3. Introduce reviewed, separately versioned golden images and calibrated per-backend reference baselines.
4. Add RHI/streaming fault-injection seams for device loss, memory pressure and delayed I/O.
5. Build full GUI scenario automation once the editor exists.
6. Build isolated source/shader mutation testing with automatic cleanup.
7. Build isolated historical revisions for true old-vs-new Twin Universe comparisons.
8. Add performance stabilization, regression thresholds and trend reports.

**No automatic commits, pushes, unattended source modifications or reference-image replacements.**

## First real validation result (2026-11-23)

- Release native target built successfully on THINKCOCO; Python image-analysis tests passed (8/8 after adding an inversion detector regression).
- CTest registered three new test entries: black_lab_smoke_d3d12, black_lab_smoke_vulkan, and black_lab_python. All three passed in Release.
- In the first full D3D12 Black-Lab suite, the bounded scenarios for chaos, bug hunter, ghost, pixel, performance, disaster, metamorphic, replay, mutation and author passed. Physics initially reported an ERROR because the locally built renderer_hdr_scene_verify binary predates the atmosphere test source; after rebuilding that target, the true HDR/atmosphere CPU/GPU oracle passed.
- Twin Universe detected a **real raw-image vertical orientation discrepancy**: D3D12 and Vulkan showcase captures differ by 30.041125 mean RGB levels and 41.43% changed pixels. Flipping the Vulkan capture vertically reduces mean absolute error to about 0.000001. The module intentionally FAILS, records original and diagnostic captures, and does NOT mask/normalize this difference. Determine whether it is a Vulkan presentation issue or readback coordinate convention before changing production rendering behavior.
- Do not count this run as 12/12 green. The single reproducible Twin failure is a useful result of the new suite, not a harness success to paper over.

**Final focused verification:** New target compiles in both Release and Debug. Three new CTest entries passed in both configurations; the full CTest registry now reports 71 registered tests on THINKCOCO (historical checkpoint: 68). Eight hermetic Python tests passed. Focused Vulkan ghost/metamorphic/replay also passed. The true HDR physics oracle passed after rebuilding its stale Release executable. The cross-backend Twin test continues to FAIL with an explicitly diagnosed vertical flip. No full 71-test regression run was performed in this session.

## Vulkan vertical orientation repair (2026-11-23)

This supplements the **historical initial failure record** above: the issue has been fixed, not merely flipped in Python. Cause: renderer camera WVP was supplied with a D3D-style vertical sign to Vulkan's positive-height viewport. `engine/renderer.cpp` now adapts scene camera clip-space Y on Vulkan, without changing raw RHI readback or fullscreen atmosphere LUT behavior. To preserve single-sided culling and double-sided `gl_FrontFacing`, it also adjusts Vulkan scene material PSO front-face state in the material pipeline and four prebuilt double-sided families. After this change the original 624x441 D3D12/Vulkan showcase images are **exactly equal** (mean RGB absolute difference 0, changed-pixel fraction 0).

CTest now contains **four** Black-Lab tests: `black_lab_smoke_d3d12`, `black_lab_smoke_vulkan`, `black_lab_python`, and `black_lab_cross_api_visual`. The cross-API visual test compares original saved pixel data with strict but quantization-aware thresholds and writes an additional *diagnostic-only* flipped comparison. It never accepts a flipped image in place of the raw output. The current CTest registry has **72 registered entries** (compared with 68 in the last committed 2026-11-23 H3.4 checkpoint). Full Release build and targeted 17/17 Release Black-Lab/renderer suite passed; see `Desktop/work.md` for full-registry verification updates. The 12 first-slice modules remain bounded prototypes, not full end-state production systems.

## Beyond the first twelve modules — research-grade test ideas

These are proposals, not implemented or already passing checks. Prioritize grounded, falsifiable invariants over merely increasing a test count:

1. **FrameGraph Hazard Archaeologist:** Randomize legal pass scheduling and resource alias decisions, then prove dependency ordering, synchronization and identical images. Track queue fence values and texture states per subresource; replay the smallest failing pass graph.
2. **GPU Race / Memory Litmus Lab:** Inject randomized upload, readback, fence-completion and deferred-retirement interleavings around Black-Mesh residency and Renderer resource lifetimes. Prove no stale descriptor/page access or use-after-retire; compare GPU validation and fence traces.
3. **Differential Shader Compiler Matrix:** Compile shader fixtures at multiple optimization levels and with independent HLSL/GLSL-to-SPIR-V routes, then compare sample outputs against CPU reference values; include fp16, denormal, NaN and texture-origin edge cases.
4. **LOD Perceptual Budget Judge:** Move a camera through mixed-LOD/streaming transitions while capturing depth, normals, motion vectors and HDR output. Bound projected silhouette error, seam gaps, temporal shimmer and per-object quality change even when triangle counts differ.
5. **Photometric Energy Accountant:** In calibrated radiometric scenes, check Sun lux-to-radiance conversion, material BRDF energy bounds, roughness response, exposure behavior, and sky contributions across camera and light angles. For complex cases use path-traced references with confidence intervals.
6. **Memory Fragmentation Endurance Race:** Run many loading/eviction/resize/device-memory budget cycles and record reserved/committed/actual bytes, per-page utilization, fragmentation, peak leaks and latency tails. Test both CPU and GPU page caches.
7. **Shader Source-to-Pixel Lineage:** Tag draw ID, cluster/page ID, primitive, material, texture/sample and light/pass contributions for an anomalous pixel. Compare that diagnostic chain across D3D12 and Vulkan to identify the *first* pass with a divergence.
8. **Atmosphere Revision-State Explorer:** Exhaustively mutate Scene Sun, camera altitude, atmosphere settings, resize and material state; assert LUT cache invalidation minimality and strict FrameGraph transmittance→multiple scattering→sky-view→background resource ordering. Confirm unchanged inputs never rebuild LUTs.
9. **Backends-as-Adversaries:** Cross-check not just RGBA8 frames but depth, normals, object-ID, HDR scene color, shadow maps and HZB tiles. Compare distributions and localized neighborhoods with physically appropriate tolerances, not one permissive whole-screen average.
10. **Benchmark Confidence Scientist:** Randomize A/B run ordering and control warmup/temperature, report distributions, confidence intervals, CPU versus GPU stalls, and statistically significant regressions. Guard against optimization claims on noisy measurements.

**Suggested next practical sequence:** add HDR/depth/normal/object ID and pass-lifetime instrumentation first, then build Pixel Lineage and multi-backend diagnostic parity. Next prioritize FrameGraph hazard and residency race stress; leave calibrated photometric ground truth and long-duration fragmentation/benchmark studies for stabilized hardware and CI runners.

**Final verified acceptance:** After fixing Vulkan camera clip-Y and scene material winding, both Debug and Release whole-tree ALL_BUILD succeed. Exactly 72 CTest entries are registered, of which **71 enabled tests passed in each configuration** (the one disabled Intel Vulkan-iGPU entry is not a pass). The full registry was split into 69 enabled non-D3D12-wrapper cases plus two isolated D3D12 dGPU/iGPU CTest runs, following the previously documented Windows wrapper behavior. Fresh 12-module real-GPU Black-Lab suite: **12/12 PASS**, evidence `build/black_lab_runs/after-vulkan-fix/summary.json`; raw 624x441 D3D12/Vulkan showcase images match byte-for-byte. Git diff whitespace check passed (Windows CRLF conversion warnings only). No commit/push.

## Ten new executable research first slices (2026-11-23)

**Newer than the historical section above:** Ten more research probes have now been implemented, integrated into `black_lab.py` and initially verified 10/10 PASS. Run `--modules research` for the new ten, `--modules core` for the original twelve, or `--modules all` for all 22. The new [Black-Lab Research Pack](BLACK_LAB_RESEARCH.md) contains precise proven scope, limitations, run commands, and evidence. Full dedicated GPU memory accounting, GPU queue-race fault injection, and HDR/depth/normal/object-ID export remain future work—not implemented. A new native executable tests production FrameGraph, residency and photometry logic. Nine new/current Black-Lab CTest entries passed 9/9 in Release. The CTest registry now has 77 entries in the current worktree.

## Offline material-buffer pixel inspection (2026-12-25)

Use the existing standalone scene G-buffer native captures from Renderer Foundations v2:

    python tools/black_lab.py gbuffer-pixel artifacts/renderer_foundations_v2/720p_paired --width 1280 --height 720 --x 640 --y 360

The read-only command verifies all five aligned plane lengths and reports their SHA-256 identities, stored material, signed normal/roughness, perspective depth, deferred and independent forward pixel values. It evaluates a scalar CPU reference from the stored pixel and reports the two independent differences; failure returns 1, missing/invalid evidence returns 2. It never starts a GPU test. Coordinates follow the stored row order. This is diagnostic pixel-level evidence for the standalone material pass only, not production object/primitive ancestry, HDR output, race detection or hardware device-loss injection.

Local verification: 24 Black-Lab Python tests and 7 research tests pass. Five retained native 720p/1080p captures checked at three coordinates each: 15/15 pixels passed, independent CPU and forward differences no greater than one 8-bit channel level. No new GPU capture was necessary.

### Offline linear HDR capture inspection

    python tools/black_lab.py hdr-pixel artifacts/project-horizon/captures/v32_close_cluster_vk/frame.rgba.hdr artifacts/project-horizon/captures/v32_close_cluster_vk/frame.rgba --width 1920 --height 1080 --x 960 --y 540

The caller supplies the corresponding raw pre-weather RGBA16F and displayed RGBA8 files. The read-only command verifies exact byte lengths, hashes the inspected bytes, reports full-frame finite HDR bounds and selected pixel values. It cannot prove the two files were captured at the same time or attribute differences to a specific tone-map/weather pass. Four retained native 1080p Project Horizon source/cluster captures on Vulkan/D3D12 each contain 2,073,600 finite HDR pixels (8,294,400 total); center pixel HDR and final RGBA values agree across all four, but backend HDR hashes differ. This is not a full cross-API equality claim. Local tests: 28/28 Black-Lab Python + 7/7 research.

### Retained replay and object intervention evidence

    python tools/black_lab.py review-replay build/black_lab_runs/all-22-verified/race_hunter/run0/manifest.json build/black_lab_runs/all-22-verified/race_hunter/run2/manifest.json
    python tools/black_lab.py ablation-pixel build/black_lab_runs/all-22-verified/pixel_family/ablation/manifest.json --x 312 --y 220

Both commands check frame membership, exact BMP lengths and hashes, ordered frame identity and monotonic serials without executing the stored native command. The first requires identical run parameters and reports every differing frame. The second requires the named primary-entity removal fixture and the recorded one-entity decrement, compares the full images and reports the selected pixel change. Revalidated 40 retained same-parameter D3D12 replay frames with zero differences, 20 retained Vulkan churn frames independently, and both actual ablation images (pixel 312,220 changed from RGB 30,78,121 to 6,9,14; entity count 14 to 13; 1.916% of image pixels changed). Local 32/32 Black-Lab Python + 7/7 research tests pass. Neither command establishes a full GPU race detector, hardware device-loss injection, production pass ancestry, or a per-draw object-ID buffer.

## Bounded native loss, queue hazards and complete two-object diagnostic buffers (2026-12-25)

These opt-in diagnostic commands do not change production render defaults or run automatically in the all-22 suite. Use one case at a time on an idle, cool GPU.

    python tools/black_lab.py loss-recovery --backend d3d12 --exe <black_lab_native.exe> --output <fresh evidence directory>
    python tools/black_lab.py loss-recovery --backend vulkan --exe <black_lab_native.exe> --output <fresh evidence directory>
    python tools/black_lab.py queue-hazard --case abort --exe <rhi_vulkan_tests.exe> --output <fresh evidence directory>

The loss mode exercises the existing RHI one-shot completion-proven error seam. It requires a successful baseline, an explicit injected device-loss-style error after fence completion, same-renderer recovery with an increasing frame serial, and exact image equality. It never removes the GPU or triggers a physical driver fault. NVIDIA D3D12 and Vulkan both passed with pixel-identical before/after frames. Queue-hazard cases begin, abort, failed-submit and wsi-abort run existing bounded native ownership/ordering regressions, checking explicit success markers and preserving log and status including failure, skip and timeout. These are deterministic logical race diagnostics, not comprehensive thread or driver race detection.

    black_geometry_buffer_gpu_tests.exe <fresh output prefix> --lineage
    python tools/black_lab.py lineage-pixel <fresh output prefix> --x 128 --y 72

The native Vulkan fixture renders two overlapping opaque triangles and independently replays the same depth policy into object ID and canonical linear HDR diagnostic targets. Seven raw planes retain aligned rows and cover albedo, encoded normal/roughness, depth, sampled resolve, object IDs, HDR, and replay depth. The IDs are explicit fixture colors (background 0, red 1, green 2). The native test checks matching depth, known HDR and ID values for every pixel. The read-only Python command independently evaluates all seven planes and the CPU triangle occupancy away from raster edge conventions, reports the chosen object's material/normal/depth/HDR/resolve and producing diagnostic passes, and hashes every plane. Native 257x145 result: 37,265/37,265 pixels match, 34,558 independently classified CPU spatial pixels, background 20,760, object 1 12,026, object 2 4,479. At pixel (128,72) object 1 wins at depth .25, HDR (4,1,.25,1), and resolve RGB (191,0,0). The scope is a controlled opaque two-object fixture, not arbitrary production shader/light/primitive history. Production per-pixel full shader ancestry, hardware device removal and exhaustive races remain outside the bounded diagnostic contract.

### BE-048 acceptance evidence

All four bounded native queue-hazard commands (begin, abort, failed-submit, wsi-abort) passed on NVIDIA Vulkan through the Black-Lab receipt wrapper, with real native assertions and exact PASS markers. A failed submit publishes no completion, rejects unknown fence and poisoned-slot reuse; abort paths test discarded encoder/upload state, stale handles and later valid submissions/presentation. The completed-fence simulated loss command independently passed on NVIDIA Vulkan and D3D12 without physical device removal. The native lineage fixture used supported canonical shaders after an initial unsupported custom-source attempt was correctly refused; the corrected run passed all 12 ring cycles and every ID/HDR/depth readback. The independent Python oracle verified all 37,265 pixels and 34,558 non-edge spatial classifications. A reused output prefix was refused before device creation. All 37/37 Black-Lab Python tests plus 7/7 research tests passed, including incomplete/mutated capture, stale serial, missing/duplicate native marker and false recovery negative cases.

The reported missing Black-Lab diagnostic capabilities now have tested bounded implementations: completion-proven simulated device loss, logical queue/encoder hazards, full fixture G-buffer exports and object/material/depth/HDR/resolve pixel lineage. This does not claim exhaustive real-driver race detection, physical device removal, arbitrary production shader ancestry, transparency, or every renderer backend's native object-ID format.
