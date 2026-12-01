# Black Engine vs Unreal Engine: competitive benchmark protocol

## Current reconciliation — 2026-11-29

Comparison remains planned, not measured. Project Horizon captures and local shadow counters are not comparative Unreal benchmarks. [Local evidence](PROJECT_HORIZON_FINDINGS.md). No parity/superiority conclusion.

---

## Historical material (retained; not current status)

Status: planned, not measured. Target RTX 4060 Laptop GPU, 1920x1080, native resolution, 120 FPS (8.33 ms frame budget). Record exact engine builds, driver, OS, power mode, clocks, thermals, resolution, upscaling, frame generation, dynamic resolution and presentation mode. Disable frame generation and dynamic resolution for native baseline. Compare the same assets, camera tracks, lighting, weather, geometry density, shadow filtering/resolution, GI/reflection settings and image quality; disclose unmatched features instead of asserting equivalent quality. Include above-cloud, below-cloud, grazing-sun, moving-camera, dynamic wind, dense geometry, dynamic lights, GI and combined scenes. Warm shader caches; separately measure cold start, warm steady state and camera transitions; repeat at least three runs per configuration, record median and p95/p99 CPU and GPU frame times, frame pacing, peak resident memory, pass timings, visual captures and image error against agreed reference. Use GPU timestamp scopes for subsystem comparison, not CPU prototype timings; distinguish main submission from end-to-end frame. Preserve raw captures/logs and reproducible scene manifests. No superiority conclusion until equivalent-quality matched hardware measurements exist. Baseline Unreal version and installation availability to be established before execution.
