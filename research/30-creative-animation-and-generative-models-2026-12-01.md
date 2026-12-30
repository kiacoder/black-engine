# Creative systems: exact timeline semantics, constrained motion and generator deployment

Date: 2026-12-01. Source-linked research and original implementation proposals; no models installed, external inference performed or assets generated.

## 1. Black Cinema and interchange

[OpenUSD time and animated values](https://openusd.org/release/user_guides/time_and_animated_values.html) explains time samples. [USD Value Clips](https://openusd.org/release/api/_usd__page__value_clips.html) describe how metadata sequences time-varying attributes across layers. These release links may advance beyond the original 26.11 review. [OpenTimelineIO](https://opentimelineio.readthedocs.io/en/latest/index.html) covers editorial interchange. [glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) is suited to runtime clip/skeleton/mesh interchange. Keep Black Cinema native timeline independent of all three; adapters are versioned optional modules. USD composition, OTIO editorial timing and engine animation semantics are not interchangeable.

Concrete runtime rules: signed integer ticks, rational frame rate, half-open section ranges, stable track IDs, documented extrapolation and gap policy. Sorted nonoverlapping section lookup by binary search; overlaps use explicit priority and blend. Pure seek evaluation returns state, while events are emitted only by a separate traversal of the previous and current playback times. Negative time and reverse playback need explicit event rules. Nested sequences map local to parent time with rational rate and offset; detect graph cycles and bound depth. Timeline evaluation must use asset revision and clip hash. Cache only immutable derived results; changing a track invalidates dependent evaluations.

Second-wave CPU reference: 150 nonoverlapping sections with random gaps, 20,000 random seeks compared to linear search, zero mismatches. Separately 12,000 quaternion interpolation cases with sign reversal and endpoint checks; max unit norm error 4.44e-16. These tests are scalar references, not an implemented sequence player.

Proposed test progression: scalar property and transform; camera cuts; nested time remapping; additive layers; morph and skeletal track; event traversal; external audio clock; deterministic offline render. Render export records frame index, rational time, shutter samples, history reset and artifact hash. Quantized or compressed keys require bounded transform error. Separate rotation from translation/scale, normalize quaternions, handle antipodal sign, avoid Euler discontinuity. For weighted Bezier time handles, solve monotonic time parameter before evaluating value; disallow non-monotonic time curves or define branch policy.

## 2. Emerging motion technology

- [ARDY](https://research.nvidia.com/labs/sil/projects/ardy/), SIGGRAPH 2026: author overview describes interactive diffusion-driven human motion with trajectory and joint constraints. Interesting for editable animation drafting and locomotion, not a replacement for a deterministic rig.
- [MotionBricks](https://doi.org/10.1145/3811334), July 2026: modular latent motion and control primitives for scalable motion generation. Review full methods before choosing architecture.
- [Generating Detailed Character Motion from Blocking Poses](https://purvigoel.github.io/generative-motion-detailing/), SIGGRAPH Asia 2025: sparse rough animation poses as conditioning for detailed motion. This aligns with Black Cinema keyframe editing; preserve authored anchors and allow users to reject individual generated intervals.

Adapter proposal: request includes model/version, skeleton schema and joint map, exact output timebase, root trajectory, fixed keyframes, joint limits, foot contact regions, style prompt where permitted, seed and latency/VRAM cap. Output is a clip, confidence metadata, unsupported joints, constraints error and provenance. Never edit the original track in place. Offline clip output is default; interactive inference requires measured deadline compliance and authored fallback. Evaluate root trajectory deviation, end-effector distance, contact penetration, foot slide, continuity, frame time, peak memory and replay stability. AI timing is nondeterministic unless independently verified; bake accepted output into versioned asset.

## 3. Generated 3D objects and PBR textures

[Microsoft TRELLIS.2](https://github.com/microsoft/TRELLIS.2) describes a 4B-parameter image-to-3D generator with sparse structured representation and PBR material outputs; its stated runtime measurements use H100 hardware. Core licensing is MIT according to the README, but dependencies have separate terms. [SymTRELLIS](https://arxiv.org/abs/2606.04108), June 2026 preprint, investigates symmetry-constrained voxel latents. This is useful for generated furniture and equipment, but not a proof of topology, exact dimensions or fit.

A 4B parameter model at 16 bits/parameter needs approximately 8 GB just for weights (decimal), before activation, framework, mesh extraction, textures and renderer memory. The RTX 4060 Laptop has approximately 8 GiB total VRAM. Do not assume simultaneous local execution with the renderer; even weight residency leaves little headroom. Prefer parametric code-first geometry for dimension-critical props. Evaluate external generation only with explicit data-transfer authorization and rights review. A quantized model is a distinct candidate requiring quality and memory evidence. No model download or dependency installation in this research batch.

Use learned outputs as drafts: verify source rights, file type and bytes, inspect mesh/texture sizes, finite vertices, index bounds, seams, topology, normals, alpha and physically meaningful channel values. Confirm intended units and pivot, generate collision proxy, validate support/clearance, check multi-view and relighting against original. Quarantine failures; no auto-promotion. Distinguish open surfaces intended for leaves/cloth from erroneous holes in closed solids. Do not run scripts supplied by generated assets. For symmetrical machinery, compare parametric symmetry with inferred shape, preserve exact attachment points.

## 4. AI agent workflow acceptance

Connect generation to typed recipes and Black Cinema rather than model-specific UI. Request revisions with stable object IDs and preconditions. Preview operations in a separate sandbox scene; import only validated artifacts, record license/version and hashes. Use mocked providers for deterministic integration tests. Model outputs are untrusted; permission checks remain in host. Benchmark local/offline, remote authorized and deterministic procedural paths separately. Consent and provenance are required for face/voice/reference motion data; do not infer identity or transfer raw user media automatically.

First showcase: code-generated robot arm with named joints, artist-authored 3D camera move, animated 2D face panel and optional generated motion draft; validate bounds, transforms, contacts, exact time mapping, render frames and rollback. This exercises CINE, ANIM, PROC, AIM, D2 and A2 without requiring editor completion.

## Distinguish playback from editorial interchange

Inspect the [animation runtime](../engine/animation_runtime.h) for engine playback and the [glTF motion tests](../tests/gltf_motion_import_tests.cpp) for imported curves. Neither by itself demonstrates nested timeline editing. A useful acceptance test seeks directly to each side of a cut, then plays across it in both directions. Compare evaluated transforms and separately log which events fired.

## Reproduction

Run the [frontier suite](experiments/frontier_reference_spikes.py) with seed 20261202 and compare its output with the [saved results](experiments/frontier_reference_results_2026-12-01.json). The [coverage registry](RESEARCH_COVERAGE_2026-12-01.md#reproduce-the-two-reference-suites) describes the two suites and their different seeds.
