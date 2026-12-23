# Blender closed-source-handoff regression profile

The importer here is an **optional external Blender-backed conversion tool**, not a
native .blend parser. Black Engine consumes the resulting GLB through the
existing native character cooker and plays an independent .bchar asset. This
profile is intentionally narrower than Blender authoring semantics and is not
certification for malicious documents or every Blender release.

## Qualified runtime and command

Pinned runtimes: Blender 5.2.2 LTS d13f752e3b9c and latest stable Blender 5.3.0 02f0899d78e3. Exact uncompressed version-1 source envelopes BLENDER17-01v0502 (source subversion 5.2.45) and BLENDER17-01v0503 (source subversion 5.3.31). Source header is checked before load and source data subversion after isolated load. See the qualified pair table below. Optional explicit --allow-compressed validates Blender seekable Zstd frames, decompresses to a private raw file, then applies the same envelope scan. Unqualified source/host pairs and data subversions, gzip, externally wrapped compression and unknown formats fail.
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
rigs. Animated profile requires skinned meshes with one to eight used independent armatures (same aggregate bone limit), one or more active source actions and sampled scene animation; multiple skinned mesh instances with rigid animated mesh parts are qualified with the corrected native cooker. The profile validates exactly one action layer/strip and explicit slot for each active action, only finite supported object/bone TRS channels, no keyframe modifiers/mute or duplicate channels, and keys inside the sampled scene range. Eight maximum normalized weights, no dual quaternion deformation. Scene clips begin at game time zero and explicitly merge scene animation instead of silently splitting it by object. Native curves are exact relative
to the exported GLB, not original Blender authoring F-curves. Materials use a canonical Principled graph: scalar RGB/roughness/metallic; optional packed sRGB PNG/JPEG base color and emissive maps; packed Non-Color PNG/JPEG metallic/roughness map with one RGB Separate Color node (green to roughness, blue to metallic); packed Non-Color tangent normal with strength 0..1, shared implicit UV and repeat/linear sampling. No extra node graph or non-default unrelated shader inputs. Textured emission strength exactly 1. Maximum 16 MiB per packed image and 32 MiB encoded aggregate, 8192 per dimension and 64 MiB total decoded RGBA budget. PBR role names, mesh instance counts and each object?s exact triangulated material assignment are checked against emitted GLB; native part count must match GLB before publication.

Rejected rather than approximated: linked libraries, text scripts, stored
preferences/caches/media datablocks, unpacked external images, procedural nodes,
unsupported shader/material features, multiple scenes, modifiers other than bounded evaluated static Mirror/fixed Array/Triangulate chains or
one qualified linear armature per animated mesh, constraints, NLA/drivers, physics, shape keys outside Batch 24's bounded relative profile, lights,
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
cooked 256 MiB, log 1 MiB, default 120 seconds). Windows Job Objects limit committed memory to 4 GiB per subprocess and 6 GiB per job tree, terminate descendants on close; on Linux process group and address-space (8 GiB), file-size (256 MiB), and zero core-file limits are enforced. Windows workers are now created suspended, assigned to the Job Object before their primary thread may resume, and rejected without executing child code if assignment fails. Cleanup terminates and drains the process tree before staging removal. Private stage aggregate polling caps 768 MiB and 2048 entries and rejects links/reparse points/nonregular outputs; this is not an OS disk quota or hostile concurrent-process defense. There is still no qualified hostile-file OS access/network sandbox or hostile parser/fuzz certification for Blender conversion.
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
The native engine cook/player binaries must be built separately. At Batch 1 the Linux Blender host conversion was still unqualified; the exact Linux build and actual host acceptance were established in Batch 4 (below).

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
  skin-frame comparisons and native playback after source removal. At Batch 2 the Linux exact Blender executable was not installed; actual Linux authoring was qualified in Batch 4.
- Twelve portable tests pass Windows and WSL, additionally exercising mismatched source/export/native
  part counts, material map role mismatches, and descendant cancellation.

## Batch 4: compressed sources, evaluated geometry and independent rigs

- Optional --allow-compressed handles actual Blender seekable Zstandard saves only.
  Terminal no-checksum table magic/descriptor/count/extents validated, each
  frame exact-size independently decoded (no dictionary, window <=16 MiB,
  per-frame compressed/decompressed <=16 MiB, total <=128 MiB, <=8192 frames).
  Windows CPython 3.12 optional pinned zstandard 0.25.0 package; Python 3.14
  stdlib compression.zstd is used directly. Install optional 3.12 wheel with
  pip install --require-hashes --only-binary=:all: -r tools/blender_zstd_requirements.txt.
  Receipt hashes compressed source and decoded raw envelope separately. Raw
  temporary source alone reaches Blender. Actual compressed four-map PBR has
  three frames and byte-identical native asset to uncompressed input. Malformed
  compressed tails/truncation/table extents, incorrect declared sizes and
  missing opt-in refuse; no generic compressed format support.
- Static modifier snapshot: up to four enabled Mirror (no external object or
  bisect), fixed Array (count 1..16, no offset object/curve/caps), Triangulate.
  Worst-case geometry and aggregate authored/evaluated loops/vertices are
  bounded. Blender dependency graph evaluated geometry is captured privately
  and replaces only private scene data before export; source .blend unchanged.
  Oracle with 5 authored to 30 evaluated vertices, 18 triangles, 2 material
  buckets (6/12 triangles) reproduced across Windows/WSL native output.
  Linux independently compared actual cooked triangle geometry against
  original Windows Blender oracle, max 2.665e-7 m. Native split vertex count 54.
  Non-fixed Array and excess counts are rejected. No time-varying/procedural
  geometry nodes, animated modifier stack or arbitrary modifiers claimed.
- Multiple independent armatures: actual two-rig Blender fixture, 2 separate
  actions, 2 skin owners and disjoint joint IDs, 4 bones, 168 vertices and
  288 triangles under one merged exact-runtime Scene clip. Per-object/skin
  owner names, joint names and descendants, disjoint joint IDs, exported
  skin/mesh counts and downstream native skin/part counts checked. Direct
  native independent reference compares at 0/.5/1 seconds (max 3.60e-7 m),
  and both runtime paths pass source-free playback. Bridge cooks at 120 Hz.
- Final actual Windows and Linux pinned Blender 5.2.2 d13f752e3b9c host
  conversion both proven, not merely Linux replay of Windows output. Same
  original source for each test yields byte-identical cooked assets:
  evaluated 66c0e5cfef43dc1749ff9abbd19f955b26595823a8f7f61e5cd8885fcaae917d;
  compressed 401c5ca085d4788aa041edfd3aa1567bfcd5c9db8059c82b3725521a41e726c7;
  independent rigs 669261fa401f8606500a0ea6da7190c62c8db076746d982a3984aa735b3035e2.
  Linux required private verified runtime libraries, no system installation.
- Sixteen portable unit tests passed each OS; Windows and WSL Linux full fresh fixture integration passed 28 reported checks on each platform, including independent cooked archive triangle positions matched by material factor (6 high and 12 low triangles, maximum 2.666e-7 m), 12 animated oracle frames, compressed parity, and 8 source-free runtime plays. Shape keys, NLA and arbitrary
  modifiers/older .blend versions remain explicit limitations; no hostile-file
  sandbox or arbitrary Blender equivalence claim.

Compression format references: official Blender developer announcement
https://archive.blender.org/lists/bf-committers/2021-August/051124.html ;
official Zstandard seekable format
https://github.com/facebook/zstd/blob/dev/contrib/seekable_format/zstd_seekable_compression_format.md ;
Python stdlib documentation https://docs.python.org/3/library/compression.zstd.html ;
pinned package https://pypi.org/project/zstandard/0.25.0/ .

## Blender 5.3 compatibility target (2026-12-22)

Blender 5.3.0 released 2026-11-10 ([official Blender 5.3 release](https://www.blender.org/releases/5-3/)). Track it as an explicit second compatibility target alongside 5.2 LTS (including newer maintenance builds). The tested pin remains 5.2.2 d13f752e3b9c; do not broaden the file-header/host allowlist without testing actual 5.3-created raw and compressed files, re-exported geometry/PBR/multi-rig fidelity, malformed refusals and source-free outcomes on Windows and Linux. New 5.3 scene types (including Gaussian splats) need a separate explicit semantic lane, not silent mesh substitution.

## Latest stable Blender 5.3.0 host qualification (December 22, 2026)

Official release index and download page identify 5.3.0, released November
10, 2026, as the published stable release; daily stable-branch builds do not
count as released versions. The actual Windows portable installation and
official hash-verified Linux portable distribution both report build hash
02f0899d78e3. The older 5.2.2 host remains intact.

| Exact source envelope / internal data subversion | Exact qualified host |
| --- | --- |
| BLENDER17-01v0502 / (5,2,45) | 5.2.2 d13f752e3b9c and 5.3.0 02f0899d78e3 |
| BLENDER17-01v0503 / (5,3,31) | 5.3.0 02f0899d78e3 only |

The header identifies a format generation, not every patch writer. The
worker checks the actual runtime version/build and source header before file
load, internal data version after private load, and host-side receipt checks
all three independently. Genuine 5.3 raw and compressed source to 5.2 host
are rejected before file loading or publishing any cooked asset. Neither
unverified patch builds nor arbitrary 5.x formats are allowed.

Blender 5.3 adds project-aware file loading. Opening the private copy must
not implicitly discover project settings: the host rejects any
.blender_project marker in the output/staging ancestor chain, the worker
rechecks that chain before load and verifies bpy.data.project is unset before
and after load. The original source itself may be inside a user project, but
only its standalone validated packed-data snapshot is opened and no project
configuration is loaded. Environment isolates user extensions/config/scripts
and never forwards custom OCIO environment. This is not a hostile-file sandbox.

Packed image validation now checks exact sRGB/Non-Color names, matching
interop identifiers srgb_rec709_display/data where that API exists, and the
is_data bit. 5.3's glTF exporter renamed the compressed image controls; both
version profiles explicitly disable additional compressed image output and
select AUTO image format. All four PBR cooked pixel payloads, encodings and
normal strength remain independently tested.

Windows full latest suite (fresh 5.3-authored fixtures): 18 portable tests,
32 integration checks including actual point-cloud object rejection, both
raw/seekable-compressed 5.3-to-5.2-host mismatch refusals, project marker
refusal, eight cooked assets, exact 64 PBR decoded texture bytes, 18 evaluated
triangles with geometric/material oracle max 2.666e-7 m, 12 deformation frame
comparisons (two independent rigs included) max 3.60e-7 m and native
source-free playback. The actual 5.3 original PBR native archive matches
the previously qualified 5.2 result byte-for-byte; raw/compressed archives
match within the 5.3 profile. Actual complete Windows 5.2->5.2 and 5.2->5.3 integration both passed 29 checks each with 8 source-free native assets. On Linux, full 5.2 and 5.3 suites passed, plus a 32-case exact same-source host matrix (24 accepted, 8 expected newer-to-older refusals); all eight 5.2 source assets converted by the 5.3 host are byte-identical to their 5.2 host equivalents. All eight exact Windows-authored 5.3 fixture sources produce identical decoded-source, GLB and cooked archive SHA-256 on actual Windows and Linux 5.3 hosts. The 5.3 point-cloud/gaussian content path remains
explicitly unsupported, not silently stripped.

For the host/source matrix, generate on the selected source host separately:

~~~text
python tests/blender_bridge_integration.py --blender /path/to/5.3/blender --author-blender /path/to/5.2/blender --cook /path/to/black_character_cook --player /path/to/black_character_player --inspect /path/to/black_asset_inspect
python tests/blender_bridge_integration.py --blender /path/to/5.3/blender --reject-host /path/to/5.2/blender --cook /path/to/black_character_cook --player /path/to/black_character_player --inspect /path/to/black_asset_inspect
~~~

Primary references:
- https://www.blender.org/releases/5-3/
- https://download.blender.org/release/Blender5.3/
- https://docs.blender.org/manual/en/5.3/projects/introduction.html
- https://code.blender.org/2026/11/project-setup-whats-in-and-whats-next/
- https://developer.blender.org/docs/release_notes/5.3/python_api/

Same limits remain for arbitrary project-aware dependencies, color config,
procedural geometry, NLA/shape-key animation, splats/point clouds, older/newer
unqualified source generations and hostile-file processing.

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](../../../docs/BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](../../../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).


## Batch 6: worker hardening and strict-route boundary (2026-12-22)

- Windows trusted-local worker process uses explicit executable, clean
  environment, narrowed inherited standard handles, suspended creation,
  pre-resume Job Object assignment and an explicit timeout/cancellation
  cleanup that terminates and drains descendants. A benign child marker
  remains absent when job assignment is deliberately refused, and descendant
  heartbeat tests verify cancellation and timeout. This is process/resource
  containment, not Windows filesystem/network isolation.
- POSIX trusted-local worker keeps process group and resource limits; audio
  disabled and PulseAudio points only to private, non-existing runtime/socket,
  preventing a user daemon lookup or automatically created external symlink.
  Separate private source, Blender output, native output, inspector and
  playback areas prevent accidental reuse. Source-free playback and original
  source hashes/atomic exclusive final publication remain acceptance gates.
- An optional experimental `--strict-isolation` routes each Linux worker
  through Linux Landlock/seccomp helper, with separate read/write paths,
  network and descendant-process restrictions, memory/file/time/open-file
  limits, and fail-closed diagnostics; no automatic trusted-mode fallback.
  Blender raw is the only candidate strict source: compressed decoder work
  currently runs in the host, so strict compressed input explicitly refuses
  (`STRICT_COMPRESSION_UNQUALIFIED`), even with `--allow-compressed`.
  Strict Windows explicitly refuses (`STRICT_ISOLATION_UNAVAILABLE`).
- **Full strict .blend conversion NOT qualified.** Actual pinned Linux
  Blender 5.2.2 and 5.3.0 can report their versions under the strict helper
  but background startup or script loading crashes, fails or times out.
  Latest actual 5.3 raw PBR import timed out with denied shared memfd/socket/
  symlink and script-open access; no output appeared. No broad host access,
  network or process restrictions were relaxed to get a pass. Existing
  supported trusted-local sources continue to use the normal documented
  command; this is not a recommendation to process untrusted files.
- Independently, the already-exported real Blender multi-rig GLB passed
  strict Linux native cooker and source-free player (2 independent skins,
  168 vertices, 31 distinct poses). Its archive SHA matches the prior
  qualified output, but this proves only native downstream isolation, not
  opening Blender sources under strict confinement.
- Portable security regression: 25 enumerated tests; Windows 24 passed,
  1 Linux-only skipped; WSL 23 passed, 2 Windows-only skipped. Fresh trusted
  WSL 5.3.0 and 5.2.2 source-to-cooked suites pass 32 and 29 checks, eight
  assets each, 12 deformation frame comparisons (max 3.60e-7 m), exact
  texture/channel validation and evaluated geometry (max 2.67e-7 m).
  Windows trusted-local full regression after suspended Job/staging changes
  also passes the corresponding 32/29 checks. Production claims remain
  bounded to those qualified trusted-source profiles.


## Batch 24: qualified relative shape keys and editable animation

The animated bridge now accepts a mesh without an armature when it has a
qualified Blender shape-key action, and accepts those same morph targets
alongside the existing linear armature profile. Each mesh has one Basis and
1..8 named relative targets, all directly relative to Basis, unmuted and
unmasked, with finite data, exact Basis geometry, nonempty target displacement
and initial weights in [0,1]. Target vertex aggregate is at most 400,000;
weight sample aggregate at most 32,000. No shape key drivers/NLA, non-replace
action blends, muted/modifier curves, nonconstant extrapolation, duplicate
channels, fractional-frame keys, non-linear interpolation or out-of-range
weights; unsupported inputs refuse instead of flattening. Scene sampling
exports 25 scalar weight samples per channel for the one-second 24fps fixture.
The host validates target names, default weights, every material primitive's
target count/accessor shape, exact weight channel ownership, float binary
clock and sampled weight values against the Blender action, plus native
cooked target count. Static-only morph import, arbitrary Blender interpolation
and morph tangent-space normal maps remain unqualified. glTF morph position
and normal streams are emitted, but the numeric oracle qualifies geometry
positions, not arbitrary Blender recalculated normals or tangent fidelity.

Original independently authored fixtures: two separate names Bend and Lift
and a two-material asymmetric panel (two triangles, six native split vertices).
The rig variant combines both shapes with an actual animated one-bone linear
armature. Each cooks four physical target lanes across two linked material
parts and an exact scene clip. Both pinned Blender 5.2.2 and 5.3.0 hosts on
Windows and WSL converted and played the original inputs; each native archive
is byte-identical across versions/platforms. Five source-free native cooked
triangle-position comparisons per asset pass at frames 1/7/13/19/25; max
mesh-only error 4.77e-9 m, combined morph+skin 1.491e-7 m. The existing native
editor sets Bend to 0.35 at 0.5 s across both linked material parts, with
undo/redo checked and independently evaluated Blender geometry max error
1.885e-9 m. The static route and three deliberately invalid sources
(non-Basis-relative, muted target, Bezier curve) explicitly fail without
creating output. This is native editable cooked morph support, not arbitrary
Blender authoring equivalence or untrusted .blend parsing.

Reproduce with:
```text
python tests/blender_asset_bridge_tests.py
python tests/blender_shape_integration.py --blender /path/to/blender --cook /path/to/black_character_cook --player /path/to/black_character_player --out /fresh/proof/directory
```
For same-source cross-platform proof, reuse the generated originals folder with
`--fixtures /path/to/originals`. The output contains each cooked archive,
JSON receipt, authored source and independent geometry reference.
