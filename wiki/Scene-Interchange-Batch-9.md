# Black Asset Pipeline: Scene interchange Batch 9 - explicit USD skeletal animation bake

2026-12-23 | Engine-only continuation of [Batch 8 final bounded qualification](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md). All three Batch 8 hosted workflows completed green. The USD skeletal blocker is now partially closed with a real, explicit animation-to-cache path; full native editable skeletal import and broader product gates remain open.

## 1. Design and trust boundary

The pinned OpenUSD 26.11 SDK resolves the authored local Skeleton, SkelAnimation and Mesh binding through UsdSkelCache, gets actual animated joint transforms, and performs linear blend skinning (LBS). Geometry is transformed from skeleton space to world space exactly once. Bind, rest, evaluated matrices, topology, ordered joints, quaternions, scale, array lengths, joint-index bounds and normalized weights are checked. Normals use the SDK inverse-transposed bind/joint transforms and the skeleton world normal transform, not the unposed mesh normal. Triangles-only LBS avoids silently triangulating a bent nonplanar n-gon after deformation.

Supported bounded profile: explicit classicLinear, direct local skeleton and animation-source relationships, full matching joint order, up to 256 joints and eight influences per point, vertex/constant influence interpolation, vertex/varying authored normals (or reconstructed flat normals when omitted), no sparse remap, no nested roots, no blend shapes, no dual quaternion, no animated weights, no arbitrary nonmesh binding, mirrored/singular skeletal transforms refused. Ordinary geometry/material/composition validation still applies. Existing 64-frame and decoded/output budgets are unchanged. Static bridge remains unchanged unless the authoring user explicitly selects the skeletal flag; malformed or unsupported states refuse rather than publishing a rest-pose approximation.

The new profile is **baked geometry cache**: no native editable joint hierarchy, direct USD rig runtime, animation-state graph on USD joints, or GPU skeletal evaluation claim. The engine's existing native .bgcache plays these independently validated SDK snapshots without SDK or source. Material handling is the existing supported PreviewSurface workflow. No broadening of OS privileges or default trust policy.

## 2. Usage and resampling

```sh
python tools/usd_import_bridge.py character.usdz --bake-skeleton --all-samples --output snapshots
python tools/usd_import_bridge.py character.usdz --bake-skeleton --all-samples --bake-step 1 --output samples24
python tools/cook_geometry_cache.py samples24/manifest.json --cache-exe ./black_geometry_cache --output character.bgcache
./black_geometry_cache stream-play character.bgcache
```

With --time, the SDK evaluates an exact requested time code, including fractional and interpolated authored joint times. --all-samples without a step takes the bounded union of authored keys. --bake-step adds regular sample points in USD time codes (not seconds) without dropping authored events. For a 24 time-code-per-second stage, step 1 yields 24 samples per second; a finer step is refused if the union exceeds 64 frames. Runtime default remains exact authored/previous sample hold; resampling is not a claim of exact continuous native skeletal interpolation.

Explicit route metadata in the manifest and cook receipt declares usdskel-lbs-baked, and the optional resampling step. The scene registry accepts --bake-skeleton and optional --bake-step with --all-samples, retains the recipe and records the deformation receipt. Existing registry records remain compatible. Reimport does not change stable asset identity; rollback restores prior cooked bytes and works without the source. Strict Linux single-file or closed USDZ worker copies the dedicated module into private staging, still uses fail-closed Landlock/seccomp. Windows ordinary worker remains bounded, not full filesystem/network containment.

Official primary references: [OpenUSD UsdSkel API introduction](https://openusd.org/release/api/_usd_skel__a_p_i__intro.html), [schema and skeleton-space transform semantics](https://openusd.org/release/api/_usd_skel__schemas.html), [skinning query](https://openusd.org/release/api/class_usd_skel_skinning_query.html), [skinning/normal implementation](https://openusd.org/release/api/group___usd_skel___skinning_utils.html).

## 3. Independent acceptance

Two independent, unchanged [ASWF USD Working Group public fixtures](../tests/assets/interchange_usd_public/README.md) (Cesium, CC BY 4.0) were formerly specifically refused. They still refuse in default non-skeletal mode; opt-in now positively converts both through actual SDK and native cache, not mocks. RiggedSimple has two joints and 50 authored poses; RiggedFigure has nineteen joints and two authored poses, or 31 evaluated poses with explicit step 1. The independent Python LBS oracle calculates bind-inverse times posed joint transforms and weighted bind-space/normal transforms without using ComputeSkinnedPoints or SkinNormals from the bridge. All emitted GLB samples and the actual native cooked vertex/normal streams were compared. Exact animated subframes 25.5 and 15.0 were measured separately. No data loss hidden as success.

| Actual asset and lane | Baked frames | Native max position error (m) | Native max normal error |
| --- | ---: | ---: | ---: |
| RiggedSimple authored | 50 | 4.82e-7 | 1.14e-7 |
| RiggedFigure authored | 2 | 1.20e-7 | 8.42e-8 |
| RiggedFigure uniform step 1 | 31 | 1.77e-7 | 1.45e-7 |

All three cooked cache digests match byte-for-byte on Windows, WSL bounded and WSL strict. Actual source-free stream playback produces 49, 2 and 31 distinct position hashes respectively. The independently authored 2-root local composition is also qualified on the bounded-worker lane with 51 samples (two separate deforming meshes; strict single-file policy does not silently permit loose dependencies). Invalid index, weight, method, missing binding, blend-shape attribute, resampling budget and default-mode refusal are deliberate tests; no output, unchanged source. Registry skeletal recipe, genuine reimport and source-free rollback pass. [Test runner](../tests/usd_skeletal_bake_tests.py).

Native Windows Vulkan/D3D12 render proof: RiggedSimple three checkpoints each backend, and RiggedFigure all 31 resampled poses each backend with 31 distinct images. These are native CPU cache decode + GPU raster captures, not live GPU joint deformation. Cross-API image comparison is not byte-identical: 34 matched checkpoints, maximum 3040 of 614,400 differing pixels (0.495%), peak channel delta 76. Geometry/cache hashes and independent numerical deformation agree; do not claim perfect raster parity. [Actual native pose comparison](../docs/media/scene-interchange-batch9-skeletal-poses.jpg), [exact hashes, numeric errors and per-API image comparison ledger](../docs/media/scene-interchange-batch9-results.json).

The prior default-mode 35 USD bridge/supervisor tests, 12 editor unit tests, three real existing editor cycles and independent public corpus regression remain qualified separately; new skeptical cases are added to hosted scene CI. Exact Batch 9 hosted results pending at publication.

## 4. Remaining production gates

U-05 now has an explicit supported LBS geometry-bake alternative, including genuine public animated rigs, strict closed packages, per-frame numerical oracles and bounded resampling. Native rig import into .bchar with editable joints, general blend shapes/DQS/sparse or retargeted joints, changing topology/visibility, broader material graphs and standalone native C++ source parsing remain separate gates. Blender and Alembic production rows retain Batch 8 scope. Physical Linux GPU, broad security and full editor UI remain open. No full-format production-ready checkbox from this bounded positive lane.

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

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
