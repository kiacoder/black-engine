# Black-Horizon H3.6B-010 — Multiple and bounded fog volumes

**2026-11-24 | experimental live renderer | local/uncommitted**

## Implementation

The existing opt-in BLACK_ENGINE_H36B_FOG path now packs up to 32 enabled static exponential-height fog layers from Scene WeatherV1, including axis-aligned local bounds. No-op and disabled entries contribute no extinction; an entirely empty authored fog list retains the old demo fallback for backward compatibility. Unsupported blend/provider/version fails rather than silently discarding a layer. Cloud providers other than physical no-op remain unsupported.

The existing 128-byte weather header is followed by 32 three-vec4 entries (optical parameters, camera-relative minimum and height datum, camera-relative maximum and bounded flag), padded to 1792 bytes and uploaded through the existing three-slot fence-safe UBO ring. Camera-relative bounds are computed on CPU using double intermediate subtraction. For each fragment, intersect bounded layers with the world ray using slab clipping, with explicit parallel-axis handling. Clip the segment to authored start/max distances and actual opaque scene depth or finite sky horizon (maximum authored layer distance). Compute the analytic height optical integral per intersected layer, accumulate optical depth, then composite once using the existing shared constant-along-ray source. This matches the CPU reference's shared-source order-independent transmittance multiplication. No per-layer lighting/albedo, animated wind, rotated volumes, translucent integration, volumetric shadows or clouds. No new visual acceptance or performance claim.

The first runtime test exposed a real RHI limitation: both native descriptor paths hardcoded 256-byte UBO ranges. D3D12 CBV and Vulkan buffer descriptor now bind the actual entire HostVisible uniform allocation, requiring 256-aligned size 256..16384 bytes; check at binding and draw. The 16 KiB cap is portable to Vulkan's guaranteed minimum uniform range. Existing 256-byte bindings remain valid. The second runtime test exposed eager HLSL evaluation of logical operators with mutating inout slab clips: unbounded layers could inadvertently clip against zero bounds. Explicit nested branches now match GLSL. Both issues fixed without weakening the pixel oracle.

HLSL/GLSL source and generated SPIR-V synchronized (13600 bytes); prior native single-layer GPU fixture allocation enlarged to 1792 bytes, preserving its single-layer mode. Main executable and both native RHI test targets rebuilt.

## Actual GPU verification

Two new live CTests (renderer_h36b_volumes_d3d12/vulkan) compare 10 cases x 9 screen positions x 3 RGB channels to EvaluateWeatherHdrReferenceV1 CPU optical composition (tolerance 2), plus exact full-frame equality for reversed overlap order and actual opaque triangle occlusion. The same center pixels were measured on both APIs:

| Case | CPU transmittance | GPU RGB |
|---|---|---|
| Explicit no-op | 1 | 23,31,46 |
| Box A | .704688 | 47,64,87 |
| Box B | .778800 | 41,57,79 |
| A+B | .548811 | 57,78,103 |
| B+A | .548811 | 57,78,103 |
| Missed box | 1 | 23,31,46 |
| A+B+global | .433440 | 64,86,113 |
| Camera inside | .729788 | 45,62,84 |
| 32 layers | .389068 | 67,90,117 |
| Disabled layer | 1 | 23,31,46 |

Opaque triangle test: placing fog behind foreground triangle leaves center red unchanged at 204, while adjacent sky red increases 23 -> 46. Both API tests pass. Final focused Release CTest **10/10 PASS** (40.73 seconds), including foundation/composition/graph, shader sync, prior height fog and scene-lit fog. New volume tests 2.05s D3D12 / 1.70s Vulkan (test duration, not frame time). Git diff --check exit 0. Registry 92, not full sweep. Full native RHI runtime verification separately recorded below.

## Next

Actual multi-volume showcase/captures and translucent material coverage policy, GPU timing for layer count scaling, then a genuine world-space 3D cloud density provider. Shared fog illumination and static AABB scope remain experimental. Earlier intermittent D3D12 teardown issue is not considered fixed.

No commit/push/reset/clean.

**H3.6B-010 final native QA:** Both full native Release RHI CTests passed after descriptor-range and HLSL fixes (D3D12 44.72s, Vulkan 39.07s, 2/2 PASS). Combined with focused 10/10 PASS and main Release build, the changed native paths are regression-tested. Full 92-test registry and Debug were not rerun; prior intermittent D3D12 teardown remains open. No frame-time claim.
