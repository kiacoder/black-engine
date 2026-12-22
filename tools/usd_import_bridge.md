# Optional OpenUSD SDK bridge (first bounded qualification lane)

## What is actually supported

The engine does **not** link or contain OpenUSD. The explicit Python tool invokes
the official OpenUSD SDK 26.11 to read four genuine container encodings:
USDA ASCII, USDC crate, USD (detected by the real header), and single-layer USDZ
package. It emits validated glTF 2.0 binary geometry snapshots with integrity
metadata for the native GLB importer and geometry-cache cooking workflow. It
does not impersonate a native USD importer, editable USD stage, or renderer.

The declared content profile is a single local layer of polygon meshes,
Xforms/Scopes, constant UsdPreviewSurface factors, inherited material binding
and material face subsets. Transforms are evaluated using the SDK; coordinates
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
SDK evaluation. The tests reject composition arcs (reference/payload/sublayer),
asset-valued external data, variants, unsupported prims and deformation
properties, subdivision, invalid indices, unsafe/compressed USDZ archive members
and a text file disguised as USDC. CLI overwrite attempt preserves existing
manifest. Tests verify a failed source publishes no output. See the regression
fixture README for generation details.

## Fail-closed boundaries and future qualification gates

Inputs are limited to 32 MiB, 32,768 authored specs, 4,096 prims, 500,000 corners,
128 corners per face, bounded triangulation work, 1 million expanded vertices
per frame, 2 million aggregate vertices, 64 samples and 128 MiB aggregate GLB
output. Explicitly rejected: custom plugin/resolver environment, composition
arcs/sublayers/variants, references/payloads, dependencies/asset-path attributes,
extra USDZ members, encrypted/compressed archives, unsupported schemas,
instancing, subdivision, nonplanar/self-intersecting or degenerate polygon faces,
unsupported attribute and material networks, nonconstant visibility/purpose,
skinning, topology animation, cameras/lights, curves, NURBS and arbitrary
texture links. The SDK decodes crate data before bridge-level complexity checks;
these checks are not a security sandbox. Untrusted files still require a
resource-limited isolated process and external validation/fuzzing before broad
production deployment. No full OpenUSD, full USDZ, native runtime or general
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
