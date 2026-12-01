# VQ014 - Conservative empty-space skipping

**VQ014 implementation (2026-11-25):** VQ013 extended 11/11 regression PASS (39.33s). VQ014 opt-in BLACK_ENGINE_H36B_EMPTY_SKIP and renderer setter; 16-node macrocells with one-node halo encoded in existing unused B channel at anchors, no extra texture allocation. Four fixed view midpoints skipped only if in same empty macrocell; joint fog integrated over skipped interval; solar sampling unchanged. Independent flag from adaptive termination. CPU exhaustive empty-block checks, serial/parallel parity and native standalone/joint exterior/entry/interior image tests (max RGB <=1, MAE <=.01) plus exterior weather GPU timing. SPIR-V regenerated/validated. Build and tests pending. No commit/push/reset/clean.


**VQ014 final (2026-11-25):** 6/6 focused PASS (26.79s), CPU empty/occupied blocks 949/779, exact serial/parallel byte parity. Native 12 image comparisons max RGB <=1. Exterior 1080p weather-only mean of two run medians D3D12 skip off/on 3.876865/4.18304ms (slower), Vulkan 4.55736/4.17552ms (8.4% lower). Keep disabled by default; no global performance win. 132 registered, not full sweep.
