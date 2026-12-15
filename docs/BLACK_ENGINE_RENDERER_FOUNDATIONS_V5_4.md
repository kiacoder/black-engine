# Renderer foundations V5.4 — persistent GPU cluster buffers and moving-light stress

Date: 2026-12-02. Local opt-in Vulkan diagnostic. V4 and V5.2 controls and production renderer preserved.

## Implementation
- Retain device-local axis-grid and transformed-light buffers for the fixed-resolution, fixed-light-count capture. Immutable grid header is checked on reuse; compute overwrites every mask word. Stage updated transformed lights into the same allocation after each submission completes; explicit compute-read/write and fragment-read barriers remain. The capture still waits per submission, not an asynchronous frames-in-flight allocator. Resource CSV reports allocations, reuse count, and transformed-light upload bytes.
- New --moving-lights fixture option updates original light positions/intensities and corresponding transformed-light snapshots each frame, including a displacement change at frame 40 and rotating zero-intensity lights. Original light record buffer is reused. All-light, CPU CSR and GPU mask paths receive identical deterministic inputs.
- Added local 129- and 513-light manifests; 513 includes 48 additional overlapping wide-radius lights. Both counts exercise partial final 32-bit mask words.

## Native results
RTX 4060 Laptop GPU, Station 04 v63, 2,635,722 source triangles, 117 opaque draws, 720p. Three contemporaneous sequential runs per workload, 80 frames each; medians of 48 measured frames after warm-up/exclusion. Independent final-frame verification against all-light and CPU CSR controls.

| Metric | 129 moving lights | 513 moving lights |
|---|---:|---:|
| All-light resolve ms | .647456 | 2.474464 |
| CPU CSR resolve ms | .222016 | .547072 |
| GPU axis resolve ms | .198544 | .526512 |
| GPU assignment ms | .012448 | .014240 |
| CPU axis preparation ms | .010050 | .037000 |
| CPU resource creation/update ms | .000800 | .002750 |
| Axis metadata bytes | 2132 | 6308 |
| CPU CSR metadata bytes | 573668 | 1758072 |
| CPU CSR membership checks | 121236 | 417337 |
| Missing memberships | 0 | 0 |
| HDR changed pixels | 0 | 0 |
| Persistent allocations / reuses | 2 / 79 | 2 / 79 |
| Transformed-light upload bytes/frame | 8256 | 32832 |

All five raw final-frame planes, camera and light records match byte-for-byte across the three paths for both workloads. 1,843,200 covered pixels, 538,573 CSR membership checks, zero omissions; partial-word padding verified. GPU candidates 7,698,382 / 118,886,400 and 29,679,467 / 472,780,800. Both screenshots inspected. Direct-light-only diagnostic: black windows, absent shadows/GI/transparency and bright overlapping highlights are expected; not a production quality claim. No whole-frame speedup claim. Allocation counts exclude staging and other renderer resources. Timing sums combine medians, not independently measured combined-pass latency.

## Validation and thermal discipline
Release scene capture build passed; focused CTest 5/5 passed, 5.52s; tracked diff whitespace check passed (LF/CRLF warnings). Six native captures and both independent verification scripts passed. Temperature gate <=70 C at start; 83 C sampled stop threshold, no thermal stop. Highest sampled temperature 72.41 C; last observed 61.62 C. Sampled temperatures are not continuous peaks. Saved source checkpoint, manifests, resource/axis/timing CSVs, logs, raw captures and comparison JSON under artifacts. No commit/push.

## Remaining
V5.4 proves persistent fixed-size resources and dynamic 129/513-light workloads; final-frame equality does not prove all intermediate frames. 4096-light maximum, zero/outside-domain native fixtures, alternate cameras, variable light count/resolution, in-flight frame-slot safety, D3D12 and production integration remain open. Next focus: independent shadow visibility and then reduced-resolution GI while keeping these qualification items open.
