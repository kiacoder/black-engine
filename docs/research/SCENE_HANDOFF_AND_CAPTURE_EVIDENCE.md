# Scene handoff and native capture: evidence and acceptance

**Essential interchange Batch 6:** [FBX rig, GPU compute skinning and native playback](../BLACK_ASSET_INTERCHANGE_BATCH_06.md). D3D12/Vulkan native readbacks and CPU oracle parity verified; synchronous diagnostic GPU path, not zero-copy rendering or full production qualification.

**Essential interchange Batch 5:** [GLB/glTF native skeletal CPU skinning](../BLACK_ASSET_INTERCHANGE_BATCH_05.md) verifies four-influence vertex deformation, joint matrices and native Scene pose replacement against original Blender data. FBX skinning, morphs, runtime/GPU playback and full acceptance remain open.

**Batch 3:** [Expanded CPU attributes, textures and FBX node motion](../BLACK_ASSET_INTERCHANGE_BATCH_03.md), distinct from native rendering, editable scene handoff and skeletal/cooked gameplay.

**Expanded CPU asset handoff:** [Batch 2](../BLACK_ASSET_INTERCHANGE_BATCH_02.md) imports multiple material parts from actual Blender panels; the capture harness remains separately qualified for its narrower scene contract.

**Import path update:** [Batch 1](../BLACK_ASSET_INTERCHANGE_BATCH_01.md) adds CPU static interchange for GLB/glTF, FBX and OBJ/MTL; the capture harness remains separately qualified for its narrower GLB scene contract.

**Future formats:** [Black Asset Pipeline](../BLACK_ASSET_PIPELINE_ROADMAP.md) includes all selected formats; this capture contract remains a narrow GLB path.

**Verified against Black Engine source at bdad0d0, December 21, 2026.** This is a practical reference for a Blender-authored static environment and a native cinematic preview. It is not a feature announcement. The source of truth for the executable is [the manifest capture harness](../../tests/project_horizon_manifest_capture.cpp). The [city-assembly](UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md#full-caption-pass-opening-to-sign-off) and [camera-blocking](CAMERA_BLOCKING_RESEARCH_2026-12-21.md#full-caption-pass-opening-to-sign-off) videos motivate the workflow; their creator-reported results do not qualify this engine.

## How to label evidence

| Label | What to keep | What it does not prove |
| --- | --- | --- |
| Standard | Specification section, version and link | That every importer supports the feature |
| Source-checked | Commit, relevant source and conditions | That a build or GPU ran the path |
| Artifact-measured | Named log, manifest or media, method and result | Results for any other scene, driver, backend or revision |
| Presenter-reported | Speaker's claim, timestamp and scope | A reproduced benchmark or public product guarantee |
| Proposed / not run | Owner, acceptance condition and named missing evidence | Completed work |

One successful still qualifies only that scene and render path. Six stills do not qualify motion. An encoded clip can prove timestamps but not unique native render samples unless it is traced back to the capture manifest. Never use offline capture wall time as interactive frame rate.

## Minimum handoff from Blender

1. **Freeze one area.** Define the ground-level shot, overhead view, boundaries, non-goals and a known length. Assign each mesh or collection one owner so contributors are not saving over the same file. Deliver one editable source plus the exact exports actually ingested.
2. **Check the frame of reference.** Record source units, up/forward axes, handedness, origin and pivot alongside a named anchor and reference dimension. The [Khronos glTF coordinate system](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#coordinate-system-and-units) is right-handed, Y-up and metre-based. [Blender's exporter manual](https://docs.blender.org/manual/en/latest/addons/scene_gltf2.html) documents export conversion. Do not apply a second transform merely because the source was a Blender file. Check three non-collinear markers and a dimension in the runtime scene.
3. **Prove placement and material behavior separately.** Validate bounds/pivot and route clearance independently of shading. Under a fixed light and exposure, compare one matte control, one metallic control and one normal-map control. A visually appealing still is not proof of correct encodings: the [glTF material definition](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#materials) distinguishes sRGB base-color RGB from linear metallic/roughness data; the metallic-roughness texture places roughness in G and metallic in B. Blender may split vertices at discontinuous normals and UVs, so do not equate Blender vertex counts with exported vertex counts.
4. **Review a proxy import before committing detail.** Preserve meaningful boundaries, especially supports, doorways, obstacles and negative space. Give a deliberate wrong-scale asset, a double-axis conversion and an obstructed route distinct rejection outcomes. These are acceptance scenarios, not tests run in this docs pass.

### Handoff ticket fields

Stable asset ID; editable source; export path and revision; owner; authority and provenance for reference imagery; declared basis and units; anchor, pivot and bounds; expected materials and attribute streams; screenshot/view ID; collision or clearance assumptions; known omissions; entity/triangle budgets; import and rendered acceptance evidence. An exported mesh is not the authoring master, and a render is not a collision proxy.

## What the capture source accepts

| Input | Source-checked contract | Consequence for authoring |
| --- | --- | --- |
| Scene header | V1, V2, V3; 1–256 entities; manifest no more than 65,536 bytes; V1 1,000,000 triangles, V2/V3 3,000,000 | These are limits of this harness, not engine-wide guarantees. Count triangles per instance, not only unique meshes. |
| Mesh entry | Root-contained regular GLB, up to 64 MiB per file; manifest path token up to 240 characters under a restricted folder/filename grammar | Export within the project using short ASCII directory names. A spec-valid glTF asset can still be outside this program's supported subset. |
| Geometry and materials | Uses the V1 GLB mesh importer; material and full per-vertex normals/UV0 required; normal maps require full tangents; PBR stream validation runs before use | Test an ordinary opaque indexed mesh first. Do not infer skinning, animation, arbitrary material graphs, or general transparency support. There is a specific opt-in thin-glass route, not a blanket alpha claim. |
| Scene placement | Per-instance uniform scale from 0.01 to 100 and translation; positions constrained to ±10,000 in this manifest | Bake intended orientation into the export, and record any scene-level preview scale separately. Passing a scaled preview is not a claim about 1:1 precision. |
| Light and camera | Scene FOV 30–100°, near plane 0.1–10, weather list; V3 adds up to 64 local lights subject to validation | Capture builds a single scene and projection. Do not mistake camera pose sampling for animated lens, exposure or editor support. |
| Camera path | HORIZON_CAMERA_V1 with 2–240 poses by default, up to 320 only in the benchmark mode; each row is eye.xyz and target.xyz; all components ±10,000 and horizontal target separation at least 0.1 | Keep a source camera with editable keys. The text format has no timestamps, lens animation or roll field; record the sampling clock and frame mapping outside it. An authored vertical look may need a different route because the harness rejects a near-vertical target. |
| Output | Vulkan and D3D12 accepted as selectors; 360p, 720p, 1080p and 2160p accepted; output must be new | An accepted selector is not a tested platform/performance result. Log the actual executable, driver, backend, dimensions and return code separately. |

Contract examples are documented here, not installed or executed by this edit. For exact switch order and diagnostic options use the linked source. Re-check it when the capture executable is rebuilt at another revision.

## Camera sampling and picture review

For integer frame rate F and duration T with TF integral, generate TF samples at t = n/F for n = 0 through TF-1. The endpoint stays defined in the authoring timeline but does not add an extra output frame. Twelve seconds at 20 fps is 240 poses (last t = 11.95 s), which fits the ordinary cap. Twelve seconds at 24 fps is 288 poses (last t = 11.958333 s), which does not. Do not silently duplicate poses or label the 20 fps master as native 24 fps. Qualify an extended or segmented capture route before publication and compare both sides of any segment boundary.

Record authoring keys and targets, the sampled pose table, a frame-output index and screen-space checks for the start, route entry, tightest clearance, reveal and hold. For a camera A/B, freeze geometry, shading, exposure, output size and sample times. For an asset A/B, also lock the poses and lighting. For a loop, check final→first direction and screen velocity, not just composition. For a one-take, examine the actual route and keep camera clearance independent of visual framing. Reject hidden cuts, a drifted target and collisions as different failures.

### Verify the encoded file

The [ffprobe manual](https://ffmpeg.org/ffprobe.html) describes frame counting and frame entries. These commands read an existing output without modifying it:

```powershell
ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=codec_name,width,height,pix_fmt,avg_frame_rate,nb_read_frames,duration -of json preview.mp4
ffprobe -v error -select_streams v:0 -show_frames -show_entries frame=best_effort_timestamp_time -of json preview.mp4
ffprobe -v error -show_entries stream=codec_type -of csv=p=0 preview.mp4
```

Compare decoded count with the frame manifest; check timestamps against the intended grid at the reported precision. Read the actual pixel format instead of calling footage 10-bit based on resolution. Inspect first, last and beat frames visually, and check audio against cue times if audio is part of the deliverable. Matching average FPS alone does not detect uneven timing. Distinct timestamps do not prove distinct images; use an image comparison or engine frame provenance, and allow intentional holds.

## Acceptance record template

| Statement | Status | Evidence to attach |
| --- | --- | --- |
| Scale and axis conversion reproduce the authored spacing | Not run | Named control length, axis marker image, measured runtime bounds |
| Valid import and within budget | Not run | Commit, manifest revision, importer result, entity/source-triangle totals |
| Camera route is clear and continuous | Not run | Pose count, minimum clearance, indexed beat screenshots and negative control |
| Encoded deliverable matches planned sampling | Not run | Probe JSON, timestamp verdict, source-frame mapping, bit depth and audio presence |
| Interactive release is ready | Out of scope | Separate packaged launch, input and runtime measurements on the named hardware |

Suggested initial milestone: a camera-only render of one coherent street, then an independently imported set of detailed assets, then a fresh packaged traversal if gameplay is actually in scope. Do not add a wider district or premium generation to compensate for a failed first shot.

**Batch 4 evidence:** [GLB/glTF transform animation](../BLACK_ASSET_INTERCHANGE_BATCH_04.md). Pose-only CPU sampling; rigging and runtime playback remain open.

- [Batch 7 native animation evidence](../BLACK_ASSET_INTERCHANGE_BATCH_07.md): matched actual CPU/GPU silhouettes, explicit transition and root checks, Blender face oracle and bounded crowd workloads.

- [Batch 8 PBR import and animation evidence](../BLACK_ASSET_INTERCHANGE_BATCH_08.md): same-device position/normal/tangent GPU streams, actual native lighting/shadows, independent import references, exact-source offline D3D12 startup and matched captures.

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Native interchange lessons and reusable qualification (2026-12-22)

New verified engine contracts include source/part/rig identities, exact supported GLTF curves, real inspector bone/weight/clip edits, undo/reload, reference-safe immutable sources and offline native/runtime qualification. Apply them to authoring benchmarks as independent acceptance gates. Full AI text/image/audio provider, model creation, general scene and game-generation workflows remain proposals, not implemented services.

[Engineering retrospective](../BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](../BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](../BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).

## Scene interchange Batch 6 (2026-12-22)

Batch 6 adds bounded worker launch/cancellation, strict Linux isolation for self-contained USD and native Alembic, explicitly refused unsupported strict routes, upgraded Pillow 13.0.0, libjpeg-turbo 3.2.2 and Alembic 1.8.13, malformed-file and exact cooked replay verification. Blender 5.2.2/5.3.0 remains verified in trusted authoring mode; actual strict Blender background startup is not qualified. The Windows worker is not an OS filesystem/network sandbox. All three production rows stay open for security/platform, semantic coverage, reimport and final release gates. [Batch 6 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md).

## Scene interchange Batch 7 (2026-12-23)

Batch 7 adds the editor-facing scene asset registry with stable UUID, content-addressed cooked revisions, source/dependency/tool provenance, stale detection, bounded transactional reimport and rollback, cooperative cancellation and revision-bound character overlay namespaces. Twelve unit checks and seven real workflow scenarios per Windows/WSL passed, including strict-positive WSL USDZ/Alembic and intentional Windows strict refusals. Native Vulkan editor handoff restored all three original images bit-for-bit after source removal. All three format production rows remain open for full final qualification, broader semantics, host security, complete GUI and physical Linux graphics. [Batch 7 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md).

## Scene interchange Batch 8 (2026-12-23)

Batch 8 final planned qualification verifies an independently authored Blender DCC workload (36 parts, 33,152 triangles) through all six source extensions, three repeat cooks per OS, exact cross-platform asset hashes, exact 36 per-authored-path USD mesh/material payloads, strict WSL closed USDZ/native ABC, and 19-asset fresh packages (86/86 Windows, 28/28 WSL Linux CPU). Six public USD cases include four intentional unsupported refusals; two genuine upstream Alembic HDF5 archives refuse. Bounded trusted workflows are qualified, but all three production rows remain open because broader semantics, full host isolation, GUI, p99/physical Linux GPU and exact-revision hosted gates remain. Do not equate finishing planned batches with full production ready. [Batch 8 qualification](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md).

## Scene interchange Batch 9 (2026-12-23)

Batch 9 adds explicit USD Skel classicLinear animation baking through pinned 26.11 SDK into native source-free geometry caches. Genuine RiggedSimple (50 authored poses) and RiggedFigure (2 authored, 31 resampled poses) pass independent position/normal oracles on Windows and WSL including strict Linux with exact cooked hashes; two-root local composition, source-free registry rollback and actual native Vulkan/D3D12 render verified. Default unsupported rig refusal remains. This is a baked animation lane, not native editable USD joints or arbitrary UsdSkel. Full production rows stay open. [Batch 9 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md).

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](../BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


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
