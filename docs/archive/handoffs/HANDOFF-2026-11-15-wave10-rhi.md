# BLACK ENGINE — HANDOFF 2026-11-15 — WAVE 10 RHI MULTI-DISPATCH HARDENING

> Historical initial Wave 10 RHI handoff. Its renderer and shader-ingestion status below is superseded by the [November 15 closeout](HANDOFF-2026-11-15-closeout.md), which records the verified level-synchronous top-down hierarchy path. Black-Mesh's product objective remains the complete virtualized geometry crown subsystem (Nanite is a research reference, not demonstrated parity); the canonical scope and completion gates are in [`BLACK_MESH_VISION.md`](../../../research/BLACK_MESH_VISION.md).

## Snapshot

- Repository: `C:\Users\kiacoder\black-engine`
- Branch/HEAD at start of this work: `main` / `43a8499`; no commit or push was made.
- Existing uncommitted work was preserved. Do not reset, clean, stash, or rewrite it.
- Production Black-Mesh renderer remains the Wave 9 per-leaf ancestor-chain implementation. The 66-object scene, GPU indirect path, CPU flat/hierarchy oracles, and existing shader sources were not changed.

## D3D12 multi-dispatch isolation

Added an isolated test to `tests/rhi_d3d12_tests.cpp`:

1. Pipeline A writes a storage buffer.
2. Pipeline B switches pipeline/root signature, reads A's output through an SRV, and writes another UAV.
3. Pipeline C increments the output in-place.
4. Pipeline C is dispatched twice with explicit same-state UAV ordering barriers.
5. A fenced GPU copy/readback checks the exact result `{12, 15, 18, 21}`.

The `rhi_d3d12` test passes on the RTX 4060. This proves basic pipeline switching, SRV/UAV rebinding, repeated UAV dispatch, explicit ordering, and readback work in isolation. It does not prove the earlier Wave 10 hierarchy traversal's data scheduling was correct.

## Vulkan descriptor snapshot bug and fix

The previous Vulkan implementation reused one descriptor set per compute pipeline and frame slot. Updating its bindings for a later recorded dispatch could redirect earlier recorded dispatches to the final descriptor contents.

Implemented in `engine/rhi/rhi_vulkan.cpp`:

- Each `BindComputePipeline` takes a fresh descriptor set from a preallocated ring of 256 sets per pipeline per frame slot.
- Per-slot cursors reset lazily through a frame epoch only after `BeginCommandList` has waited for that slot's fence.
- A dispatch's descriptor set is not mutated by subsequent pipeline binds.
- Ring exhaustion returns a diagnostic instead of overwriting an in-flight/recorded snapshot.
- The Vulkan binding contract requires rebinding the pipeline before changing storage bindings after a dispatch. Unchanged bindings can be dispatched repeatedly.

D3D12 now enforces the same public binding rule in `engine/rhi/rhi_d3d12.cpp`.

A regression test in `tests/rhi_vulkan_tests.cpp` records two dispatches through the same pipeline with different output buffers, then reads both buffers. Both independently contain the expected indexed-indirect command `{indexCount=3, instanceCount=1, firstIndex=7, vertexOffset=5, firstInstance=0}`. The test passes on the RTX 4060.

## Remaining Vulkan shader-ingestion limitation

`VulkanDevice::CreateShader` still accepts only exact canonical shader source strings and selects their build-time SPIR-V modules; it does not compile arbitrary GLSL at runtime. Adding the top-down hierarchy kernel therefore requires a proper source-to-generated-SPIR-V registry for multiple approved compute kernels. Do not pass a new GLSL source until its matching SPIR-V module is built and registered. This is tracked in `docs/BACKEND_OPEN_TASKS.md` §3.5 and `research/black-mesh-rhi-compute-contract-proposal.md` §3.4.

## Next implementation sequence

1. Extend Vulkan's build-time shader registry to support multiple named/hashed compute sources and generated SPIR-V modules; unknown sources must still fail honestly.
2. Pack hierarchy nodes root-to-leaf into per-level buffers and remap node/cluster parent indices; verify the packed CPU representation against the existing flat and hierarchy oracles.
3. Add a hierarchy-node visibility kernel and a leaf/indirect-argument kernel. Dispatch one hierarchy level at a time with explicit visibility-buffer dependencies and a fresh binding snapshot per dispatch.
4. Verify exact GPU command readback against the CPU flat oracle on D3D12 and Vulkan before measuring timings or claiming a work-efficiency improvement.

## Verification

- Focused Debug `rhi_d3d12`: passed.
- Focused Debug `rhi_vulkan`: passed, including the new per-dispatch descriptor snapshot readback (`A=3/1/7/5`, `B=3/1/7/5`).
- Full Debug build + CTest: passed, 28/28 enabled tests; 1 disabled Intel Vulkan-iGPU test.
- Full Release build + CTest: passed, 28/28 enabled tests; 1 disabled Intel Vulkan-iGPU test.
- `git diff --check` reported no whitespace errors (only existing Git LF/CRLF working-copy warnings).
- No commit, push, reset, clean, or stash.

## Closeout supersession — 2026-11-15

The later closeout resolved the follow-on gaps recorded in this initial snapshot:

- The renderer now uses level-synchronous top-down hierarchy visibility propagation: parent-before-child packed nodes, one hierarchy dispatch per depth, then a leaf culling dispatch and fixed-count indexed-indirect draw. D3D12 and Vulkan integration tests pass with CPU flat/hierarchy oracle checks, repeated frames, transform rebuild, and pixel verification. Every node in each level is still dispatched; compacted visible-frontier scheduling remains open.
- Vulkan registers separate build-time SPIR-V modules for canonical flat-cull, hierarchy-visibility, and leaf-cull sources. Arbitrary runtime GLSL compilation and a general source-hash registry remain open.
- Root-parent sentinel indexing is range-safe across canonical/embedded HLSL/GLSL and generated SPIR-V.
- D3D12 device-removal fence sentinel handling detects `UINT64_MAX`, reports the device-removed reason, and uses bounded polling instead of treating device loss as completion or waiting indefinitely.
- Full Debug and Release builds pass; full Debug and Release CTest each pass 28/28 enabled tests. One Intel Vulkan-iGPU test remains disabled for its documented driver crash.

The authoritative current state is [HANDOFF-2026-11-15-closeout.md](HANDOFF-2026-11-15-closeout.md), [CURRENT_STATUS.md](../../CURRENT_STATUS.md), and [BACKEND_OPEN_TASKS.md](../../BACKEND_OPEN_TASKS.md).
