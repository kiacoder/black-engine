# Black Horizon v27: tighter conservative GI candidates and extended reflections

Integrated the extended static cache with local reflections using the same verified geometry and reserved triangle color words. The vectorized candidate slab and compact-format specialization compiled and produced exact images but regressed median GPU time in both pairs, so they were reverted. Candidate generator and executable are saved in the checkpoint.

The retained experimental tight-cache packer tests padded per-triangle AABBs within each potentially overlapping BVH leaf, omitting a leaf only when all its triangle bounds miss the expanded receiver-to-probe swept volume. Runtime intersection math and the existing BVH fallback are unchanged. Static trusted Vulkan data only. Tight-cache reflections, dynamic geometry and penumbra not enabled. Extended-cache reflections are enabled separately.

Empty candidate queries: 62336 -> 133654; cache size: 17379440 -> 15468260 bytes. CPU sampled triangle oracle: 40000 rays, 8549 boundary rays, 8448 blocking leaves, no missing leaves. Sampled tests are not exhaustive proof of GPU floating-point equivalence. Both final 1080p captures exactly match prior references, including the combined extended-cache reflective lab.

## GPU timing (720p, 48 measured frames/run)

| Experiment | Pair | Baseline median ms | Candidate median ms | Baseline p95 ms | Candidate p95 ms |
|---|---:|---:|---:|---:|---:|
| Rejected vectorized shader | 1 | 15.350 | 15.587 | 16.471 | 17.357 |
| Rejected vectorized shader | 2 | 14.900 | 16.068 | 19.271 | 16.706 |
| Extended reflections, experimental shader | 1 | 23.634 | 21.892 | 25.171 | 24.320 |
| Tight cache, restored shader | 1 | 14.669 | 13.843 | 19.454 | 17.787 |
| Tight cache, restored shader | 2 | 14.932 | 14.040 | 17.564 | 18.615 |

Tight cache improved both paired medians; tail latency mixed. Extended-reflection timing used the rejected shader and must be repeated with restored shader before claiming a final performance gain. No displayed FPS claim. Keep experimental flags opt-in. Final captures: cinematics/gi_quality_v27_tight/1080p.png and gi_quality_v27_combined_final/1080p.png. Prior source and binary preserved in analysis/gi_quality_v27_checkpoint. No commit/push.
