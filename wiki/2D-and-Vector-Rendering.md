# Vector graphics, sprites and 2.5D compositing

**Reference article.** A vector path is geometry plus a paint operation. A sprite is usually an image mapped to a quad. A 2.5D composition uses 2D assets with depth, perspective, or spatial ordering without requiring all elements to be modeled as complete 3D surfaces.

## Engine examples

For a playable example, start with [Ghost Circuit](../docs/2d/ghost_circuit.md) and its [Windows playtest](../docs/2d/ghost_circuit_playtest.md). To trace a frame or diagnose a failure, follow the relevant row.

| Task | Reading order |
| --- | --- |
| Prepare sprites | [Foundation](../docs/2d/foundation.md) → [Sprite preparation](../docs/2d/pipeline.md) → [CPU textures](../docs/2d/textures.md) |
| Draw a frame | [Runtime](../docs/2d/runtime.md) → [Integration](../docs/2d/integration.md) → [Win32 sample](../docs/2d/win32_sample.md) → [Dual backends](../docs/2d/dual_backend.md) |
| Diagnose rejected draws | [Validation](../docs/2d/validation.md) → [Numerical and lifetime rules](../docs/2d/hardening.md) |
| Trace budget limits | [Collection](../docs/2d/collection_budget.md) → [Hierarchy](../docs/2d/hierarchy_budget.md) → [Merge](../docs/2d/merge_budget.md) → [CPU rendering](../docs/2d/reference_budget.md) |
| Explore collision | [Tile world](../docs/2d/world.md) → [Kinematic game](../docs/2d/game.md) → [Physics](../docs/2d/physics2d.md) → [Rigid contacts](../docs/2d/rigid_contacts2d.md) → [Rotating CCD](../docs/2d/rotating_ccd2d.md) |
| Reproduce a run | [Ghost trial](../docs/2d/ghost_trial.md) → [Replay contract](../docs/2d/replay.md) → [Showcase](../docs/2d/replay_showcase.md) |
| Package a playtest | [Export checks](../docs/2d/export_validation.md) → [Offline package](../docs/2d/offline_package.md) |

## Path and atlas contracts
For filled vectors, the nonzero and even-odd rules treat nested paths differently. Stroke parameters include width, cap, join and miter limit. Evaluate coverage in a stable sample space; the coordinate system for gradients and clips is not always the same as the screen coordinate system. Coverage is how much of a sample the shape occupies, not the intrinsic opacity of its paint.

For sprites, preserve pivot and trimmed bounds independently of UVs. Mipmaps filter beyond the intended sprite if atlas gutters are too small; extrude edge colors into padding and verify at each relevant scale. Premultiplied and straight-alpha textures must agree with the blend state. Grouping by material cannot reorder overlapping translucent objects arbitrarily: source-over compositing is order dependent.

## Patterns useful for creators
- Layer tracks for eyes, mouth, and effects can be composited independently into a visor texture so expressions follow the 3D surface.
- Virtual cameras and parallax planes improve depth cues; keep a defined z-order and know when a parallax move reveals missing offscreen artwork.
- Record text size, contrast, subtitle placement, and transition timing separately from the artwork so graphics can be revised without retiming dialogue.

**Fixture:** nested opposite-winding paths, a thick mitered stroke, two overlapping half-transparent sprites, and a trimmed sprite crossing a camera edge. Check resolution changes and reference renders on at least two backgrounds.

**Sources:** [W3C SVG2 painting rules](https://www.w3.org/TR/SVG2/painting.html), [Vello architecture](https://github.com/linebender/vello/blob/main/ARCHITECTURE.md), [Kiacoder's 2D graphics design notes](../research/29-2d-vector-rendering-and-sprite-pipeline-2026-12-01.md).
