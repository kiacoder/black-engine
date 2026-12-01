# PR005-S15 — host mapping, scratch read and delay isolation
Date: 2026-11-28
Status: diagnostic milestone complete; production cold strict replay unresolved.

Added default-off HdrMapOnly/HdrScratchOnly modes, Vulkan RHI ProbeReadbackMappingV1 (requires completed HostRead readback buffer; map/unmap without dereference), and bounded pre-Present delay for HdrCopyOnly. The benchmark validates mutually exclusive modes and expected absence of HDR/swapchain/LUT capture, restores Both with zero delay before observation. No production shader, tolerance, or normal async path changes.

RTX Vulkan native 1920x1080, pipeline cache off, 16 rotating warmup frames, two independent processes per mode against saved S11 warm16 reference. Results (internal HDR /48, cross-process HDR /24, internal sky /48, cross-process sky /24):
- Map/unmap only: 36,18,48,24; warm wall ms 3326.12/3345.94.
- Scratch-only host read: 48,24,48,24; warm wall ms 4239.70/4109.07.
- HDR GPU copy + 25ms pre-Present sleep: 48,24,48,24; warm wall ms 3651.91/4162.13.
- HDR GPU copy + 75ms pre-Present sleep: 48,24,48,24; warm wall ms 4789.46/4941.29.

Eight processes exit0, strict gate deliberately off to observe mismatches. Mapping alone is insufficient; actual host access to HDR bytes is not necessary for warmed equality when a pre-Present delay is used. Timing/driver scheduling/resource lifecycle remain hypotheses, not proof of causality. Inspected Vulkan HostRead barrier, last-write fence and solar ring reuse; no root cause established. Next S16 compare copy-free completion wait plus equivalent pre-Present delay, vary delay/position/warmup length, audit queue submission/presentation and resource state. No production sleep workaround. PR005-T remains blocked. Release benchmark build PASS; focused CTest 5/5 first-pass 22.80s, diff check pending final. Full suite not run, existing compiler warnings remain. Logs build/pratm34-{map,scratch,delay25,delay75}-{0,1}.log, build/pratm34-{build,ctest}.log; runner build/pratm34-run.py. No commit/push/reset/clean.
