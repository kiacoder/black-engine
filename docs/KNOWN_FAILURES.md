# Black-Mesh — known gaps, caveats and unverified areas (2026-11-20)

**2026-11-21 addendum:** Current exact-state suite is **57/57 enabled tests passed in Debug and Release** (58 registered, one deliberately disabled Vulkan iGPU test), superseding earlier 51/51 snapshots. Current Black-Horizon gaps: HDR/cubemap sampling, multiple descriptor bindings, atmosphere, IBL, sun/spot shadows, bounded GI and full Black-Mesh lighting parity. See [Horizon One charter](BLACK_HORIZON_V1_SCOPE_CHARTER.md); absence of failures does not mean lighting v1 is complete.

This document lists what remains **outside** the accepted Black-Mesh 1.0 static virtual-geometry scope and the caveats that must accompany current evidence.

## Test state

There are no currently known failing **enabled** tests in the accepted exact state.

- Debug: 57/57 enabled tests passed.
- Release: 57/57 enabled tests passed.
- One Intel Vulkan-iGPU test remains intentionally disabled; disabled is not pass.

The absence of enabled-test failures does not prove correctness for every GPU, asset or driver.

## D3D12 HZB compatibility path

Production-scale multi-atlas testing exposed an NVIDIA/D3D12 device removal in the copied-depth HZB SRV path when HZB readback was disabled. DRED and GPU validation isolated the failure to the first HZB reduction dispatch.

The retained compatibility reserve keeps one pyramid-sized readback-heap resource resident on D3D12. No frame copies into it and no frame maps it; it remains an allocation/residency compatibility measure, not a hidden readback.

A post-1.0 high-resolution fix removes the failing first dispatch from normal tight-pitch D3D12 resolutions: when the D32 texture-copy row pitch equals `width * 4`, the depth bits copy directly into HZB level 0 and compute reduction starts at level 1. The depth texture is also restored to `DepthAttachment` immediately after the copy. Full-HZB 10.48M acceptance now passes at 1280x720, 1920x1080 and 2560x1440 on the RTX 4060 Laptop GPU.

Padded-row widths still use the generic copied-depth-buffer reduction path, which remains covered by the odd-size hardware oracle test. Future work may replace that fallback with a direct texture-SRV path or another driver-independent row-compaction path and may then re-evaluate whether the compatibility reserve is still necessary.

## Importer limits

The accepted first-party importer is Wavefront OBJ for static geometry:

- supported: v, vt, vn, f, usemtl;
- polygon faces are fan-triangulated;
- positive and relative negative OBJ indices are accepted;
- material names map deterministically to per-triangle material IDs.

Not yet provided:

- glTF/GLB;
- FBX;
- MTL shading-parameter ingestion;
- skeletal animation import;
- tangent generation/import beyond data supplied through other MeshData/BSX producers.

The checked-in OBJ fixture verifies a real external-file path with normals, UVs and three material regions. It is a format/path acceptance fixture, not a large photogrammetry corpus.

## Material and deformation limits

Black-Mesh now preserves and GPU-resides normals, tangents, UV0, four-influence joint indices/weights and per-triangle material IDs with virtual pages. These streams are exposed with streamed draw batches.

The broader renderer still does not claim a complete production material/shading system or skeletal deformation renderer as part of Black-Mesh 1.0. The 1.0 milestone is static virtualized geometry; animated deformation execution is post-1.0 work.

## Geometry and image-quality limits

Still useful for future hardening:

- more imported real-world topology, CAD and photogrammetry corpora;
- alpha-tested/thin foliage geometry;
- displacement-specific policy;
- temporal/image-quality evaluation under difficult subpixel geometry;
- more complex open-boundary/non-manifold rejection corpora.

These are broader robustness or later-scope goals, not blockers for the accepted static 1.0 milestone.

## Scale evidence limits

The accepted 10M+ workload is:

- one 32,768-triangle asset;
- 320 instances;
- 10,485,760 **effective** source triangles.

It is **not** 10M unique geometry. It does not establish photogrammetry-scale unique-data behavior.

The benchmark reports GPU timing for the accepted machine/workload, but CPU frame time is substantial at 320 entities and should not be generalized as a production performance claim. Reported dedicated-GPU telemetry may also be incomplete on the current diagnostics path and is not evidence of a VRAM-saving claim.

## Comparative claims

No fair equivalent-workload Unreal Nanite comparison has been completed.

Therefore the project must not claim:

- Nanite parity;
- Nanite superiority;
- universal performance advantage;
- universal memory advantage;
- production readiness across arbitrary hardware/assets.

A comparison requires equivalent imported assets, camera paths, output resolution/quality, hardware, memory accounting and reproducible capture methodology.

## Backend caveats

- D3D12 and Vulkan are the verified full GPU virtual-geometry backends.
- The Intel Vulkan-iGPU test is disabled on this host because of a driver-internal failure; it remains unverified.
- Older/native and browser backends have reduced feature paths and must not be described as equivalent to the D3D12/Vulkan Black-Mesh pipeline.
- Vulkan uses registered canonical shader/SPIR-V paths; arbitrary runtime shader compilation is not a general engine feature.

## Publishing state

The repository remains a private development worktree. Completion of the Black-Mesh 1.0 engineering milestone is not authorization to publish, change repository visibility, commit, push or enable Pages.
