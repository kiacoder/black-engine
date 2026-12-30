# Independent ASWF USD Working Group test assets

Immutable original files from [USD Working Group assets](https://github.com/usd-wg/assets/tree/091bb5c6f8eb665ad4cf9d6c10025cecc07eda88), commit 091bb5c6f8eb665ad4cf9d6c10025cecc07eda88. Downloaded 2026-12-22, no model/art/texture modifications. Preserve source-specific attribution and license; repository-wide license is not assumed to override asset-specific terms. Vendored README copies retain source attribution and licensing; unbundled upstream screenshot links are explicitly annotated as omitted. The original source documents remain available through the pinned upstream tree.

| Asset | License/attribution | Original asset |
| --- | --- | --- |
| AnimatedTriangle.usdz | Public domain / [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/); source notice gives public domain status. | [Upstream](https://github.com/usd-wg/assets/blob/091bb5c6f8eb665ad4cf9d6c10025cecc07eda88/test_assets/USDZ/AnimatedTriangle/AnimatedTriangle.usdz) |
| BoxAnimated.usdz | Cesium donation for glTF testing; [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Unmodified source asset, no endorsement implied. | [Upstream](https://github.com/usd-wg/assets/blob/091bb5c6f8eb665ad4cf9d6c10025cecc07eda88/test_assets/USDZ/BoxAnimated/BoxAnimated.usdz) |
| RoughnessTest.usdz | Created on contract by Nika Somkhishvili; Unity waived rights, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). | [Upstream](https://github.com/usd-wg/assets/blob/091bb5c6f8eb665ad4cf9d6c10025cecc07eda88/test_assets/RoughnessTest/RoughnessTest.usdz) |

RoughnessTest is a real-world boundary asset, not a demonstration that this entire material network works. It uses six meshes, named UVW, texture/constant roughness, non-default IOR, and independently connected opacity; the current bounded bridge must refuse unsupported authored semantics rather than silently alter appearance. AnimatedTriangle and BoxAnimated are independent sample-clock and native cooked playback evidence. The test verifies raw SHA-256, native part bounds against direct SDK world coordinates, authored time events, and source-free runtime playback, and requires specific ordinary refusal for remaining unsupported material semantics. See tests/usd_public_corpus_tests.py.

## Batch 8 independent boundary assets

- [InterpolationTest](https://github.com/usd-wg/assets/tree/091bb5c6f8eb665ad4cf9d6c10025cecc07eda88/test_assets/USDZ/InterpolationTest), public domain CC0. Actual JPEG contains EXIF, Ducky and XMP APP metadata; current bounded image route refuses instead of stripping unknown color/orientation semantics.
- [RiggedSimple](https://github.com/usd-wg/assets/tree/091bb5c6f8eb665ad4cf9d6c10025cecc07eda88/test_assets/USDZ/RiggedSimple) and [RiggedFigure](https://github.com/usd-wg/assets/tree/091bb5c6f8eb665ad4cf9d6c10025cecc07eda88/test_assets/USDZ/RiggedFigure): Cesium donation for glTF testing, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The original asset bytes and README attribution are unmodified; local README screenshot references are annotated as omitted. Both expose USD skeletal animation relationships which the bridge refuses explicitly; no unskinned approximation or false successful import.

These are new independent negative tests, not accepted model support. All runs must preserve the input digest and publish nothing on refusal.

## Batch 9 explicit skeletal bake lane

RiggedSimple/RiggedFigure still must refuse in the default static/discrete geometry bridge when the skeletal flag is omitted. The separate explicit opt-in --bake-skeleton evaluates supported native USD Skel linear-blend skinning through the pinned SDK into a source-free geometry cache. It does not expose an editable native skeleton, blend shapes, or arbitrary USD Skel. See [independent LBS oracle and actual source-free runtime tests](../../usd_skeletal_bake_tests.py).

## Reading the fixture manifest

The [manifest](MANIFEST.json) distinguishes expected acceptance (AnimatedTriangle and BoxAnimated) from expected refusal (InterpolationTest, RiggedFigure, RiggedSimple and RoughnessTest). A refusal can be the correct result for the bounded importer profile. All six local archives matched their recorded sizes and SHA-256 values and passed ZIP member integrity checks during review. These checks cover file identity and archive integrity. They do not execute the importer or validate the authored animation.
