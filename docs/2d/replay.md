# Reference replay and frontend contract

B-043 through B-048: bounded 60 Hz direction-only input trace, canonical ASCII BE2D-1 encoding, strict parser, replay, frame export CLI, regression evidence and frontend feasibility.

Each record is a positive tick count followed by a space and a mask 0–15, then LF; bits 0/1/2/3 are left/right/up/down. Total ticks cannot exceed 36,000; adjacent equivalent runs coalesce. No arbitrary commands, pointer data, wall-clock timestamps or engine serialization. Replay targets a fresh reference game for reproducible results; this is not general network lockstep.

Run black_2d_replay - output.ppm for the built-in winning trace, or supply a trace filename instead of -. The final frame is RGB PPM, with no alpha channel.

## Interactive frontend feasibility (proposal, not implementation)

The reference game already exposes advance(elapsed,input) and render(). A native frontend can collect four mapped key states, call begin_frame before feeding events, release keys on focus loss, advance once per frame using monotonic elapsed seconds, then present the returned 160x96 RGBA8 buffer scaled with nearest sampling. A host should cap presentation rate, handle resize/close, and preserve aspect ratio. A software blit is sufficient for an initial interactive smoke test; the platform adapter and window ownership require Agent A's coordination. No native window code or GPU submission was added in this batch. Use InputRecorder2D::advance to record the exact input consumed by each executed simulation tick. Multiple catch-up ticks consume the same frame snapshot. Dropped wall-clock time is not recorded.

## Live capture and session controls (B-049 through B-054)
ReferenceGame2D::tick advances exactly one simulation step independent of its wall-clock accumulator; advance_observed notifies a noexcept observer after each successful tick. The automatic recorder retains a bounded trace prefix and marks it incomplete if capacity or allocation fails. Start recording with a fresh game for reproducibility. Snapshots expose position bounds, win state, total ticks and first win tick, but do not serialize arbitrary game state.

ReplaySession2D begins paused and supports play, pause, manual step and caller-budgeted advance. Seeking reconstructs a fresh game from the trace start and pauses, publishing the new state only after reconstruction. Out-of-range seeks do not mutate it. The bounded trace limits seek cost; no checkpoint acceleration or automatic real-time playback is provided. A native sample frontend remains subject to team coordination.
