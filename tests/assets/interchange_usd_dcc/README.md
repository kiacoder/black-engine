# Blender USD DCC interoperability regression

This tiny original fixture is independently authored by pinned Blender 5.2.2
LTS (build d13f752e3b9c), not by the OpenUSD bridge. The export source is an
asymmetric polygon with four distinguishable positions and UV corners, nonzero
translation and rotation, nonuniform scaling, a 2x2 base image with four
distinct pixels, metallic .31 and roughness .67. The second fixture adds a
separate tangent normal image with nonconstant green values. The authoring
script generates actual .blend input files, original RGB PNGs, and an
independent Blender world-space oracle. It calls Blender's native USD
exporter, preserving exact emitted files unchanged.

## Fixture contents

- original/{usda,usdc,usd,usdz}/asymmetric.<extension> are genuine exported
  containers. The three non-package sources use their own textures sidecar
  directories; the Blender-generated USDZ uses stored, uncompressed entries
  asymmetric.usdc and textures/asymmetric.png. USD is a genuine USDC crate
  here, not a renamed ASCII file.
- original/normal/{usda,usdz}/asymmetric.<extension> uses both packed
  authored base and normal PNGs (external sidecar copies for USDA, real
  USDZ members for the package).
- Each lane has its independent oracle.json with transformed positions in
  Y-up metres, Blender UVs, expected glTF top-left UVs, material constants and
  expected RGBA top-left image rows. The normal lane additionally records
  original RGB and expected green-inverted glTF normal bytes.
- The fixtures were copied byte-for-byte from Blender output;
  no metadata or layer normalization was performed. No .blend binaries with
  local authoring-system paths are committed. Regenerate them on demand.

The exporter initially authored harmless Blender-generated root metadata
(customData Blender.generated=true), ColorSpaceAPI names lin_rec709_scene
and srgb_rec709_display, neutral preview specular .5, and the normal map
data color-space with sourceColorSpace raw and scale/bias XYZ plus unused W.
The original bridge correctly refused unknown root metadata; Batch 3
narrowly recognizes these known no-effect/value-coherent cases. The normal
output is RGB, so its authored finite alpha scale/bias does not affect XYZ.
Unknown metadata, incompatible colors or unsupported scale/bias remain
unqualified. These files are never altered to make them pass.

## Reproduction

Run fixture validation using the approved pinned SDK dependencies and native
engine tools. Blender is not required in the CI host; committed originals are
copied privately before processing.

~~~text
python tests/assets/interchange_usd_dcc/validate_blender_usd.py --fixtures tests/assets/interchange_usd_dcc/original --inspector /absolute/path/to/black_asset_inspect --cook /absolute/path/to/black_character_cook --player /absolute/path/to/black_character_player
~~~

For independent fresh re-export, replace --fixtures and its argument with
--blender /absolute/path/to/blender. This uses the exact pinned Blender build
listed above for the qualified run. To generate editable originals without
running validation:

~~~text
blender --background --factory-startup --disable-autoexec --python-exit-code 17 --python tests/assets/interchange_usd_dcc/generate_blender_usd.py -- /new/empty/output
~~~

The validator invokes the public OpenUSD CLI, checks all source hashes before
and after import, then checks the GLB bytes against the independent oracle:
position/normal/UV per corner, positive winding, exact base and normal texel
channels, metallic/roughness factors, and independently reconstructed
per-triangle tangent frame and handedness. It then invokes native part
inspection, native cook-static, verifies decoded RGBA payloads inside the
cooked archive, and plays every cooked file after all temporary authoring
and intermediate GLB files have been removed. No graphics output claim is
made by this CPU playback test.

## Measured evidence (2026-12-22)

Pinned official OpenUSD 26.11 + Pillow 12.3.0 on THINKCOCO Windows and WSL Linux.
The Windows fresh Blender export and Windows/WSL committed-fixture passes
establish genuine independent DCC handoff. Six public source conversions and
six native cook/player passes on each platform (four base formats, two normal
formats). Position maximum 1.685874e-7 m; UV maximum 3.371748e-8. Both lanes
have one native part, 6 vertices and 2 triangles; base exact 16 decoded texture
bytes, normal lane exact 32 decoded texture bytes with predicted green
inversion and per-face tangent frame. The GLB and cooked payloads are
byte-identical across the corresponding encodings and both platforms:

| Lane | GLB SHA-256 | Cooked SHA-256 |
| --- | --- | --- |
| Base | e2023dff9d0fe3fd48901e128abb4a8e17d208fe28f61ec30d6f04ec68b5bb2e | 7ea4829f70b046f67dd12e69236b8e0164c2caa8c7c783a614a4932c982adc9f |
| Base + normal | 299f5dc91cb1577e96f9ffab5d499f46be227cb144860be29df8c02fea7ec341 | f8cf2d70cd8bc9d6710d848d2ef6440bffc0ed616906115aaf276ba576f05562 |

ZIP whole-file hashes of regenerated Blender packages can differ due to archive
timestamps, which is not content mismatch. The corresponding output GLB/cooked
hashes are the equivalence contract. Checked-in original source hashes are
retained by fixture attributes preserving exact DCC output bytes.

This is evidence for one bounded flat polygon/material interoperability lane,
not generalized Blender graph conversion, smooth tangent-space fidelity,
material baking, animated USD rigs, every external DCC, or hostile-file
qualification. Linux Blender itself was unavailable; Windows-authored exact
export files were independently converted and played on Linux.
