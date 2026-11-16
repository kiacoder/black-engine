# Next engineering checkpoint — 2026-11-16

This is the single active continuation handoff. Read CURRENT_STATUS.md first, then BACKEND_OPEN_TASKS.md. All older session notes are retained under archive/handoffs/.

## Repository checkpoint

- Path: C:\Users\kiacoder\black-engine
- Branch: main
- Baseline commit before this task: 157c6af — Build Black-Mesh recursive LOD and GPU culling foundation.
- This task added a follow-on RHI indirect-dispatch validation/test correction and a large documentation reconciliation. Check the final worktree/commit state before beginning new implementation.
- No Git remote is configured in this checkout. A local commit is possible; a push is not.

## Verified on the reference workstation

- Windows / NVIDIA GeForce RTX 4060 Laptop GPU.
- Debug build passed; CTest: 37 registered, 36 enabled passed, 0 failed, 1 disabled (rhi_vulkan_igpu).
- Release build passed; CTest: 37 registered, 36 enabled passed, 0 failed, 1 disabled (rhi_vulkan_igpu).
- D3D12 and Vulkan targeted RHI tests pass, including GPU-generated indirect dispatch.
- Compiler warnings remain: getenv/_wgetenv deprecation warnings; Release also reports D3D9 unused-parameter and size-conversion warnings.
- Use serialized builds/tests (parallel 1, CTest -j 1) to reduce workstation pressure.

## What changed in the indirect-dispatch follow-up

The first fresh Debug suite exposed a Vulkan RHI segfault in an indirect-dispatch test. The test's custom runtime shader was not registered as a Vulkan canonical build-time SPIR-V module, so shader/pipeline creation failed; the test then continued and recorded an indirect dispatch with no valid current compute pipeline. The old Vulkan method did not reject that stale/missing state before forwarding to the driver.

The correction:

1. Vulkan DispatchIndirect now requires a current, not-yet-consumed compute pipeline, every declared storage binding, an active descriptor snapshot, and a valid aligned indirect argument range.
2. It binds the immutable descriptor snapshot before vkCmdDispatchIndirect and marks it consumed, matching the direct-dispatch contract.
3. D3D12 now checks the active pipeline and complete binding state before ExecuteIndirect, then consumes that binding snapshot.
4. The Vulkan test now uses the registered canonical Black-Mesh compute shader in two passes: first a direct GPU dispatch writes {3,1,7} into an indirect argument buffer; then an indirect GPU dispatch consumes those generated dimensions. The output is copied to readback and validated.

Do not revert the test to an unregistered arbitrary Vulkan shader. If broader Vulkan shader support is needed, implement and test the shader-module registry/build pipeline deliberately.

## Project truth to keep in mind

- Black-Mesh remains the planned Nanite-equivalent system, not a completed GPU culling feature.
- Formal Spike C is D3D12/Vulkan level-synchronous hierarchy visibility + leaf culling + fixed-count indexed-indirect draw. The report named Spike D is a historical working filename.
- CPU continuous/spatial LOD and mixed-resolution seam application are tested foundations. Renderer-owned LOD selection is not complete.
- Spike B is a lossless tree-shaped reference hierarchy; it is not the LOD proxy hierarchy.
- QEM simplification cost is not the conservative geometric-error bound.
- Frame Graph v0.3 is texture-only; RHI compute/dispatch is not graph-native.
- No Nanite parity, end-to-end speedup, VRAM savings, or 10M-triangle acceptance claim.

## Recommended next implementation sequence

1. Start the P0 task in BACKEND_OPEN_TASKS.md: define renderer-owned continuous-LOD state and lifecycle.
2. Integrate camera/view/object transforms and actual loaded mesh data into projected-error selection. Validate scale, near-plane and multi-view policy.
3. Keep selection, balancing, stitching, upload, GPU culling, and rendering costs separately measurable.
4. Extend the seam model to curved/non-planar and multi-patch cases before claiming general crack-free mixed LOD.
5. Improve base connected-cluster balancing before replacing the Morton fallback.
6. Only then pursue GPU visible-frontier compaction/count-buffer indirect; preserve the CPU oracle as the correctness reference.

## Standard verification commands

Run from a Visual Studio Developer PowerShell at the repository root:

cmake --build build --config Debug --parallel 1
ctest --test-dir build -C Debug --output-on-failure -j 1

cmake --build build --config Release --parallel 1
ctest --test-dir build -C Release --output-on-failure -j 1

git status --short --branch
git log -5 --oneline

Do not mark a build or test run green unless its exit code and summary are observed. Keep the one disabled Vulkan-iGPU test visible in every count.
