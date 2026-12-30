# Black Horizon v23: reflection traversal and contact-hardening shadows

## Reflection candidate
Precompute reciprocal ray direction once per reflected ray and use vector slab intersection with exact parallel-axis handling and a scalar fallback for nonfinite reciprocals. GI visibility traversal unchanged. 200,000 float32 comparison cases passed, including degenerate boxes and parallel boundaries. Native 1080p polished-floor capture is pixel-identical to v20. A single paired comparison suggests a modest improvement, but timing variance means this is not a qualified speedup.

## Point shadow candidate
Optional explicit emitter radius (metres), bounded 9-tap blocker search, perspective depth reconstruction, receiver-plane-corrected bilinear PCF and contact-dependent penumbra capped at 3 atlas texels. Near cube-face boundaries, use ordinary PCF. This is a PCSS-style approximation, not a fully area-light physical shadow solution. Tested 0.03 and 0.08 m. Both show softer vent and furniture shadows; some large local pixel differences remain. Four numerical tests passed (depth inversion, monotonic contact-hardening, atlas bounds and normalized filter). Vulkan static world GI only. DX12, moving geometry, cross-face continuity and ground-truth area-light comparison are unqualified.

The first implementation increased disabled-path GPU cost substantially, despite exact matching output. Four dedicated Vulkan penumbra permutations now isolate the experimental branch. Both enabled and disabled renders before/after isolation are pixel-identical. Legacy shaders restored to the reciprocal-slab candidate. All eight Vulkan SPIR-V files compile/validate; 12 total GLSL/HLSL sources synchronized.

## Paired 720p GPU timing (48 measured frames per run)

| Configuration | Off median ms | On median ms | Delta ms |
|---|---:|---:|---:|
| Original reflection | 26.806 | 33.516 | 6.710 |
| Reciprocal slab reflection | 26.880 | 33.301 | 6.421 |
| Inline penumbra | 35.484 | 35.486 | 0.002 |
| Isolated penumbra | 26.756 | 35.219 | 8.463 |

Penumbra remains disabled by default: its measured cost is too high for 120 FPS. Standard rendering restored to approximately 26.8 ms. Reflection improvement is preliminary, with only one paired run per variant. No reduced-resolution reflection pass or full TAA yet.

Captures: cinematics/gi_quality_v23_slab/1080p.png; cinematics/gi_quality_v23_shadow_on/comparison.png; cinematics/gi_quality_v23_shadow_small/crop_comparison.png; cinematics/gi_quality_v23_shadow_isolated/1080p.png. Source/binary checkpoints in analysis/gi_quality_v23_checkpoint. No commit/push.

## Recomputed paired increments

The 48-sample GPU frame CSVs give 6.709904, 6.421200, 0.002240 and 8.462864 ms in table order. The inline off baseline already includes the expensive variant. Its small on/off difference cannot establish that penumbra is free. The saved slab image matches the V20 final lab image exactly in RGB.
