# OpenUSD regression fixtures

Original CC0 fixtures authored using the official OpenUSD 26.11 SDK. No third-party
artwork is included. Source and regeneration script are committed together.
The static and sampled scene each exist as .usda, .usd, .usdc and .usdz: actual
SDK exports/crates/packages, not renamed text files. The USD file happens to be
a crate. Its signature is independently checked by the bridge.

The source is Z-up in centimeters. A mirrored, concave five-corner mesh has a
0.75 m2 triangulated area with indexed corner UV and constant display RGB.
Parent translation is baked to world coordinates; panel has two triangles,
uniform normals and a distinct material face subset alongside inherited red
material. Static output is 3 material parts, 5 triangles and 15 expanded
vertices. Animation uses stage time codes -2, 1 and 13 at 24 tcps; parent
translation and panel points change, not topology. Negative timeline origin
tests absolute sample seconds and avoids implicit zero-based time.

Regenerate using an isolated optional SDK environment (see
[setup, scope, and evidence](../../../tools/usd_import_bridge.md)):

~~~sh
python tests/assets/interchange_usd/generate_usd_fixtures.py --out /tmp/black-usd-fixtures
~~~

Binary file bytes need not regenerate identically across SDK builds. Corresponding
decoded frame GLBs must remain identical for all four encodings. Tests also
measure expected shape, winding, normals, UVs, colors and timeline rather than
trusting exporter success or byte equality alone.

## Composition fixture (Batch 2)

Original CC0 SDK-authored root, sublayer and referenced triangle plus genuine
SDK-generated multi-layer package in composition/. The strong root overrides
the weak parent translation (1 to 10 meters) and selects large instead of small
variant (scale 2 instead of 1). Expected mesh world bounds are (10,0,0) to
(12,0,2). The native inspector must report 1 part, 3 vertices and 1 triangle.

Regenerate into a new output directory:

~~~sh
python tests/assets/interchange_usd/generate_usd_composition.py --out /tmp/black-usd-composed-fixture
~~~

Run tests/usd_composition_tests.py with the same optional SDK environment and
--inspector executable path. The equivalent composed USD/USDC roots are exported
by the test itself.
