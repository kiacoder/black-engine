# CORE 2D scene world-transform cache - 30 December 2026

Audit A5-F-35; starting source 73501bbb3aeab87ac42b64421d5b9231c028fc1f. [Scene](../engine/2d/scene2d.h) · [Sprite collector](../engine/2d/scene_sprites2d.h) · [Hierarchy tests](../tests/2d/hierarchy_budget_tests.cpp) · [Collection tests](../tests/2d/collection_tests.cpp).

An optional caller-owned SceneWorldCache2D retains exact world transforms across collection calls. The caller may use collect_cached or try_collect_cached and one cache per thread/consumer. Ordinary collect/try_collect remain unchanged in behavior. A cache records the scene identity, entity generation and a whole-scene transform revision; creation (including reuse), destruction, local changes and reparenting invalidate all cached entries. The revision saturates into a cache-disabled state rather than wrapping. An entry is bounded by the caller's cache capacity (default 65,536 entries); zero capacity or insertion allocation failure falls back to direct computation. Scene reads do not mutate shared cache state. The pre-existing leaf-to-root multiply order is unchanged; the original logical visit budget and rejection behavior are charged even for warm results. The collector reports cache hits separately.

The focused regression checks bitwise nonuniform affine products, warm/short budgets, ancestor edit, reparenting, destruction/detachment, stale and recycled identities, foreign scene invalidation, cache cap and zero capacity. Prepared draw and batch data match cold/uncached results; checked failure preserves the prior complete frame. Windows MSVC and Ubuntu WSL GCC 15.2 Release each passed eight scoped tests, with 33 hierarchy and 46 collection checks. Both focused GCC ASan/UBSan executables passed the same 79 checks. No automatic cache is imposed on legacy callers or dynamic scenes.

## Isolated CPU collection benchmark

GCC 15.2 -O3, seven alternating pairs, 4,096 visible leaf sprites with 64 ancestors each, 20 static frames per measured run. Warm-cache median 6.05986 ms versus uncached 24.6257 ms for all 20 frames (about 4.06x); 4,096 cache hits per warm frame, 266,240 logical visits preserved per frame. All 280 measured collections matched the independent uncached prepared-frame oracle bit-exact in vertex positions and UVs, colors, draw order, materials, clips and batch ranges. Cold population and validation were outside measurement; concurrent local builds introduce noise. This is a synthetic static-hierarchy CPU collection benchmark, not GPU or whole-engine FPS. Because any scene mutation invalidates the whole cache, highly dynamic scenes are not claimed faster; callers should select the cached path appropriately.

Hosted qualification pending.

## Hosted qualification

Exact pushed source c9dcc03e8e0be371a952c00b3b78f35388cbb9ab included b0f7777 unchanged. All eight triggered workflows passed: Windows 52832122746, Linux 52832122734, scene interchange 52832122753, standalone physics 52832122818, browser WASM 52832122764, CPU parser sanitizers 52832122664, repository integrity 52832122752 and Pages 52832122820. The scoped opt-in world cache is published verified; this does not qualify general dynamic-scene performance.
