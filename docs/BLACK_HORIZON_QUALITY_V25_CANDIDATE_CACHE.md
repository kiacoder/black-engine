# Black Horizon v25: conservative GI leaf candidate cache

Static Vulkan GIW8/GIW9 variants. For each receiver subcell and probe corner, a double-precision conservative swept-box intersection against padded BVH bounds collects up to 64 potential leaf nodes, in preorder. Receiver bounds cover the normal bias and 3cm grid-edge margin. More complex queries retain full BVH traversal. Runtime retains exact leaf slab and triangle intersection tests and bounded budgets; the cache changes node accounting, so this is not guaranteed equivalent for arbitrary budget exhaustion. Restricted to full 8192 budgets and trusted matching static scene data. No live geometry, DX12 or penumbra support in these variants. Structural validation checks offsets, leaf IDs, ordering and total field length; it does not independently prove a maliciously modified cache. Original GI and reflection paths retained.

Cached 78444/80204 uncertain queries; median 2.0 leaves per cached query; additional 6995616 bytes. CPU sampled oracle: 20000 rays, 4192 boundary-cell rays, 44473 intersected leaves, no missing leaves. This is a sampled CPU check, not an exhaustive GPU proof.

Native Release builds and shader compilation passed. 1080p normal-room image and four additional 720p camera views exactly match the full BVH reference. Combined GI and reflection field also gives a pixel-identical 1080p polished-floor capture. Reflection data occupies the same reserved triangle lanes. All eight additional Vulkan cache permutations compiled. No resolution reduction.

## Paired 720p GPU timings (48 frames per run)

| Configuration | Pair | Original median ms | Cached median ms |
|---|---:|---:|---:|
| GI | 1 | 26.744 | 15.681 |
| GI | 2 | 26.573 | 16.010 |
| GI + reflections | 1 | 33.230 | 22.659 |

These are GPU frame-time measurements, not displayed FPS. Full 120Hz qualification remains outstanding. Combined result has one paired run only. Existing ceiling lighting artifacts remain. Next: characterize fallback-heavy pixels and memory scaling, add malformed-field and broader GPU tests, then profile reduced-resolution lighting and reflections with depth-aware reconstruction. No commit/push. Source checkpoints preserved under analysis/gi_quality_v25_checkpoint. Captures: cinematics/gi_quality_v25_candidates, gi_quality_v25_multiview and gi_quality_v25_combined.
