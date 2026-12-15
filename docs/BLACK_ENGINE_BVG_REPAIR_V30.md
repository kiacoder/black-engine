# BVG V30 - 2026-12-04

Isolated Vulkan compute replay uses exact source traversal functions extracted from the fine-cache fragment shader, a 32-thread group, BFR1 refinement field, receiver position and shading-normal input and pre-uploaded row-major/hybrid index queues. Results scatter to original receiver index and contain total node visits, triangle tests, packed per-ray visibility/budget states and call count. Input fixture header sizes, original GI field and BFR1 validators, finite normals and exact queue permutation validated. GPU outputs initialized to invalid sentinels. Both scheduling variants use the same SPIR-V, resources and dispatch size. Warmup one dispatch each, then 12 alternating pairs per view; every result compared word-for-word to the row-major warmup. Timing scopes cover compute dispatch, not upload, readback, classification, sorting or renderer integration.

| View | Receivers | Exact words each replay | Row median ms | Hybrid median ms | Duration reduction |
|---|---:|---:|---:|---:|---:|
| main1080 |139358|557432|4.36677|2.84274|34.90%|
| side720 |41598|166392|2.53517|2.18547|13.79%|
| close720 |49168|196672|2.99552|2.21008|26.22%|

Adapter NVIDIA GeForce RTX 4060 Laptop GPU. Initial utilization 0%, 52.10C; no clock lock or temperature trace. Across 72 timed dispatches plus six warmups: zero order-dependent output differences, all counters within 8192 budgets, packed states within 16 bits, calls <=8. Actual replay totals nodes 32168556/8944596/16930277; triangles 7915111/2378815/3559635; calls 1013955/294622/359039. Call totals match V27 fine, node/triangle counts differ due to surrogate shading normals and no narrow boundary extension. This is NOT a fragment-shader equivalence or physical visibility oracle; shader register pressure and hardware subgroup counters not measured. No HDR images or full-frame performance captured. No default changes. Production GI shader untouched; Vulkan canonical source/SPIR-V registry extended for isolated test.

Source tools/compile_bvg_queue_replay_shader.py, tools/bvg_queue_replay_fixture.py, tests/black_bvg_queue_replay_gpu_tests.cpp, generated shader/source/header. 24724-byte SPIR-V validated and synchronized, native Release target built. Evidence artifacts/visual_guardian/v30_{main,side,close}_replay.bin and v30_{main,side,close}_gpu.log. Existing MSBuild temporary directory warnings remain.

Next: implement live fallback classification and bounded GPU bucket compaction, preserve exact per-receiver ray order and shared budgets, integrate compute result into resolve, prove matched HDR and input buffers, then measure end-to-end including queue allocation/dispatch/barriers, repeated camera sweeps and p99. Keep previous default until qualification.

Regression: 46/46 selected BVG CPU, scene shader sync and GI candidate-field CTests passed (11.97s).
