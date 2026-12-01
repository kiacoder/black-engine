# Black-Lab Research Pack — first executable implementation

> **2026-11-23 documentation navigation note:** This is **dated milestone / test-probe evidence**, not the latest whole-engine status. Use [CURRENT_STATUS](CURRENT_STATUS.md) for versions and qualified 81-test registry, [NEXT](NEXT.md) for active research, and the [modular-weather ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) for approved **design only**. Earlier pass counts are valid for their dated checkpoint, not automatically for the current worktree.


**Status:** 2026-11-23, uncommitted local working tree on THINKCOCO. All ten
research modules have executable first slices. The source of truth for
reproducible measurements is each suite's JSON manifest, not this document.

## Build and run

On Windows, configure and build the whole project once (the long research
suite invokes several already-built native test executables):

    cmake -S . -B build
    cmake --build build --config Release --target ALL_BUILD
    ctest --test-dir build -C Release -R "^black_lab_" --output-on-failure
    python tools/black_lab.py suite --modules research --backend d3d12
    python tools/black_lab.py suite --modules core --backend vulkan
    python tools/black_lab.py suite --modules all --backend d3d12
    python -m unittest discover -s tests -p test_black_lab_research_python.py -v

Same commands accept the Debug configuration once compiled; use
`--exe build/Debug/black_lab_native.exe` to select Debug for direct Python
suite invocation. `--output` accepts a unique run path. Never update a golden
image automatically; no run modifies source, shaders, or trusted baselines.

Core modules: 12. Research modules: 10. Total suites through `--modules all`:
22 distinct modules. There are now nine Black-Lab CTest entries, including
three native research policy/physics checks, two original GPU smoke cases,
two hermetic Python suites, original cross-API visual parity, and the
extended GPU research suite. The overall project registry grew to 77 entries.

## Ten modules — real assertions and remaining depth

| Name | Bounded experiment actually executing | Missing deeper instrumentation |
|---|---|---|
| GPU Race Hunter (`race_hunter`) | Production Black-Mesh CPU residency policy randomized 5,000 request/commit/touch/abandon/budget operations, replayed through two independent policy states; 60 real GPU frames with scene create/update/remove and concurrent native D3D12/Vulkan processes; same-seed image hash replay and monotonically advancing frame serials | Controlled injection of command-queue ordering, forced delayed GPU fences, descriptor lifetime races, true device-loss conditions |
| Shader Compiler Tournament (`shader_tournament`) | Extracts actual `kMatrixVertexHlsl` from the production source header, compiles it twice via Windows SDK FXC with `/Od` and `/O3`, checks both compiled DXBC containers and saves hashes; also renders a GPU smoke frame | Independent GLSL/SPIR-V compiler matrix, CPU shader value reference or explicit execution of *each* variant in the renderer |
| FrameGraph Chaos Scheduler (`framegraph_chaos`) | Production FrameGraph compiler creates 1,200 seeded valid pass DAGs, proves topological order and disjoint transient alias intervals, rejects an invalid read-before-write graph; runs existing FrameGraph regression | Runtime queue/barrier fault injection and multi-queue render equivalence |
| LOD Perceptual Judge (`lod_judge`) | Existing real Black-Mesh LOD policy and GPU atlas regressions + seven GPU camera captures with screen-edge-change telemetry | LOD-switching silhouette bounds, object-aligned motion vectors, seams/holes, temporal shimmer metric calibrated to distance and visibility |
| Photometric Accountant (`photometric_accountant`) | Production atmosphere CPU integration checks transmittance bounds at multiple altitudes and viewing angles, monotonic vertical altitude response, and sea-level spectral ordering; existing atmosphere physics suite | BRDF energy accounting with calibrated measured inputs; high-quality path-traced references with error bars |
| VRAM Endurance Lab (`vram_endurance`) | 32 real D3D12 and 32 Vulkan GPU frames with entity creation/deletion and renderer resize; collects actual process private bytes and renderer-reported transient-texture allocation, checks a 128 MiB peak-growth guard | Real DXGI/Vulkan dedicated memory budget/residency telemetry, per-resource allocations and fragmentation curves; guard must be calibrated per GPU |
| Pixel Family Tree (`pixel_family`) | Actual differential rendering: capture before/after deleting the showcase primary scene entity; requires nonzero changed pixels and outputs affected bounding rectangle and heatmap | Shader/light/BRDF pass-level attribution, triangle/page ID selection and full G-buffer readback |
| Atmosphere State Explorer (`atmosphere_explorer`) | Six real HDR GPU frames on D3D12 and Vulkan verifying exact LUT build counters after initialization, steady frame, Sun edit, steady frame, physics edit, steady frame; expects 1/1/1 → 1/1/2 → 2/2/3 | Larger randomized state graphs, altitude/resize cases, shader-level provenance and GPU validation events |
| Full-Buffer Backend Duel (`buffer_duel`) | Real D3D12/Vulkan raw captured scene RGB pixel, image-edge and thresholded luminance mask comparisons, with separate signal reports | Genuine *internal* HDR, depth, normal, object ID, shadow and HZB buffer export and comparisons; currently **does not** read those |
| Benchmark Scientist (`benchmark_scientist`) | 12 real Renderer CPU timing trials, 6 per A/B group, seeded random balanced order and per-trial median, bootstrap 95% CI for B-A using genuine renderer telemetry | GPU vs CPU pass attribution, system temperature/power normalization, hardware-specific calibrated thresholds, repetition across runs/hardware |

## Interpreting a PASS

A PASS means precisely that the described bounded experiment ran and its
invariants held. It **does not** mean the ultimate research concept is complete.
For example, the "Full-Buffer" module presently compares three *derived
swapchain signals*, not raw HDR/depth/ID/G-buffer resources. "VRAM" currently
measures CPU private memory and renderer transient allocation, not all physical
GPU VRAM. "GPU Race" uses real GPU process overlap and single-threaded
lifecycle mutation, not fault-injected hardware queue races.

An inconclusive benchmark CI is **not** a failure or a claimed speedup.
A "Benchmark Scientist" PASS means the measurement protocol ran, samples were
valid, and the uncertainty was reported. Do not copy only the PASS count as a
quality or performance guarantee.

## Initial verified evidence (Release, November 23, 2026)

- New native `black_lab_research_native` built successfully and its
  FrameGraph, Residency and Photometry CTest entries passed.
- Hermetic research Python tests: **7/7**, including deliberately inverted
  images, unchanged object ablation, skipped LUT invalidation, and abnormal
  native exit conditions. Existing hermetic core tests: **8/8**.
- The nine Black-Lab CTest entries: **9/9 PASS** in Release, including the
  ten-module research suite (**10/10 PASS**).
- Example research suite evidence:
  `build/black_lab_ctest_research_Release/summary.json`.
- FrameGraph Chaos: 1,200 seeded valid DAGs compiled and checked.
- Residency policy: 5,000 operations, including 531 successful commits and
  261 evictions in the recorded fixture.
- D3D12/Vulkan RGB parity: 624x441 raw showcase images, zero changed pixels.
- Initial A/B 95% bootstrap CI spans zero, so **no statistically reliable
  performance difference is claimed**.
- Thirty-two frame endurance runs on each API recorded roughly 10 MiB
  (D3D12) and 30 MiB (Vulkan) peak-minus-minimum *CPU private memory*
  variation. These are **not** measurements of GPU memory consumption.

## Next instruments to build (not implemented yet)

1. **HDR/depth/normal/object ID diagnostic export** via isolated readback
   paths and stable row/format conventions.
2. **First-diverging-pass tracer** across APIs using pass IDs, resource
   transitions and raw texture capture, then a per-object/triangle shader
   provenance channel.
3. **GPU scheduling/fault-injection seams** for deferred frees, delayed page
   arrivals, descriptor reuse, VRAM exhaustion and device recovery.
4. **True camera-swept Black-Mesh LOD tests** with per-object silhouettes,
   pixel-space bounds and frame-to-frame discontinuity thresholds.
5. **Shader compiler diversification** with offline GLSL/SPIR-V variants and
   CPU reference implementation for numerical equivalence.
6. **GPU dedicated-memory telemetry** and statistically controlled GPU pass
   benchmark runs with thermal and run-order controls.

**Safety for QA:** hardware-fault experiments must run with bounded workloads,
explicit timeouts and restoration of renderer state. No automatic commits,
pushes, modification of reviewed golden baselines, or source mutation of the
user's actual development tree.

## Final CTest acceptance update

Release **ALL_BUILD PASS**, 77 registered CTest entries, **76/76 enabled PASS** (one intentionally disabled Intel Vulkan iGPU). To avoid the previously documented Windows D3D12 wrapper issue, the two D3D12 RHI tests were run separately and both passed; the other 74 enabled checks passed together. New Black-Lab CTest entries **9/9 PASS in both Release and Debug** (the Debug research suite took approximately 57 seconds). Both new native harness executables compiled in Debug. This verifies the new test infrastructure in both configurations; it does **not** claim that every pre-existing Debug regression was rerun in this extension session.

## Combined end-to-end module acceptance

On the final Release combined invocation, `python tools/black_lab.py suite --modules all --backend d3d12 --output build/black_lab_runs/all-22-verified`, **all 22/22 modules passed** with exit code zero. Original core 12 and new research 10 share the same deterministic runner and JSON report; output at `build/black_lab_runs/all-22-verified/summary.json`. This is separate from the complete 76-enabled-test Release CTest acceptance and the 9/9 Debug Black-Lab CTest acceptance above. The limited first-slice coverage descriptions in this document still apply.
