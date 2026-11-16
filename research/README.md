# Black Engine research

[**Black-Mesh vision and completion contract**](BLACK_MESH_VISION.md) is the canonical product definition: Black-Mesh is Black Engine's Nanite-equivalent virtualized geometry crown system. Individual spikes are milestones toward that integrated system, not substitutes for it. Each spike answers one measurable question and records its method, result, and verdict.

- [Black-Mesh Spike A — deterministic cluster builder](black-mesh-spike-a-cluster-builder.md): lossless Morton/source-order cluster construction, bounds, local indices, CPU and payload-memory A/B.
- [Black-Mesh Spike B — bottom-up cluster hierarchy](black-mesh-spike-b-cluster-hierarchy.md): deterministic tree-shaped DAG over immutable Spike-A leaves, exact AABB unions, outward-rounded spheres, separate child-reach and inherited-error semantics, transactional publication, and a 45-sample/fanout Release benchmark with logical plus capacity-reserved memory accounting.
- [Black-Mesh Spike C — GPU cluster culling + indexed-indirect](black-mesh-spike-c-culling.md): exact CPU flat/hierarchy oracle agreement; one-sided GPU no-false-negative readback with conservative extra visibility allowed; D3D12/Vulkan dispatch and fixed-slot indirect; CPU/GPU fanout measurements, forward-Z HZB contract, and remaining buffer/occlusion gaps.
- [Black-Mesh GPU implementation detail (working-handoff name: Spike D)](black-mesh-spike-d-gpu-driven-culling.md): RHI v2.1 ABI and D3D12/Vulkan implementation of level-synchronous top-down hierarchy visibility, leaf culling, fixed-slot indexed-indirect execution, one-sided GPU oracle/readback checks, repeated-frame/transform-rebuild coverage, and 2026-11-16 GPU timing/fanout results.
- [Black-Mesh RHI compute + buffer-graph contract proposal](black-mesh-rhi-compute-contract-proposal.md): the compute/storage/fixed-indirect subset is implemented in RHI v2.1; level-synchronous top-down hierarchy visibility is verified on D3D12/Vulkan. GPU visible-frontier compaction/count-buffer and FrameGraph buffer resources remain deferred. Wave 10 closeout records shared D3D12/Vulkan binding semantics, Vulkan fence-recycled descriptor snapshots, separate generated SPIR-V modules for flat/hierarchy/leaf kernels, root-sentinel safety, device-loss fence handling, and remaining general shader-registry work.
- [Competitor intelligence — Unreal, Unity, and Godot](19-competitor-cheat-codes-unity-godot-unreal.md): official-source research on Nanite adaptive traversal, RDG, Unity ECS/Burst/GPU Resident Drawer/RenderGraph, Godot renderer tiers/servers/MultiMesh, 2026 CuRast/visibility-buffer research, and a Black-native implementation campaign.

- [Black-Mesh continuous LOD research](20-black-mesh-continuous-lod.md): QEM simplification, conservative geometric-error bounds, parent representations, recursive whole-mesh LOD chains, topology-aware spatial parent grouping, and the remaining multi-level transition gates.
- [Black-Mesh spatial LOD handoff](../docs/HANDOFF-2026-11-16-black-mesh-spatial-lod.md): deterministic edge-adjacency partitioning, bounded parent groups, exact seam-edge validation, tests, and limitations.
- [Black-Mesh recursive spatial LOD handoff](../docs/HANDOFF-2026-11-16-black-mesh-recursive-spatial-lod.md): global parent-mesh welding, multi-level hierarchy generation, original-triangle ancestry, cumulative error, verification, and remaining transition gates.
- [Black-Mesh mixed-LOD transition handoff](../docs/HANDOFF-2026-11-16-black-mesh-lod-transitions.md): CPU T-junction detection, collinear seam splitting, symmetric boundary stitching, tests, and limitations.
- [Formal Spike C GPU-culling handoff](../docs/HANDOFF-2026-11-16-black-mesh-spike-c.md): RTX 4060 D3D12/Vulkan measurements, CPU reference timings, HZB contract, verification, and open tasks.

- [Black-Mesh spatial LOD neighbor-graph handoff](../docs/HANDOFF-2026-11-16-black-mesh-spatial-lod-neighbors.md): actual parent-group adjacency from source-edge ownership and a generated parent/source mixed-resolution seam test.

- [Black-Mesh connected cluster construction handoff](../docs/HANDOFF-2026-11-16-black-mesh-connected-clusters.md): deterministic edge-connected bounded clusters, recursive merged-level integration, Debug/Release evidence, and base-ingestion limitations.

- [Black-Mesh recursive spatial parent/child group-link handoff](../docs/HANDOFF-2026-11-16-black-mesh-recursive-group-links.md): ancestry-derived cross-level region links, non-nested rejection, and Debug/Release verification.

- [Black-Mesh CPU mixed-LOD frontier handoff](../docs/HANDOFF-2026-11-16-black-mesh-cpu-frontier.md): projected-error selection, 2:1 neighbor balancing, exact coverage, seam reporting/application, tests, and GPU/runtime limitations.
