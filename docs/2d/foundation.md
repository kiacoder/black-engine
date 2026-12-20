# Black Engine 2D foundation

Agent B's independent CPU-only module. This is a data preparation layer, not a GPU renderer or a complete game engine.

- `math2d.h`: column-vector affine transforms, TRS, composition and optional inverse. Singular and nonfinite inverse results are rejected.
- `camera2d.h`: positive viewport and zoom; world/screen coordinates use +X right and +Y down. The center projects to the viewport center. Rotation is clockwise, in radians.
- `sprite2d.h`: four transformed vertices, normalized pivot, UV endpoints (reversal flips), RGBA tint and local 16-bit triangle indices.
- `render_queue2d.h`: stable ascending layer/order painter sort. Only consecutive equal texture/blend/filter material keys merge; no texture reordering across transparent draws. Batch cap is 16,384 quads, compatible with 65,536 vertices and local 16-bit indices. Geometry expansion and GPU submission are future work.

Standalone test (from repository root, no root CMake edits):

    cmake -S tests/2d -B <temporary-build-directory>
    cmake --build <temporary-build-directory> --config Release --parallel 1
    ctest --test-dir <temporary-build-directory> -C Release --output-on-failure

Tests use explicit runtime checks that remain active in Release. The next integration step needs coordination with Agent A for the RHI upload/draw contract and shared build registration. Texture handle lifetime, clipping, atlas management, animation, physics and scene ownership are not implemented by this batch.
