# Temporal rendering: a debugging playbook

A temporal filter typically reprojects prior samples using motion, checks whether history describes the same surface, and blends valid history with the current noisy sample. Clipping history toward a current neighborhood can reduce stale color but can also remove legitimate detail. Fix corrupted inputs before tuning blend weights.

## Define the motion vector contract

Record direction (current→previous or previous→current), units (UV, pixels, or NDC), resolution, and whether jitter is included. Given current pixel center (60, 30) and previous center (56, 30), a current-to-previous vector in pixels is (−4, 0); the reverse direction has the opposite sign. A vector at render resolution is not automatically suitable at display resolution.

| Repro scene | Intended observation | First suspect if wrong |
|---|---|---|
| Static camera with subpixel jitter | Geometry stable; sample positions change | Jitter applied twice or history sampled in inconsistent coordinates |
| Moving checkerboard | Pattern follows its surface | Vector sign, units, or velocity from static transform |
| Foreground moving off a wall | Newly visible wall rejects old foreground history | Depth reprojection or disocclusion logic |
| Camera cut | Prior view discarded | History not reset |
| Animated transparent sprite | Background remains stable under motion | Missing motion/coverage information or overly broad history reuse |

Store synchronized captures of current color, history before blend, depth, velocity, rejection mask, and final output. Compare fixed shutter/exposure first. Test paused scenes, pans, and moving objects as separate cases; some problems only appear at subpixel speeds. Report persistence across frames, not just the worst screenshot.

Reference implementation and input conventions: [AMD FidelityFX temporal super-resolution manual](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-temporal/). See [Temporal reconstruction](Temporal-Reconstruction.md) and [Validation and benchmarks](Validation-and-Benchmarks.md).

See the [native temporal resolve fixture](Temporal-Resolve-Evidence.md) for five scalar checks.

Try a one-row [history rejection lab](Lab-History-Rejection.md) before debugging a native frame.

## Compare against a recorded sequence

In the [V22 motion test](../docs/BLACK_HORIZON_QUALITY_V22_TEMPORAL_VALIDATION.md), the startup and cut controls are frames 0 and 11. Inspect them separately from the moving interval (1–7). A smaller difference from an unfiltered frame measures less change, not necessarily better reconstruction. The [native fixture](../tests/black_horizon_temporal_resolve_gpu_tests.cpp) tests specific failure modes.
