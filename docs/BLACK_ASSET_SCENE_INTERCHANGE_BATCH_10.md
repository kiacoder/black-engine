# Black Asset Pipeline: Scene interchange Batch 10 - editable USD skeletal rigs

2026-12-23 | Engine-only continuation of [Batch 9 explicit skeletal bake](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md). Batch 9's Windows, Linux and scene interchange hosted workflows all passed. Batch 10 implements a distinct native character path; broader BAP-F004/F005/F006 production gates remain open.

## 1. Native character route

The optional pinned OpenUSD 26.11 SDK resolves the same checked classicLinear bindings as the bake lane, but does **not** export posed vertex snapshots. Instead it emits one actual glTF 2.0 binary asset with the authored skeleton joint hierarchy, bind inverse matrices, joint-local TRS animation channels, native four/eight-slot joint indices and weights, material partitions, normals, UVs and vertex colors. The existing native C++ character cooker stores those tracks and editable palettes in .bchar v2. The runtime has no source or USD SDK dependency. This is native *runtime* and editor support through an explicit external SDK source route, not a native C++ USD crate parser.

Coordinate contract: USD row-vector skeleton-space points are transformed by the authored geometry bind matrix exactly once. Native coordinates use C, the Y-up meter conversion (Z-up source maps x,z,-y). Local, inverse-bind and root transforms use C^-1 M C; the quaternion imaginary vector is rotated by the basis and scale axes permuted. A static parent carries the skeleton's authored world transform. Mesh node identity prevents double world transforms. Rest decomposition must reconstruct authored rest matrices within the numerical bound; singular, mirrored and nonrepresentable rest transforms are refused. Positive finite animation scales, full joint-order mapping, normalized influences and bounded matrices/clocks are checked. Up to 256 joints per supported skeleton, eight influences per point, 32 skeletons, 128 meshes, 64 union time codes and prior geometry/output budgets apply.

Keys are evaluated from the SDK at the composed union of authored TRS sample clocks and authored range endpoints; animation seconds start at zero while source time codes are recorded separately. Float32 timing conversion must retain strict ordering. Quaternion signs are made continuous for shortest-path interpolation. Native glTF curves are preserved by the cooker. This lane is limited to static non-skeletal scene attributes and bounded direct bindings; no sparse/custom joint mapping, blend shapes, dual quaternion skinning, animated mesh topology/visibility, arbitrary time-varying xforms or nonlocal bindings are accepted.

### Normal policy: a measured fidelity boundary

OpenUSD's classical SDK normal lane weights individual inverse-transposed joint matrices. Black Engine's existing glTF/native CPU and GPU deformers use the inverse transpose of the blended affine. The math is not identical for nontrivial blends; the native receipt explicitly declares **inverse-transpose-blended-affine**. Independent checks evaluate both conventions. Native normal errors are below the numerical tolerance against the engine's mathematical convention. The measured absolute unit-normal difference from the SDK convention reaches 0.03486 (about two degrees), not machine-precision equality. Use the existing explicit Batch 9 bake lane when exact SDK-evaluated normals are needed. Do not silently downgrade an editable rig to a cache or mark source-normal fidelity complete.

## 2. User-facing commands

~~~sh
python tools/usd_import_bridge.py character.usdz --native-skeleton --all-samples --output rig
black_character_cook cook rig/frame-000000.glb character.bchar --hz 120
black_character_cook inspect character.bchar
black_character_cook inspect-pose character.bchar 0.625
black_character_player character.bchar --frames 31
black_skin_preview --asset character.bchar --vulkan --gpu-skin --pbr --editor character.bedit
~~~

Registry provides transactional import directly to .bchar, immutable source/recipe/revision fingerprints, overlay .bedit bound to cooked SHA, reimport with stable asset identity and source-free rollback. Use a separate registry directory, not inside the source project.

~~~sh
python tools/scene_asset_editor.py --store ./asset-library import hero --project-root ./source-project --source character.usdz --native-skeleton --all-samples --trusted-local-project --cook ./black_character_cook --player ./black_character_player
~~~

The strict Linux single-file/closed-package source worker is separate from the native cooker, copies the native conversion module privately, retains fail-closed Landlock/seccomp and checks exact manifest/artifact and dependency hashes. --native-skeleton and --bake-skeleton are mutually exclusive; the geometry-cache cooker rejects native-rig receipts. Windows bounded SDK worker is not an OS-level security sandbox. Source files stay read-only and no source scripts run.

## 3. Independent numerical and real-render matrices

[Unmodified public RiggedSimple and RiggedFigure](../tests/assets/interchange_usd_public/README.md) (Cesium CC BY 4.0) plus derived test-only coordinate/weight/composition variants are converted with the genuine SDK, cooked, and then numerically tested through the actual C++ inspect-pose command. The independent oracle calculates bind-inverse times posed joint transforms and weighted bind-space points, separately evaluating native and SDK normal conventions. It compares indexed triangle corners, not only bounding boxes or screenshots. Every authored key and each adjacent midpoint is checked. Five cases, 209 time evaluations per platform lane (including 101 times with two independent palettes); all source and GLB files are removed before native CPU playback. Windows, WSL bounded and WSL strict lanes qualify.

| Fixture | Palettes | Times checked | Design check |
| --- | --- | ---: | --- |
| RiggedSimple | 2 joints | 99 | two-joint motion, nonzero USD start time |
| RiggedFigure | 19 joints | 3 | source interpolation and hierarchical rig |
| FigureZcm | 19 joints | 3 | Z-up centimeter conversion |
| FigureEight | 19 joints | 3 | genuine eight distinct nonzero influences, nonuniform animated scale |
| CombinedFlat | 2 + 19 joints | 101 | flattened composition, independent skeleton clocks, authored root placement |

Across all 209 evaluated times per route, maximum native position error is 4.188e-6 m (4.2 micrometers) including the authored fourfold scaled combined rig; maximum native normal error is 1.805e-6. All five generated GLBs are byte-identical across the three platform routes; four cooked cases are byte-identical, with the disclosed Z-up centimeter one-ULP difference.

Detailed per-platform position/normal errors, artifact SHA256, sizes, and rendered comparison values are in [results ledger](media/scene-interchange-batch10-results.json). The original public pair and eight-influence derivative cooked identically across Windows and WSL; GLB bytes match even for Z-up centimeters, but the latter cooked assets differ in four payload bytes plus CRC (one-ULP floating-point differences). This is disclosed, not treated as identical native package bytes. Calculated position and normal outputs are within the numerical acceptance thresholds across platforms. Independently generated flattened USD text can have differing source digests because of exporter provenance.

Malformed index, weight, dualQuaternion, animated points and conflicting explicit flags are rejected without publishing an artifact. Real registry import/reimport/rollback passes on all three lanes. The existing Batch 9 bake hashes remain unchanged on Windows regression. [Native test runner](../tests/usd_native_rig_tests.py) is added to hosted scene qualification.

### Physical graphics and actual editor

Native RTX 4060 Laptop GPU on Windows: Vulkan and Direct3D 12, 4 rig cases, twice per API (compute readback and GPU-resident PBR). 31 poses per run, actual GPU readback comparison against the native CPU deformation at three checkpoints. PBR path confirms GPU status, lighting and shadow draw calls; CPU PBR path also tested for the two original rigs. The independent palettes case renders both authored characters in one scene. Across four fixtures and both APIs, readback maximum absolute CPU/GPU error is 9.537e-7. Eleven of twelve paired readback images are exact; the remaining pair differs at one pixel by one channel level. Resident PBR cross-API pairs differ by at most 2,895 of 614,400 pixels (0.471%), peak channel delta 65. The numerical and visual claims are kept separate. Readback/RHI raster comparison and resident PBR comparison are recorded separately because the ordinary CPU PBR preview and resident GPU path do not use identical shadow work. [Actual native screenshots](media/scene-interchange-batch10-native-rigs.jpg).

Native Win32 character inspector now verifies rigs without morphs. Actual application controls edit bone keys and vertex weights, undo/redo and save/reopen .bedit; GPU render proof requires the edited pixels to change and undo to restore them byte-exact. The cylinder uses corner 0; the humanoid initially had no visible change at corner 0 but proves the same operation on a visible corner 64 through the explicit verification vertex option. Both rigs pass on both APIs. The original strict morph proof is retained. Physical Linux GPU is still not qualified. Selected native CPU regression suites passed 36/36 on Windows and WSL; Windows bridge/supervisor, old skeletal bake, and 12 editor regression tests passed as well. Hosted Batch 10 runs are pending at publication.

## 4. Release boundary and next priorities

The supported editable native USD LBS profile is implemented and independently qualified, but all three broad production rows remain open. Subsequent work should close native/source normal convention parity (CPU + GPU + renderer + serialization), sparse joint remaps and morphs, arbitrary scene/material/visibility/topology and composition features, wider authoring/editor workflows and licensed asset corpus, clean-machine release, strict Windows isolation, and physical Linux graphics. Blender 5.2.2/5.3.0 and Alembic Ogawa scope is unchanged this batch; strict Blender startup and Alembic HDF5/additional schemas remain substantive gaps. Do not mark BAP-F004/F005/F006 complete from this bounded result.

Primary references: [OpenUSD skeleton-space semantics](https://openusd.org/release/api/_usd_skel__intro.html), [joint query API](https://openusd.org/release/api/class_usd_skel_skeleton_query.html), [joint transform utilities](https://openusd.org/release/api/group___usd_skel___joint_transform_utils.html), [UsdSkel best practices](https://openusd.org/release/api/_usd_skel__best_practices.html), [glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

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
