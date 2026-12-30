# Black Engine 2D foundation

The 2D foundation transforms sprites into ordered batches on the CPU. Follow [sprite preparation](pipeline.md) to expand each batch into geometry and [integration](integration.md) to produce a reference image.

- `math2d.h`: column-vector affine transforms, TRS, composition and optional inverse. Singular and nonfinite inverse results are rejected.
- `camera2d.h`: positive viewport and zoom; world/screen coordinates use +X right and +Y down. The center projects to the viewport center. Rotation is clockwise, in radians.
- `sprite2d.h`: four transformed vertices, normalized pivot, UV endpoints (reversal flips), RGBA tint and local 16-bit triangle indices.
- `render_queue2d.h`: stable ascending layer/order painter sort. Only consecutive equal texture/blend/filter material keys merge; no texture reordering across transparent draws. Batch cap is 16,384 quads, compatible with 65,536 vertices and local 16-bit indices. The [geometry stage](../../engine/2d/geometry2d.h) expands batches. GPU submission requires a separate [backend](dual_backend.md).

## Run the standalone tests

From the repository root, use a separate build directory for the [2D test project](../../tests/2d/CMakeLists.txt). The top-level build exposes the [physics interface](../../cmake/BlackPhysics2D.cmake) but does not register these suites.

```sh
cmake -S tests/2d -B build-2d
cmake --build build-2d --config Release --parallel 3
ctest --test-dir build-2d -C Release --output-on-failure
```

Check for zero failed tests. The standalone Release checks remain active with assertions disabled. A passing [backend dispatch test](../../tests/2d/frame_backend_tests.cpp) exercises a CPU test double. Native GPU parity requires separate hardware evidence.

Continue with [runtime state](runtime.md), [textures](textures.md), [scene integration](integration.md) or [physics](physics2d.md).
