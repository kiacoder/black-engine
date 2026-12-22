# Blender closed-source-handoff regression profile

The importer here is an **optional external Blender-backed conversion tool**, not a
native .blend parser. Black Engine consumes the resulting GLB through the
existing native character cooker and plays an independent .bchar asset. This
profile is intentionally narrower than Blender authoring semantics and is not
certification for malicious documents or every Blender release.

## Qualified runtime and command

Pinned Blender 5.2.2 LTS build hash d13f752e3b9c; uncompressed version-1
5.2 blocks with the exact header BLENDER17-01v0502. A different build fails.
Supply the trusted local Blender executable, native cooker, and optional player
explicitly. Paths must be regular files; project root bounds source reads. The
new output's existing parent must support same-volume exclusive hard links.
Output must not already exist. Example:

```text
python tools/blender_asset_bridge.py --blender /path/to/blender --cook /path/to/black_character_cook --player /path/to/black_character_player --source /project/room.blend --project-root /project --output /output/room.bchar --mode static --trusted-local-project
```

Use animated instead of static for the tested mesh/armature profile.
JSON receipt includes source path relative to project, source SHA256, envelope
block count, Blender pinned version and build, authored counts, GLB and output
SHA256, output bytes, native cooker summary, and runtime verification state.
It is an optional tool, not magically enabled by file extension dispatch.

## Semantics

One scene, metric scale 1, mesh/empty or linear armature skin, finite transforms,
one or no UV sets, up to 256 scene objects, 100000 vertices, 300000 loops, 256 bones,
300 frame range, 1..120 fps integer base. Static profile refuses animation and
rigs. Animated profile requires skinned meshes with one armature, one or more active source actions and sampled scene animation; multiple skinned mesh instances with rigid animated mesh parts are qualified with the corrected native cooker. The profile validates exactly one action layer/strip and explicit slot for each active action, only finite supported object/bone TRS channels, no keyframe modifiers/mute or duplicate channels, and keys inside the sampled scene range. Eight maximum normalized weights, no dual quaternion deformation. Scene clips begin at game time zero and explicitly merge scene animation instead of silently splitting it by object. Native curves are exact relative
to the exported GLB, not original Blender authoring F-curves. Materials use a canonical Principled graph: scalar RGB/roughness/metallic; optional packed sRGB PNG/JPEG base color and emissive maps; packed Non-Color PNG/JPEG metallic/roughness map with one RGB Separate Color node (green to roughness, blue to metallic); packed Non-Color tangent normal with strength 0..1, shared implicit UV and repeat/linear sampling. No extra node graph or non-default unrelated shader inputs. Textured emission strength exactly 1. Maximum 16 MiB per packed image and 32 MiB encoded aggregate, 8192 per dimension and 64 MiB total decoded RGBA budget. PBR role names, mesh instance counts and each object?s exact triangulated material assignment are checked against emitted GLB; native part count must match GLB before publication.

Rejected rather than approximated: linked libraries, text scripts, stored
preferences/caches/media datablocks, unpacked external images, procedural nodes,
unsupported shader/material features, multiple scenes, modifiers other than
one qualified armature, constraints, NLA/drivers, physics, shape keys, lights,
cameras, vertex colors, and unsupported GLB extensions. Version checks are
mandatory.

## Threat boundaries

Only use with explicitly trusted locally authored project content. Host stages
the source, checks bounded envelope and denied block types before load, runs
Blender without shell, stdin, user addon/config paths or embedded autoexec, with
factory startup, disable-autoexec, use_scripts=False and load_ui=False. The
worker checks graph and dependencies before export; this is NOT proof that the
Blender loader cannot read external paths or execute vulnerable native code.
Logs, file sizes and per-process time are bounded (source 128 MiB, GLB 128 MiB,
cooked 256 MiB, log 1 MiB, default 120 seconds). Windows Job Objects limit committed memory to 4 GiB per subprocess and 6 GiB per job tree, terminate descendants on close; on Linux process group and address-space (8 GiB), file-size (256 MiB), and zero core-file limits are enforced. Windows child starts immediately before job assignment; job containment is not race-free. There is still no hostile-file OS access/network sandbox or hostile parser/fuzz certification.
Snapshot/output input hashes rechecked; staged source/GLB are removed before
native inspection/play; atomic exclusive output link prevents overwrites.
These checks do not claim perfect resistance to a hostile concurrent OS user.
Linux authoring requires a separately installed and qualified exact runtime.

## Reproduction and evidence

The fixture generator is original, authored in Blender independent of Black
Engine. It produces two static panels with three material parts and a tiny
packed PNG, plus a two-bone sleeve. Failure fixtures are deliberately procedural,
unpacked and text-bearing; generated on demand, not checked in with user paths.
Skin oracle is Blender evaluated dependency graph world-space positions,
converted to glTF axes; 84 points at frames 1/13/25, compared bidirectionally with
native CPU skin at 0/0.5/1 seconds. Current measured max errors:
4.44e-16 / 1.69e-7 / 2.38e-7 metres. Threshold 2e-5 m. The exporter initially
left the frame-1 offset in place, producing a ~0.0995 m midpoint error;
export_anim_slide_to_zero=True fixed the timeline regression.

```text
python tests/blender_asset_bridge_tests.py
python tests/blender_bridge_integration.py --blender /path/to/blender --cook /path/to/black_character_cook --player /path/to/black_character_player --inspect /path/to/black_asset_inspect
```

Batch 1 Windows: nine portable tests and integration acceptance passed; static 2
objects/3 native parts/4 triangles/16 embedded texture bytes; rig 2 bones/84
vertices/144 triangles/max 2 weights; source hashes unchanged, no-overwrite,
wrong mode, procedural/unpacked/text rejection and native runtime after ALL
fixture .blend/.glb files removed. WSL portable unit tests also passed. WSL native CPU headless runtime read both Windows-cooked assets without authoring files: static 10 vertices, 31 frames / 1 distinct pose; rig 84 vertices, 31 frames / 31 distinct poses. Both SELF_CONTAINED_CPU_PLAYBACK PASS; no graphics claim.
The native engine cook/player binaries must be built separately. This route
does not qualify Linux Blender host conversion until the exact Linux build is
available and independently passes integration acceptance.

References (official sources, checked 2026-12-22):

- https://docs.blender.org/manual/en/5.1/advanced/command_line/arguments.html
- https://docs.blender.org/manual/en/latest/addons/scene_gltf2.html
- https://developer.blender.org/docs/release_notes/5.0/core/
- https://github.com/blender/blender/blob/main/source/blender/blenloader_core/BLO_core_blend_header.hh
- https://github.com/blender/blender/blob/main/source/blender/blenloader_core/BLO_core_bhead.hh

The small preflight independently implements only the envelope fields; it does
not embed Blender source code or claim SDNA or native Blender import.

## Batch 2 qualification (December 22, 2026)

- Real independent Blender PBR fixture: 2 objects, 2 materials, 3 native parts,
  4 triangles, 4 distinct canonical 2x2 packed maps. Native cooked serialized
  payload contains exact RGBA values independently authored for base
  (40,100,180), metallic/roughness (255,64,192), normal (128,128,255),
  emission (10,200,30), opaque alpha. Source expected color encodings sRGB,
  linear, linear, sRGB and tangent-map strength 0.65 all checked in the cooked
  archive; exact 64 material bytes. Swapped roughness channel rejected.
- Multiple meshes under a single animated armature: 168 Blender-authored
  vertices and 288 native triangles across 2 native parts, 1 clip. Blender
  dependency-graph reference at frames 1/13/25 vs native GLB CPU world poses
  at 0/0.5/1 s measured 4.44e-16 / 1.69e-7 / 3.00e-7 m.
- Found and failed closed on previous native mixed-rig GLB behavior:
  172 authored vertices (two sleeves and moving rigid tag) produced only
  168 cooked vertices/two parts, losing the tag despite success. Native part accounting detects such silent loss. Batch 2 corresponding native correction preserves the third part; real independent mixed scene output has 172 vertices, 290 triangles, one exact scene-timeline clip and all 31 sampled CPU poses distinct; Blender oracle max 3.00e-7 m. Actual old-cooker CLI rejection verified: NATIVE_PART_ACCOUNTING, expected 3; no .bchar created. Corrected final bridge output plays on Windows and WSL (172 vertices, 31 distinct samples); no GPU claim. Scene export now
  explicitly sets export_anim_scene_split_object=False so a scene timeline
  is not split into independent object clips.
- Full regenerated fixture integration exercised original static/single rig,
  four-map PBR, multi-skin, mixed rig/rigid, wrong canonical map channels, unsupported non-transform visibility action, actual compressed, linked-library, text/unsafe dependency
  and procedural source refusal, existing-output preservation, nine independent
  skin-frame comparisons and native playback after source removal. Linux
  exact Blender executable is not installed; no Linux authoring claim.
- Twelve portable tests pass Windows and WSL, additionally exercising mismatched source/export/native
  part counts, material map role mismatches, and descendant cancellation.
