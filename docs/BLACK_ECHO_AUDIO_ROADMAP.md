# Black Echo: audio subsystem roadmap

**Roadmap consolidation (2026-12-30):** [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) is the unified development task inventory. This document retains detailed scope, original IDs and dated evidence; reconcile task status in the Forge. [Bug Towers](PUBLIC_ISSUES.md) remains separate.

Design started 29 December 2026. **Development plan, not a feature-completeness or production-readiness claim.** Black Engine previously tracked spatial audio and environmental acoustics as CORE-8/9 in the master roadmap. The aim is a first-party portable audio subsystem integrated with the scene/editor, not just a sound-player wrapper.

## 30 December 2026 - opt-in endpoint recovery

Bounded Windows default-endpoint reopens preserve mixer/queue state, classify transient HRESULTs and report uncertain delivery and owner block timing. 47,376 local PCM checks, 23 Windows hardware-free contracts and five native endpoint sessions passed. Physical device-loss recovery is simulation-qualified only. [Recovery contract and verification](BLACK_ECHO_ENDPOINT_RECOVERY_2026-12-30.md).

## 30 December 2026 - master output and stream lifecycle

Master gain/slew, coalesced digital mute and single-use continuous stream ownership now extend the existing mixer and WASAPI owner. 46,232 exact CPU checks pass strict GCC, ASan/UBSan, TSan and MSVC; two short shared endpoint sessions drained successfully. [Issue #15 evaluation, benchmark and qualification limits](BLACK_ECHO_NEURO_REUSE_2026-12-30.md).

## 30 December 2026 - classic PCM WAV import

Native bounded RIFF/WAVE tag-1 PCM file/memory decode now feeds the existing mixer through caller-owned or worker-owned float storage. 6,135 exact local checks passed GCC, ASan/UBSan and MSVC Windows CPU-only tests; RF64, codecs, resampling, streaming and editor persistence remain separate. [Implementation and independent Arena review](BLACK_ECHO_WAV_IMPORT_2026-12-30.md).

## Status

Finite/continuous Windows output, bounded game controls, basic spatial stereo,
parameter smoothing, Doppler, CPU geometry-proxy direct-path occlusion,
first-reflection geometry, live voice echo routing/tails, algorithmic late-room reverb, game-side Scene bindings and indoor/outdoor room-zone selection are implemented.
Opt-in bounded default-endpoint recovery is implemented with deterministic simulated failure tests; physical hotplug qualification remains open. Compressed asset decoding/streaming, anti-aliased conversion,
persistent editor authoring/serialization, room portals, Linux/browser device output, HRTF and GPU propagation remain separate milestones.

### Verify the implementation

| Scope | Implementation | CTest name and source |
| --- | --- | --- |
| Portable PCM mixing, spatial controls and reverb | [Mixer](../engine/black_echo.h) and [control queue](../engine/black_echo_control.h) | [black_echo](../tests/black_echo_tests.cpp) |
| Listener, emitter and room bindings | [Scene bridge](../engine/black_echo_scene.h) | [scene](../tests/scene_tests.cpp) |
| Windows output | [WASAPI](../engine/black_echo_wasapi.cpp) | [black_echo_wasapi_contract](../tests/black_echo_wasapi_tests.cpp) |

The Windows contract test runs without a physical playback check. The endpoint commands below require an available device. The numbered sections describe design goals. Dated results describe what each milestone tested at that time.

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

## Native output checkpoint: WASAPI V1

Windows 10/11 shared-mode endpoint playback is available through the
`black_echo_wasapi` library. The synchronous `PlayWasapiV1` function is
intended for the mixer-owner thread; it admits finite streams up to ten
minutes and uses Windows-managed PCM conversion, event-driven buffering,
bounded waits, matched buffer acquisition/release, and COM lifetime management.
It reports exact mixed and submitted frames, buffer size, mix format, event
counts, empty-padding observations, HRESULT and stage-specific errors.
An error during playback does not pretend to roll back already mixed/submitted
frames. No endpoint volume, mute or persistent session settings are modified.

Both native and CPU-only Windows builds passed 2/2 CTests (211 mixer and
9 WASAPI contract checks). The audio device smoke is
explicitly opt-in, not a requirement on hosted machines without a sound device:

```powershell
cmake --build build --config Release --target black_echo_wasapi_tests
ctest --test-dir build -C Release -R "^black_echo(_wasapi_contract)?$" --output-on-failure --no-tests=error
.\build\Release\black_echo_wasapi_tests.exe --device
.\build\Release\black_echo_wasapi_tests.exe --device-44100
```

Actual Windows shared endpoint proof on 29 December 2026:

| Source sample rate | Endpoint mix rate | Mixed/submitted frames | Queue drained |
| --- | --- | --- | --- |
| 48,000 Hz | 48,000 Hz stereo | 24,000 / 24,000 | Yes |
| 44,100 Hz | 48,000 Hz stereo | 22,050 / 22,050 | Yes |

Both short faded diagnostic tones completed with HRESULT 0. The first
observed zero padding once while streaming; the second saw none. This is
not an underrun count, acoustic capture, measured latency or subjective
quality guarantee. No-device is an explicit skip, not a pass. Contract tests
exercise invalid requests without opening an endpoint; Windows CI builds and
runs the contract without sound playback. Microsoft's
[shared-mode rendering guidance](https://learn.microsoft.com/en-us/windows/win32/coreaudio/rendering-a-stream)
and [event-driven initialization rules](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-initialize)
describe the platform API used.

## Continuous output and game-side command queue

`AudioControlV1` is a fixed 128-command single-producer/single-consumer ring
with release/acquire publication, no overwriting when full, and a bounded
32-command consumer batch. Logical game IDs map to generation-checked mixer
handles. Start, gain/pan/loop changes, stop and stop-all are queued; an explicit
sticky shutdown request cannot be blocked by a full queue. Producer-side
`ValidatePcmClipV1` validates the complete immutable PCM view before admission;
the owner-side start uses that token without rescanning samples. Clip memory
must remain alive until the owner joins; the queue is one session and producer
admission is not execution confirmation. Applied/rejected receipts distinguish
actual state changes from queue admission.

Windows `StreamWasapiV1` runs on a caller-owned audio thread until shutdown
or endpoint failure. Controls are applied at PCM block boundaries. On shutdown
it finishes any in-flight packet, stops scheduling, drains the shared queue,
stops all voices and releases the endpoint. A five-second progress/drain
watchdog and at-most 50 ms event polling bound software waiting, not OS/driver
call cancellation. No internal allocation or mutex calls in the queue/control
path; this is not a hard-real-time or measured underrun guarantee.

Both native/CPU-only Windows builds passed 2/2 CTests (371 mixer/control and
10 device-contract checks). Strict GCC exception-disabled, ASan/UBSan and
ThreadSanitizer passed; the two-thread fixture delivered 30,000 ordered commands
with no rejected commands and the final mixer empty. Hosted TSan now requires
the actual Black Echo executable and instrumentation in the mixer and queue.

Opt-in native test: `.\build\Release\black_echo_wasapi_tests.exe --continuous`.
Actual 48 kHz shared device streamed and drained 25,632 mixed/submitted frames,
with three game-thread start/gain-pan/stop commands applied, zero rejected, and
a successful stop. The finite 48 and 44.1 kHz endpoint smoke tests also passed.
No acoustic capture or subjective sound quality claim.

## Positional stereo reference: listener and mono emitters

`PrepareSpatialListenerV1` prepares the normalized right vector once per
listener update in Black Engine's right-handed coordinate system (+Y up,
-Z forward at rest). Arbitrary finite axis magnitudes are accepted; zero,
nearly parallel, or nonfinite axes fail without replacing the prior listener.
`EvaluateSpatialEmitterV1` evaluates distance, signed direction and a
finite-range attenuation curve in double precision before narrowing ordinary
voice gains. Inside the near radius, gain remains at full amplitude and pan
centers continuously when the source crosses the listener. Between near/far,
gain is inverse-distance rolloff multiplied by a smooth finite-range fade; at
the far radius it is exactly zero. Nonfinite coordinates, invalid radii or
parameters are rejected transactionally.

A new opt-in equal-power mono pan law conserves squared channel gain:
L = gain × sqrt((1-pan)/2), R = gain × sqrt((1+pan)/2). The previous
linear-balance law is still the default, with exact legacy test behavior.
Both direct mixer and SPSC queue validate the same parameters; updated
spatial values are ordinary VoiceParamsV1 and can be sent from a game
producer. This basic stereo model represents horizontal direction and
distance, not perceptual front/back/elevation or HRTF. No sample-rate pitch,
gain ramp, occlusion, reflections, room reverb or scene binding is claimed.

Native and CPU-only Windows builds passed 2/2 CTests (4,459 mixer/control/spatial
checks and 10 WASAPI contract checks). Strict GCC exception-disabled, ASan/UBSan
and TSan passed. Tests include 721 azimuth angles with an independent channel
energy oracle, 221 distance samples and exact cutoff, listener rotation,
near-center continuity, extreme finite coordinates, transactional invalid
requests and actual mixer/queue left-right parity. Opt-in diagnostic:
`.\build\Release\black_echo_wasapi_tests.exe --spatial` moved a low-amplitude
mono tone left to right with changing distance on a real Windows shared
endpoint, submitting and draining 55,392 frames with 14 accepted controls,
zero rejected. No acoustic capture or subjective localization/quality claim.

## Playback rate, parameter transitions and Doppler (30 December 2026)

VoiceParamsV1 now supports source playback rate 0.25-4 and integer transition
duration 0-1000 ms, with legacy defaults (1x and immediate updates). Start
uses the initial gains/rate immediately. SetParams ramps channel gains and
playback rate sample by sample, reaches the exact target at the rounded-up
frame count, and does not restart identical targets. Retargeting starts from
the current values. Stop remains immediate. A double source phase and
linear interpolation handle fractional positions, the loop seam, short clips
and the final nonlooping sample. This is a bounded reference pitch shifter by
playback speed, not an anti-aliased resampler, time stretcher or production
click-free DSP guarantee. Clips still require the mixer's nominal sample rate.

Listener and emitter velocities use metres per second. The radial model uses
343 m/s, projects each velocity along the listener-to-emitter direction,
scales by Doppler strength (0 disables), clamps radial speeds to +/-0.75 of
sound speed and clamps the ratio to 0.25-4. Coincident and stationary sources
have neutral pitch. Both controls and spatial outputs use the same validated
voice parameters; optional transition milliseconds can smooth game impulses.
No source velocity inference or scene binding is claimed.

Strict GCC exception-disabled, ASan/UBSan and TSan passed 4,651 numeric/control
checks, including independent fractional and rate-ramp oracles, identical
partitioned output, retargeting, queue propagation, approaching/receding,
co-moving, transverse and bounded extreme velocities. Native and CPU-only
Windows Release each passed 2/2 CTests including 10 WASAPI contract checks.
No new physical endpoint or acoustic-quality measurement in this checkpoint.
The prior spatial commit was recovered from the original D: checkout and
published as 1b30892 after a temporary drive outage; hosted CI is separate.

## Geometry-proxy direct-path acoustics (30 December 2026)

EvaluateAcousticEmitterV1 validates at most 4,096 caller-owned axis-aligned
material volumes and clips the finite listener-emitter segment to each
interior. Positive interior metres accumulate broad-band and extra high-band
loss in dB/metre (each 0-120); amplitude conversion uses exp(-dB * ln(10)/20).
Face tangencies and boxes beyond the listener/source do not contribute.
Coincident endpoints have zero traversed metres. Overlapping boxes are separate
authored layers, not a geometric union. Invalid geometry/materials reject the
entire result transactionally; all boxes are validated even if out of range.
This game-side linear scan has a hard count bound and no allocation.

The mixer consumes an additional validated highFrequencyGain in [0,1] and
smooths it along with gain/pan/pitch. A per-channel one-pole split at nominal
1 kHz, with alpha = 1 - exp(-2*pi*1000/sampleRate), applies relative gain to
the high residual. Dry bypass is exact, with warm filter history and state
reset on voice reuse. The shelf is a simple two-band reference, not measured
material absorption curves or a full acoustic simulator. No scene BVH,
mesh intersection, diffraction, reflections, GPU acceleration or fixed
real-time CPU budget is claimed.

Strict GCC exception-disabled, ASan/UBSan and TSan passed 5,111 synthetic
checks: independent slab-length/dB and filter response calculations, 201
box placements, reversed/end-inside segments, tangent/outside cases,
capacity and invalid-input tests, impulse/DC/Nyquist response, stereo state,
block partition equality and actual queue control delivery. Native and
CPU-only Windows Release passed 2/2 CTests each (10 WASAPI contract checks).
Opt-in .\build\Release\black_echo_wasapi_tests.exe --occlusion exercised
7 obstructed and 6 clear source positions on a real shared Windows endpoint:
52,896 frames submitted/drained, 14 controls applied and zero rejected.
This proves stream completion and parameter delivery, not acoustic capture,
subjective quality, or native Scene integration.

## First-order specular reflection and delay reference (30 December 2026)

EvaluateFirstReflectionsV1 uses a bounded image-source construction over
up to 256 finite axis-aligned planar rectangles. Source and listener must
be on the same side, the bounce point must lie in the authored rectangle,
and the total path must be in audible range. Both finite reflection legs
use the same box transmission/extra-high-band loss as direct occlusion.
Per-surface amplitude reflectivity and high-band loss multiply material
transmission; distance attenuation uses the whole path and equal-power
panning uses the direction of the bounce point. Arrival delay is excess
travel distance relative to the direct arrival, divided by 343 m/s.
Return up to eight earliest audible paths within 250 ms excess delay,
stable by input order for ties, with an explicit eligible count. Invalid
surface/material inputs fail transactionally; no dynamic BVH or mesh
extraction, diffraction, multiple bounces or reflected-path Doppler.

ReflectionDelayV1 is a standalone streaming mono-to-stereo wet-only delay
reference with caller-owned history (ceil(rate/4)+2 floats; 12,002 at 48 kHz).
Fractional taps use linear interpolation and independent high-band states;
mix saturates once after adding all taps. Prepare clears history; SetTaps
validates/replaces the entire bounded set and resets filter state. A block
is at most 4,096 frames, invalid samples and overlapping storage reject
before any mutation, and no allocation occurs inside processing. Live
per-voice reflections, delay/gain crossfades and tail lifetime handling
are not yet integrated with MixerV1. The direct signal must be mixed by
the caller; no room reverberation or full acoustic simulation.

Strict GCC exception-disabled, ASan/UBSan and TSan passed 10,296 synthetic
checks, including exact specular points and travel times, both-leg material
loss, finite-surface rejection, sorted path capacity, geometry-driven
fractional impulse response, exact 250 ms ring wrap, partition parity and
invalid-state preservation. Native and CPU-only Windows each passed
2/2 CTests including the 10 WASAPI contract checks. The opt-in
.\build\Release\black_echo_wasapi_tests.exe --reflection diagnostic rendered
a short geometry-derived stereo PCM clip through the wet delay reference
and played it on an actual shared Windows endpoint: 36,000 frames
submitted/drained, two path delays 64.3825 and 110.933 ms with nonzero
wet energy 0.25554 (sum of squared samples). This verifies reference
processing and playback, not live reflection integration or listening quality.

## Live voice reflection routing and tails (30 December 2026)

MixerV1 optionally binds exclusive caller-owned reflection history through
PrepareReflections while no voices are active. Required floats equal
capacity times (ceil(rate/4)+2); at 48 kHz and 64 voices this is 768,128
floats / 3,072,512 bytes. Prepare detaches history. No history is required
for the exact legacy dry path. With history configured, per-slot written
counts avoid stale reads without clearing a large bank at voice launch.
Input clips and output spans cannot alias the bank. Caller keeps memory
alive until the owner stops using it.

VoiceParamsV1 carries up to eight validated reflection taps, passed
atomically through the ordinary bounded SPSC command queue. The voice
records its emitted sample before direct attenuation, with a mono average
for stereo emission, applies fractional reflection delay and independent
high-band filtering, and accumulates wet plus dry before the final clip.
Adding/removing/updating indexed taps ramps delay, gains and high-band
coefficients over the requested frame count (new tap gain starts at zero;
removed taps ramp to zero). Identical target updates do not restart ramps.
Changing tap delay interpolates the read position rather than crossfading
two full delay banks; callers should supply consistent slot ordering.
This is not phase-continuous room simulation or arbitrary path-identity
tracking.

Natural completion and explicit Release stop dry emission and drain up to
the maximum current/target echo delay plus a 20 ms one-pole decay guard
and one sample. Release keeps the handle/logical ID active until the tail
ends; parameter changes during drain are rejected. Stop/StopAll remain
immediate and drop tails. The drain guard intentionally truncates negligible
filter residue; stream termination still uses the explicit stream-stop contract.
Rendering and control remain allocation-free and bounded; no hard real-time
budget claim.

12,576 synthetic checks passed strict GCC exception-disabled, ASan/UBSan
and TSan: stale history rejection, alias rejection, fractional impulses,
exact max-delay tail, stereo dry/mono-wet separation, live tap transitions,
block partition equality, independent voices and queued release/ID reuse.
Both native and CPU-only Windows Release passed 2/2 CTests (10 no-device
WASAPI contracts). Opt-in .\build\Release\black_echo_wasapi_tests.exe
--live-reflection applied six geometry-derived start/update commands plus
release, submitted/drained 49,632 frames on a real shared endpoint with
7 applied / 0 rejected controls. This proves live route/endpoint completion,
not acoustic measurement, subjective quality or automatic Scene ECS binding.

## Late-room reverberation and Scene bridge (30 December 2026)

RoomReverbV1 is a four-delay algorithmic feedback-delay network with
mutually coprime odd lengths near 29.7, 37.1, 41.1 and 43.7 ms. The
orthonormal Hadamard matrix mixes feedback, with per-line gain
exp(-ln(1000) * delaySeconds / nominalDecaySeconds), a one-pole high-band
shelf and orthonormal stereo readout. The nominal low-band T60 range is
0.1-8 seconds; this is a stable algorithmic decay model, not measured
physical room acoustics. Wet gain and high-band gain range 0-1. Delay
storage is caller-owned (7,280 floats / 29,120 bytes at 48 kHz), no
allocations or locks in the sample loop. History reads are guarded against
stale cells; reset drops the tail without clearing the whole bank.
Parameter changes smoothly ramp existing wet gain and feedback coefficients
at sample cadence; repeated target updates do not restart ramps. The
bounded tail is guarded by twice the nominal decay plus the longest delay;
no new dry voice is required for a room tail to render.

MixerV1 optionally binds the room bank while no voices are active.
VoiceParamsV1::reverbSend is an independently ramped [0,1] post-direct
gain/filter mono send, default zero. The room bus is bounded to normalized
PCM before the network, and wet plus dry/reflections are saturated once.
Bank overlap with input/output PCM or reflection history is rejected.
Unprepared nonzero sends reject explicitly; default dry operation remains
unchanged. StopAll/Prepare discard room history; an individual voice Stop
cannot separate its already mixed contribution from the shared room tail.
AudioControlV1::TrySetRoomReverb carries presets across the same bounded
SPSC owner queue. This is not a hard-real-time performance claim.

The optional [Scene adapter](../engine/black_echo_scene.h) binds actual
Scene entity generations and scene identity to listener/emitter transforms.
Game-side snapshots accept up to 256 explicit local material boxes, with
optional mesh-local AABB preparation (up to 1,048,576 non-skinned vertices).
Structure, transform and mesh revisions reject stale snapshots; a different
Scene identity is rejected. Direct finite-segment material attenuation,
finite first reflections, panning/playback parameters and room send become
one ordinary VoiceParamsV1 result. Conservative transformed box occlusion
is supported; authored reflective faces require exact axis-aligned signed
scales/permutations, never invented planes for arbitrary rotations.
No automatic render-mesh triangle propagation or skinned proxy tracking.
The room selector accepts up to 64 authored axis-aligned room volumes,
chooses highest priority then smallest volume then stable input order,
and uses an explicit outdoor preset when no room contains the listener.
Queue that preset for smooth transitions; no room/portal transmission or
persistent editor serialization yet. Scene access and queries stay on the
game side, not the audio callback.

Verification: 45,537 synthetic PCM checks passed strict GCC exception-disabled,
ASan/UBSan with leak detection, and GCC ThreadSanitizer. Native and CPU-only
Windows Release each passed 3/3 CTests: black_echo, 10 WASAPI contract
checks and the actual Scene acoustic binding/room-selection suite. Impulse
onset at the independent 239-frame 8 kHz delay, exact first arrival amplitude,
energy decay, high-band absorption, partition equivalence, transition
idempotence, maximum decay boundedness, stale-state/alias rejection and
live queued controls passed. The opt-in
` .\build\Release\black_echo_wasapi_tests.exe --room-reverb `
test rendered/submitted/drained 48,000 frames on the actual shared Windows
endpoint; room tail ended, 7,280 storage floats and no endpoint error.
This is algorithmic numeric and endpoint-completion evidence, not an
acoustic capture, HRTF, subjective sound quality or full-engine FPS claim.
