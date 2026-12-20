# Atmosphere, fog, clouds and participating media

## A baked preview is not participating media (2026-12-20)

Horizon stores clear RGB and signed cloud contrast. It moves only the cloud lookup and writes a distant background; it does not integrate light through changing scene depth, occlude the light cast onto the mountain or make local fog. These limits are why matching a visual design can precede qualifying a real weather renderer.

[Project Horizon cumulus preview](../docs/PROJECT_HORIZON_CUMULUS_SKY.md)

**Reference article.** Participating media absorb, scatter and sometimes emit light. Extinction is the sum of absorption and out-scattering coefficients. Transmittance along a ray is exp(-integral sigma_t ds). A phase function describes how scattered energy is redistributed across directions; density alone does not determine the brightness of a cloud.

For ordered near/far segments, store radiance contributions E and remaining transmittance T. Compose near segment a and far segment b as E = E_a + T_a E_b, T = T_a T_b. Composition is associative when segments are adjacent and ordered, not commutative. If a third term represents the distant surface or sky, multiply that term by the full T. This is one reason a screen overlay alone cannot faithfully represent arbitrary scene-depth weather.

To change the local scene without accidentally changing the approved sky, see the [shared sky playbook](Shared-Sky-Playbook.md).

## Separate models and caches
- Atmosphere: use altitude-dependent scattering and absorption, angular phase terms and an explicit sun direction. A precomputed LUT trades runtime cost for limited dimensions, interpolations, and invalidation rules.
- Fog: local or world volumes should account for ray termination by opaque surfaces. Depth reconstruction and temporal reprojection need the same projection convention as geometry.
- Clouds: distinguish density fields, cloud-layer geometry, light marching or approximations, and shadowing. A fast density function is not evidence that light integration is fast.
- Caches: record what is stable (planet profile), what changes slowly (sun/weather), and what invalidates at cuts or moving occluders.

## Debugging by falsification
Use a constant-density slab with known transmittance, then test split-segment equivalence. Use a dark foreground wall and bright sky, confirm fog stops at the wall, and repeat across a depth discontinuity. For clouds, compare under/inside/above views across a fixed weather seed. Log optical samples, step count, shadow samples, cache hits, and exposure. Gradient banding may be sampling, precision, phase, or output quantization; isolate each before attributing it to the noise field.

**Sources:** [Bruneton and Neyret, Precomputed Atmospheric Scattering](https://doi.org/10.1111/j.1467-8659.2008.01245.x), [Bruneton's documented implementation](https://ebruneton.github.io/precomputed_atmospheric_scattering/index.html), [Guerrilla Decima lighting and weather](https://www.guerrilla-games.com/media/News/Files/DecimaSiggraph2017.pdf), [PBRT 4e](https://pbr-book.org/4ed/contents).

Prove the composition rule with the [fog slab lab](Lab-Fog-Transmittance.md) and the [fog-wall image exercise](Workshop-Capstone-Fog-Wall.md).
