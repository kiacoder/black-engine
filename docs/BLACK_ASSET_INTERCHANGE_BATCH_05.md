# Essential 3D interchange - Batch 5 (2026-12-22)

**Native GLB/glTF skeletal pose import and four-influence CPU linear blend skinning (LBS).** This is the first qualified deforming mesh lane for an imported rig, building on [Batch 4 transform motion](BLACK_ASSET_INTERCHANGE_BATCH_04.md). It is not yet a full character animation system, GPU skin shader, or real-time runtime player.

![Actual Black Engine CPU skin poses compared to Blender evaluated mesh geometry](media/skin-deformation-comparison.png)

The three frames above are plotted directly from native CPU-generated OBJ snapshots. Blender provided the original authored rig and independent evaluated reference points. These are geometry diagnostic plots, **not GPU renders**.

## Implemented design

| Component | Contract |
| --- | --- |
| `GltfSkinSourceV1` | Immutable bounded GLB/glTF source; validated node hierarchy, source node/mesh/primitive/skin IDs, names, skin joint palette order, optional skeleton ancestor, inverse bind matrices and original mesh/material streams. All skinned source nodes retained, not an active-scene filter. |
| Bind data | FLOAT MAT4 inverse bind accessors with affine/finite checks and optional identity defaults. Up to four influences via unnormalized U8/U16 JOINTS_0 and FLOAT or normalized U8/U16 WEIGHTS_0. Strict bounds and duplicate nonzero joint rejection; finite nonnegative weights and near-unit sum. Valid float-rounding residuals normalized; extra sets rejected, not silently truncated. |
| Motion | Same native LINEAR / STEP / CUBICSPLINE translation, rotation and scale evaluator as rigid node motion, now applied to joints. Supports a rig with no animation as a rest-only source. |
| `DeformSkinMeshWorldV1` | Format-neutral CPU LBS reference. Applies the affine palette to bind positions, inverse-transpose of blended linear part to normals, reorthogonalized transformed tangents and handedness sign. Uses double intermediates, validates finite results, rejects singular normal matrices, preserves authored indices, material, colors and UVs. Skin streams are removed in the static result, avoiding double deformation. |
| CPU Scene bridge | `SampleDeformed` returns ordinary immutable-mesh-ready world-space snapshots; pose-only APIs remain separate. Use identity world matrix when inserting these world-space outputs. Replacing mesh owners via native Scene::Update was tested; no GPU upload cadence or real-time performance claim. |

## Matrix convention and limits

glTF stores column-vector matrices; the engine uses row-vector matrices. Per-joint world-space palette is `jointWorld * inverseBind` in glTF column convention, equivalent to `inverseBind * jointWorld` in engine row-vector convention. The skin's mesh-node transform is not reapplied, as required by glTF's skin semantics. Skin index and joint ordering are distinct from source node indices. Joint transforms retain author-defined hierarchy; explicit skeleton must be an ancestor of the common joint root. For any scene containing a skinned mesh node, its joint tree must also be present. No arbitrary skeleton-root changes.

Each vertex blends its joint palette matrices by normalized weights. Normals use the inverse transpose of that blended linear matrix, tangents the forward transform and Gram-Schmidt orthogonalization against the transformed normal. Reflection changes tangent handedness; per-vertex varying determinants cannot be corrected by a global triangle-winding flip, so topology is preserved and culling parity is not claimed.

Resource limits: existing 128 MiB source/buffer aggregate, 8 MiB JSON, canonical bounded local dependencies, 8192 nodes / hierarchy depth 128, at most 256 scenes/skins/clips, 32768 aggregate joint references, 2 million decoded animation input/output elements, clip duration max 3600 s. Up to 4096 skinned parts, 2 million vertices, 6 million indices, 128 MiB retained decoded texture bytes. The generic CPU deformation function separately caps vertex/index and palette counts. Allocation, invalid load and invalid sample failures retain previously published results. This is not a security certification or isolated hostile-file executor.

## Usage

```text
black_asset_inspect --skin tests/assets/interchange_skin/blender_sleeve.glb
black_asset_inspect --skin-frame tests/assets/interchange_skin/ribbon.glb 0 2 > deformed.obj
```

`--skin` reports skin/part/joint/clip counts and moved vertex count / max distance from rest at start, midpoint and end. `--skin-frame` exports one world-space diagnostic static OBJ to stdout (not materials or animation format export). Redirect it to a new file.

C++: include `gltf_skin_import.h`; call `Load`, `Skins`, `Parts`, `RestPose`, `Clips`, `SamplePose`, `DeformRest` or `SampleDeformed(clip, seconds, output, error)`. Original weighted geometry is retained; the sampled mesh is a separate static snapshot. Direct generic CPU use: `skin_deform.h`, `DeformSkinMeshWorldV1(bindMesh, palette, output, error)`.

## Reproducible evidence

- Synthetic `ribbon.gltf` / `ribbon.glb`: parent translates 2 m, elbow rotates by 90 degrees, inverse bind cancels rest joint translation. A tip moves from (0,2,0) to (1,1,0) in world space with the root motion; a mixed vertex reaches (2,2,0) from two influences. Mesh node offset is intentionally 10 m and must not be added. Identity inverse bind fallback, rest-only skin, two node instances sharing source geometry, normalized integer weights, U16 joints, normal/tangent updates, singular palette and transactional failure checks. Independent analytic nonuniform scaling and reflected tangent-sign checks exercise the format-neutral oracle.
- Seven malformed asset variants individually reject zero weights, out-of-range indices, unsupported extra influences, duplicate joints, wrong bind accessor, wrong skeleton ancestor, and absent joint hierarchy from the mesh's scene. Previous loaded rig is preserved.
- Original Blender 5.2.2 two-bone sleeve: **84 vertices, 144 triangles**. Independent Blender evaluated mesh points at frames 1, 13 and 25 were compared against all native CPU output points (bidirectional nearest-point coverage with no assumption about exporter reordering). Maximum symmetric error was **0.2474 micrometers** across the three poses. This measures positions for this small fixture only, not global mesh quality, Blender normal parity or arbitrary rig accuracy.
- Native Windows Scene accepts **61 successive pose samples**, with the same entity and monotonic mesh revisions; previous immutable mesh remains readable and end vertices differ from rest. No GPU submission or frame-rate measurement.
- Generator sources: [synthetic](../tests/assets/interchange_skin/create_skin_fixture.py), [Blender](../tests/assets/interchange_skin/export_blender_skin.py), [native geometry plot](../tools/render_skin_deformation_reference.py). The plotted comparison is reproducible with Pillow as an offline documentation-only tool, not a runtime dependency.

## Verification

- Local Windows MSVC 19.44 / CMake Ninja CPU: 17 targeted CTest cases passed.
- Ubuntu WSL GCC 15.2 / CMake 3.31.8, -Wall -Wextra -Wpedantic -Werror: 17 targeted cases passed.
- Native Windows representative OBJ/LOD and Scene acceptance: 2/2 tests passed, including the 61 consecutive CPU pose updates.
- Hosted Windows and Linux Clang/GCC CI are separate gates, and no new hardware GPU rendering is claimed.

## Qualification boundary

Remaining: FBX skeleton/skin ingestion and bind link convention, glTF additional influence sets, morph targets and their weights, editable joint poses/animation/retargeting, runtime controller/blending, GPU palette upload and compute/vertex skinning, surface/winding parity, reference material rendering, performance on larger animated characters, save/cook/reimport. Preserve distinct CPU and GPU paths and use the CPU oracle as acceptance reference. Existing pose-only FBX and rigid glTF motion are unchanged; static importer must still reject authored skin rather than silently dropping it. No BAP format entry is marked fully complete.

Reference: [Khronos glTF core specification: Skins](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#skins).

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
