# Black Asset Pipeline: Scene Interchange Batch 13

Date: 2026-12-23. Engine-only change, direct main. **Verified bounded native OpenUSD morph-only and mixed animated scene profile; not a production-ready full-format declaration.** Batch 12 hosted Windows, Linux GCC/Clang, and scene SDK CI all passed.

## Why this batch matters

Previously native USD animation required a source skeleton, even when the asset only needed deformation shapes, and animated rigid siblings could not travel in the same native package. The new explicit native route preserves real scene components without manufacturing joints in the source representation or converting animated objects into baked mesh snapshots.

## Source and runtime contract

- Explicit native mode uses the OpenUSD 26.11 SDK. A morph-only mesh inside a SkelRoot has direct animationSource, authored blend shape names and targets, and a valid skinning query without joint influences, authored skeleton or geomBind data. Standalone shape animation must not carry orphan joint channels.
- Dense and sparse POSITION/NORMAL deltas and corrective in-between targets share the existing checked native representation. A pure morph asset emits zero glTF skins; mixed sources retain actual skeleton palettes. Static transforms are applied once; animated unskinned geometry remains local and is moved by the native node hierarchy. Authored normals are mandatory for shapes.
- Canonical ordered, non-inverse translate/orient/scale float or double xform ops become native animation channels with original independent sample clocks, explicit endpoints and quaternion hemisphere continuity. Shared ancestor nodes are not duplicated for sibling meshes. Axis and meter conversion occurs in the exported basis.
- Fail closed: orphan animated Xforms, animated ancestry of skin/skeleton, resetXformStack, pivots, inverse/half/noncanonical animated ops, singular or mirrored animated ancestry, malformed bindings, and legacy baked morph-only requests are not silently accepted.
- Native cooked playback does not need source USD or intermediate GLB. The GPU diagnostic uses a temporary one-weight adapter only for unskinned parts, supplying actual sampled geometryWorld and morph deltas to GPU compute. The resident PBR renderer retains its normal skin/morph path. No synthetic source skeleton is serialized for pure morphs.
- Win32 inspector adds explicit morph-render regression: edit an authored override, clear it, undo clearing, and require pixel restoration at the same clock. Existing skeletal bone/key and normalized skin-weight proofs remain intact.

## Independent numerical and real-render evidence

| Fixture | Native skins | Parts | Sample times per route | Max position error (m, across routes) | Max unit-normal error |
| --- | ---: | ---: | ---: | ---: | ---: |
| MorphOnly | 0 | 1 | 47 | 7.91261829e-08 | 5.00929663e-08 |
| MixedScene | 1 | 4 | 49 | 3.42038791e-06 | 2.65051975e-06 |
| MixedZcm | 1 | 4 | 49 | 3.42777076e-08 | 2.65051975e-06 |

MorphOnly: actual SDK-authored cube, two logical shapes and one corrective target, nonuniform static parent, reversed animation token order. MixedScene: public Cesium RiggedFigure fixture (CC BY 4.0), 19-joint rig, independently moving morph object and nested animated rigid prop hierarchy with shared parents; 876 emitted vertices, four parts. MixedZcm: source authored in Z-up centimeters. The oracle evaluates SDK world transforms, independently calculated piecewise morph deltas and skin data, and indexed native CPU geometry/normals at authored events and intervals, not a second invocation of the importer. 145 time samples per route (Windows trusted, WSL trusted, WSL strict), 435 total. All three intermediate GLBs are byte-identical across routes. MorphOnly and MixedScene cooked packages match byte-for-byte; MixedZcm cooked bytes differ across Windows/Linux, with numerical parity passing tolerance.

Registry gates: strict and trusted import, stable asset UUID on changed-source reimport, distinct revision, saved trust recipe, rollback and source-free runtime, including deletion of test source and GLB in the isolated fixture directories. Seven targeted negative cases cover animated skin ancestry, pivot, orphan rigid node, invalid morph binding, orphan joint animation, legacy baked morph and reset stack. Legacy native rig and baked USD suites passed on Windows. Selected portable CPU suites: Windows 36/36; WSL 36/36.

Physical GPU: NVIDIA GeForce RTX 4060 Laptop GPU on Windows, Vulkan and Direct3D 12. Three fixtures x two backends x CPU, GPU-readback and resident GPU modes = 18 native runs, 31 sampled poses each. Maximum measured CPU/GPU component difference 2.38419e-7. Resident PBR includes real lighting/shadow draws and verified GPU status; mixed scene has four resident meshes and 876 vertices. Four actual inspector runs (MorphOnly and MixedScene on both APIs) passed metadata, available edits, Undo/Redo, Save/Open, and exact morph pixel restoration; MixedScene also passed weight edit/reset/undo proof. Across 27 paired backend screenshots, 10 are byte-pixel identical; largest individual channel difference 37/255. These are raster comparison measurements, not a claim of exact cross-API rendering.

![Actual native Vulkan and D3D12 sampled PBR scenes](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch13-native-mixed.jpg)

[Structured numerical, legacy and image comparison evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch13-results.json)

## Reproduction and CI

The new tests/usd_mixed_native_tests.py uses real SDK sources, the bridge, native cooker, independent pose inspector and asset registry. The scene-interchange workflow invokes the same suite. Existing Windows/Linux builds remain in CI. The hosted Batch 13 run is pending at publication; local numerical and native GPU evidence is recorded separately.

## Boundaries and next gate

No full USD composition or shader coverage, no full logical morph-driver authoring or baked-mapped-rig-plus-shape parity, no arbitrary transform stacks or skeletal ancestry animation, no general rigid-only scene animation claim. Blender and Alembic qualifications are unchanged. Strict Windows isolation, physical Linux hardware Vulkan GPU, larger independent DCC corpus, release-machine qualification and F004-F006 production decisions remain open.

Next: logical morph-driver preservation and editable in-between mapping; baked/native parity for mapped rig plus shape, then broader independent scene and release evidence.

Primary references: [UsdSkel schemas](https://openusd.org/release/api/_usd_skel__schemas.html), [UsdSkel introduction](https://openusd.org/release/api/_usd_skel__intro.html), [UsdGeomXformable](https://openusd.org/release/api/class_usd_geom_xformable.html), [USD Xformable guide](https://openusd.org/release/user_guides/schemas/usdGeom/Xformable.html).

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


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
