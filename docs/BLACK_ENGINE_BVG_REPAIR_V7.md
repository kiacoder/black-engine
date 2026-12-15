# BVG repair V7 - host readback scheduling and cached Vulkan memory
2026-12-02. Station 04 experimental native capture, not production promotion.

## Changes
- Optional --stage-host allocates bounded, precommitted host memory before the 80-frame sequence; intermediate files are flushed after rendering. All GPU copies, fences, camera poses and timing samples retained. 80 intermediate files use 995,340,288 bytes at 1080p and 442,380,288 at 720p. Cap 1.5 GiB, bounds checked; final capture still complete.
- Vulkan Readback buffer creation prefers HOST_VISIBLE | HOST_COHERENT | HOST_CACHED memory, falling back to original coherent host memory. No change to upload buffer policy, fence or map rules. Actual selected memory-type flags not instrumented.
- Optional --clear-cert derives 5632 packed clear masks (22,528 bytes) from previously validated narrow-shell zero-count lists. Shader skips proven-empty rays without traversal. Fallback retained. Explicit opt-in because GPU cost improvement is not established across resolutions. Existing --boundary-gi can run without masks.
- Host timing CSV and flush telemetry, independent BVG validation against actual intermediate file sizes/counts, unit test for missing/mismatched flush. No timing samples excluded or gate tolerances changed.

## Native results
| Capture | Gate | Median sum ms | p99 ms | Pacing ratio |
|---|---:|---:|---:|---:|
| v7_immediate_1080p | 61/64 | 11.837936 | 38.450348 | 3.241175 |
| v7_host_stage_1080p | 62/64 | 12.288752 | 14.443939 | 1.169992 |
| v7_cert_1080p | 62/64 | 11.886176 | 12.622668 | 1.056261 |
| v7_cached_1080p | 62/64 | 11.633056 | 12.232763 | 1.050489 |
| v7_cached_720p (cert) | 60/61 | 8.689728 | 9.404606 | 1.079504 |
| v7_no_cert_720p | 61/61 | 8.132080 | 8.537521 | 1.047691 |

All six captures have all 99 raw files byte-identical to matched V6 references. Inspected actual latest 1080p filmic image. 1080p immediate vs host staging same executable; later variants changed executable. Single-run comparisons, not controlled repeatability or end-to-end frame rate. Peak sampled GPU temperatures across these runs <=68.54C. V7 1080p host stage motion median CPU read/write 219.818 ms vs immediate 349.862 ms; cert stage 223.441 ms vs cached stage 4.686 ms (97.9% reduction). Fixed-pose host time 156.961 ->4.383 ms. Cached stage flush 554.311 ms after rendering. 720p no-cert host time motion 3.280 ms, fixed 1.413 ms; flush 114.048 ms. Staging and cache preference are useful diagnostics improvements, but neither establishes underlying 1080p GI budget closure. 720p cert variant misses median budget; retained optional.
 
Final Release build passed; native legacy two-target MRT test passed (12 samples); 18 CPU checker tests and 19 selected CTests passed. Host telemetry validation exercised on all three final captures. Existing MSBuild and line-ending warnings remain. No commit/push. Exact mesh intersection audit still open.

## Usage
720p: .\bvg.cmd capture --resolution 720p --boundary-gi --frustum --fused-mrt --lean-readback --stage-host --temporal --motion --output artifacts/visual_guardian/new_run
1080p candidate: same options with --resolution 1080p --clear-cert (optional).
Remaining: 1080p median and p99 budgets, repeated matched timings, broader backend and scene qualification. Evidence artifacts/visual_guardian/v7_*; source checkpoints artifacts/bvg_v7_*_checkpoint.
