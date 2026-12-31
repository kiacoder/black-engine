# Black-Mesh: from source geometry to an LOD frontier

This article connects Kiacoder's dated design records to public implementation and bounded evidence. Begin with [the consolidated findings](../research/BLACK_MESH_FINDINGS.md) and [the continuous LOD engineering record](../research/20-black-mesh-continuous-lod.md). A reusable algorithm, integrated renderer path and streaming product are separate milestones.

| Stage | Public trail | Invariant to check |
|---|---|---|
| Build bounded source clusters | [Cluster builder](../engine/black_mesh_clusters.cpp), [Spike A](../research/black-mesh-spike-a-cluster-builder.md) | Input faces must not be dropped or duplicated by packaging. |
| Form a multiresolution hierarchy | [LOD hierarchy](../engine/black_mesh_lod_hierarchy.cpp), [engineering record](../research/20-black-mesh-continuous-lod.md) | Source ancestry remains accounted for at each level; conservative error cannot decrease along a coarsening path. |
| Select a frontier | [CPU selection](../engine/black_mesh_lod_selection.cpp) | Selected regions cover the visible source hierarchy without ancestor/descendant double selection. |
| Resolve mixed-level seams | [Transitions](../engine/black_mesh_lod_transition.cpp) | Coarse and fine shared boundaries agree; a failed stitch must not publish half a frontier. |
| Reject invisible work | [Culling](../engine/black_mesh_culling.cpp), [GPU-driven culling spike](../research/black-mesh-spike-d-gpu-driven-culling.md) | Compare against a conservative oracle; reject only what is safe to remove. |

## CPU culling result contract (2026-12-31)

Zero-vertex leaves are rejected with a typed failure rather than a success with stale visibility output. [Regression](../tests/black_mesh_culling_tests.cpp) covers flat, hierarchical and single-root paths. Windows hierarchy/culling, strict GCC and ASan/UBSan passed locally; exact 0e4f830 passed all eight hosted workflows. This reference culler assumes immutable builder-validated input, and the broader GPU hierarchy capacity review remains open. [Current status](../docs/CURRENT_STATUS.md) and [Bug Towers](../docs/PUBLIC_ISSUES.md).

## GPU skin diagnostic ownership audit (2026-12-31)

A9-DEEP-012 is a documented borrowed-device contract rather than a reproduced lifetime defect in the current engine. All production uses of SkinGpuDeformerV1 were audited: the diagnostic helper places the context on the stack while its caller owns the device; the preview ComputeDevice constructs it only after creating its owned device and explicitly destroys it before resetting the device/window. The native test follows reverse local lifetime order. The type is neither copyable nor movable. New regression creates and destroys an unused context, three resource-owning contexts and their corresponding one-shot contexts on the same live device, then exercises the existing reusable GPU/CPU oracle and rejected-upload tests. Explicit verified software WARP, RTX 4060 D3D12 and Vulkan independently passed (3/3); sampled physical GPU 48.02-49.48 C, not peak. Max absolute error 1.19209e-7 on WARP and 2.38419e-7 on both native APIs for the full test. This reconciles the existing supported-use audit candidate as historical/disputed, not a new runtime repair, an arbitrary lifetime guard, or a leak proof. The owner-lifetime requirement still applies to external callers; hosted qualification pending. [Regression](../tests/skin_gpu_tests.cpp).

## Page-reader completion under memory pressure (2026-12-31)

A follow-up to the admission transaction repair (A9-DEEP-009) addresses failures after a page request has already been accepted. In a controlled valid-page test, sustained background allocation failure caused the original native reader to terminate (Windows CTest exit 8). Each accepted request now reserves its completion node before publication, and the native worker transfers the same node between queues without further queue allocation. Decoding writes directly into that node; diagnostic string allocation failure cannot prevent a typed failed completion. A failed or cancelled result releases its existing reservation, and the cooperative reader still processes at most one page per owner poll. This trades bounded per-pending-request metadata for failure-safe completion; the payload byte budget and current synchronous browser decode contract remain. The regression admitted 130 valid requests, received 130 ordered failed results under allocation pressure, then successfully retried. Windows Release page reader and explicitly verified software WARP asset consumer 2/2, GCC 15.2 Release and ASan/UBSan 1/1 each, and actual Emscripten/Node cooperative reader passed locally. The global allocation-failure fixture remains excluded from TSan; ordinary concurrency coverage is retained, and the GCC 15.2 instrumented TSan page-reader test passed (1/1; sanitizer symbols and clean diagnostic log verified). Hosted qualification: 4239d1958ac80845619be29136d23baf275b708e passed all eight triggered workflows (Windows 52919927836, interchange 52919927884, physics 52919927893, parser sanitizers 52919928099, browser 52919927913, Linux 52919927895, integrity 52919927866, CPU diagnostics 52919927862; LLVM coverage 163837358441 and Clang TSan 163837358816). [Regression](../tests/black_mesh_page_reader_tests.cpp).

## Mapped BSX section ownership (2026-12-31)

Using a section reference from another independently validated mapping previously returned a view into the wrong asset. The API now requires the current mapping's borrowed directory entry and retains normal mapping move semantics. Windows Release BSX/GPU LOD/page reader 3/3, strict GCC, ASan/UBSan and verified software WARP asset 1/1 pass. All version layouts and eager validation remain; immutable backing and live-view lifetime are still required. This is a scoped BE-010 repair, not complete mapped alignment qualification. Exact 33f1ce3 passed all eight hosted workflows, including Windows 52915445608, scene interchange 52915445591 and browser WASM 52915445654. [Regression](../tests/bsx_asset_tests.cpp).

## Bounded synchronous page skinning scratch (2026-12-31)

One exact-size scratch set (four buffers) is cached only after completed fence/readback validation. Output buffers keep independent lifetime. Three actual streamed BSX modes pass on verified WARP and both RTX 4060 native APIs. Four poses across two sizes allocate 8 scratch buffers rather than 16; previously returned results remain CPU-oracle correct, a rejected refresh retires its set, and fresh retry succeeds. The synchronous fence and idle retained memory tradeoff remain. [Regression](../tests/black_mesh_extended_page_warp_tests.cpp). Exact 7004d33 passed all ten hosted workflows, including software graphics 52911454034 (11/11 WARP tests, no skips; three scratch reuse and three rejection/retry receipts).

## Synchronous GPU skinning retry (2026-12-31)

The diagnostic deformer now retains the previously completed resource state when a native ordered refresh is rejected and rolled back before recording. The old code fails on both native APIs; corrected D3D12, Vulkan and explicitly verified software WARP pass the two-failure retry regression, with both native APIs matching the CPU oracle within 2.38419e-7 maximum absolute error. Exact 8da18fa all eleven hosted workflows passed, including WARP 52908884501. Encoder and submission failure states remain fail-closed; page-resident skinning throughput and lifetime are separate issues. [Regression](../tests/skin_gpu_tests.cpp).

## Vulkan leaf variant parity (2026-12-31)

The [shader parity test](../tests/black_mesh_shader_parity_tests.cpp) requires canonical leaf logic to match the explicit Vulkan bindings variant. The prior revision fails this comparison, and the regenerated shader passes. Pinned DXC and SPIR-V validation are separate from physical GPU parity. Current-source D3D12/Vulkan culling passed 2/2 twice with matching CPU oracle, repeat/rebuild and 93,330 changed pixels. Exact aea36a1 passed the hosted Windows gate. CPU diagnostics 52902511290 had a page-reader test allocation-operator linker conflict under TSan; coverage passed. The correction keeps allocation fault injection in ordinary builds and tests normal concurrent admission and ordered completion under TSan. Windows Release allocation injection and local GCC 15.2 TSan 3/3 passed. Exact correction 42cac76 passed all eight hosted workflows, including both CPU diagnostics jobs of 52905056152; broader hierarchy bounds and synchronization remain open in [Bug Towers](../docs/PUBLIC_ISSUES.md).

## Why seams and traversal deserve separate fixtures

The engineering record describes a 2:1 neighbor-level constraint and a seam pass that inserts boundary vertices into affected coarse edges and retriangulates. A good single-object image can hide topology errors; inspect a moving camera that triggers different neighboring LOD decisions, and compare shared edges before submitting. Track selection count, transition count and output validity as separate metrics. The dated reference case reduces 256 source triangles to 144 and then 86; it establishes behavior on that fixture, not a universal simplification ratio.

## Do not mix the benchmarks

The consolidated findings identify **10,485,760 effective triangles** for a shared-static case. Effective instanced source triangles are not the number of unique mesh triangles, nor are they all necessarily shaded. The S38 Horizon adapter is described as lossless full-source clustered PBR, not a streamed GPU-selected LOD demo. A shadow-only submission reduction belongs to shadow policy evidence, not proof of geometry virtualization. See [S38 evidence](../docs/BLACK_ENGINE_PR005S38_NATIVE_CLUSTER_RASTER.md) and [the Horizon empirical record](../research/22-project-horizon-empirical-findings.md).

**Suggested next measurement:** Reuse one camera path with identical input, record unique source triangles, tested instances, post-cull commands, actual visible LOD triangles and critical-path time. Separate cold and warm runs. See [Geometry and visibility](Geometry-and-Visibility.md) and [the benchmarking guide](Validation-and-Benchmarks.md).

See [LOD error and hysteresis](LOD-Error-and-Hysteresis.md) for the actual selection formula and numeric fixture.


## Nanite comparison and research synthesis

For the external architecture comparison and the evidence boundary between Nanite and Black-Mesh, see [Nanite and virtualized geometry](Nanite-and-Virtualized-Geometry.md) and [Research 31](../research/31-nanite-deep-research-2026-12-27.md). Research 31 consolidates the older Nanite research tracks with the Black-Mesh continuous-LOD implementation record; it does not assert parity.

## A reproducible first check

Read the [LOD selection tests](../tests/black_mesh_lod_selection_tests.cpp) with the selection implementation above. For each fixture, record which source regions are represented, whether an ancestor and descendant are both selected and whether a resource fallback changed the frontier. Measure queue cost only after checking coverage.
