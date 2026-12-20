# Black-Horizon: from atmosphere math to scene evidence

## Follow the current playable backdrop separately (2026-12-20)

The Stayborough-derived Project Horizon cumulus pass is a baked-sky scene component, not a result of the live planetary density benchmarks. Older transport and optimization claims keep their original fixtures.

[Current playable evidence](../docs/PROJECT_HORIZON_CUMULUS_SKY.md)

This is a guide to Kiacoder's public, dated findings. Atmosphere, surface materials, shadow visibility and indirect lighting describe different signals. A convincing sky is not evidence that it illuminates a room correctly. [Horizon One research map](../research/21-black-horizon-v1-lighting-foundations.md) · [Project Horizon findings](../docs/PROJECT_HORIZON_FINDINGS.md).

## Start with independent checks

| Signal | Example reference | What the reference proves |
|---|---|---|
| Atmospheric transmittance | [H3 milestone](../docs/BLACK_HORIZON_H3.md), [CPU atmosphere source](../engine/black_horizon_atmosphere.cpp) | CPU integration and a bounded native lookup-texture comparison. |
| Aerial perspective or fog | [Sampled depth milestone](../docs/BLACK_HORIZON_H3_6B_SAMPLED_DEPTH.md), [aerial perspective shader](../engine/shaders/black_horizon_atmosphere_aerial.frag) | Depth-aware work has an inspectable implementation; match the scene depth convention before comparing. |
| Persistent shadow residency | [Physical shadow atlas](../docs/BLACK_ENGINE_BEP028_PHYSICAL_SHADOW_ATLAS.md), [clipmap milestone](../docs/BLACK_ENGINE_BEP030_MULTILEVEL_SHADOW_CLIPMAPS.md) | Dated cache and page-management design/qualification, not universal motion performance. |
| Indirect radiance | [GI visibility prototype record](../docs/BLACK_HORIZON_GI005_VISIBILITY.md), [radiance research](../research/28-radiance-transport-deep-dive-2026-12-01.md) | The implementation record and literature/experiment designs have different evidence levels. |

At H3.1–H3.4, the project recorded a 256×64 RGBA16F transmittance LUT and an observed maximum CPU/GPU discrepancy of **0.000477672** for that milestone reference. The separate multiple-scattering approximation used a 32×32 lookup and independent CPU probes. Those numbers do not certify every weather condition or shader variant.

## Learn as much from negative results

The [empirical findings](../research/22-project-horizon-empirical-findings.md) show that finer shadow culling dropped many submitted triangles but substantially increased draws in one close scene. A bounded envelope took a more modest submission reduction while preserving the tested displayed comparison. This illustrates why triangle count alone can pick the wrong design. The same record describes authored hemisphere diffuse and analytic specular as approximations: do not present them as physical sky IBL or indirect scene lighting.

**Suggested scene:** Put an occluder across a camera-space fog volume, give the sky and one wall contrasting colors, and move only the camera. Then hold the camera still and change only the sun. Log changed pages separately from native GPU timing and compare depth, transmittance and final linear HDR buffers. See [Atmosphere and volumes](Atmosphere-and-Volumes.md), [Shadows and visibility](Shadows-and-Visibility.md) and [Rendering bug triage](Rendering-Bug-Triage.md).

See [shadow atlas evidence](Shadow-Atlas-Evidence.md), [GI publication](GI-Publication-and-Fences.md), and [temporal resolve evidence](Temporal-Resolve-Evidence.md) for separate component proofs.
