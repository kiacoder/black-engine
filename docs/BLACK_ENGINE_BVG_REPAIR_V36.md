# BVG-driven renderer repair V36 — 2026-12-04

Status: direct receiver-texture compute path implemented and experimentally qualified; not default.

Vulkan read-only samplerless sampled 2D compute descriptor capability, binding validation, descriptor snapshot/pool updates and compute-stage visibility transitions. D3D12 rejects unsupported sampled-compute layouts; no D3D12 runtime qualification. Generated direct_classify/direct_trace shaders texelFetch existing RGBA32F receiver textures; no intermediate device buffers or texture-to-buffer copies. Original V34 copy path retained. Opt-in --live-queue-direct; receiver prepass remains.

1080p incremental queue payload 167970836→101615636 bytes (-66355200 bytes, 63.28 MiB, 39.50%); 720p 74658836→45167636 (-28.125 MiB). Eliminated equal copy payload per frame; allocation estimates, not measured VRAM. All nine copy/direct/copy captures (80 frames each) and nine pairwise strict comparisons pass: 96 buffers per comparison, dense identities/states/calls exact, V27 telemetry exact. Queue ID ordering not required.

Whole-command GPU median (copy/direct/copy repeat), ms: main1080 11.859904/10.391936/11.574864; side720 7.708128/7.345520/7.703328; close720 8.230880/7.780272/8.282160. p99: main 16.352909/14.233110/14.914768; side 12.634651/9.709334/10.374741; close 10.890710/10.217819/10.598115. Queue+resolve medians: main 5.304448/4.093120/5.306736; side 3.183680/2.696032/3.171984; close 3.306240/2.784016/3.334240. 56 non-readback whole-command frames; 72 queue timing frames. CPU record time close view not consistently improved. Clock not locked; no gameplay/present timing. Peak 65.92C. Same-build evidence captured before registration of separate V35 bias experiment.

Main direct quality 60/68: seven LFX masks unchanged from V34; summed-pass p99 9.8267344ms now meets 10.416667ms target. Sum of median passes 8.490032ms versus 8.333333ms target (0.157ms short), not whole frame. Whole command still 10.392ms. No production promotion.

Native direct-input test passes writable-image, duplicate-binding, undefined-image, wrong-kind, missing-binding rejection and empty queue with indirect args {0,1,1}, all per-pixel maps zero. Release build and shader sync; 50/50 selected CTests, four new CPU tests, native GPU test separately executed. Evidence: artifacts/visual_guardian/v36_qualification.json and v36_main_direct_quality/report.json. Next: eliminate receiver prepass or fuse receiver extraction, preserving exact inputs and testing whole-command GPU time.
