# Optional OpenUSD SDK bridge (first bounded qualification lane)

## What is actually supported

The engine does **not** link or contain OpenUSD. The explicit Python tool invokes
the official OpenUSD SDK 26.11 to read four genuine container encodings:
USDA ASCII, USDC crate, USD (detected by the real header), and multi-layer USDZ (confined polygon-layer profile)
package. It emits validated glTF 2.0 binary geometry snapshots with integrity
metadata for the native GLB importer and geometry-cache cooking workflow. It
does not impersonate a native USD importer, editable USD stage, or renderer.

The declared content profile is a confined local layer graph of polygon meshes,
Xforms/Scopes, constant UsdPreviewSurface factors, inherited material binding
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

Sublayers and external layer references with explicit absolute prim targets
are supported; internal references, implicit default-prim references,
payloads, inherits/specializes, variants without a valid authored selection,
variant target references and relocates remain outside scope. Selected
variants evaluate using SDK composition; variant editing/alternate asset
generation is not implemented. Layer offsets must be finite and positive
scale. Layer graph budgets: 32 layers, 64 MiB total, 128 authored dependency
edges, depth 8, 32,768 cumulative authored and estimated expanded specs.

USDZ members must be regular stored, unencrypted, correctly named aligned
layers. All members must be reachable from root; 64-byte data alignment,
archive member count, expanded size, CRC, duplicate and case-conflicting
names, traversal and nonlayer content are checked. Extraction uses trusted
private paths only, never unrestricted extractall. This is not a full USDZ
asset bundle; texture/image members and nested packages remain unsupported.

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

## Fail-closed boundaries and future qualification gates

Inputs are limited to 32 MiB, 32,768 authored specs, 4,096 prims, 500,000 corners,
128 corners per face, bounded triangulation work, 1 million expanded vertices
per frame, 2 million aggregate vertices, 64 samples and 128 MiB aggregate GLB
output. Explicitly rejected: custom plugin/resolver environment, unsupported composition
arcs, asset-path attributes other than validated layer arcs, unreferenced/nonlayer
USDZ members, encrypted/compressed archives, unsupported schemas,
instancing, subdivision, nonplanar/self-intersecting or degenerate polygon faces,
unsupported attribute and material networks, nonconstant visibility/purpose,
skinning, topology animation, cameras/lights, curves, NURBS and arbitrary
texture links. The SDK decodes crate data before bridge-level complexity checks;
these checks are not a security sandbox. Untrusted files still require a
resource-limited isolated process and external validation/fuzzing before broad
production deployment. No full OpenUSD, full USDZ, general native runtime or general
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
