# Color, HDR, and compositing

**Reference article.** HDR rendering, HDR output and tone mapping are different operations. Rendering in a floating-point linear buffer lets scene-light values exceed 1. Displaying HDR additionally needs compatible output encoding, display modes and metadata where required. A screenshot cannot establish physical luminance unless its calibration and transform are known.

## Suggested signal path
Texture decode -> working primaries and white point -> linear shading and compositing -> exposure -> tone and gamut mapping -> output transfer function. Declare the representation on each interface. Protect signed or out-of-gamut intermediates from accidental clamping until the intended mapping step. Debug display values separately from underlying scene values.

For premultiplied alpha, color compositing of source over destination is C_s + (1-a_s) C_d. If colors are straight/unassociated, multiply each by its opacity before using that expression. Do not mix the two conventions in one pass. Incorrect color encoding or alpha handling causes tinted halos, even if geometry and texture placement are correct.

A fixed exposure is useful for comparisons; auto-exposure changing after a small edit can hide a regression across a shot. Evaluate the luminance histogram, percentile cutoffs, adaptation limits and recovery over time. Do not use the tone mapper to fix invalid incoming radiance.

## Reference tests
- A neutral ramp and extreme chroma ramp for clipping, negative values and gamut handling.
- An alpha edge over black, white and colored backgrounds.
- A dark room to bright outdoors camera path with identical exposure start and stop conditions.
- A known grey tile, measured before and after the output transform, to catch double-encoding.

Render with descriptive alt text and provide before/after crops plus a numerical table. Colors alone are a poor indicator of severity in a diagnostic UI.

**Sources:** [CSS Color 4 (color spaces and transfer definitions)](https://www.w3.org/TR/2026/CRD-css-color-4-20261207/), [SVG paint/compositing context](https://www.w3.org/TR/SVG2/painting.html), [Filament PBR reference](https://google.github.io/filament/Filament.html).

## Native interchange lessons and reusable qualification (2026-12-22)

Native supported material maps preserve color encoding: base/emissive sRGB, normal/roughness/metallic linear. JPEG scope remains 8-bit baseline/progressive supported inputs; ICC/EXIF, high precision, and full HDR codec support remain separately tracked.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
