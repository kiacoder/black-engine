# Black Asset Pipeline: Scene interchange Batch 8 - final qualification and release boundary

2026-12-23 | Engine-only continuation of [Batch 7](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

**Conclusion:** the bounded trusted authoring and source-free runtime profiles have extensive real evidence. The overall six-extension production-ready gate is **not passed**. Do not equate finishing eight planned work batches with supporting all vendor semantics or all platform/security requirements. The unsupported inputs below are observed, reproducible blockers. BAP-F004/005/006 remain unchecked. Keep the prior five essential importer completions separate.

## 1. Independent workload and six-source comparison

A new deterministic workload was authored through actual Blender 5.3.0 (build 02f0899d78e3) from the independently authored Cesium Khronos Box (2017, CC BY 4.0), repeated with 32 different affine transforms, plus four original densely tessellated grid surfaces. Geometry is 36 objects and 33,152 triangles. This is a fixed medium-sized test, not a city-scale benchmark. Source-specific original DCC outputs and world bounds were exported independently from the engine. [Fixture attribution and checked-in five SDK source containers](../tests/assets/scene_interchange_release/README.md); the raw .blend remains a local genuine source, reproducible by the generator. [Generator](../tests/scene_interchange_release_generate.py) and [cross-format native acceptance](../tests/scene_interchange_release_tests.py).

All six extensions converted three times each on Windows and WSL (36 positive conversions total). In each run the source copy was removed before native validation/playback. All corresponding per-extension cooked SHA256 values match across Windows and WSL and across repeated conversions; WSL strict USDZ and Alembic additionally produce the exact same bytes as trusted routes on this source. Direct native .bchar inspect-world reads the cooked rest pose, reports finite per-part world bounds and triangle counts, and has an independent public unit-cube and truncated-file refusal test.

A discovered DCC export-order difference is important: four independently exported USD containers enumerate root children in different orders, giving different raw cache byte streams and transient node indices. The complete 36 per-authored-path mesh/material payloads match byte-for-byte across the four exports (verified separately from bounds). Do not report this as four identical entire archive hashes, and do not reorder the authored source silently. Equivalent stable geometry is verified by authored identity. The first overly strict whole-cache assertion failed for this reason; the corrected oracle checks all 36 exact payloads with independently verified world bounds, not merely a weaker aggregate.

| Source | Windows p50 import ms | WSL p50 import ms | Max world-bound error m | Cooked SHA prefix |
|---|---:|---:|---:|---|
| .usd | 4430.7 | 2819.8 | 3.81e-06 | `45c071558057` |
| .usda | 4396.2 | 2924.8 | 3.81e-06 | `55cccc713b30` |
| .usdc | 4340.0 | 2842.8 | 3.81e-06 | `bdaa32fed9c5` |
| .usdz | 4424.5 | 2885.4 | 3.81e-06 | `65f02903f26b` |
| .abc | 50.0 | 23.5 | 3.81e-06 | `fd0c3b156630` |
| .blend | 1319.1 | 852.9 | 9.5e-07 | `1e9656ff3d7e` |


Timing is three end-to-end wall-clock samples per format on THINKCOCO (authoring worker, cook, validation, process overhead; concurrent Windows/WSL qualification caused contention). It is not a GPU frame-time benchmark or a production performance SLA. The larger previous 64 MiB disk-backed streaming memory evidence remains applicable only to its measured workload; no new p99 or universal scale claim.

## 2. External public corpus and honest refusals

The pinned [ASWF USD Working Group test corpus](../tests/assets/interchange_usd_public/README.md) expands from 3 to 6 independent original files, preserving source-specific licenses and SHA256. Two accepted animated assets continue to match their direct SDK bounds/sampling oracle. Four intentional bounded refusals pass on each OS, including new InterpolationTest (EXIF/XMP/other JPEG APP metadata not supported) and RiggedSimple/RiggedFigure (USD skel animation relationships not supported). These assets are not supported just because refusal tests pass.

The actual upstream Alembic 1.8.13 archive's prman testdata cube.abc and xforms.abc contain HDF5 headers. Both refused with the exact native Ogawa-only message, and repeat attempts with an existing destination preserved bytes; no partial cache. [Boundary test](../tests/alembic_upstream_boundary_tests.py). There is no HDF5 support claim. Batch 6's malformed source, resource bounds, strict Linux worker and explicit Windows/Blender strict limitations remain in force.

## 2a. Fresh offline package, graphics and license audit

Rebuilt/extracted 19-cooked-asset release packages, including the three new warehouse runtime lanes. Windows native Vulkan/D3D12 ordinary PBR CPU/GPU and streaming paths passed 86/86 checks; WSL Linux CPU passed 28/28. All 19 asset SHA256 values identical across packages; no raw Blender, Alembic or USD source included. Both manifests now include libjpeg-turbo license plus IJG notice, ufbx notice and the newly adapted Cesium Box CC BY attribution, in addition to prior engine and Alembic/Imath notices. There are eight license/provenance entries in each package. Source-free archived runtime checks include actual format refusal and unchanged extracted manifest. [Portable package runner](../tests/scene_interchange_release_package.py).

36/36 selected native asset/cook/runtime CPU regressions per OS passed. Other test binaries not built in these specialized cached local builds were not claimed as executed (5 Windows and 6 WSL, unrelated renderer/platform targets); the full previous hosted workflows completed green.

[Native six-view comparison](../docs/media/scene-interchange-batch8-native-comparison.jpg). USD and Alembic are geometry lanes using fallback materials; Blender is authored PBR, so cross-format image equality is not claimed. Measure within each lane per API; raw comparison counts and exact results are in the ledger. Runtime log records actual 36-mesh GPU-resident scene and CPU cache decoding plus p50/p95 submission metrics for Blender static preview; no p99 or GPU decode claim.

## 3. Qualification gate disposition

Pass below always means only the tested declared profile. Partial or open means broader production requirement not demonstrated.

| Gate | Bounded evidence | Missing for broader production |
|---|---|---|
| U-01 | PASS: four containers; independent exact per-path payloads and existing malformed containers | Additional container/schema variants beyond declared scope |
| U-02 | PARTIAL: local layer/reference/payload/offset/variant support | General composition/resolvers, additional arcs, strict dependency graph handling |
| U-03 | PARTIAL: reflected/nonuniform affine mesh and multi-part geometry | General instances, changing visibility/topology/subdivision/geometry schemas |
| U-04 | PARTIAL: supported PreviewSurface/pinned PNG/JPEG and material oracles | General shader networks, ICC/EXIF/XMP metadata, independent public material refusals |
| U-05 | PARTIAL: actual authored animation clocks and source-free seek | USD skel and changing topology; RiggedSimple/RiggedFigure explicitly refuse |
| U-06 | PARTIAL: bounded SDK bridge, registry, strict Linux single-file or closed USDZ | Native C++ source path, Windows strict, complete asset editor |
| B-01 | PASS for exact Blender 5.2.2 LTS/5.3.0 stable raw/compressed trusted host profiles | Arbitrary Blender versions and unsupported file/container profiles |
| B-02/B-03 | PARTIAL: evaluated modifiers/transform geometry, packed supported PBR | Arbitrary modifiers and graphs, external resources and scene schema |
| B-04 | PARTIAL: independent rigs, native animated/rigid playback | Arbitrary shapes/NLA/deformers/animation semantics |
| B-05 | PARTIAL: source preflight, suspended Windows job, bounded local worker | Full strict Blender source startup, strict Windows, broader linked assets |
| B-06 | PARTIAL: source-free runtime and stable reimport/rollback, editor handoff | Full cross-platform native editor UI and source editing |
| A-01 | PASS declared exact 1.8.13 native Ogawa SDK; two HDF5 refusals | HDF5 storage unimplemented |
| A-02/A-03 | PARTIAL: polygon/face sets, changing topology/visibility, independent clocks and real DCC oracles | Additional schemas including curves/points/camera/subdivision and other material data |
| A-04 | PARTIAL: exact/hold, bounded streaming reader and prior large-cache test | Full streaming writer and large arbitrary cache workloads |
| A-05 | PARTIAL: malformed corpus, bounded adapter and strict Linux cook | Full parser fuzzing and Windows strict/security matrix |
| G-01/G-02 | PASS bounded independent source/world/pixel oracles and transactional failure | Representative broadened production-scale corpus |
| G-03 | PARTIAL: qualified strict Linux USDZ/native ABC; trusted Blender bounded workers | Broader OS confinement, dependency/security review, one moderate authoring-side Pillow advisory remains |
| G-04 | PASS scoped source-free native packaging/playback | Clean retail OS/driver diversity |
| G-05 | PARTIAL: native Windows Vulkan/D3D12 raster and WSL/headless CPU | Physical Linux GPU, p99 and broad measured performance/memory matrix |
| G-06 | PARTIAL: CLI, clear route and registry identity/reimport/rollback | Full editor integration and operations across platforms |
| G-07 | Batch 7 all three hosted workflows green; Batch 8 new CI pending | Broader gates above and completed exact-revision hosted confirmation |

## 4. Follow-through

Required next work, not a blanket indefinite rewrite: prioritize USD skeletal animation and visibility/topology/material production coverage; Blender trusted semantics and actual host isolation; Alembic additional schemas and explicit HDF5/streaming writer decision; then cross-platform native editor and physical Linux graphics/clean-machine qualification. Keep narrow, measurable gates for each item. A supported bounded authoring route is usable for compatible files now; arbitrary external project files require refusal or a separately qualified conversion route. Always keep original input intact and verify cooked replay.

[Machine-readable ledger](../docs/media/scene-interchange-batch8-results.json).

## Follow-up

All three Batch 8 hosted workflows passed on cc34aa5. Batch 9 adds explicit LBS-baked USD animation for the two previously refused public rigs while default refusal remains intact. See [Batch 9](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md); full native skeletal and other production gates are still open.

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

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).
