# Scene interchange Batch 23 — USD texture-coordinate graph fidelity

2026-12-23 | Qualified bounded profile, not full OpenUSD specification compliance.

## Implementation and contract

Native import now understands static UsdTransform2d chains upstream of UsdUVTexture. Each node applies component scale, counterclockwise rotation in degrees, then translation, in authored order. The composed affine transform is applied before conversion to Black Engine UV convention (V flip). At most eight chained transform nodes; cycles, unknown inputs, animated values, non-finite/singular transforms and excessive graph depth fail closed. Authored typed UV charts P/TexCoord2f plus legacy float2 st are resolved with bounded interpolation/indexing; up to eight charts can be used across material partitions. All authored charts must be consumed. A single native material part uses one effective chart and affine transform, shared by its texture channels. Normal maps support translation and positive axis-aligned scaling only; general rotation, reflection, shear or separate per-map charts require future tangent-basis qualification. No arbitrary shader graphs or animated UV transforms are claimed.

The import bridge uses the same scene/material conversion pipeline, native GLB inspector and runtime PBR renderer. No additional runtime dependency or private runtime texture-coordinate format is required. Existing legacy texture controls remain supported. Reference: [OpenUSD Preview Surface Specification](https://openusd.org/release/spec_usdpreviewsurface.html).

## Reproducible qualification

- tests/usd_uv_transform_tests.py: three SDK-authored cases (AxisAligned, FreeRotation, PartitionedCharts), four encodings (.usda, .usd, .usdc, .usdz) on each Windows and WSL = 24 successful real container imports. All three self-contained USDZ cases additionally verified under strict WSL isolation; loose external dependency cases use normal trusted mode. Native inspector accepted one or two material parts.
- Nine negative cases per platform (18 total): cyclic graph, animated scale, singular scale, divergent texture transform, unknown input, rotated normal-map coordinates, orphan UV chart, blocked index, graph-depth overflow. No asset publication on refusal.
- 24 actual tangent checks, 12 per platform; maximum UV error 2.9496e-8. Existing texture regression suite 5/5 Windows and 5/5 WSL.
- All six graph/control GLB outputs byte-identical across Windows/WSL. AxisAligned and PartitionedCharts graph/control GLBs match byte-for-byte; FreeRotation differs due to float32 control authoring rounding.
- tests/usd_uv_transform_gpu_tests.py: native static BGCache pack, source removal, source-free playback, real PBR cache previews on RTX 4060 Laptop GPU. Three fixtures × graph/control × Vulkan/Direct3D 12 = 12 renders. All six graph/control pairs have zero differing pixels; all six corresponding cross-backend graph/control pairs also have zero differing pixels. FreeRotation cache hashes differ as expected but visual output matches exactly.
- [Machine-readable proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json); [render comparison](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-uv-render-comparison.jpg).

## Lessons and remaining gates

Do not interpret the transform sequence in flipped UV space; compare against an independently pre-expanded source chart. Preserve chart identity through material partitioning and reject competing coordinate mappings instead of dropping attributes. Compare tangent frames and actual source-free PBR pixels, not merely file existence. A successful strict self-contained USDZ import is not qualification of arbitrary loose dependency graphs. Physical Linux GPU, arbitrary material networks and per-map UVs, animated UV transforms, unused chart preservation, complete Blender/Alembic profiles and final clean-machine release gates remain open. Batch 22 and 23 share a main publication; these checks are scoped independently.


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.
