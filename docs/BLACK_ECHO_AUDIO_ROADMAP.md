# Black Echo: audio subsystem roadmap

Design started 29 December 2026. **Development plan, not a feature-completeness or production-readiness claim.** Black Engine previously tracked spatial audio and environmental acoustics as CORE-8/9 in the master roadmap. The aim is a first-party portable audio subsystem integrated with the scene/editor, not just a sound-player wrapper.

## 1. Portable mixer and offline reference

- Fixed-capacity voice storage; immutable PCM assets, explicit ownership and lifetime.
- Float stereo block mixing, gain and pan, loop and stop, deterministic block boundaries and bounded work; support zero-input silence.
- Separate game/editor control from the real-time renderer; no blocking allocations, locks, logging or device calls in the render callback.
- Explicit sample rate, channel layout, parameter validation and output policy. Test synthetic numeric signals, not copyrighted recordings.
- Real-time device abstraction is separate: WASAPI on Windows, a native Linux backend, and browser AudioWorklet. The CPU reference remains testable without headphones or sound hardware.

## 2. Playback and sound design

- Device negotiation, clock/latency telemetry, buffering, underrun counters, pause and recovery.
- Streaming/decoding on workers; WAV, then optional Ogg/FLAC with license review. Resampling and pitch, smooth control ramps, per-bus gain, filters and limiter.
- Stable scene sound-source IDs, asset references, playback settings and persistent project serialization. Scene transport and undo/redo never mutate live callback state directly.

## 3. Three-dimensional audio

- Listener transform and velocity, emitter transforms and velocity, distance and directional attenuation, Doppler with bounded parameters.
- Equal-power stereo reference, then documented HRTF dataset/license and binaural convolution; speaker layouts and headphone tests.
- Update control state at scene cadence, interpolate audio parameters at sample cadence. No discontinuous clicks when moving sources or listener.

## 4. Geometry-aware sound propagation

- Start with CPU occlusion ray queries over a separate lightweight proxy of scene geometry. Define absorption/transmission coefficients by frequency band; smoothly interpolate direct-path gain/filter.
- Early reflection paths with bounded bounce count, arrival delays and energy. CPU reference tests against simple rooms and walls; optional GPU ray batch only when it preserves reference correctness.
- Late reverberation with stable decay, energy bounds and explicit environmental transitions. Room/portal partition and cached acoustic results for scalable worlds.
- Separate acoustic query cadence from frame rate and sample-rate mixing: worker prepares results, callback consumes a bounded immutable snapshot. GPU is an optional accelerator for propagation, not a dependency for basic playback.

## 5. Native editor and qualification

- Optional audio emitters, listener preview, waveform, buses, materials, room/portal and propagation debug views. Save and reopen project settings, undo/redo controls, and headless simulation.
- CI: exact numeric mixer tests, randomized ordinary block partitions, sanitizer runs, deterministic spatial fixtures, impulse-response energy/delay comparison, per-platform device smoke only where available.
- Measure real-time CPU budget, dropout count, latency, memory, voice count, and acoustic query throughput separately. No subjective sound-quality or GPU performance claim until measured.

## Initial implementation: Black Echo V1

The portable `black_echo` static library provides `black::echo::MixerV1`.
Supported input is normalized finite float PCM, mono or interleaved stereo,
8–192 kHz at the mixer's rate, with up to 64 fixed-capacity voices,
4,096 frames per output block, and 16,777,216 frames per clip. Voice control
has generation-safe handles scoped to its issuing mixer; start, stop, looping,
gain and linear pan are available. Rendering overwrites stereo PCM, accumulates
in deterministic slot order using double intermediates, saturates once after
mixing, and emits silence after the last voice finishes. Invalid block requests
do not modify output or advance active voices.

The owner serializes all operations; clips are caller-owned, immutable and
must outlive all active voices using them. Render has no allocation or lock
calls. This is not a concurrent callback/control bridge nor an audio device.
The bounded mixer has 211 synthetic PCM checks; standalone strict GCC (including
exception-disabled compilation), ASan/UBSan with leak detection and native
and CPU-only Windows CTest passed.
Native and portable build targets and explicit CPU, sanitizer and architecture
CI gates include the test; hosted evidence must be verified separately.

## Status

Only scoped tested features may move from planned to implemented. Spatial sound, HRTF, device playback, reverberation, acoustic reflection and GPU propagation require their own milestones.
