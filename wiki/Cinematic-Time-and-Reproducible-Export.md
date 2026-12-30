# Cinematic time and reproducible export

**Worked research reference:** [Camera blocking and native capture](Camera-Blocking-and-Native-Capture.md).

A timeline has at least three clocks: editorial frames, simulation ticks and audio samples. Drift appears when an approximation is used as the timebase. For a display rate of 30000/1001 fps, zero-based frame n begins at n × 1001/30000 seconds. Thus 30,000 frames span exactly 1,001 seconds, not 1,000. At 48 kHz, multiplying that duration by sample rate gives 48,048,000 samples before any edit offsets.

## Evaluate and dispatch separately

Keep clips in half-open ranges [start, end), so two adjacent camera sections agree at a cut. Pure evaluation can answer “what pose and camera apply at position t?” in any order. Playback events, which may have side effects such as sounds, should have separate rules for forward playback, loop and seek. Do not trigger one-shot state changes just because an editor scrubs a clip. Stateful simulation may require a repeatable checkpoint/bake rather than evaluating frames out of order.

## An export fixture before a feature promise

Use two cameras, a rotating object, a visible intensity ramp and a click precisely on the cut. For each frame store scene, dependency hashes, camera ID, sample seed and expected frame time. Render twice: once straight through and again in a shuffled order if the scene is purely evaluable. Compare camera changes and check audio against sample positions. Reset render history at camera cuts and document the shutter sampling convention. Encode the final video separately; use the intermediate frames for measurements.

This article distills the project's [public Black Cinema proposal](../research/24-black-cinema-animation-2d-2026-12-01.md), not a claim that the whole editor, export pipeline or mocap hardware is implemented. [OpenTimelineIO](https://opentimelineio.readthedocs.io/en/latest/index.html) is useful for editorial interchange but does not evaluate arbitrary rig and scene behavior. See [Animation and assets](Animation-and-Asset-Pipelines.md).

## Sample boundaries at 48 kHz

At 30000/1001 fps, one frame spans 1601.6 audio samples. With a floor convention, compute boundary `b(n) = (n * 48000 * 1001) // 30000` and take samples in `[b(n), b(n+1))`. The first five lengths are 1601, 1602, 1601, 1602 and 1602. They sum to 8008. Rounding each frame independently to 1602 would already put the next boundary two samples late. Apply any edit offset once, using the same clock.
