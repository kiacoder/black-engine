# Batch 10: Native asset production qualification

2026-12-22. Follow-up to [Batch 9](BLACK_ASSET_INTERCHANGE_BATCH_09.md): improve accepted format fidelity, actual non-destructive rig/key/weight authoring, real-asset and load validation, and reduce distribution prerequisites. The engine is still a development preview. Release claims below are explicitly profile-specific.

## 1. Native format fidelity

- **GLB/glTF**: existing common affine KHR_texture_transform path now also accepts common core TEXCOORD_1 without an extension, validating the indexed UV0 chart and preserving the selected UV1 values. Divergent per-map UV sets or transforms still require a multi-stream renderer/material ABI and are explicitly unsupported. Khronos independent UV oracle checks all 48 canonical transform components with maximum absolute error approximately 5.49e-8.
- **OBJ/MTL**: shared planar -s (scale) and -o (offset) per material, distinct material domains split vertex seams without changing face spans, material IDs or normals; transforms applied in authored V-up before V-down conversion. Finite, bounded UV and vertex counts; divergent maps, standalone MTL nonidentity coordinate transforms, nondefault third coordinate and nonpolygon/free-form primitives rejected rather than ignored. Original Alias/Wavefront option reference: [material format](https://www.fileformat.info/format/material/); independent Blender [MTL importer implementation](https://github.com/blender/blender/blob/main/source/blender/io/wavefront_obj/importer/obj_import_mtl.cc).
- **FBX**: native mixed skinned and bone-parented rigid geometry, standalone rigid animated scenes, exact source geometry transforms and mirrored winding. A Blender exporter oracle compares independently evaluated three times: mixed rigid attachment maximum position error 2.92289e-7 m; preceding existing rig 4.6565e-7 m and standalone morph 5.95626e-8 m. Source key schedules preserve authored event times, constant-prev/constant-next discontinuity sides and flags for cubic/layer/extrapolation. Analytic raw ASCII fixtures verify STEP and smooth cubic midpoint/quarter points (2*t*t*(3-2*t)). Nonopaque vertex colors, unsupported NURBS/line geometry and unsupported deformers are explicitly refused. DQ, vertex caches and unsupported weight count/normalization remain rejected; no universal FBX fidelity claim.
- **.bchar version 2**: retains native glTF LINEAR, STEP and CUBICSPLINE authored keys, times and tangent records exactly; replay uses the same native source sampler. Independent legacy v1 fixture proves backwards-compatible reading. Source vs cooked STEP rig test requested 1 Hz but does not resample native keys: error 0; STEP/cubic morph error 3.72529e-9 from tiny downstream normal rounding, curve values and matrices checked bit-identical. Real GLB face/walker/eight-weight geometry comparisons error 0. FBX uses original authored key events, uniform bounded baking and one-sided discontinuity samples; constant/constant-next test error 0 immediately around key (?1e-11 s), mixed FBX max 2.38419e-7. Complex layered/cubic FBX between sampled poses is still an approximation. Static assets remain source-independent. Versions are bounded and CRC-checked, not cryptographic signatures.
- External independent Khronos [Fox asset](../tests/assets/interchange_corpus/README.md) (PixelMannen model CC0; tomkranis animation/rig and AsoboStudio/scurest conversion CC BY 4.0) pins the original unmodified GLB and upstream legal notice, SHA-256 verified. 26 nodes, one skin, 1728 vertices, 576 triangles, four weights, 4 MiB texture, three clips Survey/Walk/Run. The first native render run revealed that Fox omits authored normals. The preview now generates flat per-corner bind normals and preserves all indexed joint weights and UVs in its runtime copy, without modifying the cooked asset. Standard LBS transforms those normals; no claim of geometric post-deformation normal recomputation. Morph remapping and nonidentity generated-vertex mappings in the weight editor remain explicitly rejected. A deliberately original dense stress fixture is separate from the independent imported asset.

## 2. Character authoring

The native inspector implements non-destructive additive local bone TRS key tracks against sampled clip/rest, shortest quaternion interpolation, positive scale, endpoint hold, parent hierarchy and geometry offsets. It edits whole numeric per-vertex palette weight replacements (1-8 stable source-joint IDs, normalized; no accidental material/geometry changes) on existing rigs. BECHED1 v2 stores up to 2048 bone keys and 2048 weight overrides within a 512 KiB file budget, with v1 migration, user-project asset fingerprint, validation/CRC, atomic replacement and bounded undo/redo. Existing morph editing remains.

Strict portable tests on eight-weight glTF and six-weight FBX verify actual evaluated deformation (weight edits move the tested vertex by 0.735 m and 0.0502241 m respectively), authored key midpoint +0.3 m and mixed authored pose +0.15 m. A hidden Win32 control harness verifies native controls, edit/undo/redo/save/reopen. The engine preview applies these local edits before palette computation. CPU uses a reconstructed bind mesh; GPU Scene PBR stages new immutable owner/skin bindings before retiring the previous handles, keeping joint/morph attributes and bound GPU counts consistent. Existing flat GPU path is not a weight editor. Inspector clip change blends from the last displayed edited pose/morph to the newly selected clip over the configured fade duration.

This is existing-rig key and numeric skin-weight authoring, not a full topology editor, weight-paint brush, automatic rig creation, IK, animation state graph authoring or retargeting system.

Native RC2 GUI package: four face inspector and four rig inspector runs (CPU/GPU x Vulkan/D3D12) passed. Real Win32 handlers save/reopen; both bone and numerical weight edits change actual native rendered pixels and restore the original edited image exactly on reset/undo. PBR GPU replacement binds and retires the mesh twice while retaining one live binding. Four face runs verify actual clip fade start/midpoint render/end. Single-palette face weight edit does not imply a visual vertex-weight delta; the eight-influence rig is the observable weight proof. [CPU vs GPU capture comparison](media/animation-batch10-package-proof.jpg) and [measured comparison data](media/animation-batch10-package-proof.json). Paired Vulkan pose-1 captures mean absolute RGB error (0-255 scale): Fox 0.00534 (maximum 38), face editor 0.01416 (maximum 30), exact zero for rig editor, mixed FBX, OBJ/MTL and texture-transform sample. This is measured parity with diagnostic framing, not a visual-art quality grade.

## 3. Distribution and platform validation

Static MSVC runtime link configuration (MultiThreaded, /MT) built from source; PE imports and delay imports parsed safely, including recursive packaged dependencies and explicitly dynamically loaded Vulkan loader. Audit checks for both VC runtime and UCRT/API-set import and unclassified external DLLs, versus normal host Windows graphics/system components. New independent archive packager uses bounded, canonical case-preserving names, duplicate/path traversal/device name/symlink rejection, deterministic ZIP records, exclusive publication and fresh verified extraction. Five archive regressions, four synthetic PE parser regressions, and 12 exact independent corpus file hashes passed. Package manifest is an integrity inventory, not a signature. Mutable .bedit projects remain separate.

CI adds independent hosted Windows/Linux headless package verification from a fresh private authoring source copy, then deletes that temporary copy before launching each cooked model with a reduced environment. This validates CPU playback on independent runner images as verified by the successful Windows and Linux hosted runs; not proof on a bare retail machine or a dedicated GPU.

**58/58** final freshly extracted Windows archive entry checks: 56 actual render/inspector runs plus 2 deliberate path rejections. Compare the earlier 54/58 draft which exposed missing Fox normals; RC2 fixed that regression and reran all checks. 30 immutable files, 13 cooked assets. Static PE audit has no dynamic VC/UCRT imports, with Windows system components and Vulkan loader/driver still required. OS-only PATH and fresh temp, source-free execution from unrelated CWD; no clean retail OS GUI claim. Windows CPU and Linux WSL CPU independently cooked 13 private source copies, deleted those copies and played all 13. Linux 21-file archive verified fresh extraction and Fox three-clip playback; all 13 cooked asset files byte-identical across the Windows and Linux packages. [Machine-readable native results](media/animation-batch10-package-results.json).

WSL device inspection: Windows RTX 4060 visible to WSL, but the available Vulkan ICD exposes CPU llvmpipe rather than a physical native Linux GPU; no native Linux graphic qualification claim. Linux CMake builds the portable CPU subset and separate platform probes. Windows Sandbox executables present but feature enablement was not verified without elevation; no OS/VM setup changed. Clean Windows GUI install on an independent system remains open.

## 4. Release acceptance

| Requirement | Outcome |
| --- | --- |
| Five selected interchange extensions, supported native polygon/material/rig paths | Broadened and tested; not universal specification conformance |
| Exact supported native glTF curve retention and old cooked v1 reads | Passed targeted source/cooked comparisons |
| FBX authored event-aware cooked interpolation | Passed selected analytic cases; arbitrary layered/cubic remains approximate |
| Existing-rig bone key and numeric vertex weight authoring | Native editor and portable tests; full modeling/weight painting not claimed |
| GPU ordinary Scene PBR playback and dense load | 18/18 targeted native tests; RTX 4060, 32 independent actors, 131,072 vertices, 254,016 triangles, 4,096 joint matrices, 30 measured frames. Logical resident 27,985,280 bytes. Vulkan host-submit p50 1.0312 ms/max 3.4332; D3D12 p50 0.861 ms/max 2.2343. CPU/GPU image oracle at two poses and invalid-pose recovery passed. Host submit is not GPU frame time. |
| Fresh archive and static VC dependency qualification | 58/58 fresh extraction package checks, static CRT PE audit passed |
| Linux CPU and independent runner acceptance | 33/33 Windows and strict WSL GCC CPU tests; 13 headless assets pass on both. Hosted Windows and Linux CI passed on 65197e3. |
| Physical native Linux GPU/rendered application | Blocked by available platform/hardware |
| Completely clean retail GUI install / diverse graphics driver matrix | Open |
| All advanced material extensions, independent UV streams, FBX DQ/cache, OBJ freeform | Open |
| Full production engine-wide and all 98 formats | Not signed off |

## Reproduce

Build with CMake Release, then use the native cooker/player and archive tools. For Windows use -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded.

```powershell
cmake --build build --config Release --target black_skin_preview black_character_cook black_character_player skin_scene_gpu_tests character_editor_session_tests character_cook_tests
python tools/package_character_demo.py --runtime build/Release/black_skin_preview.exe --cook build/Release/black_character_cook.exe --output package --hz 120 --require-static-crt
python tools/archive_character_package.py create package package.zip
python tools/archive_character_package.py extract package.zip fresh-package
python tools/verify_character_package.py fresh-package proof --backend both --isolated-environment --rig-editor
ctest --test-dir build -C Release -R 'skin_scene_gpu_(d3d12|vulkan)_crowd' --output-on-failure
```

Local verified archives (not public binaries):
- Windows x64 RC2: SHA-256 `1273ea6529af7afc14a71bc5fe92e825c9518f9a895bf362ecccc9066527d3ba`.
- Linux CPU x64: SHA-256 `e74d7264534ed4c6bb10364ad4dc82ba04e08ddcecee0fb6a49e7e42db4925fa`.

**Sign-off:** verified Windows asset/runtime release candidate for the declared profile, Linux CPU portable qualification. Physical Linux native graphics, independent clean retail GUI and universal format/authoring gates remain open. No engine-wide production claim.

## Essential native import milestone: COMPLETE (2026-12-22)

Owner marked the five essential extensions complete for their **verified native importer/runtime profile** after Batch 10. BAP-F001, F002 and F003 are closed at this milestone (three grouped roadmap entries, five unique file extensions); not a certification of every vendor extension or production-ready engine as a whole.

| Extension | Native scope | Milestone |
| --- | --- | --- |
| `.glb` | Binary glTF static meshes, materials, rig/morph animation and native curves | Complete |
| `.gltf` | JSON glTF and supported dependencies, same declared native rig/material profile | Complete |
| `.fbx` | Supported native binary/ASCII rigid and skeletal assets, textures, morphs, event-aware cooked animation | Complete |
| `.obj` | Native polygon mesh, UV/normal/tangent and material partitions | Complete |
| `.mtl` | Native supported material definitions, image maps, shared planar UV transforms | Complete |

Evidence: [Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), 58/58 fresh-package checks, 18/18 native tests, 33/33 CPU on each OS, 13 cooked assets, [Windows CI](https://github.com/kiacoder/black-engine/actions/runs/51086097327) and [Linux CI](https://github.com/kiacoder/black-engine/actions/runs/51086097533) both green on `65197e3`. Windows native Vulkan/D3D12 ordinary PBR CPU/GPU; Linux portable CPU/headless. Full-format conformance, unsupported advanced material/FBX/OBJ semantics, clean retail GUI and physical Linux GPU remain separately tracked. BAP-F095 and F098 are broader material coverage tasks and stay open; the supported MTL/glTF material importer itself is included in this completed milestone.

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
