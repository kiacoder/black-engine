# Batch 8: Native PBR animation and interchange fidelity

**2026-12-22 | Engine-only implementation and qualification toward Batch 9**. [Batch 7](BLACK_ASSET_INTERCHANGE_BATCH_07.md) established native GPU-resident flat preview, CPU fallback, state graph, root translation, morph and scale checks. This batch targets real Scene material/shadow integration and remaining high-priority import gaps. A finite set of tested semantics is not evidence that every file in every exporter/version/extension is supported.

![Native Scene PBR CPU/GPU proof](media/animation-batch8-pbr-proof.png)

## 1. Native Horizon Scene rendering

The [Renderer API](../engine/renderer.h) adds explicit GPU skin binding per immutable Scene entity (`BindGpuSkinMeshV1`, `RenderGpuSkinV1`, `ClearGpuSkinBindingsV1`). The caller owns pose/palette evaluation. Render retains the Scene mesh owner and identity generation; normal frames upload only palette/morph weights, dispatch the renderer-owned [Scene GPU skin stage](../engine/skin_scene_gpu.h) on the same D3D12/Vulkan device, and bind actual position/color, normal and tangent vertex streams in the Scene raster and shadow passes. Index, UV and material resources use the normal renderer path. Eight influence lanes supported, morph targets packed immutably, normalized direction transforms and tangent handedness checked. Conservative world-space bounds come from all transformed joint and signed morph bounds (not a per-frame host vertex scan). Sun/point spatial shadow caches are invalidated conservatively for new poses. Verification may read status and captured image, but normal frames do not read deformed vertices to CPU. Binding failures before frame submission do not replace the valid binding. Explicit clear retires GPU allocations after completion.

The native material resolver uses a neutral white 1x1 SRGB texture for factor-only Native Horizon materials while retaining authored base-color/metal/roughness/emissive factors and independent maps; legacy behavior is unchanged. The application preview's `--pbr` path preserves actual imported material and sidecars, creates a static floor receiver, and uses the real Scene and Renderer. Conventional CPU-deformed Scene snapshots remain available and useful for independent comparison; no silent automatic GPU fallback.

**Current scope:** NativeHorizonV1 ordinary opaque/cutout material lane, complete normals/UV and tangent basis when normal-mapped, identity animated mesh entities, caller-owned animation palette in world coordinates. Bounded geometry, joint and morph budgets, invalid pose/status handling. Native GI/temporal history, streamed Black-Mesh/LOD/atlas, unsupported alpha blending and selective/range-culling paths are deliberately refused while animated GPU buffers are bound. These require explicit future handling, not silent static fallback.

## 2. Eight joint influences (glTF, FBX and both GPU paths)

[MeshData](../engine/mesh.h) retains classic four joint indices/weights ABI with an optional second aligned pair, `jointIndices1`/`jointWeights1`; validation rejects incomplete or malformed stream sets and checks sum across all weights. GLB/glTF imports JOINTS_1/WEIGHTS_1, normalizes float and supported normalized integer inputs jointly, rejects out-of-range and unsupported later sets; FBX retains up to eight positive authored influences. [CPU deformation](../engine/skin_deform.cpp) blends all present influences. The retained readback and GPU-resident flat compute paths dynamically use 18-word four-influence or 26-word eight-influence input; the Scene GPU path has separate immutable 29-word input. Both paths validate secondary joint indices, and successful CPU/readback static snapshots remove both sets.

Original analytic [eight-weight fixture generator](../tests/assets/interchange_skin8/generate_fixtures.py) produces animated textured geometry with eight equal weights and a morph target; independent expected vertex0 at t=2 is x=4.375 m, z=.5 m. The existing cook/BSX/Black-Mesh clustering, simplification and LOD packing formats that store only four influences now explicitly refuse extended streams rather than truncate them. Full eight-slot versioned cooked format is a Batch 9 gate.

## 3. FBX textured rigs and shape animation

Native FBX static and skeletal imports share [bounded image/material validation](../engine/fbx_material_import_internal.h) for supported relative-contained and embedded PNG/JPEG base/emissive/normal maps, including FBX normal-map Y conversion, scalar material factors, and required authored tangent basis. No unchecked external traversal, unsupported nested/layered/mapped semantics or silent data loss. Native FBX blendshape extraction retains sparse position and optional normal offsets, effective in-between blend-key weights, combined rig+shape animation, and standalone morph-only nodes with `skinIndex == UINT32_MAX` and no authored joints. The preview adapter for standalone morphs uses an internal single identity-weight joint with actual geometryWorld transform; this is not a fabricated FBX bone.

Independent original Blender [fixture generator](../tests/assets/interchange_fbx_skin_fidelity/export_fixture.py) makes embedded/relative textured rig variants, six positive influences and two shape keys. At three sampled frames each, maximum bidirectional CPU position error is 4.6565e-7 m; standalone nonidentity transformed morph reference maximum error 5.95626e-8 m. Exact decoded map texels and texture encodings, normalized tangent/normal basis, traversal and missing-normal-basis failures verified. Direct renderer proof uses these very same imported files.

## 4. glTF KHR_mesh_quantization

Implements the declared [Khronos extension](https://github.com/KhronosGroup/glTF/tree/main/extensions/2.0/Khronos/KHR_mesh_quantization) in the engine's existing supported geometry streams: raw/normalized signed and unsigned POSITION/TEXCOORD_0, signed normalized NORMAL/TANGENT, signed morph POSITION/NORMAL/TANGENT including sparse overlays. Correct declaration, component and vertex accessor alignment validation, clamping signed minimums and preserving authored node/inverse-bind scale. The scene-parts route applies node transforms; raw mesh-only route explicitly rejects transformed quantized files rather than discarding authored scale. Quantized skin/morph analytic fixtures and ten malformed cases are tested. Additional UV sets, morph UV, KHR_texture_transform and other required extensions remain outside this lane.

## 5. Wavefront OBJ/MTL material fidelity

Native explicit tangent-space RGB `norm`/`map_norm`/`normal` import with linear texture encoding, normal strength and wrap controls. UV derivative tangent construction weighted by corner angles, deterministic splits of mirrored handedness islands while preserving material spans, normal-only tangent generation, diffuse alpha multiplication with map_d. Strict rejection of unsupported scalar bump, map transformations, point/line/free-form geometry and other unsupported semantics in this bounded polygon-lane rather than silently dropping content. Concave/winding/self-intersection regressions retained. The [mirrored normal panel fixture](../tests/assets/interchange_obj_mtl/mirrored_normals.obj) demonstrates alpha retention; an opaque authored variant is used for the native shadow renderer proof. Tangent construction is not a claim of byte-equivalence to MikkTSpace.

## 6. Reproduction

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target black_skin_preview skin_scene_gpu_tests obj_pbr_fidelity_tests skin_gpu_tests skin_gpu_resident_tests
build/Release/black_skin_preview.exe --vulkan --gpu-skin --pbr --locomotion
build/Release/black_skin_preview.exe --d3d12 --cpu-skin --pbr --locomotion
build/Release/black_skin_preview.exe --vulkan --gpu-skin --pbr --asset tests/assets/interchange_fbx_skin_fidelity/rig_embedded.fbx --clip 0
build/Release/black_skin_preview.exe --vulkan --gpu-skin --pbr --asset tests/assets/interchange_skin8/eight_morph.gltf
build/Release/black_skin_preview.exe --vulkan --gpu-skin --pbr --asset tests/assets/interchange_fbx_skin_fidelity/morph_only.fbx
ctest --test-dir build -C Release -R '^(skin_scene_gpu_d3d12|skin_scene_gpu_vulkan|obj_pbr_fidelity_d3d12|obj_pbr_fidelity_vulkan)$' --output-on-failure --timeout 120
```
For Ninja use build/ rather than build/Release/. Native hardware tests require a real compatible device and warm driver/compiler; cold Native Horizon shader startup can take substantial time. `--verify <new folder>` records three PPM checkpoints. `--pbr` without `--gpu-skin` uses CPU Scene snapshots. `--gpu-skin` without `--pbr` is the Batch 7 flat lane. `--gpu-readback` remains diagnostic for skeletal-only input. Preview is a tool, not a production game/editor.

## 7. Batch 9 release completion gates (not automatically passed)

See the [separate Batch 9 execution plan](BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md).

Batch 9 must qualify the **declared production V1 profile**, not claim universal support of every exporter feature. No release label until evidence is green:

| Gate | Required evidence |
| --- | --- |
| Editable source assets | Stable IDs, hierarchy/rig/clip/material editing, undo/reload, source coordinate provenance, diagnostics for unsupported semantics. |
| Versioned cook and reimport | Preserve every accepted attribute including 8 weights and morph channels; older readers cannot silently truncate new payloads; atomic reimport/recook and exact roundtrip checks. |
| Packaged native app | Real textured skeletal and morph assets load, animate, light and render shadows offline from cooked data with CPU fallback; no authoring-tool or source-file dependency. |
| Asset corpus | Original + license-reviewed independent assets for all five selected extensions. Map support and malformed inputs, hierarchy, transparency, material/texture codecs and extensions tested. Explicit accepted/rejected capability matrix. |
| Performance and lifecycle | Larger scenes/assets, per-frame resource lifetime, memory budgets, repeated load/unload, device/resize failures, PBR shadow and dynamic bounds checks, meaningful timings. |
| Platform | Windows and Linux CPU gates, actual physical Vulkan GPU native app parity on Windows and Linux or accurately scoped platform qualification; D3D12 hardware Windows. X11/Wayland software presentation is not a Linux physical GPU proof. |
| Production profile | Document supported feature list and versions. Full scene/PBR including unsupported blending/advanced render modes, GI/temporal/LOD integration only when demonstrated; no universal glTF extension or FBX exporter acceptance claims. |

Do not mark format checklist entries fully qualified until their required semantics and packaging gates have evidence. Batch 9 is a release acceptance milestone, not a promise that an arbitrary untested capability is complete.


## 8. Batch 8 final evidence

- Exact-tree Windows MSVC portable and Ubuntu WSL GCC strict targeted suites: **29/29 each** (58 combined), including eight-influence and quantized glTF regression, both FBX rig and standalone Blender references, OBJ/MTL and legacy cluster guards. Windows Clang strict syntax of changed glTF, FBX and OBJ importers separately verified.
- Windows native MSVC on RTX 4060: **11/11 tests** (4 diagnostic/resident skin tests, 2 direct Scene PBR skin tests, 2 actual OBJ PBR normal-map tests, 3 legacy storage/geometry rejection tests). The initial D3D12 native profile cold online compile exceeded 120 s. Existing exact-source offline DXBC startup mode made the qualified D3D12 Scene test complete in 1.42 s; Vulkan 0.63 s. Unknown/modified shaders still compile online, no bypass of exact matching. The PBR preview opts into the established offline mode when no user preference is set.
- Isolated flat/readback GPU comparison: four joint poses including an actual 8-weight case, 67 vertices, max CPU/GPU component error 1.19209e-7. Mixed four/eight resident draws and signed morphs alter position and normal shade, with malformed weight and degenerate tangent rejection.
- Actual dedicated Scene GPU PBR test: normal-mapped actor with eight positive weights and morph, static floor, real lit/shadow diagnostics, stable Scene mesh owner/revision, six ordinary non-readback frames, invalid/stale binding and clear/rebind. At pose 0 both API CPU/GPU captures bit-identical; at pose 1 D3D12 10/76,800 pixels changed, Vulkan 11/76,800; mean RGB absolute errors 0.00157986 and 0.00163628 respectively.
- Actual native imported preview: **20 PBR runs** across D3D12/Vulkan x CPU/GPU x 5 inputs (locomotion, eight-influence glTF morph, textured FBX rig, standalone FBX morph, quantized glTF skin+shape). 30 matched CPU/GPU screenshot pairs: **18 bit-identical**, worst mean absolute RGB error 0.003322 per 8-bit channel, at most 187/614,400 pixels differ in any pair (conservative bounds affect shadow fitting). All runs had two native lit draws and valid changing frames; GPU modes had 13–26 real shadow draws at the last checkpoint and verified shader status. CPU path may reuse shadow pages during the second capture frame; the first draw or cache-reuse diagnostic is required.
- Imported GPU Scene checkpoint palette bytes: locomotion 528 B (11 joints and no morphs); eight-weight+shape 388 B; six-joint two-shape FBX 296 B; standalone synthetic one-joint adapter with 2 shapes 56 B; quantized one-joint one-shape 52 B. Immutable geometry remained on the GPU; figures describe the checkpoint upload payload, not total frame/driver memory.
- Native OBJ opaque variant retaining the authored mirrored tangent and RGB normal map: 8,172 pixels changed when the map was disabled; restoring it left no pixels differing by more than three RGB levels on either D3D12 or Vulkan. Original alpha fixture retained and tested separately in the import lane.

![Imported OBJ normal map on versus off](media/obj-batch8-normal-proof.png)

The [native PBR capture tool](../tools/render_animation_batch8_evidence.py) arranges actual unchanged readbacks and reports RGB metrics. Final captures use explicit neutral studio-like diagnostic lighting, not a game environment or cinematic render. No physical Linux GPU run in this batch; hosted Linux CPU/surface smoke and Windows standard builds are additional CI gates.

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
