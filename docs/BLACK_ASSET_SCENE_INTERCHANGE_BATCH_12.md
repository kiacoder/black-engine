# Black Asset Pipeline: Scene interchange Batch 12 - mapped USD rigs, corrective inbetweens and quantized scale interpolation

2026-12-23 | Engine-only continuation of [Batch 11](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md). All three Batch 11 hosted workflows passed. Batch 12 advances the explicit native editable classicLinear route; no broader format certification.

## Mesh and animation joint mapping

USD permits separate ordered joint names for the skeleton, a mesh binding and an animation. With the explicit native lane, validate unique known tokens in each authored order and require local direct mesh mapping, never an inherited or ambiguous order. Mesh-local indices (including zero-weight slots) are bounds-checked against the local palette and remapped into the full native skeleton's index order. Animations may list a reordered sparse subset; each authored TRS sample is validated against that subset and mapped to the skeleton. Each omitted joint retains its independently decomposed authored rest-local transform. Native glTF joint indices and inverse-bind matrices retain the full stable skeleton palette. The older baked lane still rejects custom mappings instead of silently interpreting them differently. DQS, layered animation, inherited mappings, arbitrary time-varying scene transforms and morph-only source lanes remain open.

## Corrective UsdSkel inbetweens

The SDK resolves each logical source blend shape's weight to a piecewise combination of subshapes. Bounded static authored offsets and optional normal offsets use a common dense or sparse point mapping per logical shape. All inbetween weights must be finite, unique, and distinct from implicit neutral 0 and primary 1. Negative and above-one knots are allowed within the bounded profile. For every logical shape, sort authored/implicit knots, validate cardinalities and use the actual SDK BlendShapeQuery.ComputeSubShapeWeights to resolve native target coefficients. Exclude the neutral target; retain all primary and non-neutral corrective targets as named native additive morphs. For LINEAR source weight curves, insert each strict knot crossing time analytically, including 0 or 1 when they are encountered within intervals with inbetweens. For held interpolation no extra crossing is invented. Keep a separate morph clock, so adding corrective events does not resample skeletal rotations or half scales; receipt records the union of authored and corrective events. Shape event budget is 256 aggregate, at most 64 expanded native targets per mesh, with one million source-point/target and emitted-corner/target entries. Float32 clock collisions refuse explicitly.

The editor exposes the expanded subshape channels and native overrides; it does not yet expose a single reconstructed USD logical driver slider or editable source knot graph. Exact source playback of the tested bounded profile is distinct from complete round-trip authoring. Malformed target relationships, name collisions, absent/duplicate/reserved weights, unsupported authored inbetween attributes and wrong offset counts fail without publication. Blend shape normal maps requiring animated tangent frames remain refused.

## A source-scale bug found during qualification

A mid-key authored scale returned by the genuine USD SDK is a binary16 vector. USD's interpolation implementation rounds each weighted product and the sum, unlike ordinary glTF float interpolation. A mapped/inbetween fixture initially exceeded the 5e-5 oracle bound: at time code 6.750000044703484, position error 2.3965e-4 m and unit-normal error 3.6000e-4. Direct tests against the actual USD attribute confirmed that simply rounding the final linear result is also incorrect. Preserve original authored scale-property clocks (additional joint/morph event times must not introduce rounded intermediate keys), use explicit private sampler extras blackUsdHalfScale with LINEAR, and carry the distinct native interpolator through cooking revision 4. The C++ path computes positive IEEE binary16 nearest/ties-even at each operation and validates exact finite half scale keys. Standard glTF, FBX and prior v1/v2/v3 native containers retain their previous semantics. A forged revision-3 header on a v4 file refuses. v2 and v3 actual prior cooked assets continue to play. A current runtime is required for v4. Source clock float conversion and pathological exact half-quantization thresholds are still bounded precision, not a proof of all real-time half-value transitions for arbitrary source clocks.

## Independent qualification

Genuine public Cesium RiggedSimple and RiggedFigure (CC BY 4.0, [provenance](../tests/assets/interchange_usd_public/README.md)) plus coordinate, eight-influence, combined and direct-morph derivatives are retained. The new mapped/inbetween test derives from the public 19-joint figure, adding an unused twentieth root joint to guarantee a strict 19-of-20 reordered mesh-local palette, four reversed/sparse animation joints, and two logical shapes expanded to six native targets (four inbetweens). Negative, intermediate and above-one knots, overshooting and reversing animated weights, dense and sparse normal/position deltas, and extra fractional events are exercised. Three authored source times become 13 morph event times; 25 total authored/event and midpoint checks for the new fixture. An independent manual piecewise evaluator plus the real SDK's skinning routines validate actual cooked C++ triangle positions and normals.

| Fixture | Time evaluations |
| --- | ---: |
| RiggedSimple | 99 |
| RiggedFigure | 3 |
| FigureZcm | 3 |
| FigureEight | 3 |
| FigureMorph | 5 |
| FigureMappedInbetween | 25 |
| CombinedFlat | 101 |

239 time evaluations in each of Windows, WSL bounded and WSL strict (717 total). Maximum position error across all cases 4.1878e-6 m, unit-normal error 1.8041e-6. New mapped/inbetween fixture max position error 9.9003e-7 m and normal error 5.6251e-7; no tolerance relaxation from the initial failing test. All seven GLBs byte-identical across all routes, six cooked assets exact across platforms; Z-up cm still has the disclosed small floating-point difference. Source-free native playback after source/GLB deletion, immutable registry reimport/rollback, 18 negative source/flag cases, version discriminator test and old explicit baked USD regression all pass. Three prior baked cache hashes unchanged. Windows and WSL selected CPU regression suites passed 36/36 each.

## Real GPU/inspector proof

Actual Windows NVIDIA RTX 4060 Laptop GPU on Vulkan and Direct3D 12: two cases x two APIs x three modes (GPU compute diagnostic readback, resident GPU PBR, CPU PBR) = 12 real render runs, 31 sampled poses each. All four diagnostic readbacks max CPU/GPU component error 2.38419e-7; all six cross-API readback screenshot pairs are byte-identical. Resident PBR verified GPU status, lights and shadows. Worst cross-API resident PBR image difference 2862/614400 pixels (0.466%), max channel difference 66. CPU and resident PBR shadows are separate workloads. All three original FigureMorph Batch 11 vs Batch 12 Vulkan PBR checkpoints are pixel-identical. Real new rig Win32 inspector: morph override, bone-key and normalized weight editing, undo/redo, save/reopen fingerprint verified on both APIs. The earlier corner 64 and several other proof vertices did not change visible pixels on the mapped source; explicit visible corner 128 passes strict weight-edit/reset/undo image restoration on both APIs, without loosening the proof. The exaggerated sparse-target offsets are diagnostic data, not polished art.

[Actual before/after and cross-API rendered comparisons](media/scene-interchange-batch12-native-inbetweens.jpg) | [Machine-readable numerical and render ledger](media/scene-interchange-batch12-results.json) | [Qualification runner](../tests/usd_native_rig_tests.py).

## Commands

~~~sh
python tools/usd_import_bridge.py character.usdz --native-skeleton --all-samples --output rig
black_character_cook cook rig/frame-000000.glb character.bchar --hz 120
black_character_cook inspect-pose character.bchar 0.28125
black_character_player character.bchar --frames 31
black_skin_preview --asset character.bchar --vulkan --gpu-readback --verify proof
black_skin_preview --asset character.bchar --d3d12 --gpu-skin --pbr --editor character.bedit
~~~

Original source stays unchanged; current native import/cook must be used for v4. This is native source-free runtime via the pinned source SDK, not a native C++ USD crate parser. Old v3 files do not automatically acquire the scale convention: reimport source to obtain it. Registry records the expanded event count for native assets.

## Remaining production gates

Next priorities: native morph-only and mixed animated scenes, source logical shape editing, baked-path support for mapped rig/shape semantics, broader material/network and composition features, licensed diverse assets, performance, strict Windows worker and physical Linux graphics, independent clean-machine release. Blender arbitrary modifiers/NLA and strict host, Alembic HDF5/additional schemas and wider streaming qualification remain open. BAP-F004/F005/F006 stay unchecked. Hosted Batch 12 CI pending at publication.

Primary references: [USD skeleton query](https://openusd.org/release/api/class_usd_skel_skeleton_query.html), [UsdSkel schema semantics](https://openusd.org/release/api/_usd_skel__schemas.html), [blend shape query](https://openusd.org/release/api/class_usd_skel_blend_shape_query.html), [OpenUSD interpolation implementation](https://github.com/PixarAnimationStudios/OpenUSD/blob/dev/pxr/base/gf/math.h), [half vector operations](https://github.com/PixarAnimationStudios/OpenUSD/blob/dev/pxr/base/gf/vec3h.h).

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
