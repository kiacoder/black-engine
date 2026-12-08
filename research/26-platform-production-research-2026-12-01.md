# Platform, production and evidence research

Date: 2026-12-01. Planning and repository audit; not platform qualification. PORT, REL, OPS, DEMO, GPU and NET research.

## Platform choices

| Task | Feasibility decision and acceptance |
|---|---|
| PORT-10 | [Apple game development](https://developer.apple.com/games/get-started/) identifies Metal and platform toolchain. Evaluate native Metal versus Vulkan portability separately; [MoltenVK project](https://github.com/KhronosGroup/MoltenVK) currently carries a deprecation notice, so do not adopt it as an unquestioned long-term path. Requires Apple hardware, signing, supported SDK and actual shader/resource feature parity. No iOS claim. |
| PORT-15 | [OpenXR registry](https://registry.khronos.org/OpenXR/) defines portable XR interfaces. Prototype runtime/instance/session/swapchain lifecycle, two-eye matrices, reference spaces, frame prediction, input and resize; test on actual supported headset. Require stereo correctness and latency/comfort measurements. |
| PORT-18 | Handheld tier: select native and scaled resolutions, cap FPS, use 2D/low-cost forward path, lower memory budget, measure sustained power/thermals and p95. No inference from desktop FPS. |
| PORT-19 | Console research deferred until lawful SDK access, platform agreements, testing hardware and distribution approval. No unsupported API promises. |
| REL-7 | WebGL and WebGPU need explicit caps and fallback. Test shader limits, formats, depth, texture arrays, storage and indirect draw on actual browser; no advanced Vulkan parity assumption. |
| REL-5/6/8 | D3D12/Vulkan primary; older backends capability-gated. Test AMD/Intel/NVIDIA and teardown before release. |

## Dependency and release discipline

Git checkpoint audit (local, 2026-12-01): main and origin/main both at d85b696 before this session; clean staging area. Expanded status: 72 tracked modifications; 5,522 untracked artifact files totaling 8,766,304,189 bytes; 239 untracked documentation entries, 450 engine entries, 64 test entries and 180 tool entries, plus research and launcher changes. The earlier 1,023 count used collapsed status, not individual files. Do not bulk stage. Research/docs commit is deliberately scoped to reviewed original notes, reference spikes and roadmap/status links. Existing local renderer code, generated binaries, screenshots, downloaded material and dependency assets remain outside this checkpoint. Full source and license audit remains open, not marked complete. No reset, clean or force push.

For future source checkpoint: inventory source/generated shader dependencies, exclude transient artifacts, establish exact reproducible shader generation, assess large generated files and build references, check third-party provenance, review staged diff for secrets, test clean checkout, then commit coherent units. No published license selection without owner decision. The private-visibility recommendation applied to the December 1 checkpoint; the development preview is now public. Prefer links to original publishers in new research notes. Never include API tokens, SSH keys, personal paths with secrets or raw external model data.

## Benchmark specification draft (DEMO-16/17/19)

Required manifest fields: run ID, source revision plus dirty diff hash, asset hashes, GPU/driver/CPU/RAM/OS, API, compiler/shader versions, scene and camera path hash, feature flags, render/output size, sampling mode, exposure/tone mapper, warmup count, measured count, present mode, thermal range, peak VRAM, CPU/GPU timestamps, p50/p95/p99/max, failure count, screenshot hash and native linear HDR capture where available. Record exact reproducible command, environment settings without secrets, timing scope and whether readback is disabled. Compare within same environment with paired A/B/B/A order; retain failed cases. Report renderer throughput separately from refresh rate, presentation and frame generation. For matched Unreal comparison use equivalent content, camera, resolution, quality and hardware; distinguish native and reconstruction modes. A public benchmark submission must include rights to distribute fixtures, license, reproduction instructions, measured samples and known caveats. This is a specification draft; no new native GPU benchmark or matched competitor result in this session.

## Engineering documentation and verification

Status authority: latest dated evidence plus source; old README/docs pages can describe stale worktree and must not imply latest committed binary. New research files are design and feasibility records. The master roadmap stays unchecked unless a task meets its complete acceptance criteria. Store research milestones separately: reviewed, CPU spike passed, native prototype, qualified, rejected/deferred. Use [research coverage](RESEARCH_COVERAGE_2026-12-01.md) for traceability. Keep original IDs and reference sources. Future docs tasks include versioned public API docs, Doxygen/other generator evaluation, sample projects, dependency inventory, contributor guides, secure plugin boundaries, CI artifacts and signed releases. Documentation is not a substitute for these implementations.

NET-14 deployment documentation depends on dedicated server runtime. NET-10 wire format requires version negotiation and bounded message lengths; NET-1 ownership contract proposed in animation/2D research. OPS-22 versioning and API generation: distinguish API schema version, docs version and release tag. Generate API docs from validated headers and schemas, compare against checked-in examples, fail on broken links within scoped new files. Do not fabricate functions for unavailable systems.
