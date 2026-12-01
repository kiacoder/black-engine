# Black-Horizon visual quality pass 002 — Sky-lit exponential height fog

**2026-11-24 | experimental opt-in | local/uncommitted**

## Research basis

Epic's official Sky Atmosphere documentation explicitly recommends Exponential Height Fog as one option for filling the dark lower hemisphere of a virtual planet, alongside terrain or raising the ground surface. It documents Sky Atmosphere's contribution to height-fog lighting and authoring controls. Exponential Height Fog is denser at lower elevations, decreases smoothly with altitude and supports directional/non-directional inscattering and color controls.

- https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-atmosphere-component-in-unreal-engine (FAQ and Sky Atmosphere's Height Fog)
- https://dev.epicgames.com/documentation/en-us/unreal-engine/exponential-height-fog-in-unreal-engine
- https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-atmosphere-component-properties-in-unreal-engine

Original implementation based on publicly documented behavior and Black Engine's own optical math, not Unreal shader code or a claim of exact Unreal parity. Retains VQ001 physically motivated planet boundary. No terrain or screen-space color gradient added.

## Implementation

Opt-in BLACK_ENGINE_H36B_SKY_FOG=1 uses the actual CPU atmosphere LUT-approximate sky radiance for a horizontal ray perpendicular to the Scene Sun's azimuth, at a fixed 100m altitude (or half atmosphere thickness if smaller). Cache keyed by Scene atmosphere and Sun settings; no wall-clock or per-frame LUT recomputation for camera movement. This is a representative isotropic source approximation, NOT full sky irradiance integration or UE's implementation. No extra directional fog term in this mode. Requires enabled atmosphere.

One unbounded exponential height fog layer may now coexist with one supported cloud in this mode. Other mixed configurations remain rejected. The native weather shader clips against actual opaque depth, splits the ray into foreground fog, cloud interval and background fog; inside the cloud interval each of 64 segments uses analytic fog optical depth plus midpoint cloud optical depth. Source weighted by the relative optical depths of the two media; Beer-Lambert front-to-back accumulation. Cloud sunlight mode keeps 24-sample self-transmittance from its cloud density field. No mutual fog/cloud solar shadowing, multiple cloud support, translucent policy or general heterogeneous light transport. Cloud-only, fog-only and default weather-disabled branches preserved. Background distance remains explicitly finite (100km cloud path, fog max range individually clipped).

New run-black-horizon-sky-fog.cmd wraps the animated cloud launcher; the authored profile adds global exponential fog density .012/m, height falloff .10/m, datum 0m, start 0m, max distance 4000m. Source follows Scene Sun/atmosphere; low horizon fills with haze while nearby meshes use depth-limited optical paths. Existing launcher defaults unchanged.

## Verification

- Main Release executable and live fixture rebuilt; shader GLSL/SPIR-V synchronized and validated (38176 bytes).
- Two new live CTests and shader sync **3/3 PASS** (70.98s total). D3D12 35.69s, Vulkan 35.09s including CPU oracle and capture work; not GPU frame times.
- Four states (neither medium/fog/cloud/both) x three screen positions compared to independently implemented 0.05m CPU quadrature (80000 potential segments over 4000m) and CPU sky reference. Distinct fog/cloud source colors. Maximum permitted channel difference 5; observed sampled difference <=2. Both native APIs passed.
- Example lower pixel at y=360: baseline (98,90,78), fog only (163,175,182), both (165,176,183). Center both (174,183,190).
- Real 640x480 showcase before/after captures on both APIs in build/Testing/SkyFogCaptures, PNGs and sky_fog_comparison.png. Actual lower showcase pixel (20,440) changes from (100,92,80) to (164,176,183). Both showcase frame pairs max cross-API difference 1. Fog-only and combined fixture max 1; baseline and cloud-only fixture max channel 22 at some pixels (not within sampled oracle probes); inspect near-horizon precision in future. Do not claim universal pixel identity.
- Actual before/after inspected: hard dark horizon disappears into gray-blue haze, foreground remains visible; current default fog is fairly strong and cloud still blurry. No production visual acceptance yet. Cloud morphology/lighting unchanged; cloud fine-detail priority remains.
- git diff --check exit 0, HEAD d85b696, 102 registered CTests. No full registry/Debug/native monolithic RHI/ALL_BUILD retest claim.

Next: user review of sky-fog showcase, tune source/density if needed, then multiscale cloud density erosion/noise and illumination visual quality. General joint weather remains incomplete. No commit/push/reset/clean.

**VQ002 regression closeout:** Additional Release suite 12/12 PASS (13.12s): atmosphere, weather foundation/composition/graph, live fog D3D12/Vulkan, local volumes D3D12/Vulkan, constant cloud D3D12/Vulkan, animated lobed cloud D3D12/Vulkan. Combined with new sky-fog + shader sync 3/3, 15 distinct focused tests passed this session. Full 102 registry not rerun.
