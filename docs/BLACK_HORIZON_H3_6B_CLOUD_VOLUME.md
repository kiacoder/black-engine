# Black-Horizon H3.6B-012 — First finite-support 3D cloud field

**2026-11-24 | experimental native renderer | local/uncommitted**

## Provider and CPU reference

Registered cloud.density.ellipsoid v1 with five parameters: local radii XYZ in meters (1..10000), normalized peak density (0..1), extinction coefficient per meter (0..1). The local field is peak * max(0, 1 - dot(p/radii,p/radii))^2. It is three-dimensional, continuous with zero density and zero slope at the ellipsoid boundary, deterministic and texture-free. It is a controlled density field, not a realistic cloud formation model.

Registered independent cloud.lighting.constant v1 (linear RGB source radiance, each 0..32), preserving no-op density and lighting. ResolveCloudOriginV1 computes origin + wind*(time + authored offset) using double intermediate arithmetic with finite range checks. SampleCloudLayerV1 validates the provider/version/parameters, resolves that origin, transforms world coordinates to local coordinates, applies moving local bounds and enabled state, and validates returned density. Invalid input leaves output unchanged. Provider direct coordinates are relative to the local field origin when used through the adapter. Existing schema and exact float serialization unchanged.

EvaluateCloudHdrReferenceV1 is an isolated cloud oracle, separate from the existing fog reference. It solves the ellipsoid intersection in normalized ray space, clips to optional authored bounds and visible opaque/background ray distance, then integrates the squared polynomial envelope analytically in double precision (quartic mean over the clipped segment). Applies Beer-Lambert extinction and independent constant/no-op source once in linear HDR. Rejects unsupported cloud models/lighting, nonphysical blend and already-weathered input. Foundation tests cover center and vertical variation, finite support, advected origin, bounds, exact serialization, invalid parameters and known analytic central chord.

## Native GPU integration

Uses the existing opt-in HDR weather pass, not the old sky overlay. One active ellipsoid cloud supported, with constant/no-op lighting and no participating fog. Renderer rejects unsupported providers and simultaneous active fog/cloud layers rather than silently composing the wrong media. Explicit no-op/disabled fog layers may coexist. When an active cloud is present, the legacy empty fog list does not activate fallback fog. Fixed render time 0 for this deterministic slice; authored timeOffsetSeconds translates cloud and bounds by wind. CPU adapter accepts explicit time; continuous live time API not yet exposed.

Uses unused tail of existing 1792-byte weather UBO (float offsets 416..435: center/active, inverse radii/peak, clipped min/extinction, max, source). Camera-relative center bounded to +/-100000 m; finite sky horizon 100000 m; intersection with actual opaque depth and optional authored bounds. Matching HLSL and GLSL clip against the cloud AABB, then integrate 64 midpoint samples of the local normalized ellipsoid envelope and composite once in HDR. The CPU analytic reference uses a different method than the GPU midpoint march. Shader regenerated/validated, SPIR-V 17744 bytes; source sync PASS.

## Actual GPU verification

Main Release executable, foundation/composition and live renderer test targets rebuilt. Focused Release CTest **14/14 PASS**, 19.29s total. New cloud tests D3D12 0.62s and Vulkan 0.79s (test durations, not frame times). Eight cases x nine screen positions x three RGB channels compared to analytic CPU reference within tolerance 2 on each API. Identical center GPU pixels:

| State | CPU T | GPU RGB |
|---|---:|---|
| Disabled cloud | 1 | 23,31,46 |
| Ellipsoid cloud | .341276 | 157,167,175 |
| Wind translated | 1 | 23,31,46 |
| Clipped by authored bound | .584202 | 131,141,151 |
| Camera inside cloud | .584150 | 131,141,151 |
| Independent no-op lighting (absorption only) | .341276 | 8,12,18 |
| Zero extinction | 1 | 23,31,46 |
| Elevated camera misses center | 1 | 23,31,46 |

Actual opaque triangle occludes cloud: foreground center R=204/204 with cloud off/on; adjacent sky R=23/104. Three 640x480 full GPU captures per backend in build/Testing/CloudCaptures (case 1/2/4, PPM and PNG). All three D3D12/Vulkan pairs exact RGB pixel equality. Inspected D3D12 case 1 preview: smooth bright ellipsoid with soft edge, no cloud detail or sunlight shading; no production visual approval. Git diff --check exit 0, HEAD d85b696, 96 CTests registered. No full registry, monolithic native RHI, Debug, full ALL_BUILD, performance or interactive launcher smoke-test claim.

## Next

H3.6B-013: independent cloud sunlight/scattering provider with depth-dependent self-transmittance and an independent CPU oracle; world-time control, physically bounded shape noise and visual showcase thereafter. Joint overlapping fog/cloud extinction and ordered source integration, multiple cloud layers, translucent coverage, natural cloud forms, shadows, temporal sampling, performance and native teardown reliability remain open. Existing H3.6A sky prototype/default path preserved. No terrain workaround, commit, push, reset or clean.


## December 29, 2026 — direct D3D12 simple weather transport

The hosted WARP cloud-edit gate previously timed out on the first disabled-cloud
frame, despite a 20-second asynchronous warm-up. The universal HLSL pixel shader
contains local procedural, solar, joint-fog and planetary transport. Disabled
weather and isolated smooth constant/no-op-light clouds now select a smaller
production shader from the validated weather uniform state (independent of
software-adapter or test flags). It preserves the same HDR format, alpha,
camera-relative bounds, ray/depth clipping, 64 midpoint integration and
Beer–Lambert composite. Nonzero fog, cached/noisy density, sunlight and planetary
transport retain their original paths; Vulkan retains its existing universal
shader. The D3D12 fence deadline is unchanged.

Compiled simple shader: 4,972 DXBC bytes versus 416,956 bytes for the universal
shader (98.81% less bytecode for this subset, not a frame-time estimate). The
offline bytecode archive is synchronized for all 127 source identities. The
cloud-edit gate keeps the original nine analytic rays and all edit/rollback
cases, starts with synchronous readback on the first frame, and adds a real
opaque-depth occlusion check. The four focused CPU weather suites passed.
Local native Release build: verified WARP adapter, twelve edit states and 324
analytic RGB comparisons passed; opaque foreground red 204/204, adjacent sky
23/108. All five WARP CTests passed (cloud edit 2.11 s; suite 17.12 s).
The local executable compiled the new shader from source; the refreshed
offline archive passed its separate integrity/source check. Hosted CI must
still confirm the exact publication; no physical GPU or full-frame FPS claim.
