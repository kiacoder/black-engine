# Black Engine handoff — 2026-11-15 (Wave 7: recovery audit + Frame Graph binding hardening)

> This wave audited the live repository/worktree and repaired one concrete executor correctness gap. Current snapshot: CURRENT_STATUS.md. Open-task ledger: BACKEND_OPEN_TASKS.md.

## Recovery audit verdict

- Repository: C:\Users\kiacoder\black-engine, branch main, HEAD 43a8499.
- Git reflog shows no reset, checkout, or revert operation after the current HEAD. Git history has no new revert/undo commit that would indicate the previous agent rolled back the Wave 1–6 work.
- The substantial 2026-11-15 work remains present in the working tree: DeviceLocal D3D12/Vulkan placement/staging, Frame Graph v0.3 and native aliasing, renderer integration, Spike A cluster builder, Spike B hierarchy, Spike C CPU culler, tests, benchmarks, research reports, and handoffs.
- These changes are still uncommitted: 38 modified tracked files plus untracked deliverables (the exact total changes as new handoffs are added). HEAD was not moved.
- The two revert_d3d12_staging.py and revert_vulkan_staging.py scripts are ignored build-directory experiment artifacts dated 2026-11-14. They are not part of the source tree and do not demonstrate a later rollback. The current D3D12/Vulkan source still contains the DeviceLocal slab/staging implementations.
- The CMake build directory is a Visual Studio 18 generator tree. Its current project files include all Spike A/B/C and Frame Graph targets.

## Fresh baseline verification

Before source edits in this wave:
- Full Debug build succeeded.
- Full Release build succeeded.
- Debug CTest: 27 registered, 26 enabled passed, 0 failed; rhi_vulkan_igpu disabled.
- Release CTest: same result.

## Defect found and fixed

FrameGraphExecution::BeginPass previously resolved a resource handle and silently skipped TransitionTexture whenever the runtime handle was null. That was intended for imported API-owned resources (such as an abstract swap-chain resource), but the executor did not know which resources were imported. Consequently, a missing binding for a transient/engine-owned resource could silently bypass the native transition and pass body execution could continue with an invalid resource table.

### Fix

- FrameGraphResourcePlan now preserves the resource's imported flag from compile time.
- Added CPU-only ValidateFrameGraphResourceBindings.
- The validator requires the runtime resource table to exactly match the compiled resource count.
- Every used engine-owned resource must have a non-null TextureHandle.
- Null is allowed only for imported API-owned resources; a supplied imported handle remains valid and can be transitioned normally.
- FrameGraphExecution::BeginPass invokes this validation before applying barriers or activating the pass.
- Tests cover null imported handles, missing engine-owned handles, valid concrete handles, and truncated handle tables.

Files changed by this fix:
- engine/frame_graph.h
- engine/frame_graph.cpp
- tests/frame_graph_tests.cpp
- docs/FRAME_GRAPH_CONTRACT.md
- docs/CURRENT_STATUS.md
- docs/BACKEND_OPEN_TASKS.md

## Verification after fix

- Debug full build: passed.
- Release full build: passed.
- Focused Frame Graph CTest: passed in Debug and Release.
- Full Debug CTest: 27 registered, 26 enabled passed, 0 failed; one documented Intel Vulkan iGPU test disabled.
- Full Release CTest: same result.
- No GPU API/backend behavior was changed by this fix.

## Remaining genuine unfinished work

These are real open tasks, not evidence of an accidental rollback:
1. Black-Mesh GPU compute culling, GPU visible-ID generation, indexed-indirect execution, GPU readback/oracle comparison, and renderer integration. Wave 6 only documented a proposal; no compute implementation exists.
2. Frame Graph v0.3 production integration still uses a fixed scene→offscreen→copy pair; sampled-image descriptors and a real post-process pass remain open.
3. Spike B is a tree-shaped hierarchy, not shared-child DAG deduplication; simplification/LOD is not implemented.
4. Spike A visualizer and production asset/renderer integration remain open.
5. OpenGL ES backend and several platform/version/Director verification passes remain open.
6. Async compute, multi-queue ownership, render-pass merging, and broader AMD/Linux/GTX1650 verification remain open.

The Black-Mesh RHI compute proposal remains design-only in research/black-mesh-rhi-compute-contract-proposal.md. No backend capability claim was raised and no unimplemented GPU feature was presented as complete.

## Repository discipline

- No reset, clean, checkout, stash, commit, or push.
- Existing uncommitted work was preserved.
- Debug and Release full builds/tests were run against the current source.
