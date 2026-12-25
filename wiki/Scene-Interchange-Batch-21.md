# Black Asset Pipeline: Scene Interchange Batch 21

Date: 2026-12-23. Engine only, direct main. **Indexed UsdSkel skin influence rows and inherited morph-only animation qualified within the bounded classicLinear native and baked profile; not unrestricted USD or full production qualification.**

## Engineering implementation

The SDK accepts indexed jointIndices and jointWeights primvars with elementSize indicating the number of influences per point or constant row. The importer validates the raw table, element width 1–8, bounded table row count and exact index cardinality before SDK expansion. An indexed value's index is a row number, not a scalar offset; indices and weights may independently use different tables or unindexed data. The table-index property must be co-located with the effective inherited primvar and consumed by a valid skinning target; orphan index properties, wrong/blocked/animated indices, out-of-range and unauthored-value indices reject transactionally. Raw indices must map to the effective joint palette, raw weights must be finite and normalized (including unused rows), and the native/baked paths retain their existing validated expanded influence and pose checks. No change to native runtime or cooked versions.

Pure and mixed morph-only meshes may inherit the nearest authored skel:animationSource from an ancestor with SkelBindingAPI, including a direct per-mesh overriding animation. Existing nearest-source and SDK cross-check rules apply, including orphan relationship and animation rejection. The meshes still require explicit local shape names/targets, no inherited skeleton/influences and independently editable logical morph controls; shared animation input does not couple local editor overrides. Signed inbetweens, composed transform stacks, multiple materials and rigid siblings retain prior behavior.

Primary references: [OpenUSD SkinningQuery](https://openusd.org/release/api/class_usd_skel_skinning_query.html), [BindingAPI](https://openusd.org/release/api/class_usd_skel_binding_a_p_i.html), [UsdGeom Primvar](https://openusd.org/release/api/class_usd_geom_primvar.html).

## Independent qualification

RootIndexed uses a reversed deduplicated joint-index table with unindexed weights. SplitIndexed uses independent reversed deduplicated index and weight tables with split inherited providers and shared constant influences, and retains hard-edge normals and mapped eight-influence rig. PureInheritedMorph has zero skins and three independently editable morph-only mesh nodes; two share an inherited ancestor animation and the third explicitly overrides a different animation with signed weights. MixedIndexedMorph combines indexed eight-weight/constant-influence deformation with those three morph-only sibling meshes under a separate SkelRoot. Expanded/unindexed and direct-animation controls keep the same scene paths and produce the same native GLB bytes in each OS. The independent helper reconstructs exact row expansion from authored table/index/elementSize and verifies the SDK's actual expanded point influence stream. Source deformation comparisons use independent authored piecewise shape weights, sparse mapped palettes, weighted LBS, world-space transformations, inverse-transpose normals, material parts and winding.

| Fixture | Indexed accesses / OS | Morph-only nodes | Native pose samples / OS | Signed edits / OS | Max position difference (m) | Max normal difference | Baked frames / OS | Cache bytes match OSes? |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| RootIndexed | 2 | 0 | 28 | 6 | 2.16894e-06 | 1.42317e-06 | 16 | True |
| SplitIndexed | 6 | 0 | 28 | 6 | 2.27949e-06 | 1.42317e-06 | 16 | True |
| PureInheritedMorph | 0 | 3 | 33 | 18 | 3.57224e-06 | 1.01569e-06 | 21 | True |
| MixedIndexedMorph | 6 | 3 | 34 | 24 | 5.88526e-06 | 1.67334e-06 | 22 | True |

Across Windows trusted and strict WSL: 28 indexed attribute accesses, 3718 authored index rows, 12 morph-only animation target checks, 246 native pose samples, 108 signed logical edits and 241,848 native triangle corners pass. Maximum native pose error 5.88526e-06 m and normal error 1.67334e-06. All four native GLB and character pairs match between OSes. 150 baked frame samples and 102,744 cache triangle corners exactly match their baked GLB positions and normals on the same platform. Cross-platform baked maximum decoded position and normal differences 0 m and 0. 116 native/baked malformed cases reject transactionally across two OSes, including invalid/negative table index, index count, raw row size, unauthored index, blocked/animated index, orphan property, invalid weight table index/count or unused invalid weight, invalid/empty/ambiguous/wrong-type animation override and orphan animation relationship. Source bytes untouched.

## Real asset registry

The actual scene_asset_editor CLI imports the mixed expanded/direct control, reimports the equivalent indexed/inherited source, and preserves the same asset ID, cooked hash and editor overlay while recording distinct source hashes and immutable revisions. Reimport of an out-of-range weight-table index refuses transactionally and retains the prior active revision. After removal of the source file, rollback and source-free runtime playback pass. Both Windows and strict WSL report identical cooked hashes.

## Native GPU and regression

Sixteen actual Windows RTX 4060 native runs: four fixtures x Vulkan/D3D12 x resident PBR inspector and explicit compute readback. Each renders 31 sampled poses. Eight actual resident inspector tests exercise save/reopen, Undo/Redo, logical morph edits and exact pixel restoration. Six skinned resident tests also exercise bone and vertex-weight edit/reset/undo. The initial mixed fixture default proof and two alternate vertices were not visibly changed, and part 5 was a rigid witness; those attempts were not counted. The successful explicit selection is actual skinned material part 2, vertex 50 on both backends; all assertions remain enabled. Pure morph-only scenes have no bone or joint weight controls. Eight explicit compute readback tests compare actual CPU/GPU outputs, max component error 2.38419e-07; 10/12 paired cross-backend readback images have identical bytes. Six prior inherited attribute and mixed/morph scenes per OS preserve their prior GLB, character and baked cache hashes. The new rig and registry test is included in hosted SDK CI.

![Actual native Vulkan and Direct3D 12 pose checkpoints](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch21-indexed-morph-playback.jpg)

![Actual rig-render close crops, nearest-neighbor enlargement](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch21-indexed-morph-close.jpg)

[Structured numeric evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch21-results.json)

## Scope and next gate

This closes the tested indexed static influence and inherited morph-only animation lane. Additional skinning methods (DQS), morph-only geometry with inherited skeletons, animated source normals in editable rigs, broader USD composition/material networks, strict Windows isolation, physical Linux hardware GPU and clean release-machine qualification still require independent tests. Blender and Alembic production scopes are unchanged. BAP-F004/F005/F006 remain unchecked. Exact-batch hosted CI pending at publication.

**Follow-up:** [Batch 22](Scene-Interchange-Batch-22.md) qualifies the bounded DQS lanes.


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
