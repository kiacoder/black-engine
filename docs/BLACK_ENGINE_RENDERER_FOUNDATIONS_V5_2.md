# Renderer foundations V5.2 — Vulkan indexed direct lighting

Date: 2026-12-02. Local changes based on e76aefc + V5.1. Existing production Renderer::Render and original V4 shaders remain unchanged.

## Implementation
- New opt-in --clustered and --all-lights options in black_scene_pbr_capture. BDL1 fragment consumer binds original world-space position/radius and color/intensity records (SSBO binding 8), packed depth-sliced lists (SSBO binding 9), the previous camera UBO and three native G-buffer textures.
- CPU transforms light positions into camera view space (Y flipped to match the Vulkan ray basis), conservatively enlarges assignment radius for transform/edge rounding; shader shades original world-space lights in ascending ID order using V3 BRDF. Equal XY tiles, 24 logarithmic depth slices, near plane to 200 m. Out-of-domain or invalid selected table spans use all lights. Forced 10-word storage budget is the all-light control.
- Vulkan shader registry and exact six-binding layout validation added; fragment SSBO state transitions and descriptor bindings use existing RHI contracts. Immutable original light buffer, per-frame new device-local table, submission wait before destroy. CPU upload/allocation is diagnostic, not an asynchronous production resource ring.
- Max manifest count 4096 for this opt-in resolve; native evidence covers 128. Existing forward control remains limited to first 16 lights; for >16 the independent comparison is the same deferred shader's forced all-light mode, not the forward output. Existing V4 default path remains available.
- Source checkpoint saved under artifacts/renderer_foundations_v5_2_checkpoint.

## Native results
RTX 4060 Laptop GPU, Station 04 v63: 2,635,722 source triangles, 117 opaque draws, 38 normal-mapped draws, 104 assets, 34 transparent draws excluded. 80 frames/run; 48 measured after excluding first 24 and last 8. 16-light pair reference then indexed; 128-light 720p indexed then reference; 1080p reference then indexed. 128-light manifest adds 112 deterministic synthetic point lights to the original 16; original scene unchanged.

| Scene | Resolution | Reference resolve ms | Indexed resolve ms | CPU list build ms | CPU buffer creation ms | Candidates / all |
|---|---|---:|---:|---:|---:|---:|
| 16 lights | 720p | .114336 | .141280 | .178350 | .007800 | 2471238 / 14745600 |
| 128 lights | 720p | .632944 | .217296 | .358050 | .014650 | 8240076 / 117964800 |
| 128 lights | 1080p | 1.375664 | .467104 | 1.469450 | .048550 | 18300720 / 265420800 |

All five raw planes, camera, light records and deferred HDR pixels match bit-for-bit between each pair. Independent NumPy membership check on final covered pixels: 1203125 + 3229919 + 7267189 = 11700233 true light-pixel pairs, zero omissions, zero out-of-domain pixels in these views. Original V4 720p tiled HDR file byte-identical to new V5.2 16-light capture. Packed table words 65283/139493/306871. Inspected 720p and 1080p indexed 128-light PNGs: expected direct-light-only black windows and absent shadows/GI. No full frame speedup claim: indexed path slower on 16 lights, CPU list creation costs exceed GPU savings at 1080p, upload and submission costs not isolated, one pair per workload.

## Evidence and reproduction
Local artifacts/renderer_foundations_v5_2: three matched pairs, raw planes, timing.csv, clusters.csv, comparison.json and deferred.png. Added fixture manifest artifacts/project-horizon/scenes/v63_operations_repaired/scene_v52_128_lights.txt. For each matching manifest, execute black_scene_pbr_capture with artifact root, manifest, new output directory, 720p or 1080p, --mips and either --clustered or --all-lights. Run tools/verify_scene_clustered.py reference indexed --resolution 720p|1080p. Shader generator tools/compile_scene_clustered_shader.py --check; SPIR-V validated 19756 bytes. First build hit Windows min macro; fixed, native Release build passed. Existing MSBuild temporary-directory and D3D12 getenv warnings. Temperature snapshots 61.82–71.20 C; not continuous peak.

## Remaining
V5.3: GPU-generated axis assignment, compact GPU-readable membership, bounded per-frame buffers and conservative fail-open fallback; compare against current CPU CSR and all-light controls. Qualify many-light extremes, out-of-domain native receivers, malformed layouts, moving light revisions and alternate cameras; D3D12 MRT/resolve and production integration remain open. No completed roadmap task promoted, no commit/push.

## Final focused regression
Rebuilt Release G-buffer GPU fixture and registered the new shader sync in CMake. CTest 5/5 passed (existing clustered lighting, deferred lists, BDL1 shader synchronization, V4 tile lists, native Vulkan G-buffer), 2.16 s. Tracked diff whitespace checks passed with LF/CRLF warnings only. Full repository/RHI suites not rerun.
