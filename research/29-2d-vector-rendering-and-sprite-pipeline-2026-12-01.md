# 2D graphics frontier: vector coverage, stable tile bins, sprite atlases and hybrid lighting

## Which parts can I run?

The December proposal covers more than the current CPU sprite path. Start with [sprite preparation](../docs/2d/pipeline.md), the [render queue](../engine/2d/render_queue2d.h) and the [reference rasterizer](../engine/2d/reference_raster2d.h). The [standalone test procedure](../docs/2d/foundation.md#run-the-standalone-tests) exercises the implemented subset. The vector and motion-graphics experiment matrix below describes proposed coverage. A passing sprite test cannot establish arbitrary path or GPU support.

Date: 2026-12-01. Proposed Black Engine implementation contract and CPU reference results. The proposed combined API is broader than the implemented CPU modules.

## Sources and decision

[Vello architecture](https://github.com/linebender/vello/blob/main/ARCHITECTURE.md) documents multiple strategies: CPU preparation and sparse strip rasterization, GPU-assisted strips, and a separate compute-heavy research renderer. This supports an incremental approach: shared path/paint/coverage representation with a simple backend first. [Godot 2D rendering documentation](https://docs.godotengine.org/en/stable/tutorials/2d/index.html) and [Tiled map format](https://docs.mapeditor.org/en/stable/reference/tmx-map-format/) are ecosystem references. No third-party implementation copied. Vello repository documentation is evolving; pin a reviewed revision before evaluating a dependency.

Three independent workload classes:
1. Sprite/tile gameplay: instanced quads and atlas texture sampling; stable compositing order.
2. Vector artwork and editor UI: path commands, fill rules, stroke geometry, clipping and antialias coverage.
3. 2D cinematic effects: compositing groups, masks, gradients, filters, motion graphics and hybrid camera layers.

Do not force these through a full 3D material shader or require GPU compute for basic 2D. Keep lightweight compatibility backend.

## 1. Draw record proposal

Each immutable draw record holds stable insertion index, layer/order, transform, clip ID, resource ID, source rect, tint, blend mode and conservative screen bounds. A path record additionally holds path commands, fill rule, paint and stroke parameters. All coordinates in a documented logical canvas space; conversion to pixel centers occurs once. Draws with empty clipped bounds emit no work. Tile bin lists append in stable input order. Do not sort blended draws globally by texture because alpha composition is not commutative.

The CPU reference generates 180 overlapping and partially offscreen premultiplied RGBA rectangles on an odd-sized 73x51 canvas. Stable 8x8 bins compare exactly with the brute per-pixel compositor over all 3,723 pixels: candidate checks 670,140 -> 29,003 (95.67% reduction). This is only broad-phase candidate-check reduction, NOT GPU timings or full sprite rendering. Quantization occurs after each integer blend; texture filtering, MSAA, path clipping and sRGB are not included.

## 2. Native implementation order

D2-1/2/3: build independent pass with orthographic transform; define half-open viewport, pixel-center and scissor semantics. Validate against analytic quads on odd and even target sizes. Use premultiplied linear alpha; declare conversion at texture import/output, test transparent edges.
D2-4/6: stable adjacent batching; compare instanced quads with a CPU reference, then conservative tile culling. Track CPU preparation, uploads, actual GPU time and draw count. Limit per-tile list memory and report overflow; full draw-list fallback must preserve order.
D2-7/8/9: atlas packing with duplicated gutter texels, per-sprite logical extent and trimmed origin. At mip levels ensure sampling footprint stays in valid padding; pixel art uses nearest and integer scaling. Qualify rotated atlas entries separately.
D2-15/16/17: tile chunks with signed integer keys and floor division. Each edit increments generation, marks only affected mesh and collision chunks dirty; neighbor seam changes invalidate adjacent chunks. Tile IDs map to palette and material records. Imported maps must reject unsupported object types explicitly.
D2-27/28: 2D normal buffer and shadow silhouettes; no 3D GI overhead in ordinary sprite mode. Add separate direct 2D light pass; radiance intervals experimental.
D2-29: vector paths and distance fields. Start CPU flattening with device-space error tolerance. For cubic Bezier, derivative roots determine exact coordinate extrema. The second-wave CPU test checks 1,500 curves and 385,500 dense samples; no sampled point escaped calculated bounds (FP64 only, bounded coefficient range). Curves with near-degenerate roots and strokes require explicit tolerance and padding.

## 3. Vector fill and antialias contracts

Support line, quadratic and cubic segments and closed subpaths. Fill rules: nonzero winding and even-odd parity. Flatten with bounded recursion and screen-space tolerance; never silently truncate a path. Stroke joins/caps: bevel, round, miter with finite miter limit. For narrow strokes, use coverage, not just integer snapping. Clip stack produces intersection coverage; save/restore balance and nested group composition must be validated. Render layer opacity after composing the group (applying opacity individually changes overlap). Masks must have declared alpha or luminance semantics.

Vector GPU candidate: bin conservative bounds, evaluate tile coverage, then composite in stable order. Evaluate sparse strips versus conventional tessellation, keeping CPU raster oracle. Do not assume one method dominates small UI, text, complex animated paths and high-overdraw gradients. Fonts: use shaping and glyph metrics, not per-codepoint placement for complex scripts. Add right-to-left and mixed-script tests (Persian, English, numbers), fallback fonts and accessibility. Do not redistribute fonts without permission.

## 4. 2D materials and motion graphics

Sprite normals and height maps use explicit coordinate basis, Y convention and transparent-texel handling. For projected 2D shadows, extrude from light to silhouette, handle light inside occluder and offscreen blockers. Compare against exact line segments before soft shadow filtering. World-space lighting for 2.5D uses 3D depth only where enabled. For cinematic layers, explicit blend groups, masks, matte sources and sample timing; black transparent pixels are not an excuse for RGB fringes in compositing. Export straight versus premultiplied alpha with clear metadata.

## 5. Experiment matrix

- 1k/10k/100k quads: opaque, translucent, scattered, overlapping, offscreen and atlas changes.
- Tiny pixel art: odd viewport dimensions, integer scale, camera subpixel position, clipping, mip behavior.
- Vector: nested holes, self intersections, thin curves, degeneracy, long strokes and huge bounds; compare CPU oracle.
- Motion graphics: moving mask, nested alpha, text and camera cut; compare frame hashes after repeated seek and export.
- Tilemap: negative coordinates, chunk seam, incremental edits and collision update; independently verify old and new chunks.

Use proposed acceptance gates from 27-acceptance-and-documentation-design-2026-12-01.md; no new native GPU output claimed. Related D2, A2, CINE-32, CORE-13, LAB-7, PERF.

## Reproduction

Run the [frontier suite](experiments/frontier_reference_spikes.py) with seed 20261202 and compare its output with the [saved results](experiments/frontier_reference_results_2026-12-01.json). The [coverage registry](RESEARCH_COVERAGE_2026-12-01.md#reproduce-the-two-reference-suites) describes the two suites and their different seeds.
