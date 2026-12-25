# Optional OpenUSD SDK bridge (first bounded qualification lane)

## What is actually supported

The engine does **not** link or contain OpenUSD. The explicit Python tool invokes
the official OpenUSD SDK 26.11 to read four genuine container encodings:
USDA ASCII, USDC crate, USD (detected by the real header), and multi-layer USDZ (confined polygon-layer profile)
package. It emits validated glTF 2.0 binary geometry snapshots with integrity
metadata for the native GLB importer and geometry-cache cooking workflow. It
does not impersonate a native USD importer, editable USD stage, or renderer.

The declared content profile is a confined local layer graph of polygon meshes,
Xforms/Scopes, bounded UsdPreviewSurface factors and image maps, inherited material binding
and material face subsets. USD Preview Surface coverage maps opaque, mask and presence-mode alpha blend to the respective glTF metadata; partial physical-transparent opacity remains rejected. Explicit schema default values are compared with float32 tolerance. Transforms are evaluated using the SDK; coordinates
and units are converted to right-handed Y-up meters, inverse-transpose normals
and reflected winding are corrected. Concave planar polygons are triangulated
using bounded ear clipping. UV0/ST interpolation and indexing, display RGB,
authored normals and constant material factors are supported. Output is
flattened into named per-material mesh parts (USD prim path in the GLB node
name); the source layer and object hierarchy are not preserved as editable USD.

Animated mesh points, normals, UVs, colors and transforms may be sampled at an
explicit time code or at the union of authored keys and range endpoints. Output
time in seconds is absolute time code divided by stage timeCodesPerSecond.
Negative/nonzero start times are legal. Interpolation between output frames is
**not** an assertion of USD SDK interpolation fidelity; bake more samples in a
future controlled lane if that fidelity is required. Material factors are
constant and face topology must be static. No animated source can silently
fall back to default static mesh extraction.

## Dependency and integrity

Use [official PyPI project version 26.11](https://pypi.org/project/usd-core/26.11/).
The wheel METADATA identifies Pixar Animation Studios, LicenseRef-TOST-1.0,
and includes dist-info/licenses/LICENSE.txt (Tomorrow Open Source Technology
license). Official source: https://github.com/PixarAnimationStudios/OpenUSD.
The external package and its native binaries are not vendored or redistributed.
The checked-in requirements file pins exactly the two wheels proven here:

| Platform | Verified wheel name | SHA-256 |
| --- | --- | --- |
| Windows x64, CPython 3.12 | usd_core-26.11-cp312-none-win_amd64.whl | 2e7df4865f9e997b460b29d397e3a3e802a6c08837c0b8ac8deb91bd88e7da4b |
| Linux x86_64 WSL Ubuntu, CPython 3.14 | usd_core-26.11-cp314-none-manylinux_2_27_x86_64.manylinux_2_28_x86_64.whl | c3684b90075c56f986e96860142ee586092ba202a12a2b70512c5a05b0ea1af1 |

Other Python/platform builds require separate qualification and hashes. Setup
is an explicit, optional user/developer action; ordinary builds require neither
the SDK nor network access. No installation occurs during import. The bridge
also checks the actual Usd.GetVersion() value.

Windows PowerShell (from repository root, no system-level installation):

~~~powershell
py -3.12 -m venv .venv-usd
.venv-usd\Scripts\python.exe -m pip install --require-hashes --only-binary=:all: -r tools/usd_bridge_requirements.txt
.venv-usd\Scripts\python.exe tools/usd_import_bridge.py tests/assets/interchange_usd/stage_static.usda --output "$env:TEMP\black-usd-static"
.venv-usd\Scripts\python.exe tools/usd_import_bridge.py tests/assets/interchange_usd/stage_animated.usdz --output "$env:TEMP\black-usd-animated" --all-samples
~~~

Linux (from repository root):

~~~sh
python3.14 -m venv /tmp/black-usd-venv
/tmp/black-usd-venv/bin/python -m pip install --require-hashes --only-binary=:all: -r tools/usd_bridge_requirements.txt
/tmp/black-usd-venv/bin/python tools/usd_import_bridge.py tests/assets/interchange_usd/stage_animated.usdc --output /tmp/black-usd-animated --all-samples
~~~

Output directory must not already exist. For a selected sample, use
--time 7 instead of --all-samples (7 is a USD time code, not seconds). The
manifest schema is black.usd-bridge.v1 with source SHA-256, source bytes,
coordinate/timeline metadata, and frame filename, bytes, SHA-256, time_code,
seconds and part names; file paths are local basenames, and order is deterministic.
Source changes and output collisions abort without publishing partial output.

## Qualification evidence, 2026-12-22

Six executable test cases passed on THINKCOCO Windows CPython 3.12 and WSL
Ubuntu CPython 3.14 with genuine SDK 26.11, with the native Black Engine GLB
inspector used for every 4 static and 12 animated snapshot outputs on each
platform. Native import accepted all 16 outputs. Comparable containers produced
byte-identical GLBs for corresponding snapshots on each platform.

~~~sh
python tests/usd_import_bridge_tests.py --inspector /absolute/path/to/black_asset_inspect
~~~

The analytic geometry test checks concave area 0.75 m2, positive Y winding,
transforms, normals, indexed UVs, display RGB and distinct material subset.
The sampled-stage test checks -2/1/13 time codes at 24 tcps and changing
geometry/translation; an explicit intermediate sample verifies the official
SDK evaluation. The first-batch malformed fixtures reject missing composition dependencies,
payloads, invalid variant syntax, asset-valued external data, unsupported prims and deformation
properties, subdivision, invalid indices, unsafe/compressed USDZ archive members
and a text file disguised as USDC. CLI overwrite attempt preserves existing
manifest. Tests verify a failed source publishes no output. See the regression
fixture README for generation details.

## Batch 2 qualification: confined layer composition

A genuine SDK-authored root overrides a weak sublayer's translation and variant
selection, while that weak sublayer references a nested child mesh. Local
USDA, USD/USDC crate and an SDK-created multi-layer USDZ produce identical
geometry (one part, three vertices, one triangle), analytic bounds
(10,0,0) to (12,0,2). All four container outputs are accepted by the native
Black Engine GLB inspector. The committed composition fixture contains root,
base, child and package; USD and USDC roots are generated in the test.

The importer copies only statically discovered USD layers into a private
temporary directory before opening a composed stage. Dependencies referenced
by inactive variants are inspected too. Only relative portable layer paths
under the selected source directory (or listed USDZ members) are legal. All
layer bytes are hashed and local originals rechecked before publish, and the
manifest retains the SHA-256, byte count and relative name of each dependency.
The explicit source SHA remains the root file's SHA or exact archive SHA.

Sublayers, external layer references and eager external payloads with explicit absolute prim targets
are supported; internal references/payloads, implicit default-prim references/payloads,
inherits/specializes, variants without a valid authored selection,
variant target references and relocates remain outside scope. Selected
variants evaluate using SDK composition; variant editing/alternate asset
generation is not implemented. Layer offsets must be finite and positive
scale. Layer graph budgets: 32 layers, 64 MiB total, 128 authored dependency
edges, depth 8, 32,768 cumulative authored and estimated expanded specs.

USDZ members must be regular stored, unencrypted, correctly named aligned
layers or validated PNG/JPEG texture payloads. All members must be reachable from root; 64-byte data alignment,
archive member count, expanded size, CRC, duplicate and case-conflicting
names, traversal and nonlayer content are checked. Extraction uses trusted
private paths only, never unrestricted extractall. This is not a full USDZ asset bundle; nested packages, arbitrary asset types and external resolver plugins remain unsupported.

The native-inspector executable tests additionally verify malformed local
dependency paths, missing layers and prim targets, recursive/deep graphs,
malicious inactive-variant dependencies, invalid variant choice, misaligned
packages, explicit float32 defaults and opaque/masked/presence blend metadata.
Native inspector acceptance is not renderer alpha/compositing qualification.

~~~sh
python tests/usd_composition_tests.py --inspector /absolute/path/to/black_asset_inspect
~~~

Both test suites execute the same SDK worker and native GLB importer
used by the public bridge. See the parent release qualification ledger for
current Windows/Linux results. Full external production DCC corpus,
composition coverage, renderer/material fidelity and isolated adversarial
parser testing remain gates.

## Batch 3 qualification: bounded PBR textures and real DCC scenes

The worker now supports direct, constant UsdPreviewSurface inputs connected
to UsdUVTexture outputs. This is a declared, tested shader graph restriction,
not arbitrary USD Shade/MaterialX execution.

- Diffuse and emissive use explicit sRGB RGB outputs; glTF factors become
  linear 1.0 where the map replaces the input. Raw scalar output channels
  r/g/b/a feed metallic (packed B), roughness (packed G), and opacity (base
  image A). Missing channels retain a constant factor; unused packed channels
  are 255. Paired maps require identical dimensions and wrap as there is one
  native sample for each packed texture. No unrequested resampling.
- PNG 8-bit RGB/RGBA/L and JPEG 8-bit RGB/L decode via optional Pillow.
  Inputs require exact image identity in the validated snapshot receipt. No
  image outside that snapshot, symlink/alias, URL, compressed archive entry,
  ICC/EXIF profile, unknown metadata payload, high-bit-depth, color-key tRNS
  or animated image is accepted. Scope is limited to 4M pixels per decoded
  image, 8M decoded pixels aggregate, 16M generated pixels, 64 MiB generated
  texture bytes, in addition to the snapshot dependency budgets.
- Explicit repeat/clamp on S and T, sourceColorSpace=sRGB for diffuse/emissive
  and raw for scalar/normal; unsupported wrap, implicit/auto color space,
  arbitrary scale/bias, texture transforms, UDIM and procedures fail closed.
  All maps must use one directly connected literal UsdPrimvarReader_float2
  UV set. A unique typed texCoord2f[] set named st or another identifier
  (e.g. UVW) maps to native TEXCOORD_0; divergent sets fail. UV coordinates
  invert V exactly once, image rows remain top-left-origin.
- Normal maps require raw RGB and explicit USD texture scale RGB=(2,2,2) and
  bias RGB=(-1,-1,-1); finite alpha scale/bias is immaterial to an RGB output. Because source +t and emitted glTF +v point oppositely,
  invert green (255-G) while preserving red/blue and image row order. The
  worker emits tangent + handedness from the emitted geometry/UV basis after
  coordinate conversion and winding. Flat/geometric normals only for this
  generated tangent path; degenerate UVs and smooth MikkTSpace generation
  are explicitly unqualified. No normal-map strength approximation.
- Core opacity threshold maps to alpha MASK; explicit presence mode maps to
  BLEND. Physical-transparent opacity, arbitrary IOR, nonzero clearcoat,
  specular-workflow, other connected inputs and unsupported channels fail.
  Inactive clearcoat roughness is accepted when clearcoat is zero, because
  it does not contribute to the surface. Explicit default float32 values
  are compared with bounded tolerance.

The optional dependency lock now includes Pillow 13.0.0, pinned and verified
on Windows CPython 3.12 and WSL CPython 3.14. Official PyPI package
https://pypi.org/project/Pillow/13.0.0/; installed package license expression
MIT-CMU. No image decoder wheel is vendored.

| Platform | Official Pillow wheel | SHA-256 |
| --- | --- | --- |
| Windows x64, CPython 3.12 | pillow-13.0.0-cp312-cp312-win_amd64.whl | ff3fe9eb621fbb9db4c4be33ab946f6bac5f98ab50ca8d3260503653656c961b |
| Linux x86_64, CPython 3.14 | pillow-13.0.0-cp314-cp314-manylinux_2_27_x86_64.manylinux_2_28_x86_64.whl | e91c2b1cbeae768c98752e67e717e283d68dae45717b41f2d91eaee648e37b7d |

```sh
python tools/usd_import_bridge.py tests/assets/interchange_usd/textures/stage_textured.usdz --output /tmp/black-usd-textured
python tests/usd_texture_material_tests.py --inspector /absolute/path/to/black_asset_inspect
```

Five texture tests passed on Windows and WSL: all four genuine equivalent
container encodings with private texture dependencies; exact asymmetric
2x2 RGBA channel packing and per-map wrap; source JPEG decoded pixel oracle;
unique named UV alias; rejection of mismatched packed map dimensions,
missing/mismatched UVs, unsafe image paths, missing image, wrong color-space,
wrong shader channel, unsupported normal scale and opacity semantics.
Native GLB inspector accepts all five image-bearing container/JPEG outputs
and the additional UVW output. Exact position, UV, normal and tangent values
are checked. Native cook and renderer evidence is recorded separately in the
parent release ledger; pixel oracle alone is not renderer parity.

Independently authored ASWF USDZ AnimatedTriangle (5 snapshots, 3 vertices /
1 triangle) and BoxAnimated (4 snapshots, 762 vertices / 254 triangles) both
converted on Windows and their first GLB frame passed native inspection.
RoughnessTest is honestly refused for non-explicit texture parameters rather
than guessed. External fixture licenses/provenance remain with the overall
qualification ledger. An untouched Blender 5.2.2 AsymmetricPanel USDA export
passes native import/cook/source-free player for all four original containers
on Windows and DCC tests retain separate analytic source geometry and exact
asymmetric image oracle. An untouched Blender normal-map USDA export also
passes native importer; refer to the DCC test ledger for full oracle results.

Narrow DCC metadata compatibility: allow display-only assetInfo name;
customLayerData creator string and Apple preferredIblVersion integer 1/2
(environment display hint, not imported into geometry or used for resolution);
customData only Blender.generated boolean. Retain original source hashes.
ColorSpaceAPI is admitted only for linear Rec709 scene/material values,
and explicit UVTexture linear Rec709/data or sRGB Rec709 annotations matching
the sourceColorSpace input. Blender's neutral nonstandard specular=0.5 input is
allowed alongside required default IOR=1.5; nonneutral values reject.
No arbitrary custom metadata or color management is qualified.
Metadata remains source-only, not an editable output feature.

## Batch 6 qualification: bounded worker and optional strict isolation

The public `tools/usd_import_bridge.py` command now supervises the native SDK
in a separate process by default. It does not import Pixar USD or Pillow into
the supervisor. The direct Python `import_asset` API is a trusted internal
test/authoring entry point only; it is not the hostile-input execution path.
The worker's private intermediate outputs are not published directly. The
parent verifies the bounded JSON manifest/schema, frame names, ordered time
codes, timeline metadata, exact GLB header/length/SHA-256 and expected file
set, source and every local/archive dependency identity. Duplicate JSON
keys, malformed digests and unexpected output entries are rejected. Only
after successful worker exit and parent validation is a new output directory
published by an atomic no-replace rename. Existing destinations are untouched.

### Ordinary bounded process

- Default timeout 60 seconds; configurable `--worker-timeout`.
- Default 3072 MiB process memory ceiling; configure `--worker-memory-mib`.
  Windows uses a Job Object process/job committed-memory ceiling, one active
  process and kill-on-close; a stdin launch gate holds the SDK worker until
  assignment. Linux uses RLIMIT_AS (virtual-address-space), RLIMIT_CPU,
  RLIMIT_FSIZE and disabled core dumps plus process-group cancellation.
  These limits are not the same memory metric across platforms. The SDK's
  explicit worker thread budget is two. No unbounded fallback if Windows Job
  assignment or platform resource controls are unavailable.
- Default 256 KiB combined stdout/stderr ceiling; configure
  `--worker-log-kib`. Diagnostic overflow, timeout or interruption kills the
  worker/tree or process group and discards private outputs.
- Default maximum 128 MiB verified output GLB aggregate, configurable
  `--worker-artifact-mib` (1..128); the worker checks before writing and the
  parent independently verifies actual bytes. This is not a general disk
  quota for hostile native code.
- Linux publication requires a destination supporting
  renameat2(RENAME_NOREPLACE). On WSL DrvFS (/mnt/d, etc.), EINVAL is an
  explicit refusal rather than a possible replacement race. Use a native
  Linux directory such as /home/... or /tmp for worker output, or run the
  Windows route to publish on NTFS.

The ordinary subprocess path is **not an OS security sandbox**. The verified
local dependency snapshot prevents accidental arbitrary path loading during
supported composition, but native parser compromise could still access
other resources available to the OS user. Use the strict route below for
stronger confinement of untrusted self-contained sources.

### Strict Linux route

```sh
python tools/usd_import_bridge.py tests/assets/interchange_usd/stage_animated.usdz --output /tmp/black-usd-strict-animated --all-samples --strict-isolation
python tools/usd_import_bridge.py tests/assets/interchange_usd/textures/stage_textured.usdz --output /tmp/black-usd-strict-textured --strict-isolation
```

The shared strict launcher requires supported Linux x86_64 Landlock ABI >=6
and libseccomp. It never silently falls back; unsupported Windows/host or
unavailable policy returns explicit denial. The actual THINKCOCO WSL Linux
6.18.33 x86_64 kernel reported Landlock ABI 7. The private root is a real
owner-only directory on a native Linux filesystem; only the selected source
file and three trusted bridge Python modules are copied into separate
read-only input/code trees before launch. The pinned selected Python and SDK
runtime package directories receive explicit read/execute grants as needed,
not the original authoring folder. The worker's home, temp and outputs are
private writable work. Strict wall-clock limit is at most 600 seconds; the
launcher also watches bounded private work output bytes (64 MiB snapshot +
selected artifact budget + 2 MiB metadata) and 2048 entries. Landlock and
seccomp deny outside file traversal,
socket creation, fork/setsid and other unsupported operations in tested
canaries; they also limit resources. Strict publication transfers only
verified artifacts, then revalidates the destination copies and uses the
same no-replace rename.

Strict single-file input supports a self-contained USDZ package or standalone
USD/USDA/USDC. A bare stage requiring sibling layer/image files fails closed
because the original source directory is not exposed to strict SDK parsing.
Package it in a validated USDZ, or use the ordinary trusted-authoring worker
for confined relative dependencies. This is deliberately not automatic
access to a directory of unrelated source files.

### Evidence and dependency security

The actual public SDK wrapper passed exact direct-vs-supervised manifest and
GLB byte parity, malformed crate/USDA/topology refusal, real SDK timeout and
successful retry, output hash/size/path/schema tamper rejection, diagnostic
and memory cap, cancellation and no-replace publication tests; the Linux
strict positive test additionally exercises actual animated USDZ and
four-texture USDZ with byte parity, malformed crate rejection, timeout
refusal and standalone sibling dependency denial. Qualification requires
strict success via `BLACK_TEST_REQUIRE_STRICT=1` on a supported test host;
Windows instead proves explicit strict denial.

```sh
python tests/usd_worker_supervisor_tests.py -v
BLACK_TEST_REQUIRE_STRICT=1 python tests/usd_worker_supervisor_tests.py -v
```

Final Batch 6 OpenUSD regression: 35/35 cases on each Windows and WSL
(6 original bridge, 7 composition, 5 texture material, 8 dependency/payload,
9 supervisor). WSL strict positive gate explicitly required and passed,
including worker cancellation without subprocess-resource warning.
The strict four-map GLB SHA-256
c1da369e2c670e6a8dce6105579e21a0b70bdb5bc491a3dfd865897abf6ca302
matches original Batch 3 Windows Pillow 12.3 output byte-for-byte despite
patched Pillow 13 and strict Linux worker.

Latest native geometry-cache cooker and source-free CPU playback accepted
both strict-produced sample sets; verified artifacts, manifests and receipts
are under Scene-Interchange-Batch6/linux, with exact byte parity against the
previous Batch 5 runtime package:

| Cache | Samples | Bytes | SHA-256 |
| --- | ---: | ---: | --- |
| strict-usd.bgcache | 3 | 3923 | 5d740051c48fd87dd08dcb8de9ecc719bbe0e81f1df39614258c1078ab6ba381 |
| strict-usd-textured.bgcache | 1 | 693 | d7916a5646d488ef9fd4ee9190f0c39b72cc21f9c4bffa611175c758d3d8906b |

The native cooker qualified CPU replay after removing its private intermediate
GLBs. These are native cooked assets, not an OpenUSD runtime or a new GPU
renderer claim.

Pillow 13.0.0 replaces historical 12.3.0 after dependency advisory review;
both exact pinned Windows/Linux wheel hashes verified by pip --require-hashes.
The image decoder now supplies explicit `formats=["PNG"]` or
`formats=["JPEG"]` to Pillow Image.open after bounded PNG/JPEG signature,
structure, CRC/dimension/metadata preflight; it does not auto-probe other
image formats. Single-frame L/RGB/RGBA remains required. Texture fixture
oracles are rerun with the patched dependency. The remaining open advisory
[GHSA-rr9w-vmjp-9cg9](https://github.com/advisories/GHSA-rr9w-vmjp-9cg9)
concerns ImageMath integer arithmetic/evaluation; no ImageMath import or
evaluation is used by this image decoder (Image.open, metadata, mode,
convert RGBA, tobytes only). Its open dependency alert remains reported;
this reachability finding is not a claim that Pillow or the worker is
universally vulnerability-free.

2026-12-25: The latest official PyPI release remains Pillow 13.0.0, with
no released patched version listed by the advisory. The exact requirement
and hashes remain unchanged; alert #44 is not dismissed or resolved.
The texture decoder now independently preflights the exact receipt bytes
at the material boundary, before Pillow opens them. The 4M individual and
remaining 8M aggregate pixel budgets apply before PNG inflate, with
non-material PNG color modes and color-key transparency refused before the
decoder runs. Its format and dimensions must match that preflight and its
RGBA byte count must match the validated dimensions. Tests assert allowed
PNG/JPEG decoding and that ordinary unsupported-mode/metadata, wrong format,
receipt mismatch and exceeded budgets never invoke Pillow at this boundary.
These tighten the reachable decode surface, not the affected ImageMath
dependency itself. Replacing Pillow with a native helper would require
verified in-process cross-platform linkage (strict Linux workers prohibit
child process creation); that release qualification is not claimed here.

Strict isolation and dependency controls are mitigation evidence, not a
general security certification. Adversarial fuzzing, platform policy
coverage and ongoing dependency vigilance remain release gates.

## Fail-closed boundaries and future qualification gates

Inputs are limited to 32 MiB, 32,768 authored specs, 4,096 prims, 500,000 corners,
128 corners per face, bounded triangulation work, 1 million expanded vertices
per frame, 2 million aggregate vertices, 64 samples and 128 MiB aggregate GLB
output. Explicitly rejected: custom plugin/resolver environment, unsupported composition
arcs, asset-path attributes other than validated layer arcs and static image inputs, unreferenced/unsupported
USDZ members, encrypted/compressed archives, unsupported schemas,
instancing, subdivision, nonplanar/self-intersecting or degenerate polygon faces,
unsupported attribute and material networks, nonconstant visibility/purpose,
skinning outside the explicit bounded skeletal lanes, topology animation, cameras/lights, curves, NURBS and arbitrary
texture links. The SDK decodes crate data before bridge-level complexity checks;
ordinary bridge checks are not a security sandbox. The optional Linux strict
worker adds tested OS isolation, but external validation and adversarial fuzzing
remain necessary before broad production deployment. No full OpenUSD, full USDZ, general native runtime or general
production-ready support claim is made by this lane.

## Official technical references

- [OpenUSD versioned package and metadata](https://pypi.org/project/usd-core/26.11/)
- [UsdGeom schema overview](https://openusd.org/release/user_guides/schemas/usdGeom/overview.html)
- [UsdGeom coordinate conventions](https://openusd.org/release/api/usd_geom_page_front.html)
- [UsdGeomXformCache](https://openusd.org/dev/api/class_usd_geom_xform_cache.html)
- [USD object model](https://openusd.org/release/api/_usd__page__object_model.html)
- [UsdStage loading and composition](https://openusd.org/dev/api/class_usd_stage.html)
- [UsdGeomPointBased geometry](https://openusd.org/release/api/class_usd_geom_point_based.html)
- [USDZ format specification](https://openusd.org/files/USDZFileFormatSpecification.pdf)

- [Official USD Preview Surface specification](https://openusd.org/release/spec_usdpreviewsurface.html)

## Batch 9 ? explicit USD skeletal bake profile

The optional --bake-skeleton flag enables checked UsdSkel classicLinear skinning into normal geometry snapshots (not a native editable skeletal asset). With --all-samples, optional --bake-step is a positive USD time-code increment; union with authored events must fit the existing maximum of 64 samples. With --time it evaluates the exact requested USD time. Default mode still refuses skel relationships. Source and receipt identify the explicit baked deformation profile; strict supported Linux closed USDZ/self-contained source routes qualify and never fall back. The editor registry retains this recipe for reimport and rollback. See [Batch 9 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md) for precise support and refusal boundaries.

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

### Native editable profile command

Use --native-skeleton --all-samples (exclusive of --bake-skeleton and --time). The output is one verified GLB with native skin and TRS tracks. Cook it using black_character_cook cook rig/frame-000000.glb character.bchar --hz 120. The geometry-cache cooker refuses this receipt. Batch 10 used the inverse transpose of the blended affine. Batch 11 native source imports use weighted individual joint inverse transposes and .bchar v3. Batch 12 also accepts bounded static inbetweens and direct mesh-local/sparse animation mapping and preserves native binary16 scale interpolation in .bchar v4; normal-map animated tangents still refuse. The registry accepts the matching native recipe, and native playback remains source/SDK-free.

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


## Scene interchange Batch 23 (2026-12-23)

Bounded static USD texture-coordinate graphs and material-specific UV charts are implemented and qualified: up to eight chained transforms and eight named charts across partitions, one effective chart/transform per native material part, positive-axis-aligned normal-map scale/translation. 24 real four-container imports across Windows/WSL, 18 malformed refusals, 24 tangent checks, 10 legacy regression passes, 12 native Vulkan/D3D12 renders with six graph/control pairs and six cross-backend pairs all pixel-identical; maximum UV error 2.9496e-8. Strict WSL self-contained USDZ qualified; arbitrary shader networks, animated/per-map UVs, physical Linux GPU and final full-format production gates remain open. See [Batch 23 report](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) and [proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json).


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.

## Scene interchange Batch 26 (2026-12-23)

Corrected a full Windows renderer link regression by making the renderer own its DQS deformation library dependency. The full Windows CI-equivalent build and 40/40 smoke tests, full Ubuntu WSL CPU build and 42/42 tests, static-CRT audit, 13 source-free headless assets and package/corpus checks pass locally. Strict Linux worker monitoring now continues after stdout/stderr close until process exit; pre-fix regression reproduced, 9/9 isolation tests on each Ubuntu/Kali WSL, actual pinned USD supervisor and Alembic visibility tests passed. Windows strict mode still refuses; periodic staged-output cap is not a disk quota. Exact new hosted CI and broader production gates remain open. [Detailed Batch 26 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md).

## Scene interchange Batch 27 (2026-12-23)

Fresh, manifest-verified ZIP release candidates cover 30 native cooked assets, retaining the 19-asset prior corpus and adding 11 recent DQS, indexed morph, material-UV, Blender shape-key and Alembic instance assets. Every asset is tested by the corrected inventory-driven verifier; same-stem cache/character launchers now have unique names. 131/131 Windows checks (including real Vulkan and D3D12 playback) and 44/44 Ubuntu WSL CPU checks pass. Both .bchar and .bgcache corruption are refused; 27/30 cross-platform cooked hashes match, with the three prior DQS numeric-equivalent but nonidentical outputs retained explicitly. Packages are source-free, not a clean independent physical hardware deployment. Full production gates remain open for strict Windows/Blender source isolation, breadth of unsupported source semantics, physical Linux graphics, independent clean-machine/performance qualification and upcoming exact-revision hosted CI. [Detailed Batch 27 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md).

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).
