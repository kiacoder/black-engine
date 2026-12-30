# Research and documentation coverage registry

Date: 2026-12-01. Scope: explicit research/feasibility/contract/documentation/audit/benchmark roadmap language plus selected closely related tasks. This is a conservative classification, not a declaration that all research is finished. Roadmap boxes remain open; the evidence stage is tracked separately.

Selected tasks: 91; all 91 have targeted review or experiment-design references. Implementation, deeper literature evaluation, audits and hardware measurements remain open. No GPU or platform qualification is inferred.

| Task | Research/documentation status | Evidence or next action |
|---|---|---|
| ENV-2 [P0] Audit all furniture and prop collisions | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| GI-14 [P2] Investigate surface-cache and radiance-cache architecture | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GI-15 [P2] Investigate hardware-accelerated GI ray queries | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| REF-12 [P2] Investigate hardware ray-traced reflections | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| BU-12 [P2] Investigate motion-compensated frame generation | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| BU-13 [P1] Benchmark temporal reconstruction against native resolution | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| RHI-12 [P1] Investigate asynchronous compute scheduling | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| PERF-10 [P1] Benchmark at 720p, 1080p, 1440p and 4K | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| PERF-14 [P2] Benchmark fairly against equivalent Unreal Engine scenes | Matched comparison specification only; no Unreal benchmark run. | [Review](26-platform-production-research-2026-12-01.md) |
| PHYS-11 [P3] Investigate cloth and soft-body simulation | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| REL-2 [P0] Audit and organize the 1,023 working-tree status entries | Inventory measured; source/asset audit incomplete. | [Review](26-platform-production-research-2026-12-01.md) |
| REL-5 [P1] Complete Vulkan/D3D12 feature parity | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| REL-6 [P1] Validate legacy Direct3D and OpenGL fallbacks | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| REL-7 [P1] Audit WebGL and WebGPU compatibility | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| REL-8 [P1] Expand AMD, Intel and NVIDIA hardware testing | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| REL-9 [P1] Audit third-party assets and license compliance | License review not completed; third-party assets excluded. | [Review](26-platform-production-research-2026-12-01.md) |
| REL-10 [P1] Audit resource leaks and importer security | Security and resource lifetime audit not completed. | [Review](26-platform-production-research-2026-12-01.md) |
| REL-12 [P1] Write developer API and architecture documentation | Architecture notes expanded; exhaustive implemented API reference pending. | [Review](26-platform-production-research-2026-12-01.md) |
| RT-1 [P2] Compare DDGI, radiance cascades and surfel-based GI on identical scenes | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-2 [P2] Investigate GPU BVH construction and refitting | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-3 [P2] Investigate quantized acceleration structures and traversal bandwidth | FP64 scalar conservative quantization test passed; FP32/GPU traversal pending. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-4 [P2] Research reservoir-based direct-light sampling | Weighted choice CPU oracle passed; full reservoir lighting implementation pending. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-5 [P2] Research reservoir-based indirect-light sampling | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-7 [P2] Investigate adaptive sampling driven by estimated error | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-8 [P2] Investigate multiple importance sampling for environment and emissive lights | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-10 [P2] Benchmark ray query versus software BVH paths | Comparison plan only; native GPU measurement pending. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-13 [P2] Research directional irradiance encoding and compression | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-15 [P3] Add reference participating-media transport and spectral experiments | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-16 [P3] Investigate caustics and complex transmission | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-17 [P3] Investigate neural radiance caching under bounded quality and memory gates | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| RT-18 [P3] Explore hybrid raster/ray-traced render presets | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-1 [P1] Add GPU-driven visibility buffer prototype with material resolve | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-2 [P1] Evaluate depth pyramid cost and accuracy at odd resolutions | CPU odd-dimension extrema reference passed; native GPU correctness and cost pending. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-6 [P1] Investigate frame pacing and swapchain latency | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-8 [P2] Investigate mesh shaders with conventional fallback | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-9 [P2] Investigate task/mesh shader-based cluster dispatch | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-10 [P2] Investigate sparse resources and tiled texture residency | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-12 [P2] Investigate work graphs where supported | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-13 [P2] Add variable-rate shading with edge and temporal quality gates | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-14 [P2] Evaluate FP16 and mixed precision against FP32 reference | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-18 [P3] Investigate foveated rendering | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-19 [P3] Investigate explicit multi-GPU scheduling only if justified | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| GPU-20 [P3] Explore software rasterization of microtriangles | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](23-rendering-frontiers-2026-12-01.md) |
| DATA-1 [P1] Define canonical asset coordinate, units and naming conventions | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| SIM-1 [P2] Define fixed timestep and interpolation contracts | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| SIM-18 [P3] Add procedural animation and motion matching research | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| SIM-19 [P3] Add deterministic rollback networking research | Toy integer rollback oracle passed; networking and physics determinism pending. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| NET-1 [P3] Define replication authority and ownership contracts | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| NET-10 [P3] Add network protocol versioning | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| NET-14 [P3] Add multiplayer sample and deployment documentation | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| PORT-2 [P1] Define minimum supported GPU feature levels | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| PORT-7 [P2] Qualify macOS strategy through a documented backend or translation layer | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| PORT-10 [P2] Evaluate iOS deployment feasibility and backend requirements | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| PORT-15 [P3] Evaluate OpenXR and stereo rendering | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| PORT-18 [P3] Investigate handheld performance presets | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| PORT-19 [P3] Evaluate console support subject to platform access and licensing | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| OPS-16 [P1] Add documented contributor code review and testing rules | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| OPS-20 [P2] Add plugin sandbox and permission model research | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| OPS-22 [P2] Add documentation versioning and API reference generation | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](26-platform-production-research-2026-12-01.md) |
| AI-14 [P2] Add automatic benchmark experiment planning with thermal limits | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| AI-19 [P3] Add AI-assisted material parameter fitting against reference images | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| DEMO-5 [P1] Build a foliage and alpha-test benchmark | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| DEMO-6 [P1] Build a dense moving-cloud camera path benchmark | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| DEMO-7 [P1] Build an indoor/outdoor exposure transition benchmark | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| DEMO-10 [P1] Define screenshot defect severity and release blocking thresholds | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| DEMO-16 [P2] Publish reproducible benchmark specifications and capture metadata | Draft reproducible benchmark manifest; tooling and publication workflow pending. | [Review](26-platform-production-research-2026-12-01.md) |
| DEMO-17 [P2] Create matched Unreal comparison protocol without unsupported superiority claims | Draft matched comparison protocol; no equivalent Unreal measurements. | [Review](26-platform-production-research-2026-12-01.md) |
| DEMO-19 [P3] Establish community benchmark submission and validation format | Draft submission requirements; workflow pending. | [Review](26-platform-production-research-2026-12-01.md) |
| CINE-1 [P1] Define a versioned sequence asset format with stable object bindings and track IDs | Proposed sequence schema; rational timing CPU test passed; runtime schema not yet implemented. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| CINE-39 [P3] Investigate non-linear editorial interchange and interchange with external animation tools | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| CINE-41 [P3] Investigate virtual production, live camera control and motion capture recording | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| ANIM-1 [P1] Define skeleton, joint hierarchy, bind pose and animation clip contracts | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| ANIM-31 [P3] Investigate motion matching and learned motion synthesis with deterministic fallback | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| ANIM-32 [P3] Investigate motion capture retargeting and markerless pose input | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| PROC-1 [P1] Define a stable procedural geometry API shared by C++ and Python tooling | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| PROC-4 [P1] Define consistent coordinates, units, winding, normals, UVs and tangent conventions | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| PROC-46 [P3] Investigate signed-distance-field modeling and implicit surface extraction | Analytic circle SDF CPU oracle passed; sampled grids and 3D extraction pending. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| PROC-47 [P3] Investigate differentiable shape fitting against authorized reference images | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| PROC-48 [P3] Investigate CAD/B-rep import and parametric solid interchange | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| PROC-49 [P3] Investigate procedural terrain and city generation with runtime streaming | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| AIM-1 [P1] Define a model-neutral tool protocol for local and external AI agents | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| AIM-21 [P1] Implement audit logs and human-readable edit summaries without storing secrets | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| AIM-45 [P3] Investigate learned procedural modeling tools and reference-guided generation | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| AIM-46 [P3] Investigate embodied scene agents for simulation and gameplay testing | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| AIM-47 [P3] Investigate local on-device creative model optimization under explicit resource budgets | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](25-procedural-modeling-ai-2026-12-01.md) |
| D2-1 [P1] Define 2D world coordinates, pixels-per-unit, layering and camera conventions | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| D2-39 [P3] Investigate high-volume 2D simulations and GPU-driven sprite worlds | Batching and culling proposal; alpha order counterexample verified; native sprite path pending. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| A2-1 [P1] Define sprite animation clip assets with frame durations and loop rules | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| A2-28 [P2] Implement 2D character animation and motion graphics benchmark fixtures | Acceptance or contract draft recorded; actual audit, implementation or measurement still open. | [Fixture design](27-acceptance-and-documentation-design-2026-12-01.md) |
| A2-30 [P3] Investigate import and interchange with external 2D animation formats | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |
| A2-31 [P3] Investigate reference-driven 2D pose generation with constrained rig output | Feasibility/design reviewed; implementation, independent measurements and complete acceptance remain open. | [Review](24-black-cinema-animation-2d-2026-12-01.md) |

## Evidence levels

- Reviewed: external source and engine-specific hypothesis recorded.
- CPU spike: isolated executable reference passed; no runtime claim.
- Native prototype: actual engine path and capture, separate from CPU experiment.
- Qualified: complete scoped acceptance including safety and regression tests.
- Rejected/deferred: failure reason and checkpoint preserved.

## CPU experiment results

See [script](experiments/creative_reference_spikes.py) and [measured JSON](experiments/creative_reference_results_2026-12-01.json).

## Reproduce the two reference suites

The registry contains 91 distinct task IDs. Each has a matching entry in the [746-item roadmap](../docs/BLACK_ENGINE_MASTER_ROADMAP.md). The mapping records research coverage. Checking that an ID exists does not close its acceptance criteria.

Run these from the repository root with Python 3 and assertions enabled.

```sh
python research/experiments/creative_reference_spikes.py
python research/experiments/frontier_reference_spikes.py
```

| Suite | Seed | Results to compare |
| --- | ---: | --- |
| [Creative](experiments/creative_reference_spikes.py) | 20261201 | [Eight groups](experiments/creative_reference_results_2026-12-01.json) including timeline, alpha order, bounds and rollback |
| [Frontier](experiments/frontier_reference_spikes.py) | 20261202 | [Six groups](experiments/frontier_reference_results_2026-12-01.json) covering intervals, sprite bins, curve bounds, quaternions, clip lookup and shading order |

A Windows Python 3.12 rerun reproduced both saved JSON objects, including the numeric fields. The seed is an input, independent of the filename date. Different floating-point libraries may affect low-order digits. Investigate changed cases before deciding whether a deviation is meaningful.
