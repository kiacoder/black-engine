# Horizon One H1.0G / H2 — Scene Sun + Time-of-Day Foundation

**Date:** 2026-11-22
**State:** accepted on native D3D12/Vulkan.
**Previous:** [H1.0F](BLACK_HORIZON_H1_0F.md).
**Next:** H3 / BH-040 — atmosphere LUT sky + aerial perspective.

## Goal

Replace fixed preview/material light constants with one validated, scene-owned Sun source that can be authored or animated without rebuilding geometry or rewriting every material resource.

This milestone establishes the shared source that later atmosphere, sky light and shadows must consume. It does **not** claim that those later systems already exist.

## Scene contract

`SunLightV1` owns:

- the existing backend-neutral `DirectionalLight`;
- physical visible-disk angular diameter (default ~0.536 degrees);
- enabled state.

`SceneLightingV1` owns the Sun plus the current `LightingEnvironment`.

`Scene` exposes:

- `SetLightingV1(...)`;
- `SetSunAnglesV1(azimuthRadians,elevationRadians)`;
- `LightingV1()`;
- an isolated `LightingRevision()`.

Angle convention:

- +Y is up;
- azimuth 0 points the Sun direction-to-light toward +Z;
- azimuth +pi/2 points +X;
- elevation is constrained to [-pi/2,+pi/2].

Invalid/non-finite authored state fails transactionally. Reapplying identical lighting is idempotent and does not dirty the Scene.

A lighting edit increments the generic Scene revision plus only the lighting revision. Structure, mesh, transform and Black-Mesh LOD revisions remain unchanged.

## Renderer revision isolation

The renderer classifies Scene lighting independently from geometry.

A Sun-only edit:

- does not call scene geometry reconciliation;
- does not refresh transforms;
- does not increment the geometry revision;
- does not rebuild the Black-Mesh GPU-driven scene;
- does not invalidate mesh/texture/material ownership.

The legacy classic directional-light path and the PBR material path both consume the same Scene Sun state.

## Shared Scene-light GPU ABI

The accepted 64-byte `GpuDirectionalLightingV1` block is reused as the Scene-light payload:

1. direction-to-light;
2. RGB color + illuminance;
3. ambient radiance;
4. enable/parameter vector.

Classic PBR material shaders now declare a second fragment uniform buffer at logical **binding 9**. The existing material UBO remains at binding 5.

The material UBO ABI stays stable and immutable after creation. Its historical direct-light fields remain compatibility padding/data for the current ABI; live direct lighting is sourced from binding 9.

The RHI adds the bounded `IsGraphicsSceneLitPbrLayoutV1` contract:

- 2–4 sampled Texture2D resources;
- exactly one sampled environment Cube;
- exactly two fragment UBOs;
- material UBO at binding 5;
- Scene-light UBO at binding 9.

D3D12 and Vulkan multi-resource snapshots now support two independently addressed uniform buffers without converting v1 to a bindless descriptor model.

## Frame-ring update policy

The Scene-light payload is stored in a dedicated **three-slot** renderer ring.

Each slot is a backend-aligned 256-byte HostVisible UniformBuffer containing the 64-byte Scene-light payload. Before a slot is reused, only that slot's previous submission fence is checked.

On a changed lighting revision:

- exactly one 64-byte payload is updated for the current slot;
- no material UBO is rewritten;
- no texture/sampler/mesh cache is churned;
- no global prior-frame fence wait is introduced.

This keeps animated time-of-day independent of material count.

## Shader families

Binding 9 is consumed by all classic Horizon PBR families:

- base-color + metallic/roughness;
- normal mapped;
- emissive textured;
- normal + emissive textured;
- sparse raster variants for cull/front-face/BLEND policy.

The four Vulkan fragment SPIR-V blobs were regenerated from the updated GLSL source.

## Native acceptance proof

Using the accepted imported C.3 material:

- default Scene Sun, D3D12: **(1,1,7)**;
- default Scene Sun, Vulkan: **(1,1,7)**;
- rotate only the Scene Sun behind the +Z surface, D3D12: **(0,0,0)**;
- rotate only the Scene Sun behind the +Z surface, Vulkan: **(0,0,0)**.

The lighting-only edit reports:

- scene reconciliations delta: **0**;
- transform refresh delta: **0**;
- live buffer update bytes: **64**.

All prior F/E/D/C/B renderer pixel oracles remain unchanged.

The lower-level native D3D12 and Vulkan RHI suites also pass with the new two-UBO UV-PBR layout, including sRGB, varying-UV, sampler addressing, descriptor snapshot, depth, timestamp and indirect-compute regressions.

## Whole-tree acceptance

Focused Debug H1.0G acceptance: **7/7 PASS**.

Complete serial builds:

- Debug `ALL_BUILD`: success;
- Release `ALL_BUILD`: success.

CTest registry:

- 67 registered;
- Debug: **66/66 enabled PASS**, 0 failed, 1 disabled;
- Release: **66/66 enabled PASS**, 0 failed, 1 disabled;
- disabled entry: `rhi_vulkan_igpu`; disabled is not counted as pass.

`git diff --check` is clean apart from line-ending warnings.

## Deliberate boundary

H1.0G/H2 does **not** yet implement:

- atmosphere transmittance or scattering LUTs;
- physical sky background;
- visible procedural Sun disk;
- atmospheric coloring/dimming of direct sunlight;
- aerial perspective;
- sky-derived diffuse irradiance;
- filtered GGX specular IBL;
- Sun shadows;
- AO or indirect GI.

Those systems must consume this same Scene Sun rather than creating parallel light state.

The next scope-authoritative gate is **H3 / BH-040: atmosphere LUT sky + aerial perspective**, with noon/sunset/night behavior tied to this Sun.

No commit, push, repository visibility change or publication is implied by this milestone.
