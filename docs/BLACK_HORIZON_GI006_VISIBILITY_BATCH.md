# GI006 J3 - v0.97.2 bounded visibility refresh

Opt-in nativeGiLiveChunkedMaskV1 requires optimized GI. Ranged GLSL/HLSL generated from original visibility kernel, preserving arithmetic and traversal. Vulkan precompiled SPIR-V registered, 17000 bytes, generator write/check and spirv-val pass. Seven immutable dispatch ranges (six 16384, one 14336) cover all 112640 receivers exactly once per geometry revision. No visibility warmup until a real job; reset cursor on geometry replacement. One range per submitted frame, no transport in that frame. Same ordered GPU queue, existing receiver status scan rejects invalid mask entries. Active chart never partially published; previous validated chart displayed during mask and transport. Cursor advances only on successful submission. Existing unchunked path retained. Renderer diagnostics mask count/cursor; native manifest Q/R async geometry single/continuous.

Release manifest and GPU oracle passed. Both full-table GPU oracles each verify 14 mask ranges/225280 checks, forced geometry replacement between revisions, unchanged active table during all ranges, exact 3 output tables (450753 words each) vs unchunked moving path, continuous motion regression and exact final state. Existing fixed/adaptive/temporal/moving oracle cases pass. Focused CTest6/6 and diff check passed. Four native 176-frame captures (704 frames) Q/R final pixel-exact to uncached I on each API; Q one refresh 7 batches, R three refreshes 21 batches. Capture latency after last edit VK29/52 and DX39/55 intervals, no partial cache. Reduced Vulkan R screenshot inspected. Artifacts cinematics/v97_gi_chunked_mask. First benchmark attempt rejected 320 camera frames by existing 240 bound (exit2); extended benchmark-only limit to320, normal capture limit unchanged. Fresh verified output directory, results pending at this checkpoint.

Separate CPU-only BVH optimization: BuildPrecomputedV1 caches primitive bounds/centroids during full median split, retains exact split order, original ID tie break and packed geometry. Four 100k synthetic triangle builds, alternating order, exact packed output including tied centroids and transactional invalid input; measured mean legacy233.993ms vs candidate48.0324ms (4.87x). Additional temporary memory72 bytes/triangle. Not yet wired into renderer; test was run separately from timed rendering. Native dataset qualification/integration next. No default promotion/commit/push.

## Completed timing comparison
Eight 320-frame runs, 304 measured frames each (2432 total), 720p native no readback. O/P full mask plus transport, Q/R isolated mask ranges. GI scope peaks on frames containing mask work (not pure visibility-only baseline); no claim of equal total work time. Edit-to-settle includes worker, shadow and all GI jobs.
|API|Mode|Mask-containing GI scope max ms|Edit-to-settle GPU p95/max ms|CPU p95/max ms|Latency intervals after final edit|
|---|---|---:|---|---|---:|
|VK|O|4.383|7.067/11.173|7.274/14.497|60|
|VK|Q|1.291|4.692/8.224|4.969/47.067|69|
|VK|P|4.510|8.447/11.165|11.866/17.406|125|
|VK|R|1.993|9.829/11.267|15.059/17.148|124|
|DX|O|6.562|4.169/9.778|4.705/16.449|73|
|DX|Q|1.354|4.591/21.805|5.007/75.190|67|
|DX|P|8.912|9.152/51.373|13.119/62.969|97|
|DX|R|1.394|8.069/8.114|12.356/17.454|129|

All benchmark tracks passed convergence and range checks. Bounded mask GI scope improves peak consistently, end-to-end frame timing mixed, worker latency remains. Single run per mode; no promotion or sustained120 claim. Bench artifacts analysis/v97_gi_chunked_mask_bench_verified. Next integrate precomputed BVH builder into opt-in cached geometry and validate against actual scene; then selective visibility invalidation or overlap with probe work under budget. No commits/push.
