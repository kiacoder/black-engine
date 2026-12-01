# Black Engine renderer foundations v2: real scene material G-buffer

Date: 2026-12-01. Local experimental Vulkan branch, standalone native capture executable. This does not replace the production Renderer::Render path.

## Implemented

- Real Station 04 v63 manifest/GLB import via existing strict importer. 151 instances, 104 unique asset keys (path + normal scale), 117 submitted opaque draws, 38 normal-mapped draws, 34 transparent draws excluded, 2,635,722 triangles. All opaque source geometry (no Black Mesh LOD selection); no texture/mesh invention.
- Native two-target material pass: RGBA8_UNORM RGB linear albedo / A metallic; RGBA16F signed world-space normal XYZ / A roughness in [0.045,1]; D32 native perspective depth. Base color sampled from sRGB image and multiplied by linear baseColorFactor; packed MR data sampled linearly with glTF G/B factors. Optional authored normal maps transformed using existing inverse-transpose/tangent-frame ABI, with scale, handedness and double-sided handling. Alpha-mask discard supported in shader, but actual Station 04 opaque set does not exercise masked geometry. Transparent/BLEND omitted, no transparent compositing yet.
- Separate diagnostic resolve shader reads all three G-buffer planes; uses depth to identify background. Fixed directional diffuse and bounded specular, deliberately not physical GGX, no scene light list, shadows, GI, reflection, emissive lighting or position reconstruction. Matching simple forward shader evaluates unquantized material directly; independent NumPy oracle computes lighting from the readback G-buffer.
- Four material shader permutations (geometric normal vs tangent mapped, two-output vs forward) and one deferred resolve; strict RHI layout check for texture3/4, uniform5, optional texture6; shader-specific stream/layout and attachment count checks. Generated GLSL, SPIR-V, embedded bytecode and source headers synchronized. Existing Vulkan paths unchanged by these opt-in permutations.
- Optional --mips mode generates existing color-space-aware base-color and linear MR mip chains plus vector-aware normal-map mips, uploads each level with aligned offsets/pitches and explicit CopyDestination -> ShaderRead transition. Masked base textures intentionally stay one level until coverage-preserving mip rules are tested. Default standalone path remains single-mip reference.
- Graph executes geometry producer, separate lighting consumer, independent forward reference and last-frame readback. 3-slot driver-budgeted transient G-buffer pool. Alternates forward-first/deferred-first; 80 frames/run, 24 warmup and 8 excluded final frames, 48 measured. Wait after each submission for diagnostic capture; not an end-to-end display benchmark.
- Import payload cap 1 GiB (logical uploaded resource bytes, not total driver allocation), geometry cap 3M triangles, max 256 instances and 64 MiB per GLB. Output directory must not exist; input root and canonical GLB paths validated. Tool is a local trusted-scene fixture rather than a general import service.

## Evidence

All five paired captures at native 720p or 1080p passed. Across the final image at each resolution every normal/depth value finite, normal unit-length error below 0.00076, roughness bounded. Independent CPU lighting from stored planes differs by at most one 8-bit channel level. Deferred/forward reference differences also at most one channel level (all pixels, not just selected probes), reflecting G-buffer quantization and floating point. Full coverage in this interior camera. No alpha-mask or sky-background qualification from these views; fixture v1 handles clear/background. Captures inspected: 720p single-mip gallery, 1080p deferred output, 1080p mip gallery. Floor texture visibly less noisy with mip chain. No measured temporal shimmer claim. Single-mip and mip filtered outputs are not pixel-identical and are not intended to be.

| Native run | Geometry median ms | Resolve median ms | Deferred combined median ms | Simple forward median ms | Mean absolute channel difference |
|---|---:|---:|---:|---:|---:|
| 720p_paired | 2.301 | 0.062 | 2.364 | 2.213 | 0.11311 |
| 1080p_paired | 2.957 | 0.133 | 3.090 | 2.783 | 0.11360 |
| 1080p_mips | 1.585 | 0.078 | 1.661 | 1.488 | 0.11022 |
| 1080p_mips_repeat | 1.579 | 0.078 | 1.669 | 1.480 | 0.11022 |
| 1080p_lod0_repeat | 2.952 | 0.133 | 3.084 | 2.777 | 0.11360 |

Timing fields in metrics JSON retain original CSV field names with _ns suffix, but the values within median_ms are converted to ms. 240 measured paired-frame samples total (five runs); each measured frame contains geometry+resolve and the simple forward comparison. The first 16-frame 720p run had a sharp performance shift and is not included in this comparison. Both ordering groups reported separately in metrics JSON. At native 1080p the mip-chain candidate reduced combined GPU interval from ~3.09 ms to ~1.66-1.67 ms (~46% decrease) in these two sequential opposing-order repetitions. No isolated clock-control test; not a universal performance claim. Simple forward also benefits from mip sampling, so deferred still costs extra for this cheap lighting workload. Production Horizon GI, reflections, weather and shadows are not executed in this fixture; do not compare this result with the 8.33 ms whole-frame target.

Driver-reported native G-buffer memory: 47,185,920 B at 720p and 106,168,320 B (101.25 MiB) at 1080p across 3 slots. Logical scene payload single mip 393,433,436 B; mip chain 477,185,168 B (+83,751,732 B / ~79.87 MiB). This excludes driver overhead, staging peak, output/depth targets and readback buffers. Pre/post observed capture temperatures 54.39-61.85 C preflight and 56.46-58.52 C post for final paired/mip tests, no continuous peak measurement.

## Reproduction

Build black_scene_gbuffer_capture Release target. From repository root:
    build/Release/black_scene_gbuffer_capture.exe artifacts/project-horizon artifacts/project-horizon/scenes/v63_operations_repaired/scene.txt artifacts/renderer_foundations_v2/new_1080p 1080p --mips
Then tools/inspect_scene_gbuffer.py on that output directory (directory name must start with 1080p for 1080p or 720p otherwise). Raw planes retain aligned rows and the inspector saves decoded albedo, normal, roughness, metallic, depth, deferred/forward and amplified difference PNGs, a gallery and metrics. The included benchmark captures are under artifacts/renderer_foundations_v2; source checkpoint under artifacts/renderer_foundations_v2_checkpoint. tools/compile_scene_gbuffer_shaders.py --check verifies all five shader variants.

## Final regression

Release build passed for scene capture, G-buffer fixture, temporal resolve, FrameGraph, Vulkan RHI and production manifest capture. Targeted CTest: 4/4 passed in 13.39 seconds (FrameGraph, temporal resolve, geometry buffer and Vulkan RHI). Production Station 04 1080p recapture is pixel-identical (zero changed RGB pixels) to v1 regression. No full repository suite, no D3D12 rerun in v2. Shader sync and scoped git diff --check passed (line-ending warnings only).

## Remaining work

RHI-1 and RHI-2 remain partial: actual scene-material producer and separate diagnostic resolve demonstrated, not integrated in production Renderer. No D3D12 MRT. Next: reconstruct world position from exact Vulkan depth/camera matrix, add physically-based direct lighting with perspective view vector and scene light inputs, qualify against forward PBR, then implement reduced-resolution indirect lighting and edge-aware reconstruction. Need real material emissive, baked AO, packed terrain special detail, object IDs, motion vectors, transparency, masked alpha coverage, Black Mesh selection and clustered lights. No claims of complete PBR, deferred shadows, reduced-resolution GI or production FPS. No commit/push.
