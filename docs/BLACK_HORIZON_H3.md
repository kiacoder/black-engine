# Horizon One H3.1–H3.4 / BH-040 — Atmosphere LUT + Sky Background Foundation

> **2026-11-23 documentation navigation note:** This is **dated milestone / test-probe evidence**, not the latest whole-engine status. Use [CURRENT_STATUS](CURRENT_STATUS.md) for versions and qualified 81-test registry, [NEXT](NEXT.md) for active research, and the [modular-weather ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) for approved **design only**. Earlier pass counts are valid for their dated checkpoint, not automatically for the current worktree.


**Date:** 2026-11-22
**State:** H3.1–H3.4 accepted on CPU + native D3D12/Vulkan.
**Previous:** [H1.0G / H2 Scene Sun](BLACK_HORIZON_H1_0G.md).
**Next:** Renderer/FrameGraph atmosphere integration, then direct-Sun atmosphere coupling + aerial perspective.

## Goal

Begin BH-040 with reusable physical-atmosphere infrastructure rather than a visual sky gradient.

This milestone now establishes:

1. validated planet/atmosphere physical inputs;
2. density profiles and robust ray/sphere boundaries;
3. an independent CPU transmittance oracle;
4. a native RGBA16F transmittance LUT with CPU/GPU agreement;
5. an accepted Hillaire-style approximate multiple-scattering transfer LUT that consumes the transmittance LUT.

It does **not** yet claim sky-view/background radiance, a visible Sun disk, aerial perspective, atmospheric sunlight tinting on scene objects, or IBL.

## H3.1 — backend-neutral atmosphere model

New module:

- `engine/black_horizon_atmosphere.h`
- `engine/black_horizon_atmosphere.cpp`

`AtmosphereSettingsV1` uses SI units and Earth-like defaults:

- planet radius: 6,360,000 m;
- atmosphere top radius: 6,460,000 m;
- Rayleigh scattering RGB and 8 km scale height;
- Mie scattering/extinction and 1.2 km scale height;
- Mie anisotropy `g = 0.8`;
- elevated ozone absorption layer;
- bounded linear ground albedo.

Validation fails closed for invalid/non-finite geometry or coefficients. In particular:

- atmosphere top must exceed planet radius;
- scattering/extinction coefficients are finite and nonnegative;
- Mie extinction cannot be lower than Mie scattering;
- scale heights must be positive;
- `g` must remain away from ±1 singularities;
- ground albedo must stay in [0,1].

### Density profiles

`AtmosphereDensityAtAltitudeV1` provides normalized:

- exponential Rayleigh density;
- exponential Mie density;
- bounded triangular ozone density around the authored layer center.

Density is zero above atmosphere top. Negative authored altitude is rejected transactionally.

### Ray boundaries and planet occlusion

`DistanceToAtmosphereBoundaryV1` and the internal ray/sphere solver support:

- ground cameras;
- cameras inside atmosphere;
- cameras above atmosphere;
- upward, horizon and downward rays;
- finite/nonzero direction validation.

`EvaluateAtmosphereTransmittanceToSpaceV1` integrates extinction with explicit sample count. Rays entering the solid planet return zero transmittance.

### CPU reference evidence

Earth-like defaults produce:

- sea-level zenith: **(0.940386, 0.867648, 0.762348)**;
- sea-level horizon: **(0.106425, 0.00957919, 0.0000520654)**;
- 30 km zenith: **(0.996748, 0.991219, 0.993512)**.

Qualitative invariants are tested:

- horizon attenuates more than zenith;
- high altitude attenuates less than sea level;
- blue direct transmittance is reduced more strongly by Rayleigh scattering;
- downward planet-intersecting rays are fully blocked;
- a space ray looking away from atmosphere is unit transmittance;
- invalid inputs leave outputs unchanged.

## H3.2 — GPU atmosphere ABI

`GpuAtmosphereV1` is an aligned **128-byte** physics payload containing:

- bottom/top radii and scale heights;
- Rayleigh scattering;
- Mie scattering + phase g;
- Mie extinction;
- ozone absorption;
- ozone layer parameters;
- ground albedo.

Backends continue to allocate 256-byte-aligned uniform buffers; the packed atmosphere data occupies the first 128 bytes.

## Transmittance LUT parameterization

The accepted LUT is **256 × 64 RGBA16F**.

`AtmosphereTransmittanceLutUvToRayV1` maps normalized LUT coordinates to a planet-centered ray using a Hillaire-style `(rho,d)` domain:

- vertical coordinate maps radial altitude through `rho`;
- horizontal coordinate maps distance to the atmosphere boundary;
- the ray cosine is reconstructed from planet/top radii and boundary distance.

The mapping has an independent CPU test and is transactional on invalid UV.

## Bounded RHI extension

H3.2 adds `IsGraphicsUniformOnlyLayoutV1`:

- versioned graphics layout;
- exactly one fragment `UniformBuffer`;
- no sampled resource requirement.

D3D12/Vulkan multi-resource descriptor code now correctly permits zero sampled images when the declared layout is uniform-only. Vulkan descriptor-pool sizing also omits zero-count descriptor types rather than emitting invalid zero-sized pool entries.

This is a bounded LUT-generation capability, not a generic bindless expansion.

## Native GPU transmittance pass

Shader sources:

- `engine/shaders/black_horizon_atmosphere_transmittance_sources.h`
- `engine/shaders/black_horizon_atmosphere_transmittance.frag`
- generated Vulkan SPIR-V header.

The pass:

- renders a full-screen triangle;
- consumes only the atmosphere UBO at logical binding 10;
- uses 64 midpoint integration samples per texel;
- writes linear RGB transmittance to RGBA16F;
- applies no exposure/tone/display transform.

The test copies the raw half-float LUT to a readback buffer and compares selected texels against the independent CPU integrator using the same LUT UV→ray mapping.

## Native cross-API evidence

Five representative LUT probes are checked. D3D12 and Vulkan both remain within:

**maximum absolute error = 0.000477672**

against the CPU reference.

Example probe pairs (GPU / CPU):

- (0,0): R **0.939453 / 0.939656**, G **0.865234 / 0.865687**, B **0.758789 / 0.758833**;
- (160,12): approximately **0.542 / 0.542**, **0.226 / 0.227**, **0.0576 / 0.0576**;
- (250,56): approximately **0.0956 / 0.0956**, **0.003828 / 0.003828**, **7.39e-6 / 7.45e-6**.

One Vulkan-vs-D3D12 blue sample differs by one half-float quantization step; both match the CPU oracle well within the accepted error threshold.

The existing D3D12 and Vulkan RHI suites remain green, including all prior Horizon B/C/D/E/F/G material oracles and legacy resource tests.

## H3.3 — approximate multiple-scattering LUT

H3.3 follows the Hillaire-style higher-order approximation: scattering order two and above use an isotropic phase approximation, a small altitude/Sun-zenith LUT, and the geometric-series transfer `Psi_ms = L2 / (1 - f_ms)`.

Accepted domain:

- **32 × 32 RGBA16F**;
- U = `0.5 + 0.5 * cos(SunZenith)`;
- V = normalized altitude;
- 64 deterministic Fibonacci-sphere directions;
- 20 midpoint samples per ray;
- solid-planet visibility and Lambertian ground contribution.

The CPU implementation independently integrates local Rayleigh+Mie scattering/extinction, Sun transmittance, view transmittance, second-order source `L2` and transfer `f_ms`.

Representative CPU values:

- low-altitude noon-ish: **(0.0229069, 0.0295838, 0.0444007)**;
- below-horizon Sun: **(0,0,0)**;
- high-altitude noon-ish: **(0.0159172, 0.017339, 0.0252357)**.

### Earth-scale float precision correction

H3.3 exposed a real numerical issue in the older sphere-boundary tolerance. Planet-centered positions are `float`; near the 6.36e6 m Earth radius, one float ULP is roughly half a meter. A 1 cm boundary epsilon therefore had no meaningful representation and could classify a numerically projected ground point as inside the planet.

The geometric boundary tolerance is now **2 m**: above one float ULP but negligible relative to atmosphere scales. The accepted H3.1 transmittance values remain unchanged.

### RHI and GPU dependency chain

H3.3 adds `IsGraphicsTextureUniformLayoutV1`, a deliberately bounded graphics layout containing:

- one fragment `SampledTexture2D`;
- one fragment `UniformBuffer`.

The GPU pass consumes:

- binding 10: the existing `GpuAtmosphereV1`;
- binding 11: the **actual H3.2 transmittance LUT**, sampled with Clamp addressing.

It does not recompute a separate Sun-transmittance model. The native resource chain is therefore explicit: **H3.2 transmittance -> ShaderRead -> H3.3 multiple scattering**.

Shader sources:

- `engine/shaders/black_horizon_atmosphere_multiscatter_sources.h`;
- `engine/shaders/black_horizon_atmosphere_multiscatter.frag`;
- generated Vulkan SPIR-V header.

### Native CPU/GPU parity

Five raw half-float H3.3 texels are compared to the independent CPU `Psi_ms` oracle. D3D12 and Vulkan produce the same reported probe values.

Examples (GPU / CPU):

- (31,0): **0.0231171/0.0231308**, **0.0296478/0.0296671**, **0.0438232/0.0438506**;
- (24,3): **0.0146255/0.0146385**, **0.0201263/0.0201462**, **0.0341187/0.0341612**;
- (7,3), below-horizon case: **0/0, 0/0, 0/0**;
- (31,22): **0.0159912/0.0160057**, **0.0174103/0.0174277**, **0.0252991/0.0253156**.

**Maximum absolute CPU/GPU error: 4.25056e-05.**

### D3D timing observation

Two early uninstrumented D3D12 direct runs exited with `0xC0000005` after the timestamp stage even though every atmosphere assertion had passed. Temporary call-boundary logging made the suite complete; the logging was removed rather than retained as a timing workaround.

After removal, the same uninstrumented D3D12 suite passed **5/5 consecutive stress runs**, then passed the complete Debug and Release CTest registries including the D3D12 iGPU entry. No delay, sleep or test disable was added.

## H3.4 — sky-view radiance, HDR background and physical Sun disk

H3.4 consumes the accepted H3.2 transmittance and H3.3 multiple-scattering textures rather than introducing a disconnected sky model.

### H3.4A — sky-view transfer LUT

Accepted sky-view domain:

- **192 × 108 RGBA16F**;
- Hillaire-style sub-UV remap;
- horizon-aware nonlinear vertical packing;
- squared Sun-plane horizontal packing;
- **30** quadratic view-ray segments;
- canonical Sun azimuth in the LUT, with authored Sun zenith retained.

The CPU oracle integrates:

- Rayleigh single scattering;
- Cornette-Shanks Mie single scattering;
- H3.3 isotropic higher-order `Psi_ms`;
- accepted H3.2 transmittance;
- solid-planet termination.

The native pass consumes:

- binding 9: authoritative Scene Sun;
- binding 10: atmosphere/view parameters;
- binding 11: H3.2 transmittance LUT;
- binding 12: H3.3 multiple-scattering LUT.

Five raw half-float sky-view texels are compared against a CPU LUT-equivalent oracle. The native implementation error is:

- D3D12 max absolute error: **0.000120185**;
- Vulkan max absolute error: **0.0000951141**.

The finite **32×32** H3.3 multiple-scattering discretization contributes up to **0.00564058** relative to the continuous CPU sky integral. That approximation error is measured and reported separately rather than misclassified as a backend mismatch.

Representative CPU sky-transfer values at a 100 m camera altitude:

- daytime zenith: **(0.00408812, 0.00890027, 0.0213492)**;
- below-horizon dusk zenith: **(0.0000321652, 0.0000204126, 0.0000518285)**;
- toward-Sun horizon: **(0.118321, 0.111899, 0.0943109)**;
- anti-Sun horizon: **(0.0708962, 0.0827167, 0.0815878)**.

The daytime zenith is blue-dominant and the forward Mie aureole makes the toward-Sun horizon brighter than the anti-Sun horizon.

### H3.4B — real HDR sky background + physical Sun disk

The visible background is a separate composite from the sky-view transfer LUT. It consumes:

- authoritative Scene Sun at binding 9;
- atmosphere/view UBO at binding 10;
- accepted H3.2 transmittance texture at binding 11;
- accepted H3.4A sky-view texture at binding 13.

The sky-view LUT intentionally excludes the solar disk. The disk is added in the background pass using the same Scene Sun:

- authored angular diameter;
- authored directional-light illuminance;
- Scene Sun RGB color;
- solid-angle conversion to luminance;
- atmosphere transmittance along the camera→Sun ray;
- solid-planet occlusion.

A real shader bug was found and fixed during this proof. `raySphere()` represents a miss as `(1e30,-1e30)`; the background sky-UV code had tested only the positive near distance and therefore classified every planet-miss ray as a ground hit. HLSL/GLSL now require an ordered valid interval (`near <= far`) before entering the below-horizon branch. Vulkan background SPIR-V was regenerated after the fix.

Native HDR background proof:

- D3D12 zenith: **(0.0147171, 0.0311127, 0.0708618)** vs CPU **(0.0147405, 0.0311358, 0.0709722)**;
- D3D12 anti-Sun horizon: approximately **(0.257324, 0.294434, 0.286377)** vs CPU **(0.257593, 0.294578, 0.286779)**;
- Vulkan anti-Sun horizon: approximately **(0.257080, 0.294189, 0.286377)** against the same CPU oracle;
- physical Sun-disk half-float result: approximately **(46496, 38496, 28320–28336)** vs CPU **(46524.8, 38521.7, 28349)**.

Maximum relative error:

- D3D12 dGPU: **0.00158951**;
- Vulkan: **0.00199008**.

Intel UHD also passes the same H3.4 chain; the blue Sun-disk channel quantizes to 28336 on that adapter, still within the accepted half-float error.

### H3.4 acceptance and D3D12-iGPU teardown observation

The first complete Debug CTest after H3.4B hit the already-known intermittent Windows D3D12-iGPU child-process access violation after all H3.2/H3.3/H3.4A/H3.4B numerical assertions and GPU timestamps had passed.

This was isolated rather than treated as an atmosphere failure:

- direct Intel UHD execution completed the entire backend suite and exited 0;
- isolated `rhi_d3d12_igpu` CTest passed;
- the subsequent complete Debug CTest passed **67/67 enabled**.

No sleep, retry loop or test disable was added to atmosphere code.

## Whole-tree acceptance

CTest registry after adding the atmosphere test:

- **68 registered**;
- **67 enabled**;
- 1 deliberately disabled: `rhi_vulkan_igpu`.

Accepted exact state:

- Debug serial `ALL_BUILD`: success;
- Debug CTest: **67/67 enabled PASS**;
- Release serial `ALL_BUILD`: success;
- Release CTest: **67/67 enabled PASS**.

During the first full Debug CTest run, the already-known intermittent D3D12-iGPU child-process teardown issue appeared after the test had passed the atmosphere and timestamp stages. Direct Intel-iGPU execution passed the entire suite, the isolated CTest retry passed, and the subsequent complete Debug CTest rerun passed 67/67. No atmosphere correctness assertion failed.

## Deliberate boundary

H3.1–H3.4 do **not** yet implement:

- Renderer/FrameGraph ownership and scheduling of the atmosphere LUT chain;
- atmospheric transmittance applied to Scene Sun direct lighting on scene surfaces;
- aerial-perspective 3D LUT/froxel volume and scene-color integration;
- sky irradiance / filtered IBL;
- production exposure/color-management coupling to the physical sky;
- Sun shadows or volumetric cloud/fog systems.

The next slice is **Renderer/FrameGraph atmosphere integration**: cache and invalidate transmittance/multiple-scattering/sky-view resources from the authoritative Scene Sun + atmosphere state, schedule the accepted LUT/background passes in the real HDR graph, and render the physical sky behind scene geometry. Direct-Sun atmospheric coupling and aerial perspective follow.

No commit or push was performed.
