# Black Engine — current implementation status

Use [feature scope](#feature-scope) for supported paths, [known failures](KNOWN_FAILURES.md) for limitations and [next work](NEXT.md) for priorities. Test results below belong to their dated revisions. A local candidate can differ from both the public source and the downloadable package.

## 31 December 2026 - absent tangent GPU storage

A8-GPU-DEFORM-03: GPU page and Scene/PBR skinning no longer allocate a full tangent stream when the source has none. Both canonical shader languages guard the initial fallback and final tangent stores using the existing presence flag; the unused binding is a distinct 16-byte storage UAV (not a drawable stream). Existing tangent streams, CPU fallback, status and bounds checks remain. Baseline WARP failed both absent-tangent streamed BSX allocation assertions; corrected packed DQS and separate LBS cases passed on explicitly verified WARP and RTX 4060 D3D12/Vulkan (3/3), with CPU position/normal/color and bounds parity, and unchanged tangent-present regression coverage. Per five-page, 82-vertex fixture, requested tangent output capacity is 1312 to 80 bytes (93.9% smaller); actual total Scene binding accounting for the four-vertex no-normal-map actor is 1260 to 1212 bytes. Native PBR sun and point shadow tests passed 4/4; eight absent-tangent image comparisons had mean absolute RGB byte error at most 0.000434028, worst channel 16, and the invalid-bound rejection/recovery probe passed. Prior normal-mapped and animated shared-owner tests still pass. Sampled physical GPU 51.23-56.29 C, not peak. NDK 28.2 GLSL compile/validation and repeat exact SPIR-V (23112 bytes); D3DCompiler_47 exact repeated DXBC (13368 bytes), only one changed archive entry, 127 unchanged, 128/128 source identities, strict shader inventory 737 files/227 modules and archive/inventory regressions 7/7. Materialized native archive matched all 128 entries; D3D12 PBR and repeat strict WARP 1/1 ran with offline bytecode verification enabled. No physical VRAM, FPS or universal mesh claim. Local verified; hosted qualification pending. [Page regression](../tests/black_mesh_extended_page_warp_tests.cpp), [Scene regression](../tests/skin_scene_gpu_tests.cpp).

## 31 December 2026 - GPU skin diagnostic ownership audit

A9-DEEP-012 is a documented borrowed-device contract rather than a reproduced lifetime defect in the current engine. All production uses of SkinGpuDeformerV1 were audited: the diagnostic helper places the context on the stack while its caller owns the device; the preview ComputeDevice constructs it only after creating its owned device and explicitly destroys it before resetting the device/window. The native test follows reverse local lifetime order. The type is neither copyable nor movable. New regression creates and destroys an unused context, three resource-owning contexts and their corresponding one-shot contexts on the same live device, then exercises the existing reusable GPU/CPU oracle and rejected-upload tests. Explicit verified software WARP, RTX 4060 D3D12 and Vulkan independently passed (3/3); sampled physical GPU 48.02-49.48 C, not peak. Max absolute error 1.19209e-7 on WARP and 2.38419e-7 on both native APIs for the full test. This reconciles the existing supported-use audit candidate as historical/disputed, not a new runtime repair, an arbitrary lifetime guard, or a leak proof. The owner-lifetime requirement still applies to external callers. Exact 3395e5ba7ac23584f039cd782764e88b991ca584 passed all ten hosted workflows (Windows 52923346878, interchange 52923346919, browser 52923346890, parser sanitizers 52923346885, Pages 52923346968, software graphics 52923346908, integrity 52923347181, Linux 52923346850, dependency review 52923347024, physics 52923347054; WARP job 163848479829 verified 11/11, no skips, teardown receipt passed). [Regression](../tests/skin_gpu_tests.cpp).

## 31 December 2026 - page-reader completion under memory pressure

A follow-up to the admission transaction repair (A9-DEEP-009) addresses failures after a page request has already been accepted. In a controlled valid-page test, sustained background allocation failure caused the original native reader to terminate (Windows CTest exit 8). Each accepted request now reserves its completion node before publication, and the native worker transfers the same node between queues without further queue allocation. Decoding writes directly into that node; diagnostic string allocation failure cannot prevent a typed failed completion. A failed or cancelled result releases its existing reservation, and the cooperative reader still processes at most one page per owner poll. This trades bounded per-pending-request metadata for failure-safe completion; the payload byte budget and current synchronous browser decode contract remain. The regression admitted 130 valid requests, received 130 ordered failed results under allocation pressure, then successfully retried. Windows Release page reader and explicitly verified software WARP asset consumer 2/2, GCC 15.2 Release and ASan/UBSan 1/1 each, and actual Emscripten/Node cooperative reader passed locally. The global allocation-failure fixture remains excluded from TSan; ordinary concurrency coverage is retained, and the GCC 15.2 instrumented TSan page-reader test passed (1/1; sanitizer symbols and clean diagnostic log verified). Hosted qualification: 4239d1958ac80845619be29136d23baf275b708e passed all eight triggered workflows (Windows 52919927836, interchange 52919927884, physics 52919927893, parser sanitizers 52919928099, browser 52919927913, Linux 52919927895, integrity 52919927866, CPU diagnostics 52919927862; LLVM coverage 163837358441 and Clang TSan 163837358816). [Regression](../tests/black_mesh_page_reader_tests.cpp).

## 31 December 2026 - mapped BSX section ownership

A section entry is a borrowed reference into its validated mapped directory, not an independently portable descriptor. The mapped asset now rejects entries from other live mappings and copied descriptors while preserving exact views for the owning mapping and after move construction. The original implementation failed both ordinary ownership assertions. Corrected Windows Release BSX, GPU LOD and native page reader passed 3/3; strict GCC 15.2 and ASan/UBSan BSX round trips passed. All eager validation, formats and zero-copy views remain; pointer lifetime still requires an immutable file and live mapping. Verified software WARP Black-Mesh asset consumer passed 1/1 (8 packed page streams exact). Broader mapped asset alignment/validation review remains open. Exact 33f1ce3 passed all eight hosted workflows, including Windows 52915445608, scene interchange 52915445591 and browser WASM 52915445654. [Regression](../tests/bsx_asset_tests.cpp).

## 31 December 2026 - bounded page skinning scratch reuse

The synchronous page deformer retains one exact-size, fence-completed set of four scratch buffers (metadata, packed bind data, palette, status readback). Compatible calls refresh metadata/palette with ordered uploads; size changes replace the set. Each draw result retains independently owned output buffers. Any unsuccessful invocation retires its active scratch set instead of reusing uncertain state. Three real streamed BSX modes (packed DQS, separate inverse-transpose LBS, separate LBS) passed on verified software WARP and RTX 4060 D3D12/Vulkan: five pages, five draws, 82 vertices per mode. Per mode, four successful poses across two extents require eight rather than sixteen scratch allocations, with both old and new output verified against the CPU oracle and conservative bounds. Controlled refresh rejection preserved the old output and forced a new set on retry. Retaining one bounded set trades idle memory for fewer allocations; fences, output buffers and full status validation remain. Physical GPU samples 54.99–56.69 C (not peak). No overall speed/FPS claim. Exact 7004d33 passed all ten hosted workflows, including software graphics 52911454034 (11/11 WARP tests, no skips; three scratch reuse and three rejection/retry receipts). [Regression](../tests/black_mesh_extended_page_warp_tests.cpp).

## 31 December 2026 - synchronous GPU skinning recovery

A failed ordered input refresh no longer permanently disables the synchronous GPU skin deformer. Existing D3D12/Vulkan transactional staging rollback leaves the previous resource state intact, so the next call can retry on the same context; recording, command-list and completion failures remain deliberately sticky. The prior implementation failed the new regression on RTX 4060 D3D12 and Vulkan. Corrected native D3D12 and Vulkan (RTX 4060) and verified software WARP pass two consecutive rejected refreshes, unchanged caller output, then a distinct successful pose matched against the CPU oracle (maximum absolute error 2.38419e-7 on both native APIs and 1.19209e-7 on WARP across the full test). Physical GPU samples during the corrected tests were 61.48–69.36 C; earlier attempts were deferred due to utilization (not test failures). Hosted WARP now requires the explicit adapter identity and retry receipt. Exact 8da18fa passed all eleven hosted workflows, including software graphics 52908884501 (11 required WARP tests and explicit skin retry receipt). No frame-rate or page-resident deformation claim.

## 31 December 2026 - Black-Mesh Vulkan leaf shader parity

The Vulkan HLSL variant now shares the canonical HLSL leaf capacity checks and bounded draw reservation. The regression detects prior source drift, verifies binding-only differences and generated SPIR-V provenance; Windows shader parity 1/1 passed. The pinned official DXC 1.10.2611.19 output was repeat-compiled byte-identically and validated with spirv-val for Vulkan 1.0; strict shader inventory and CTest gate unit tests pass. Hosted Windows CPU gate now requires shader parity (93 tests). Current native D3D12/Vulkan culling CTests both passed twice, identical valid-scene oracle results: 17/296 clusters, 58/100 visited nodes, 27 visible nodes, five levels, repeated frames and scene rebuild pass; 93,330 changed pixels on each. GPU temperature samples were 56.95–59.12 C during the repeat test window (not a peak measurement). Native build retains existing unrelated MSVC shadowing warnings. No rendering speed or arbitrary hierarchy-capacity claim. Exact aea36a1 finished 9/10 hosted workflows green: Windows, Linux, browser, parser sanitizers, BVG, standalone physics, dependency review, repository integrity and scene interchange (52902511218). CPU diagnostics run 52902511290 failed to link its page-reader test: Clang TSan and the test both defined global allocation operators. The coverage job passed. The follow-up separates fault injection from TSan instrumentation, retaining ordinary ordered admission, staged requests and completion under TSan. Windows Release and actual Emscripten cooperative reader fault injection passed; local GCC 15.2 TSan instrumented all three required tests and passed 3/3 with no diagnostics (Clang 18 hosted rerun still required). The updated workflow requires separate success markers for both paths. Exact correction 42cac76 passed all eight hosted workflows, including CPU diagnostics 52905056152 (Clang TSan and LLVM coverage both passed). [Review scope](PUBLIC_ISSUES.md).

## 31 December 2026 - Black-Mesh CPU culling result contract

Malformed zero-vertex leaf clusters previously returned error=none while leaving stale output. Flat, hierarchical and single-root culling now return invalidHierarchy transactionally. The new three-case regression fails on the prior implementation and passes after the correction; Windows hierarchy/culling 2/2, strict GCC and ASan/UBSan pass. The culler remains a reference path for immutable builder-validated input; this is not arbitrary hierarchy validation or GPU shader qualification. [Review scope](PUBLIC_ISSUES.md). Exact 0e4f830 passed all eight hosted workflows.

## 31 December 2026 - transactional refinement prefetch admission

Black-Mesh exact triangle coverage now uses packed word scratch for base and fallback proof (1,000,003 to 125,008 bytes), retaining duplicate/missing-ID rejection. Linear synthetic proof is slower; larger shuffled proof is faster. Windows/GCC, scoped sanitizer, actual Emscripten cooperative reader and verified software WARP pass. [Evidence](BLACK_ENGINE_CORE_TRIANGLE_COVERAGE_2026-12-31.md). Also corrected live documentation routes to Black Forge and Bug Towers, retaining the dated subsystem detail. Exact feaa082 passed all nine triggered hosted workflows.

Two legacy axis-aligned physics audit candidates (A9-DEEP-042/043) are reconciled as intentional contracts, not new runtime repairs. Static roots are not counted resting dynamics and successful mutations invalidate contact views; rejected mutations preserve them. Windows standalone 33/33, strict GCC Release and ASan/UBSan 21/21 cases passed locally. Exact 387c33c passed all eight hosted workflows, including standalone physics 52885886348. [Physics contract](2d/physics2d.md).

Explicit prefetch stages valid logical intent batches before bounded I/O admission, with typed reader allocation rollback and retry. Windows/GCC reader and residency, cooperative, scoped sanitizer and actual software WARP asset gate passed. [Evidence and limits](BLACK_ENGINE_CORE_PREFETCH_TRANSACTION_2026-12-31.md); original d6d0f21 8/9 hosted, real WASM test failed because exception catching was disabled. Explicit -fexceptions correction passes actual local Emscripten reader and all three browser previews; corrective a166b67 passed all five triggered hosted workflows (seven browser jobs), with unchanged runtime/test source.

## 31 December 2026 - streaming byte-budget backfill

Reader distinguishes byte versus slot saturation and scheduler permits one bounded smaller-page backfill pass before prioritizing the deferred page. Exact baseline fails the mixed-charge fixture; corrected Windows/GCC, cooperative and scoped sanitizer paths pass. [Evidence and limits](BLACK_ENGINE_CORE_STREAMING_BYTE_BACKFILL_2026-12-31.md); exact 9e2bc79 hosted qualification 8/8 passed.

## 31 December 2026 - CPU traversal, residency and geometry cache

Borrowed slot traversal avoids allocating snapshots and copying shared owners/transforms in synchronous outliner and GI paths; async and other owning snapshots retained. Windows/GCC scene and GI passed, direct GCC editor 110 and 18,131 checks, scoped ASan/UBSan and portable renderer syntax passed. 4096 entities x 2000 traversals 59.1014 to 8.10836 ms. [Evidence and limits](BLACK_ENGINE_CORE_SCENE_VISITOR_2026-12-31.md); exact 303dcae hosted qualification 9/9 passed.

Unpinned indexed LRU heap and dense pending list retain exact tie, state and budget rules with a fixed 24-byte/page logical memory tradeoff on 64-bit. Windows/GCC residency and reader CTests, strict GCC and scoped ASan/UBSan passed. Isolated 8192-page trim 53.5721 to 0.276639 ms; [evidence and limits](BLACK_ENGINE_CORE_PAGE_RESIDENCY_INDEX_2026-12-31.md); exact 318854c hosted qualification 9/9 passed.

Shared per-node sorted child pages eliminate redundant per-cluster allocation and sorting with exact CSR output. Windows and fresh GCC tests, strict GCC and scoped ASan/UBSan passed; 18.6–26.8% lower isolated CPU construction time across three packings. [Evidence and limits](BLACK_ENGINE_CORE_REFINEMENT_PREFETCH_2026-12-31.md); exact 33e32aa hosted qualification 9/9 passed.

Explicit guard added before first/last sample access; both existing loaders already enforced nonempty published sources. Windows and fresh GCC lifecycle and cache regressions passed. [Evidence and limits](BLACK_ENGINE_CORE_GEOMETRY_SAMPLE_BOUNDS_2026-12-31.md); exact 438a162 hosted qualification 8/8 passed. Historical audit candidate reconciled; no previously reachable crash reproduced.

## 31 December 2026 - frame graph declaration name index

Adaptive exact name indexes improve large resource/pass registration while preserving small-graph linear checks, stable handle order and copy/move/clear semantics. Final Windows CPU-only, strict GCC and ASan/UBSan passed. Eight graphs with 4,096 resources and 4,096 passes each: median 163.681 to 5.91329 ms, seven alternating pairs. [Evidence and limits](BLACK_ENGINE_CORE_FRAMEGRAPH_NAMES_2026-12-31.md); exact 2cd370b hosted qualification 8/8 passed.

## 31 December 2026 - repeated glTF static primitive material cache

Immutable per-import material reuse eliminates repeated texture decoding for instances of the same primitive, with per-instance geometry, transforms and logical budgets unchanged. Five Windows and five GCC tests, scoped ASan/UBSan passed. 64 repeated textured instances, median 811.796 to 13.3737 ms, seven byte-identical A/B pairs. [Evidence and limits](BLACK_ENGINE_CORE_GLTF_INSTANCE_CACHE_2026-12-31.md); exact d2de0a5 hosted qualification 8/8 passed.

## 31 December 2026 - 2D reference raster inner loop

Validated row and texel accesses avoid redundant bounds checks, edge invariants are hoisted, and blend arithmetic retains validation at the public entry point. 21 A/B images byte-identical, 512 seeded triangle parity assertions. Isolated CPU rendering median untextured 7.04774 to 6.01573 ms, nearest 25.28 to 22.4899 ms, linear 47.1124 to 44.8280 ms. [Evidence](BLACK_ENGINE_CORE_REFERENCE_RASTER_2026-12-31.md); 5be3649 seven of eight workflows, then 469f6ed six of six corrective workflows passed; original GCC test compilation failure retained.

## 30 December 2026 - 2D draw queue preparation

Temporary scene, tile and overlay queues now transfer draws rather than copy; monotonic inputs skip sorting, while unsorted queues retain stable painter ordering. Isolated CPU preparation median for 20 lists of 16,384 draws: ordered 27.5268 to 1.29642 ms, shuffled 24.8777 to 15.9199 ms, matching fingerprints. [Queue evidence](BLACK_ENGINE_CORE_DRAW_QUEUE_2026-12-30.md); exact 34ed2c6 passed all eight hosted workflows. No whole-frame FPS claim.

## 30 December 2026 - 2D world-transform cache

Optional caller-owned cache reuses exact static world transforms across sprite collections, preserves logical hierarchy budgets and invalidates on scene changes. Measured 20 static frames with 4,096 sprites and 64 ancestors: 24.6257 to 6.05986 ms median CPU collection, exact prepared data. [World cache evidence](BLACK_ENGINE_CORE_SCENE2D_WORLD_CACHE_2026-12-30.md); exact c9dcc03 passed all eight hosted workflows. No GPU FPS or changing-scene speed claim.

## 30 December 2026 - recoverable 2D scene collection

Scene sprite consumers can opt into transactional `try_collect` with explicit budget/failure statuses instead of exceptions. The last complete frame remains unchanged through six tested failure paths, and a successful retry replaces it. Native Windows and GCC 8/8 each, 42 focused checks including ASan/UBSan. [Collection evidence](BLACK_ENGINE_CORE_SCENE2D_COLLECTION_2026-12-30.md); exact 73501bb passed all eight hosted workflows. Legacy throwing API unchanged.

## 30 December 2026 - 2D entity recycling and rollback

The scene allocator now reuses the lowest available entity slot without a full scan. Eight Windows and eight GCC tests passed; 3,427 hardening checks, with isolated 20,000-entity append median 49.681 to 0.885890 ms and 4,000-hole reuse median 9.71731 to 0.053051 ms. These are creation-only CPU measurements, not frame-rate claims. [Allocator evidence](BLACK_ENGINE_CORE_SCENE2D_RECYCLE_2026-12-30.md); exact 2e2f32a passed all eight hosted workflows after the cancelled Linux Clang job was retried. The suspected 2D rollback defect was not reproduced; exact 2ab18bb passed all seven hosted workflows with the stronger regression, so the record is reconciled as historical/disputed.

## 30 December 2026 - renderer-owned SDR display adjustment

[Issue #17](https://github.com/kiacoder/black-engine/issues/17) is locally qualified for native D3D12/Vulkan offscreen SDR and HDR tone-mapped presentation, with neutral bypass, CPU fallback and explicit unsupported profiles. Eight active mode/adapter comparisons cover 490,264 output pixels, max RGB byte error one and exact alpha/neutral restoration; ordinary rendering with readback disabled and resize passed. [API, qualification and scope](BLACK_ENGINE_DISPLAY_ADJUSTMENT_2026-12-30.md). The first exact push passed native software WARP (10/10) and Windows, Linux and browser builds; a missing shader-tool inventory entry caused the integrity gate to fail and was corrected locally. The corrected cd509f7 passed seven workflows including integrity; its Windows run was cancelled and the unchanged relevant source passed Windows at 2ab18bb, which went 7/7. The prior 10/10 WARP gate remains applicable to unchanged renderer/shader source. The shared GLB/glTF parser's [Unicode metadata validation](BLACK_ENGINE_CORE_GLTF_UTF8_2026-12-30.md) is now published verified with the same hosted evidence. BLACK-NEURO adoption remains separate.

## 30 December 2026 - APP tower and native audio reopen evidence

Eight published APP repairs are reconciled after exact hosted and current native regression checks. Launcher portability and wiki routing repairs remove implicit adapter/sibling-build overrides, pauses and lost exit codes, and validate generated wiki links; all nine exact e5f1174 hosted workflows passed. Two additional CORE repairs, mixed OBJ face attributes and virtual geometry page demand priority, are [published verified](BLACK_ENGINE_CORE_OBJ_PREFETCH_2026-12-30.md) after all eleven exact 810296c hosted workflows passed. Two PNG decoder fixes are [published verified](BLACK_ENGINE_CORE_PNG_REPAIRS_2026-12-30.md) after all eight exact 26da731 hosted workflows passed. Character editor bone-key removal precision is [published verified](BLACK_ENGINE_CORE_BONE_KEY_TIME_2026-12-30.md) after all eight hosted workflows passed on exact 797906c. [Launcher/wiki evidence](BLACK_ENGINE_LAUNCHER_WIKI_REPAIRS_2026-12-30.md). Black Echo also reopened a real endpoint in five injected-failure tests; physical disconnect qualification remains open. [APP evidence](BLACK_ENGINE_APP_TOWER_RECONCILIATION_2026-12-30.md) · [audio evidence](BLACK_ECHO_ENDPOINT_RECOVERY_2026-12-30.md).

## 30 December 2026 - editor command provenance

Deferred UI commands bind to their originating controller, existing Scene identity/revisions and optional entity handle. Stale dialog responses and asset-browser imports fail before mutation. [Issue #16 evaluation and verification](BLACK_ENGINE_EDITOR_COMMAND_PROVENANCE_2026-12-30.md).

## 30 December 2026 - Black Echo bounded endpoint recovery

Opt-in WASAPI reconnection, preserved mixer cursors and control state, bounded cancellation-aware backoff and owner-block timing. 47,376 CPU checks, 23 hardware-free Windows contracts and five actual endpoint sessions passed locally. Device-loss recovery is simulated, not physically qualified. [Evidence](BLACK_ECHO_ENDPOINT_RECOVERY_2026-12-30.md).

## 30 December 2026 - Black Echo master output and stream lifecycle

Independent master gain/mute and explicit stream ownership address the reuse proposal, with 46,232 local CPU checks and two successful Windows endpoint sessions. Physical device-loss and measured acoustic latency remain open. [Evidence and benchmark](BLACK_ECHO_NEURO_REUSE_2026-12-30.md).

## 30 December 2026 - Black Echo PCM WAV input

Bounded classic RIFF/WAVE integer PCM import (mono/stereo, 8/16/24/32-bit, 8 to 192 kHz) feeds the same-rate mixer. 6,135 local checks pass strict GCC, ASan/UBSan and MSVC Windows CPU-only audio tests. RF64, compression, resampling, streaming and editor persistence are not included. [Evidence and Arena integration review](BLACK_ECHO_WAV_IMPORT_2026-12-30.md).

## 30 December 2026 - Black Echo room reverberation and Scene audio

Black Echo now has four-delay late-room DSP, per-voice sends, smooth global presets and bounded tails. Actual Scene generation/revision-safe listener/emitter bindings, material-box occlusion, authored reflective faces and room-zone selection are available on the game side. 45,537 synthetic CPU checks passed strict GCC, ASan/UBSan and TSan; both native and CPU-only Windows 3/3 CTests passed, and an actual shared endpoint rendered/drained 48,000 room-reverb frames. See the [mixer](../engine/black_echo.h), [Scene bridge](../engine/black_echo_scene.h) and [Scene regression tests](../tests/scene_tests.cpp). Automatic editor serialization, HRTF, streaming and non-Windows output are separate milestones. [Audio roadmap](BLACK_ECHO_AUDIO_ROADMAP.md).

## 30 December 2026 - terrain and foliage path qualification

Native opaque lossless clustering, ordinary alpha cutout and separate legacy terrain atlas fixtures passed D3D12/Vulkan. The integrated directional-shadow precision repair and final v47 shadow-enabled terrain replay are published at [02bc48e](https://github.com/kiacoder/black-engine/commit/02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf); **43/43 native CTests** passed, including 16 curved-material cases with zero false unoccluded shadow pixels and all 514 contact blocker samples retained per case. All ten ordinary/clustered images are pixel-exact within each API; all ten cross-API thresholds passed (worst MAE 0.067306617, 0.847559799% affected). Hosted [10/10 push workflows and the separate dynamic main check](https://github.com/kiacoder/black-engine/actions?query=sha%3A02bc48ed8bfcc0b99e207e1935d7f744e74ee4cf) passed. The earlier 29/31 candidate and rejected fine-derivative experiment remain historical evidence. This verifies the scoped shadow defect and terrain investigation, not arbitrary streamed or alpha-clustered PBR or all shadow quality. [Final qualification](GPU_SHADOW_QUALIFICATION_2026-12-30.md) / [Earlier handoff](GPU_QUALIFICATION_HANDOFF_2026-12-30.md).

## 30 December 2026 - selection contour repair

Editor outline boundaries are derived from the projected source union before
depth rejection. Synthetic regression: 100 interior fragments to zero,
with hidden samples still rejected. Complete local editor-render probes
passed on D3D12 WARP and D3D12/Vulkan native supported editor mode;
controlled irregular framebuffer restoration exact. Published as 8874d8a;
all 6/6 triggered hosted workflows passed. Original rock/camera unreplayed; see [editor guide](BLACK_ENGINE_EDITOR.md).

## 29 December 2026 — native authoring and project files

The Windows source editor now has hierarchy, independently editable Horizon props, actual 3D transform handles, searchable and reusable portable assets, V5 standalone projects and V7/V8 managed multi-scene projects, independent recovery snapshots and background save/open/switch jobs. The full CPU Horizon fixture has 3,492 entities including the player, with 3,415 sources; exact V8 storage/encode and lazy-open measurements are detailed in [the editor guide](BLACK_ENGINE_EDITOR.md) and [public benchmarks](PUBLIC_BENCHMARKS.md). Native MSVC, eight scoped CTests and WARP exact framebuffer comparisons passed on the local editor source. The merged source then built a 21,340,672-byte verification executable and passed 11/11 scoped CTests, actual native editor/WARP/Horizon asset preflight (exit 0), and exact 3,720,804-byte reference/V5/V8/switch/recovery framebuffer comparisons. The expanded 89-test Windows CI gate has not yet run on the merged source. The local RTX 4060 D3D12 Project Horizon first frame opened on December 29. This is not a comprehensive physical-GPU or merged-source hosted CI pass. The [public issue register](PUBLIC_ISSUES.md) is the current issue inventory.

The published renderer optimization PR [#5](https://github.com/kiacoder/black-engine/pull/5) merged at [efb1912](https://github.com/kiacoder/black-engine/commit/efb1912163eda8f45ffe0e559c5cf57f439f7da1), with 11/11 applicable post-merge checks recorded on December 28. Security review PR [#6](https://github.com/kiacoder/black-engine/pull/6) merged at [a940375](https://github.com/kiacoder/black-engine/commit/a9403752668d83883ca039a8d3e17b78c953294f). The HZB oracle alert was confirmed fixed; the three Pillow alert manifestations remained blocked upstream at the dated review. See [security review](BLACK_ENGINE_SECURITY_REVIEW_20261228.md). The [public CI status page](https://kiacoder.github.io/black-engine/) and [GitHub Actions](https://github.com/kiacoder/black-engine/actions) provide live revision-specific status.

Current development checkpoint: **30 December 2026**. Published qualification is revision-specific; earlier verified reports are retained below. Development preview, not production release. The declared engine project version is **0.1.0**; preview tags, Project Horizon demo versions, subsystem milestones and format revisions are separate identities. [Version policy](VERSION_POLICY.md).

This is the concise, current cross-system status. Detailed dated evidence belongs in its own report, not another copy of a handoff. [Complete prior working document (immutable e1d3afd snapshot)](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/CURRENT_STATUS.md) preserves all earlier status detail, measurements and unresolved observations.

## 26 December 2026 scoped engineering follow-up

Eight-influence Black-Mesh assets now have an explicit, end-to-end CPU clustering/QEM/BSX/streamed GPU deformation path and a bounded multi-actor Legacy flat-color Scene API. Verified local software WARP raster comparisons: 24 paired frames, 221,184/221,184 exact pixels across ordinary LBS, inverse-transpose LBS and DQS. Per-actor LOD/culling and independent shared-owner generation reuse are qualified. This is not a full native Horizon/physical GPU parity claim; latest hosted qualification is tracked separately. [Detailed implementation, limits and evidence](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md#streamed-animated-multi-instance-scene-batch-33-2026-12-26).

## Published verification

At [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8), all five applicable workflows passed **10/10 jobs**: [Linux](https://github.com/kiacoder/black-engine/actions/runs/51829483581) 2/2, [repository integrity](https://github.com/kiacoder/black-engine/actions/runs/51829483503) 2/2, [sanitizers](https://github.com/kiacoder/black-engine/actions/runs/51829483527) 1/1, [Windows](https://github.com/kiacoder/black-engine/actions/runs/51829483526) 2/2 and [interchange](https://github.com/kiacoder/black-engine/actions/runs/51829483528) 3/3. The final accessibility-only push did not trigger browser CI; [73c9780 browser workflow](https://github.com/kiacoder/black-engine/actions/runs/51828742129) passed 7/7. Hosted capability skips are not physical graphics passes.

The 24–25 December audit cycle closed 100/179 scoped findings; 79 remain visible after retiring the verified fixes (GPU 35, Core 44). WEB 15/15, APP 18/18, TEST 11/11, DOC 14/14, REPO 15/15 at this checkpoint. See the [complete engineering retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

Earlier exact source e1d3afd passed **13/13 jobs** across four workflows:

| Gate | Result | Scope |
| --- | ---: | --- |
| [Browser WASM](https://github.com/kiacoder/black-engine/actions/runs/51797577059) | 7/7 | Both SDKs compile/link, four real hosted WebGL previews, explicit hosted WebGPU graphics skips |
| [Windows build and CPU smoke](https://github.com/kiacoder/black-engine/actions/runs/51797577175) | 1/1 | MSVC build / CPU tests and headless package |
| [Linux research](https://github.com/kiacoder/black-engine/actions/runs/51797577124) | 2/2 | GCC/Clang, CPU and software Vulkan X11/Wayland presentation |
| [Scene interchange](https://github.com/kiacoder/black-engine/actions/runs/51797577189) | 3/3 | GCC/Clang/MSVC SDK and cooked runtime qualification |

### Browser preview

The WebGL 1, WebGL 2 and WebGPU targets are explicitly **experimental RHI sample previews**, not native Black-Mesh/Horizon/PBR parity. Both Emscripten 4.0.9 and 7.0.0 compile/link all three. Actual local Chrome WebGPU rendering of the two exact, hash-verified CI-produced artifacts (artifact IDs 17853381274 for 4.0.9 and 17853226533 for 7.0.0; downloads require account access and are retention-limited) passed all eight scenarios, including pixels, 34 draws, resize, input, and fresh readback. The three hosted WebGPU graphics steps were skipped on unavailable adapters, not counted as graphics passes. The original preview-scope web audit is verified; production native parity remains open. See [platform guide](PLATFORM_BUILD.md#experimental-browser-preview) and [hosting contract](RHI_HOSTING_CONTRACT.md).

### Native RHI

- Windows Vulkan and D3D12 are primary graphics targets; actual native pixel, resize, HDR, fence and teardown suites pass on the documented adapters. D3D9, D3D11 and OpenGL are reduced-scope backends, not native feature equivalents.
- Recent targeted repairs include completion-protected staging/arenas, native encoder cancellation/recovery, independent renderer transform observations, shared-owner LOD cache, cached legacy view/UBO allocation, explicit retirement and optional-resource contracts, and checked shader/texture lease handling. The public issue register and dated test logs distinguish these individual verified fixes from open architecture and hardware qualification.
- The historical intermittent Intel D3D12 crash (BE-001) is **not conclusively attributed or closed**; repeated symbolized native Intel/NVIDIA checks have not reproduced it. Intel Vulkan physical graphics remains unqualified. [Known failures](KNOWN_FAILURES.md).
- Linux CPU and software Vulkan WSI probes pass on GCC and Clang; full native renderer and physical Linux GPU remain unqualified. [Linux capability status](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md).

## Feature scope

| Area | Verified scoped implementation | Remaining qualification |
| --- | --- | --- |
| [Black Echo](BLACK_ECHO_AUDIO_ROADMAP.md#status) | CPU mixer, classic integer PCM WAV decode, Windows WASAPI, spatial stereo, occlusion, reflections, room reverb and Scene bindings | Streaming, persistent editor components, HRTF and Linux/browser playback |
| Black-Mesh | Static virtual geometry pipeline; native clustered geometry, GPU LOD, indirect drawing and streamed-page facilities. Accepted shared-static workload: one 32,768-triangle asset × 320 instances = 10,485,760 **effective** source triangles before selection. | Unique-geometry scalability, arbitrary production content/deformation, native streamed PBR, measured matched-workload comparison; no Nanite parity or superiority claim. |
| Black-Horizon | Native lighting, PBR, atmosphere, shadow and HDR experiments with documented actual captures and CPU/GPU oracles. BVG current-scene V58 is a diagnostic 60/68 original, 61/71 expanded; V46 accepted experimental baseline. | Production timing, residual lighting masks, general GI/reflections/atmosphere coverage; no promotion or gameplay FPS claim. |
| 2D / physics | First-party CPU sprite/tiles, deterministic fixed-step simulation, collisions and replay tooling; hardware parity is per-feature. | Remaining reported physics/2D audit findings and complete GPU parity; standalone Crate Lab references are not the first-party general solver. |
| Native asset import | Owner-approved essential GLB/glTF/FBX/OBJ/MTL supported-profile milestone; JPEG, material maps, native skeletal/morph evaluation, rigged playback and cooking under documented limitations. | Full conformance, arbitrary authoring, semantic extensions and physical Linux GPU. |
| Scene interchange | USD native/strict bridge, Blender pinned bridge, Alembic optional native Ogawa or SDK bridge, cooked caches and controlled native samples. | Full format/scene fidelity, broad authoring, runtime isolation and diverse physical device qualification. |
| Editor and AI authoring | Native Windows F2 editor; hierarchical object transforms and search, independent props, bounded history, V5/V7/V8 portable project and asset browser, background save/open/recovery, local native/WARP tests. Historical NVDA 26/26 and high-contrast checks remain documented for the earlier UI. | Full-tool accessibility, broader GPU qualification, arbitrary format import/cooking, global asset identities, asynchronous GPU residency, and general AI Creator remain open. |

Source evidence: [Black-Mesh findings](../research/BLACK_MESH_FINDINGS.md), [BVG evidence](BVG_CURRENT_EVIDENCE.md), [asset milestone Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), [importer qualification guide](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md), [scene interchange gates](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md), [2D physics](2d/physics2d.md), [3D Crate Lab](3d/crate_lab.md), [v1 release gates](BLACK_ENGINE_V1_RELEASE_GATES.md), [Black Forge task roadmap](BLACK_FORGE_TASK_ROADMAP.md), [dated Black-Mesh detail and evidence](BACKEND_OPEN_TASKS.md), [AI research](../wiki/AI-Creator-Research.md).

## Project Horizon release and current source

The sole current public development prerelease is the [Project Horizon mountain-base package](PUBLIC_PREVIEW.md), source d234696, with verified executable attestation, assembled ZIP checksum and extracted CPU asset preflight. It predates the new editor; its earlier gallery is genuine Vulkan capture evidence, not fresh GPU qualification of the released executable.

## Versioned historical observations

Project Horizon **demo checkpoints** v0.27 and v0.32 are dated experiments, not engine semantic versions. Their original captures, mixed results and statistics remain in [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md) and the immutable prior status snapshot linked above. Any newer measurement must specify the scene, hardware, commit, configuration and exact comparison contract.

For immutable dated results and the full project's history: [development history](BLACK_ENGINE_HISTORY.md), [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md), [archive index](archive/INDEX.md). At source checkpoint f8fb86a, 406 commits are reachable, not 406 independent features. The retrospective includes 58 first-parent integration and repair checkpoints dated 24–25 December. Use the live Git commands in the ledger for the present checkout.

## Security and dependency scope

Eight previous CodeQL alerts were repaired and confirmed fixed (not dismissed). One underlying Pillow advisory had multiple alert manifestations at the latest documented security triage; it remains open pending an upstream patched release; the USD decode boundary is hardened and strict tests passed, not represented as a dependency patch. Original engine code is licensed under [0BSD](LICENSING.md); the approved scoped importer libraries and separate isolated reference labs retain their own terms and [dependency notices](../THIRD_PARTY_NOTICES.md) and [Article Zero boundaries](MASTER_PLAN.md).

Next work: [active continuation](NEXT.md). Historical raw local capture files are not guaranteed to be present in a public clone; do not infer fresh verification from a historical report.
