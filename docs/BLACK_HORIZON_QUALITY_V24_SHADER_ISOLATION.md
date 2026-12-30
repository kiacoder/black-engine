# Black Horizon v24: reflection-free permutations and GI bottleneck

Eight additional Vulkan permutations remove unused reflection traversal when local reflections are disabled, including penumbra combinations. Existing reflection-enabled shaders remain unchanged. Release build passed. Standard GI, reflective lab and soft-shadow captures are exactly pixel-identical to their v23 counterparts (1920x1080, zero changed pixels). Reflective room capture visually inspected. No significant speedup established.

## Paired 720p reflection timings

- Pair 1: 26.625 ms off, 33.194 ms on.
- Pair 2: 27.061 ms off, 33.753 ms on.

## GI ablation
One paired run (48 measured frames per configuration): no GI 4.610 ms, certified static world GI 26.701 ms. Increment 22.091 ms. This includes the GI shader permutation cost, not a separately timed GI pass. Target 8.333 ms. Next priority is reducing per-pixel GI receiver work using a dedicated reduced-resolution resolve and depth/normal-aware reconstruction; exact visibility reference must be retained for quality tests. No commit/push.

## Paired timing and image checks

The saved CSVs give reflection increments of 6.569168 and 6.692672 ms. In the separate ablation, 26.701344 − 4.610416 = **22.090928 ms**. All three archived V24 images matched their respective V23 RGB controls (`final_off`, `slab`, `shadow_isolated`). These checks cover one fixture per variant.
