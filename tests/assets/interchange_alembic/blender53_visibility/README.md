# Real Blender 5.3 native Alembic DCC regression

These tiny original Ogawa binary archives were authored by actual Blender
5.3.0 (build 02f0899d78e3) and its own native Alembic exporter, not by the
Black Engine importer or by any SDK-based normalization script. All archive
bytes are unchanged. The source .blend is reproducible with generate.py;
only the native ABC, independently generated Blender author-intent oracle JSON and actual-archive reimport oracle JSON are retained,
without user-specific paths.

## Original scene and oracle

The scene contains a stable Anchor triangle and SwitchPanel (two Coat
triangles and one Trim triangle), under a parent with independently animated
translation, rotation and nonuniform scale. SwitchPanel additionally has
an affine shape-key deformation and local nonuniform scale/rotation. These
are numeric evaluated geometry snapshots, not skeletal or editable Alembic
deformation-system claims. Source geometry explicitly uses triangles so the
Blender oracle and native exporter share an exact face diagonal. The first
experimental quad produced alternate valid exporter triangulation, which was
not incorrectly interpreted as native data corruption. The final authored
representation fixes the face list upstream; no Alembic bytes are modified.

Five authored frames at 30 FPS begin at Blender frame 11, end at frame 15:
absolute times 11/30 through 15/30 seconds. Blender evaluates world-space
positions, inverse-transpose transformed normals, per-corner UVs and exact
triangle winding for the oracle. The exporter emits native Y-up Alembic;
engine default metre/Y-up/clockwise input and V inversion are tested directly.

| Archive | Expected parts frames 11--15 | SHA256 |
| --- | --- | --- |
| blender53_deform_affine.abc | 3,3,3,3,3 | be812ff639d67a43c4e4ccc3496f22cc081a97d878496d5800223e086b3e55db |
| blender53_deform_visibility.abc | 3,1,1,3,3 | 41f4dea3eedb14efe06cf7d49188d5f587e9e21e96b5793a64f099bc03dfbeb2 |
| blender53_deform_empty_visibility.abc | 3,1,0,3,3 | 0ebf4c72bcd9297954b8f694fa4fabee449d88c7d0606a4a09bb26c14743baf3 |

The second archive animates SwitchPanel hidden at frames 12/13; the third
also hides Anchor at frame 13. Blender evaluated hide_render flags specify
the intended visible draw-part set. Face-set names preserve material-slot
partition identity; no Blender material shaders are represented.

## Reproduction

Generate fresh original archive bytes and independent oracle:

~~~text
blender --background --factory-startup --disable-autoexec --python-exit-code 17 --python tests/assets/interchange_alembic/blender53_visibility/generate.py -- /new/empty/output
~~~

Run the independent validator with native Alembic-enabled
black_geometry_cache rather than the ordinary SDK-off engine build:

~~~text
python tests/assets/interchange_alembic/blender53_visibility/validate.py --cache /path/to/black_geometry_cache
~~~

Default uses the checked-in original fixture bytes; use --blender /path/to/blender
for fresh generation with the exact pinned Blender host. The fixture
validation requires neither Blender nor an external SDK Python package when
using the checked-in originals; it invokes the native public executable.
The validator checks exact input hashes, one-pass native ABC cook, cache CRC, absolute timeline, all named parts, distinct face-set membership, point coordinates, UVs, per-corner normals and orientation of every triangle through an independent fixture-specific cooked wire reader. For the affine archive it uses the original author scene oracle; for visibility archives it separately compares author intent to Blender's independently re-imported actual ABC and verifies native output against the issued archive oracle. It explicitly requires the known documented frame-14 author/export discrepancy and never silently replaces the source oracle. Native public cache
sampling tests previous-sample hold and incompatible visibility-boundary
interpolation hold. The original source and independent oracle temporary
files are removed before the native player runs. An old pre-visibility SDK build can qualify the affine fixture alone with --affine-only. Add --streaming to compare native loaded and streaming CPU play after source removal; add --output-dir /folder to retain the verified source-free .bgcache files and full JSON receipts under stable names (no overwrite).

## Initial run

The previous Batch 2 native SDK accepted the exact affine fixture at all five
authored times, 3 named parts, 12 corner vertices and 4 triangles per sample,
one archive open/scan. Independent cooked max errors: position 2.682209e-7 m,
normal 1.125013e-7, UV 2.980232e-8; source-free native CPU playback and
previous-sample hold passed. Native cooked SHA
bca87c4655e2efff8e3b858a43d4db379fcad124595dd8aa2993a1988405148d.
That old importer refused the real animated visibility archive explicitly,
proving Blender's exporter writes animated visibility rather than relying
on assumed application behavior.

This lane does not qualify curves, point clouds, arbitrary schema metadata,
shader appearance, editable animation, motion-vector semantics or hostile
Alembic files. Blender's native exporter creates binary archives that can
have differing whole-file hashes on fresh authoring runs; the independent
oracle records the exact source hash for each run, and the engine output
is compared numerically and across matching source bytes.

## Batch 5 actual archive qualification: Windows and WSL (December 22, 2026)

All three original Blender exports pass the updated native SDK on both
platforms. Each uses one archive open and one schedule scan, five absolute
authored timestamps, native previous-sample hold and incompatible previous
hold at visibility boundaries, and source-free eager/streaming playback
with exactly equal part counts and position hashes. The zero-visible
frame is reproduced exactly with no draw parts and is stored in visibility
container version 2; partial visibility remains compatible version 1.

| Archive | Native cache bytes | Native cache SHA256 | Max position error (m) | Max normal error | Max UV error |
| --- | ---: | --- | ---: | ---: | ---: |
| Affine | 4387 | bca87c4655e2efff8e3b858a43d4db379fcad124595dd8aa2993a1988405148d | 2.682209e-7 | 1.125013e-7 | 2.980232e-8 |
| Partial visibility | 3135 | cd61475406ba05d9dcc1e05bd1f5be92b64d2b8019b279a4879c6b6deb722e7b | 2.920019e-7 | 1.237783e-7 | 2.980232e-8 |
| Entire frame invisible | 2910 | d89d6cf4b04f668b664a4c28fd7ab2540eeadec7bacb63f35ca4ecc767ebf6fd | 2.920019e-7 | 1.237783e-7 | 2.980232e-8 |

Native cache bytes identical across Windows and WSL for all three exact
same-source inputs. This is native fidelity to the issued Alembic archive,
not a promise to reconstruct authoring state omitted by upstream exporters.

### Disclosed actual Blender exporter discrepancy

For both visibility archives, the live author scene uses the shape key at
values 0, .25, .5, .75, 1 for frames 11--15, local first-vertex rise
0, .0625, .125, .1875, .25. The unhidden affine archive has the expected
five mesh samples at the five times. The independent upstream Alembic SDK
inspection of visibility archives found only three position samples:
local rise 0, .1875, .25, stored at the **first three** time codes
(11/30, 12/30, 13/30). The exporter's geometry clock therefore does not
retain the intended hidden-frame sample alignment; at reappearance frame
14, actual archive floor is sample index 2, rise .25 rather than .1875.

Blender 5.3 itself re-imports its original archive with the same discrepancy.
For a first reappearing panel triangle the initial comparison found a
0.1064 m position mismatch; the full one-to-one author-versus-issued
archive maximum across the frame is 0.163859781 m, normal deviation
0.045450031 and UV deviation zero. Other visible authored frames match the
re-imported archive within the numerical threshold. Visibility itself
matches authoring exactly for all five frames. The native engine reads
the archive as issued, never guesses a different animation clock or
synthesizes authoring-state geometry. Its actual-archive numerical
fidelity is shown in the table above.

Both original author oracle and separate Blender actual-archive reimport
oracle are checked in unchanged; archive_oracle.py independently imports
the emitted ABC with Blender and records evaluated world geometry, custom
corner normals and visibility before invoking any engine command. It does
not call engine code. The validator verifies explicit discrepancy per
frame, refuses unexpected mismatch, and includes the author-versus-archive
report in each retained visibility cache receipt. Actual-archive playback
may therefore be relied on in this bounded profile without claiming
that Blender exports all hidden animation data faithfully.
