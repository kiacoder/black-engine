# Black Echo: spatial audio and environmental acoustics

[Engineering roadmap and dated verification](../docs/BLACK_ECHO_AUDIO_ROADMAP.md) | [mixer API](../engine/black_echo.h) | [game-side control queue](../engine/black_echo_control.h) | [Scene bridge](../engine/black_echo_scene.h)

Black Echo has locally qualified classic integer PCM WAV file/memory import ([evidence](../docs/BLACK_ECHO_WAV_IMPORT_2026-12-30.md)), a portable CPU reference mixer, native Windows finite and continuous WASAPI playback, equal-power stereo positioning, velocity/Doppler, material-box direct occlusion, up to eight first-reflection taps per voice, and a shared four-delay late-room reverb bus. These are bounded first-party reference features, not universal physical acoustics.

Master output gain, sample-based ramps, coalesced digital mute and explicit continuous-stream ownership are also available. [Output control and lifecycle verification](../docs/BLACK_ECHO_NEURO_REUSE_2026-12-30.md). A digital mute cannot retract frames already sent to hardware.

Opt-in Windows endpoint recovery now preserves mixer state across bounded retries, with explicit failure reporting and block-timing diagnostics. [Recovery contract](../docs/BLACK_ECHO_ENDPOINT_RECOVERY_2026-12-30.md). Actual physical disconnection/reconnection is not yet qualified.

## Live environmental audio

1. Prepare MixerV1, optionally bind caller-owned reflection history and room reverb storage, then validate immutable PCM clips.
2. On the game thread, bind listener and emitter to actual Scene entity identities and author local acoustic boxes/materials and optional reflective faces. Build a current scene snapshot.
3. Evaluate the listener-relative direct path and first reflections with EvaluateBoundSceneAudioV1; this emits ordinary VoiceParamsV1 with a per-voice room send.
4. Choose an authored room preset with SelectSceneAudioRoomV1, send it through TrySetRoomReverb, and publish voice start/update commands through AudioControlV1. The audio owner consumes commands between blocks.
5. Keep clip/proxy lifetimes explicit; stale Scene snapshots reject instead of silently using removed entities. Room and reflection histories continue independently within their documented tail bounds.

The scene adapter is a game-side API; it is not automatic editor authoring, component serialization or full triangle-based propagation. Rotated boxes may be conservative occluders; reflective surfaces must be axis-aligned. Multi-bounce ray propagation, HRTF, asset decoding/streaming, Linux/browser device output and GPU acceleration remain planned. See the roadmap for exact test scopes and opt-in endpoint commands.
