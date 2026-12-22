# Learn computers and graphics

Use these as practical lessons, in order or independently. Each tutorial starts with a small experiment, gives an expected result, and ends with a change you can try. Neither Black Engine nor a GPU is needed for the fourteen offline code lessons or the capstone. Python examples use the standard library only.

| Lesson | Time | You will be able to… |
|---|---:|---|
| [Computer fundamentals](Tutorial-Computer-Fundamentals.md) | 15–25 min | Explain bits, file bytes, memory, processes, and the difference between CPU and GPU work |
| [Your first rasterizer](Tutorial-First-Rasterizer.md) | 25–45 min | Draw a triangle to a pixel buffer you wrote yourself |
| [Blend pixels in linear light](Tutorial-Linear-Light.md) | 15–25 min | Predict a visible compositing difference and test it |
| [Measure a frame-time budget](Tutorial-Frame-Timing.md) | 15–25 min | Read median and tail latency without confusing a benchmark with FPS |
| [Capture your first real GPU frame](Tutorial-GPU-Frame-Capture.md) | 30–45 min | Follow one pixel or draw from data to shader to final output |

## Four follow-up labs

| Lab | Time | You will be able to… |
|---|---:|---|
| [Shared-edge rasterizer](Lab-Shared-Edge-Rasterizer.md) | 20–30 min | Prove two triangles cover a quad without cracks or double hits |
| [Depth precision](Lab-Depth-Precision.md) | 20–30 min | Measure conventional and reversed floating-point depth precision |
| [Importance sampling](Lab-Importance-Sampling.md) | 20–30 min | Estimate the same integral with less noise |
| [Texture row stride](Lab-Texture-Row-Stride.md) | 15–25 min | Decode a padded pixel buffer and spot bad stride |

### Research into practice

- [Reproduce a virtual texture seam](Lab-Virtual-Texture-Seam.md): see how an atlas can sample the wrong physical neighbor and how border texels fix it. Python, 15–25 min.
- [Explore the research library](Research-Library.md): follow Lumen, GigaVoxels DP, virtual textures and PSSR through primary sources and project experiments.

## Graphics workshop: five additional labs

| Lab | You will be able to… |
|---|---|
| [Perspective-correct UVs](Lab-Perspective-Correct-UVs.md) | Predict the difference between affine and perspective-correct interpolation |
| [Alpha-aware mipmaps](Lab-Alpha-Aware-Mipmaps.md) | Keep fully transparent texels out of visible color |
| [Fog transmittance](Lab-Fog-Transmittance.md) | Check that splitting a homogeneous slab preserves the result |
| [History rejection](Lab-History-Rejection.md) | Keep valid motion history and reject a disocclusion |
| [Pass dependency graph](Lab-Pass-Dependency-Graph.md) | Schedule passes and reject a dependency cycle |

The [guided graphics workshop](Graphics-Workshop.md) puts these into an order and ends with a [rendered fog-wall capstone](Workshop-Capstone-Fog-Wall.md).

## After the tutorials

Build a small offline demo with a fixed camera, one opaque object, one light and a reproducible timeline. Write down what you expect before rendering. Add one feature at a time: depth, texturing, material response, then shadows or motion. Save one accepted capture for each step. If a change makes it worse, keep the evidence and explain why.

Jump to the matching [reference articles](README.md) when you need definitions, limitations, or sources. For a systems starting point, pair the fundamentals lesson with [Memory layout](Memory-Layout-for-Graphics.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Learn the validated end-to-end importer ladder: source/semantic contract, analytic fixture and independent export, CPU reference, GPU capture, editor edit/undo, cooked runtime and fresh package. Reuse the playbook for practical exercises.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
