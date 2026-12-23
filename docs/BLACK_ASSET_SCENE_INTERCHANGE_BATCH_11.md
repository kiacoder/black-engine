# Black Asset Pipeline: Scene interchange Batch 11 - USD normal fidelity and native blend shapes

2026-12-23 | Engine-only continuation of [Batch 10](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md). All three Batch 10 hosted workflows passed. Batch 11 closes the measured source-normal convention gap for the bounded editable USD classicLinear rig lane, and adds real native dense/sparse UsdSkel blend shape tracks. BAP-F004/F005/F006 remain open.

## Deformation mathematics and native representation

For each source normal n, geometry-bind inverse transpose first puts it into skeleton bind space. Each joint contributes the inverse transpose of its own affine linear part with the authored influence weight. The resulting vector is normalized after summation; the skeleton world transform and basis conversion are incorporated consistently in the palette. The previous native convention inverted the weighted affine matrix instead, which is not generally equivalent. The new mesh flag is carried by the private primitive extras key blackJointInverseTransposeNormals in the bridge GLB and stored in cooked character revision 3; old v1/v2 readers remain supported. Assets without the new flag still write v2, so ordinary glTF and FBX semantics and cooked bytes are not silently changed. Reimport old USD GLBs from the source to acquire the new convention. A generic glTF viewer need not interpret Black Engine's private extras.

CPU accumulates weighted per-joint cofactor/determinant matrices in double precision. GLSL and HLSL diagnostic and resident Scene shaders condition individual matrices before computing their inverse transpose; restore the scale and signed determinant before weighting (not merely direction-normalizing each contribution). A zero-weight joint is not inverted. The existing conservative blended affine conditioning and tangent orthogonalization are retained; unsupported singular or numerically ill-conditioned transforms refuse or visibly mark invalid GPU samples. The GPU readback deformer now accepts immutable morph deltas and dynamic weights, uses the same compute path, and verifies all transformed position/normal/tangent streams against CPU. There is no CPU pre-deformation hiding behind the GPU claim.

## Native USD blend-shape contract

Explicit --native-skeleton --all-samples supports authored UsdSkel BlendShape targets bound directly on a skinned mesh. Each has a local target, named token mapping to the animation, dense offsets or sparse unique in-range point indices, optional normal offsets and finite sampled weights. Animation token order may differ from mesh order. The composed clock includes weight keys; the GLB holds native POSITION and NORMAL morph targets, named target metadata, scalar weight animation channels, and initial weights from the first composed time. Shapes are additive before LBS. Geometry-bind transforms affect delta directions; base-normal normalization is carried consistently into normal offsets. Meter and up-axis conversion applies to position offsets, direction-only conversion to normal offsets. Native cook retains tracks, supports CPU/GPU and editor override, and remains source-free.

Limits: 64 targets per mesh/animation, aggregate one million source-point/target and emitted-corner/target entries, bounded source clocks and native GPU per-mesh budgets. Duplicate/missing/malformed names, out-of-range/duplicate sparse indices, wrong weight cardinality, orphan targets, unrepresented animation channels, inbetween shapes and morphs requiring animated normal-map tangent frames are rejected. The separate baked USD skeleton path still refuses shapes instead of silently ignoring them. DQS, custom/sparse joint remapping, arbitrary animation layering, broader composition and material networks remain open. No claims of native .usd crate parsing: the pinned OpenUSD SDK is used at import time only.

## Tests and real graphics

The genuine public RiggedSimple and RiggedFigure assets (Cesium CC BY 4.0, [provenance](../tests/assets/interchange_usd_public/README.md)) plus coordinate, eight-influence, combined and blend-shape derivatives exercise source-to-GLB-to-.bchar. The independent manual oracle uses source matrices and source offsets, compares actual SDK SkinNormals/ComputeSkinnedPoints, and compares C++ decoded triangle corners at every authored key and interval midpoint.

| Case | Skeletons/joints | Evaluated times |
| --- | --- | ---: |
| RiggedSimple | 2 | 99 |
| RiggedFigure | 19 | 3 |
| FigureZcm | 19, Z-up centimeters | 3 |
| FigureEight | 19, eight influences and nonuniform scale | 3 |
| FigureMorph | 19, two animated dense/sparse shapes, reversed animation token order | 5 |
| CombinedFlat | 2 + 19, independently placed palettes | 101 |

214 evaluated times per Windows, WSL bounded and WSL strict route. The maximum position error is 4.1878e-6 meters, maximum source unit-normal error 1.8041e-6 (Batch 10 measured source convention difference 0.03486). All six GLBs are byte-identical across the tested routes. Five cooked assets match exactly; Zcm still exhibits a small cross-platform floating-point difference (full hashes retained). Actual .bchar CPU playback passes after source and intermediary GLB deletion; original Batch 10 v2 asset still plays. The legacy explicit baked USD regression passes and all three prior public cache hashes are unchanged. Ten expected refusal scenarios and real registry reimport/rollback are exercised. Windows and WSL native CPU regression selections: 36/36 each.

Physical RTX 4060 Laptop GPU, native Vulkan and D3D12: two cases x two APIs x three modes (GPU compute readback, resident GPU PBR, CPU PBR) = 12 render runs at 31 sampled poses each. All four diagnostic readback runs match CPU within 2.38419e-7 maximum component difference; five of six corresponding Vulkan/D3D12 readback screenshot pairs are exact and the sixth differs by one pixel/channel level. Resident GPU PBR status and shadow work passed; max cross-API PBR difference 2896/614400 pixels (0.472%), max channel difference 66. CPU PBR and resident PBR shadow workloads are not identical, so their render colors are not presented as a strict equality test. Real Win32 morph override, bone-key and normalized weight editing, undo/redo and save/reopen pass on both APIs, including actual restored pixels for bone/weight edits and matching saved fingerprint. Figures are diagnostic geometry, not polished art: the intentionally asymmetric sparse point displacement exaggerates the response.

[Actual before/after and cross-API render comparisons](media/scene-interchange-batch11-native-shapes.jpg) | [Machine-readable numerical and render ledger](media/scene-interchange-batch11-results.json) | [Native qualification runner](../tests/usd_native_rig_tests.py).

## Commands and integration

~~~sh
python tools/usd_import_bridge.py character.usdz --native-skeleton --all-samples --output rig
black_character_cook cook rig/frame-000000.glb character.bchar --hz 120
black_character_cook inspect-pose character.bchar 0.625
black_character_player character.bchar --frames 31
black_skin_preview --asset character.bchar --vulkan --gpu-readback --verify proof
black_skin_preview --asset character.bchar --d3d12 --gpu-skin --pbr --editor character.bedit
~~~

Existing registry import/reimport uses the same explicit recipe and preserves immutable cooked revision identity and revision-bound overlays. Old v2 assets do not change convention on loading. New v3 assets need a current runtime. The SDK worker's receipt now declares weighted-joint-inverse-transposes; no change to default static or explicit cache routes.

## Remaining production gates

Continue with real sparse/remapped joint bindings and inbetweens, morph-only and mixed animated scenes, expanded source material/scene/instancing semantics, independent corpus, clean-machine package qualification and physical Linux graphics. For Blender: strict host isolation, arbitrary evaluated modifiers and NLA/shape-key semantics. For Alembic: HDF5, additional schemas, broader stress and authoring. Strict Windows worker, complete editor UX and full production security and platform qualification remain open. All three roadmap rows stay unchecked. Hosted Batch 11 CI pending at publication.

Primary references: [OpenUSD skinning utilities](https://openusd.org/release/api/group___usd_skel___skinning_utils.html), [UsdSkel schema semantics and blend shapes](https://openusd.org/release/api/_usd_skel__schemas.html), [glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


## Scene interchange Batch 23 (2026-12-23)

Bounded static USD texture-coordinate graphs and material-specific UV charts are implemented and qualified: up to eight chained transforms and eight named charts across partitions, one effective chart/transform per native material part, positive-axis-aligned normal-map scale/translation. 24 real four-container imports across Windows/WSL, 18 malformed refusals, 24 tangent checks, 10 legacy regression passes, 12 native Vulkan/D3D12 renders with six graph/control pairs and six cross-backend pairs all pixel-identical; maximum UV error 2.9496e-8. Strict WSL self-contained USDZ qualified; arbitrary shader networks, animated/per-map UVs, physical Linux GPU and final full-format production gates remain open. See [Batch 23 report](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) and [proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json).


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.

## Scene interchange Batch 26 (2026-12-23)

Corrected a full Windows renderer link regression by making the renderer own its DQS deformation library dependency. The full Windows CI-equivalent build and 40/40 smoke tests, full Ubuntu WSL CPU build and 42/42 tests, static-CRT audit, 13 source-free headless assets and package/corpus checks pass locally. Strict Linux worker monitoring now continues after stdout/stderr close until process exit; pre-fix regression reproduced, 9/9 isolation tests on each Ubuntu/Kali WSL, actual pinned USD supervisor and Alembic visibility tests passed. Windows strict mode still refuses; periodic staged-output cap is not a disk quota. Exact new hosted CI and broader production gates remain open. [Detailed Batch 26 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md).

## Scene interchange Batch 27 (2026-12-23)

Fresh, manifest-verified ZIP release candidates cover 30 native cooked assets, retaining the 19-asset prior corpus and adding 11 recent DQS, indexed morph, material-UV, Blender shape-key and Alembic instance assets. Every asset is tested by the corrected inventory-driven verifier; same-stem cache/character launchers now have unique names. 131/131 Windows checks (including real Vulkan and D3D12 playback) and 44/44 Ubuntu WSL CPU checks pass. Both .bchar and .bgcache corruption are refused; 27/30 cross-platform cooked hashes match, with the three prior DQS numeric-equivalent but nonidentical outputs retained explicitly. Packages are source-free, not a clean independent physical hardware deployment. Full production gates remain open for strict Windows/Blender source isolation, breadth of unsupported source semantics, physical Linux graphics, independent clean-machine/performance qualification and upcoming exact-revision hosted CI. [Detailed Batch 27 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md).
