# Vector graphics, sprites and 2.5D compositing

**Reference article.** A vector path is geometry plus a paint operation. A sprite is usually an image mapped to a quad. A 2.5D composition uses 2D assets with depth, perspective, or spatial ordering without requiring all elements to be modeled as complete 3D surfaces.

## Path and atlas contracts
For filled vectors, the nonzero and even-odd rules treat nested paths differently. Stroke parameters include width, cap, join and miter limit. Evaluate coverage in a stable sample space; the coordinate system for gradients and clips is not always the same as the screen coordinate system. Coverage is how much of a sample the shape occupies, not the intrinsic opacity of its paint.

For sprites, preserve pivot and trimmed bounds independently of UVs. Mipmaps filter beyond the intended sprite if atlas gutters are too small; extrude edge colors into padding and verify at each relevant scale. Premultiplied and straight-alpha textures must agree with the blend state. Grouping by material cannot reorder overlapping translucent objects arbitrarily: source-over compositing is order dependent.

## Patterns useful for creators
- Layer tracks for eyes, mouth, and effects can be composited independently into a visor texture so expressions follow the 3D surface.
- Virtual cameras and parallax planes improve depth cues; keep a defined z-order and know when a parallax move reveals missing offscreen artwork.
- Record text size, contrast, subtitle placement, and transition timing separately from the artwork so graphics can be revised without retiming dialogue.

**Fixture:** nested opposite-winding paths, a thick mitered stroke, two overlapping half-transparent sprites, and a trimmed sprite crossing a camera edge. Check resolution changes and reference renders on at least two backgrounds.

**Sources:** [W3C SVG2 painting rules](https://www.w3.org/TR/SVG2/painting.html), [Vello architecture](https://github.com/linebender/vello/blob/main/ARCHITECTURE.md), [Kiacoder's 2D graphics design notes](../research/29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md).
