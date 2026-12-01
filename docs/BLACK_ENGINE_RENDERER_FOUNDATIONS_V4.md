# Renderer foundations v4: conservative tiled direct lighting

Date: 2026-12-01. Opt-in native Vulkan diagnostic; production renderer unchanged.

## Implementation
- Preserve the v3 brute-force direct PBR path and its shaders. Add --tiled to black_scene_pbr_capture.
- 32x32 screen tiles, at most 2048 tiles and 16 manifest point lights. Four conservative sphere/side-plane tests derived from the exact world-space camera ray basis, calculated in FP64 on CPU. Radius inflated for float reconstruction error; partial edge tiles handled. Invalid projection/dimensions/light counts rejected. The directional sun remains unconditional.
- Pack one 32-bit mask per tile into 8 KiB std140 uvec4 array, at offset 768 in a 8960-byte aligned UBO. The original 768-byte camera capture remains unchanged. Ascending bit traversal preserves light accumulation order. The per-pixel radius test remains, so false positives are safe.
- Shader-specific Vulkan pipeline validation shares the v3 resolve ABI. Original render path remains the default. Corrected CPU timing CSV columns by scope rather than alternating execution order.
- CPU oracle: 160 deterministic randomized perspective cameras, 315934 projected sphere points; camera-enclosing and behind-camera spheres, partial tiles, zero lights, invalid counts/projection. No omitted candidates in those checks.

## Native results
RTX 4060 Laptop GPU. Station 04 v63: 2,635,722 source triangles, 117 opaque draws, 38 normal-mapped draws, 104 assets, 16 point lights, 34 transparent draws excluded. 80 frames/run; 48 measured after excluding first 24 and last 8. First pair reference then tiled; final pair tiled then reference, opposite resolution order. Final build also includes validation and CPU timing corrections.

| Run | Resolution | Reference resolve ms | Tiled resolve ms | CPU mask build ms | Candidate ratio | Reference geometry+resolve ms | Tiled geometry+resolve ms |
|---|---|---:|---:|---:|---:|---:|---:|
| Initial | 720p | .079952 | .083840 | .02205 | .39208 | 1.579488 | 1.788960 |
| Initial | 1080p | .255200 | .198016 | .07995 | .39475 | 2.112336 | 1.801088 |
| Final | 720p | .087600 | .064688 | .01600 | .39208 | 1.446496 | 1.428560 |
| Final | 1080p | .204096 | .199936 | .03890 | .39475 | 1.814480 | 1.818576 |

In both pairs, all G-buffer planes, the forward control, camera record, output distances and every deferred HDR output pixel match exactly at each resolution. Independent final-frame check: 1,203,125 and 2,706,957 covered light-pixel pairs at 720p/1080p respectively, zero omissions. The existing independent v3 FP64 BRDF verifier also passed all four final captures. Native 1080p initial and 720p final images visually inspected; black windows and absent shadows/GI are expected. The candidate count is a tile-level assignment count, not measured pixel shader work.

Timing varies between runs. Reduced candidate count (about 60.5%) is established; a statistically robust frame-time win is not. CPU mask construction and upload are additional costs; not included in GPU resolve duration. No default promotion or full-engine FPS claim. The current mask is screen-space only, limited to 16 lights and up to 1080p, with CPU publication. No depth slicing, GPU-generated lists, overflow strategy for larger scenes, D3D12 parity or production integration.

## Qualification
Release capture and CPU oracle builds succeeded. Rebuilt FrameGraph and Vulkan G-buffer regression targets, CTest 3/3 passed. Four PBR shader sync/spirv-val checks passed. Scoped tracked diff check passed with line-ending warnings only. Full repository/RHI suites not rerun. No commit/push; preserve pre-existing dirty worktree and pre-v4 file checkpoints.

## Reproduce
Use black_scene_pbr_capture Release with artifact root, v63 scene manifest, unused output folder, resolution and --mips. Append --tiled for candidate. Run tools/inspect_scene_pbr.py for each capture and tools/verify_scene_pbr_tiles.py against a folder containing 720p_reference, 720p_tiled, 1080p_reference, 1080p_tiled. Evidence: artifacts/renderer_foundations_v4 and artifacts/renderer_foundations_v4_final (comparison.json, timing.csv, tiles.csv, raw planes and PNGs).

## Next
Depth-sliced light assignment and scalable indexed light storage with bounded overflow/fallback; use dense synthetic lights, sparse/near-plane/camera-motion fixtures and repeated controlled timing. Then separate shadow visibility, material precision and reduced-resolution GI reconstruction. Keep RHI-1/2 and SHD-10 open until production integration and cross-backend qualification.
