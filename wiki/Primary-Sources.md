# Primary sources and reading order

Start with the exact chapter or paper relevant to a claim. A course or vendor presentation is evidence of what its authors describe, not an independent benchmark.

| Topic | Primary source | What to use it for |
|---|---|---|
| Light transport and sampling | [PBRT, fourth edition](https://pbr-book.org/4ed/contents) | Radiometry, BRDFs, Monte Carlo estimators, media and path sampling |
| Shader material conventions | [Filament PBR notes](https://google.github.io/filament/Filament.html) | One production-oriented microfacet and material model, not the only convention |
| Animation and exchange | [Khronos glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) | Scene graphs, skins, morph targets, material texture semantics |
| GPU resource ordering | [Vulkan synchronization](https://docs.vulkan.org/spec/latest/chapters/synchronization.html), [D3D12 barriers](https://learn.microsoft.com/en-us/windows/win32/direct3d12/using-resource-barriers-to-synchronize-resource-states-in-direct3d-12), [WebGPU draft of 16 Nov 2026](https://www.w3.org/TR/2026/CRD-webgpu-20261116/) | Compare explicit obligations and limits |
| Simplification and virtual geometry | [QEM](https://www.cs.cmu.edu/~garland/quadrics/), [Nanite 2021](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf) | Error metric vs full production geometry architecture |
| Terrain | [Losasso and Hoppe, Geometry Clipmaps](https://hhoppe.com/proj/geomclipmap/) | Nested grids, update footprint and transitions |
| Shadows | [Reeves et al.](https://doi.org/10.1145/37402.37435), [Microsoft CSM guide](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/cascaded-shadow-maps) | Filtering depth tests and splitting view depth |
| Indirect lighting | [DDGI](https://jcgt.org/published/0008/02/01/), [Lumen course](https://advances.realtimerendering.com/s2022/index.html) | Probe visibility and a separate production GI system |
| Direct light sampling | [ReSTIR DI](https://doi.org/10.1145/3386569.3392481) | Reservoir-based reuse, with original scope |
| Atmosphere and cloud rendering | [Bruneton and Neyret](https://doi.org/10.1111/j.1467-8659.2008.01245.x), [Guerrilla Decima course](https://www.guerrilla-games.com/media/News/Files/DecimaSiggraph2017.pdf) | Atmospheric transport and authored sky/weather tradeoffs |
| Temporal reconstruction | [Karis temporal supersampling slides](https://de45xmedrsdbp.cloudfront.net/Resources/files/TemporalAA_small-59732822.pdf), [AMD FSR 2 manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-temporal/) | History, motion and integration requirements |
| 2D paint | [SVG 2 painting](https://www.w3.org/TR/SVG2/painting.html), [Vello](https://github.com/linebender/vello/blob/main/ARCHITECTURE.md) | Fill rules and vector renderer architecture |
| Color | [CSS Color 4 draft of 7 Dec 2026](https://www.w3.org/TR/2026/CRD-css-color-4-20261207/) | Published color-space and transfer definitions; not an engine HDR output specification |
| Editing and verification | [OpenTimelineIO](https://opentimelineio.readthedocs.io/en/latest/), [Nsight Graphics GPU Trace](https://docs.nvidia.com/nsight-graphics/UserGuide/gpu-trace-overview.html) | Timeline semantics and measurement scope |

For local original project work, see the [research catalogue](Original-Research-Index.md). Keep links pointed at originals and prefer a pinned specification or paper version when exact behavior matters.

## Native interchange lessons and reusable qualification (2026-12-22)

Interchange lessons are grounded in the pinned Khronos sample corpus and glTF specification, original Wavefront material options, pinned ufbx and libjpeg-turbo sources and licenses; exact provenance lives in the corpus/third-party manifests rather than an unsupported attribution.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
