# World GI v12 traversal experiment (2026-12-01)

Candidate: fixed-axis slabs, per-ray invariant hoisting, lazy leaf metadata and incremental triangle addresses. Native build, four SPIR-V validations and GI atlas GPU tests passed. Vulkan v12 and DX12 with original traversal each passed five 360p captures with zero pixel differences against GIW9. All-API v12 encountered DX12 pipeline creation HRESULT 0x8007000E; cause not established; original HLSL path restored.

## Paired Vulkan 720p benchmark

48 frames per run, same scene and GI configuration, AB then BA order. Reference is saved GIW11 executable, not GIW9.

| Pair | Reference GPU median | Candidate GPU median | Candidate change |
|---|---:|---:|---:|
| 1 | 15.161 ms | 16.879 ms | +11.33% |
| 2 | 17.238 ms | 16.275 ms | -5.59% |

Paired results disagree in direction; no proven speedup. All 192 measured frames exceeded 8.333 ms. Candidate is not performance-qualified. Saved both traversal candidates and reference executable under v99_gi_world_v12_checkpoint. Retain the prior generator as active source rather than promoting unproven changes. New paired benchmark tool is retained. Next step: measure per-pass GPU cost and design conservative reusable visibility candidate sets; keep exact fallback for uncertainty.
