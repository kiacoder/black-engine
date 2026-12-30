# Shadow atlas evidence: logical pages, physical slots and receiver tests

## Dated local qualification - 30 December 2026

[Final GPU qualification](../docs/GPU_SHADOW_QUALIFICATION_2026-12-30.md): published 02bc48e passed all 43 native checks, including 16 material-family curved-shadow cases with zero false unoccluded pixels and all 514 contact blocker samples retained per case; 10/10 hosted push workflows plus dynamic main check passed. [Earlier handoff](../docs/GPU_QUALIFICATION_HANDOFF_2026-12-30.md) records the failed 29/31 candidate and discarded fine-derivative experiment. This is a scoped repair, not all shadow quality.

[Page and residency code](../engine/black_horizon_shadow_pages.cpp) · [CPU page tests](../tests/black_horizon_shadow_pages_tests.cpp) · [Physical atlas prototype](../docs/BLACK_ENGINE_BEP028_PHYSICAL_SHADOW_ATLAS.md) · [Clipmap prototype](../docs/BLACK_ENGINE_BEP030_MULTILEVEL_SHADOW_CLIPMAPS.md).

A logical page describes a region in light space. Its physical slot is temporary. A receiver must find a covering, resident logical page and sample its mapped slot, not infer physical position from logical coordinates. A clipmap gives multiple scales; one policy is to try the finest covering resident page and fall back to a coarser one. Missing data needs an explicit final behavior.

## Why one GPU test is not enough

| Test type | Oracle | Failure it isolates |
|---|---|---|
| Page bookkeeping | Coordinates, retained keys, invalidation and slot ownership | Bad reuse or a double allocation. |
| Physical atlas write | Read back D32 and compare to standalone page renders and a geometric reference | Clearing a neighboring slot or drawing with the wrong offsets. |
| Receiver selection | Shuffle slot mappings and remove selected fine/coarse pages; compare depth/lighting against independent sample positions | Incorrect lookup, edge filtering or fallback. |
| Scene acceptance | Matched native captures over camera, caster and light changes | Temporal behavior missed by steady geometric fixtures. |

The historical BEP-028 physical-atlas run used 128-pixel interiors with two guard pixels on each side, so a slot occupied 132×132 texels. It compared all **2,787,840 depth samples per API** across five frames to standalone references, with a separate analytic check. The BEP-030 receiver fixture used two clipmap levels and explicitly excluded pixels near numerically ambiguous boundaries from its analytic comparison. It did not establish exact full-frame agreement or four-level GPU coverage. [Native atlas test](../tests/black_horizon_shadow_atlas_tests.cpp) · [Native clipmap test](../tests/black_horizon_shadow_clipmap_tests.cpp).

**Fresh rerun:** At public revision 6bb25ef, the atlas test again checked 2,787,840 samples on each API and printed an analytic maximum absolute depth error of 2.53711×10⁻⁸. The atlas receiver and clipmap fixtures also passed on D3D12 and Vulkan. This independently reran the project's fixtures; it was not a new performance experiment.

**Debug order:** Show selected level, logical key, slot and resident state before inspecting bias. Then test a caster crossing a page boundary with a stationary camera, and follow with a stationary caster and moving camera. Compare raw linear depth and final masks separately. Related: [Virtual texture seams](Lab-Virtual-Texture-Seam.md).
