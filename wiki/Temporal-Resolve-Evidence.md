# Temporal resolve evidence: five cases for history validity

[Native D32 and HDR fixture](../tests/black_horizon_temporal_resolve_gpu_tests.cpp) · [General temporal debugging playbook](Temporal-Debugging-Playbook.md).

A temporal resolve has two separable jobs: select valid history, then blend it. A known constant input makes the second job measurable without hiding it behind noise. In the native fixture, distinct HDR colors and separate current/previous depth surfaces make it possible to assert the center pixel for each case.

| Case | Expected behavior |
|---|---|
| History disabled | Return current sample. |
| Valid history | Blend current sample at 0.2 with history at 0.8. |
| Depth disocclusion | Reject previous history and return current sample. |
| History reprojection offscreen | Reject previous history rather than sample clamped screen-edge color. |
| Excessive history brightness | Clamp history to the fixture's allowed value (8.5/16), then blend. |

The fixture compares the rendered sample to a computed reference within 0.002. This is useful because a symmetric blend or a swapped weight can look acceptable in a moving shot yet fail the reference immediately. It is not a universal threshold or evidence that arbitrary animated geometry, exposure changes or transparent particles have correct velocity.

**Fresh rerun:** The valid-history case printed 0.493652 versus 0.49375 expected; the clamp case printed 0.518555 versus 0.51875 expected. The three rejection/disabled cases each returned 0.46875, matching the expected current value. These are sample outputs, not frame-wide error bounds.

**Next experiment:** Add a motion trace with known changing subpixel coverage. Save separate current color, history, depth and rejection mask, and show both false rejection and false acceptance. Do not trade moving ghosts for static flicker without recording both. [FidelityFX temporal reference](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/super-resolution-temporal/) · [PSSR research guide](PSSR-Research-Guide.md).
