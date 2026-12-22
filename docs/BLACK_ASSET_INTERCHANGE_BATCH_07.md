# Batch 7: GPU-resident animation, locomotion and morph targets

**2026-12-22 | Engine-only implementation and bounded native diagnostic qualification**. Follows [Batch 6](BLACK_ASSET_INTERCHANGE_BATCH_06.md). The previous GPU skinning path read deformed mesh data to the CPU and reuploaded it for rendering; that path remains useful for diagnostics, while the new native path does not require that transfer.

![Actual native Vulkan CPU/GPU captures](media/animation-batch7-native-proof.png)

## Five deliverables

1. **GPU-resident skin and morph deformation**: immutable geometry, indices, rig attributes and dense morph deltas upload once. Per frame, upload only the palette and morph weights. On the same native D3D12/Vulkan device and command list, dispatch compute and transition the resulting 24-byte position/color vertex stream directly from StorageReadWrite to VertexRead, then rasterize. No deformed vertex readback and reupload during normal frames; optional verification reads the per-vertex status tail and final framebuffer, not the mesh. CPU and synchronous GPU diagnostic paths remain explicit. This is a dedicated flat-color RHI preview; PBR, shadow, motion-vector, renderer Scene integration, shared mesh caches and production game packaging are not implied.
2. **Animation blending**: format-neutral local TRS decomposition with shortest-path quaternion interpolation, translation and scale interpolation, and parent-before-child recomposition even when node order is unsorted. Geometry offsets preserved; rejects invalid hierarchy, shear, singular matrices, incompatible reflection parity or scale crossing zero. Exact endpoints and transactional failure handling. Tested in original node and skin fixtures.
3. **State graph and root motion**: caller-configured clip states and allowed directed transitions, fixed-duration crossfades, rates, loop/clamp transport, exact multi-loop translation deltas for a selected parent-local node, optional extraction axes and in-place reconstructed hierarchies. Source/destination blend during transitions uses mean fade weight over simulation step. No automatic gameplay condition evaluation, interrupted-transition pose capture, rotation extraction, stride synchronization, IK or retargeting. The preview visualizes the in-place pose and reports accumulated root displacement; a gameplay controller can consume the parent-space delta. No real character controller/root-motion physics integration claimed.
4. **Morph targets and facial animation**: native GLB/glTF core signed weighted POSITION/NORMAL/TANGENT deltas, sparse accessors, named targets, mesh defaults and per-node overrides, STEP/LINEAR/CUBICSPLINE weight channels and node-indexed blending. Apply deltas in bind space before skinning, normalize and orthogonalize directional attributes and preserve tangent handedness. CPU reference supports morph-only and combined skeletal geometry. GPU-resident preview packs immutable morph delta streams, uploads only per-mesh signed weights, and supports all three delta semantics, including mixed skeletal + shape-key animation. Morph-only parts use a synthetic single-joint identity-weight stream with the node geometry transform; this is a preview adapter, not an authored bone. FBX blendshapes and non-core extension acceptance remain open.
5. **Large-rig and crowd checks**: independent position and direction checks and repeatable CPU timings for 128/256-joint generated palettes, 65,536 vertices on one rig and 32 characters of 4,096 vertices (131,072 total). Native RHI GPU scale workload uses the same procedural fixture with actual compute-to-vertex rasterization and start/end status checks. Separate real imported 11-joint 1,088-vertex walkers animate independently phased samples for 1, 16 and 32 characters. No rendered crowds are instanced or batched into one mesh; no extrapolated production frame rate.

## Data and resource contract

- Engine [animation runtime](../engine/animation_runtime.h) accepts source rest pose and clip metadata, explicit state/transition edges and an application-owned sampler. The frame returns pose, source/target state and time, alpha, root delta and ended status. Outputs are transactional; callers use world palette from pose joint indices and inverse bind.
- [glTF morph API](../engine/gltf_skin_import.h) exposes part morph targets and node-indexed weights; CPU `MorphBindMeshV1`, `BlendMorphWeightsV1` and `DeformPose` can be used without the preview. Limits deliberately reject unsupported data rather than silently discarding attributes.
- [GPU API](../engine/skin_gpu.h) `SkinGpuResidentRendererV1::Open/AddMesh/Render/Resize` owns its device and resource lifetime on one thread. Per-mesh limits: 65,536 vertices, 8,192 joint matrices, 64 dense morph targets. Scene budgets: 256 mesh parts, 1,048,576 total vertices, 6,000,000 indices, 262,144 palette matrices and 96 MB packed morph deltas. Validate all palette/weight inputs before queueing updates. Invalid GPU vertex transforms are conspicuous magenta in normal rendering and rejected via per-vertex statuses during optional verification. Queue ordered upload and backend frame fences govern buffer reuse; the native flat stream does not expose deformed normal/tangent buffers to a PBR pipeline.
- The CPU scene preview uses reusable stable mesh handles and snapshots; it remains an independently exercised fallback, not an automatic silent recovery from a GPU error.

## Actual authored and derived inputs

- Original [Blender walker](../tests/assets/interchange_skin/export_blender_character.py) has 11 joints and 1,088 split native vertices. [Locomotion fixture generator](../tests/assets/interchange_skin/make_locomotion_fixture.py) derives Idle (2 s and 0 m), Walk (2 s and -1.3 m Z), and Run (1 s and -2.1 m Z) from the authored original animation, preserving bind geometry. The derived clips are a regression fixture, not professional motion-capture animation. The independent integrated test checks 1,088 vertices for in-place extraction (max error 1.78814e-7 m), walk wrap (-1.365 m across 2.1 s), run multiple wraps (-4.2 m across 2 s), and transitions.
- [Original Blender face + armature fixture](../tests/assets/interchange_morph/export_blender_face.py) exports actual Blender shape keys and armature. Combining two Blender-exported clips into a third synchronizes existing samplers unchanged. Five independently evaluated depsgraph frames with 289 native split vertices match bidirectionally with maximum CPU point error 4.7707e-8 m. The [analytic fixture generator](../tests/assets/interchange_morph/generate_fixtures.py) tests signed sparse morphs, weight defaults, override, all three interpolation modes, missing/degenerate streams and malformed data; six invalid inputs preserve prior source state.
- Reference P/N/T morph test and native GPU tests include unsigned/negative weight motion, shade change, invalid target count/NaN, invalid delta length and degenerate tangent failure; valid following frames recover. The native orientation regression checks vertical and horizontal motion. Comparing actual CPU/GPU images caught the Vulkan clip-Y adaptation missing from the first resident pass; the corrected path now uses the same camera convention as the conventional Renderer. Final overlap is gated by the reproducible [native capture comparison](../tools/render_animation_batch7_evidence.py).

## Launch and verify

From an x64 Visual Studio developer shell:
```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target black_skin_preview skin_gpu_resident_tests skin_gpu_scale_benchmark --parallel 3
build/Release/black_skin_preview.exe --vulkan --gpu-skin --locomotion
build/Release/black_skin_preview.exe --d3d12 --cpu-skin --locomotion
build/Release/black_skin_preview.exe --vulkan --gpu-skin --asset tests/assets/interchange_morph/blender_face.glb --clip 2
build/Release/black_skin_preview.exe --vulkan --gpu-skin --crowd 32
build/Release/black_skin_preview.exe --vulkan --gpu-skin --verify-transitions --verify new-proof-folder
build/Release/black_skin_preview.exe --d3d12 --gpu-skin --crowd 32 --benchmark --verify new-crowd-proof
build/Release/skin_gpu_scale_benchmark.exe vulkan --full
build/Release/skin_gpu_scale_benchmark.exe d3d12 --full
```
For Ninja use build/ directly instead of build/Release/. Space pause/play; N next state/clip, R reset; Up/Down rate. Ordinary clip mode also supports left/right seek and L looping. Locomotion mode demonstrates explicit requested transitions (N); root displacement is extracted and shown in title rather than moved through a physics scene. `--gpu-readback` retains Batch 6 synchronous path for skeletal-only comparison. Use `--cpu-skin` for fallback. Verification output folders must be new.

For portable qualification:
```sh
cmake -S . -B build-cpu -DBLACK_ENGINE_CPU_ONLY=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-cpu --target animation_runtime_tests gltf_morph_import_tests skin_scale_benchmark
ctest --test-dir build-cpu -R '^(animation_runtime|gltf_morph_import|skin_scale_benchmark_smoke)$' --output-on-failure
build-cpu/skin_scale_benchmark --full
```

## Verification and performance measurement

Native metrics are short, bounded runs on THINKCOCO's RTX 4060 Laptop GPU and actual MSVC native binaries. Submit p50/p95 are host time including pose/palette evaluation (and CPU deformation/upload in CPU mode), queue submission and presentation; they are not isolated GPU execution timestamps or gameplay FPS. Batch wall time includes verification checkpoints with GPU fence waits and framebuffer reads. Scale results use different raster and validation work than CPU-oracle-only timings; do not treat these as matched end-to-end speedups. No timing pass threshold is universal. See data below.

## Remaining production gates

- Native direct-render integration into full renderer Scene/PBR pipeline including skeletal normals/tangents, animated lighting/shadows, motion vectors, culling bounds, resource ownership, multi-frame lifetime, shared palette/model caches and instancing/LOD.
- More complete glTF semantics (>4 influences, extensions), FBX textured rigs and blendshapes, editable rig/clip authoring, animation events, blend trees, motion matching/retargeting, IK, root rotation/camera/game-controller integration, asset bake/reimport and packaged game playback.
- Physical Linux Vulkan animation execution, user-facing Linux preview and full platform parity. Portable CPU tests are cross-platform; host GPU code strict GCC compilation is not a physical Linux GPU run. Windows CI can compile native paths but does not execute hardware GPU tests.
- All five essential file extensions remain partial qualification; no BAP checklist entry is marked fully qualified.

## Native evidence ledger (final upright pass)

- Native Windows exact-tree build and all 4 hardware GPU tests passed (resident and synchronous compute on D3D12/Vulkan).
- 26 actual native preview runs, separately for both APIs: CPU and GPU transitions, combined Blender face, standalone morph and 1/16/32 imported walkers; plus GPU FBX ribbon on each API. All 24 silhouette comparisons (four cases x three checkpoints x two APIs) matched **100% foreground overlap**. Background colors differ; not a claim of full shaded pixel parity.
- Transition proof: 66 pose frames, 9 intermediate blend frames, all three state visits, -5.5 m accumulated Z root displacement in each of four CPU/GPU/backend runs. The two shader implementations share orientation convention after the camera correction.

### Native imported preview

| Backend | Workload | Mode | Vertices | Characters | Submit p50 ms | p95 ms | Batch wall ms | Frames incl checkpoints |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| vulkan | transitions | cpu | 1088 | 1 | 0.8772 | 1.2121 | 169.58 | 66 |
| vulkan | blender_face.glb | cpu | 289 | 1 | 0.7652 | 0.9409 | 212.94 | 121 |
| vulkan | face.gltf | cpu | 6 | 1 | 0.6851 | 0.8938 | 187.619 | 121 |
| vulkan | crowd 1 | cpu | 1088 | 1 | 0.8381 | 1.2243 | 217.493 | 121 |
| vulkan | crowd 16 | cpu | 17408 | 16 | 3.5594 | 6.2655 | 586.243 | 121 |
| vulkan | crowd 32 | cpu | 34816 | 32 | 8.8076 | 15.235 | 1292.65 | 121 |
| vulkan | transitions | resident-gpu | 1088 | 1 | 0.4417 | 0.9401 | 117.318 | 66 |
| vulkan | blender_face.glb | resident-gpu | 289 | 1 | 0.4294 | 0.8033 | 140.191 | 121 |
| vulkan | face.gltf | resident-gpu | 6 | 1 | 0.4327 | 0.5542 | 136.695 | 121 |
| vulkan | crowd 1 | resident-gpu | 1088 | 1 | 0.4372 | 0.6431 | 137.134 | 121 |
| vulkan | crowd 16 | resident-gpu | 17408 | 16 | 0.4479 | 0.9325 | 146.938 | 121 |
| vulkan | crowd 32 | resident-gpu | 34816 | 32 | 0.4311 | 0.7894 | 139.55 | 121 |
| vulkan | FBX | resident-gpu | 8 | 1 | 0.4551 | 1.8339 | 120.009 | 31 |
| d3d12 | transitions | cpu | 1088 | 1 | 3.2849 | 4.3479 | 309.381 | 66 |
| d3d12 | blender_face.glb | cpu | 289 | 1 | 3.1916 | 4.1214 | 478.325 | 121 |
| d3d12 | face.gltf | cpu | 6 | 1 | 2.6022 | 3.0831 | 399.272 | 121 |
| d3d12 | crowd 1 | cpu | 1088 | 1 | 3.2218 | 4.2864 | 488.06 | 121 |
| d3d12 | crowd 16 | cpu | 17408 | 16 | 8.1111 | 9.8036 | 1062.72 | 121 |
| d3d12 | crowd 32 | cpu | 34816 | 32 | 13.2402 | 20.6158 | 1797.14 | 121 |
| d3d12 | transitions | resident-gpu | 1088 | 1 | 0.3941 | 0.6464 | 99.4549 | 66 |
| d3d12 | blender_face.glb | resident-gpu | 289 | 1 | 0.3742 | 0.6491 | 118.307 | 121 |
| d3d12 | face.gltf | resident-gpu | 6 | 1 | 0.3713 | 0.6942 | 123.264 | 121 |
| d3d12 | crowd 1 | resident-gpu | 1088 | 1 | 0.379 | 0.5509 | 120.449 | 121 |
| d3d12 | crowd 16 | resident-gpu | 17408 | 16 | 0.3869 | 0.858 | 124.561 | 121 |
| d3d12 | crowd 32 | resident-gpu | 34816 | 32 | 0.4797 | 1.6517 | 142.636 | 121 |
| d3d12 | FBX | resident-gpu | 8 | 1 | 0.4877 | 1.771 | 92.2177 | 31 |

### Native generated scale workload

| Backend | Scenario | Vertices per character | Joints | Characters | Submit p50 ms | p95 ms | Batch wall ms | Frames incl checkpoints |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| vulkan | single-medium-rig | 4096 | 128 | 1 | 0.321 | 1.540 | 74.278 | 121 |
| vulkan | single-large-rig | 65536 | 256 | 1 | 0.326 | 0.744 | 43.420 | 61 |
| vulkan | crowd-16 | 4096 | 128 | 16 | 0.379 | 0.892 | 43.491 | 61 |
| vulkan | crowd-32 | 4096 | 128 | 32 | 0.500 | 0.907 | 49.980 | 61 |
| d3d12 | single-medium-rig | 4096 | 128 | 1 | 0.261 | 0.914 | 54.186 | 121 |
| d3d12 | single-large-rig | 65536 | 256 | 1 | 0.336 | 0.756 | 37.209 | 61 |
| d3d12 | crowd-16 | 4096 | 128 | 16 | 0.398 | 1.000 | 48.901 | 61 |
| d3d12 | crowd-32 | 4096 | 128 | 32 | 0.494 | 0.694 | 48.728 | 61 |

All eight scale cases completed actual native rendering and changing start/end image hashes. The 32-character GPU scale run covers 131,072 vertices and 4,096 palette matrices (128 per character). Hardware temperature checked between backend runs, stayed below 60 C; no FPS extrapolation.

### Portable CPU deformation-only scale

Windows MSVC portable and Ubuntu WSL GCC strict builds each passed **24/24** targeted CTest cases after all source changes. The portable scale fixture verifies independent weighted-position and normalized direction samples on every frame, retained topology and finite output. Final Windows/Linux deformation-only measurements:

| Host | Scenario | Vertices/character | Joints | Characters | p50 ms | p95 ms | Max abs position error (m) |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Windows MSVC | single-medium-rig | 4096 | 128 | 1 | 0.419 | 0.435 | 1.188e-07 |
| Windows MSVC | single-large-rig | 65536 | 256 | 1 | 6.099 | 8.980 | 1.162e-07 |
| Windows MSVC | crowd-16 | 4096 | 128 | 16 | 5.227 | 11.459 | 9.537e-07 |
| Windows MSVC | crowd-32 | 4096 | 128 | 32 | 10.857 | 20.283 | 9.537e-07 |
| Ubuntu WSL GCC | single-medium-rig | 4096 | 128 | 1 | 0.289 | 0.339 | 1.188e-07 |
| Ubuntu WSL GCC | single-large-rig | 65536 | 256 | 1 | 4.961 | 5.509 | 1.162e-07 |
| Ubuntu WSL GCC | crowd-16 | 4096 | 128 | 16 | 4.384 | 4.487 | 9.537e-07 |
| Ubuntu WSL GCC | crowd-32 | 4096 | 128 | 32 | 8.931 | 9.426 | 9.537e-07 |

GPU host implementation also passed GCC strict syntax compilation on Linux; not a Linux GPU dispatch claim.

**Successor:** [Batch 8 actual native Scene PBR animation](BLACK_ASSET_INTERCHANGE_BATCH_08.md) extends the ordinary renderer path beyond this historical flat preview. Advanced render modes, versioned cooking and Linux physical GPU remain separate gates.

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
