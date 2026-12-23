# Black Asset Pipeline: Scene Interchange Batch 22

Date: 2026-12-23. Engine only, direct main. **Native rigid dual-quaternion skinning and explicit SDK-baked positive-affine DQS qualified. Native nonrigid DQS remains outside this lane.**

## Engineering implementation

DQS is a per-deformable-mesh policy: two meshes bound to the same skeleton can choose classicLinear or dualQuaternion independently. USD import propagates that distinction in a private GLB primitive extra and native .bchar v6. Ordinary LBS continues to emit the earlier versions; v1–v5 files remain readable. The explicit SDK bake route honors authored classicLinear or dualQuaternion, including mapped influence rows, hard-edge indexed corner normals, morph offsets and joint scale/shear in the positive-affine bounded SDK lane. The cache manifest identifies DQS-containing snapshots using usdskel-dqs-baked. The source-editable native route accepts proper rigid joint/inverse-bind and skeleton lineage matrices; unit rest/animated bone scales are required. Nonrigid native DQS is refused rather than approximated as rotation-only or silently switched to LBS; use the explicit source bake route.

The engine converts proper rigid row-vector palette matrices to real and dual quaternion pairs, sign-aligns each influence to the heaviest-weight joint (first on a tie), blends and normalizes, and extracts the corresponding rigid transform. Native CPU, synchronous GPU compute and resident PBR/Scene raster deformation share the per-mesh policy and accept four or eight influences. Morphs are applied before skinning. The native DQS palette budget is 256 joints. Translation and rotation are checked for finite ranges; nonrigid palette inputs fail transactionally.

A real failure during imported GPU playback exposed sign disagreement near a 180-degree relative joint rotation. The CPU and GPU had used differing dot precision for hemisphere selection at a nearly orthogonal pair. Now the CPU computes a bounded pairwise sign bitmask from the same packed float quaternions using double dot products and transmits this with the palette; GPU shaders use those exact decisions. The mask is at most 8 KiB for 256 joints and avoids per-vertex CPU preprocessing. The resident PBR bounds are conservatively expanded by the morphed bind radius plus eight times maximum joint translation. Since alignment to the heaviest positive influence gives a lower bound on blend norm, this encloses normalized DQS screw translation, unlike simply using the LBS union of joint AABBs. Native Vulkan's embedded SPIR-V regenerated from both canonical GLSL sources, validated and checked byte-for-byte using the pinned compiler; D3D12 HLSL uses the analogous shader.

Primary sources: [OpenUSD skinning implementations](https://openusd.org/dev/api/group___usd_skel___skinning_utils.html), [OpenUSD implementation source](https://github.com/PixarAnimationStudios/OpenUSD/blob/release/pxr/usd/usdSkel/utils.cpp).

## Independent qualification

Two authored SDK scenes share a single eight-joint skeleton with two meshes, one DQS and one LBS. Fixtures include reordered local palette, four or eight nonnegative influences, affine geometry bind, indexed face-varying authored normals, independent signed/inbetween point morph and moving rigid skeletal root. The second fixture adds nonuniform joint scale and is accepted only via explicit SDK baking. SDK DQS point/normal functions consume independently calculated inverse-bind and source pose matrices; an additional independent Gf dual quaternion reference for rigid deformation reconstructs transforms on the same heaviest-weight hemisphere. The DQS deformation demonstrably differs from LBS by over 1 m at the largest corner discrepancy in this rig.

Windows trusted and strict WSL compare 102 native pose samples, 12 signed edits, 8,208 native triangle corners, and 84 baked frame samples/6,048 baked triangle corners. Native maximum position/normal errors 3.19356e-07 m / 2.7229e-07. Every decoded cache corner exactly matches its baked GLB. The native and baked hashes differ between platforms for this fixture; independent numeric audits confirm max cross-platform native position/normal differences 3e-08 m / 6e-08, and baked position difference 1.98247e-07 m, with equal topology/material bytes/UV/color/timeline. Do not claim cross-platform byte identity. 24 malformed native and baked cases rejected across both OSes, plus both affine native refusals. Real registry imports a rigid editable asset, rejects a native nonrigid reimport with prior active revision retained, imports the affine SDK-baked source separately and verifies source-free CPU playback of both products.

## Actual GPU evidence and compatibility

Two backends x native compute-readback and resident PBR inspector: four real native GPU runs on RTX 4060 Laptop GPU. Native max CPU/GPU component difference 2.68221e-07; both backends also independently test three synthetic eight-influence DQS poses, nonrigid CPU/GPU rejection without output mutation, and previous LBS/mirrored tangent/invalid-input tests. Two actual native PBR inspector controls pass save/reopen, Undo/Redo, logical morph, bone and weight edit/reset/undo pixel restoration. Default proof vertex was not visibly changed; the successful proof explicitly uses part 0, vertex 4 with the same assertions. Two additional flat GPU-resident native runs (Vulkan and D3D12) also produce three distinct checkpoints with the same DQS palette/mask, without PBR. Four additional actual GPU baked-cache previews (two scenes x Vulkan and D3D12) each display three distinct checkpoints. These cache previews render SDK-baked snapshots and are not GPU evaluation of affine DQS.

![Native and baked DQS actual render checkpoints](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch22-dqs-playback.jpg)

[Structured numeric evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch22-results.json)

Four prior Batch 21 indexed/morph assets per OS retain their old GLB, character and baked cache hashes. Legacy character cook/editor unit suites and GPU LBS parity checks pass. Scene SDK CI includes the DQS fixture. Batch 20 exact-commit Windows/Linux and scene SDK CI all green.

## Scope

Editable DQS supports proper rigid palettes, not nonrigid scale/shear source skinning or arbitrary scaled bone edits. Nonrigid DQS remains available in the source SDK bake route within positive-affine bounds. Full USD/Blender/Alembic production qualification, physical Linux GPU and strict Windows worker isolation remain open. BAP-F004/F005/F006 remain unchecked.


## Scene interchange Batch 23 (2026-12-23)

Bounded static USD texture-coordinate graphs and material-specific UV charts are implemented and qualified: up to eight chained transforms and eight named charts across partitions, one effective chart/transform per native material part, positive-axis-aligned normal-map scale/translation. 24 real four-container imports across Windows/WSL, 18 malformed refusals, 24 tangent checks, 10 legacy regression passes, 12 native Vulkan/D3D12 renders with six graph/control pairs and six cross-backend pairs all pixel-identical; maximum UV error 2.9496e-8. Strict WSL self-contained USDZ qualified; arbitrary shader networks, animated/per-map UVs, physical Linux GPU and final full-format production gates remain open. See [Batch 23 report](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) and [proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json).


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.


## Hosted CI regression correction (2026-12-23)

Original exact commit 3bc6e91 Scene SDK matrix failed: legacy negative fixture used the newly supported dualQuaternion method. Corrective main commit 4f8eeea uses unsupportedSkinningMethod, preserving unknown-method refusal. Full Windows and strict WSL native rig suites passed locally before the correction was pushed; hosted rerun pending.

## Scene interchange Batch 26 (2026-12-23)

Corrected a full Windows renderer link regression by making the renderer own its DQS deformation library dependency. The full Windows CI-equivalent build and 40/40 smoke tests, full Ubuntu WSL CPU build and 42/42 tests, static-CRT audit, 13 source-free headless assets and package/corpus checks pass locally. Strict Linux worker monitoring now continues after stdout/stderr close until process exit; pre-fix regression reproduced, 9/9 isolation tests on each Ubuntu/Kali WSL, actual pinned USD supervisor and Alembic visibility tests passed. Windows strict mode still refuses; periodic staged-output cap is not a disk quota. Exact new hosted CI and broader production gates remain open. [Detailed Batch 26 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md).

## Scene interchange Batch 27 (2026-12-23)

Fresh, manifest-verified ZIP release candidates cover 30 native cooked assets, retaining the 19-asset prior corpus and adding 11 recent DQS, indexed morph, material-UV, Blender shape-key and Alembic instance assets. Every asset is tested by the corrected inventory-driven verifier; same-stem cache/character launchers now have unique names. 131/131 Windows checks (including real Vulkan and D3D12 playback) and 44/44 Ubuntu WSL CPU checks pass. Both .bchar and .bgcache corruption are refused; 27/30 cross-platform cooked hashes match, with the three prior DQS numeric-equivalent but nonidentical outputs retained explicitly. Packages are source-free, not a clean independent physical hardware deployment. Full production gates remain open for strict Windows/Blender source isolation, breadth of unsupported source semantics, physical Linux graphics, independent clean-machine/performance qualification and upcoming exact-revision hosted CI. [Detailed Batch 27 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md).

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).
