# Black-Horizon H3.6B-014 — Procedural lobed clouds and explicit weather time

**2026-11-24 | experimental native renderer | local/uncommitted**

Added independent cloud.density.lobed v1: same validated five ellipsoid parameters plus lobe blend [0,1]. Six compact normalized ellipsoidal kernels combined by smooth union 1-product(1-kernel), blended with original envelope. Finite support inside radii AABB, deterministic, no texture or external runtime. Zero blend reproduces original model. Shape is a fixed procedural lobe arrangement, not fractal noise or evolving cloud simulation. CPU adapter applies world-space origin, wind, time offset and bounds. CPU foundation tests cover exact repeatability, translated samples, support, different density, zero-blend identity, serialization and rejection. CPU sunlight oracle now supports lobed density using same CPU envelope with independently higher-resolution ray quadrature; old analytic constant-source ellipsoid oracle remains restricted to that model.

GPU HLSL/GLSL use matching procedural field for view and solar density evaluation, including constant/no-op lighting path; new lobe blend occupies final unused weather UBO vec4 (float 444). 1792-byte UBO contract unchanged. Source synchronized/validated SPIR-V 27828 bytes. Native GPU retains 64 view and 24 solar midpoint samples. One active cloud only, participating fog/cloud combination still rejected.

Renderer::SetWeatherTimeSecondsV1 accepts finite signed seconds with magnitude <=1e6, preserving previous time on failure. Default zero preserves previous fixtures. ResolveCloudOriginV1 uses caller time plus authored offset; no mutation of Scene revision or wall-clock dependency in renderer. Interactive opt-in BLACK_ENGINE_H36B_CLOUD_DEMO profile uses steady-clock elapsed time, requests animation updates at 33ms idle wait (not a guaranteed frame rate), cloud wind .8m/s. Independent run-black-horizon-animated-cloud.cmd accepts vulkan argument; old launchers unchanged. Main executable built after source update, interactive window not independently smoke-tested.

## GPU QA

Both new live CTests renderer_h36b_lobed_d3d12/vulkan at 480x320 passed. Three timestamps x nine probes x RGB compared to CPU 512x256 sunlight integration within two channel levels. Same center results on both:

| Time seconds | CPU T | GPU RGB |
|---|---:|---|
| 0 | .194074 | 143,146,152 |
| 1.5 | .319440 | 136,139,145 |
| 3 | .574739 | 121,125,132 |

17,858/153,600 pixels changed red channel by >4 between t=0 and t=1.5 on each API. Exact full-frame replay at t=0, including after rejected NaN time. Scene weather revision unchanged. 3 actual full-size capture pairs in build/Testing/LobedCloudCaptures (PPM and PNG), first two exact cross-API RGB, third max difference 1 green channel. D3D12 contact sheet visually inspected: irregular soft lobe silhouette translating across screen; still a small smooth cartoon-like cloud, no fine natural turbulent detail or production visual signoff.

Focused Release **18/18 PASS**, 66.11s; new lobed tests 0.96s D3D12, 0.74s Vulkan (not frame time). Main Release executable rebuilt. git diff --check exit 0, HEAD d85b696, 100 registered CTests. Full registry, Debug, ALL_BUILD and native monolithic RHI not rerun. Previous intermittent D3D12 teardown issue remains open.

## Next

H3.6B-015: jointly integrate fog and clouds with correct front-to-back segment extinction/source composition and independent overlap CPU oracle. Multiple cloud layers, fine procedural noise, evolving shapes, integrated sky illumination, scene/cloud shadow exchange, translucent coverage, high-resolution timings and temporal optimizations remain open. Preserve opt-in/default behavior. No commit/push/reset/clean.
