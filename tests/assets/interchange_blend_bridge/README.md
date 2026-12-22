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
rigs. Animated profile requires skinned meshes and sampled scene animation;
8 maximum normalized weights, no dual quaternion deformation, no mixed rigid
mesh parts. Scene clips begin at game time zero. Native curves are exact relative
to the exported GLB, not original Blender authoring F-curves. Materials limited
to simple Principled with scalar RGB/roughness/metallic, optional packed sRGB
PNG/JPEG base texture, no extra node graph or non-default shader inputs.
Maximum 16 MiB per packed image and 32 MiB used-image aggregate.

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
cooked 256 MiB, log 1 MiB, default 120 seconds). There is no OS process-tree
sandbox, memory cap, network isolation or hostile parser/fuzz certification.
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

Windows: nine portable tests and integration acceptance passed; static 2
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
