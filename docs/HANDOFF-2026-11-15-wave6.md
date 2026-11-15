# Black Engine handoff — 2026-11-15 (Wave 6: Black-Mesh compute-contract proposal)

> This wave is a design/documentation and verification pass. It does not implement GPU compute, indirect drawing, or frame-graph buffers. Current implementation snapshot: CURRENT_STATUS.md. Authoritative open-task ledger: BACKEND_OPEN_TASKS.md.

## Scope and outcome

Continued from Wave 5 / Black-Mesh Spike C. Audited the existing RHI v2.0, Frame Graph v0.3, Spike-A cluster layout, Spike-B hierarchy, and Spike-C CPU culling reference. Confirmed the GPU path is blocked by missing public compute pipeline/stage, storage-buffer binding, dispatch, buffer-state/barrier, indirect draw, readback-copy, and buffer-resource graph contracts.

Created `research/black-mesh-rhi-compute-contract-proposal.md` and indexed it in `research/README.md`. Updated `docs/CURRENT_STATUS.md`, `docs/BACKEND_OPEN_TASKS.md`, `docs/FRAME_GRAPH_CONTRACT.md`, and the verification snapshot in `docs/RHI_CONTRACT.md`.

## Proposal contents

- Compute shader stage and generation-checked compute-pipeline handle.
- Explicit storage-buffer layout/access declarations and range-checked bindings.
- Dispatch on the existing graphics queue initially; async compute and queue ownership are deferred.
- Whole-buffer tracked states and native D3D12/Vulkan dependencies.
- Indexed-indirect argument and optional count-buffer operations.
- Explicit GPU CopyBuffer to Readback memory and non-blocking host ReadBuffer after exact-fence completion; D3D12 readback heaps are not UAVs.
- Frame Graph v0.4 tagged texture/buffer resources, buffer hazards, and transition records; no buffer aliasing in the first version.
- CPU-oracle comparison, bounded-output overflow detection, real indirect execution, pixel checks, and separate GPU/CPU/end-to-end measurements.

### Spike-A ABI constraints captured

- Spike-A emits uint16 cluster-local indices, while the current RHI binds R32_UINT indices. The first GPU path must promote/repack the flattened cluster index stream to uint32; it cannot reinterpret the bytes.
- The 20-byte indirect argument record maps to the five D3D12/Vulkan indexed-indirect fields.
- The generated command uses cluster index offset/count and vertex offset. firstInstance/StartInstanceLocation identifies per-draw metadata; the Black-Mesh vertex shader must explicitly consume the system instance index because the existing 64-byte per-draw push-constant path cannot vary per indirect command.
- Vulkan and D3D12 instance-index semantics require native shader/API tests before relying on them.

## Approval boundary

The proposal is explicitly design-only. RHI_CONTRACT.md remains v2.0 and FRAME_GRAPH_CONTRACT.md remains v0.3. No backend implementation, capability-tier claim, or GPU benefit is asserted. Contract Owner approval is required before normative API growth or backend implementation.

## Verification performed

- Existing Debug CTest binaries: 27 registered, 26 enabled passed, 0 failed; rhi_vulkan_igpu remains disabled due the documented Intel driver crash.
- Existing Release CTest binaries: 27 registered, 26 enabled passed, 0 failed; same disabled test.
- Note: this wave changed documentation only, so these CTest runs are regression checks of the existing built binaries, not a fresh source rebuild.
- git diff --check passed; Git printed only the existing LF→CRLF working-copy warnings.
- New proposal and research index have no trailing whitespace; all referenced Spike reports exist.
- No reset, clean, checkout, commit, or push. All pre-existing user changes remain untouched.

## Next gate

Contract Owner reviews and approves/rejects the proposal's public surface and scope decisions. After approval, implement contract types and capability locks first, then D3D12, Vulkan, native oracle/readback/indirect tests, and only then Frame Graph v0.4 plus renderer integration. Depth-pyramid occlusion remains a separate later design gate.
