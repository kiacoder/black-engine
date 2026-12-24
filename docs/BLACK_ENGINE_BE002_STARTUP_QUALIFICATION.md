# BE-002 — Project Horizon D3D12 startup timeout correction

**Date:** 2026-12-23. **Qualification:** Windows Release, native D3D12, Project Horizon v63 1,280 × 720, NVIDIA RTX 4060 Laptop GPU selection, same camera and cloud time. This is a startup and capture gate, not a general FPS, physical Linux, or complete production-readiness claim.

## Root cause and correction

On December 20, a capture timed out after 55 seconds before renderer initialization completed. It did not establish a cloud shader defect. The playable Horizon and older Horizon showcase launch paths did not enable the existing source/entry/target-exact D3D12 built-in DXBC lookup by default; they performed expensive online shader compilation. The shader code, quality switches, atlas and scene are unchanged.

The native entry point now enables the existing offline shader mode for D3D12 Horizon/project_horizon when no explicit override exists. It preserves explicit opt-out (including value 0), other backends, and existing fallback compilation for unknown/edited/unavailable bytecode. The Cumulus launcher accepts an explicit d3d12 argument but retains Vulkan as its default. Startup emits load, renderer-init, first-render and capture phase diagnostics (offline hits, online calls/time, PSO time). No timeout extension or backend substitution counts as success.

## Actual historical reproduction

The archived December 20 executable SHA-256 is `cac48e97ec8c2b6c9416e8eeedfede8c938bea610691903fe6c585bc2af9a9ab`. One explicit online run took **131.94 s** to complete three frames. The same executable with offline mode enabled succeeded in **14.05 s** (renderer initialized 6.274 s after process start; first render 11.544 s). The two PPMs are byte-identical. Run order/driver-cache warmth and concurrent CPU builds were not independently controlled; the current instrumented comparison separates compile and PSO cost.

## Current native regression

The rebuilt Release target includes the startup change and contemporaneous WEB/Mat4 fixes before the separate BE-001 RHI change. All four cases exited zero and emitted complete P6 captures; all three accelerated/normal cases met the original 55 s deadline.

| Case | Process to capture exit | Renderer init | Initial offline hits | Initial online compiles | Total shader compile time at capture |
| --- | ---: | ---: | ---: | ---: | ---: |
| Default, cumulus (first run) | 42.000 s | 30.346 s | 8 | 4 | 0.406 s |
| Explicit offline=1, cumulus | 12.203 s | 1.002 s | 8 | 4 | 0.375 s |
| Default, clear control | 11.672 s | 0.941 s | 8 | 4 | 0.359 s |
| Explicit offline=0, cumulus (separate slow control) | 117.266 s | 28.452 s | 0 | 12 | 100.219 s |

The first default run spent 29.418 s in graphics PSO creation within initialization; the later online run spent only 0.258 s there. Cold driver/PSO costs remain a separate concern. Both paths preserve exact PPM bytes: each cumulus capture matches the historical capture SHA-256 `16985efa72deff4a21d795807725f840ac56dabf99009abb019c2087e1d579ec`. The real cloud-off control differs (`faeb116c0cc46d220bc13a9218ea44cb42d5ae1d0b6cb0ca37a5210d414aec2b`). There is no change in visible pixels between offline and online controls, no fallback to another rendering API and no suppression of a failed exit.

This is a demonstrated correction for the reported slow online-startup path on the tested hardware. A universal 55 s cold-start guarantee, strict cross-API image parity, and different GPU/driver configurations remain unverified.

## Integrated critical-batch Release requalification

The final static-CRT Release executable incorporating the separate RHI patch repeated the three normal/accelerated cases after GPU qualification released the device. All three passed within the original 55 s deadline.

| Case | Process to capture exit | Renderer init | Initial offline hits | Initial online compile time |
| --- | ---: | ---: | ---: | ---: |
| Default, cumulus | 39.375 s | 29.764 s | 8 | 0.337 s |
| Explicit offline=1, cumulus | 11.329 s | 1.074 s | 8 | 0.388 s |
| Default, clear control | 10.531 s | 1.039 s | 8 | 0.394 s |

The two integrated cumulus PPM hashes match the historical and original current online/offline reference exactly. The integrated clear image also matches its prior clear capture exactly. This requalification did not need another slow online-control run; that explicit opt-out result is preserved above. First-run graphics PSO creation remained 28.969 s, separate from shader compilation. The BE-001 overall iGPU stability result is not implied by this successful Horizon-specific regression.

Integrated executable SHA-256: `f176a62c7957f83d75d1af3bc946a80c5387e686bdc4a4b96cef84e588790a43`.

## Repeat the regression

Build Release target black_engine with local Project Horizon assets, then run on Windows with the selected GPU idle:

```powershell
python tools/horizon/qualify_d3d12_startup.py build/Release/black_engine.exe artifacts/be002-startup-new --online-control
```

The standalone tool writes phase logs, PPMs and results into a fresh output directory. Default/explicit-fast/cloud-off cases must complete in 55 seconds; the optional slow reference is separate and never counts as a successful accelerated startup. It checks PPM completeness, positive offline hits/default selection, opt-out behavior and hash parity. Source-only checkout without the v63 artifact bundle cannot run this integration test.

[Machine proof](BLACK_ENGINE_BE002_STARTUP_PROOF.json) | [Cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)
