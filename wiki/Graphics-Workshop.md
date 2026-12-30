# Graphics workshop: from numbers to pixels

Build up one mental model: represent a pixel, decide what is visible, shade it in the right space, and decide what to reuse between frames. Start with any track. None of the code labs below requires an engine, packages, or a graphics card. They use Python 3 and print observable results before asking you to generalize.

## 1. Represent data correctly

- [Computer fundamentals](Tutorial-Computer-Fundamentals.md): identify bits, bytes, memory and work.
- [Texture row stride](Lab-Texture-Row-Stride.md): recover a pixel from padded rows.
- [Linear-light blending](Tutorial-Linear-Light.md): compare averaging encoded values with averaging light.
- [Alpha-aware mipmaps](Lab-Alpha-Aware-Mipmaps.md): keep invisible texels from contaminating the silhouette.

**Checkpoint:** Explain in one sentence each what the row stride, transfer function and alpha channel represent. Then predict the color of a mip sample next to a transparent texel.

## 2. Make geometry visible

- [First rasterizer](Tutorial-First-Rasterizer.md) and [Shared-edge rasterizer](Lab-Shared-Edge-Rasterizer.md): cover a triangle, then prevent gaps and double hits.
- [Perspective-correct UVs](Lab-Perspective-Correct-UVs.md): predict why a tilted checkerboard is not evenly spaced in screen coordinates.
- [Depth precision](Lab-Depth-Precision.md): estimate the cost of moving the near plane.

**Checkpoint:** Explain why a shared-edge failure, a depth conflict and a UV interpolation error look different. Show one intentionally broken and one fixed result.

## 3. Add light, motion and work order

- [Fog transmittance](Lab-Fog-Transmittance.md): split an optical interval without changing the result.
- [History rejection](Lab-History-Rejection.md): separate a useful sample from a ghost.
- [Pass dependency graph](Lab-Pass-Dependency-Graph.md): turn a pass specification into a legal execution order.
- [Frame timing](Tutorial-Frame-Timing.md): report tail latency as well as a typical frame.

**Checkpoint:** Choose a render defect, state which buffer first contains it, and propose the cheapest deterministic test to falsify your explanation.

## Capstone

Render a tiny [fog-wall scene](Workshop-Capstone-Fog-Wall.md) in Python. Its pixel assertions distinguish visible surface selection, fog integration, and display encoding. Add one intentionally broken variant and compare it to known sample values before judging the screenshot.

Use the [complete lesson index](Learn.md) for additional labs, and the [research library](Research-Library.md) to trace these ideas into real techniques.

## Check your work

The [triangle exercise](Tutorial-First-Rasterizer.md) covers 1,500 samples with the supplied vertices. The [shared-edge test](Lab-Shared-Edge-Rasterizer.md) checks 64 samples for exactly one owner each. The [fog wall](Workshop-Capstone-Fog-Wall.md) checks 1,120 wall pixels. If coverage changes before lighting is enabled, inspect coordinates and edge rules first.
