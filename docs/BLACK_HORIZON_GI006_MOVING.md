# GI006 I - v0.96 moving point lights

Opt-in nativeGiLiveMovingLightsV1. Fixed mapped slots (14 of 16 authored points), trusted static region. Existing 168-byte energy-only path retained. Moving variant uploads 98 words (392 bytes) for position/radius/RGB candela, shares immutable probe/material input and receiver visibility. Shader generated from existing fast transport; validated SPIR-V 27688 bytes. Slow reference repacks complete transport and computes uncached receivers. Validate finite/range/energy, reject unsupported type/count/nonregional changes. Moving jobs coalesce: finish immutable job, publish complete snapshot, then sample latest state; do not cancel every frame. Requested/published generations exposed. Does not support changing slot membership or continuous exact real-time GI.

Release manifest/oracle passed. Full-table slow-vs-fast 3 scenarios per API bit exact (450753 words), original restored exactly. 80 consecutive edits per API, four publications during motion, 23-frame final drain exact. Invalid spot/radius/energy/count rejected. Existing fixed/adaptive and temporal full-table regressions passed. Previous v95 GI+RHI CTest8/8; v96 focused6/6. Shader check and diff check passed. Six native 88-frame captures =528 frames; optimized single vs uncached publication17 vs38 intervals on both APIs, continuous 24 changes/3 publications, final settle28 intervals after last edit. Native final image exact E/F/G on each API; inspected Vulkan E reduced comparison (direct and indirect changes visible).

|API|Mode|Latency after final edit|GPU build median/p95/max ms|CPU build over8.33ms|
|---|---|---:|---|---:|
|VK|single|19|8.372/8.856/8.980|10/19|
|VK|continuous|34|4.699/6.182/6.534|13/55|
|DX|single|19|5.453/5.917/5.940|1/19|
|DX|continuous|34|4.121/5.713/5.832|24/55|

Four no-readback runs/512 measured frames. Continuous movement incurs stale indirect lighting and CPU/shadow work; no sustained120 guarantee. Opt-in, no commit/push. Artifacts cinematics/v96_gi_moving and analysis/v96_gi_moving_bench. Next rigid non-chart occluder motion with trusted regional BVH rebuild, fixed receiver coordinates; general dynamic geometry and scene-wide GI remain outstanding.
