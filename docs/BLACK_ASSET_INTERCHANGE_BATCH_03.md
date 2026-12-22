# Essential 3D interchange - Batch 3 (2026-12-22)

**Expanded attribute, texture and motion ingress; full native support remains open.** See [Batch 2](BLACK_ASSET_INTERCHANGE_BATCH_02.md) for multi-part static import, real Blender fixtures and the full-coverage checklist. This batch closes several gaps in real artist files without claiming full scene, skeletal, morph or visual parity.

## Implemented

| Format / subsystem | New capability | Boundary |
| --- | --- | --- |
| GLB / glTF | Sparse accessors (including implicit all-zero base) in float attributes, normalized UV and primitive index streams; strict ordered sparse indices and per-buffer alignment/extent; core COLOR_0 FLOAT or normalized U8/U16 VEC3/VEC4 RGB retained | Nonopaque vertex alpha and simultaneous custom AO/vertex color fail explicitly; no skin/morph/animated GLB/glTF import; unrelated extensions/extra streams remain limited |
| OBJ | Smoothing groups and area-weighted generated normals across UV/material seams; default/off/0 flat polygons; on aliases group 1; named groups, authored normals preserved; RGB convention v x y z r g b | Mixed authored/missing normals rejected; color alpha and freeform curves/surfaces remain open. OBJ source object/group face spans retained, and parts split by object, group set and material instead of material alone |
| FBX static | Single-layer vertex RGB, authored tangent/bitangent basis and mirrored/nonuniform handedness; UV0 base-color, emissive and normal maps including embedded/root-contained PNG or JPEG, with normal-map green conversion when flipping V | Nonopaque vertex alpha, extra UV/color sets, layered or transformed maps and unsupported texture channels rejected; normal map needs valid tangent basis. MeshData still a static geometry representation |
| FBX motion | Retained native CPU FBX hierarchy and source IDs, parent indices, local/world/geometry matrices, mesh/bone/camera/light flags, animation stack durations; evaluate authored node-pose at arbitrary valid clip time | Geometry loading and skin/morph/cache evaluation disabled in this independent motion metadata path. Not real-time game animation, skeletal deformation, editable curve channels, or native glTF animation |
| JPEG image codec | All five format lanes can decode supported JPEG texture payloads through one bounded shared CPU image decoder | 8-bit RGB/YCbCr/grayscale baseline/progressive JPEG only; no CMYK/high precision, EXIF orientation or ICC conversion; avoid claiming visual color matching |

## Use it

- `black_asset_inspect --parts <mesh-file>` for static scenes; object/group/material partitions retain labels for OBJ.
- `black_asset_inspect --materials <library.mtl>` for standalone material libraries.
- `black_asset_inspect --motion <scene.fbx>` lists FBX nodes and clip metadata and demonstrates authored endpoint node poses. C++ `FbxMotionSourceV1::Load`, `RestPose`, `Clips` and `Sample(clipIndex, secondsFromClipStart, output, error)` load once and sample arbitrary times. Failed loads and samples preserve the previous result. This metadata can be used as the basis for future editable hierarchy and animation work, not as a substitute for rigged gameplay.

## Dependency and safety

- libjpeg-turbo 3.2.1 official source tarball vendored offline, SHA-256 `c27ad72a68da151177929aa969ae773a2da5ac2af9ce946079314fdac8cece7f` matched to upstream release asset digest. [Release](https://github.com/libjpeg-turbo/libjpeg-turbo/releases/tag/3.2.1) / [license and build provenance](../engine/third_party/libjpeg-turbo/README.md). CMake builds the pinned archive in an independent ExternalProject, in line with upstream's build integration requirement; static library, no runtime dependency download, SIMD disabled for this first portable baseline.
- JPEG wrapper caps 32 MiB input, 8192 per dimension, 16 MiPixels, 128 MiB decoder-memory parameter and 100 progressive scans; warnings stop the decode. Each adapter retains its own stricter file/dependency and decoded-image budgets; glTF declared/URI MIME and signature must match. These limits are not a security certification or isolated hostile-file worker.
- FBX motion file input 128 MiB, parser/evaluator per allocator 256 MiB, hierarchy depth 128, at most 8192 nodes, 256 clips, 2 million curve keys and 1 hour per clip. No external files or embedded payload loads in the motion-only path; evaluation validates stable node identity and parent mapping, finite matrices and time range.
- Sparse accessors read from validated source buffers and overlays without densifying intermediate inputs, strict order and bounds before output. Vertex attributes remain subject to existing CPU MeshData contract.

## Evidence

- Existing real two-object Blender multi-material panel fixture still imports 3 material parts and 4 triangles in all geometry formats, with matching world bounds and +Y normals. Native Windows CPU Scene acceptance and legacy representative OBJ/LOD remain tested.
- New synthetic OBJ fixture explicitly reuses one material across different object/group combinations and produces three separate partitions. Tests cover hard-edge/off/0 and distinct groups, area-weighted smooth edges, UV/material seams, original authored normals, transactional mixed streams, RGB and quoted object/group metadata. Terrain inputs lacking both vn and s now correctly get flat-default splits instead of silently shared smoothing; this may increase vertex counts. Author s 1 if smooth/shared normals are intended.
- New genuine Blender FBX fidelity fixture tests authored RGB, mirrored tangent w, normal/emissive/base-color pixels and normal-map Y conversion. Unsupported extra UV sets and missing tangent basis cannot mutate prior output. Adjacent generator scripts reproduce the authored fixture; absolute machine-specific filenames in checked-in textured binary records were sanitized with same-length placeholders, then tested.
- Real Blender animated FBX fixture: an animated parent travels from X=0 to X=2 over one second; child travels X=1 to X=3 at Z=-3 and rotates 90 degrees. Tests sample start/mid/end, validate parent identity and engine matrix convention, and reject out-of-range time. No skin deformation or editor playback is claimed.
- Synthetic baseline/progressive JPEG red/green swatches and grayscale are decoded to RGBA8 and checked with appropriate lossy tolerances. Truncated payload preserves previous decoded image. Actual GLB/binary-embedded, glTF/local, OBJ/MTL/standalone and Blender embedded FBX JPEG texture imports run through the same shared decoder; tests assert dimensions and materials. The sanitized FBX embeds a synthetic image.

## Remaining full support

Do not mark BAP-F001, F002, F003 or overlapping F095 fully complete. Highest remaining work: glTF and FBX editable scene graph, skeletons and weights, rigged/morph animation import and playback; glTF extra vertex/alpha and material extensions, texture transforms and primitive modes; FBX more texture channels and exporter/version fixtures; OBJ freeform surfaces/curves and classic material semantics; full PNG variants; all formats' rendering comparisons, saved/reopened editable assets, reimport/cook and packaged runtime. [Batch 2 full coverage checklist](BLACK_ASSET_INTERCHANGE_BATCH_02.md#full-coverage-completion-checklist) remains the detailed acceptance plan.

## Verification

- Local Windows MSVC 19.44, CMake/Ninja: 12 portable CTest cases passed, plus 2 native CPU tests (OBJ/LOD and Scene acceptance).
- Before shared JPEG integration, the complete sparse/color, motion, FBX attributes and OBJ normals/object-group corpus passed GCC 15.2 on Ubuntu WSL; glTF also passed ASan/UBSan. Integrated pinned JPEG build subsequently passed all 12 portable CTest cases with CMake 3.31.8, GCC 15.2 and warnings as errors on Ubuntu WSL, from the same vendored archive.
- Hosted Windows/GCC/Clang CI is a separate gate; no claim of GPU rendering, visual parity or full release qualification.

References: [Khronos glTF core specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html), [ufbx node transform animation/evaluation](https://ufbx.github.io/elements/nodes/), [libjpeg-turbo docs](https://libjpeg-turbo.org/Documentation/Documentation), [Black Asset Pipeline](BLACK_ASSET_PIPELINE_ROADMAP.md).

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
