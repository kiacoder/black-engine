# PR005-S16 — copy-free timing and WSI audit
Date: 2026-11-28
Status: diagnostic milestone complete; production cold strict replay unresolved.

Added default-off bounded pre/post-Present delays to SetReplayWarmupDiagnosticsV1, independent of readback and optional exact completion wait. Benchmark requires copy-free warmup for these controls, checks absence of HDR/swapchain/LUT readback, rejects invalid or simultaneous delay options, restores zero delays before observation. No production shader, tolerance or default rendering changes.

RTX Vulkan native 1920x1080, pipeline cache off, 16 rotating warmup frames, two independent processes per mode against saved S11 warm16 reference. Results (internal HDR /48, cross-process HDR /24, internal sky /48, cross-process sky /24):
- Wait + pre-Present 25ms: 48,24,48,24; warm wall ms 3857.97/3671.26.
- Wait + post-Present 25ms: 48,24,48,24; warm wall ms 3756.44/3690.58.
- No explicit wait + pre-Present 25ms: 35,18,48,24; warm wall ms 3189.42/3236.11; internal 18/24 and 17/24.
- Wait + pre-Present 75ms: 48,24,48,24; warm wall ms 4920.34/4515.86.

Eight processes exit0; strict gate deliberately off to observe mismatches. Copy-free completion wait plus delay sufficient for these warmed trials, neither memory mapping nor HDR copy necessary. Not a production fix or causal proof.

WSI audit: renderDone_ allocated/indexed per CPU frame slot in Submit/Present, but frame fences do not guarantee prior presentation consumed that semaphore. Khronos Vulkan Guide https://docs.vulkan.org/guide/latest/swapchain_semaphore_reuse.html recommends per-acquired-image semaphores. Swapchain creation omits VK_IMAGE_USAGE_TRANSFER_SRC_BIT despite ReadSwapChainPixels copying from it. Acquire treats VK_SUBOPTIMAL_KHR (successful acquisition) as skipped frame, potentially leaving signaled acquire semaphore; empty Submit clears skipFrame_ before Present can consume it. These are distinct correctness defects/risks, not yet corrected or proven causal. S17: fix per-image semaphore lifecycle and transfer-source capability/readback, then audit suboptimal/out-of-date handling, skipped submission and recreation separately; test cold strict replay against saved reference without delays, native resize and RHI regression. Preserve default asynchronous behavior and avoid arbitrary sleeps. Validation layers previously unavailable; do not claim validation-clean.

Release benchmark build PASS; focused CTest5/5 first-pass 27.91s; git diff check passed before build. Full suite not run; existing compiler warnings remain. Logs build/pratm35-{pre25wait,post25wait,pre25,pre75wait}-{0,1}.log and build/pratm35-{build,ctest}.log; runner build/pratm35-run.py. PR005-T remains blocked. No commits/push/reset/clean.
