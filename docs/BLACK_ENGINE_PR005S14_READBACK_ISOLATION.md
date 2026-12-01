# PR005-S14 — isolated HDR host and swapchain readback
Date: 2026-11-28
Status: diagnostic milestone complete; production cold strict replay unresolved.

Added default-off Renderer::ReplayReadbackModeV1 (Both, HdrOnly, SwapchainOnly, HdrCopyOnly) and SetReplayReadbackModeV1. All split modes retain the frame completion wait. Benchmark controls BLACK_JOINT_REPLAY_WARMUP_HDR_HOST_ONLY, BLACK_JOINT_REPLAY_WARMUP_SWAPCHAIN_ONLY, BLACK_JOINT_REPLAY_WARMUP_HDR_COPY_ONLY are mutually exclusive, reject incompatible S13 modes/rebuild, disable LUT capture during warmup, verify expected capture presence/size/absence, and restore Both before observations. No production shader, quality tolerance, or normal asynchronous rendering changes.

RTX Vulkan native 1920x1080, pipeline cache off, 16 rotating warmup frames, two independent processes per mode against saved S11 warm16 reference. Results (internal HDR /48, cross-process HDR /24, internal sky /48, cross-process sky /24):
- HDR host readback only: 48,24,48,24; warm wall ms 5256.06/5368.97.
- Swapchain readback only: 48,24,48,24; warm wall ms 5743.99/4081.09.
- HDR GPU copy only: 32,18,48,24; warm wall ms 4520.53/5194.26; each run 16/24 internal and 9/12 cross-process HDR, max .000488281.

Six runs exit0 with strict gate deliberately off to observe failures. Neither HDR host readback nor swapchain readback is individually necessary; both stabilized these warmed trials, copy without host read did not. No causal claim: host mapping, CPU scheduling and queue/resource lifecycle remain hypotheses. RHI ReadBuffer uses completed HostRead buffer, map/memcpy/unmap; swapchain path uses separate transfer submit/fence/map. Next S15 isolate map/unmap versus CPU memcpy/delay and inspect resource reuse/barriers; repeat controlled cold/warm observations. PR005-T remains blocked. Release benchmark build PASS; focused CTest 5/5 first-pass 29.65s (FP32/aerial solar shader sync, Vulkan probe, DX12/Vulkan joint solar); diff check pass. Full suite not run; existing compiler warnings remain. Logs build/pratm33-{host,swap,copy}-{0,1}.log, build/pratm33-{build,ctest}.log; runner build/pratm33-run.py. No commit/push/reset/clean.
