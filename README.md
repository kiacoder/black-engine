# Black Engine

Black Engine is an independent C++23 real-time rendering and engine project focused on first-party systems, explicit backend contracts, and measurable performance. Its current crown subsystem is **Black-Mesh**, a GPU-driven virtualized-geometry system for dense static meshes.

> **Private development snapshot.** This repository is being prepared for a future public release, but the project is not public or production-complete yet. No open-source license has been selected. All public performance and competitor claims remain evidence-gated.

## Black-Mesh

Black-Mesh is being built as a complete static-mesh virtualized-geometry pipeline rather than a single clustering or culling feature. The current implementation includes:

- deterministic lossless source clustering and connected topology-aware clustering;
- QEM parent representations with conservative geometric-error estimation;
- recursive spatial LOD with source ancestry;
- curved/non-planar mixed-LOD seam repair, reversed-winding robustness, near-coincident canonicalization, simple hole-loop stitching, and transactional rejection of ambiguous/non-manifold seam cases;
- optional normals, tangents, UV0 and per-triangle material IDs through clustering, simplification and seam stitching;
- persistent multi-resolution GPU LOD atlases;
- D3D12/Vulkan GPU hierarchy traversal, compacted-frontier selection, GPU culling and count-buffer indirect drawing;
- multi-view conservative projected-error refinement;
- fail-closed malformed-record/capacity handling and deterministic post-submit failure-recovery tests;
- same-mesh immutable GPU and CPU atlas sharing across entities;
- CPU oracle/readback validation and adversarial hardware tests.

The current engineering estimate is **~58% complete / ~42% remaining**. Major remaining gates include production-scale memory/residency behavior, complex topology coverage, HZB occlusion, visibility/material resolve, a versioned asset/import pipeline, asynchronous page streaming/eviction, 10M+ triangle acceptance scenes, and fair equivalent-quality comparisons against Unreal Nanite.

**No claim of Nanite parity or superiority is currently made.**

## Static-mesh scope

Black-Mesh 1.0 is currently scoped around **static meshes**. Foliage/trees, alpha-tested thin geometry, wind/deformation behavior and related vegetation-specific policies are intentionally deferred to a later phase.

## Renderer and backends

Native backend implementations exist for Direct3D 12, Direct3D 11, Direct3D 9, Vulkan and OpenGL. Browser/WASM paths exist for WebGL 2, WebGL 1 and WebGPU. The complete compute/storage/dispatch/indirect Black-Mesh path is currently hardware-verified on **D3D12 and Vulkan**.

The RHI and Frame Graph are explicit contracts with honest capability boundaries. Unsupported operations on older backends are rejected rather than silently emulated as equivalent functionality.

## Build on Windows

Prerequisites: Visual Studio C++ build tools, Windows SDK and CMake.

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Debug --parallel 1
ctest --test-dir build -C Debug --output-on-failure -j 1
```

Release:

```powershell
cmake --build build --config Release --parallel 1
ctest --test-dir build -C Release --output-on-failure -j 1
```

The latest accepted verification registers **42 tests: 41 enabled passing, 1 disabled Intel Vulkan-iGPU test**. The disabled test is not counted as a pass. D3D12/Vulkan Black-Mesh atlas tests also run directly as part of milestone acceptance.

## Demo

Run the native windowed demo:

```powershell
cd build
$env:BLACK_ENGINE_BACKEND="d3d12"   # or vulkan
.\Debug\black_engine.exe
```

The current demo is an engine foundation scene, not yet a dedicated Black-Mesh visual inspector. A future Black-Mesh viewer is planned for cluster/LOD visualization, live triangle counts, stress scenes and side-by-side quality inspection.

## Documentation

Start with:

- [Documentation map](docs/README.md)
- [Current Black-Mesh status](docs/CURRENT_STATUS.md)
- [Active next checkpoint](docs/NEXT.md)
- [Known gaps and risks](docs/KNOWN_FAILURES.md)
- [Master plan](docs/MASTER_PLAN.md)
- [Active engineering backlog](docs/BACKEND_OPEN_TASKS.md)
- [Black-Mesh findings](research/BLACK_MESH_FINDINGS.md)
- [Future publishing checklist](docs/PUBLISHING.md)

Historical handoffs and superseded snapshots are retained under `docs/archive/` for provenance, not as current truth.

## Engineering rules

Black Engine follows an **Article Zero** rule: no third-party runtime code or middleware ships as part of the engine runtime. Research may study public techniques, but implementations are independently engineered and validated.

Benchmark claims must identify workload, build, hardware, methodology and limitations. A passing synthetic fixture is not treated as proof of production readiness.

## Project status

Black Engine and Black-Mesh are under active private development. The repository is being prepared so that, when a public launch is approved later, the codebase already has accurate documentation, reproducible evidence, contribution/security guidance and a Pages-ready landing page.

Black Engine is part of the Black Series: **BE** = Black Engine · **BS** = Blackstream · **BK** = Blackout Kit.
