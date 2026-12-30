# Black Echo output controls and stream lifecycle — 30 December 2026

[GitHub proposal #15](https://github.com/kiacoder/black-engine/issues/15) requests evaluation of reusable audio primitives. The review considered the specified revision, 70954bd22cb114e9e90c1a4a16ebf91f67378f32. No reusable source license was established; no source, assets or application-specific policy from that project were incorporated. Black Engine independently extends its existing audio implementation.

## Decision and implementation

- Keep the existing validated, bounded, partition-deterministic PCM mixer, voice ramps, spatial acoustics and shared-mode WASAPI ownership. A second mixer would duplicate functionality.
- Master gain is bounded to [0,1] and applied to the combined dry/wet signal before final saturation. Frame-based transitions are bounded to 1,000 ms and continue through silence.
- Immediate digital mute clears the next rendered stereo block without stopping voices, changing OS volume or freezing reflection/reverb history. Unmute can ramp from zero to the desired target. Already submitted device audio cannot be recalled.
- Game-thread gain uses the existing bounded FIFO; latest mute intent uses a separate coalescing atomic mailbox, consumed after FIFO updates even when that FIFO is full. Acceptance denotes admission, not execution; repeated intents may coalesce.
- Continuous WASAPI ownership now has a single-use Unclaimed/Starting/Running/Finished session contract. Duplicate starts and reusing a finished queue are rejected; terminal paths publish stop and completion and release active voices. Start a new session with a fresh control object after the previous owner joins.
- Cancellation observed before endpoint start prevents starting playback, resets any initial queued frames and verifies zero padding. Calls already executing inside the driver cannot be interrupted. Existing COM RAII and HRESULT stage reporting are retained.
- Source clip memory stays caller-owned and immutable until the consumer has finished. No clinical, hearing-protection, hard-real-time or subjective quality guarantee is made.

See [mixer API](../engine/black_echo.h), [control API](../engine/black_echo_control.h), [WASAPI owner](../engine/black_echo_wasapi.cpp), [CPU tests](../tests/black_echo_tests.cpp) and [Windows tests](../tests/black_echo_wasapi_tests.cpp).

## Local verification

Strict GCC Release, ASan/UBSan and TSan each passed 46,232 synthetic PCM checks; MSVC Release passed the same checks. Windows CPU-only CTest audio gate passed 3/3 including WAV and WASAPI contracts. Tests cover invalid controls, exact block partitioning, master headroom and mute including wet tails, full FIFO, concurrent mailbox updates (4,000 producer toggles), 140 simulated owner lifecycle cycles and invalid/pre-cancelled/duplicate session contracts.

Opt-in native Windows `black_echo_wasapi_tests --output-controls` passed twice on fresh shared-mode endpoint sessions (19,296 submitted and mixed frames per session; 38,592 total). Each accepted five applied commands, zero rejected, drained and finished; buffer capacity 1,056 frames, zero empty-padding observations. The API reported latency as zero, so this is not a measured zero-latency claim. This is actual device submission/draining, not a microphone or subjective audible-quality measurement. MSBuild reported temporary-output and dependency-stamp warnings; the build completed. The first WSL benchmark invocation failed due to shell quoting; the corrected run below passed.

## Scoped CPU benchmark

[Standalone benchmark source](../tools/benchmark/black_echo_output_bench.cpp), GCC C++23 -O2 on the same local WSL machine; 64 looping mono voices, 48 kHz, 256-frame stereo blocks, 128 warmup and 1,024 measured blocks per run, dry mix only. Timing excludes output hashing and master command setup. Five alternating baseline/current unity pairs compare against public commit a8de654. Median of run percentiles in microseconds:

| Mode | p50 | p95 | p99 |
| --- | ---: | ---: | ---: |
| Baseline unity | 93.999 | 111.125 | 164.817 |
| Current unity | 93.359 | 116.281 | 191.953 |
| Current static gain (single run) | 92.823 | 113.767 | 185.757 |
| Current muted (single run) | 95.640 | 107.775 | 122.246 |
| Current alternating gain ramp (single run) | 100.122 | 127.563 | 164.430 |

Unity output hashes matched across all ten runs (d7e8198217c22325); the timing variation, particularly tail percentiles, does not establish a speedup or a hard real-time deadline. No physical GPU work was involved. Reproduce current modes with `g++ -std=c++23 -O2 -Iengine engine/black_echo.cpp tools/benchmark/black_echo_output_bench.cpp -o echo-bench`, then run with unity, gain, mute or ramp. For the baseline build, extract the public baseline mixer header/source and compile the same benchmark with that include directory and -DBLACK_ECHO_BENCH_LEGACY.

## Remaining qualification

Physical device removal/failure during active playback, verified recovery/hotplug, measured acoustic output and end-to-end latency/underruns, and other platform sinks remain open. No new sink abstraction, HRTF, editor persistence, codec, or sensory policy is claimed. These belong to the existing [Black Echo roadmap](BLACK_ECHO_AUDIO_ROADMAP.md) and [Black Forge](BLACK_FORGE_TASK_ROADMAP.md). The reuse decision does not close those tasks.
