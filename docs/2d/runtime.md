# Black Engine 2D runtime foundation

B-013 through B-018 provide CPU-side simulation primitives independent of platform and GPU.

- Scene2D: scene-local generational handles, stale-handle rejection, slot reuse and generation retirement. Parent links reject cycles; world transforms compose ancestors iteratively. Destroying a parent detaches its direct children and retains their local transforms, not world transforms. Scene lookup is constant-time; creation and destruction scan slots, and world transforms walk ancestors. No ECS storage, serialization, transform cache or cross-scene handle validation.
- FixedStep2D: caller-driven elapsed time, capped catch-up work, reported discarded seconds, normalized interpolation phase. Uses floating-point timing; not a lockstep network determinism guarantee. Caller executes the returned number of simulation steps. `try_configure(step, max_steps)` resets only on valid configuration; `try_advance(elapsed, out)` returns false for invalid deltas without changing phase or output. Both are `noexcept`; the default clock is valid, and exception-enabled builds retain the legacy throwing constructor and `advance` wrapper. The Win32 physics workbench uses the checked frame path. This is a clock-header contract, not an exception-free claim for all 2D systems.
- InputSnapshot2D: 256 caller-mapped button IDs, down/pressed/released state, repeat suppression, both edges in one frame, accumulated pointer delta, focus-loss release and pointer reacquisition. Call begin_frame before feeding events. Native event adapters remain separate.
- AnimationPlayer2D: owns a timeline, supports play/pause/restart/seek, loop and once playback, bounded loop phase and terminal once state. Seek preserves paused state and once-mode completion stops playback. No automatic scene binding.
- Runtime tests join the existing foundation and pipeline suites. All are standalone and CPU-only.

No application loop, scene-to-render bridge, GPU backend, physics or native input implementation is claimed by this batch.
