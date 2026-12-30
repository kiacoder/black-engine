# Black Echo: bounded endpoint recovery — 30 December 2026

Follow-up to [issue #15's engineering evaluation](BLACK_ECHO_NEURO_REUSE_2026-12-30.md). The existing native Windows stream remains single-attempt by default. The new `StreamWasapiRecoveringV1` is an explicit opt-in; it adds no external dependencies and changes neither system audio settings nor the default endpoint selection policy.

## Contract

- One claimed queue and owner thread retain the same prepared mixer, logical voice handles, accumulated cursors, controls, master gain/mute and acoustic history across endpoint reopens. After the failed attempt releases its COM interfaces and event, the next attempt obtains the current default render endpoint.
- Default three reopens, configurable from zero to eight, with a bounded 0–5,000 ms delay (default 100 ms). Missing default endpoint, endpoint invalidation, resource invalidation and audio service unavailability qualify at documented endpoint-operation stages. Invalid requests, DSP failures, watchdog timeouts and unrelated errors do not retry.
- The owner publishes Recovering while disconnected. Producer controls remain bounded; cancellation is checked during backoff at intervals of at most 10 ms in requested sleep duration. OS/driver calls and scheduler delays are not hard-cancellable.
- The mixer does not advance through disconnected wall time, and frames already mixed are never replayed. A discontinuity is possible. Last failure stage/HRESULT and aggregate mixed/submitted frame and command counts survive retry. Failed-attempt mixed-frame count is an upper bound on uncertain delivery, not a measured loss count.
- Retry exhaustion, fatal failure or user stop ends the claimed session, stops voices and rejects new controls. Invalid options and duplicate ownership are rejected before touching the mixer. A normal stop on the final endpoint drains that endpoint, not previously lost ones.
- Per-attempt telemetry distinguishes a successful reported latency value from an unavailable query. Successful rendered blocks count, maximum owner-block time (command application plus PCM render; excludes driver I/O/copy) and count over nominal block duration are available. Empty padding observations remain diagnostic, not measured underruns. No hard-real-time or acoustic latency guarantee.

See [public interface](../engine/black_echo_wasapi.h), [shared owner policy](../engine/black_echo_wasapi_recovery.h), [native endpoint](../engine/black_echo_wasapi.cpp) and [control state](../engine/black_echo_control.h).

## Verification

- 47,376 synthetic CPU checks passed strict GCC Release, ASan/UBSan, TSan and MSVC Release. Deterministic simulated endpoint failure preserves cursor continuity from the next sample, applies queued gain once, preserves command receipts, stops on cancellation/nonretryable failure, rejects duplicate owners and exhausts exactly the configured retry budget. 140 simulated failed lifecycle sequences cover all budgets 0–8.
- 23 Windows hardware-free WASAPI contract checks passed, including actual HRESULT classification and pre-cancelled recovery. Windows CPU-only CTest audio gate passed 3/3 (mixer, WAV, WASAPI contract).
- Opt-in `black_echo_wasapi_tests --recovering` used the real shared Windows render endpoint for two fresh sessions, each 19,296 submitted/mixed frames, 5 applied / 0 rejected controls, 39 rendered blocks and successful drain, one attempt and zero failures. Maximum owner block observed 32,200 ns and 26,200 ns respectively; zero over-budget blocks and empty-padding observations.
- Legacy `--output-controls` also passed two sessions of 19,296 frames, 39 blocks each, maximum owner block 32,700 and 24,100 ns; zero over-budget blocks and empty-padding observations. `--device-44100` accepted/drained 22,050 44.1 kHz source frames through the 48 kHz shared mix endpoint. Total across these five endpoint sessions: 99,234 submitted frames.
- The endpoint latency query succeeded but reported zero; this does not establish zero end-to-end latency. Playback results are submission/drain evidence, not acoustic capture. MSBuild temporary build-directory/dependency-stamp warnings did not prevent successful build/test.

## Follow-up: native injected invalidation and manual physical test

The opt-in `--native-reopen-injected` regression starts a real muted WASAPI endpoint, injects one device-invalidated HRESULT immediately after Start, releases the attempt's actual COM resources, then reopens the default endpoint through the unchanged recovery policy. It never changes device settings. All five local runs completed two attempts, one explicitly injected failure, successful second-endpoint drain, three applied/zero rejected controls, and a finished session. Across the five runs 51,360 frames were mixed/submitted; 5,280 mixed frames belonged to failed attempts (uncertain delivery, not measured drops). The CPU audio CTests again passed 3/3 and the synthetic mixer passed 47,376 checks. The injected HRESULT is labelled in the result; this is real endpoint reopening after a simulated failure, **not** a physically disconnected device or an acoustic measurement.

For physical qualification, run `black_echo_wasapi_tests --physical-reopen` on Windows with a removable active default audio endpoint, wait for the ready message, unplug/reconnect within eight seconds, and retain the printed attempt/failure/drain evidence. The test keeps output muted, never disables devices itself, and returns skip 77 if no actual invalidation is observed. This manual test has not yet been performed.

## Remaining qualification

Physical device removal/reappearance or driver/service failure while streaming has not been induced. The recovery path is simulation-qualified, and successful native playback through the opt-in wrapper is device-qualified; these are different evidence. Actual hotplug recovery, measured acoustic latency and underrun counts, additional platform sinks and production real-time qualification remain open. No GPU operation was required for this CPU/audio-device feature.
