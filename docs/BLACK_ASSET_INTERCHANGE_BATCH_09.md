# Batch 9: Cooked asset release-candidate qualification

2026-12-22. Engine-only change, based on Batch 8 (21f23de). This milestone qualifies a bounded native asset/character workflow, not universal format conformance or finished Black Engine V1.

## Implemented systems

- **Native runtime asset:** `.bchar` version 1 (little endian) preserves accepted mesh attributes, eight-weight skinning, node/part and FBX cluster/deformer identities, morph streams, image bytes, texture UVs, and material factors. Stable deterministic serialization with bounds checks, CRC32 accidental-corruption detection, atomic replacement and explicit version refusal. CRC is not a cryptographic signature. Limits: 256 MiB, 1 million node-frame records, 3600-second clips. Clips are baked at 1-120 Hz including endpoints, with local TRS and linear morph interpolation. This is a sampled representation, not lossless preservation of original cubic or STEP curves. Unsupported sheared/changing geometric offsets and reflection crossings are refused.
- **Static native pipeline:** explicit `cook-static` supports polygonal OBJ/MTL, GLB/glTF and FBX; constant 1-second clip at 1 Hz with two endpoints, no invented authored skeleton or animation. Missing static normals are resolved with flat per-face normals in the runtime rendering copy, not by altering the cooked authored data. The GPU adapter uses a synthetic identity-weight joint solely for the static path.
- **BSX v3:** versioned optional secondary joint-index/weight sections, native mmap on Windows and POSIX, exact old v1/v2 layout compatibility. Incompatible schema and incomplete second pair refused. Legacy Black-Mesh hierarchy formats still refuse extended streams instead of silently truncating them.
- **Editor session:** stable source identities, selection, clip scrub, rate, loop, fade and root-motion audition settings, per-morph overrides, bounded undo/redo (128 changes), maximum 4096 overrides within [-16,16]. `.bedit` BECHED1 sidecar (256 KiB maximum) has CRC32 and matching SHA-256 asset identity; atomic replacement, no power-loss durability claim. Actual native Win32 inspector controls edit, undo, redo, save and reopen the same project. This is an inspector/playback editor, not full topology, weight painting, animation-curve or state-graph authoring.
- **GPU lifecycle:** persistent per-entity bindings retain immutable owner geometry and independent poses; two actors share an owner. Unbind/clear/rebind, stale owners/generations, resize, invalid inputs, CPU fallback, resident byte counts and conservative per-vertex bounds checked. Deliberate bounds fault rejects the frame after completing submission bookkeeping; the previous valid capture remains and next valid pose reuses buffers. Ordinary Scene PBR sun and point shadow paths tested on actual D3D12 and Vulkan hardware.
- **Interchange coverage:** glTF KHR_texture_transform common effective affine UV bake per primitive, supports UV0/UV1 selection, fallback and override; divergent map transforms needing separate streams are explicitly refused. Khronos Box GLB and external glTF and Microsoft TextureTransformTest licensed cases, pinned upstream commit 6927e3f720516e33929f0361d564a2c075f4b3d2, exact source hashes and attribution are in [the corpus](../tests/assets/interchange_corpus/README.md). Independent Blender panels GLB/glTF/FBX/OBJ/MTL. MTL -imfchan r/g/b/m/l and -mm finite base/gain on map_d/map_Pr/map_Pm (luminance uses Rec.709 approximation; default scalar PBR maps use red); unsupported depth channel, divergent maps and freeform inputs cannot silently become accepted meshes.

## Reproducible tests

Native Windows RTX 4060: 16/16 targeted native lifecycle, asset, PBR and shadow tests passed, including deliberate GPU bounds-fault recovery. Portable CPU qualification: 33/33 test suite on Windows and strict GCC WSL Ubuntu; strict compiler coverage for cooker and session; static round trips exactly retain geometry and texture bytes, animated source vs cooked oracle maximum component error approximately 2.38419e-7 on tested cases. Source-removal tests delete only temporary source/dependency fixture copies, then reload the cooked asset. Khronos texture-transform reference: 48 compared UV outputs, maximum absolute error approximately 5.49e-8.

Final Windows offline package: **46/46 entry checks passed** (44 actual native renders across both backends and CPU/GPU, plus 2 rejection checks), 24 manifest-listed files and 11 cooked assets ([machine-readable checks](media/animation-batch9-package-results.json)). All 20 static capture groups retained identical hashes across their three sampled frames; four native inspector runs passed real control interaction. [Actual CPU/GPU capture gallery](media/animation-batch9-package-proof.jpg). In the six paired Vulkan pose-1 captures, mean absolute channel error (0-255 scale) was 0.001183 for GLB locomotion, 0.020335 for the morph inspector, and exactly zero for the FBX rig, OBJ/MTL, Box GLB and texture-transform sample. Peak channel errors were 16, 38, and 0 respectively; the differences are measured, not declared pixel-identical.

Linux portable CPU runtime: verified 18-file package and all 11 identical cooked assets, exercising 31 sample points per clip and actual deformed mesh hashes. WSL exposed an RTX 4060 to the host but the actual Vulkan device was CPU llvmpipe; no physical Linux graphics claim. Clean-machine Windows runtime install is not yet independently verified.

## Run locally

Build the targets with the engine's normal Windows CMake setup (see [platform guide](PLATFORM_BUILD.md)). The portable CPU build uses BLACK_ENGINE_CPU_ONLY=ON.

```powershell
cmake --build build --config Release --target black_character_cook black_skin_preview black_character_player character_cook_tests character_editor_session_tests interchange_corpus_tests bsx_asset_tests
build/Release/black_character_cook.exe cook source.glb cooked.bchar --hz 120
build/Release/black_character_cook.exe cook-static source.obj static.bchar
build/Release/black_character_cook.exe inspect cooked.bchar
python tools/package_character_demo.py --runtime build/Release/black_skin_preview.exe --cook build/Release/black_character_cook.exe --output batch9-package --hz 120
python tools/verify_character_package.py batch9-package batch9-proof --backend both
```

Package verification uses an unrelated working directory, rejects external/non-cooked inputs, verifies file digests before and after runs, and records native color captures plus logs. It packages the supplied licensed fixtures and enumerated dependencies, not an arbitrary external asset dependency resolver. Windows package mode accepts only canonical .bchar files from executable-adjacent assets. The standalone Linux CPU player consumes the same cooked bytes without requiring source files or Blender.

## Acceptance matrix

| Gate | State |
| --- | --- |
| Native static and animated supported-polygon import | Verified on licensed and independently exported fixtures |
| Cooked asset reload without authoring files | Verified for all five selected extensions as a bounded profile |
| CPU and GPU ordinary PBR native Windows playback | 46/46 package entry checks passed |
| Persistent independent actors / resource and bounds rejection | Verified native Windows |
| Win32 inspector edit/undo/redo/save/reopen | Verified native Windows |
| Linux CPU cook, playback and regression suite | Verified |
| Native physical Linux graphics, Linux graphical package | Not qualified |
| Full editable mesh/rig/weights/keyframe authoring | Not implemented |
| Lossless arbitrary source curves, all FBX deformers/caches, all glTF extensions, OBJ freeform/bump | Outside verified profile |
| Full advanced rendering (blend, GI/temporal, animated Black-Mesh/LOD) | Not qualified |
| Clean OS distribution validation | Pending |

The release candidate is for the verified ordinary native Windows asset and character runtime profile plus portable CPU processing. BAP-F001, F002 and F003 full-format gates and engine-wide production sign-off remain open; the remaining format roadmap remains unchanged. Do not equate fixture coverage or passing local tests with certification of every file from every exporter.

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
