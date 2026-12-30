# BVG V39 - 2026-12-05

Opt-in nested Vulkan queue timestamp scopes reset/classify/prefix/scatter/trace. 3 views x80 native frames, 56 non-readback frames 8..63 each. Main medians ms .002896/.214608/.292144/.047648/2.359296; side .0031/.0957/.2628/.0216/1.7431; close .0030/.1036/.2628/.0214/1.8183. Trace median share ~81–82% of stage sum. Scopes include transitions/scheduling, not exclusive shader time or memory counters. Serial 2304-counter scan identified as avoidable cost. Evidence artifacts/visual_guardian/v39_stage_profile.json. V40 separately compares instrumented and uninstrumented same-build capture results. No default changes.

## Reading the profile

For each view, divide the trace median by the sum of the five stage medians. Recalculation from the local stage summary gives **80.89% main, 81.98% side and 82.31% close**. This describes the relative size of the stage medians, not the median of frame-by-frame percentages. The 56-frame window excludes readbacks.
