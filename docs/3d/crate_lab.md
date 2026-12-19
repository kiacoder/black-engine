# Black Engine 3D Crate Lab (H-033)

An isolated Windows prototype and headless 3D baseline. Jolt 5.3.0 is a **reference backend**, not a decision to replace the 2D solver or a production integration. The front end consumes renderer-neutral box poses, never a Jolt type. Jolt steps on one CPU thread at 60 Hz (two collision steps per tick); the Win32 viewer uses CPU geometry and GDI. A GPU viewer is not included.

## Play

- **1:** impact room. Compare **C** (center shove) against **V** (off-center shove) with **R** between trials.
- **2:** release a crate above a ramp and watch it settle on the floor.
- **3:** watch a five-crate stack settle, then knock its top crate.
- **Space / N:** pause and advance exactly one tick while paused.
- **Left / Right:** orbit the room. **Esc** closes it.

## Build and verify

Use a local unmodified checkout of [Jolt v5.3.0](https://github.com/jrouwe/JoltPhysics/releases/tag/v5.3.0), commit `0373ec0dd762e4bc2f6acdb08371ee84fa23c6db`. This lab's standalone CMake does not fetch dependencies and does not change the main Black Engine or 2D build.

```powershell
cmake -S tests/3d -B build-crate -DBLACK_JOLT_SOURCE=D:/path/to/JoltPhysics
cmake --build build-crate --config Release --parallel 1
ctest --test-dir build-crate -C Release --output-on-failure
.\build-crate\Release\black_crate_lab.exe
```

The check uses real impulses, a ramp fall, a sleeping stack, and a 900-tick headless reference measurement. Times are not a dense-scene, GPU, or cross-platform determinism claim. The viewer is a simple orthographic debug view with sorted faces, not a general depth-buffered 3D renderer. Room resets reconstruct the physics world; they do not touch the mature 2D path or replay files. The next comparison needs the same scenes and metrics against another candidate; no competing 3D backend is implemented here.

## First measured baseline

THINKCOCO, Windows Release, single CPU thread. The same 4,000 N·s shove
gave 0.000 rad/s at the center versus 14.095 rad/s off-center before
floor contacts. The ramp crate ended at x=4.188 m and y=0.500 m. All
five stack bodies were asleep after the 600-tick test. One 900-sample
headless stack run measured 22.8 µs median and 43.3 µs p99. These
are reference observations, not regression thresholds.
