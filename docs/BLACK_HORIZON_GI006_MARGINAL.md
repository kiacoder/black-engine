# GI006 G - v0.94 marginal GPU cost controller

Added GlobalIllumination timestamp scope 6 (total 7) using existing Vulkan/D3D12 query infrastructure. PointShadow excludes GI record work. Every completed frame and GI scope is matched by exact submission serial with a bounded 32-slot metadata ring. Separate probe/receiver unit costs, decaying upper envelope, 6.8ms target, 0.3ms reserve within target, at most 3 aligned tiers. Skip special visibility/publication batches, tails and invalid timings for cost learning. No synchronous readback for renderer scheduling. Opt-in nativeGiLiveMarginalV1 requires adaptive/optimized; manifest A/B.

Release five targets passed; CPU GI focused 6/6; scheduler 2000 revisions/26335 submissions and 11435 adaptive ranges, 46 accepted synthetic timing pairs, zero errors. Native capture 288 frames, four scenarios: Vulkan final exact, DX12 two pixels differ by 1 code from v91 static control (known); pending and final stable. Readback capture latency VK34/26 and DX32/26 single/rapid. Bench 8 runs/1024 measured frames; matched 142/144 VK and 141/144 DX. Native full-table marginal GPU oracle not separately performed; native raster validation passed.

|API|Mode|Latency frames|GPU build median ms|p95 ms|max ms|GPU over8.33ms|CPU over8.33ms|
|---|---|---:|---:|---:|---:|---:|---:|
|VK|fixed single|19|5.569|6.073|6.578|0/19|1/19|
|VK|marginal single|31|5.880|5.967|6.084|0/31|1/31|
|VK|fixed rapid|19|5.406|8.637|8.661|9/35|10/35|
|VK|marginal rapid|29|5.726|5.924|5.992|0/45|3/45|
|DX|fixed single|19|5.318|5.474|5.834|0/19|1/19|
|DX|marginal single|31|5.301|5.454|5.859|0/31|1/31|
|DX|fixed rapid|19|6.802|8.156|8.269|0/35|5/35|
|DX|marginal rapid|29|5.271|5.390|5.591|0/45|3/45|

Single run per mode; different thermal/load conditions; improved rapid-edit p95 at cost of slower publication, no sustained120 or general speedup claim. Remains opt-in, fixed preferred for latency. Artifacts cinematics/v94_gi_marginal, analysis/v94_gi_marginal_bench. Next temporal GI blending; repeat controlled benchmark before promotion. No commit/push.
