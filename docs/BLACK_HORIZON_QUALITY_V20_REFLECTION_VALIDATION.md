# Black Horizon v20: reflection validation and traversal experiment

- Added reproducible packed-BVH CPU nearest-hit oracle against brute force: 240 rays, 234 hits, 6 misses, zero distance error, no budget exhaustion; 132084 triangles. CPU test does not constitute GPU precision proof.
- Created a polished-floor diagnostic scene (v60_reflection_lab), changing only the floor roughness factor from 1 to 0.18. Fresh GI export is byte-identical to the v59 source snapshot. Original room untouched.
- Near-first GPU traversal candidate reduces median CPU AABB visits from 236 to 217, maximum 497 to 419; exact nearest distances preserved in the oracle. New geometric hemisphere guard rejects below-surface reflected rays. Added binary tree structure validation for the reflection field.
- Actual 1080p polished-floor capture shows cabinet and furniture reflections. 833135 pixels differ, 647436 in lower 380 rows, maximum channel delta in those rows 46. These are execution/difference metrics, not ground-truth quality scores. Normal room v20 and v19 reflection-on renders are pixel-identical.

## GPU paired benchmark (720p, 48 frames/run, static v59 camera)

| Variant | Pair | Off median ms | On median ms | Increment ms |
|---|---:|---:|---:|---:|
| v19 | 1 | 29.263 | 35.686 | 6.423 |
| v19 | 2 | 29.242 | 35.759 | 6.516 |
| v20 | 1 | 24.420 | 32.024 | 7.605 |
| v20 | 2 | 24.421 | 32.053 | 7.633 |

Different disabled baselines between variants preclude an absolute speed comparison. Within each paired run near-first showed a higher incremental cost than stackless. No promotion or speedup claimed. Saved near-first generator and binary; active source restores stackless traversal but retains hemisphere safety and reflection lab support. Full runtime remains far above 8.33 ms. Reflection remains opt-in static Vulkan, approximate secondary-hit material and radiance, not full roughness convolution or dynamic RT. Next architectural work: separate reflection shading from full-rate raster, reduced-resolution ray dispatch and depth/normal-aware temporal reconstruction. No commit/push.

Final stackless Release rebuild and 1080p lab capture passed. Comparison with near-first lab: 0 changed pixels; maximum channel difference 0, MAE 0.000000. Final image: cinematics/gi_quality_v20_lab_final/1080p.png.

## Timing and image cross-check

For each 48-frame CSV, take the median of `gpu_frame_ns` before converting to milliseconds. Subtract the unrounded medians. The four increments in table order are 6.423488, 6.516384, 7.604736 and 7.632976 ms. Rounding each input first can shift the displayed difference by 0.001 ms.

The saved lab images reproduce 833,135 changed RGB pixels and 647,436 in the bottom 380 rows, with a maximum channel change of 46 there. The normal-room V20 image matches the corrected V19 image exactly.
