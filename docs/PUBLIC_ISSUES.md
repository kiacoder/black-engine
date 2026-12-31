# Public engineering issue register

Snapshot: **31 December 2026**. Each record has a stable audit ID. This is a research and development register, not a list of independently reproduced defects. It includes open defect candidates, feature gaps, engineering improvements, qualification gaps and recently closed records. Historical severity reflects the audit report, not a validated current security score. Fixed means a scoped verified repair was previously published; local verified is not a hosted CI pass.

Sensitive implementation/reproduction details and raw audit reports are deliberately excluded. Report security concerns through the repository security policy rather than publishing exploit steps. [GitHub Issues](https://github.com/kiacoder/black-engine/issues) · [Interactive towers](https://kiacoder.github.io/black-engine/) · [Machine-readable register](PUBLIC_ISSUES.json).

**228 registered**: 147 open/untriaged, 0 locally verified pending hosted qualification, 1 partial, 6 disputed/historical, 74 published verified.

Eight APP records were promoted only after verifying the earlier published source, the exact 02bc48e Windows 91/91 hosted gate, and the current e78c063 native control probe and 7/7 targeted CTests. [Scoped APP tower reconciliation](BLACK_ENGINE_APP_TOWER_RECONCILIATION_2026-12-30.md). The broad feature gaps remain separate; no new fixes are claimed simply because a status was reconciled. A7-REPO-02 and A7-DOCS-01 are published verified after all nine workflows passed on exact source e5f1174: [launcher and Wiki routing repairs](BLACK_ENGINE_LAUNCHER_WIKI_REPAIRS_2026-12-30.md). A5-F-29 and A9-DEEP-010 are published verified after all eleven exact 810296c workflows passed, including the six-test software WARP gate: [OBJ and page demand repairs](BLACK_ENGINE_CORE_OBJ_PREFETCH_2026-12-30.md). CORE-02 and A4-F-22 are published verified after all eight exact 26da731 workflows passed: [PNG repairs](BLACK_ENGINE_CORE_PNG_REPAIRS_2026-12-30.md). A4-F-08 is published verified after all eight exact 797906c workflows passed: [bone key time repair](BLACK_ENGINE_CORE_BONE_KEY_TIME_2026-12-30.md). A10-ASSET-GLTF-01 is published verified: cd509f7 had seven successful workflows and a cancelled Windows run; the unchanged importer and parser tests passed on 2ab18bb, whose seven workflows all passed. See [glTF Unicode repair](BLACK_ENGINE_CORE_GLTF_UTF8_2026-12-30.md).

[GitHub issue #17](https://github.com/kiacoder/black-engine/issues/17): scoped GPU SDR display adjustment verified by original software WARP 10/10, corrected integrity and descendant Windows 92/92; original integrity failure and cancelled Windows run retained. [Display evidence](BLACK_ENGINE_DISPLAY_ADJUSTMENT_2026-12-30.md).

A3-PHYS-01: existing transactional physics tick verified against a stronger rollback regression on Windows and Ubuntu GCC. A prior successful collision's contact view and all body fields survive two consecutive budget failures; a subsequent successful step publishes fresh contacts. Both the original 8fd4976 implementation and later a0ce6ea already publish by swapping scratch state only on success. No runtime repair was necessary and no partial-state defect was reproduced. Exact 2ab18bb passed all seven hosted workflows, including standalone physics. This candidate is reconciled as historical/disputed rather than counted as a newly fixed runtime bug. [Regression](../tests/2d/physics_tests.cpp).

A9-DEEP-042 and A9-DEEP-043: the existing axis-aligned physics contract intentionally invalidates committed contacts only on successful mutation and uses stationary static bodies as support roots, not counted resting dynamics. New regression cases verify contact retention on rejected mutations, invalidation on successful creation, and static-only/edge/wrong-side/airborne/support classification across all four cardinal directions. No runtime behavioral repair or new fixed-bug count is claimed. Local Windows standalone 33/33 CTests, targeted GCC Release and ASan/UBSan 21/21 cases (300 seeded impacts) passed; exact 387c33c passed all eight hosted workflows, including standalone physics 52885886348. [Physics contract](2d/physics2d.md) and [regression](../tests/2d/physics_tests.cpp).

A7-GPU-02: the Vulkan HLSL leaf variant had drifted from the canonical HLSL capacity contract. It now matches except for descriptor annotations; the new parity regression fails with the prior variant and passes after the correction. Repeat official DXC compilation, SPIR-V validation, source receipt and exact shader inventory passed; the hosted Windows gate now includes this test. Current native D3D12/Vulkan valid-scene culling passed 2/2 twice with identical oracle outputs (17/296 clusters; repeat/rebuild and 93,330 changed pixels on each). Exact aea36a1 passed the Windows native test gate; CPU diagnostics 52902511290 failed at the TSan linker (test allocation overrides conflicted with sanitizer interceptors, not a reported race). The correction preserves fault injection in ordinary builds and requires ordered admission/streaming completion under TSan; exact correction 42cac76 passed all eight hosted workflows, including both Clang TSan and LLVM coverage jobs of 52905056152. Broader hierarchy capacity and cross-backend synchronization remain open; no new fixed count. [Parity test](../tests/black_mesh_shader_parity_tests.cpp).

A7-GPU-02 follow-up: the legacy world-scene hierarchy traversal now binds immutable per-depth logical extents, independently of GPU-written counters. Both CPU construction and the three shader variants check applicable node/child ranges; bounded atomic reservations preserve allocation bounds and flag saturated destination state instead of publishing additional draws. The next frontier is explicitly read-write for the atomic reservation. An ordinary two-leaf isolated test fills its destination exactly, then exercises a full destination with guard words and a fresh retry; verified software WARP and physical RTX 4060 D3D12/Vulkan all passed (3/3). Both full native renderer tests passed CPU-oracle comparison, repeated frames and scene rebuild: 17/296 visible clusters, 58/100 visited nodes, 27 visible nodes, five levels, 93,330 changed pixels each. Native sampled temperatures 65.00-66.70 C (not peak). Repeat GLSL and pinned DXC SPIR-V compilation/spirv-val Vulkan 1.0 passed (13376 and 9264 bytes); D3DCompiler_47 exact repeated hierarchy bytecode (10620 bytes), 127 unchanged archive entries, 128 exact source identities and materialized native archive, 737-file/227-module inventory, 7/7 archive and inventory regressions, native shader parity 1/1. The hosted WARP gate now includes the isolated capacity receipt without a physical-adapter fallback. Broader atlas selection and synchronization review remains open; no new fixed count, FPS or arbitrary buffer-corruption guarantee. Exact a9c057a267f7935e5d4b0b80e62756cf1cde01fb passed all ten hosted workflows (Windows 52930896383, software graphics 52930896513, Linux 52930896664, browser 52930896468, BVG CPU 52930896512, dependency review 52930896460, parser sanitizers 52930896571, physics 52930896418, integrity 52930896461, interchange 52930896473; WARP job 163873172213 verified 12/12, no skips, explicit hierarchy capacity and guard proof passed). [Regression](../tests/renderer_gpu_culling_tests.cpp). Atlas follow-up: the projected-error LOD traversal now uses the same immutable logical-capacity contract, with a shared 32-byte metadata record per depth, checked host ranges, explicit read-write frontier bindings and bounded reservations in canonical HLSL, runtime GLSL and compile-only Vulkan HLSL. The isolated valid two-leaf exact-fill, saturated-counter guard and fresh-retry fixtures passed on software WARP and physical RTX 4060 D3D12/Vulkan; streamed scene WARP also passed (2/2 strict software tests, 221,184 exact pixel comparisons). Native culling, atlas and owner-cache tests passed 6/6 across both backends, including 256/48 near/far source triangles and the two-entity exact-capacity stress (65 selected clusters each, 130 total); shared reuse, repeated sets, mirror oracle, round-trip and failure recovery passed. Sampled GPU temperatures were below 67 C during the completed tests, not peak measurements. Repeat GLSL/DXC SPIR-V validation passed (13372/9016 bytes); repeated D3DCompiler_47 bytecode (6356 bytes), 127 unchanged entries, exact 128-source archive and 737-file/227-module inventory, 7/7 archive/inventory regressions and native shader parity 1/1 passed. Exact 282bea8058f7571f791dba2274338d22c4066ea7 passed all ten hosted workflows (Windows 52936976881, software graphics 52936976814, Linux 52936976781, browser 52936976698, standalone CPU physics 52936976798, dependency review 52936976824, parser sanitizers 52936976835, integrity 52936976780, interchange 52936976754, Pages 52936976777). Strict WARP job 163893446537 verified 12/12 required tests, no skips; its explicit assertions for both legacy hierarchy and atlas capacity, guard words and fresh retry passed. Published verified. Scope is renderer-built hierarchy capacity and bounds, not arbitrary device-state corruption, cross-backend synchronization, or FPS. A7-GPU-05 synchronization follow-up: review confirmed the hierarchy host explicitly transitions storage producers, consumers and indirect arguments on native D3D12 and Vulkan, including repeated write-state barriers. The Vulkan RHI test previously reinterpreted a generated draw record as dispatch groups 3/1/7, even though the canonical shader indexes only x; the repeated z groups could write the same output concurrently. A separate producer now emits 3/1/1, the sentinel-filled consumer retains distinct 3/1/7/5, both are read back exactly, and no production shader or runtime is changed. Four named physical-GPU CTests explicitly select direct-dispatch hierarchy/atlas fallback on D3D12 and Vulkan (both culling and full LOD atlas); all four pass, with the same valid-scene CPU oracle and exact-capacity 65+65 clusters, near/far 256/48 source triangles, mirror oracle, round-trip and recovery. Corrected Vulkan compute CTest also passes (producer/consumer PASS, groups=3/1/1, consumer=3/1/7/5, descriptor snapshots A/B=3/1/7/5); independent native D3D12 compute CTest passes (multi-dispatch 12/15/18/21 and generated indirect groups=2, values 0xc0ffee/0xc0ffef). Six native tests 6/6 on RTX 4060, sampled below 58 C, not peak. No new benchmark, no assertion of full synchronization closure, no new fixed count. A7-GPU-05 remains open. Exact eb5575b7558fd194cc62c006e6506277b633e7c0 passed all eight triggered hosted workflows: Windows 52939808870, Linux 52939808874, browser 52939808810, BVG CPU 52939808928, dependency review 52939809010, parser sanitizers 52939808827, interchange 52939808842 and repository integrity 52939808886. Physical GPU tests are local evidence, not hosted qualification. A7-GPU-05 D3D12 storage-state repair: a read-only root SRV was accepted while the logical StorageReadWrite state mapped to native UAV access. A controlled bind-only regression reproduced the incorrect acceptance on software WARP (one failed assertion, exit 1; no dispatch in the invalid state; original legal-transition readback still passed). D3D12 now rejects this binding before issuing the root SRV, requires StorageRead and preserves writable UAV states; Vulkan behavior is unchanged. The same test now rejects, transitions and rebinds, producing exact 12/15/18/21 and the existing indirect readbacks. Seven physical RTX 4060 native tests pass (D3D12 compute, culling and full atlas direct/indirect; Vulkan culling and full atlas); sampled 63.86-66.61 C, not peak. All 13 freshly built strict WARP tests pass, zero skips or omissions (26.38 s), including the new explicitly verified software compute CTest and receipt checks for invalid SRV rejection and legal readback. The default renderer, valid transitions and CPU fallback remain unchanged. This repairs a specific D3D12 state contract, not all cross-backend synchronization; A7-GPU-05 remains open, no fixed-count or FPS claim. Exact b387f4459edc90c9972fed76ecdc2ce4a9608443 passed all ten hosted workflows (Windows 52942625146, software 52942625008, Linux 52942625066, browser 52942625091, BVG CPU 52942625362, physics 52942625087, dependency 52942625094, parser sanitizers 52942624975, integrity 52942625126, interchange 52942625038). Hosted WARP job 163912353434 strictly verified 13/13, no skips or omissions; explicit software identity, SRV rejection and legal readback assertion step passed. A7-GPU-05 Vulkan atomic draw-counter repair: StorageWrite has no Vulkan shader-read access in its destination barrier. A declared ReadWrite binding could previously accept that write-only logical state. A bind-only Black-Mesh hierarchy regression reproduced the incorrect acceptance on physical RTX 4060 (exit 1, no invalid dispatch). Vulkan now requires StorageReadWrite for ReadWrite bindings, preserving legal read-only and write-only bindings. The corrected isolated test rejects the state three times and preserves exact fill, guard words and fresh retry. A full renderer run with only that stricter binding check then safely failed at the first GPU-driven frame (explicit StorageReadWrite error, CTest exit 8); both legacy and atlas leaf atomic draw-count buffers were still transitioned as StorageWrite. Both transitions now use StorageReadWrite; no shader, CPU fallback or D3D12 native resource-state mapping changed. On rebuilt native binaries ten tests pass: physical Vulkan isolated capacity, RHI compute, culling and atlas direct/indirect; physical D3D12 culling and atlas direct/indirect. The culling oracle reports 17/296 clusters, 58/100 visited nodes, 27 visible nodes, five levels and 93,330 changed pixels; atlas near/far 256/48 triangles, exact 65+65 clusters and shared reuse, mirror oracle, round-trip, failure recovery. Final GPU sampled 57.89-61.16 C, not peak; one 16-percent utilization preflight deferred remaining tests until idle (no test failed). Strict integrated WARP hierarchy/atlas capacity and streamed scene tests passed 2/2 on current binaries, no skips. This addresses the declared read/write synchronization and atomic draw-count paths only; A7-GPU-05 remains open, no general cross-backend closure, new fixed-count or FPS claim. Exact 7d3d7357eb93c9ac0d32a33fae3d61864b813ee5 passed all ten hosted workflows (Windows 52945215194, software 52945215326, Linux 52945215294, browser 52945215271, BVG CPU 52945215316, physics 52945215332, dependency 52945215314, parser sanitizers 52945215367, integrity 52945215321, interchange 52945215247). Hosted WARP job 163920984587 strictly verified 13/13 required tests with no skips or omissions, including explicit state rejection, legal readback and hierarchy/atlas capacity proof assertions. Native physical GPU tests remain local evidence.

BE-010: a scoped BSX ownership defect was reproduced using two independent valid mapped assets. Section lookup now requires the current mapping's borrowed directory entry, preserving own-section data and mapping moves while rejecting accidental cross-asset references. Windows BSX/GPU LOD/page reader 3/3, strict GCC/ASan/UBSan, and verified software WARP asset 1/1 passed. Immutable backing and live-view lifetime remain required; broader alignment review remains open. Exact 33f1ce3 passed all eight hosted workflows, including Windows 52915445608, scene interchange 52915445591 and browser WASM 52915445654. [Regression](../tests/bsx_asset_tests.cpp). BE-010 / A9-DEEP-007 structural-first follow-up: the mapped BSX reader previously prefetched the mapping and scanned base vertices and indices before rejecting malformed extension metadata. Two ordinary synthetic fixtures with both malformed structural metadata and malformed base content reproduced the old ordering (two failed assertions, CTest exit 8). The reader now validates cheap header, directory bounds/alignment, known schemas and joint pairing before OS prefetch/advice and the base content scan. All accepted v1/v2/v3 assets still eagerly validate every original base vertex/index and optional attribute value, and zero-copy mapping and immutable backing/lifetime requirements are unchanged. Corrected Windows Release BSX/GPU LOD/page reader 3/3, strict GCC 15.2 and ASan/UBSan BSX tests, and explicitly verified software WARP asset consumer 1/1 passed; packed eight streams and semantic rejection remain exact. This avoids unnecessary scanning of structurally rejected assets, not a measured valid-input speedup or lazy semantic validation; no timing/FPS or new fixed-count claim. Both broader items remain open. Exact 348da5355ee03559cdbb3d0af7a91c8108a1d3cd passed all seven triggered hosted workflows: Windows 52947496750, Linux 52947496722, browser 52947496691, physics 52947496704, parser sanitizers 52947496732, interchange 52947496685 and repository integrity 52947496706. The software WARP asset test was local evidence, not a hosted workflow for this exact commit.

A8-CPU-DEFORM-02: page deformation now reuses one exact-size, fence-completed scratch set; output buffers remain individually owned and any failed invocation retires the active set. Per three streamed fixture modes, four successful poses across two sizes use 8 rather than 16 scratch allocations, retain previous output, and match CPU deformation and bounds. Explicit WARP and RTX 4060 D3D12/Vulkan pass, including controlled rejected refresh and fresh retry. The fence wait and retained memory tradeoff remain; no FPS claim. Exact 7004d33 passed all ten hosted workflows, including software graphics 52911454034 (11/11 WARP tests, no skips; three scratch reuse and three rejection/retry receipts). [Regression](../tests/black_mesh_extended_page_warp_tests.cpp). A8-CPU-DEFORM-01 bounded submission follow-up: the actual five-page/82-vertex streamed skin fixture previously recorded five GPU submissions, reproducing the one-fence-per-page bottleneck in all five test modes. Up to four pages now share one submission and completion wait; independent metadata, palette, packed scratch and status buffers remain alive through the fence, ordered copies are queued before command-list recording, and no result is published until every chunk passes status validation. The single-page API remains available. All five modes now record exactly two submissions (60% fewer) on verified software WARP and physical RTX 4060 D3D12/Vulkan, matching CPU deformation and conservative bounds. Rejection of an invalid page in the second chunk preserves every old output after the first chunk completes; an independently moved retry succeeds. Single-page scratch resize, rejected refresh and fresh retry remain covered. Native temperature samples 60.82–62.42 C (not peak). Strict GCC 15.2 warning-as-error syntax passed for both changed translation units. Rebuilt full software WARP renderer scene test passes 1/1, with 221,184/221,184 exact CPU/GPU pixels across three policies and independently posed shared-owner actors; stale, duplicate, partial, and short-palette rejections retain coverage. The maximum retained scratch sets increase from one to four, bounded by the existing per-page vertex/joint limits; draw result lifetime remains independent. Optional same-build isolated A/B (--ab), three warmups per side and six alternating pairs of ten iterations: Vulkan median paired speedup 2.07x (median-side 2.14526 to 1.08550 ms, six of six faster); D3D12 results are noisy (four of six faster, two slower), no reliable D3D12 timing claim. All timed submission counts and final CPU-oracle pose results verified. Native benchmark endpoint samples 62.59 to 66.15 C, not peak. [Raw evidence](benchmarks/2026-12-31-page-skin-batches.json). This is not a measured frame-time improvement; still synchronous per chunk, so A8-CPU-DEFORM-01 remains open. Hosted qualification pending.

A8-GPU-DEFORM-03: GPU page and Scene/PBR skinning no longer allocate a full tangent stream when the source has none. Both canonical shader languages guard the initial fallback and final tangent stores using the existing presence flag; the unused binding is a distinct 16-byte storage UAV (not a drawable stream). Existing tangent streams, CPU fallback, status and bounds checks remain. Baseline WARP failed both absent-tangent streamed BSX allocation assertions; corrected packed DQS and separate LBS cases passed on explicitly verified WARP and RTX 4060 D3D12/Vulkan (3/3), with CPU position/normal/color and bounds parity, and unchanged tangent-present regression coverage. Per five-page, 82-vertex fixture, requested tangent output capacity is 1312 to 80 bytes (93.9% smaller); actual total Scene binding accounting for the four-vertex no-normal-map actor is 1260 to 1212 bytes. Native PBR sun and point shadow tests passed 4/4; eight absent-tangent image comparisons had mean absolute RGB byte error at most 0.000434028, worst channel 16, and the invalid-bound rejection/recovery probe passed. Prior normal-mapped and animated shared-owner tests still pass. Sampled physical GPU 51.23-56.29 C, not peak. NDK 28.2 GLSL compile/validation and repeat exact SPIR-V (23112 bytes); D3DCompiler_47 exact repeated DXBC (13368 bytes), only one changed archive entry, 127 unchanged, 128/128 source identities, strict shader inventory 737 files/227 modules and archive/inventory regressions 7/7. Materialized native archive matched all 128 entries; D3D12 PBR and repeat strict WARP 1/1 ran with offline bytecode verification enabled. No physical VRAM, FPS or universal mesh claim. Exact 7930699fcdb0ae808274b97bda330b2f56b88fc4 passed all ten hosted workflows (Pages 52925812703, parser sanitizers 52925812741, Windows 52925812821, Linux 52925812814, integrity 52925812840, interchange 52925812761, browser 52925812785, physics 52925812718, software graphics 52925812731, dependency review 52925812755; WARP job 163856533317 verified 11/11, no skips, two absent-tangent proof markers and three scratch/rejection markers passed). [Page regression](../tests/black_mesh_extended_page_warp_tests.cpp), [Scene regression](../tests/skin_scene_gpu_tests.cpp).

A9-DEEP-012 is a documented borrowed-device contract rather than a reproduced lifetime defect in the current engine. All production uses of SkinGpuDeformerV1 were audited: the diagnostic helper places the context on the stack while its caller owns the device; the preview ComputeDevice constructs it only after creating its owned device and explicitly destroys it before resetting the device/window. The native test follows reverse local lifetime order. The type is neither copyable nor movable. New regression creates and destroys an unused context, three resource-owning contexts and their corresponding one-shot contexts on the same live device, then exercises the existing reusable GPU/CPU oracle and rejected-upload tests. Explicit verified software WARP, RTX 4060 D3D12 and Vulkan independently passed (3/3); sampled physical GPU 48.02-49.48 C, not peak. Max absolute error 1.19209e-7 on WARP and 2.38419e-7 on both native APIs for the full test. This reconciles the existing supported-use audit candidate as historical/disputed, not a new runtime repair, an arbitrary lifetime guard, or a leak proof. The owner-lifetime requirement still applies to external callers. Exact 3395e5ba7ac23584f039cd782764e88b991ca584 passed all ten hosted workflows (Windows 52923346878, interchange 52923346919, browser 52923346890, parser sanitizers 52923346885, Pages 52923346968, software graphics 52923346908, integrity 52923347181, Linux 52923346850, dependency review 52923347024, physics 52923347054; WARP job 163848479829 verified 11/11, no skips, teardown receipt passed). [Regression](../tests/skin_gpu_tests.cpp).

A9-DEEP-011: the diagnostic GPU skin context was permanently poisoned by a rejected ordered upload even though native staging had rolled back the batch. Retrying is now permitted only for that pre-recording failure class; later uncertain encoder/submission failures remain sticky. Baseline D3D12/Vulkan failed the regression. Corrected native D3D12, Vulkan and verified software WARP passed consecutive rejected refreshes and CPU-oracle retry (3/3). Exact 8da18fa passed all eleven workflows, including software graphics 52908884501 and its 11-test WARP receipt. [Regression](../tests/skin_gpu_tests.cpp).

A9-DEEP-041: a concrete CPU reference-culling status defect was reproduced and repaired locally: zero-vertex leaves returned success while retaining stale output. All three flat, hierarchy and single-root failure cases now report invalidHierarchy and preserve the prior output. Windows hierarchy/culling 2/2, strict GCC and ASan/UBSan pass. Immutable builder provenance is still required; arbitrary hierarchy/GPU bounds qualification remains open. [Regression](../tests/black_mesh_culling_tests.cpp). Exact 0e4f830 passed all eight hosted workflows. A9-DEEP-041 CPU reference culling efficiency: prepare the invariant six scaled plane coefficients once per flat/hierarchical request, rather than renormalizing each tested bound; the original conservative support/roundoff arithmetic and invalid-input contract remain. An independent repeated-normalization reference agrees exactly across 512 deterministic oblique, widely scaled frusta and 257 leaves (131,584 flat classifications), with identical visibility IDs and consistent accounting, plus existing tangent/extreme/invalid regressions. Windows culling/hierarchy 2/2, strict GCC 15.2 and ASan/UBSan passed. Rebuilt physical RTX 4060 D3D12/Vulkan culling and atlas 4/4 and strict verified WARP integrated 2/2 passed; 17/296 visible clusters, 93,330 changed pixels and atlas exact 65+65=130 clusters retained. Native sampled 59.70–62.68 C, not peak. GCC -O3 CPU benchmark (524,288 source triangles, 16,384 leaves, five fanouts; six alternating old/new executable pairs, each with three warmup and 15 measured flat/hierarchy pairs): sparse 23 visible, paired median flat speedup 1.83–1.87×, hierarchy 1.09–1.27×; fully visible 16,384 leaves, flat 2.16–2.21×, hierarchy 1.52–1.74×. All compared oracle outputs and traversal counters match; stored paired ratios independently recomputed. This is isolated CPU traversal, not overall FPS or arbitrary hierarchy/GPU validation. A9-DEEP-041 remains open, no fixed-count change. Exact e0bfc184614b38c5ed850d99dbf63fac093f0afb passed all eight hosted push workflows (Windows 52950360031, Linux 52950360078, browser 52950359960, parser sanitizers 52950359848, standalone physics 52950359959, scene interchange 52950359924, integrity 52950359935, Pages 52950359972). Both benchmark records were verified on the live showcase; physical GPU tests above are local. [Raw samples](benchmarks/2026-12-31-frustum-preparation.json).

A8-CPU-FALLBACK-01: exact packed source triangle coverage reduces scratch word storage by approximately 87.5% at one and eight million IDs, in both generic base ancestry and pinned fallback validation. Large shuffled isolated proof is faster, linear proof is slower; no overall speed claim. Windows/GCC, scoped sanitizer, real Emscripten cooperative reader and software WARP pass. [Evidence and limits](BLACK_ENGINE_CORE_TRIANGLE_COVERAGE_2026-12-31.md); exact feaa082 passed all nine hosted workflows.

A8-DOC-BACKLOG-01: live documentation routes active work to [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) and findings to [Bug Towers](PUBLIC_ISSUES.md), retaining [Black-Mesh detail and dated evidence](BACKEND_OPEN_TASKS.md) without presenting the historical counts as current. Local documentation/link and showcase validation passed (729 Markdown files, 3962 references); exact feaa082 passed all nine hosted workflows.

A5-F-34: checked scene sprite collection reports typed rejection without changing the last completed frame, counters or buffer addresses. The legacy throwing API remains; opting in lets callers retain the previous frame rather than drop it. Local Windows/GCC and ASan/UBSan tests passed; exact 73501bb passed all eight hosted workflows. [Collection evidence](BLACK_ENGINE_CORE_SCENE2D_COLLECTION_2026-12-30.md).

A5-F-35: optional caller-owned exact world-transform cache preserves logical budget and invalidates on scene mutation. Static synthetic collection median 24.6257 to 6.05986 ms over 20 frames, all prepared frame data exact. Legacy callers remain unchanged. Local Windows/GCC tests passed; exact c9dcc03 passed all eight hosted workflows. [World cache evidence](BLACK_ENGINE_CORE_SCENE2D_WORLD_CACHE_2026-12-30.md).

A5-F-38: monotonic draw queues bypass sorting and temporary scene/tile/overlay queues consume draw storage instead of copying it. Stable ordering and batch rules retained; local 14 Windows and 14 GCC tests plus 570 sanitizer checks pass. [Queue evidence](BLACK_ENGINE_CORE_DRAW_QUEUE_2026-12-30.md); exact 34ed2c6 passed all eight hosted workflows.

A9-DEEP-009 follow-up: A follow-up to the admission transaction repair (A9-DEEP-009) addresses failures after a page request has already been accepted. In a controlled valid-page test, sustained background allocation failure caused the original native reader to terminate (Windows CTest exit 8). Each accepted request now reserves its completion node before publication, and the native worker transfers the same node between queues without further queue allocation. Decoding writes directly into that node; diagnostic string allocation failure cannot prevent a typed failed completion. A failed or cancelled result releases its existing reservation, and the cooperative reader still processes at most one page per owner poll. This trades bounded per-pending-request metadata for failure-safe completion; the payload byte budget and current synchronous browser decode contract remain. The regression admitted 130 valid requests, received 130 ordered failed results under allocation pressure, then successfully retried. Windows Release page reader and explicitly verified software WARP asset consumer 2/2, GCC 15.2 Release and ASan/UBSan 1/1 each, and actual Emscripten/Node cooperative reader passed locally. The global allocation-failure fixture remains excluded from TSan; ordinary concurrency coverage is retained, and the GCC 15.2 instrumented TSan page-reader test passed (1/1; sanitizer symbols and clean diagnostic log verified). Hosted qualification: 4239d1958ac80845619be29136d23baf275b708e passed all eight triggered workflows (Windows 52919927836, interchange 52919927884, physics 52919927893, parser sanitizers 52919928099, browser 52919927913, Linux 52919927895, integrity 52919927866, CPU diagnostics 52919927862; LLVM coverage 163837358441 and Clang TSan 163837358816). This does not close A8-CPU-WASMIO-01 or add another fixed audit count. A8-CPU-WASMIO-01 cooperative contention follow-up: a native cooperative-path regression paused a valid read during allocation; the prior implementation failed the admission/cancellation assertion (Windows CTest exit 8). The owner admission mutex is now released while a separate I/O mutex protects stream lifetime; cancellation keeps the in-flight charge until retirement, rejects duplicate in-flight admission, suppresses a stale completion and allows an exact fresh-generation retry. The new simulation and native page-reader tests passed 2/2 on Windows and strict GCC 15.2 Release and ASan/UBSan, including the explicit paused-read marker. Actual Emscripten 7.0.0/Node 24.19 cooperative page-reader regression passed, and strict software WARP asset consumer 1/1 passed. CI now explicitly builds and requires the simulation in Windows CPU, portable core and sanitizer gates. Native worker behavior remains unchanged. Single-thread browser decoding still processes one synchronous page per poll; no asynchronous decoding or frame-latency claim. A8-CPU-WASMIO-01 remains open; no audit count change. Hosted 0ff5871 integrity workflow 52952722481 failed two gate-test assertions: stale 93/31/23 required-suite counts and a production-source uniqueness check that also counted the two intentionally recompiled simulation sources. The correction retains exact 94/32/24 coverage, verifies the 18 unique production sources separately, and requires the exact simulation source list and compile definitions. All 17 gate tests and the coverage self-test passed locally. The complete integrity workflow command set was also exercised on Windows and WSL Ubuntu (one optional package native-resolver test skipped because no executable was supplied); all non-skipped checks passed, including exact materialization of 227 SPIR-V modules and the 737-file shader inventory. Original exact 0ff5871eb982c241ab5246cd9d82b5eb11731fc4 completed 10/11 hosted workflows (Windows 52952722538, Linux 52952722458, browser 52952722556, parser sanitizers 52952722644, physics 52952722491, scene interchange 52952722705, dependency 52952722600, BVG 52952722487, portable architectures 52952722539, and CPU diagnostics 52952722460); the known integrity failure 52952722481 is retained above. Exact correction 341a3847e909b066dd23ae56514ef9f888feef9c passed all five triggered workflows (integrity 52953866724, Windows 52953866813, Linux 52953866751, parser sanitizers 52953866816, scene interchange 52953866671). [Regression](../tests/black_mesh_page_reader_tests.cpp).

A9-DEEP-009: valid explicit refinement batches stage all logical intents before asynchronous admission, and failed reader allocations roll back phantom queue state. Exact old reader leaks an allocation exception in the controlled fixture; corrected CPU, cooperative, sanitizer and verified software WARP checks pass. [Evidence and limits](BLACK_ENGINE_CORE_PREFETCH_TRANSACTION_2026-12-31.md); original d6d0f21 passed 8/9 hosted workflows, with WASM exception catching corrected and locally verified through actual reader and all three browser previews. Corrective a166b67 passed all five triggered hosted workflows, including both Emscripten SDK reader regressions and all seven browser jobs; the original eight green workflows remain valid for unchanged runtime/test source.

A9-DEEP-008: byte saturation no longer blocks eligible smaller wanted pages for the first scheduler pass; the global slot bound and deferred-page priority remain. Exact old scheduler fails the ordinary mixed-charge regression; corrected native/cooperative paths pass, including final pinned fallback. [Evidence](BLACK_ENGINE_CORE_STREAMING_BYTE_BACKFILL_2026-12-31.md); exact 9e2bc79 hosted qualification 8/8 passed.

A8-CPU-SCENE-01: borrowed synchronous traversal eliminates owner/transform copies for read-only outliner and GI paths, retaining the owning snapshot API. Seven alternating CPU pairs, 4096-entity traversal median 59.1014 to 8.10836 ms, exact fields and checksums. [Evidence and limits](BLACK_ENGINE_CORE_SCENE_VISITOR_2026-12-31.md); exact 303dcae hosted qualification 9/9 passed.

A8-CPU-LRU-01: indexed unpinned LRU heap and dense pending list replace repeated CPU residency policy scans, preserving exact ordering and budget semantics. 5,000 mixed model operations and seven exact A/B pairs; isolated 8192-page trim 53.5721 to 0.276639 ms. [Evidence and memory tradeoff](BLACK_ENGINE_CORE_PAGE_RESIDENCY_INDEX_2026-12-31.md); exact 318854c hosted qualification 9/9 passed.

A8-CORE-LAYOUT-01: refinement-map construction now stores each node's sorted child pages once and directly builds the exact CSR. Seven alternating CPU pairs across three page targets, 18.6–26.8% lower isolated build time and 8,400 exact map checks. [Evidence](BLACK_ENGINE_CORE_REFINEMENT_PREFETCH_2026-12-31.md); exact 33e32aa hosted qualification 9/9 passed.

A4-F-09: the eager and streaming loaders already require at least one validated frame; the sample APIs now also explicitly reject empty sample vectors. Current reachable crash not reproduced. Lifecycle regression passed Windows and fresh GCC; [defensive audit evidence](BLACK_ENGINE_CORE_GEOMETRY_SAMPLE_BOUNDS_2026-12-31.md); exact 438a162 hosted qualification 8/8 passed. Reconciled as historical because no previously reachable defect was established; the new explicit guard remains.

A9-DEEP-014: adaptive exact frame-graph name indexes avoid quadratic large declaration scans, retain small-graph linear checks and stable handles, and preserve independent copy/move/clear behavior. Seven alternating CPU pairs: 4,096 names per namespace, 163.681 to 5.91329 ms median. [Registration evidence](BLACK_ENGINE_CORE_FRAMEGRAPH_NAMES_2026-12-31.md); exact 2cd370b hosted qualification 8/8 passed.

A6-F-37: static instances of the exact same glTF source primitive now share immutable decoded material assets while preserving per-instance transforms, validation and logical resource budgets. Seven alternating CPU pairs: 811.796 to 13.3737 ms median and 352,387,840 compared bytes exact. [Import evidence](BLACK_ENGINE_CORE_GLTF_INSTANCE_CACHE_2026-12-31.md); exact d2de0a5 hosted qualification 8/8 passed.

A5-F-36: validated reference raster rows and clamped texture indices eliminate redundant per-pixel bounds checks, with triangle and public sampler validation preserved. Exact byte-matched A/B across 21 images and 512 seeded triangle parity checks. [Raster evidence](BLACK_ENGINE_CORE_REFERENCE_RASTER_2026-12-31.md); original 5be3649 passed seven of eight workflows (standalone GCC test build failed), then corrective 469f6ed passed all six triggered workflows, including standalone physics. The runtime raster and sampler did not change in the test correction.

A5-F-41: the 2D scene allocator now uses a minimum-index heap; existing ID reuse, generation retirement and child detachment semantics are preserved. Exact 2e2f32a passed all eight hosted workflows after the Linux Clang retry; attempt 1 was cancelled during dependency installation, while GCC passed. [Allocator evidence](BLACK_ENGINE_CORE_SCENE2D_RECYCLE_2026-12-30.md).

Scoped core promotion: BE-006, A5-F-32 and A5-F-33. 30 December 2026: scoped hosted qualification: 437d219 Windows 89/89 (math, LOD transition and recursive, skin smoke all passed); later 80ed817 GCC/Clang 75/75 and 30/30 on unchanged relevant source. Original Linux cancellation is retained (7/8 workflows), not converted to a pass. These three scoped fixes have qualifying evidence.

APP-OUTLINE-20261229-01: 30 December 2026: CPU irregular outline regression reproduced 100 interior fragments; after repair zero, with 676 rejected depth samples unchanged. Native supported editor mode (GPU culling disabled) full probes passed D3D12 WARP, D3D12 and Vulkan with 2612 silhouette pixels, 9211 rejected samples, zero interior fragments and exact restoration of 3720804 framebuffer bytes. The original user rock/camera was not independently replayed. Published at 8874d8a; all 6/6 triggered hosted workflows passed on 30 December 2026 (Windows, Linux GCC/Clang, sanitizer, interchange, integrity and Pages). Original rock/camera remains unreplayed; controlled irregular-mesh acceptance is verified.

## APP (17)

| ID | Severity | Status | Kind | Public summary |
| --- | --- | --- | --- | --- |
| A7-CPU-03 | high | fixed | enhancement | Per-Frame SetWindowTextW DWM/UIA IPC Storm & Unconditional Sleep(1) FPS Cap in Preview Loops |
| A8-EDIT-SAVE-01 | high | open | enhancement | Project and asset authoring still needs production qualification |
| A8-PLAT-LINUX-01 | high | open | enhancement | Production native Linux GPU renderer is not implemented |
| A7-ARCH-05 | medium | open | enhancement | Native Desktop App, Input, Crash Handler & Scene Editor Are Hardwired to Win32 Despite Having a Portable Vulkan RHI |
| A7-CPU-05 | medium | fixed | bug | CLI Argument Parsing Uses Raw std::stoull / std::stoul: Negative Wraparound, Trailing Garbage & Exceptions |
| A7-CPU-06 | medium | fixed | enhancement | Missing Win32 PerMonitorV2 HiDPI Manifest & Common Controls v6 Manifest Causes Blurry Swapchain & Editor UI |
| A8-EDIT-A11Y-01 | medium | open | review | Accessibility evidence covers the minimal Windows editor, not the whole product |
| A8-EDIT-HIER-01 | medium | fixed | enhancement | Nested scene editing needs broader authoring qualification |
| A8-PLAT-LINUX-02 | medium | open | review | Linux presentation probes cover one pixel and narrow headless compositors |
| A8-PLAT-MOBILE-01 | medium | open | enhancement | macOS, Android, and iOS native renderers are not implemented or qualified |
| APP-OUTLINE-20261229-01 | medium | fixed | bug | Selection outline leaks across the surface of an irregular rock |
| A7-CPU-08 | low | open | bug | Executable path discovery, text diagnostics and application structure |
| A8-INPUT-PAD-01 | low | open | review | Physical controller behavior remains unqualified |
| A9-DEEP-022 | low | fixed | bug | Project Horizon manifest header floats are not validated finite or in range |
| A9-DEEP-023 | low | fixed | bug | Terrain bounds numeric conversion validation |
| A9-DEEP-026 | low | fixed | enhancement | Process diagnostics enumerates PDH instances on every query |
| A9-DEEP-028 | low | fixed | enhancement | Crash diagnostics are limited to MAX_PATH and fixed drives |

## CORE (81)

| ID | Severity | Status | Kind | Public summary |
| --- | --- | --- | --- | --- |
| A7-CPU-01 | critical | fixed | bug | GiGeometryWorkerV1 move/lifetime contract may invalidate pending async work |
| A3-ARENA-01 | high | fixed | bug | FrameArena default move leaves the source in an inconsistent state |
| A3-GLTF-01 | high | open | enhancement | glTF parser scalability and numeric index validation |
| A3-MATH-01 | high | fixed | bug | Camera math validation for invalid numeric values |
| A3-SCENE-02 | high | fixed | bug | Scene structural transaction exception safety |
| A3-THREAD-01 | high | open | bug | Almost no synchronization — Renderer/Scene/RHI assume single thread with no enforcement |
| A5-F-26 | high | fixed | enhancement | 2D rigid world: the default contact gather is O(n²) and the fast path is opt-in |
| A5-F-27 | high | fixed | enhancement | 2D rigid world: create() fails silently, and the default capacity of 48 truncates scenes |
| A7-CPU-02 | high | open | enhancement | Uncoordinated OS Thread Spawning (std::async & Ephemeral std::jthread Pools) Across 5 Engine Subsystems |
| A8-ASSET-ABC-01 | high | open | enhancement | Alembic changing topology and schema/time coverage remain production gates |
| A8-ASSET-PACK-01 | high | open | review | General source-free cook/package qualification remains separate from bounded samples |
| A8-ASSET-USD-01 | high | open | enhancement | OpenUSD composition and dependency-resolution acceptance remains open |
| A8-ASSET-USD-02 | high | open | enhancement | OpenUSD animated topology and independent sample-clock semantics are not closed |
| A8-CPU-WASMIO-01 | high | open | enhancement | Cooperative WASM page reads decode synchronously under the owner mutex |
| A8-SEC-BLEND-01 | high | open | review | Blender import worker isolation is not yet qualified |
| BE-010 | high | open | review | BSX mapped asset validation and alignment robustness |
| BE-011 | high | open | bug | glTF parser recursive input robustness |
| BE-012 | high | open | review | Parser worker isolation is not yet qualified |
| BE-037 | high | open | review | Integer conversion validation in core paths |
| A3-ATOMIC-01 | medium | open | review | Atomic file and temporary-directory integrity |
| A3-ERR-01 | medium | open | bug | Stringly-typed errors everywhere (127 sites) + mutable LastError data race |
| A3-JPEG-01 | medium | open | bug | JPEG decode ignores EXIF orientation and uses undocumented MAXMEMORY units |
| A3-OBJ-01 | medium | open | review | OBJ bounded file read consistency |
| A3-PHYS-01 | medium | historical | bug | Physics2D tick failure may publish partial state despite 'no partial step' contract |
| A3-PNG-01 | medium | open | enhancement | PNG decoder performance and validation ordering |
| A3-STEP-01 | medium | fixed | bug | FixedStep2D throws exceptions — inconsistent with the engine's noexcept policy |
| A4-F-08 | medium | fixed | bug | Bone keys are removed by exact double equality |
| A5-F-29 | medium | fixed | bug | OBJ importer rejects valid files whose faces differ in normal or UV presence |
| A5-F-31 | medium | open | enhancement | OBJ importer runs at about 12 MB/s |
| A5-F-32 | medium | fixed | enhancement | CPU skinning recomputes palette cofactors for every vertex |
| A5-F-33 | medium | fixed | enhancement | LOD transition copies both meshes four times per call |
| A5-F-34 | medium | fixed | bug | 2D scene collection throws when the draw budget is hit, dropping the whole frame |
| A5-F-35 | medium | fixed | enhancement | 2D scene recomputes every sprite's world transform each frame |
| A5-F-36 | medium | fixed | enhancement | The 2D reference rasterizer validates and bounds-checks every pixel |
| A6-F-37 | medium | fixed | enhancement | glTF static scene import re-decodes shared textures per node instance |
| A6-F-38 | medium | open | enhancement | QEM simplification rebuilds RB-trees per collapse batch; FBX dedup uses std::map |
| A6-F-41 | medium | open | enhancement | Cooked .bchar assets duplicate raw RGBA8 textures, store dense morphs, and bloat sampled clips |
| A7-CPU-04 | medium | open | bug | Unchecked Zero-Norm Quaternion Division (0/0 -> NaN) & Triplicated Quaternion/SLERP Math Implementations |
| A8-ASSET-ABC-02 | medium | open | review | Large out-of-core Alembic cache and repeated-seek behavior is unqualified |
| A8-ASSET-BLEND-02 | medium | open | enhancement | Blender modifiers, node graphs, and mixed animation need explicit fidelity boundaries |
| A8-ASSET-CONF-01 | medium | open | enhancement | Native GLTF/FBX/OBJ milestone is a supported profile, not format conformance |
| A8-CORE-ANIM-03 | medium | open | enhancement | Animation runtime omits rotational root motion, markers, retargeting, and IK |
| A8-CPU-ANIM-01 | medium | open | enhancement | Animation ticks resample poses and allocate repeatedly, especially during fades and wraps |
| A8-CPU-FALLBACK-01 | medium | fixed | enhancement | Pinned fallback validation allocates a source-triangle-sized seen array |
| A8-CPU-LRU-01 | medium | fixed | enhancement | Page residency eviction and pending enumeration use repeated linear scans |
| A9-DEEP-010 | medium | fixed | bug | QueuePrefetch overwrites demand serials for neighboring pages |
| A9-DEEP-030 | medium | open | enhancement | Environment inventory lists 123 variables, most without a typed contract |
| A9-DEEP-035 | medium | open | review | Worker runtime path policy review |
| BE-006 | medium | fixed | bug | PerspectiveFovRH silently returns zero matrix on invalid input |
| BE-009 | medium | open | review | CORE robustness and security review (BE-009) |
| BE-038 | medium | open | bug | Float precision: 1e-5 epsilons, half-float loss, no NaN guard in core math |
| BE-069 | medium | open | enhancement | Physics 2D experimental — box collision only, no production solver |
| CORE-01 | medium | fixed | bug | Swapping a mesh can go unnoticed, so the old one stays on screen |
| CORE-02 | medium | fixed | bug | Some valid PNG files are rejected as corrupt |
| CORE-04 | medium | historical | bug | RGBE flat pixel (1,1,1,128) is rejected — format claim disputed |
| A10-ASSET-GLTF-01 | low | fixed | bug | glTF JSON parser accepts raw invalid UTF-8 inside strings |
| A4-F-09 | low | historical | bug | Geometry cache calls samples.front()/back() before checking emptiness |
| A4-F-21 | low | open | enhancement | using namespace rhi leaks out of public headers |
| A4-F-22 | low | fixed | bug | PNG structural errors are reported as checksum mismatches |
| A4-F-23 | low | open | enhancement | Shadowed names and mixed-precedence conditions in numeric code |
| A5-F-38 | low | fixed | enhancement | RenderQueue2D::prepare copies and stable-sorts the whole draw list every call |
| A5-F-41 | low | fixed | enhancement | 2D scene create() scans every slot and never reuses freed slots from a list |
| A8-ASSET-DIAG-01 | low | open | bug | Top-level asset import catches discard the underlying exception diagnostic |
| A8-CORE-ANIM-02 | low | open | enhancement | Animation transitions cannot be interrupted except by repeating the current target |
| A8-CORE-LAYOUT-01 | low | fixed | enhancement | Refinement prefetch construction repeatedly builds and sorts child-page lists |
| A8-CORE-ROOT-01 | low | open | bug | Root-motion integration is explicitly sensitive to small simulation ticks during fades |
| A8-CPU-SCENE-01 | low | fixed | enhancement | Scene::Enumerate copies every live mesh owner and transform |
| A9-DEEP-007 | low | open | enhancement | MappedBsxAsset::Open eagerly validates all vertex/index/attribute content |
| A9-DEEP-008 | low | fixed | enhancement | Streaming ScheduleWanted breaks on the first saturated page |
| A9-DEEP-009 | low | fixed | bug | Virtual-geometry PrefetchPages partially queues before returning failure |
| A9-DEEP-014 | low | fixed | enhancement | FrameGraph duplicate-name checks are linear scans |
| A9-DEEP-031 | low | open | bug | FBX and OBJ texture budgets exceed the per-image material limit |
| A9-DEEP-032 | low | open | enhancement | FBX and OBJ dependency path policies are inconsistent |
| A9-DEEP-033 | low | open | review | Black-Lab worker environment isolation review |
| A9-DEEP-034 | low | open | review | USD bridge environment isolation review |
| A9-DEEP-042 | low | historical | enhancement | 2D physics World::create clears contacts on mutation |
| A9-DEEP-043 | low | historical | bug | 2D physics grounded-stack support marks every static body held |
| BE-068 | low | open | enhancement | Scene Identity copy semantics silently renew — surprising |
| CI-CPU-01 | low | fixed | review | Scene light packing fails strict GCC compilation |
| CI-CPU-02 | low | fixed | review | BVG boundary/transport CPU contract fails strict GCC compilation |
| CORE-03 | low | fixed | bug | OBJ files with line continuations fail to import |

## DOC (14)

| ID | Severity | Status | Kind | Public summary |
| --- | --- | --- | --- | --- |
| A7-DOCS-01 | high | fixed | bug | 325 Relative .md Links Inside wiki/*.md Break on GitHub Wiki Web Routing |
| A7-DOCS-02 | medium | open | bug | 60 Orphaned Markdown Documents (Zero Inbound Links Anywhere), Including the Entire 22-File docs/2d/ Subtree |
| A7-DOCS-04 | medium | open | bug | 32 Dead Backticked Source & Generated Header Paths Across Architecture & Handoff Docs |
| A8-DOC-BACKLOG-01 | medium | fixed | enhancement | Navigation calls a self-described historical subsystem backlog the active backend backlog |
| A8-DOC-EVIDENCE-01 | medium | open | review | Current BVG evidence depends on maintainer-local raw artifacts |
| A8-DOC-FAILURES-01 | medium | open | enhancement | Known-failures document mixes active, partial, superseded, and fixed chronology |
| A8-DOC-LINT-01 | medium | open | review | Markdown checker ignores link fragments and external URLs |
| A8-DOC-RHI-01 | medium | open | enhancement | RHI contract mixes runtime negotiation with an older fixed-tier design stance |
| A7-DOCS-05 | low | open | bug | README dated repository metrics need a reproducible refresh policy |
| A7-DOCS-06 | low | open | enhancement | Flat docs/ Directory Sprawl (500+ Chronological Repair/Batch Logs Mixed With Core Architecture Contracts) & 8 Unlabeled Code Fences |
| A8-DOC-LINT-02 | low | open | review | Document style rules for headings and alt text are not enforced by the checker |
| A8-DOC-RELEASE-01 | low | open | enhancement | RHI baked-sky note still says D3D12 startup is unverified |
| A8-DOC-REPRO-01 | low | open | enhancement | Documentation contains many historical measurements without a single current machine-readable capability matrix |
| A8-DOC-STATUS-01 | low | open | enhancement | Live status/handoff checkpoints still pin an older source revision |

## GPU (78)

| ID | Severity | Status | Kind | Public summary |
| --- | --- | --- | --- | --- |
| A7-GPU-02 | critical | fixed | bug | Black-Mesh hierarchy shader capacity and bounds verification |
| BE-001 | critical | partial | bug | Intermittent D3D12 teardown access violation (0xC0000005) after passing GPU assertions |
| A6-F-28 | high | fixed | enhancement | 400 material PSOs and root signatures are eagerly compiled during startup |
| A7-ARCH-02 | high | open | enhancement | Combinatorial Shader Permutation File Duplication Instead of Specialization Constants or #define Variants |
| A7-GPU-03 | high | open | bug | BVG compact scatter shader bounds verification |
| A7-GPU-04 | high | open | bug | Parallel prefix shader bounds and overflow verification |
| A7-GPU-05 | high | open | enhancement | GPU synchronization and hierarchy bounds reliability |
| A7-GPU-06 | high | open | bug | D3D12 BeginRenderPass Missing Non-Undefined Depth Transitions & Premature Irreversible Swapchain Barrier |
| A7-GPU-07 | high | open | enhancement | D3D12 WaitForValue Polls with Sleep(1) (15.6 ms OS Timer Stall) & Hot-Path GetEnvironmentVariableA |
| A8-BVG-LFX-010 | high | open | bug | Expanded Visual Guardian check LFX-010 fails |
| A8-BVG-LFX-011 | high | open | bug | Expanded Visual Guardian check LFX-011 has the largest recorded residual |
| A8-CPU-DEFORM-01 | high | open | enhancement | Page skin deformation synchronously waits for the GPU on every call |
| A8-GPU-LOSS-01 | high | open | review | GPU robustness and security review (A8-GPU-LOSS-01) |
| A9-DEEP-003 | high | open | bug | Renderer::Resize destroys resources before the device resize and is not transactional |
| BE-013 | high | fixed | bug | NVIDIA D3D12 HZB device removal on padded-row widths |
| BE-019 | high | open | enhancement | renderer.cpp is 13,066 lines — god file, unmaintainable |
| BE-021 | high | fixed | bug | Translucent/blended surfaces have no sky-coverage policy |
| BE-022 | high | open | enhancement | Weather visuals rejected — flat cut-out clouds, no scene-wide fog/GI |
| BE-023 | high | open | enhancement | No true scene GI or reflections — probes and approximations only |
| BE-043 | high | open | bug | BVG V58 only 60/68 gates pass — 7 lighting masks + PERF-002 open |
| BE-047 | high | open | bug | Black lower-hemisphere issue — terrain workaround removed, no fix |
| A3-LIMIT-01 | medium | fixed | bug | Hardcoded limits (65536 lights, 4096 partitions, 16384 extent) with no telemetry |
| A3-PERF-01 | medium | fixed | enhancement | Per-frame allocations and memcmp in hot paths (PackLocalLights, matrix equality) |
| A3-RHI-02 | medium | fixed | bug | Typed RHI handles are implicitly convertible from base Handle — type safety defeated |
| A6-F-30 | medium | fixed | enhancement | Material descriptor snapshot reuse is off by default; D3D12 binds up to 12 root tables per draw |
| A6-F-31 | medium | fixed | enhancement | Texture upload builds double-precision mips on 1 CPU thread and submits per image |
| A6-F-32 | medium | open | enhancement | Classic/Horizon PBR draws are unculled, unsorted, uninstanced, and split across 5 buffers |
| A6-F-33 | medium | fixed | bug | Vulkan staging overflow creates per-copy VkDeviceMemory; D3D12 storage skips arena slabs |
| A6-F-36 | medium | fixed | enhancement | 8-influence skinned meshes are blocked from Black-Mesh clustering, QEM LOD, and .bmesh |
| A6-F-40 | medium | fixed | enhancement | Vulkan leaks sampler budget across PSOs, linear-scans liveObjects_, and creates VkFences in Signal() |
| A7-GPU-10 | medium | open | enhancement | GPU prefix shader efficiency and capacity validation |
| A7-GPU-11 | medium | open | enhancement | Multi-Dispatch Uncached HZB Mip Generation & High-Aspect-Ratio Occlusion Culling Degradation |
| A7-GPU-12 | medium | open | bug | Legacy D3DCompile (DXBC SM 5.0) Ceiling & D3D12 PSO Disk Cache GetEnvironmentVariableW Long-Path Bug |
| A7-GPU-13 | medium | open | bug | Vulkan Teardown Destroys Resources When vkDeviceWaitIdle Fails & Both Backends Silently Map Invalid index: Hint to GPU 0 |
| A8-CPU-DEFORM-02 | medium | fixed | enhancement | Page deformation recreates transient GPU buffers for every invocation |
| A8-GPU-ALPHA-01 | medium | open | enhancement | Particle composition is explicitly unsupported by the opaque-coverage mesh policy |
| A8-GPU-GRAPH-01 | medium | open | review | Frame-graph production diagnostics still lack the proposed graph dump and alias-off comparison |
| A8-GPU-HZB-01 | medium | open | bug | HZB padded-depth remedy retains a pyramid-sized stability reserve |
| A8-GPU-PSO-01 | medium | open | enhancement | Lazy material pipelines move cost to first use without a complete stall observability gate |
| A8-GPU-RESERVE-02 | medium | open | review | Vulkan staging overflow tests do not force real hardware ring-wrap timing |
| A8-GPU-TIMELINE-01 | medium | open | review | Vulkan timeline fallback on a feature-unavailable adapter is not physically qualified |
| A8-GPU-TRANS-01 | medium | open | enhancement | Transparency remains center-sorted, without OIT or multilayer refraction |
| A8-GPU-UPLOAD-01 | medium | open | enhancement | Material upload batching stops at one material, not the whole scene |
| A9-DEEP-004 | medium | open | bug | D3D12 ResizeSwapChain publishes new dimensions before swap-chain targets are rebuilt |
| A9-DEEP-005 | medium | open | bug | Vulkan ResizeSwapChain publishes new dimensions before swap-chain objects are recreated |
| A9-DEEP-011 | medium | fixed | bug | SkinGpuDeformerV1 permanently disables itself after one ordered-update failure |
| A9-DEEP-016 | medium | open | bug | SlotTable::Add can throw instead of returning a null handle |
| A9-DEEP-017 | medium | open | bug | Deferred resource retirement exception safety |
| A9-DEEP-019 | medium | open | bug | OpenGL CreateBuffer does not validate GL buffer creation |
| A9-DEEP-027 | medium | open | bug | VRAM watcher queries the first hardware adapter, not the renderer adapter |
| BE-024 | medium | open | enhancement | Performance not established at 3200×1859 — idle labels are not FPS |
| BE-027 | medium | open | review | Intel Vulkan iGPU driver failure — test disabled, unverified |
| BE-028 | medium | fixed | review | Legacy backends (D3D9/D3D11/OpenGL/WebGL) have reduced feature parity |
| BE-036 | medium | fixed | bug | Silent catch(...) in GI code swallows errors without logging |
| BE-039 | medium | fixed | enhancement | FrameGraph strict execution order — one missing pass fails entire frame |
| BE-042 | medium | open | bug | Residual outpost shadow artifacts — v0.14 fix incomplete |
| BE-044 | medium | open | bug | Cold Vulkan HDR strict equality blocker (PR005-T) |
| BE-045 | medium | fixed | bug | Transparency policy undefined — no sorting, no depth prepass spec |
| BE-046 | medium | open | enhancement | Incomplete native PBR streamed LOD — S38 is full-source, not streamed |
| BE-058 | medium | fixed | bug | Cross-API vertical flip fragility — Vulkan clip-Y adaptation |
| BE-062 | medium | open | enhancement | Material/deformation limits: displacement, temporal, non-manifold corpora missing |
| BE-067 | medium | open | enhancement | Renderer god-class: 648-line header, 100+ public methods, no facade |
| GPU-08 | medium | fixed | bug | Direct3D 9 doesn't recover after the screen locks |
| A4-F-20 | low | fixed | enhancement | Handle tables are re-implemented in every RHI backend |
| A6-F-42 | low | fixed | enhancement | Black-Mesh page cache submits 8 buffers per page; PageReader reopens the file on 1 thread |
| A7-GPU-14 | low | open | enhancement | D3D12 quarantine recovery and memory cost need qualification |
| A8-GPU-DEFORM-03 | low | fixed | enhancement | A full tangent output buffer is allocated even when tangents are absent |
| A8-GPU-HEAP-01 | low | open | enhancement | D3D12 placed-buffer heap pooling does not reuse holes in live heaps |
| A9-DEEP-012 | low | historical | bug | SkinGpuDeformerV1 State holds a raw IDevice reference without a lifetime guard |
| A9-DEEP-013 | low | open | bug | Material mip worker exception safety |
| A9-DEEP-015 | low | open | bug | FrameGraph canSkipBody assumes read-only optional passes have no side effects |
| A9-DEEP-018 | low | open | enhancement | Zero-extent ResizeSwapChain semantics differ by backend |
| A9-DEEP-020 | low | open | bug | OpenGL CreateBuffer silently picks one target for combined Vertex+Index usage |
| A9-DEEP-041 | low | open | review | Culling hierarchy bounds validation |
| A9-DEEP-046 | low | open | enhancement | OpenGL vsync control is not implemented |
| A9-DEEP-048 | low | open | bug | D3D11 UpdateBuffer uses WRITE_NO_OVERWRITE for partial updates without completion proof |
| BE-059 | low | open | bug | Below-ground atmosphere uses sea-level approximation |
| BE-060 | low | open | enhancement | Stylized/sparse foliage and mountains — visual quality gap |

## REPO (21)

| ID | Severity | Status | Kind | Public summary |
| --- | --- | --- | --- | --- |
| A7-REPO-01 | critical | open | bug | Third-party research PDF and slide redistribution rights need documented review |
| A7-REPO-02 | high | fixed | bug | Root .cmd Launchers Hardcode BLACK_ENGINE_GPU=nvidia, Leak Parent Build Paths, Block on pause & Swallow Exit Codes |
| A7-REPO-03 | high | open | enhancement | Review remaining tracked shader and vendor payloads against storage policy |
| A7-ARCH-03 | medium | open | enhancement | Monolithic 1,403-Line CMakeLists.txt (532 Targets/Tests) Lacks Precompiled Headers, CMakePresets.json & CONFIGURE_DEPENDS |
| A7-ARCH-04 | medium | open | enhancement | 429 Flat Python Scripts in tools/ (Versioned v8..v11, v54, v57 One-Offs) Without a Package or Linter Gate |
| A7-REPO-04 | medium | open | bug | Open Pillow Advisory (GHSA-rr9w-vmjp-9cg9), Unhashed tools/requirements.txt & Missing pip Ecosystem in Dependabot |
| A7-REPO-05 | medium | open | bug | 67 Tracked First-Party Files Violate .editorconfig charset = utf-8 With UTF-8 BOM (Breaking json.loads on .jsonl) |
| A7-REPO-06 | medium | open | enhancement | GitHub Actions browser-wasm.yml Installs Full Emscripten SDK Uncached 7 Separate Times on Every Push |
| A8-REL-SIGN-01 | medium | open | review | World archive signing and attestation coverage |
| A10-REPO-PYENC-01 | low | open | bug | Hundreds of Python text-I/O calls depend on the host locale |
| A7-REPO-07 | low | open | enhancement | Minimal .gitignore Leaks Agent/Editor Paths & Lacks Standard C++/CMake/Crash-Dump Ignore Rules |
| A8-CI-SCOPE-01 | low | open | enhancement | Broad workflow triggers multiply expensive jobs on rapid engine pushes |
| A8-REL-ATTEST-02 | low | open | review | Short artifact retention limits independent replay of historical evidence |
| A8-REPO-ACTIONS-01 | low | open | review | Three dependency PRs show action update backlog |
| A8-REPO-ISSUE-01 | low | open | review | Bug form makes environment, backend, and evidence optional |
| A8-REPO-PR-01 | low | open | review | Pull request template has no explicit evidence and scope checklist |
| A8-REPO-SIGN-01 | low | open | review | Commit signing policy review |
| A9-DEEP-036 | low | open | bug | Repository storage checker assumes UTF-8 filenames |
| A9-DEEP-037 | low | open | enhancement | Horizon packager hardcodes the v63 scene profile |
| A9-DEEP-038 | low | open | review | Horizon packager GLB validation is shallow |
| A9-DEEP-039 | low | open | review | Horizon packager file identity validation |

## TEST (10)

| ID | Severity | Status | Kind | Public summary |
| --- | --- | --- | --- | --- |
| A10-CI-TARGETS-01 | high | open | review | Twenty-eight native-gated executables are absent from every hosted workflow |
| A8-CI-WINGPU-01 | high | open | review | Hosted Windows workflow is CPU smoke, not a physical-GPU regression lane |
| A8-REL-GPU-01 | high | open | review | Published Project Horizon executable was not freshly run on a GPU |
| A10-TEST-BENCH-01 | medium | open | bug | Benchmark environment controls silently coerce invalid numbers |
| A10-TEST-WARN-01 | medium | open | review | Windows builds lack a warnings-as-errors policy for native targets |
| A8-TEST-CONCUR-01 | medium | open | review | Concurrency qualification is narrow relative to renderer and scene ownership |
| A8-TEST-COV-01 | medium | open | review | Coverage reporting is per executable and does not establish whole-engine coverage |
| A8-TEST-FUZZ-01 | medium | open | review | Negative parser tests are fixed regressions, not a fuzzing harness |
| A8-TEST-SAN-01 | medium | open | review | ASan/UBSan workflow omits the animation runtime target |
| A8-TEST-WEBGPU-01 | medium | open | review | Hosted WebGPU graphics steps are skipped when adapters are unavailable |

## WEB (7)

| ID | Severity | Status | Kind | Public summary |
| --- | --- | --- | --- | --- |
| A7-GPU-01 | critical | fixed | bug | WebGPU Signal and submit completion ordinals diverge |
| A7-GPU-08 | high | fixed | enhancement | Synchronous glFinish() Pipeline Drains on Every Delete & Frame Submit in WebGL2 / WebGL1 / OpenGL |
| A8-WEB-PARITY-01 | high | open | enhancement | Browser samples do not provide native Black-Mesh/Horizon/PBR parity |
| A7-GPU-09 | medium | fixed | bug | WebGPU Missing Live-Resource Teardown, Hardcoded rgba8unorm Format, Full-Frame Copy & Single-Shader Lock |
| A9-DEEP-021 | low | fixed | bug | Web runtime dimension validation |
| A9-DEEP-045 | low | fixed | bug | WASM BE_Frame does not reject negative dt explicitly |
| A9-DEEP-047 | low | fixed | review | WebGPU shader creation accepts the module before WGSL validation |


## Existing GitHub issue conversations

These public discussions may overlap registered records; do not count them as extra cubes. The [final December 30 GPU qualification](GPU_SHADOW_QUALIFICATION_2026-12-30.md) is published at 02bc48e and fully green. GitHub #7 closed as a scoped verified repair and #8 closed as a bounded investigation; no audit ID has been promoted solely because these conversations closed. The historical candidate is preserved in the [earlier handoff](GPU_QUALIFICATION_HANDOFF_2026-12-30.md).

- [Directional shadow bias and clipmap edge artifacts (closed: verified repair)](https://github.com/kiacoder/black-engine/issues/7)
- [Terrain/vegetation rendering differences in Black-Mesh LOD paths (closed: scoped investigation)](https://github.com/kiacoder/black-engine/issues/8)
- [Upstream Pillow patch availability and dependency pins](https://github.com/kiacoder/black-engine/issues/9)
- [Selection outline fragments across irregular rock surfaces (closed: verified repair)](https://github.com/kiacoder/black-engine/issues/10)
- [Black Echo audio primitive and lifecycle evaluation](https://github.com/kiacoder/black-engine/issues/15)
- [Editor lifetime-bound command provenance evaluation (closed: verified implementation)](https://github.com/kiacoder/black-engine/issues/16)
- [Renderer-owned SDR display adjustment (cross-project proposal #17)](https://github.com/kiacoder/black-engine/issues/17) · [implementation and qualification](BLACK_ENGINE_DISPLAY_ADJUSTMENT_2026-12-30.md)
