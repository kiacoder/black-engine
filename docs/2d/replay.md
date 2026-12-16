# Reference replay and frontend contract

B-043 through B-048: bounded 60 Hz direction-only input trace, canonical ASCII BE2D-1 encoding, strict parser, replay, frame export CLI, regression evidence and frontend feasibility.

Each record is a positive tick count followed by a space and a mask 0–15, then LF; bits 0/1/2/3 are left/right/up/down. Total ticks cannot exceed 36,000; adjacent equivalent runs coalesce. No arbitrary commands, pointer data, wall-clock timestamps or engine serialization. Replay targets a fresh reference game for reproducible results; this is not general network lockstep.

Run black_2d_replay - output.ppm for the built-in winning trace, or supply a trace filename instead of -. The final frame is RGB PPM, with no alpha channel.

## Interactive frontend feasibility (proposal, not implementation)

The reference game already exposes advance(elapsed,input) and render(). A native frontend can collect four mapped key states, call begin_frame before feeding events, release keys on focus loss, advance once per frame using monotonic elapsed seconds, then present the returned 160x96 RGBA8 buffer scaled with nearest sampling. A host should cap presentation rate, handle resize/close, and preserve aspect ratio. A software blit is sufficient for an initial interactive smoke test; the platform adapter and window ownership require Agent A's coordination. No native window code or GPU submission was added in this batch. Recording at simulation-tick granularity needs a tick callback if multiple steps consume different input snapshots; the current trace captures explicit per-tick masks, not automatic live recording.
