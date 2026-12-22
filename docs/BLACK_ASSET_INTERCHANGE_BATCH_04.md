# Essential 3D interchange - Batch 4 (2026-12-22)

**Native GLB/glTF CPU node-motion sampling.** Complements the [FBX motion lane and attribute/texture work in Batch 3](BLACK_ASSET_INTERCHANGE_BATCH_03.md). This is a transform-animation milestone, not full rigged animation, editable scene import or runtime rendering support.

## Implementation contract

- `GltfMotionSourceV1` loads a bounded, immutable, reusable native GLB or JSON glTF 2.0 animation source. It shares the existing JSON/container, buffer/URI and sparse accessor validation rather than pulling in a second parser or a Blender runtime.
- `RestPose()` retains every source node in source order, source index, parent index, name, mesh/camera flags, local/world and geometry-world matrices. World transforms are evaluated from a validated topological order, independent of source index order. All scene roots are checked, but the motion API contains all nodes, not just the active scene.
- `Clips()` lists named clips; glTF starts at time zero with duration equal to the latest referenced key. Channels with narrower key ranges hold their first or last authored value outside their own range. Unanimated node properties retain their rest values.
- `Sample(clipIndex, seconds, output, error)` supports translation and scale `LINEAR`, rotation shortest-arc spherical interpolation, `STEP`, and time-scaled Hermite `CUBICSPLINE` including normalized cubic quaternion results. Matrix-form nodes are retained only if unanimated. Data follows glTF XYZW quaternions and engine row-vector, right-handed Y-up matrices.
- `ImportedMotionNodeV1` and `ImportedMotionClipV1` now live in a format-neutral header shared with FBX. The CLI `black_asset_inspect --motion <scene.glb|scene.gltf|scene.fbx>` selects the native motion loader and reports endpoint changes. The static-parts importer still refuses animated glTF instead of losing motion.
- Failed loads preserve the previous loaded document; failed sample requests preserve the caller's previous pose. Const sampling owns the temporary pose and never mutates the immutable source.

## Resource and validation boundaries

| Area | Policy |
| --- | --- |
| Source and buffers | Existing 128 MiB GLB / aggregate buffer limits, 8 MiB JSON, canonical local dependencies, no network fetches, bounded sparse overlays |
| Hierarchy | Up to 8192 nodes, 128 parent edges, reject cycles, duplicate/multiple parents, invalid scene roots and out-of-range references |
| Animation | 256 clips, at most 24576 channels/samplers per clip, aggregate 2 million decoded input/output elements, timeline 0 through 3600 seconds |
| Accessors | FLOAT SCALAR timestamps; strictly increasing nonnegative values; FLOAT VEC3/VEC4 data; count matches interpolation mode; cubic requires at least two keys; no bufferView stride/target on animation accessors |
| Poses | Reject nonfinite or out-of-range matrices and values, nonunit quaternion keys, duplicate node/path channels, animated matrix nodes and unsupported target/sampler extensions |
| Deliberately unsupported | Skin definitions, morph/weight animation, node extensions, geometry deformation, GPU playback, editable curve reconstruction, pose-driven scene rendering, saved/reimported rigs |

The limits provide bounded parsing and evaluation, not an isolated hostile-file sandbox. Unreferenced geometry/material resources are not imported by the pose-only lane. Cubic rotation results that approach a zero quaternion fail explicitly rather than fabricate an orientation.

## Reproducible evidence

- `tests/assets/interchange_motion/create_gltf_motion.py` generates original neutral, local-buffer glTF and embedded GLB. The child appears before its parent in the node table. At 1 s the parent translates 2 m, child world X=3 m and Y=1.5 m from the time-scaled cubic tangent; rotation is 90 degrees. At 2 s the child reaches (5,2,0), and STEP scale is 2. A nonanimated matrix node stays at X=7 m.
- Additional clips prove antipodal quaternion signs take the shortest arc and cubic quaternion outputs normalize to the expected orientation. Time zero precedes a later-start STEP channel; endpoints hold their values.
- Six malformed asset fixtures (cycle, duplicate channel, weights, mismatched type, animated matrix, decreasing time) and invalid sample times/clip indices verify transactional behavior.
- `export_gltf_motion.py` produced a genuine Blender 5.2.2 GLB with independent MovingRoot/ChildPanel clips (about 1.04167 seconds due to authored frame range). Native CPU checks prove child follows its parent from X=1 to X=3 at Z=-3 and the child action rotates by 90 degrees. No mesh deformation is claimed.
- Local Windows and Ubuntu WSL GCC CMake targeted test results are recorded below. A fresh hosted CI run remains separate from local evidence.

## Verification

- Windows MSVC 19.44 / CMake Ninja CPU build: 14/14 targeted CTest cases passed, including original glTF/FBX/OBJ/JPEG/PNG lanes and both motion inspector modes.
- Windows native CPU scene and representative OBJ/LOD: 2/2 tests passed before the final compiler-warning-only FBX change.
- Ubuntu WSL GCC 15.2 / CMake 3.31.8, -Wall -Wextra -Wpedantic -Werror: 14/14 targeted cases passed.
- Batch 3 hosted Windows and GCC succeeded; Clang failed on three FBX aggregate-initializer missing-braces warnings. Batch 4 uses explicit member assignment for those ufbx vectors and reruns the local suite. Clang is not installed locally; the fresh hosted Clang gate is still required.

## Next gate

Do not mark BAP-F001, F002, F003 or F095 complete. Next: editable mesh-local hierarchy and stable node-to-instance bindings, glTF and FBX skeleton/joint weights and inverse bind transforms, CPU skin deformation with reference fixtures, morph weights, GPU/cook parity, material extensions and visual comparisons. Full acceptance remains defined in the [Batch 2 completion checklist](BLACK_ASSET_INTERCHANGE_BATCH_02.md#full-coverage-completion-checklist).

Reference: [Khronos glTF core specification, animation and Appendix C interpolation](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html).

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
