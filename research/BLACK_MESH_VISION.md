# BLACK-MESH — PRODUCT VISION & COMPLETION CONTRACT

> **Black-Mesh (BM) is Black Engine's Nanite-equivalent virtualized geometry system.** It is a crown subsystem and a defining technology of the engine—not a GPU-culling experiment, optional research branch, or collection of disconnected demos.
>
> The ambition is a complete, original, production-grade virtualized geometry pipeline that can match the class of capability represented by Unreal Engine 5 Nanite, then pursue advantages of our own. Nanite is a technical reference point, not a source-code template or a ceiling. Black-Mesh must be independently designed and implemented under Article Zero.

**Owner:** Director / Black Engine
**Canonical status source:** [CURRENT_STATUS.md](../docs/CURRENT_STATUS.md)
**Architecture and task ledger:** [BACKEND_OPEN_TASKS.md](../docs/BACKEND_OPEN_TASKS.md)
**Master strategy:** [MASTER_PLAN.md](../docs/MASTER_PLAN.md)

---

## 1. What Black-Mesh is

Black-Mesh virtualizes geometry from asset ingestion to final pixels. It must make dense, high-detail scenes practical without requiring artists or developers to author manual LOD chains or hand-manage visibility and residency.

The system owns the complete path:

1. **Asset ingestion and preprocessing** — import source meshes, validate them, build Black-native representations, and generate streaming-ready cluster data.
2. **Cluster construction** — spatially coherent micro-mesh clusters, bounded primitive counts, compact local indices, conservative bounds, and deterministic output.
3. **Hierarchy and representation** — parent/child cluster hierarchy or DAG, conservative bounds, geometric error, simplification, and continuous LOD selection.
4. **GPU hierarchy traversal** — work-efficient top-down traversal/frontier scheduling, branch rejection, visible-cluster selection, and no repeated per-leaf ancestor work as the final architecture.
5. **Visibility and rasterization** — GPU-driven visibility-buffer generation, efficient triangle/cluster rasterization, and deferred material resolution.
6. **Occlusion and temporal stability** — conservative depth-pyramid/HZB occlusion, camera-motion/cut handling, temporal history safety, and subpixel LOD stability.
7. **GPU-driven submission** — visible-ID compaction, indirect-count execution, multi-draw/material/mesh metadata, and minimal CPU intervention.
8. **Virtualized residency and streaming** — page/cluster residency, asynchronous IO and uploads, eviction, memory budgets, feedback, and fence-safe reuse.
9. **Renderer integration** — frame-graph-owned buffer/image dependencies, synchronization, queue scheduling, materials, transforms, shadows, and integration with the rest of Black Engine.
10. **Tools and observability** — cluster/LOD/visibility/residency visualizers, diagnostics, reproducible benchmarks, and asset-pipeline tooling.

These are parts of one subsystem. A working culling kernel or indirect draw is a milestone, not a completed Black-Mesh.

## 2. Product ambition

Black-Mesh must become the engine's default geometry path for supported content and target hardware. It is not considered complete while the renderer still depends on a limited demonstration path, CPU-known fixed command slots, manually prepared test meshes, or isolated GPU kernels.

The target is not a superficial feature checklist. The target is an integrated system with excellent image quality, predictable frame time, efficient memory use, robust streaming, scalable content, and useful authoring/debug tools. Where measured evidence shows an opportunity to exceed established systems, pursue it; do not claim superiority without reproducible data.

### Design principles

- **Original engineering:** study public technical ideas, but implement Black-native algorithms and code. Never copy proprietary engine source.
- **GPU-driven by default:** the CPU prepares work and manages policy; the GPU performs scalable visibility, selection, and submission.
- **Work efficiency:** shared hierarchy nodes should be evaluated without redundant per-leaf ancestor walks; scheduling overhead must not erase culling gains.
- **Conservative correctness:** no visible geometry may be incorrectly discarded. Bounds, error, occlusion, residency, and temporal rules must be validated against trusted references.
- **Scalable quality:** automatic geometric LOD and streaming must handle assets far beyond the current test fixtures.
- **Backend-neutral contracts:** shared algorithms and explicit RHI contracts, with native backend implementations and honest capability gates.
- **Potato-first, high-end capable:** design for constrained memory/bandwidth and scale upward; prove target-tier claims with actual hardware.
- **Measured, not marketed:** frame time, GPU time, memory, streaming behavior, image quality, and failure behavior must be measured. No inferred speedups.

## 3. Completion rule — no stranded partial capabilities

A Black-Mesh capability is not marked complete merely because code exists, a unit test passes, a kernel dispatches, or one backend renders a demo.

A capability is **complete** only when all applicable conditions hold:

- its data/API contract is documented and stable;
- the production implementation is integrated into the end-to-end renderer and asset path;
- required backends implement it or explicitly report a justified unsupported tier under the backend matrix;
- correctness is covered by automated tests and reference/oracle comparisons;
- resource lifetime, synchronization, failure, resize, scene mutation, and recovery paths are tested;
- performance and memory are measured on the reference tier, with regressions understood;
- visual quality and temporal stability are inspected in representative scenes;
- diagnostics, tooling, and documentation describe the real behavior;
- no known critical limitation is silently left behind as “future work” inside a capability declared finished.

A prototype may be called a **spike** or **milestone**. It must state its limits and the next integration step. Do not label an unfinished capability “done,” “complete,” or production-ready. Do not leave a half-finished implementation in the product path and move on as if the subsystem were delivered.

## 4. Architecture roadmap

The roadmap is cumulative. Later stages build on earlier contracts; none replaces the overall product goal.

| Stage | Scope | Exit evidence |
|---|---|---|
| A — Offline geometry foundation | Import, deterministic clustering, hierarchy/DAG, conservative bounds, geometric error, CPU reference | Reproducible asset outputs; structural and error invariants; CPU oracle |
| B — GPU-driven visibility foundation | Native compute/storage, top-down traversal, branch rejection, visible compaction, indirect-count submission | Exact CPU/GPU oracle agreement; work counters prove no repeated ancestor traversal; D3D12 and Vulkan hardware verification |
| C — Virtualized raster pipeline | Visibility buffer, cluster/triangle rasterization, deferred material resolve, multi-material/multi-mesh support | End-to-end production renderer path with image-quality and correctness comparisons |
| D — Occlusion and continuous detail | HZB occlusion, simplification, continuous LOD, subpixel stability, temporal safety | No missing geometry or unacceptable popping; GPU-time and image-quality evidence |
| E — Virtual memory and streaming | Page/cluster residency, async loading/uploads, eviction, feedback, memory-budget control | Sustained large-scene streaming under constrained VRAM without unsafe stalls or visual holes |
| F — Production integration and scale | FrameGraph buffers, queue scheduling, asset tools, diagnostics, visualizers, broad backend/device coverage | Integrated default geometry path; repeatable large-scene benchmarks and production-quality failure handling |

The stages may be split into smaller verified waves. They may not be treated as unrelated features whose incomplete pieces are abandoned.

## 5. Black-Mesh completion gates

Black-Mesh's public Phase 1 exit target remains the **at-least-10-million-triangle demonstration with no manually authored LOD chains and stable frame time on the reference tier**. That demo is a minimum proof point, not the definition of the system's ultimate ceiling.

Before declaring the subsystem production-ready, the Director must approve evidence for:

- representative static and deforming/updated geometry cases, with supported-scope limits explicit;
- end-to-end asset ingestion → cluster hierarchy → GPU visibility → raster/material resolve → final pixels;
- automatic LOD and robust occlusion without missing geometry or distracting popping;
- virtualized streaming and residency under a constrained VRAM budget;
- D3D12 and Vulkan reference-hardware verification, plus the published backend support matrix;
- CPU/GPU timings, memory residency/peak usage, streaming throughput/stalls, image quality, and scalability reports;
- stress, recovery, device/resource lifetime, and long-running stability tests;
- useful authoring/debug visualization and reproducible benchmark scenes.

The 10M-triangle scene, the backend matrix, and all numerical performance targets must be backed by repeatable measurements. Do not invent a target number after seeing a result; define benchmark methodology and acceptance thresholds before the final acceptance run.

## 6. Current implementation — honest snapshot

As of the 2026-11-15 closeout:

- Spike A deterministic cluster construction exists.
- Spike B CPU hierarchy construction and conservative node bounds exist.
- CPU flat and hierarchy frustum oracles agree.
- D3D12 and Vulkan pack hierarchy nodes root-to-leaf and execute level-synchronous top-down visibility propagation: one hierarchy dispatch per depth, followed by a leaf-cull dispatch and fixed-count indexed-indirect drawing on the RTX 4060.
- GPU command readback matches the CPU flat oracle; the CPU hierarchy oracle must also agree.
- Integration tests cover a 31-cluster stress fixture (20 visible, 11 rejected), repeated-frame resource-state reuse, scene-transform rebuild, and presented pixel content.
- The current demo is a 66-object validation scene.
- This is level-synchronous propagation, not a compacted visible frontier: every node in each depth is dispatched, including nodes whose parent was rejected. GPU visible-ID compaction/count-buffer and branch-frontier scheduling remain open.

This is a meaningful verified foundation, **not a completed virtualized geometry system**. Compacted frontier scheduling/visible compaction/count-buffer, visibility-buffer rasterization/material resolve, HZB occlusion, continuous LOD/simplification, virtualized streaming/residency, full asset integration, multi-material/multi-mesh support, and end-to-end performance proof remain open. The Wave 10 D3D12 failure was resolved by making root-parent sentinel accesses range-safe; D3D12 device-removal fence handling was also hardened. No top-down GPU speedup or VRAM saving is claimed.

No Black-Mesh speedup, VRAM saving, Nanite parity, or production-readiness claim is currently made.

---

**Non-negotiable:** Black-Mesh is the Nanite-equivalent crown system we set out to build. We finish the integrated capability to an exceptional standard—or we explicitly keep it open. We do not redefine a partial milestone as the destination.
