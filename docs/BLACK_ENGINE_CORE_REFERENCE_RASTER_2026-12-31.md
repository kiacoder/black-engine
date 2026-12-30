# CORE validated 2D reference raster inner loop - 31 December 2026

Audit A5-F-36; starting source 34ed2c68719c1e9358764f69edee51db6652d2f2. [Raster](../engine/2d/reference_raster2d.h) · [Sampler](../engine/2d/texture2d.h) · [Integration regression](../tests/2d/integration_tests.cpp).

Triangle entry validation and whole-frame preflight remain intact. For a valid target and clipped half-open triangle bounds, the inner loop uses a private bounded row pointer rather than calling checked pixel() for every covered pixel. Blend mode is validated before entering the loop; the existing arithmetic is shared with checked public blend_pixel_2d. Edge inclusion flags and inverse area are hoisted, edge evaluations are reused for UVs, and per-pixel texture sample validation and clamping remain. Within the checked sampler, clamped texel indices read owned storage directly rather than repeating texture pixel bounds checks. Public checked pixel access and invalid-input behavior remain. No change to the reference fill rule, blending arithmetic, sample-filtering arithmetic, scene budgets or malformed-frame rejection.

The focused test retains the former checked triangle loop as an oracle and compares the complete 32×24 image after each of 512 seeded triangles; both windings, degenerate triangles, clipping, mirrored and non-square texture sampling, nearest and linear filters, three blend modes and accumulating overdraw. Invalid direct blend rejection preserves the image. GCC Release passed 10 scoped executables, 567 integration checks; GCC ASan/UBSan integration passed 567. Initial MSVC build reported a test-local shadowed variable (C4456), renamed before final verification; final MSVC Release passed all 10 scoped CTests and 567 focused integration checks. The CPU frame backend adapter test is a test double, not physical GPU qualification.

## Isolated CPU A/B

Both old raster/sampler headers from 34ed2c6 versus current source; GCC 15.2 -O3, seven alternating process pairs. Each case renders eight 256×256 frames with twelve clipped/rotated/mirrored sprites and mixed blends. Target initialization and final image export are excluded from timing. The final frame for each case and each pair was compared byte-for-byte: 21 images, 5,505,024 RGBA8 bytes, zero differences.

| Case | Baseline median | New median |
| --- | ---: | ---: |
| Untextured | 7.04774 ms | 6.01573 ms |
| Nearest texture | 25.28 ms | 22.4899 ms |
| Linear texture | 47.1124 ms | 44.8280 ms |

These are isolated CPU reference-render timings, not production renderer FPS or physical GPU measurements. The benefit depends on blending, filtering, clipping and overdraw; concurrent local builds introduce noise. Hosted qualification pending.

## Hosted test portability follow-up

Exact commit 5be3649: seven of eight hosted workflows passed. Standalone CPU physics workflow 52838002753 failed its Ubuntu 24.04 integration-test compilation with GCC -Werror=maybe-uninitialized on the ternary-constructed optional clip; the 3D reference job passed. The 2D test was not run. The test now constructs engaged and absent clips on separate control-flow paths, preserving all seeded cases and strict warnings. The production raster and sampler are unchanged. Corrected test: MSVC Release, GCC 15.2 -O3 strict warnings, and GCC ASan/UBSan each passed 567 checks. An initial local CTest invocation selected no tests (incorrect test-name expression); the rebuilt executable was then run directly and passed. Hosted requalification is pending.

## Final hosted qualification

Exact corrective source 469f6ed54ea02df461e2dbadfe4e49f56dc3676d: all six triggered push workflows completed successfully: repository integrity (52840761503), standalone CPU physics (52840761468), Linux GCC/Clang CPU (52840761442), parser sanitizers (52840761498), Windows CPU smoke (52840761415), and scene interchange SDK/cache (52840761639). The correction only changed the test and evidence note; original production source and prior successful browser WASM and Pages evidence remain applicable. Original 5be3649 is still recorded as seven of eight, not retroactively green. A5-F-36 is published verified.
