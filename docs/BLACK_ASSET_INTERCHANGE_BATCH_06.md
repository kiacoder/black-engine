# Essential 3D interchange - Batch 6 (2026-12-22)

**FBX skeletal import, GPU compute skinning on D3D12 and Vulkan, and interactive character playback.** Builds on [Batch 5](BLACK_ASSET_INTERCHANGE_BATCH_05.md). GPU skinning is an explicitly chosen synchronous compute/readback/reupload lane, not zero-copy render-pass skinning.

![Native render readbacks: eleven-joint walker on Vulkan and FBX rig on D3D12](media/skin-live-gpu-comparison.png)

These are native renderer readback frames from an RTX 4060 Laptop GPU. Both rigs were genuinely deformed by GPU compute and rendered via native RHI. The GLB walker is an original simple humanoid diagnostic asset, not a finished production character.

## Implementation

- **FBX rig source:** FbxSkinSourceV1 uses pinned ufbx for bounded geometry and motion reads; joints retain source node and cluster IDs and palette order. Imported bindMesh is source geometry-local; geometry-to-bone inverse bind times joint world yields Y-up/right-handed meter world coordinates. Native CPU LBS preserves normals/tangents and validates 1-4 positive influences. Invalid load/sample preserves previous results. Scalar materials; textured rigs/extra UV or color sets, DQ, morphs, caches, unweighted meshes and >4 influences rejected explicitly.
- **Shared CPU reference:** BuildSkinPaletteWorldV1 validates pose/bind counts, affine finite matrices, exact palette indices and numeric range. Shared DeformSkinMeshWorldV1 remains available on Windows and Linux.
- **GPU deformation:** SkinGpuDeformerV1 accepts the same bindMesh and world palette. D3D12 HLSL + Vulkan GLSL/SPIR-V compute use a bounded word-packed vertex/palette ABI, 64 threads per group, per-vertex status, linear-blend positions and inverse-transpose normals, tangent orthogonalization/sign. Reuses shader/pipeline and same-sized buffers on ordered-update backends; explicit buffer-state handoff for reuse, no open pass, serialized device-thread ownership. One-shot API retained.
- **Playback:** SkinPlaybackClockV1 supports clip selection, seek, pause/play, speed 0.125-8, loop or stop, zero-duration clip, bounded elapsed-time input, transactional invalid controls. black_skin_preview is a Windows native renderer application supporting GLB/glTF/FBX, CPU or explicit GPU skin path, stable Scene entity identity and immutable pose replacement. Interactive player runs monotonic elapsed time (capped after stalls).
- **Humanoid:** Original Blender eleven-joint walker, 2-second looping stride, 1,088 native split vertices, two-limb blend regions, independently evaluated Blender geometry at five frames. Authored GLB and regeneration script are committed. Flat diagnostic colors only in preview scene; source and CPU/GPU parity preserve material attributes.

GPU limits: 65,536 vertices and 8,192 joints per dispatch, 6M retained indices, finite absolute inputs up to 1e8, conservative FP32 near-singular rejection and synchronous readback. CPU reference uses double intermediates and broader bounds. Explicit GPU mode errors on failure; user can choose the CPU path, not a silent fallback. Same diagnostic Scene mesh replacement is used by CPU/GPU. No material animation, skinning-on-render-pass, or GPU-only vertex ownership claimed.

## Run the native character preview

From an x64 Visual Studio developer shell:

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target black_skin_preview skin_gpu_tests --parallel 3
# Ninja: build/black_skin_preview.exe
# Visual Studio multi-config:
build/Release/black_skin_preview.exe --vulkan --gpu-skin
build/Release/black_skin_preview.exe --d3d12 --cpu-skin
build/Release/black_skin_preview.exe --vulkan --gpu-skin --asset tests/assets/interchange_fbx_skin/ribbon.fbx
```

Default asset is the humanoid walker. Controls: Space pause/play; R restart; N next clip; Left/Right seek by 0.1 s; Up/Down change playback rate; L looping; Escape close. Choose --cpu-skin (default) or --gpu-skin; Vulkan (default) or D3D12 explicitly.

For bounded screenshot proof, append --verify <new output folder>: samples 31 time points, uses native Scene update+render, writes three PPM readbacks, compares CPU/GPU imported mesh data at the three checkpoints in GPU mode, and requires at least two frame hashes to differ. Loop endpoints may match by design. Hidden native window in verification mode. [render_skin_live_comparison.py](../tools/render_skin_live_comparison.py) arranges the real readbacks and compares pixels.

MSVC local build tip: opt-in -DBLACK_ENGINE_FAST_VULKAN_DEV_BUILD=ON selects /O1 only for the large Vulkan backend translation unit for iteration. Default Release remains /O2; not a runtime quality mode. MSVC 19.44 hit a pre-existing generated D3D12 string-size compile error in full native build; installed MSVC 19.52 handled it. Portable CPU subset still passed on MSVC 19.44.

## Verification

- Windows portable MSVC 19.44 and Ubuntu WSL GCC 15.2: **20/20 targeted CTest cases each**, covering previous format lanes, FBX skeletal, glTF skeletal including walker, playback clock and inspector modes.
- Native Windows exact-tree MSVC 19.52 CMake build with dev Vulkan /O1: **6/6 targeted cases**, including native scene, FBX skin, CPU playback, actual Vulkan and D3D12 compute tests. Hosted standard Release CI is a separate gate.
- FBX original Blender 5.2.2 ribbon: rest and three animation keys compare against independent depsgraph positions, max error **3.58e-7 m**; nontrivial source armature/model offset and mixed influences verified, invalid pose/time and unweighted FBX rejected.
- GLB original Blender walker: 11 joints, 1,088 split native vertices, five independent source frame samples; max symmetric nearest-point error **5.06639e-7 m**. This measures positions for these fixtures, not arbitrary character or normal accuracy across software.
- Actual RTX 4060 Laptop GPU: isolated D3D12 and Vulkan tests, three synthetic poses x 67 vertices, max CPU/GPU component difference **1.19209e-7**, mirrored tangents and same-size persistent dispatch verified; invalid index and singular transform preserve output. GLSL compiled and SPIR-V validated. Portable GPU host/test code compiled under GCC; Linux GPU dispatch was not run.
- Actual native app exact-tree runs: **12 combinations** (three original assets x CPU/GPU x D3D12/Vulkan), each 31 sampled poses and three renderer readbacks at 960x640. Every combination visually changed during playback. Loop walker end matches start. Imported CPU/GPU max component difference at readbacks <= **2.38419e-7** (positions, normals and tangents). Comparing 18 matched CPU/GPU image pairs: **11 bit-identical RGB pairs; remaining pairs differ at only one pixel** (sleeve maximum one RGB level, walker maximum 27 due to edge/coverage rounding). This is a bounded diagnostic, not global renderer equivalence. CPU/GPU image test uses flat geometry shading, not PBR animation.
- 31-pose sequences completed in a fraction of a second including three readback captures on this small fixture; interactive player has real elapsed-time playback but no claim of production FPS with large meshes, crowds or zero-copy GPU frame ownership.

Assets and generators: [FBX fixture](../tests/assets/interchange_fbx_skin/export_blender_fixture.py), [GLB walker](../tests/assets/interchange_skin/export_blender_character.py), [GPU test](../tests/skin_gpu_tests.cpp), [shader generation/check](../tests/skin_gpu_compile.py), [native preview](../apps/engine/skin_preview.cpp).

## CI portability correction (2026-12-22)

The original Batch 6 Windows and Linux GCC hosted jobs passed. Linux Clang rejected two ufbx vector aggregate initializations under -Werror,-Wmissing-braces. The correction assigns the three components explicitly (cross product and tangent projection), preserving the math and retaining the warning gate. Windows Clang syntax checking with -Wall -Wextra -Werror -Wmissing-braces passed, and the 20-case portable Windows MSVC and Linux GCC suites each passed again. Hosted verification of the correction is a separate gate.

## Remaining full qualification

No BAP format entry is marked fully complete. FBX extra materials, geometry edge cases and alternate deformers/texture paths; glTF >4 influence sets and morphs; editable rigs/animation/retargeting, animation blending and state graphs; zero-copy GPU render integration and shared scene/GPU resource lifetime, large-character/crowd performance, animated PBR/lighting/shadow parity, cooked game runtime, physical Linux GPU rendering. Gameplay and editor are not claimed production ready. The current preview is deliberately separate from downstream games.

Sources: [Khronos glTF core specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#skins), pinned ufbx source in repository, and actual local engine/Blender outputs documented above.

**Successor:** [Batch 7 native GPU-resident render and animation](BLACK_ASSET_INTERCHANGE_BATCH_07.md) removes normal-frame deformed vertex readback in the dedicated preview and adds morphs and transitions. Batch 6 metrics above remain historical.

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
