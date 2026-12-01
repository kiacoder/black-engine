# Black-Horizon H3.6B-013 — Single-scatter sunlight and cloud self-transmittance

**2026-11-24 | experimental native renderer | local/uncommitted**

## Implementation

New independent cloud.lighting.sun.single v1 provider with two validated parameters: scattering albedo [0,1], Henyey-Greenstein anisotropy [-0.8,0.8]. CloudLightingQueryV1 appends unit camera-to-sample ray and solar transmittance. Existing constant/no-op providers preserved. Evaluates albedo * (authored ambient radiance + direct irradiance * solar transmission * normalized HG phase). Provider validates directions, optical transmission, nonnegative finite output; density/extinction remain independently authored. Renderer uses Scene sun, spectral atmospheric attenuation at advected cloud center altitude (not camera altitude), and authored ambient. Direct irradiance/4pi, HG parameter, direction, albedo and mode occupy previously unused tail of the existing 1792-byte aligned weather UBO. HDR16F range checked. No new RHI contract.

Native HLSL/GLSL weather pass still clips the view ray against cloud bounds and opaque scene depth. For sunlight mode, 64 midpoint view segments and up to 24 midpoint samples along each sample's ray toward the Sun integrate self-extinction through the same clipped ellipsoid. Front-to-back Beer-Lambert segment weighting accumulates varying in-scattering in linear HDR. Constant/no-op path remains separate and unchanged. No scene geometry casting shadows onto cloud, cloud shadows on terrain/objects, multiple scattering, integrated sky irradiance or inter-cloud shadowing. One cloud only, no participating mixed fog/cloud, fixed render time zero with authored offset. No production performance claim.

EvaluateSunCloudHdrReferenceV1 provides independent double-precision numerical integration with 512 view samples and 256 solar samples. It uses the registered CPU lighting provider and caller-supplied Scene lighting (already atmosphere-attenuated if desired). Previous exact analytic constant-source reference retained. CPU and GPU density integration are separately implemented. First build passed SPIR-V validation but D3D12 runtime compilation failed because 'point' is a reserved HLSL token. Renamed to samplePos in both shaders, regenerated validated SPIR-V (24728 bytes), rebuilt and reran the entire focused batch successfully. No tolerance weakened.

## Actual GPU evidence

Two new CTests renderer_h36b_suncloud_d3d12/vulkan. Actual 320x240 GPU frames, four per state, ten states x nine pixel positions x RGB compared to CPU reference (2 channel levels normally, 5 with atmosphere LUT approximation). Both passed. The g=0 front/back test isolates self-extinction independent of angular phase. Same view extinction T=.0681097 in the first six cases. Actual center pixels:

| Case | D3D12 RGB | Vulkan RGB |
|---|---|---|
| Front illumination, g=0 | 124,114,105 | 124,114,105 |
| Back illumination, g=0 | 73,70,69 | 73,70,69 |
| Overhead illumination, g=0 | 139,128,117 | 139,128,117 |
| Back illumination, g=.65 | 207,198,186 | 207,198,186 |
| Sun disabled | 21,29,39 | 21,29,39 |
| Zero albedo | 2,2,4 | 2,2,4 |
| Clipped volume | 105,97,91 | 105,97,91 |
| Inside cloud | 105,97,91 | 105,97,91 |
| Atmospheric daylight | 113,98,83 | 114,98,83 |
| Planet-occluded sunlight at night | 20,27,37 | 20,27,37 |

Six capture pairs (cases 0,1,2,3,8,9) saved under build/Testing/SunCloudCaptures as PPM and converted to PNG. Five pairs exact RGB equality, daytime pair max absolute channel difference 2. Actual D3D12 four-case contact preview inspected: front illumination brighter than back, back has visible dark core, overhead shows vertical gradient, forward scatter brightens backlit cloud. Still a smooth ellipsoid, not natural cumulus. No production visual approval.

Final focused Release CTest **16/16 PASS**, 61.51s total; new D3D12 20.95s, Vulkan 21.08s including high-resolution CPU oracle (not GPU frame time). Main Release executable rebuilt. Git diff --check exit 0, HEAD d85b696, 98 registered CTests. Full registry, monolithic RHI, Debug and full ALL_BUILD not rerun. Earlier native teardown problem remains open.

## Next

H3.6B-014: explicit runtime weather time and deterministic procedural 3D cloud detail with soft finite support, CPU/GPU density parity and repeatable animation captures. Then joint fog/cloud integration, multiple clouds and independent shadow/lighting upgrades. Current nested sample count requires GPU timing/quality budget and optimization before production acceptance. No commit/push/reset/clean.
