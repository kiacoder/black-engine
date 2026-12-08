# Graphics research library

Use this library to follow an idea from a primary source to a Black Engine experiment. A citation establishes what a source reported; a checked-in implementation establishes that the code exists; a dated test establishes what passed on a specific fixture. None substitutes for the others.

| Read | Primary evidence | What to look for |
|---|---|---|
| [Lumen: hybrid tracing, caches and final gather](Lumen-Research-Guide.md) | SIGGRAPH 2022 course deck and notes, 199 PDF pages | Separate ray traversal, hit lighting and final gather |
| [GigaVoxels DP: schedule work around missing bricks](GigaVoxels-DP-Research-Guide.md) | ACM paper, 11 PDF pages | Cache residency, suspend/resume and GPU occupancy |
| [Virtual textures: indirection, borders and binding](Virtual-Texturing-Research-Guide.md) | HAL technical report, 14 PDF pages including archive cover | Measure steady-state sampling separately from mapping churn |
| [PSSR: design the math around the model](PSSR-Research-Guide.md) | SIGGRAPH 2026 presentation, 84 PDF pages | Separate reprojection from learned decisions and platform claims |
| [Black-Mesh: from source geometry to an LOD frontier](Black-Mesh-Research-Trace.md) | Project notes, C++ implementation and dated fixtures | Check ancestry, error, seams and submission separately |
| [Black-Horizon: from atmosphere math to scene evidence](Black-Horizon-Research-Trace.md) | Project notes, CPU reference, native shader and capture records | Validate one signal at a time; don't equate shadows, IBL and GI |

## Study routes

- **Rendering architecture:** [Geometry and visibility](Geometry-and-Visibility.md) → [GPU synchronization](GPU-Synchronization-and-Frame-Graphs.md) → [GigaVoxels DP](GigaVoxels-DP-Research-Guide.md).
- **Lighting:** [Monte Carlo light transport](Monte-Carlo-Light-Transport.md) → [Lumen](Lumen-Research-Guide.md) → [Black-Horizon evidence](Black-Horizon-Research-Trace.md).
- **Image quality:** [Textures and sampling](Textures-and-Sampling.md) → [Virtual textures](Virtual-Texturing-Research-Guide.md) → [Temporal debugging](Temporal-Debugging-Playbook.md) → [PSSR](PSSR-Research-Guide.md).
- **Production, animation and tools:** [Repository research atlas](Repository-Research-Atlas.md) links the project's public original records, including creative tools and profiling, not just its rasterizer.

## How this reading pass was done

Text was extracted across 308 PDF pages from four documents. For Lumen, the extracted material includes speaker notes. The PSSR source has speaker notes plus slide graphics; text extraction alone cannot establish details only shown in a diagram or video. Page ranges throughout this library are **one-based PDF page numbers**, not printed page numbers. Source-reported performance has not been independently reproduced here.

The original papers remain the source of record; these guides explain and compare them without republishing their figures. The [original research index](Original-Research-Index.md) remains available alongside the [research and inventions register](Research-and-Inventions.md).

See the [implementation evidence guide](Implementation-Evidence-Guide.md) for source-and-fixture walkthroughs and a fresh scoped build.
