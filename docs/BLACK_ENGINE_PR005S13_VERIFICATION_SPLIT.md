# PR005-S13 — split warmup verification and explicit completion wait
Date: 2026-11-28
Status: diagnostic changes retained; production strict replay unresolved.

Added default-off Renderer::SetReplayWarmupDiagnosticsV1(wait,lutOnly) and benchmark controls BLACK_JOINT_REPLAY_WARMUP_WAIT, BLACK_JOINT_REPLAY_WARMUP_LUT_ONLY, BLACK_JOINT_REPLAY_WARMUP_HDR_ONLY. LUT-only records and reads the three LUTs without HDR/swapchain readback, validates that HDR capture is absent; HDR-only retains HDR + swapchain readback and verifies LUT bytes are absent. Incompatible mode combinations fail, both diagnostic flags reset before observation. Explicit wait uses the submitted frame's completion fence immediately before Present; no shader or tolerance changes.

RTX Vulkan native 1920x1080 cached replay, pipeline cache off, 16 rotating warmup frames, independent process per mode, compare against S11 warm16 saved reference. Results (internal HDR /24, cross-process first HDR /12, internal sky /24, cross-process sky /12, warm wall ms):
- Wait only (no readback): 12,12,24,12,5385.8.
- LUT only: 15,9,24,12,3862.45.
- HDR + swapchain, no LUT: 24,12,24,12,6504.82.
- Both verification paths: 24,12,24,12,5895.29.

All four diagnostic invocations exited 0 (strict replay flag deliberately off to collect failures). No speedup claim. Fence wait and LUT-only capture did not reproduce stable replay in these runs; HDR + swapchain path did. Vulkan ReadSwapChainPixels submits a separate transfer command buffer and waits its own fence before mapping; HDR copy is in the frame command list. Next S14 isolate swapchain readback vs HDR copy/host read, repeat each condition independently, inspect barriers and resource lifetimes; no causality or production fix yet. Cold strict parity and PR005-T remain blocked. Release benchmark built, five focused CTests first-pass 5/5 in 66.15s (FP32 sync, aerial solar sync, Vulkan replay probe, DX12 and Vulkan joint solar). Git diff --check passed before build. Full suite not run; existing compiler warnings remain. Logs build/pratm32-{wait,lut,hdr,both,build,ctest}.log; runner build/pratm32-run.py. No commit/push/reset/clean.
