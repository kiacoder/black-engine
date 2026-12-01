# Black Engine renderer foundations v1

Date: 2026-12-01. Local development checkpoint. Existing forward renderer retained. This is a bounded native Vulkan geometry-buffer infrastructure proof, not a production deferred renderer.

## Architecture audit

Existing FrameGraph compiles declaration-order RAW/WAR/WAW hazards and explicit predecessor edges, uses stable topological order, derives inclusive lifetimes and exact-compatible texture alias slots. Existing RHI already supports native D3D12/Vulkan texture heaps, placed textures, fence retirement and texture state transitions. Existing TransientTextureAllocator is a fixed-descriptor fence-aware ring; Renderer also owns persistent weather and temporal targets. GPU timestamp scopes already exist for frame, compute, indirect draw, weather, Sun/point shadows and live GI. Static GI and reflections run inside the material shader; the live GI timing scope does not isolate static GI. Before this batch the Vulkan graphics pipeline rejected more than one color attachment. Do not equate already-present capability fields with executable MRT support.

## Implementation and contracts

- RHI: optional SupportsTextureMrtV1 and BeginTextureMrtPassV1; unsupported backends reject. Vulkan supports exactly two opaque, single-mip, ordered color attachments with same-size D32 depth. Checks attachment handles, usage, dimensions, state, duplicate colors, overlapping heap identity (conservatively reject), shader output count, and pipeline/attachment format agreement. Separate attachment clears/stores and native dynamic rendering. MRT V1 permits indexed raster/range draws; indirect and instanced MRT are intentionally rejected. Existing single-target paths remain available. This slice accepts only the registered two-output diagnostic shader, not general shader reflection.
- GeometryBufferV1: three independent fence-aware planes (RGBA8 albedo, RGBA16F encoded normal/roughness, sampled D32 depth), up to three slots. Preflight budget from driver-reported allocation requirements; rejects dedicated-only images and unsupported completion wait. Rejects duplicate active leases and zero fences. Caller must supply the actual submission fence, and cancel only unsubmitted work. The native placed sampled-depth restriction was widened with the existing sampled-D32 format capability check. No buffer alias planner or cross-plane packing claimed.
- FrameGraph: compiled dependency introspection, per-pass contiguous barrier spans, optional per-pass CPU recording/GPU timestamp configuration. Runtime consumes the barrier span instead of scanning the entire list. Preserve declaration-order hazards, alias ordering, external-state contract, and original executor behavior. Vulkan same-state CopyDestination writes now record a dependency. Not a multi-queue or subresource graph.
- Instrumentation: existing renderer opt-in BLACK_ENGINE_GRAPH_TIMING=1 records scene raster, composite, temporal resolve, atmosphere LUTs, planetary transport and aerial cache scopes as applicable. Existing weather GPU interval remains outer scope; graph weather CPU time is separate. CPU measures recording including calls/barriers, not GPU duration. GPU durations may overlap/nest and must not be summed blindly. Manifest benchmark prints delayed GPU results with submission serial.
- Diagnostic geometry pass writes red albedo and constant encoded +Z normal/0.25 roughness, with D32 raster depth. A separate full-screen shader samples all three attachments via explicit layout and transitions, then computes albedo * normal.z * (1-depth). This is only a deterministic validation function, not BRDF lighting or scene-material extraction. Descriptor validation admits the exact three-image/no-UBO layout. Generated SPIR-V matches GLSL and is validated by spirv-val.

## Native results

At odd 257x145 resolution, 12 GPU frames through the three-slot pool passed. Total native backing memory 3,293,184 bytes. Geometry scope median sample (upper middle of 12) 5,344 ns; CPU recording upper median 5,300 ns, including timestamp and barriers; these are tiny synthetic fixture timings, not production throughput. Foreground 12,026 pixels and background 25,239. Full final readback checks of all 37,265 pixels found exact color, encoded normal, roughness, depth and diagnostic resolve agreement. Clear and depth values are independently checked in the fixture; whole-plane comparison used a CPU post-readback script. Both original temporal-resolve and FrameGraph tests passed. Final targeted Release CTest run: 5/5 suites passed (FrameGraph, D3D12 RHI, Vulkan RHI, temporal resolve, geometry buffer), 88.58 s total. Existing RHI suites include physical alias handoff and fence-ring verification; new MRT is Vulkan-only. Full repository suite and validation layers not run. No Vulkan validation-layer-clean claim; functional native synchronization/readback evidence only.

Native Station 04 v63 1080p old binary vs new graph-timing enabled binary: 0 changed RGB pixels (same camera, rendering options, four frames per capture). Both images retained; new capture and G-buffer gallery visually inspected. Existing lighting streak remains, as expected.

## Moving-camera benchmark

Same Station 04 v63, Vulkan, RTX 4060 Laptop GPU, 720p, 64 frame camera path with 8 warmup and 8 drain (48 measured per run), tight static GI and local reflections, filmic and spatial AA flags, no verification readback. Sequential three-run comparison, not randomized repeated A/B. Temperatures pre/post measured 54.59-64.92 C across capture and benchmark runs. No measured native 1080p FPS claim.

| Run | GPU median ms | GPU p95 ms | CPU frame median ms |
|---|---:|---:|---:|
| baseline | 25.672 | 28.049 | 25.601 |
| new_off | 25.445 | 26.163 | 25.441 |
| new_on | 25.754 | 27.532 | 25.820 |

Graph scope median: scene raster 25.622 ms (48 GPU samples); composite 0.0548 ms (48); atmosphere sky LUT 0.0338 ms (21 measured updates). CPU recording scene median 0.3078 ms and composite 0.57555 ms (48 samples each). Atmosphere transmittance and multiple scattering only initialized once; do not treat absent GPU scopes as zero cost. Most GPU time remains in scene raster with embedded static GI and reflections. No speedup claim: variation and profiling overhead are not isolated by a single sequential run. 144 total measured frame samples.

## Remaining work / roadmap

RHI-1 partial: Vulkan two-target proof; production G-buffer material variants, actual normal map/metalness/motion/object metadata, D3D12 MRT and broader backend validation pending.
RHI-2 partial: dependency introspection, barrier spans and a native diagnostic producer/consumer graph; full production lighting separation pending.
RHI-7 partial: driver-budgeted three-plane ring, sampled depth and stricter fence guards; graph-wide automatic allocation, native memory suballocation, mixed compatible alias plans and resize/in-flight stress pending.
RHI-9 partial: native attachment-to-sampled-to-copy proof and same-state copy write barrier; validation-layer audit, multi-queue/subresources and stress pending.
PERF-2 partial: opt-in real frame graph timing, scene and composite scopes measured; shadow/live GI scopes remain existing; static GI and reflection timing cannot be isolated until separate passes. More hardware/timing qualification pending.
No roadmap task checkbox promoted to completed. No commit/push in this coding batch; prior GitHub research checkpoint preserved.

## Reproduction and artifacts

Build targets: black_geometry_buffer_gpu_tests, frame_graph_tests, project_horizon_manifest_capture, black_horizon_temporal_resolve_gpu_tests. Run compile_geometry_buffer_shader.py --check and compile_geometry_resolve_shader.py --check. Run tools/benchmark_renderer_foundations.py in a new output directory after preserving prior evidence; script requires both local scene assets and previous binary. Native capture gallery: artifacts/renderer_foundations_v1/gbuffer_gallery.png. Regression PNGs and raw timing logs: artifacts/project-horizon/analysis/renderer_foundations_v1_regression. Source checkpoint: artifacts/renderer_foundations_v1_checkpoint (contains prior files and binary, not a clean repository snapshot).

Next slice: actual scene-material G-buffer output with explicit depth/normal/material metadata, compare forward versus reconstructed direct-light output, then low-resolution GI evaluation. Preserve old shader paths and qualify D3D12 separately.
