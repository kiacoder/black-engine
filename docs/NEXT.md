# Next engineering checkpoint — 2026-11-16

This is the single active continuation handoff. Read `CURRENT_STATUS.md` first, then `BACKEND_OPEN_TASKS.md`. Older session notes are archived under `docs/archive/handoffs/`; do not treat them as current instructions.

## Repository checkpoint

- Path: `C:\Users\kiacoder\black-engine`
- Branch: `main`
- Latest committed code: `cbcf2fb` — avoid duplicate selected-LOD uploads.
- Current handoff change adds the persistent GPU LOD hierarchy/cluster-atlas builder and its tests, plus documentation updates.
- Expected uncommitted source files before closeout: `CMakeLists.txt`, `engine/black_mesh_gpu_lod.h`, `engine/black_mesh_gpu_lod.cpp`, `tests/black_mesh_gpu_lod_tests.cpp`; documentation files are also changed.
- No Git remote is configured. Commit locally; do not claim a push.

## Verified on THINKCOCO — NVIDIA RTX 4060 Laptop GPU

- Full Debug solution build: passed, exit code 0.
- Full Release solution build: passed, exit code 0.
- Debug CTest: 39 registered, 38 enabled passed, 0 failed, 1 disabled; 18.10 s.
- Release CTest: 39 registered, 38 enabled passed, 0 failed, 1 disabled; 7.99 s.
- Disabled test: `rhi_vulkan_igpu`. It is not counted as passed.
- D3D12 and Vulkan renderer GPU-culling integration tests pass.
- Focused GPU LOD atlas test passes in Debug and Release: 9 nodes, 1 root, 16 base clusters, 22 parent clusters, 38 total atlas clusters, 8 group links.
- Focused renderer test: 58/100 hierarchy nodes visited, 27 visible nodes, 5 levels; 17/296 clusters submitted; one GPU count-buffer indirect draw; CPU oracle, repeated frames, scene rebuild and presented-pixel checks pass.
- Existing compiler warnings remain: environment-variable deprecation warnings; D3D9 unused-parameter and Release size-conversion warnings.
- All builds/tests were serialized to protect workstation resources.

## Implemented milestones already committed

Recent code history, newest first:
- `cbcf2fb` — avoid duplicate selected-LOD uploads.
- `52a4400` — generate GPU frontier dispatch dimensions.
- `75788b0` — compact GPU hierarchy visibility frontier.
- `8d3c8c1` — add count-buffer indexed indirect draws.
- `98d1d9a` — tolerate irreducible spatial patches.
- `a74c2f9` — add renderer-owned continuous LOD runtime.
- `02a7675` — refine frontier to lossless source leaves.

The current GPU visibility path is no longer the old level-synchronous all-nodes dispatch. It compacts the visible node frontier per depth, generates dispatch dimensions from the active count, compacts visible cluster draw commands, and uses a GPU count-buffer indexed-indirect draw on D3D12/Vulkan.

The renderer owns a per-entity CPU continuous-LOD runtime. It evaluates actual world/view/projection inputs, viewport height and hysteresis; it updates selected geometry and uploads only when that geometry changes. D3D12/Vulkan renderer tests exercise camera near/far changes and the GPU culling oracle.

## New uncommitted work in this handoff

`black_mesh_gpu_lod` builds a persistent multi-resolution cluster atlas from the recursive spatial LOD source:
- lossless base clusters followed by simplified parent clusters;
- one node per spatial parent group, roots, finer child links and coarse representation cluster IDs;
- conservative bounds and local/cumulative geometric error;
- validation for group/source-triangle coverage, cluster geometry, bounds, links, reachability, cycles, numeric overflow and allocation failure;
- transactional output publication and deterministic rebuild.

The synthetic grid test reports 9 nodes, 1 root, 16 base clusters, 22 parent clusters and 8 links. It tests duplicate ownership and invalid-link rejection and verifies that failed rebuilds preserve the last valid output.

**Important boundary:** this atlas is CPU-built and validated. It is not yet uploaded/resident or consumed by renderer GPU LOD traversal. Current renderer LOD still selects CPU geometry and sends the selected mesh through the GPU cluster-culling path.

## Exact next engineering target

Integrate the persistent multi-resolution GPU LOD atlas into the renderer without regressing the existing CPU LOD oracle or compacted GPU culling path.

1. Review `engine/black_mesh_gpu_lod.h/.cpp` and the current renderer-owned runtime lifecycle.
2. Define the GPU atlas buffer layout, node/child/coarse-cluster records, root frontier and conservative error representation. Keep CPU/GPU layouts explicit and statically validated.
3. Upload the atlas once per source-mesh lifetime; do not rebuild/re-upload it every frame. Define ownership, cache keys, invalidation, device loss and fence-safe retirement.
4. Implement GPU LOD traversal that chooses either a node's coarse representation or its finer children from projected error. Make multi-view policy explicit.
5. Compact selected render clusters and feed them into the existing GPU visibility/culling and count-buffer indirect submission. Avoid a CPU mesh merge/re-upload in the steady-state path.
6. Preserve bounds/error conservatism, capacity overflow detection and fallback behavior. Zero-root, all-coarse, all-fine, mixed-depth and pathological input cases must be covered.
7. Compare selected coverage against the CPU `BlackMeshLodRuntime` oracle; require no missing source coverage, no duplicate ownership, no false-negative visible geometry, stable hysteresis and crack-free tested transitions.
8. Verify D3D12 and Vulkan, repeated frames, camera movement, transform/scene mutation, device recovery and presented pixels.
9. Measure upload bytes/time, traversal nodes, selected clusters, dispatch count, draw count, GPU time and resident bytes. Compare against the current CPU-selected-mesh path; do not infer a speedup from isolated compute timings.

Do not jump to HZB, visibility-buffer/material resolve or streaming before this GPU-resident LOD selection path is correct and measured.

## Remaining product-scale gates

- Curved/non-planar/multi-patch seam handling and full attribute/material semantics.
- Robust base cluster balancing before replacing Morton ingestion.
- Production mesh import and versioned Black-Mesh asset payload.
- HZB occlusion with conservative forward-Z handling.
- Visibility-buffer rasterization and material resolve.
- Virtualized page residency, async streaming, eviction and constrained-memory recovery.
- Repeatable 10M+ triangle no-manual-LOD acceptance scene and honest performance/VRAM/image-quality measurements.

## Standard verification commands

Run from a Visual Studio Developer PowerShell at the repository root:

```powershell
cmake --build build --config Debug --parallel 1
ctest --test-dir build -C Debug --output-on-failure -j 1

cmake --build build --config Release --parallel 1
ctest --test-dir build -C Release --output-on-failure -j 1

git diff --check
git status --short --branch
git log -8 --oneline
```

Keep the disabled Intel Vulkan-iGPU test visible in all test counts. Never call a disabled test a pass. Do not push: no remote is configured.
