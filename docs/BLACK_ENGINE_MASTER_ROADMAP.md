# Black Engine — Master Development Roadmap

## Native editor milestone (2026-12-29)

The native Windows editor has scoped evidence for static-mesh picking, hierarchical object authoring, transforms/material editing, independent props, workspace and preferences, portable project persistence, checked asset browsing/import and background save/recovery/open. This advances, but does not close, the full roadmap: arbitrary foreign-format cooking, global IDs, GPU streaming, complete physical adapter and accessibility qualification and general plug-in/MCP control remain open. [Implementation and evidence](BLACK_ENGINE_EDITOR.md) · [public issue register](PUBLIC_ISSUES.md) · [benchmarks](PUBLIC_BENCHMARKS.md). Earlier checkbox targets retain their broader meaning rather than being marked complete on narrow test evidence.

## Current audit boundary (2026-12-25)

The 24–25 December repair cycle closed 100/179 scoped reported findings; 79 remain (GPU 35, Core 44). This is an audit reconciliation, not completion of the independent feature roadmap. Minimal native Windows editor, verified accessibility, developer tools, browser preview, repository and test scopes have concrete evidence. [Current status](CURRENT_STATUS.md) · [audit retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) · [next checkpoint](NEXT.md).

**Essential interchange Batch 8:** [Native Scene PBR animation and format fidelity](BLACK_ASSET_INTERCHANGE_BATCH_08.md) closes ordinary GPU-resident PBR/shadow rendering, 8-influence GLB/glTF/FBX skinning, FBX texture and blendshape support, quantization subset and OBJ/MTL normal maps. [Batch 9 production acceptance plan](BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md) covers versioned cook/editor/runtime, broad asset coverage and platform qualification; remaining unsupported render modes are explicit.

**Essential interchange Batch 7:** [GPU-resident animation, state transitions, root motion and morphs](BLACK_ASSET_INTERCHANGE_BATCH_07.md). Native D3D12/Vulkan flat preview consumes GPU-deformed vertices directly; CPU fallback, 32-character checks and larger rigs are verified. Dedicated flat preview history; ordinary native PBR superseded by Batch 8 above.

**Essential interchange Batch 6:** [FBX rig, GPU compute skinning and native playback](BLACK_ASSET_INTERCHANGE_BATCH_06.md). D3D12/Vulkan native readbacks and CPU oracle parity verified; historical synchronous diagnostic path retained; superseded by resident preview above.

**Essential interchange Batch 5:** [GLB/glTF native skeletal CPU skinning](BLACK_ASSET_INTERCHANGE_BATCH_05.md) verifies four-influence vertex deformation, joint matrices and native Scene pose replacement against original Blender data. FBX skinning, morphs, runtime/GPU playback and full acceptance remain open.

**Project history:** [Founding dates, development phases and evidence](BLACK_ENGINE_HISTORY.md) · [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Essential interchange Batch 3:** [Sparse accessors, normals/colors, material maps, FBX motion and JPEG](BLACK_ASSET_INTERCHANGE_BATCH_03.md). Full rigged animation, editable scene hierarchy, visual/cook qualification and remaining semantic features are still required.

**Essential interchange Batch 4:** [GLB/glTF native transform animation](BLACK_ASSET_INTERCHANGE_BATCH_04.md) supports LINEAR, STEP and CUBICSPLINE on immutable CPU node poses. Skinning, morphs, editable scene linkage and visual/cook qualification remain open.

**Essential interchange Batch 2:** [Multi-part static import, material libraries, evidence and full-coverage gates](BLACK_ASSET_INTERCHANGE_BATCH_02.md). Do not declare complete format support until all qualified feature gates are met.

**Essential interchange Batch 1:** [Supported CPU subset, CLI, validation and remaining gates](BLACK_ASSET_INTERCHANGE_BATCH_01.md). GLB/glTF, FBX and OBJ/MTL static ingestion verified; scene editing, cooked launch and visual/GPU parity are not claimed.

**Asset pipeline expansion (2026-12-22):** [BAP-F001–F098 and shared foundations](BLACK_ASSET_PIPELINE_ROADMAP.md) are selected future scope, overlapping earlier asset tasks. Do not inflate historical totals or count these as implementations.

**Research track:** [AI Creator benchmark protocol](research/AI_CREATOR_BENCHMARK_PROTOCOL.md). The five cases are proposals and do not add completed implementation milestones.

## Proposed v1 release gate (2026-12-21)

The [v1 acceptance plan](BLACK_ENGINE_V1_RELEASE_GATES.md) prioritizes a clean import-to-play workflow over a line-count target. This changes neither historical task totals nor current support claims.


## Playable sky integration checkpoint (2026-12-20)

Shared cumulus art is integrated in the local Windows Vulkan preview. The editor must consume the scene API and preserve valid settings on an invalid edit. No new roadmap task counts, platform-completion claims or public-release status follow from this milestone.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

## Future systems and discoveries — 2026-12-16

The [future systems roadmap](BLACK_ENGINE_FUTURE_SYSTEMS_ROADMAP.md) records the console-hosted editor, Black Studio VR, Black Compute CPU/server workers, Black Live cross-device collaboration and Black Device Simulator. Adds 140 open FUT tasks across five areas. Total roadmap inventory: 1,171 entries (746 historical + 64 LNX + 221 UNI + 140 FUT), with overlapping dependencies. No mandatory hardware purchases; Apple deferred; console/VR claims require real-device evidence and authorized access. First preserve Windows and finish Linux presentation; prototype bounded CPU build workers and shared editor contracts. Server capacity is unverified; no deployment or release authorized by this document.

## Universal platform expansion — 2026-12-16

The [universal platform roadmap](BLACK_ENGINE_UNIVERSAL_ROADMAP.md) adds 221 UNI tasks across 10 areas, covering all 54 selected technologies, PC/mobile/web/XR/handheld/console/embedded targets and capability-tiered rendering. Apple targets are deferred indefinitely (no Mac/iPhone development or paid Apple requirements); proprietary console work requires legitimate SDK and hardware access. Pre-FUT inventory: 1,031 task entries (746 historical + 64 LNX + 221 UNI; overlapping dependencies are not independent implementation claims). Continue Linux presentation and Windows regression first, then Android/web and modern backend parity. No new release or support claim.

## Linux native platform expansion — 2026-12-16

A separate **64-task Linux support track (LNX-001–LNX-064)** has been proposed, spanning portable OS abstractions, first-party Wayland and X11 windowing, Vulkan loader/surface/presentation, real engine parity, CI, distro testing and release qualification. **LNX-001/002/003 are verified complete; 61 tasks remain open**; they extend the 2026-12-08 inventory of 746 tasks across 38 areas rather than silently altering that historical snapshot. Full Linux graphics is **not implemented**. Start with [full Linux roadmap](BLACK_ENGINE_LINUX_ROADMAP.md), [platform build limitations](PLATFORM_BUILD.md), then [active next work](NEXT.md).

## Public preview status (2026-12-08)

The public preview is available; roadmap entries below still describe development goals and acceptance gates. [Public preview guide](PUBLIC_PREVIEW.md).

## Current BVG checkpoint (2026-12-08)

**Current-scene V58: 60/68 original, 61/71 expanded.** Best archived result: 61/68 and 62/71. V46 remains the accepted experimental baseline. Current BVG priority: isolate lighting failures and repeat the p99 check on the verified scene pair without changing thresholds. No roadmap completion or release status changes. [Current evidence and gate ledger](BVG_CURRENT_EVIDENCE.md).


Consolidated: 2026-12-08. Checkpoint: Black Horizon v31 / Station 04 v63 / BVG V58 diagnostics. Status: local development, not release-qualified.

## Scope and inventory

- 746 tasks across 38 development areas: 291 original tasks in 21 areas, 215 earlier future tasks in 11 areas, and 240 new creative-toolchain tasks in 6 areas.
- P0: immediate blocker; P1: important development; P2: advanced feature; P3: longer-term expansion.
- Original IDs and priorities retained. Unchecked means implementation or qualification remains open, including partially implemented prototypes. The future section is a proposal, not an implementation claim.
- This consolidated backlog supplements existing design contracts and does not override the master plan.

## BVG-driven renderer repair V56 - 2026-12-06

Residual lighting audit: 60 spatially stratified receiver samples across LFX-001/002/003/006/007 checked 409 unique opaque shadow texels: 408 match, 1 repeats the known V37 LFX-002 subpixel-coverage ambiguity, 0 missing casters. LFX-004 chroma: 52/52 pixels reproduce; direct-only threshold 6, GI-residual 0, neither isolated component 46; chroma is non-additive and the mask remains open. LFX-008: all 15 underlit pixels select chart 1 and exact chart replay matches (max scaled RGB error 1.573421e-6); regional probe reintegration also predicts the low value closely, but is not path-traced ground truth. Current candidate still 59/68; all 7 LFX masks remain failed.

Performance: matched same-build no-chart50/chart50 captures (executable SHA-256 `284269...`, same scene/flags otherwise, 48 steady frames) measured 11.384656/12.818492 ms vs 11.367168/13.067457 ms for summed median/p99. Difference is negligible; both fail 8.333333/10.416667 ms limits, so chart-50 is not the cause. The same current executable with V46 live-queue-vector flags passes both timing gates at 7.829728/7.988779 ms, but that capture is ungated and does not include chart-50. Next: test chart-50 with the queue-vector path and verify image equivalence/Visual Guardian. No production shader/default changes, no threshold relaxation, no promotion, no commit/push. [V56 evidence](BLACK_ENGINE_BVG_REPAIR_V56.md).

## BVG-driven renderer repair V55 - 2026-12-06

Independent deferred-shader volume/probe replay: **74/74** sampled volume receivers match the GI-on minus matched GI-zero capture (max scaled error 2.723056e-6; p95 1.112675e-6; median 5.878051e-9). Full contact inventory: 56 chart + 2 triangle + 74 volume = 132 unique pixels; no oriented selections. Zero budget exhaustion/unresolved weight. Initial 11/74 replay was an audit-only BVH walker bug (internal-node children skipped); fixed to shader preorder/escape semantics and guarded by 2/2 unit tests. No production shader/default changes. Evidence: [V55 report](BLACK_ENGINE_BVG_REPAIR_V55.md), machine report (local-only evidence: `artifacts/visual_guardian/v55_volume_probe_audit_verified.json`). Next work is tracked in V56 above.

## BVG-driven renderer repair V54 - 2026-12-06

Path-aware GI witness replay resolves chart-47 mismatch: triangle 3 takes precedence, scaled error 7.029e-7. 268/268 search comparisons exact; at this checkpoint, 58 non-volume receivers were validated and 74 volume receivers remained open (closed in V55). Chart-50 candidate rejected (seven LFX gates still open); LFX007 102/102 sampled shadow texels match, one separate LFX002 sample repeats V37 subpixel ambiguity. No default changes. [Evidence](BLACK_ENGINE_BVG_REPAIR_V54.md).

## BVG-driven renderer repair V53 - 2026-12-06

Eight native captures; four diagnostic A/B comparisons, 19 exact non-reflection buffers each and exact queue membership. Main/side/close final reflection queries 6362/2187/3603, zero empty-list/full-fallback/budget exhaustion. No V52 promotion. [Evidence](BLACK_ENGINE_BVG_REPAIR_V53.md).

## BVG-driven renderer repair V52 - 2026-12-05

Opt-in exact empty cached-list early return; 21,147/81,103 unknown field entries empty (not executed-ray frequency). 960 native frames, 13x97 exact file comparisons, dense and V27 telemetry exact. Main candidate medians 7.965/7.965ms vs four baseline medians 7.923–7.966ms; faster 720p runs not sufficient for promotion. Both Guardian reports 61/68, all 3 performance gates pass; 54/54 CTests. Keep experimental; V46 baseline. [Evidence](BLACK_ENGINE_BVG_REPAIR_V52.md).

## BVG-driven renderer repair V51 - 2026-12-05

Bounded repeatability harness, all preflights 0% utilization and <=65C, one safe preflight stop/resume. Four main baseline runs: median of medians 7.946ms, MAD .012ms, pooled p99 10.720ms, 62/224 frames over budget. Tail and 720p variance persist. [Evidence](BLACK_ENGINE_BVG_REPAIR_V51.md). Next V53/V54 actual reflected workload telemetry and physically grounded lighting evidence; avoid speculative reflection micro-optimization.

## BVG-driven renderer repair V50 - 2026-12-05

Opt-in zero direct-contribution reflection branch tested on 9x80 frames. Nine 97-file exact comparisons and dense/V27 telemetry exact, but main GPU median 9.060ms and p99 15.959ms; Guardian 59/68, two performance failures alongside seven unchanged lighting candidates. Timing variability also present in baseline. Reject promotion; retain V46 baseline. 53/53 CTests pass. [Evidence](BLACK_ENGINE_BVG_REPAIR_V50.md).

## BVG-driven renderer repair V49 - 2026-12-05

Read-only timestamp-aligned driver telemetry: 295 complete samples, actual 31ms interval, 17 unique nearest samples across 56 frames, weak clock correlation (-.2701), no causal confirmation. One incomplete terminal sample excluded, all frames retained. Monitor capture exact against same-build base. [Evidence](BLACK_ENGINE_BVG_REPAIR_V49.md). Next V51/V52 repeatable timing qualification and reflection GI workload/certified cache optimization.

## BVG-driven renderer repair V48 - 2026-12-05

Opt-in aligned vector reads for planar reflection. Nine 97-file exact comparisons, dense results/V27 telemetry exact, no extra allocation. Main reflection median 2.016→1.989ms; whole-command gain not consistent across views/repeats. Main deferred median 7.892ms/p99 10.470ms; 61/68 Guardian gates, all three performance gates pass; 53/53 CTests. Keep experimental, V46 remains baseline. [Evidence](BLACK_ENGINE_BVG_REPAIR_V48.md).

## BVG-driven renderer repair V47 - 2026-12-05

All eight V46 main budget failures contiguous frames 8..15, slow/other median 10.442/7.908ms; geometry, resolve, queue, sun and planar scale together 1.30–1.39x. Common GPU performance-state hypothesis unproven without clock telemetry. No outlier removal. [Evidence](BLACK_ENGINE_BVG_REPAIR_V47.md). Next V49/V50 synchronized clock/state diagnostics and actual reflection shader work reduction.

## BVG-driven renderer repair V46 - 2026-12-05

Opt-in final-only forward diagnostic (not a renderer speedup). Native whole-command deferred-only main median 7.922ms passes 8.333ms budget, p99 10.528ms does not; full diagnostic baselines 9.691/9.711ms. Nine 97-file exact comparisons include final forward reference, dense/V27 telemetry exact, all performance gates pass, 61/68 quality unchanged. 53/53 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V46.md).

## BVG-driven renderer repair V45 - 2026-12-05

Paired V44 scope accounting identifies redundant diagnostic forward pass 1.770ms main; estimated deferred command 7.890ms, signed residual .032ms. [Evidence](BLACK_ENGINE_BVG_REPAIR_V45.md). Next V47/V48 actual renderer tail and planar reflection/geometry/traversal optimization; preserve diagnostic reference and seven LFX investigations.

## BVG-driven renderer repair V44 - 2026-12-05

Opt-in vector-alias BVH trace, existing aligned geometry allocation; all nine strict comparisons and dense/V27 telemetry exact. Profile trace 2.252→2.073ms, native whole-command 9.842→9.655ms main, both 720p views improve; all three views improve vs both A repeats. Full gate 61/68, summed-pass median 7.831ms and p99 7.980ms pass; whole-command still above 8.333ms. 52/52 CTests and separate native tests pass. Seven LFX candidates remain; no default promotion. [Evidence](BLACK_ENGINE_BVG_REPAIR_V44.md).

## BVG-driven renderer repair V43 - 2026-12-05

Exact 16-byte-aligned geometry prefix proof for 97,111 BVH nodes and 146,860 triangles; no extra allocation. Eight CPU tests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V43.md).

## BVG-driven renderer repair V42 - 2026-12-05

Weighted traversal ordering native A/B/A all nine comparisons exact. Main/close improve, side whole-command neutral/slightly worse; main trace 2.372→2.253ms. Summed median 8.041ms, full gate 61/68. [Evidence](BLACK_ENGINE_BVG_REPAIR_V42.md).

## BVG-driven renderer repair V41 - 2026-12-05

Seven queue ordering policies compared on actual V40 order plus archived telemetry; weighted key selected and tested in V42. [Evidence](BLACK_ENGINE_BVG_REPAIR_V41.md). Next V45/V46 whole-command gap and bounded traversal optimization, retain geometry-qualified lighting work.

## BVG-driven renderer repair V40 - 2026-12-05

Opt-in compact queue parallel prefix and result-map reuse: prefix 0.29256→0.004896 ms, 1080p queue payload 33.63→25.72 MiB; same-build nine strict comparisons and forced overflow pass, 48 native scan cases and 51/51 CTests pass. Full gate 61/68, all performance gates pass (summed-pass median 8.168 ms), whole-command main 10.006 ms. Seven LFX candidates unchanged, not promoted. [Evidence](BLACK_ENGINE_BVG_REPAIR_V40.md).

## BVG-driven renderer repair V39 - 2026-12-05

Native five-stage queue profiling: trace ~81–82% stage sum; serial prefix ~0.26–0.29 ms. [Evidence](BLACK_ENGINE_BVG_REPAIR_V39.md). Next V41 actual queued workload and V42 alternative ordering.

## BVG-driven renderer repair V38 - 2026-12-05

Opt-in Vulkan fused G-buffer compute receiver extraction removes both receiver render targets and raster prepass; queue payload 96.91→33.63 MiB at 1080p (-65.30%, -83.65% vs V32). Nine same-build strict comparisons and full dense records exact; V27 telemetry exact. Whole-command GPU main 10.279→10.284 ms (neutral), side slight regression; no speedup claim. Full gate 60/68, median summed 8.460 ms, p99 8.625 ms passes. Native uniform/depth ABI and empty scene test, Release/shader sync, 51/51 selected CTests pass. Not promoted. [Evidence](BLACK_ENGINE_BVG_REPAIR_V38.md).

## BVG-driven renderer repair V37 - 2026-12-05

Atlas mismatch traced to subpixel coverage sensitivity: 1/256-texel shift reproduces orange caster depth; projected vertex rounding reverses edge inclusion at the center. Original mismatch retained, no shadow-bias change or threshold relaxation. [Evidence](BLACK_ENGINE_BVG_REPAIR_V37.md). Next V39/V40 queue stage profiling and bounded work/bandwidth optimization, remaining physically grounded lighting attribution.

## BVG-driven renderer repair V36 - 2026-12-04

- Vulkan direct sampled receiver inputs eliminate both copies, save 63.28 MiB queue payload at 1080p. Nine strict comparisons and native negative/empty-queue test pass. Main whole-command GPU median 11.860→10.392 ms; summed-pass median 8.490 ms (target 8.333), summed-pass p99 9.827 ms passes. Full quality 60/68, unchanged LFX masks. Not promoted.
- Evidence: BLACK_ENGINE_BVG_REPAIR_V36.md; artifacts/visual_guardian/v36_qualification.json.

## BVG-driven renderer repair V35 - 2026-12-04

- Replayed all 26,613 LFX mask occurrences against matched GI-zero control. Three physically certified false-lit taps corrected by guarded bias-cap experiment, native witness error <=6.437e-9; broader LFX masks increased, so rejected promotion. All 15 underlit witnesses consistent with regional integration, not independent physical truth. One unresolved atlas mismatch.
- Evidence: BLACK_ENGINE_BVG_REPAIR_V35.md. Next V37: atlas/visibility attribution and targeted repair. V38: receiver-prepass elimination or fusion, exact input parity and whole-command qualification.
- Release/shader sync, 50/50 selected CTests and separate native GPU test pass; defaults unchanged.

## BVG-driven renderer repair V34 - 2026-12-04

Bounded sparse GPU queue payload -45.48MiB at 1080p (-22.1%), all-or-nothing overflow fallback exact. Whole-command GPU median A/B/A2 13.946/11.530/14.029ms main, 8.840/7.894/8.688 side, 10.218/8.245/10.114 close; p99 improves versus both references in this sweep. 10 successful 80-frame captures, 49/49 targeted CTests, no promotion. CPU record rises main/side; 8.33ms quality budget remains unmet. [Evidence](BLACK_ENGINE_BVG_REPAIR_V34.md).

## BVG-driven renderer repair V33 - 2026-12-04

Strict same-build A/B/A all three views: 96 files exact across original repeats, six queued comparisons pass including motion/temporal HDR and V27 telemetry membership. Forced overflow exact fallback. Fixed queue timing accounting in Guardian. Full authored-camera gate 59 pass/9 fail both A/B: seven identical LFX failures and two timing thresholds. No relaxation/default promotion; prior V32 nondeterminism not reproduced but cause unknown. [Evidence](BLACK_ENGINE_BVG_REPAIR_V33.md).

## BVG-driven renderer repair V32 - 2026-12-04

Opt-in native Vulkan Station 04 resolve integrates live queue: combined GPU median 7.636->5.480ms main1080, 4.154->3.309ms side720, 5.428->3.436ms close720 repeat. Three final HDR/display exact; main/side and close repeat all captured motion/temporal bytes exact. Initial close motion HDR discrepancy max 4.77e-7 retained; original baseline repeat differs on checked frame, queued repeat exact. Close repeat p99 regressed 6.724->8.371ms. 47/47 selected CTests and Release pass. No promotion; full quality, failure/tail/VRAM qualification remains. [Evidence](BLACK_ENGINE_BVG_REPAIR_V32.md).

## BVG-driven renderer repair V31 - 2026-12-04

GPU receiver prepass, 2304-bucket histogram/prefix/scatter, indirect traversal and per-frame result publication. Final-frame queue memberships 139358/41598/49168 exact against archived diagnostic traces; no duplicates, call/blocked/exhausted totals match per pixel. Seven generated shaders validated. GPU-only queue construction; conservative prototype memory ~205.7MiB at 1080p excluding readbacks. [Evidence](BLACK_ENGINE_BVG_REPAIR_V31.md).

## BVG-driven renderer repair V30 - 2026-12-04

Native Vulkan isolated fine-cache traversal replay on RTX 4060: row-major vs hybrid 4.367->2.843ms main1080, 2.535->2.185ms side720, 2.996->2.210ms close720. 72 timed dispatches, six warmups, exact per-receiver state/counter words. CPU prebuilt queue and surrogate shading normals; no live classification, HDR equivalence, end-to-end speedup or baseline promotion. Release and 46 selected CTests pass. [Evidence](BLACK_ENGINE_BVG_REPAIR_V30.md).

## BVG-driven renderer repair V29 - 2026-12-04

Six archived traces: GIW8/BFR1 pre-traversal feature classifier matches full-BVH call counts on 460248 receiver-mode observations. Hybrid grouping reduces fine-cache node-slot proxy by 36.77%/52.28%/38.71% main/side/close vs raster; known fallback membership, no actual subgroup claims. Four new unit tests pass. [Evidence](BLACK_ENGINE_BVG_REPAIR_V29.md).

## BVG-driven renderer repair V28 - 2026-12-04

Offline sparse queue feasibility on six hash-verified V27 traces. Fine cache queue covers 6.72%/4.51%/5.34% of pixels; row-major node-slot proxy changes +5.41%/-9.53%/+2.58% main/side/close, triangle proxy improves. Naive compaction not justified by sparsity alone. Four new unit tests and two targeted CTests pass. No native renderer change or promotion. [Evidence](BLACK_ENGINE_BVG_REPAIR_V28.md).

## BVG-driven renderer repair V27 - 2026-12-03

Actual diagnostic GPU traversal counts across three views; 1080p full BVH 15.715M nodes, cached 21.754M, 8.128M triangle tests, no budget exhaustion. V26 fine reduces total nodes 14.21%, triangles 2.78%, exact state counts. BFS1 selective 105 cells/139 rays, 992052 bytes, 10008 fresh CPU segments with -36.36% node visits, zero visibility/budget mismatches. Three native sentinel pairs exact to archived outputs; no meaningful resolve improvement, no promotion. 94 BVG tests,35 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V27.md).

## BVG-driven renderer repair V26 - 2026-12-03

Optional narrow shell and BFR1 510-pair refined cache (1.26MiB). 65280 CPU segments, zero visibility mismatches. Cached leaf-candidate upper bound -23.96% main1080, -22.13% side720, -19.47% close720. Four same-binary native comparisons exact; side older-shader HDR max difference 4.77e-7, strict byte gate fails. Main1080 resolve 7.353->7.299ms but p99 worsens; all fine summed medians worse than archived originals. No promotion. 90 BVG tests,32 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V26.md).

## BVG-driven renderer repair V25 - 2026-12-03

Two held-out 720p camera views: 1587646 chart lookups and 1840765 unambiguous direct BRDF pixels, zero mismatches; zero negative GI. Same-binary fallback diagnostic close view 4.475->.465ms resolve, 47210 changed HDR pixels all in fallback region, on HDR exact to original. Compile-out comparison close failed two outliers; retained. 41 ranked source receivers, soil/teal top candidates. 88 BVG tests, 29 CTests. No production shading change or promotion. [Evidence](BLACK_ENGINE_BVG_REPAIR_V25.md).

## BVG-driven renderer repair V24 - 2026-12-03

All 55 V23 sharp-boundary witnesses source-matched; 54 improve contrast vs regional integration. Coarse lattices rejected, BTG2 edge-concentrated sampling retains 8050 samples and 579920 bytes. Both native audits pass; boundary sample mean error further down 30%/55%, 244/545 changed HDR pixels vs V23. Original six ridge centers remain absent. Sharp boundaries -7/-17, dark ridges +2/+3. Median 7.393/10.914ms, no promotion. 85 BVG tests, 26 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V24.md).

## BVG-driven renderer repair V23 - 2026-12-03

BTG1 arbitrary triangle GI lattice on four blue equipment faces: 8050 samples, 579920 bytes. Both native audits pass: 271/603 changed HDR pixels, zero outside triangle coverage or prior rectangles; targeted regional model error down 98.93/98.76%, all six prior ridge centers disappear. GI-zero 15 buffers exact. Dark ridges net -5/-19, sharp boundaries +15/+11. Median 7.662/10.797ms; 720p tail and 1080p timing gates fail. No promotion. 82 BVG tests, 24 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V23.md).

## BVG-driven renderer repair V22 - 2026-12-03

Quarter-meter oriented spatial masks and early rejection: 99.54% fewer candidate checks, four native audits pass with 15 buffers each bit-identical. Early median 7.405/10.723ms, p99 7.759/11.173ms; 1080p timing still fails. Six newly flagged dark ridge centers unchanged, source witnesses on blue.glb; regional model finds fallback underlighting at 720p and chart47 overlighting at 1080p. No shading repair or promotion. 79 BVG tests, 22 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V22.md).

## BVG-driven renderer repair V21 - 2026-12-03

Oriented GI expansion 60 patches, 26496 texels, 1.82MiB across five assets; 16 prior patches preserved. Both native audits pass: 235/530 changed pixels, zero outside or on prior patches, 78/96 source-matched reference samples, mean model error reduced 98.6/97.0%. One source edge ambiguity excluded. GI-zero 15 buffers exact. Sharp boundaries down 11/13, dark ridges up 1/3; median 7.637/10.993ms. No promotion, 1080p budget unmet. 76 BVG tests, 19 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V21.md).

## BVG-driven renderer repair V20 - 2026-12-03

Oriented GI BOG1 cache: 16 source-derived teal bevel patches, 5368 texels, 387584 bytes. Native 69/127 changed HDR pixels at 720p/1080p, zero outside intended regions; 15/15 transition contrast signs corrected vs regional model, mean error -96.5%. GI-zero 15 buffers bit-identical. Contacts 1389->1379 / 2280->2265. Median 7.418/10.946ms; 1080p timing still fails. Inventory 60 eligible patches across 5 assets; no general defect claim. 74 default tests + 1 optional, 18 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V20.md).

## BVG-driven renderer repair V19 - 2026-12-03

V18 native 720p/1080p validated: chart-delta audit 6465/14602 changed HDR pixels, zero outside refined regions, direct and chart oracles pass. 7.413/10.918ms summed-pass median; 1080p timing fails, 720p contacts increase. New oriented GI audit: all 15 chart transition pairs on teal.glb 10.9-degree bevel reverse contrast relative to the regional model. Diagnose consistent fallback next, no baseline promotion. BVG 4.8, 72 default tests + 1 optional, 16 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V19.md).

## BVG-driven renderer repair V18 - 2026-12-03

V17 full-frame GI-zero oracle passes (2,064,344 unambiguous, zero mismatches). GI contact audit: 900 same-chart and 15 chart-boundary pairs. Four whole charts refined within existing ABI, 145 unchanged, 261223 texels. CPU receiver-model contrast error reduced 60% on refined pairs; archived preview GI-only 5486->5414, contacts 1889->1877, sharp boundaries 14315->14331. Native qualification blocked by busy GPU. 70 selftests, 15 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V18.md).

## BVG-driven renderer repair V17 - 2026-12-03

Local contact FP64 replay 1646/1646 matched pixels; 471 visibility-dominated, 367 sunlight-dominated pairs. Independent targeted 64 taps confirm seven false-lit decisions, zero with compact primitive slopes + 5mm metric bias. Optional native policy 5 matches all 863 predicted pair deltas within 5.635e-7 but grows broader review masks; 1080p timing fails, GI-zero qualification deferred. No promotion. BVG 4.6 65 selftests, 13 CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V17.md).

## BVG-driven renderer repair V16 - 2026-12-03

Scaled FP16 fourth attachment halves memory, 13 buffers match V15 at both resolutions, 48/48 sampled visibility and normal checks pass. Median 7.386/10.772ms; p99 worsens and 1080p misses budget. New contact attribution matches 1778 near-page candidates: 863 direct-dominated, 587 GI-dominated, 328 mixed. 514 far-page candidates excluded. V12 remains preferred. [Evidence](BLACK_ENGINE_BVG_REPAIR_V16.md).

## BVG-driven renderer repair V15 - 2026-12-03

Vulkan four-target fused G-buffer primitive depth slopes: independent sun-tap and normal audits pass at both resolutions (0/24 failures each; max normal errors .403/.539 degrees); near visibility exact, V12 flag-off replay 13 buffers exact. 720p 61/68, median 7.735ms; 1080p 62/71, median 11.032ms fails 8.33ms target. Several review masks increase; V12 stays preferred. 59 BVG selftests, native build and shader checks pass. [Evidence](BLACK_ENGINE_BVG_REPAIR_V15.md).

## BVG-driven renderer repair V14 - 2026-12-03

Independent 384-tap projected-mesh audit: 0 atlas errors >2cm; connected receiver patches classify 78.14% filter weight. Optional shaded-normal fallback reduces sampled interval failures 16 (V12) -> 5/3 (V13) -> 1 (V14); 720p 61/68, median 7.337ms, p99 8.540ms, near visibility unchanged. Remaining review failures and one geometry sample; V12 stays preferred. 56 BVG selftests, native build and shader checks pass. Flag-off replay blocked by GPU utilization, 1080p pending. [Evidence](BLACK_ENGINE_BVG_REPAIR_V14.md).

## BVG-driven renderer repair V13 - 2026-12-03

Optional far-page slope cap and coherent depth-quad experiments: 24/24 source receivers matched; clear-ray sample mean .561 -> .855 / .877, blocked samples unchanged, near visibility exact. 720p 61/68 / 60/68; median 7.749 / 7.389ms, coherent p99 10.943ms fails. Several review masks increase; V12 remains preferred. BVG adds standalone far-receiver-audit, 51 selftests passed; native builds and shader validation pass. 1080p and full native regression pending. [Evidence](BLACK_ENGINE_BVG_REPAIR_V13.md).

## BVG-driven renderer repair V12 - 2026-12-03

Optional 128m secondary sun shadow page, unchanged near atlas and visibility. Zero outside receivers at both resolutions; 384/384 sampled source mesh depths within 2cm, max 6.33mm. 1080p far chromatic candidates 604 to zero (23 near remain); contacts mostly improved outdoors. Native 720p 7.322ms median, 1080p 10.462ms; final BVG 61/68 and attributed 63/74, direct oracle 2071200 comparisons zero mismatches. Remaining filtering/contact and 1080p budgets open. 21/21 targeted CTests. [Evidence](BLACK_ENGINE_BVG_REPAIR_V12.md).

## BVG-driven renderer repair V11 - 2026-12-02

28 sampled acne taps traced to discarded receiver normals (21.24mm error; atlas agrees with source within .091mm). One-sided reconstruction removes V10's eight acne candidates. Receiver-only optional path: 59/66 at 720p 7.539ms, 60/69 at 1080p 10.710ms. Direct oracles 916625 and 2071200 unambiguous comparisons, zero mismatches; 21/21 targeted CTests. V9 remains faster reference; remaining review and 1080p timing failures open. [Evidence](BLACK_ENGINE_BVG_REPAIR_V11.md).

## BVG-driven renderer repair V10 - 2026-12-02

Rejected optional 5mm metric-bias experiment: 720p 7.291ms median but 58/66 checks, introduces eight acne candidate pixels and increases boundary/contact candidates. V9 remains preferred experimental candidate. Release build, 17 standalone tests and five targeted CTests passed. [Evidence](BLACK_ENGINE_BVG_REPAIR_V10.md).

## BVG-driven renderer repair V9 - 2026-12-02

149 mesh-derived filtered GI charts; 1080p GI-only candidates 11901 to 5484, 219513 new chart receiver pixels verified by independent FP64 lookup. Native 720p 7.302ms, 1080p 10.449ms median; 21/21 targeted CTests. Contact candidates increased slightly; seven lighting review gates remain, plus 1080p timing failures. [Evidence](BLACK_ENGINE_BVG_REPAIR_V9.md).

## BVG-driven renderer repair V8 - 2026-12-02

Opt-in filtered world-surface GI and four-sample rectangular area-light candidate. Wheel bright streak and boundary masks zero at both resolutions, vent boundary candidates reduced over 91%. Native 720p 59/66 at 7.684ms median, 1080p 60/69 at 11.033ms; matched attribution 61/72. Independent 1080p direct oracle 2,071,035 comparisons, zero mismatches; 20/20 targeted CTests. Seven lighting review failures and two 1080p performance failures remain (plus two attribution review failures). No threshold changes or baseline promotion. [Evidence](BLACK_ENGINE_BVG_REPAIR_V8.md).

## Black Visual Guardian V4 lighting forensics - 2026-12-02

CPU-only geometry/material-aware multiscale lighting review LFX-000..008 plus matched GI-zero LFX-009..011. Archived 720p now 62/70 and 1080p 64/76; cart/vent/orange case defects localized at both resolutions, non-leaf GI invariant passes. Sampled opaque-mesh point-atlas oracle 75/75 texels match. 60 archived/selftest cases, three targeted CTests, 300 component-label parity cases passed; no new dependencies. Review findings are not proven defects; renderer unchanged and repairs remain open. [Evidence](BLACK_VISUAL_GUARDIAN_V4_LIGHTING_FORENSICS.md).

## BVG-driven renderer repair V7 - 2026-12-02

Optional host staging and cached-coherent Vulkan readback preference; 1080p host readback/staging median 223.441 to 4.686 ms; latest 1080p 62/64 checks, 11.633ms median, 12.233ms p99, 1.050 pacing ratio passes. Final 720p without optional --clear-cert 61/61, 8.132ms median, 8.538ms p99. All six captures 99/99 raw files exact vs V6. 19 selected CTests and native legacy MRT passed. Remaining 1080p budgets and geometry audit. [Evidence](BLACK_ENGINE_BVG_REPAIR_V7.md).

## BVG-driven renderer repair V6 - 2026-12-02

Stable explicit depth-quad reconstruction and regularized grazing receiver-plane correction: 1080p direct oracle 2,073,073/2,073,073 unambiguous comparisons pass, max scaled error .000593. Matched full/selective 1080p 99/99 raw files byte-identical; new BVG-TMP-004 strict repeatability rejects archived V5 and passes V6. 720p 61/61, 8.229ms median, 9.104ms p99; 1080p selective 61/64, three performance failures remain. Nineteen selected CTests passed. [Evidence](BLACK_ENGINE_BVG_REPAIR_V6.md).

## BVG-driven renderer repair V5 - 2026-12-02

Follow-up qualification: both full and selective 720p runs 60/60, summed medians 8.206/8.223 ms. 1080p 60/63 each; final-only pacing control 1.102 ratio. Measured copy bytes reduced 66.35%; strict paired raw equality fails (6/18 of 99 changed files), same-pose HDR alternates within tolerance. Independent 1080p GI-zero oracle one mismatch of 2,073,073 unambiguous samples, traced to graphite.glb triangle 699. Nineteen selected CTests passed; 1080p timing, strict repeatability and oracle discrepancy remain open.

Legacy native two-target MRT regression passed. Exact zero-angular local-light rejection in GI and reflected shaders; 720p 59/60, 8.667ms summed medians, 10.335ms p99, eight final buffers byte-identical. Optional selective diagnostic readback and separate transfer telemetry implemented, compiled and CPU-tested; native 1080p qualification initially skipped by thermal gate. Six targeted CTests passed. Remaining performance budget and exact intersection audit open. [Evidence](BLACK_ENGINE_BVG_REPAIR_V5.md).

## BVG-driven renderer repair V4 - 2026-12-02

Optional Vulkan three-target geometry/emission fusion, eight final buffers byte-identical at both resolutions. Native 720p 59/60 (8.723ms median, 9.849ms p99), 1080p 60/63 (13.198ms median, 20.318ms p99). 45 BVG selftests and six targeted CTests passed; legacy standalone GPU test compiled but thermal preflight skipped execution. Remaining timing failures and geometry intersection audit open. [Evidence](BLACK_ENGINE_BVG_REPAIR_V4.md).

## BVG-driven renderer repair V3 - 2026-12-02

Optional conservative frustum culling removes median 45 draws/492995 triangles per main and emission pass; eight final buffers byte-identical at both resolutions. CPU 100000 randomized cases, zero rejection disagreement. Native 720p 59/60 (9.241ms median, 10.212ms p99), 1080p 60/63 (13.050ms median, 27.839ms p99). BVG now diagnoses correlated multi-pass spikes and rejects incomplete timing inputs; 44 software tests and five CTests passed. Rejected shader candidates reverted. Remaining timing failures and geometry intersection audit open. [Evidence](BLACK_ENGINE_BVG_REPAIR_V3.md).

## BVG-driven renderer repair V2 - 2026-12-02

Conservative boundary-shell GI leaf cache, 80,000 FP64 ray comparisons zero disagreements; byte-identical native HDR/glass/reflection/display at both resolutions. Narrow 720p 59/60 checks, median 9.634 ms, p99 9.960 ms (pass); final 1080p 61/63, median 13.603 ms, p99 20.029 ms, pacing ratio 1.473 (pass). Optional --boundary-gi; remaining median and 1080p p99 budget failures, historical unpaired timings. Rejected hoist preserved; Release and four targeted CTests passed. [Evidence](BLACK_ENGINE_BVG_REPAIR_V2.md).

## BVG-driven renderer repair V1 - 2026-12-02

Four visual failures repaired at both 720p and 1080p without relaxing thresholds. Native oracle 921297 unambiguous pixels, zero mismatches; GI/emission controls passed. Exact traversal and planar prepass reduced 720p summed median passes from 15.821 to 10.968 ms; final display differs at most one code value from full repair reference. 720p 54/56 and 1080p 56/59 checks pass; performance budgets and 1080p pacing remain open. Half-resolution GI and triangle-cache experiments rejected and preserved. UV findings classified as constant samples, overlaps remain broad-phase candidates. Final build, 43 BVG tests and six CTests passed. [Evidence](BLACK_ENGINE_BVG_REPAIR_V1.md).

## Black Visual Guardian V3 - 2026-12-02

Standalone CLI and portable source distribution, 59-check main gate, native static and motion checks passed, native GI/emission controls, independent FP64 analytic and native direct oracles, generated GLB worlds, X-Ray/asset/UV/diagnosis, seeded fuzzing/minimization, disposable worktree bisect and Pareto analysis. 43/43 tests; noncontact native lab 1,396,200 direct pixel comparisons zero misses, exact light scale/order controls. Station 53/59 passes; native GI-zero oracle one discrepancy above tolerance remains open. See [V3 evidence](BLACK_VISUAL_GUARDIAN_V3.md) and [standalone manual](BLACK_VISUAL_GUARDIAN_STANDALONE.md).

## Black Visual Guardian V2 - 2026-12-02

Up to 56 checks (50 base, 3 cross-resolution, 3 temporal). Native Release build and 29/29 checker tests passed; archived scale consistency 3/3, mean code error .956/255. Forensic replay 47/53 passed; six failures including new p99 gate. Regression ledger: eight recovered checks, no comparable pass-to-fail changes. HTML, JSON and SHA-256 fingerprints saved. Eight-frame native temporal mode compiled but GPU preflight blocked; no native temporal qualification. Next qualify temporal mode, add analytic metamorphic fixtures, object IDs and independent transport oracle. [Evidence](BLACK_VISUAL_GUARDIAN_V2.md).

## Black Visual Guardian V1 - 2026-12-02

Deterministic native Station 04 graphics gate with 46 checks, stable IDs, JSON, pixel masks, independent Fresnel/planar oracle and thermal-guarded runner. Fresh 720p run automatically rejected five known visual/performance defects (41/46 passed); archived 1080p same outcome, 78133 unambiguous planar samples with zero mismatches. Checker tests 21/21; focused CTest 4/4. Fixed fixture, not general graphics correctness certification; temporal, UV, intersection and independent transport validation remain open. [Contract and evidence](BLACK_VISUAL_GUARDIAN.md).

## Visual repair V4 — GI and environment — 2026-12-02

Five native render/inspect/revise runs restored baked probe GI, atmospheric diffuse and surface sun attenuation, shadowed/emissive planar reflections, filmic spatial AA and tagged foliage transmission. Matched 720p near-black count 120351→2982; 10086 leaf pixels median radiance +85.75%, no nonleaf changes above 1e-5; 1080p 121111 visible glass pixels, zero unexpected changes. Focused CTest 15/15. Final image still not accepted: ceiling hotspot, uneven lighting, exterior and reflection limitations. Main GI + planar medians 17.416 ms at 1080p exceed 120 FPS budget. Next fix fixture lighting/probe coverage, sky and shadow quality, then independent GI and reflection optimization. [Evidence](BLACK_ENGINE_VISUAL_REPAIR_V4_GI.md).

## Visual repair V3 — glass — 2026-12-02

All 34 formerly skipped glass draws now submitted in opt-in native Vulkan thin-glass pass with dielectric Fresnel, authored tint, SSR and opaque-depth rejection. Optional half-resolution planar reflection for selected Station window plane restores off-screen reflected geometry; 720p fixed window reflection-effect coverage 1126→36572 of 36851 visible pixels, opaque HDR byte-identical across modes. 720p/1080p planar captures passed coverage checks, 13/13 focused CTests. Reflection shading remains direct-only, landscape still poorly illuminated; GI/environment, full refraction, multi-plane/layer support and production integration remain open. [Evidence](BLACK_ENGINE_VISUAL_REPAIR_V3_GLASS.md).

## Visual repair V2 — 2026-12-02

Native authored 16-light static point atlas qualified in matched 720p scene captures: 96 faces, 127457 pixels with direct light reduced, median resolve 0.162064→0.164608 ms, static raster 42.512576 ms. Independent authored emissive raster and resolve implemented; final same-shader paired runs pass with identical point atlas and 19210 emissive pixels, maximum scaled HDR-addition error 5.96e-8. Initial repeatability discrepancy remains unexplained. Emission raster 0.827408 ms; no indirect transport claim. GI, environment, residual shadow defects, transparency and production integration remain open. [Evidence](BLACK_ENGINE_VISUAL_REPAIR_V2.md).

## Visual repair V1 — 2026-12-02

Prioritize visual correctness before new features. Opt-in diagnostic front-face correction and receiver-plane slope bias native verified at 720p: 35037→563 back-facing pixels, floor ROI visibility std 11.09→0. Visual gate passes; exterior residual artifacts remain. Static authored point shadow atlas implemented and Release compiled; native test blocked by GPU temperature. GI, environment, emissive, transparency, contact shadows and material polish remain open. [Evidence](BLACK_ENGINE_VISUAL_REPAIR_V1.md).

## Renderer foundations V6.2 — 2026-12-02

Implemented opt-in continuous tent PCF (16 weighted comparisons), 6cm/3cm bias modes and fractional CPU verifier. All six native Vulkan benchmarks (720p/1080p, hard/6cm PCF/3cm PCF) passed; 8,568,130 unambiguous mask checks, zero mismatches beyond tolerance. 6cm PCF visibility pass 0.060/0.125248 ms at 720p/1080p; all six screenshots inspected. Peak sampled GPU 76.74 C, no cutoff. Retain 6cm comparison baseline; receiver-plane bias, geometry accuracy, virtualized atlas and production integration remain open. [Evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V6_2.md).

## Renderer foundations V6.1 — 2026-12-02

Opt-in native Vulkan separate sun visibility pass consumes G-buffer depth and static bounded D32 sun map, writes RGBA8 mask consumed by clustered PBR. 128 lights/720p, 884755 unambiguous CPU visibility checks, zero mismatches; 4 raw disagreements in excluded edge cases. Visibility 0.023824 ms, lighting resolve 0.186352 ms, initial full map raster 13.985440 ms once. Independent removed-sun radiance oracle passed; hard edges/window speckle remain. CTest 7/7. Next filtered bias/coverage and persistent clipmap integration, then local shadows/GI. Production unchanged. [Evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V6_1.md).

## Renderer foundations V5.4 — 2026-12-02

Persistent device-local axis and transformed-light buffers: two allocations and 79 reuses over 80 frames; dynamic 129/513-light native Vulkan 720p fixtures match all-light and CSR final outputs byte-for-byte. 538,573 CSR memberships checked, zero omissions. 513-light assignment/resolve medians 0.01424/0.526512 ms vs 2.474464 ms brute-force resolve; 6308 vs 1758072 metadata bytes. Focused CTest 5/5, temperature guarded. Fixed-size synchronous fixture only; intermediate-frame parity, max capacity, frame-slot lifecycle, native edge cases and production/D3D12 remain open. Next shadow visibility separation. [Evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V5_4.md).

## Renderer foundations V5.3 — 2026-12-02

Opt-in Vulkan GPU axis-mask assignment plus deferred PBR resolve. Native 128-light 720p/1080p captures bit-identical to saved V5.2 controls; 375,091 CSR memberships checked, zero omissions. 1080p CPU prep 0.0071 ms vs prior 1.469 ms CSR build, GPU assignment 0.0154 ms and resolve 0.5813 ms; metadata 2404 vs 1227484 bytes. Prior controls reused, not contemporaneous timing pairs. Focused CTest 5/5. Next bounded persistent buffers and many-light stress, then shadow/GI separation. Production unchanged. [Evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V5_3.md).

## Renderer foundations V5.2 — 2026-12-02

Opt-in native Vulkan BDL1 fragment resolve consumes original scalable world-space lights and CPU depth-sliced CSR via two SSBOs. Three real-scene pairs (16/128 lights, 720p/1080p) bit-identical to forced all-light mode; 11,700,233 independent contributing light-pixel pairs, zero omissions. 128-light 1080p resolve 1.376→0.467 ms; CPU list build 1.469 ms, so no whole-frame speedup claim. Original V4 HDR capture exact. Native 128-light capacity demonstrated; 4096 not native-qualified. Next GPU-generated assignment, bounded frame resources, fallback/edge fixtures and repeated timings. Production path unchanged. [Evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V5_2.md).

## Renderer foundations V5.1 — 2026-12-02

Bounded CPU packed CSR light-list ABI reuses BEP012 conservative depth clustering, up to 4096 lights, explicit all-light overflow/out-of-domain fallback. Final Release CTest 3/3; 65,536,000 membership checks, zero omissions, 512 exact scalar BRDF sums, verified indexed ID4095. Synthetic CPU candidates reduced 99.51%; no GPU speedup claim. Next: native Vulkan scalable light buffers and packed-table shader consumer, exact camera mapping, fallback and native comparison. Production/V4 unchanged; roadmap tasks remain open. [Evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V5_1.md).

## Renderer foundations checkpoint (2026-12-01, v4)

- Vulkan MRT, material G-buffer, per-pass timing, transient allocations and frame-graph hazards implemented in isolated native fixtures (v1/v2); v3 adds depth reconstruction and HDR direct PBR. V4 adds opt-in conservative 32x32 tiled lighting, about 60.5% fewer tile-light candidates, zero changed HDR pixels in two matched 720p/1080p pairs, 315,934 CPU oracle checks and 3/3 rebuilt targeted tests. Timing not consistently improved after CPU cost. [V4 evidence](BLACK_ENGINE_RENDERER_FOUNDATIONS_V4.md).
- RHI-1, RHI-2 and SHD-10 stay open: production integration, larger light lists, GPU depth-cluster assignment and D3D12 qualification remain pending. Next: scalable indexed light storage and bounded overflow, depth slicing, then separate shadow visibility and GI reconstruction.

## Current baseline and engineering rules

- Station 04 v63: 2,635,790 source triangles, 146,860 local GI triangles, zero degenerate triangles in latest export; 16 repaired views and 12 interior camera clearance checks passed. Full runtime collision qualification remains open.
- Repaired scene measured 25.420 ms median GPU time at 720p with tight static GI and local reflections, or about 39.3 GPU-equivalent FPS, not displayed FPS. Rejected five-ray footprint filter cost 44.521 ms and only partially softened the streak.
- Goal: sustainable native 1080p 120 FPS at comparable quality (8.333 ms/frame). No claim of Unreal superiority.
- Black Mesh 1.0 scoped static virtual geometry accepted. Full PBR streamed integration remains open. Static Vulkan GI and reflections are prototypes. Dynamic geometry, complete TAA, D3D12 parity and dense moving-cloud performance remain open.
- Historical repository inspection: 1,023 collapsed git status entries before research checkpoints. Renderer source baseline d85b696 predates current local implementation; first research-only checkpoint 6c6a409 has been pushed. No reset, clean, commit, push or release without explicit approval.
- Keep stable IDs, mark completed only with evidence, record dependencies, status, date and limitations. Preserve working reference implementations and rejected experiment evidence.
- Every implementation batch: inspect source/contracts, checkpoint, implement, compile, test, inspect native screenshots where applicable, benchmark warmed moving workloads with comparable settings, document results. Monitor GPU temperature. Keep Black Studio deferred until the rendering foundations are ready.

## Suggested dependency order

1. LAB / REL / OPS: evidence, baseline snapshots and known failures; ENV visual defect repairs.
2. RHI-1/2 and PERF-1/2 before GI-2/3/4 and REF-1/2; then BU motion and reconstruction.
3. BM-1/2 before expanded virtualized geometry integration, material and lighting parity.
4. ATM / CLOUD / FOG / WORLD: scalable planetary rendering and moving-workload qualification.
5. ASSET / CORE / PHYS / FX: gameplay and content foundations; then STUDIO.
6. REL: public release and matched comparative benchmarks.

## Area index

| Area | Tasks | Scope |
|---|---:|---|
| ENV - Project Horizon — environment and visual quality | 20 | Original |
| GI - Black Horizon — global illumination | 17 | Original |
| REF - Real-time reflections and transparency | 13 | Original |
| SHD - Lighting and virtualized shadows | 14 | Original |
| MAT - Next-generation PBR materials | 15 | Original |
| BM - Black Mesh — virtualized geometry | 16 | Original |
| BU - Black Upscale — temporal rendering | 13 | Original |
| ATM - Physical atmosphere and sky | 12 | Original |
| CLOUD - Planetary volumetric clouds | 14 | Original |
| FOG - Fog and volumetric effects | 11 | Original |
| POST - Cinematic post-processing | 10 | Original |
| WORLD - Terrain, vegetation and large worlds | 15 | Original |
| RHI - Renderer and GPU infrastructure | 16 | Original |
| PERF - Performance — Road to 120 FPS | 15 | Original |
| ASSET - Asset pipeline and scene management | 13 | Original |
| PHYS - Black Rupture — physics and destruction | 11 | Original |
| FX - Black Matter — particles and VFX | 8 | Original |
| CORE - Gameplay, animation and audio | 13 | Original |
| STUDIO - Black Studio — visual editor (deferred) | 14 | Original |
| LAB - Black Lab, AI tools and automated testing | 13 | Original |
| REL - Platform support, documentation and release | 18 | Original |
| VIS - Expanded visual quality and accessibility | 20 | Future |
| RT - Advanced light transport research | 18 | Future |
| GPU - Advanced GPU and rendering research | 20 | Future |
| DATA - Asset scalability and content build | 19 | Future |
| SIM - Simulation and runtime systems | 20 | Future |
| NET - Networking and online services | 14 | Future |
| EDIT - Advanced creator workflow | 20 | Future |
| PORT - Future platform and deployment | 19 | Future |
| OPS - Reliability, engineering governance and release expansion | 25 | Future |
| AI - AI-assisted development and scene diagnostics | 20 | Future |
| DEMO - Showcases, benchmarks and acceptance | 20 | Future |
| CINE - Black Cinema — cinematic sequencer and timeline | 41 | Creative expansion |
| ANIM - Animation runtime, rigging and character tools | 33 | Creative expansion |
| PROC - Code-first procedural 3D modeling and geometry generation | 49 | Creative expansion |
| AIM - AI model integration, generators and engine control | 47 | Creative expansion |
| D2 - 2D game engine and hybrid 2D/3D rendering | 39 | Creative expansion |
| A2 - 2D animation, motion graphics and hybrid cinematics | 31 | Creative expansion |

**Priority totals:** 31 P0, 356 P1, 278 P2, 81 P3.

## Original roadmap

## 1. Project Horizon — environment and visual quality (ENV)

- [ ] **ENV-1** [P0] Fix unnatural GI streaks on floors, walls and ceilings
- [ ] **ENV-2** [P0] Audit all furniture and prop collisions
- [ ] **ENV-3** [P1] Improve bedding, pillows, blankets and mattresses
- [ ] **ENV-4** [P1] Add realistic fabric textures and stitching
- [ ] **ENV-5** [P1] Improve chairs, desks, cabinets and equipment models
- [ ] **ENV-6** [P1] Add realistic wear, scratches, dust and fingerprints
- [ ] **ENV-7** [P1] Fix stretched textures and incorrect UV proportions
- [ ] **ENV-8** [P1] Improve indoor plant geometry and leaf shading
- [ ] **ENV-9** [P1] Improve wall and ceiling architectural detail
- [ ] **ENV-10** [P1] Furnish empty rooms and corridors
- [ ] **ENV-11** [P1] Add skirting boards, switches, sockets and cable conduits
- [ ] **ENV-12** [P1] Improve ventilation ducts and ceiling fixtures
- [ ] **ENV-13** [P1] Improve exterior walls, entrances and roofing
- [ ] **ENV-14** [P1] Improve solar panels and electrical infrastructure
- [ ] **ENV-15** [P1] Reduce repetitive ground and mountain textures
- [ ] **ENV-16** [P1] Improve trees, rocks, grass and undergrowth
- [ ] **ENV-17** [P1] Add believable paths and outdoor working areas
- [ ] **ENV-18** [P1] Improve environmental storytelling and personal belongings
- [ ] **ENV-19** [P2] Add operational equipment displays and animations
- [ ] **ENV-20** [P2] Build additional interior and outdoor showcase scenes

## 2. Black Horizon — global illumination (GI)

- [ ] **GI-1** [P0] Eliminate hard probe-visibility discontinuities
- [ ] **GI-2** [P0] Implement dedicated reduced-resolution GI evaluation
- [ ] **GI-3** [P0] Implement depth and normal-aware GI reconstruction
- [ ] **GI-4** [P0] Profile expensive GI shader stages independently
- [ ] **GI-5** [P1] Implement temporal GI accumulation and history rejection
- [ ] **GI-6** [P1] Improve probe placement near walls and floors
- [ ] **GI-7** [P1] Prevent light leakage through thin geometry
- [ ] **GI-8** [P1] Improve irradiance interpolation and energy conservation
- [ ] **GI-9** [P1] Optimize GI cache memory and fallback traversal
- [ ] **GI-10** [P1] Support moving objects in optimized GI
- [ ] **GI-11** [P1] Support real-time changes to lights
- [ ] **GI-12** [P1] Improve multiple-bounce indirect lighting
- [ ] **GI-13** [P1] Implement scalable GI across larger environments
- [ ] **GI-14** [P2] Investigate surface-cache and radiance-cache architecture
- [ ] **GI-15** [P2] Investigate hardware-accelerated GI ray queries
- [ ] **GI-16** [P2] Implement high-quality path-traced reference mode
- [ ] **GI-17** [P0] Port optimized GI features to D3D12

## 3. Real-time reflections and transparency (REF)

- [ ] **REF-1** [P0] Move reflections out of expensive full-resolution material shaders
- [ ] **REF-2** [P1] Implement depth-aware reflection reconstruction
- [ ] **REF-3** [P1] Implement roughness-aware reflection filtering
- [ ] **REF-4** [P1] Improve secondary-hit material and texture shading
- [ ] **REF-5** [P1] Support moving geometry in reflections
- [ ] **REF-6** [P1] Implement temporal reflection denoising
- [ ] **REF-7** [P1] Improve glass transmission and Fresnel response
- [ ] **REF-8** [P1] Implement physically plausible refraction
- [ ] **REF-9** [P1] Support transparent surfaces in GI and weather
- [ ] **REF-10** [P1] Fix transparency sorting and coverage policies
- [ ] **REF-11** [P2] Implement screen-space reflection fallback
- [ ] **REF-12** [P2] Investigate hardware ray-traced reflections
- [ ] **REF-13** [P1] Validate reflections and transparency on both native APIs

## 4. Lighting and virtualized shadows (SHD)

- [ ] **SHD-1** [P0] Reduce advanced soft-shadow GPU cost
- [ ] **SHD-2** [P1] Implement realistic contact-hardening shadows
- [ ] **SHD-3** [P1] Implement screen-space contact shadows
- [ ] **SHD-4** [P1] Fix point-light cubemap seam filtering
- [ ] **SHD-5** [P1] Improve shadow bias and eliminate acne
- [ ] **SHD-6** [P1] Eliminate detached and floating shadows
- [ ] **SHD-7** [P1] Improve virtualized shadow page allocation
- [ ] **SHD-8** [P1] Improve shadow cache invalidation for moving casters
- [ ] **SHD-9** [P1] Optimize shadow draw submission and caster culling
- [ ] **SHD-10** [P1] Improve clustered light assignment
- [ ] **SHD-11** [P1] Support larger numbers of shadow-casting lights
- [ ] **SHD-12** [P1] Improve physical lighting units and exposure calibration
- [ ] **SHD-13** [P2] Implement area lights and realistic fixture emission
- [ ] **SHD-14** [P2] Support IES light profiles

## 5. Next-generation PBR materials (MAT)

- [ ] **MAT-1** [P1] Calibrate physically based BRDF against reference renders
- [ ] **MAT-2** [P1] Improve dielectric and metallic shading
- [ ] **MAT-3** [P1] Implement physically filtered GGX image-based lighting
- [ ] **MAT-4** [P1] Improve normal-map quality and tangent-space correctness
- [ ] **MAT-5** [P1] Improve texture mipmapping and anisotropic filtering
- [ ] **MAT-6** [P1] Add specular anti-aliasing
- [ ] **MAT-7** [P1] Build reusable realistic material library
- [ ] **MAT-8** [P1] Improve material instance parameters and inheritance
- [ ] **MAT-9** [P1] Implement fabric sheen and microfibers
- [ ] **MAT-10** [P2] Implement clear-coat shading
- [ ] **MAT-11** [P2] Implement anisotropic brushed-metal shading
- [ ] **MAT-12** [P2] Implement subsurface scattering
- [ ] **MAT-13** [P2] Implement parallax and relief mapping
- [ ] **MAT-14** [P2] Implement layered materials, dirt and wetness
- [ ] **MAT-15** [P2] Implement efficient decals

## 6. Black Mesh — virtualized geometry (BM)

- [ ] **BM-1** [P0] Unify native PBR rendering with streamed Black Mesh geometry
- [ ] **BM-2** [P0] Implement actual streamed LOD selection in Project Horizon
- [ ] **BM-3** [P1] Improve GPU cluster-frontier selection
- [ ] **BM-4** [P1] Improve hierarchical occlusion culling
- [ ] **BM-5** [P1] Optimize cluster sizes and page organization
- [ ] **BM-6** [P1] Reduce CPU draw preparation overhead
- [ ] **BM-7** [P1] Improve page-request prioritization and prefetching
- [ ] **BM-8** [P1] Optimize GPU page-cache memory usage
- [ ] **BM-9** [P1] Improve LOD transitions and eliminate popping
- [ ] **BM-10** [P1] Validate unique high-density photogrammetry geometry
- [ ] **BM-11** [P1] Improve complex topology and seam handling
- [ ] **BM-12** [P1] Support alpha-tested vegetation
- [ ] **BM-13** [P2] Support animated and deformable geometry
- [ ] **BM-14** [P2] Support displacement and adaptive tessellation
- [ ] **BM-15** [P2] Support world-scale geometry streaming
- [ ] **BM-16** [P2] Integrate virtualized geometry with GI and shadows

## 7. Black Upscale — temporal rendering (BU)

- [ ] **BU-1** [P0] Implement subpixel projection jitter
- [ ] **BU-2** [P0] Correct jitter-sensitive GI, shadow and weather reconstruction
- [ ] **BU-3** [P1] Implement per-object motion vectors
- [ ] **BU-4** [P1] Improve depth-based disocclusion detection
- [ ] **BU-5** [P1] Implement reactive material masks
- [ ] **BU-6** [P1] Reduce temporal ghosting
- [ ] **BU-7** [P1] Reduce foliage and fine-detail shimmering
- [ ] **BU-8** [P1] Complete production TAA
- [ ] **BU-9** [P1] Implement temporal upscaling
- [ ] **BU-10** [P1] Implement dynamic resolution scaling
- [ ] **BU-11** [P2] Improve reconstruction sharpening
- [ ] **BU-12** [P2] Investigate motion-compensated frame generation
- [ ] **BU-13** [P1] Benchmark temporal reconstruction against native resolution

## 8. Physical atmosphere and sky (ATM)

- [ ] **ATM-1** [P1] Improve atmospheric scattering accuracy
- [ ] **ATM-2** [P1] Improve aerial perspective across all materials
- [ ] **ATM-3** [P1] Optimize atmosphere LUT generation and refresh
- [ ] **ATM-4** [P1] Improve atmosphere cache reuse during camera movement
- [ ] **ATM-5** [P1] Fix ground-to-space visual transitions
- [ ] **ATM-6** [P1] Improve horizon and lower-hemisphere rendering
- [ ] **ATM-7** [P1] Unify atmosphere, clouds and fog transport
- [ ] **ATM-8** [P1] Improve atmospheric Sun and sky irradiance
- [ ] **ATM-9** [P2] Implement physically plausible night sky
- [ ] **ATM-10** [P2] Improve sunrise, sunset and twilight
- [ ] **ATM-11** [P2] Add Moon and star rendering
- [ ] **ATM-12** [P2] Implement planetary atmosphere presets

## 9. Planetary volumetric clouds (CLOUD)

- [ ] **CLOUD-1** [P0] Optimize dense moving-cloud GPU performance
- [ ] **CLOUD-2** [P0] Fix unexplained Vulkan HDR determinism failures
- [ ] **CLOUD-3** [P1] Implement hierarchical empty-space skipping
- [ ] **CLOUD-4** [P1] Improve adaptive cloud ray marching
- [ ] **CLOUD-5** [P1] Optimize cloud sunlight transport reuse
- [ ] **CLOUD-6** [P1] Improve cloud temporal reconstruction
- [ ] **CLOUD-7** [P1] Improve cloud self-shadowing and multiple scattering
- [ ] **CLOUD-8** [P1] Improve cloud appearance from above and below
- [ ] **CLOUD-9** [P1] Eliminate temporal flickering and cloud-edge artifacts
- [ ] **CLOUD-10** [P1] Implement world-space weather maps
- [ ] **CLOUD-11** [P1] Implement scalable planetary cloud layers
- [ ] **CLOUD-12** [P2] Improve cumulus, stratus and cirrus providers
- [ ] **CLOUD-13** [P2] Implement cloud shadows on terrain and buildings
- [ ] **CLOUD-14** [P2] Implement storm clouds and dynamic weather fronts

## 10. Fog and volumetric effects (FOG)

- [ ] **FOG-1** [P1] Finish production exponential height fog
- [ ] **FOG-2** [P1] Fix fog blending at geometry and sky boundaries
- [ ] **FOG-3** [P1] Improve local fog volumes
- [ ] **FOG-4** [P1] Implement efficient froxel-based volumetric lighting
- [ ] **FOG-5** [P1] Improve volumetric fog shadows
- [ ] **FOG-6** [P1] Support multiple overlapping fog layers
- [ ] **FOG-7** [P1] Integrate fog with glass and transparent materials
- [ ] **FOG-8** [P2] Implement realistic light shafts
- [ ] **FOG-9** [P2] Implement indoor dust and atmospheric haze
- [ ] **FOG-10** [P2] Implement scalable smoke volumes
- [ ] **FOG-11** [P2] Add fog and cloud quality presets

## 11. Cinematic post-processing (POST)

- [ ] **POST-1** [P1] Implement proper multiresolution HDR bloom
- [ ] **POST-2** [P1] Implement histogram-based automatic exposure
- [ ] **POST-3** [P1] Improve filmic tone mapping and highlight rolloff
- [ ] **POST-4** [P1] Implement color grading and LUT support
- [ ] **POST-5** [P1] Validate HDR and SDR color-space handling
- [ ] **POST-6** [P2] Implement depth of field
- [ ] **POST-7** [P2] Implement motion blur
- [ ] **POST-8** [P2] Implement physically inspired lens flare
- [ ] **POST-9** [P2] Implement cinematic camera controls
- [ ] **POST-10** [P2] Implement screenshot and cinematic sequence tools

## 12. Terrain, vegetation and large worlds (WORLD)

- [ ] **WORLD-1** [P1] Improve terrain material blending
- [ ] **WORLD-2** [P1] Implement slope and altitude-aware terrain textures
- [ ] **WORLD-3** [P1] Reduce visible texture tiling
- [ ] **WORLD-4** [P1] Improve vegetation distribution and grounding
- [ ] **WORLD-5** [P1] Implement vegetation instancing and GPU culling
- [ ] **WORLD-6** [P2] Implement vegetation wind animation
- [ ] **WORLD-7** [P2] Implement terrain virtual textures
- [ ] **WORLD-8** [P2] Implement terrain editing and sculpting
- [ ] **WORLD-9** [P2] Implement world partition and streaming
- [ ] **WORLD-10** [P2] Implement large-world coordinate precision
- [ ] **WORLD-11** [P2] Implement planetary terrain LOD
- [ ] **WORLD-12** [P2] Implement biome and ecosystem generation
- [ ] **WORLD-13** [P2] Implement rivers, lakes and oceans
- [ ] **WORLD-14** [P2] Implement water waves, foam and underwater shading
- [ ] **WORLD-15** [P2] Implement snow, rain and wet surfaces

## 13. Renderer and GPU infrastructure (RHI)

- [ ] **RHI-1** [P0] Implement multiple render targets and G-buffer support
- [ ] **RHI-2** [P0] Expand FrameGraph for dedicated lighting passes
- [ ] **RHI-3** [P0] Fix intermittent D3D12 resource teardown crashes
- [ ] **RHI-4** [P1] Improve descriptor allocation and resource binding
- [ ] **RHI-5** [P1] Replace rigid shader source matching with reflection-based pipelines
- [ ] **RHI-6** [P1] Improve pipeline and shader caching
- [ ] **RHI-7** [P1] Implement efficient transient resource allocation
- [ ] **RHI-8** [P1] Improve GPU buffer and texture memory management
- [ ] **RHI-9** [P1] Optimize barriers, synchronization and resource transitions
- [ ] **RHI-10** [P1] Improve depth prepass and early-Z policy
- [ ] **RHI-11** [P1] Implement multithreaded command recording
- [ ] **RHI-12** [P1] Investigate asynchronous compute scheduling
- [ ] **RHI-13** [P1] Improve bindless and GPU-driven rendering infrastructure
- [ ] **RHI-14** [P1] Improve GPU device-loss recovery
- [ ] **RHI-15** [P2] Implement scalable render quality presets
- [ ] **RHI-16** [P2] Expand hardware ray-tracing RHI support

## 14. Performance — Road to 120 FPS (PERF)

- [ ] **PERF-1** [P0] Establish repeatable native 1080p performance baseline
- [ ] **PERF-2** [P0] Add individual GPU timing scopes for all expensive passes
- [ ] **PERF-3** [P0] Reduce GI cost toward production frame budget
- [ ] **PERF-4** [P0] Reduce reflection cost toward production frame budget
- [ ] **PERF-5** [P0] Optimize moving dense-cloud workloads
- [ ] **PERF-6** [P1] Reduce frame-time spikes and improve p95/p99 latency
- [ ] **PERF-7** [P1] Optimize CPU scene and render submission
- [ ] **PERF-8** [P1] Reduce VRAM consumption
- [ ] **PERF-9** [P1] Improve thermal efficiency and sustained laptop performance
- [ ] **PERF-10** [P1] Benchmark at 720p, 1080p, 1440p and 4K
- [ ] **PERF-11** [P1] Measure moving-camera rather than stationary-only performance
- [ ] **PERF-12** [P1] Test large scenes containing unique geometry
- [ ] **PERF-13** [P1] Validate sustained native 1080p 120 FPS
- [ ] **PERF-14** [P2] Benchmark fairly against equivalent Unreal Engine scenes
- [ ] **PERF-15** [P2] Optimize for lower-end integrated GPUs

## 15. Asset pipeline and scene management (ASSET)

- [ ] **ASSET-1** [P1] Expand GLB/glTF primitive and node support
- [ ] **ASSET-2** [P1] Support broader texture formats and compression
- [ ] **ASSET-3** [P1] Improve OBJ/MTL material import
- [ ] **ASSET-4** [P1] Support imported skeletons and animations
- [ ] **ASSET-5** [P1] Implement automatic texture validation
- [ ] **ASSET-6** [P1] Implement automatic UV and geometry defect detection
- [ ] **ASSET-7** [P1] Improve asset dependency tracking
- [ ] **ASSET-8** [P1] Implement asset versioning and stable identifiers
- [ ] **ASSET-9** [P1] Improve scene serialization and migrations
- [ ] **ASSET-10** [P1] Implement asset hot reload
- [ ] **ASSET-11** [P2] Implement reusable prefabs
- [ ] **ASSET-12** [P2] Implement asset cooking and game packaging
- [ ] **ASSET-13** [P2] Implement broader format import, including FBX

## 16. Black Rupture — physics and destruction (PHYS)

- [ ] **PHYS-1** [P2] Implement runtime collision detection
- [ ] **PHYS-2** [P2] Implement broad-phase spatial acceleration
- [ ] **PHYS-3** [P2] Implement rigid-body dynamics
- [ ] **PHYS-4** [P2] Implement stable contact resolution and friction
- [ ] **PHYS-5** [P2] Implement character controller and stair traversal
- [ ] **PHYS-6** [P2] Implement continuous collision detection
- [ ] **PHYS-7** [P2] Implement joints, constraints and ragdolls
- [ ] **PHYS-8** [P3] Implement stress simulation and fracture
- [ ] **PHYS-9** [P3] Implement destructible environments
- [ ] **PHYS-10** [P3] Implement vehicle physics
- [ ] **PHYS-11** [P3] Investigate cloth and soft-body simulation

## 17. Black Matter — particles and VFX (FX)

- [ ] **FX-1** [P2] Implement GPU particle simulation
- [ ] **FX-2** [P2] Implement particle emitters and lifetime controls
- [ ] **FX-3** [P2] Implement particle collisions
- [ ] **FX-4** [P2] Implement sparks, dust, smoke and fire effects
- [ ] **FX-5** [P2] Implement particle lighting
- [ ] **FX-6** [P2] Implement particle sorting and transparency
- [ ] **FX-7** [P3] Implement fluid simulation
- [ ] **FX-8** [P3] Implement visual particle graph authoring

## 18. Gameplay, animation and audio (CORE)

- [ ] **CORE-1** [P2] Improve entity-component system scalability
- [ ] **CORE-2** [P2] Implement hierarchical scene transforms
- [ ] **CORE-3** [P2] Implement input action mapping
- [ ] **CORE-4** [P2] Implement gameplay scripting and API bindings
- [ ] **CORE-5** [P2] Implement skeletal animation runtime
- [ ] **CORE-6** [P2] Implement animation blending and state machines
- [ ] **CORE-7** [P2] Implement inverse kinematics
- [ ] **CORE-8** [P2] Implement 3D spatial audio (portable mixer, continuous Windows output and directional stereo foundation implemented; [Black Echo roadmap](BLACK_ECHO_AUDIO_ROADMAP.md))
- [ ] **CORE-9** [P2] Implement audio occlusion and environmental acoustics (planned Black Echo propagation)
- [ ] **CORE-10** [P2] Implement navigation meshes and pathfinding
- [ ] **CORE-11** [P3] Implement multiplayer replication
- [ ] **CORE-12** [P3] Implement deterministic simulation and replay
- [ ] **CORE-13** [P3] Implement UI widgets for game applications

## 19. Black Studio — visual editor (deferred) (STUDIO)

- [ ] **STUDIO-1** [P2] Implement editor application and viewport
- [ ] **STUDIO-2** [P2] Implement scene hierarchy and object inspector
- [ ] **STUDIO-3** [P2] Implement transform gizmos and snapping
- [ ] **STUDIO-4** [P2] Implement undo and redo
- [ ] **STUDIO-5** [P2] Implement asset browser
- [ ] **STUDIO-6** [P2] Implement drag-and-drop scene authoring
- [ ] **STUDIO-7** [P2] Implement material editing
- [ ] **STUDIO-8** [P2] Implement lighting and weather editing
- [ ] **STUDIO-9** [P2] Implement terrain and foliage editing
- [ ] **STUDIO-10** [P2] Implement editor save/load and autosave
- [ ] **STUDIO-11** [P3] Implement visual material graph
- [ ] **STUDIO-12** [P3] Implement animation timeline
- [ ] **STUDIO-13** [P3] Implement visual gameplay scripting
- [ ] **STUDIO-14** [P3] Implement play-in-editor and game export

## 20. Black Lab, AI tools and automated testing (LAB)

- [ ] **LAB-1** [P0] Expand automatic screenshot defect detection
- [ ] **LAB-2** [P0] Add reproducible full-scene visual regression suites
- [ ] **LAB-3** [P1] Automate object intersection and support checks
- [ ] **LAB-4** [P1] Automate camera clearance and navigation route checks
- [ ] **LAB-5** [P1] Improve BlackBridge scene inspection and editing tools
- [ ] **LAB-6** [P1] Improve live engine control and diagnostics
- [ ] **LAB-7** [P1] Implement depth, normal, material and object-ID capture
- [ ] **LAB-8** [P1] Implement GPU pixel ancestry diagnostics
- [ ] **LAB-9** [P1] Expand numerical CPU/GPU rendering oracles
- [ ] **LAB-10** [P1] Implement automated performance regression gates
- [ ] **LAB-11** [P1] Implement cross-API image comparison automation
- [ ] **LAB-12** [P1] Improve crash and GPU fault diagnostics
- [ ] **LAB-13** [P2] Implement AI-assisted constrained scene placement

## 21. Platform support, documentation and release (REL)

- [ ] **REL-1** [P0] Reconcile README and outdated roadmap documents
- [ ] **REL-2** [P0] Audit and organize the 1,023 working-tree status entries
- [ ] **REL-3** [P0] Resolve known intermittent Vulkan and D3D12 failures
- [ ] **REL-4** [P0] Run fresh full Debug and Release regression suites
- [ ] **REL-5** [P1] Complete Vulkan/D3D12 feature parity
- [ ] **REL-6** [P1] Validate legacy Direct3D and OpenGL fallbacks
- [ ] **REL-7** [P1] Audit WebGL and WebGPU compatibility
- [ ] **REL-8** [P1] Expand AMD, Intel and NVIDIA hardware testing
- [ ] **REL-9** [P1] Audit third-party assets and license compliance
- [ ] **REL-10** [P1] Audit resource leaks and importer security
- [ ] **REL-11** [P1] Improve installation and reproducible builds
- [ ] **REL-12** [P1] Write developer API and architecture documentation
- [ ] **REL-13** [P1] Create sample projects and tutorials
- [ ] **REL-14** [P1] Prepare organized reviewable commits and release notes
- [ ] **REL-15** [P1] Establish CI build and test matrix
- [ ] **REL-16** [P2] Choose and apply appropriate open-source licensing
- [ ] **REL-17** [P2] Prepare public repository and release packages
- [ ] **REL-18** [P2] Qualify first public engine release


---

# Extended future roadmap

Proposed research and implementation packages, subject to dependency review and measured feasibility before activation.

## 22. Expanded visual quality and accessibility (VIS)

- [ ] **VIS-1** [P1] Build calibrated material and color reference charts
- [ ] **VIS-2** [P1] Implement automated UV stretch heatmaps and texel-density checks
- [ ] **VIS-3** [P1] Build weathered architectural trim and modular construction kits
- [ ] **VIS-4** [P1] Add believable seams, fasteners, gaskets and maintenance labels
- [ ] **VIS-5** [P1] Validate door swing clearance and furniture access zones
- [ ] **VIS-6** [P1] Fix floating props using support-contact tests
- [ ] **VIS-7** [P1] Add lighting fixture emissive area geometry
- [ ] **VIS-8** [P1] Add exterior drainage, service access and safety railings
- [ ] **VIS-9** [P2] Add procedural aging masks and localized grime
- [ ] **VIS-10** [P2] Build reference lighting scenes for indoor, outdoor and mixed exposure
- [ ] **VIS-11** [P2] Develop scalable real-time vegetation translucency
- [ ] **VIS-12** [P2] Add believable fabric folds and baked wrinkle maps
- [ ] **VIS-13** [P2] Develop hair and fur rendering
- [ ] **VIS-14** [P2] Develop eye, skin and layered character shading
- [ ] **VIS-15** [P2] Add accessibility-safe high-contrast and color-vision UI modes
- [ ] **VIS-16** [P3] Add artist-controlled stylized rendering modes
- [ ] **VIS-17** [P3] Build a cinematic character showcase
- [ ] **VIS-18** [P3] Build a physically calibrated automotive showcase
- [ ] **VIS-19** [P3] Build a dense city showcase
- [ ] **VIS-20** [P3] Build a planetary orbital-to-surface showcase

## 23. Advanced light transport research (RT)

- [ ] **RT-1** [P2] Compare DDGI, radiance cascades and surfel-based GI on identical scenes
- [ ] **RT-2** [P2] Investigate GPU BVH construction and refitting
- [ ] **RT-3** [P2] Investigate quantized acceleration structures and traversal bandwidth
- [ ] **RT-4** [P2] Research reservoir-based direct-light sampling
- [ ] **RT-5** [P2] Research reservoir-based indirect-light sampling
- [ ] **RT-6** [P2] Implement spatiotemporal variance estimation
- [ ] **RT-7** [P2] Investigate adaptive sampling driven by estimated error
- [ ] **RT-8** [P2] Investigate multiple importance sampling for environment and emissive lights
- [ ] **RT-9** [P2] Develop reference denoiser and separate diffuse/specular history
- [ ] **RT-10** [P2] Benchmark ray query versus software BVH paths
- [ ] **RT-11** [P2] Integrate dynamic emissive geometry lighting
- [ ] **RT-12** [P2] Develop robust probe relocation and classification
- [ ] **RT-13** [P2] Research directional irradiance encoding and compression
- [ ] **RT-14** [P3] Develop offline path tracer with progressive accumulation
- [ ] **RT-15** [P3] Add reference participating-media transport and spectral experiments
- [ ] **RT-16** [P3] Investigate caustics and complex transmission
- [ ] **RT-17** [P3] Investigate neural radiance caching under bounded quality and memory gates
- [ ] **RT-18** [P3] Explore hybrid raster/ray-traced render presets

## 24. Advanced GPU and rendering research (GPU)

- [ ] **GPU-1** [P1] Add GPU-driven visibility buffer prototype with material resolve
- [ ] **GPU-2** [P1] Evaluate depth pyramid cost and accuracy at odd resolutions
- [ ] **GPU-3** [P1] Add texture residency telemetry and budget enforcement
- [ ] **GPU-4** [P1] Build draw/dispatch validation and GPU-side bounds checks
- [ ] **GPU-5** [P1] Add per-pass shader occupancy and bandwidth profiling workflow
- [ ] **GPU-6** [P1] Investigate frame pacing and swapchain latency
- [ ] **GPU-7** [P2] Implement compact material and instance tables
- [ ] **GPU-8** [P2] Investigate mesh shaders with conventional fallback
- [ ] **GPU-9** [P2] Investigate task/mesh shader-based cluster dispatch
- [ ] **GPU-10** [P2] Investigate sparse resources and tiled texture residency
- [ ] **GPU-11** [P2] Implement GPU memory defragmentation and streaming budgets
- [ ] **GPU-12** [P2] Investigate work graphs where supported
- [ ] **GPU-13** [P2] Add variable-rate shading with edge and temporal quality gates
- [ ] **GPU-14** [P2] Evaluate FP16 and mixed precision against FP32 reference
- [ ] **GPU-15** [P2] Add pipeline prewarming and asynchronous compilation
- [ ] **GPU-16** [P2] Add shader permutation budget and dead-variant reporting
- [ ] **GPU-17** [P2] Support robust multi-window and multi-view rendering
- [ ] **GPU-18** [P3] Investigate foveated rendering
- [ ] **GPU-19** [P3] Investigate explicit multi-GPU scheduling only if justified
- [ ] **GPU-20** [P3] Explore software rasterization of microtriangles

## 25. Asset scalability and content build (DATA)

- [ ] **DATA-1** [P1] Define canonical asset coordinate, units and naming conventions
- [ ] **DATA-2** [P1] Add asset provenance, hashes and license metadata
- [ ] **DATA-3** [P1] Add deterministic import manifests and reproducible conversion
- [ ] **DATA-4** [P1] Add malformed asset corpus and parser fuzz tests
- [ ] **DATA-5** [P1] Add mesh repair and non-manifold diagnostics
- [ ] **DATA-6** [P1] Add incremental content cache and dependency invalidation
- [ ] **DATA-7** [P1] Add texture channel packing and color-space checks
- [ ] **DATA-8** [P1] Add image mip generation quality tests
- [ ] **DATA-9** [P2] Add KTX2/Basis Universal and GPU format transcoding
- [ ] **DATA-10** [P2] Add mesh compression and streaming-friendly binary assets
- [ ] **DATA-11** [P2] Add texture streaming with per-material priorities
- [ ] **DATA-12** [P2] Add content-addressed asset storage
- [ ] **DATA-13** [P2] Add import presets for photogrammetry, CAD and foliage
- [ ] **DATA-14** [P2] Add procedural material baking tools
- [ ] **DATA-15** [P2] Add scene templates and prefab overrides
- [ ] **DATA-16** [P2] Add packaging of platform-specific cooked content
- [ ] **DATA-17** [P3] Add distributed asset baking and build cache
- [ ] **DATA-18** [P3] Add plugin-defined importer contracts
- [ ] **DATA-19** [P3] Add large-content migration and rollback tools

## 26. Simulation and runtime systems (SIM)

- [ ] **SIM-1** [P2] Define fixed timestep and interpolation contracts
- [ ] **SIM-2** [P2] Add spatial queries and collision layer filtering
- [ ] **SIM-3** [P2] Add triggers and overlap events
- [ ] **SIM-4** [P2] Add kinematic platforms and moving obstacles
- [ ] **SIM-5** [P2] Add physical material properties
- [ ] **SIM-6** [P2] Add buoyancy and fluid interaction
- [ ] **SIM-7** [P2] Add navigation obstacle updates and off-mesh links
- [ ] **SIM-8** [P2] Add animation retargeting and root motion
- [ ] **SIM-9** [P2] Add animation events and pose caching
- [ ] **SIM-10** [P2] Add facial animation and blend shapes
- [ ] **SIM-11** [P2] Add crowd movement and avoidance
- [ ] **SIM-12** [P2] Add behavior trees and utility AI
- [ ] **SIM-13** [P2] Add save-game serialization and versioning
- [ ] **SIM-14** [P2] Add input rebinding and controller support
- [ ] **SIM-15** [P2] Add local multiplayer input separation
- [ ] **SIM-16** [P2] Add resource-aware audio streaming and mixing
- [ ] **SIM-17** [P2] Add audio buses, effects and voice prioritization
- [ ] **SIM-18** [P3] Add procedural animation and motion matching research
- [ ] **SIM-19** [P3] Add deterministic rollback networking research
- [ ] **SIM-20** [P3] Add large-scale crowd simulation

## 27. Networking and online services (NET)

- [ ] **NET-1** [P3] Define replication authority and ownership contracts
- [ ] **NET-2** [P3] Implement transport abstraction and reliable/unreliable channels
- [ ] **NET-3** [P3] Implement snapshots, interpolation and prediction
- [ ] **NET-4** [P3] Implement server reconciliation
- [ ] **NET-5** [P3] Implement interest management and relevance filtering
- [ ] **NET-6** [P3] Implement bandwidth budgets and packet loss simulation
- [ ] **NET-7** [P3] Add headless dedicated server build
- [ ] **NET-8** [P3] Implement session discovery and connection lifecycle
- [ ] **NET-9** [P3] Add reconnect and graceful disconnect behavior
- [ ] **NET-10** [P3] Add network protocol versioning
- [ ] **NET-11** [P3] Add input validation and abuse-resistant server boundaries
- [ ] **NET-12** [P3] Add network replay and debugging tools
- [ ] **NET-13** [P3] Add latency and jitter regression tests
- [ ] **NET-14** [P3] Add multiplayer sample and deployment documentation

## 28. Advanced creator workflow (EDIT)

- [ ] **EDIT-1** [P2] Add editor selection and picking with object IDs
- [ ] **EDIT-2** [P2] Add multi-selection and hierarchy reparenting
- [ ] **EDIT-3** [P2] Add property editing with validated transactions
- [ ] **EDIT-4** [P2] Add prefab instance override inspection
- [ ] **EDIT-5** [P2] Add scene search and filtering
- [ ] **EDIT-6** [P2] Add editor camera bookmarks
- [ ] **EDIT-7** [P2] Add asset thumbnail generation
- [ ] **EDIT-8** [P2] Add light, shadow and GI debug view toggles
- [ ] **EDIT-9** [P2] Add real-time GPU/CPU profiler panels
- [ ] **EDIT-10** [P2] Add scene validation and issue navigation
- [ ] **EDIT-11** [P2] Add editor theme, localization and keyboard shortcuts
- [ ] **EDIT-12** [P2] Add dockable panels and workspace layouts
- [ ] **EDIT-13** [P2] Add crash-safe autosave and recovery
- [ ] **EDIT-14** [P2] Add bulk asset operations with undo
- [ ] **EDIT-15** [P3] Add node-based shader authoring with compilation diagnostics
- [ ] **EDIT-16** [P3] Add sequencer with keyframes and camera cuts
- [ ] **EDIT-17** [P3] Add cinematic offline export with deterministic timing
- [ ] **EDIT-18** [P3] Add procedural world authoring graphs
- [ ] **EDIT-19** [P3] Add editor extension and plugin SDK
- [ ] **EDIT-20** [P3] Add collaborative editing with conflict resolution

## 29. Future platform and deployment (PORT)

- [ ] **PORT-1** [P1] Establish headless CI software rendering fallback
- [ ] **PORT-2** [P1] Define minimum supported GPU feature levels
- [ ] **PORT-3** [P1] Add explicit capability matrix for each backend
- [ ] **PORT-4** [P1] Add automated shader fallback verification
- [ ] **PORT-5** [P2] Qualify native Linux Vulkan builds
- [ ] **PORT-6** [P2] Add Linux windowing and input integration
- [ ] **PORT-7** [P2] Qualify macOS strategy through a documented backend or translation layer
- [ ] **PORT-8** [P2] Qualify ARM64 builds and architecture-specific optimizations
- [ ] **PORT-9** [P2] Add Android Vulkan capability tiers and thermal budgets
- [ ] **PORT-10** [P2] Evaluate iOS deployment feasibility and backend requirements
- [ ] **PORT-11** [P2] Improve WebGPU feature negotiation and browser memory behavior
- [ ] **PORT-12** [P2] Add portable file system and path handling tests
- [ ] **PORT-13** [P2] Add high-DPI and multi-monitor support
- [ ] **PORT-14** [P2] Add controller and accessibility testing across platforms
- [ ] **PORT-15** [P3] Evaluate OpenXR and stereo rendering
- [ ] **PORT-16** [P3] Add VR latency and comfort validation
- [ ] **PORT-17** [P3] Explore AR integration with platform-native tracking
- [ ] **PORT-18** [P3] Investigate handheld performance presets
- [ ] **PORT-19** [P3] Evaluate console support subject to platform access and licensing

## 30. Reliability, engineering governance and release expansion (OPS)

- [ ] **OPS-1** [P0] Add machine-readable roadmap status and evidence links
- [ ] **OPS-2** [P0] Establish baseline snapshots without resetting existing changes
- [ ] **OPS-3** [P1] Add clean-build and incremental-build timing reports
- [ ] **OPS-4** [P1] Add sanitizers and static analysis on supported toolchains
- [ ] **OPS-5** [P1] Add fuzzing for asset, scene and shader parsers
- [ ] **OPS-6** [P1] Add dependency lockfiles and supply-chain inventory
- [ ] **OPS-7** [P1] Add automated third-party license notices
- [ ] **OPS-8** [P1] Add resource lifetime stress and resize/teardown loops
- [ ] **OPS-9** [P1] Add device-loss and allocation-failure injection tests
- [ ] **OPS-10** [P1] Add long-running thermal-stable soak tests
- [ ] **OPS-11** [P1] Add deterministic random seeds and repeatable capture manifests
- [ ] **OPS-12** [P1] Add failure artifact retention and bisect-friendly test metadata
- [ ] **OPS-13** [P1] Add CI timeout handling and flaky-test quarantine policy
- [ ] **OPS-14** [P1] Add performance baselines keyed by adapter, driver and scene
- [ ] **OPS-15** [P1] Add regression dashboards and release acceptance scorecards
- [ ] **OPS-16** [P1] Add documented contributor code review and testing rules
- [ ] **OPS-17** [P2] Add API compatibility and deprecation policy
- [ ] **OPS-18** [P2] Add signed reproducible release artifacts
- [ ] **OPS-19** [P2] Add secure update and package verification workflow
- [ ] **OPS-20** [P2] Add plugin sandbox and permission model research
- [ ] **OPS-21** [P2] Add crash reports with opt-in privacy controls
- [ ] **OPS-22** [P2] Add documentation versioning and API reference generation
- [ ] **OPS-23** [P2] Add issue templates, security disclosure and contribution guidelines
- [ ] **OPS-24** [P3] Add long-term support release policy
- [ ] **OPS-25** [P3] Add compatibility certification for external projects

## 31. AI-assisted development and scene diagnostics (AI)

- [ ] **AI-1** [P1] Create explicit scene tool schemas and capability discovery
- [ ] **AI-2** [P1] Add safe transactional scene edits with rollback
- [ ] **AI-3** [P1] Add dry-run previews and change manifests
- [ ] **AI-4** [P1] Add geometry-aware screenshot camera planning
- [ ] **AI-5** [P1] Add automatic close-up selection for suspicious regions
- [ ] **AI-6** [P1] Add semantic object labels and searchable scene inventory
- [ ] **AI-7** [P1] Add calibrated image comparison using stable reference captures
- [ ] **AI-8** [P1] Add scene constraints for circulation and collision clearance
- [ ] **AI-9** [P1] Add repeatable multi-angle defect reports
- [ ] **AI-10** [P1] Add offline batch asset validation and repair proposals
- [ ] **AI-11** [P2] Add asset placement optimization under semantic constraints
- [ ] **AI-12** [P2] Add procedural layout generation with independently verified navigation
- [ ] **AI-13** [P2] Add screenshot annotation and defect-to-object mapping
- [ ] **AI-14** [P2] Add automatic benchmark experiment planning with thermal limits
- [ ] **AI-15** [P2] Add tool-level permission and destructive-action confirmation
- [ ] **AI-16** [P2] Add versioned tool contracts and compatibility tests
- [ ] **AI-17** [P2] Add reproducible agent handoff summaries with evidence links
- [ ] **AI-18** [P3] Add opt-in natural-language editor commands
- [ ] **AI-19** [P3] Add AI-assisted material parameter fitting against reference images
- [ ] **AI-20** [P3] Add procedural level generation with playability gates

## 32. Showcases, benchmarks and acceptance (DEMO)

- [ ] **DEMO-1** [P1] Build isolated reference scenes for GI, shadows and transparency
- [ ] **DEMO-2** [P1] Build a material stress-test scene with known physical parameters
- [ ] **DEMO-3** [P1] Build a motion-vector and temporal history test course
- [ ] **DEMO-4** [P1] Build a GPU streaming stress scene with unique assets
- [ ] **DEMO-5** [P1] Build a foliage and alpha-test benchmark
- [ ] **DEMO-6** [P1] Build a dense moving-cloud camera path benchmark
- [ ] **DEMO-7** [P1] Build an indoor/outdoor exposure transition benchmark
- [ ] **DEMO-8** [P1] Build repeatable Station 04 walk-through and collision checks
- [ ] **DEMO-9** [P1] Create native-resolution comparison contact sheets
- [ ] **DEMO-10** [P1] Define screenshot defect severity and release blocking thresholds
- [ ] **DEMO-11** [P2] Build a large open-world gameplay demonstration
- [ ] **DEMO-12** [P2] Build an animated character and physics demonstration
- [ ] **DEMO-13** [P2] Build a water and weather demonstration
- [ ] **DEMO-14** [P2] Build a city and night-lighting demonstration
- [ ] **DEMO-15** [P2] Build low-end and high-end graphics preset comparisons
- [ ] **DEMO-16** [P2] Publish reproducible benchmark specifications and capture metadata
- [ ] **DEMO-17** [P2] Create matched Unreal comparison protocol without unsupported superiority claims
- [ ] **DEMO-18** [P3] Build a complete small playable reference game
- [ ] **DEMO-19** [P3] Establish community benchmark submission and validation format
- [ ] **DEMO-20** [P3] Add long-term scene compatibility fixtures

# Creative toolchain expansion

Black Cinema is the approved name of the cinematic sequencer and timeline system. Its evaluation runtime should be usable headlessly, in games, by BlackBridge and by the future Black Studio editor. The other new sections define capabilities rather than new product names.

The code-first modeling SDK must be useful without opening a GUI: a short script or a validated declarative asset specification should generate, place, inspect, revise and export a real model. AI integrations must operate through typed, versioned interfaces with permission boundaries, rather than relying on arbitrary editor clicks or unrestricted execution of model-generated code.

2D game development and 2D animation are distinct first-class workflows, sharing scene, asset, animation and cinematic foundations with 3D where practical. The 2D renderer must not require the costly 3D lighting pipeline for ordinary sprites.

## 33. Black Cinema — cinematic sequencer and timeline (CINE)

- [ ] **CINE-1** [P1] Define a versioned sequence asset format with stable object bindings and track IDs
- [ ] **CINE-2** [P1] Implement a deterministic sequence evaluation runtime independent of editor UI
- [ ] **CINE-3** [P1] Implement timeline transport: play, pause, stop, scrub, step, loop and playback ranges
- [ ] **CINE-4** [P1] Implement rational frame rates, subframe evaluation and timecode conversion
- [ ] **CINE-5** [P1] Implement transform tracks for position, rotation and scale
- [ ] **CINE-6** [P1] Implement scalar, vector, color, boolean and enum property tracks
- [ ] **CINE-7** [P1] Implement keyframe creation, deletion, duplication and snapping
- [ ] **CINE-8** [P1] Implement step, linear, cubic Hermite and Bezier curve interpolation
- [ ] **CINE-9** [P1] Implement quaternion shortest-path rotation interpolation and rotation continuity
- [ ] **CINE-10** [P1] Implement curve tangent editing, easing, weighted handles and curve extrapolation
- [ ] **CINE-11** [P1] Implement sequence object binding, rebinding, spawnable objects and persistent objects
- [ ] **CINE-12** [P1] Implement track and section blending, weights, overlap rules and additive layers
- [ ] **CINE-13** [P1] Implement event tracks with deterministic seek and replay semantics
- [ ] **CINE-14** [P1] Implement camera tracks and camera cut tracks
- [ ] **CINE-15** [P1] Implement camera lens controls: focal length, aperture, focus distance and sensor size
- [ ] **CINE-16** [P1] Implement camera rigs, dolly paths, look-at targets and smooth camera motion
- [ ] **CINE-17** [P1] Implement visibility, material parameter, light, atmosphere and weather tracks
- [ ] **CINE-18** [P1] Implement animation clip tracks with trim, speed, loop, reverse and blend controls
- [ ] **CINE-19** [P1] Implement audio tracks with waveform previews, fades, sync and markers
- [ ] **CINE-20** [P1] Implement marker, bookmark, chapter and shot metadata
- [ ] **CINE-21** [P1] Implement undoable timeline commands and validated batch editing
- [ ] **CINE-22** [P1] Expose sequence authoring, keyframes and playback through BlackBridge and script APIs
- [ ] **CINE-23** [P1] Implement frame-accurate offline image sequence rendering with fixed simulation time
- [ ] **CINE-24** [P1] Implement resumable render jobs, per-shot manifests and render output validation
- [ ] **CINE-25** [P2] Implement Black Studio timeline panel with track hierarchy, selection and curve editor
- [ ] **CINE-26** [P2] Implement nested sequences, reusable shots, subsequences and master sequences
- [ ] **CINE-27** [P2] Implement shot takes, alternative camera angles and versioned shot review
- [ ] **CINE-28** [P2] Implement animation recording from live gameplay and simulation
- [ ] **CINE-29** [P2] Implement constraint baking and simulation bake tracks
- [ ] **CINE-30** [P2] Implement timeline-triggered particles, physics, decals and procedural generators
- [ ] **CINE-31** [P2] Implement subtitle and caption tracks with localization
- [ ] **CINE-32** [P2] Implement 2D/3D mixed compositing, overlays, fades and letterboxing
- [ ] **CINE-33** [P2] Implement configurable multi-pass cinematic exports: beauty, depth, normals, IDs and motion
- [ ] **CINE-34** [P2] Implement EXR and PNG sequences, optional FFmpeg video/audio muxing and color metadata
- [ ] **CINE-35** [P2] Implement motion-blur shutter sampling, temporal warmup and render-quality overrides
- [ ] **CINE-36** [P2] Implement sequence templates for character scenes, product shots and flythroughs
- [ ] **CINE-37** [P2] Implement cinematic scene validation for clipping, focus, camera clearance and missing assets
- [ ] **CINE-38** [P2] Build a Black Cinema demo with multiple shots, synchronized audio and animated characters
- [ ] **CINE-39** [P3] Investigate non-linear editorial interchange and interchange with external animation tools
- [ ] **CINE-40** [P3] Add collaborative shot review, comments and version comparison
- [ ] **CINE-41** [P3] Investigate virtual production, live camera control and motion capture recording

## 34. Animation runtime, rigging and character tools (ANIM)

- [ ] **ANIM-1** [P1] Define skeleton, joint hierarchy, bind pose and animation clip contracts
- [ ] **ANIM-2** [P1] Implement robust skeletal animation asset import and validation
- [ ] **ANIM-3** [P1] Implement CPU reference skinning and GPU skinning with matching numerical tests
- [ ] **ANIM-4** [P1] Implement joint transform evaluation and parent-child propagation
- [ ] **ANIM-5** [P1] Implement animation sampling, keyframe interpolation and clip looping
- [ ] **ANIM-6** [P1] Implement animation playback speed, pause, seek and fixed-timestep behavior
- [ ] **ANIM-7** [P1] Implement animation blending, crossfades and additive layers
- [ ] **ANIM-8** [P1] Implement animation masks for upper body, lower body and individual joints
- [ ] **ANIM-9** [P1] Implement root motion extraction and application
- [ ] **ANIM-10** [P1] Implement animated bounds and skinned mesh culling
- [ ] **ANIM-11** [P1] Integrate skinned geometry with shadows, motion vectors and reflection policies
- [ ] **ANIM-12** [P1] Expose rig, bone and animation controls through code and BlackBridge
- [ ] **ANIM-13** [P2] Implement animation state machines and transition rules
- [ ] **ANIM-14** [P2] Implement blend trees and directional locomotion blend spaces
- [ ] **ANIM-15** [P2] Implement IK solvers: two-bone, CCD and FABRIK
- [ ] **ANIM-16** [P2] Implement joint limits, look-at, aim, parent and distance constraints
- [ ] **ANIM-17** [P2] Implement FK/IK switching and constraint blending
- [ ] **ANIM-18** [P2] Implement foot placement, ground alignment and motion warping
- [ ] **ANIM-19** [P2] Implement skeleton retargeting and humanoid mapping
- [ ] **ANIM-20** [P2] Implement morph targets, blend shapes and facial expressions
- [ ] **ANIM-21** [P2] Implement viseme tracks, audio-driven lip sync input and expression blending
- [ ] **ANIM-22** [P2] Implement procedural breathing, gaze, blink and secondary motion
- [ ] **ANIM-23** [P2] Implement runtime rig controls and reusable pose libraries
- [ ] **ANIM-24** [P2] Implement animation events, notifies and gameplay synchronization
- [ ] **ANIM-25** [P2] Implement animation compression, error bounds and streaming
- [ ] **ANIM-26** [P2] Implement ragdoll-to-animation blending and physics-driven joints
- [ ] **ANIM-27** [P2] Implement animation debug visualizations and joint inspector tools
- [ ] **ANIM-28** [P2] Implement pose export, baking and interchange with external tools
- [ ] **ANIM-29** [P2] Build animated furniture, machinery, doors and solar panel demonstrations
- [ ] **ANIM-30** [P2] Build a character locomotion and facial animation qualification scene
- [ ] **ANIM-31** [P3] Investigate motion matching and learned motion synthesis with deterministic fallback
- [ ] **ANIM-32** [P3] Investigate motion capture retargeting and markerless pose input
- [ ] **ANIM-33** [P3] Implement cloth, hair and accessory secondary animation where feasible

## 35. Code-first procedural 3D modeling and geometry generation (PROC)

- [ ] **PROC-1** [P1] Define a stable procedural geometry API shared by C++ and Python tooling
- [ ] **PROC-2** [P1] Provide a standalone headless Python modeling SDK with concise examples
- [ ] **PROC-3** [P1] Provide a compact declarative JSON scene and geometry format with schema validation
- [ ] **PROC-4** [P1] Define consistent coordinates, units, winding, normals, UVs and tangent conventions
- [ ] **PROC-5** [P1] Implement parameterized primitive builders: box, sphere, cylinder, cone, capsule, plane and torus
- [ ] **PROC-6** [P1] Implement rounded boxes, bevels, chamfers, fillets and inset faces
- [ ] **PROC-7** [P1] Implement polyline, spline and Bezier curve builders
- [ ] **PROC-8** [P1] Implement profile extrusion, sweep, loft, lathe and tube-along-path operations
- [ ] **PROC-9** [P1] Implement reusable transforms, pivots, alignment and local coordinate frames
- [ ] **PROC-10** [P1] Implement mesh merge, weld, split and material assignment operations
- [ ] **PROC-11** [P1] Implement UV generation for planar, box, cylindrical and spherical projections
- [ ] **PROC-12** [P1] Implement automatic smooth and flat normals, tangent generation and hard-edge controls
- [ ] **PROC-13** [P1] Implement material slots and PBR parameter builders with texture binding
- [ ] **PROC-14** [P1] Implement deterministic random seeds, parameter ranges and generation manifests
- [ ] **PROC-15** [P1] Implement named object parts, semantic anchors and attachment points
- [ ] **PROC-16** [P1] Implement dimension-aware snapping and placement against floors, walls and surfaces
- [ ] **PROC-17** [P1] Implement bounding-box, oriented-box and mesh intersection queries
- [ ] **PROC-18** [P1] Implement support-contact, minimum clearance and containment constraints
- [ ] **PROC-19** [P1] Implement procedural scene graph hierarchies, reusable components and instancing
- [ ] **PROC-20** [P1] Implement safe GLB/glTF export and round-trip import validation
- [ ] **PROC-21** [P1] Implement automatic degenerate triangle, bad winding, nonfinite and index-range validation
- [ ] **PROC-22** [P1] Implement non-manifold, hole, self-intersection and duplicate surface diagnostics
- [ ] **PROC-23** [P1] Implement texture aspect ratio and texel-density diagnostics
- [ ] **PROC-24** [P1] Implement automated camera framing and multi-angle preview renders for generated meshes
- [ ] **PROC-25** [P1] Implement geometry metrics: triangles, vertices, material batches, bounds, estimated memory
- [ ] **PROC-26** [P1] Implement a procedural asset test harness with golden images and numeric contracts
- [ ] **PROC-27** [P1] Implement parameter edits and regeneration without replacing unrelated scene geometry
- [ ] **PROC-28** [P1] Implement transaction-based asset writes, backups, dry runs and rollback
- [ ] **PROC-29** [P1] Expose generation, preview, inspection and repair through BlackBridge tool contracts
- [ ] **PROC-30** [P1] Build a reusable examples library for furniture, industrial equipment, plants and architecture
- [ ] **PROC-31** [P2] Implement robust CSG union, difference and intersection with explicit failure reporting
- [ ] **PROC-32** [P2] Implement polygon triangulation, holes, clipping and extruded text
- [ ] **PROC-33** [P2] Implement constrained surface tessellation and mesh simplification
- [ ] **PROC-34** [P2] Implement procedural LOD generation and Black Mesh cluster/page preparation
- [ ] **PROC-35** [P2] Implement procedural normal, roughness, AO and material detail texture baking
- [ ] **PROC-36** [P2] Implement spline cables, pipes, ducts, connectors, fasteners and modular walls
- [ ] **PROC-37** [P2] Implement procedural stairs, railings, windows, doors and room layouts
- [ ] **PROC-38** [P2] Implement botanical branching, leaf variation and vegetation LODs
- [ ] **PROC-39** [P2] Implement parametric furniture with articulated parts and animation-ready pivots
- [ ] **PROC-40** [P2] Implement shape grammars, reusable generator graphs and parameter presets
- [ ] **PROC-41** [P2] Implement generator dependency graphs and incremental rebuild caching
- [ ] **PROC-42** [P2] Implement live preview, parameter inspector and generator graph integration in Black Studio
- [ ] **PROC-43** [P2] Implement procedural scene assembly with collision-aware placement and path clearance
- [ ] **PROC-44** [P2] Implement automatic asset repair suggestions with before/after validation
- [ ] **PROC-45** [P2] Build an end-to-end code-generated showcase without manual mesh editing
- [ ] **PROC-46** [P3] Investigate signed-distance-field modeling and implicit surface extraction
- [ ] **PROC-47** [P3] Investigate differentiable shape fitting against authorized reference images
- [ ] **PROC-48** [P3] Investigate CAD/B-rep import and parametric solid interchange
- [ ] **PROC-49** [P3] Investigate procedural terrain and city generation with runtime streaming

## 36. AI model integration, generators and engine control (AIM)

- [ ] **AIM-1** [P1] Define a model-neutral tool protocol for local and external AI agents
- [ ] **AIM-2** [P1] Expose versioned machine-readable capabilities, input schemas and structured errors
- [ ] **AIM-3** [P1] Expose scene inventory, stable object IDs, hierarchy, transforms and asset metadata
- [ ] **AIM-4** [P1] Expose selection, spatial queries, mesh statistics and object bounding volumes
- [ ] **AIM-5** [P1] Expose pixel picking, world-position reconstruction and object-ID lookup
- [ ] **AIM-6** [P1] Expose camera creation, movement, framing and multi-angle capture
- [ ] **AIM-7** [P1] Expose depth, normals, albedo, roughness, material IDs, motion and lighting debug buffers
- [ ] **AIM-8** [P1] Expose controlled scene mutations and reversible batch transactions
- [ ] **AIM-9** [P1] Expose procedural geometry SDK operations and asset previews
- [ ] **AIM-10** [P1] Expose Black Cinema timeline, track and keyframe editing operations
- [ ] **AIM-11** [P1] Expose animation clips, skeletons, poses and rig controls
- [ ] **AIM-12** [P1] Expose 2D scene, sprite, tilemap and animation editing operations
- [ ] **AIM-13** [P1] Expose renderer settings, GPU timing, resource usage and validation results
- [ ] **AIM-14** [P1] Implement schema-validated plans, dry runs, diff previews and explicit apply operations
- [ ] **AIM-15** [P1] Implement idempotent request IDs, cancellation, progress and bounded execution
- [ ] **AIM-16** [P1] Implement versioned snapshots, artifact hashes and reproducible job manifests
- [ ] **AIM-17** [P1] Implement permission scopes for read-only inspection, asset generation and scene editing
- [ ] **AIM-18** [P1] Implement confirmation for destructive, expensive, external or publishing actions
- [ ] **AIM-19** [P1] Implement safe workspace boundaries and isolate untrusted scripts, assets and model outputs
- [ ] **AIM-20** [P1] Implement limits on generation size, execution time, VRAM and disk use
- [ ] **AIM-21** [P1] Implement audit logs and human-readable edit summaries without storing secrets
- [ ] **AIM-22** [P1] Implement model adapters with configurable local endpoints and optional external providers
- [ ] **AIM-23** [P1] Implement generator adapter interfaces for text-to-image, image-to-image, texture and mesh generation
- [ ] **AIM-24** [P1] Implement generator adapters for animation, voice, audio and music with appropriate rights checks
- [ ] **AIM-25** [P1] Implement typed artifact import with metadata, provenance and license tracking
- [ ] **AIM-26** [P1] Implement generated asset quarantine, validation and explicit scene promotion
- [ ] **AIM-27** [P1] Implement preview-first workflows for images, generated models and material maps
- [ ] **AIM-28** [P1] Implement automatic checks for overlapping meshes, stretched textures and invalid topology
- [ ] **AIM-29** [P1] Implement reproducible AI agent task handoffs with snapshots and acceptance criteria
- [ ] **AIM-30** [P1] Build a model-independent agent integration test suite with mocked providers
- [ ] **AIM-31** [P2] Implement asynchronous in-engine job queue with cancellation and visible status
- [ ] **AIM-32** [P2] Implement local model inference integration with GPU memory arbitration
- [ ] **AIM-33** [P2] Implement configurable model profiles, capability discovery and fallback adapters
- [ ] **AIM-34** [P2] Implement reference-conditioned generation using explicitly supplied assets
- [ ] **AIM-35** [P2] Implement AI-assisted texture-to-PBR channel estimation with physical validation
- [ ] **AIM-36** [P2] Implement AI-generated mesh retopology and LOD workflow with quality gates
- [ ] **AIM-37** [P2] Implement text-to-animation and pose-to-animation adapter workflows
- [ ] **AIM-38** [P2] Implement AI-assisted cinematic shot planning and camera paths with clearance constraints
- [ ] **AIM-39** [P2] Implement model-generated dialogue, subtitles and lip-sync timeline integration
- [ ] **AIM-40** [P2] Implement natural-language scene editing through approved structured commands
- [ ] **AIM-41** [P2] Implement agent-controlled in-editor preview sessions and feedback loops
- [ ] **AIM-42** [P2] Implement multi-agent task coordination with ownership and conflict detection
- [ ] **AIM-43** [P2] Implement opt-in generated NPC dialogue with latency budgets and offline fallback
- [ ] **AIM-44** [P2] Build an end-to-end agent demo: generate, place, animate, light, inspect and revise an asset
- [ ] **AIM-45** [P3] Investigate learned procedural modeling tools and reference-guided generation
- [ ] **AIM-46** [P3] Investigate embodied scene agents for simulation and gameplay testing
- [ ] **AIM-47** [P3] Investigate local on-device creative model optimization under explicit resource budgets

## 37. 2D game engine and hybrid 2D/3D rendering (D2)

- [ ] **D2-1** [P1] Define 2D world coordinates, pixels-per-unit, layering and camera conventions
- [ ] **D2-2** [P1] Implement orthographic cameras, viewport scaling and pixel-perfect rendering
- [ ] **D2-3** [P1] Implement efficient sprite rendering with tint, flip, pivots and UV regions
- [ ] **D2-4** [P1] Implement sprite batching, texture atlases and instancing
- [ ] **D2-5** [P1] Implement 2D transform hierarchies and scene composition
- [ ] **D2-6** [P1] Implement deterministic sorting layers, order-in-layer and transparency rules
- [ ] **D2-7** [P1] Implement sprite import, sprite sheet slicing and atlas metadata
- [ ] **D2-8** [P1] Implement nearest-neighbor and filtered sampling policies for pixel art and HD sprites
- [ ] **D2-9** [P1] Implement render-target scaling, integer scaling and letterboxing
- [ ] **D2-10** [P1] Implement 2D scene serialization and asset references
- [ ] **D2-11** [P1] Implement 2D input mapping, pointer picking and screen-to-world conversion
- [ ] **D2-12** [P1] Implement 2D collision shapes: rectangle, circle, capsule and polygon
- [ ] **D2-13** [P1] Implement 2D collision layers, overlap queries and trigger events
- [ ] **D2-14** [P1] Implement 2D rigid-body integration with fixed-timestep simulation
- [ ] **D2-15** [P1] Implement 2D character movement, slopes, platforms and one-way collisions
- [ ] **D2-16** [P1] Implement tilemap assets, tile layers and grid coordinates
- [ ] **D2-17** [P1] Implement tilemap collision generation and batched rendering
- [ ] **D2-18** [P1] Implement reusable tile palettes and tile placement via code
- [ ] **D2-19** [P1] Implement parallax backgrounds and multi-layer scrolling
- [ ] **D2-20** [P1] Implement text and UI rendering with font atlases and layout controls
- [ ] **D2-21** [P1] Implement 2D particles, trails and simple effects
- [ ] **D2-22** [P1] Implement 2D debug drawing, collision outlines and camera bounds
- [ ] **D2-23** [P1] Implement headless 2D testing and deterministic screenshot fixtures
- [ ] **D2-24** [P1] Expose 2D game creation, scene editing and sprite control through code and BlackBridge
- [ ] **D2-25** [P2] Implement 2D editor viewport, tilemap painting and sprite selection
- [ ] **D2-26** [P2] Implement autotiling, terrain brushes and procedural map generation
- [ ] **D2-27** [P2] Implement 2D skeletal and mesh-deformed sprite rendering
- [ ] **D2-28** [P2] Implement normal-mapped sprites, 2D lights and 2D shadow casters
- [ ] **D2-29** [P2] Implement 2D post-processing, outlines, masks, clipping and distortion shaders
- [ ] **D2-30** [P2] Implement vector shape drawing and signed-distance-field UI
- [ ] **D2-31** [P2] Implement navigation grids and 2D pathfinding
- [ ] **D2-32** [P2] Implement touch, controller and desktop input support
- [ ] **D2-33** [P2] Implement 2D audio positioning and interactive sound triggers
- [ ] **D2-34** [P2] Implement 2D camera smoothing, bounds, shake and follow targets
- [ ] **D2-35** [P2] Implement 2.5D rendering with sprites in 3D scenes and depth-aware composition
- [ ] **D2-36** [P2] Implement 2D UI overlays inside 3D games and Black Cinema sequences
- [ ] **D2-37** [P2] Build playable platformer, top-down and pixel-art reference games
- [ ] **D2-38** [P2] Qualify 2D runtime across native and supported web/mobile backends
- [ ] **D2-39** [P3] Investigate high-volume 2D simulations and GPU-driven sprite worlds

## 38. 2D animation, motion graphics and hybrid cinematics (A2)

- [ ] **A2-1** [P1] Define sprite animation clip assets with frame durations and loop rules
- [ ] **A2-2** [P1] Implement frame-by-frame sprite playback with deterministic timing
- [ ] **A2-3** [P1] Implement sprite animation states, transitions and playback events
- [ ] **A2-4** [P1] Implement sprite sheet generation and trimming with stable pivots
- [ ] **A2-5** [P1] Implement keyframed 2D position, rotation, scale, color and opacity
- [ ] **A2-6** [P1] Implement easing functions, curves and motion paths
- [ ] **A2-7** [P1] Implement 2D hierarchical cutout rigs with pivot-based joints
- [ ] **A2-8** [P1] Implement 2D skeletal weights, mesh deformation and inverse kinematics
- [ ] **A2-9** [P1] Implement 2D animation layers, additive motion and blend controls
- [ ] **A2-10** [P1] Implement frame, bone and expression tracks in Black Cinema
- [ ] **A2-11** [P1] Implement synchronized audio and 2D lip-sync viseme tracks
- [ ] **A2-12** [P1] Implement reusable facial expression sets, blinks and eye tracking inputs
- [ ] **A2-13** [P1] Implement 2D scene preview, camera framing and timeline scrubbing
- [ ] **A2-14** [P1] Implement compositing of sprites, vector shapes, text and overlays
- [ ] **A2-15** [P1] Implement 2D mask, matte, clipping and layer blending controls
- [ ] **A2-16** [P1] Implement animated text, titles, credits and kinetic typography
- [ ] **A2-17** [P1] Expose frame, layer, rig and keyframe generation via code and AI tool APIs
- [ ] **A2-18** [P1] Implement deterministic render export for transparent PNG sequences
- [ ] **A2-19** [P2] Implement onion-skin views and frame drawing/import workflows
- [ ] **A2-20** [P2] Implement 2D dope sheet, curve editor and animation workspace in Black Studio
- [ ] **A2-21** [P2] Implement reusable motion graphics templates and transitions
- [ ] **A2-22** [P2] Implement vector path animation and shape morphing
- [ ] **A2-23** [P2] Implement procedural 2D asset generation from curves and geometry primitives
- [ ] **A2-24** [P2] Implement particle-driven motion graphics and audio-reactive parameter tracks
- [ ] **A2-25** [P2] Implement layered character rigs with facial deformation and mouth shapes
- [ ] **A2-26** [P2] Implement 2D/3D mixed scenes with proper camera and compositing controls
- [ ] **A2-27** [P2] Implement animated GIF and video export through optional encoding tools
- [ ] **A2-28** [P2] Implement 2D character animation and motion graphics benchmark fixtures
- [ ] **A2-29** [P2] Build a short animated film using Black Cinema with both 2D and 3D elements
- [ ] **A2-30** [P3] Investigate import and interchange with external 2D animation formats
- [ ] **A2-31** [P3] Investigate reference-driven 2D pose generation with constrained rig output

## Creative toolchain dependency and acceptance plan

Existing IDs remain valid. CORE animation tasks, STUDIO timeline tasks, EDIT sequencer tasks, ASSET import tasks, and LAB/AI automation tasks are parent milestones or integration points for these more granular tasks; do not count overlapping implementation twice. Black Cinema runtime development may proceed before the full Black Studio UI, which remains deferred. No new subsystem is represented as already implemented.

| Milestone | Dependencies and measurable acceptance |
|---|---|
| Code-first procedural modeling | PROC-1 through PROC-30: generate a parameterized desk, industrial cabinet and potted plant from short scripts; validate units, topology, UVs and placement; export GLB and inspect actual rendered views. |
| Black Cinema runtime | CINE-1 through CINE-23: create a camera cut sequence with animated objects and lights using only code; seek and render the same frame repeatedly with deterministic state and aligned audio timing. |
| Animation runtime | ANIM-1 through ANIM-12: import a skeleton and animation clip, validate CPU/GPU skinning and demonstrate correct playback and shadow integration. Expand rigging and character features after this foundation. |
| AI integration | AIM-1 through AIM-29: an authorized model can query scene state, propose and preview a change, generate a validated asset, apply an approved transaction, inspect the render and undo its edit. Test with mocked providers before connecting external services. |
| 2D game foundation | D2-1 through D2-24: render sprites, animate characters, load tilemaps, resolve collisions and run a small playable scene using a lightweight render path; verify pixel-perfect capture and fixed-timestep behavior. |
| 2D animation foundation | A2-1 through A2-18: create a short animated 2D character sequence with audio synchronization, layered poses, expressions and transparent frame export; verify deterministic playback and timeline seeking. |
| Integrated showcase | Build a short Black Cinema film that combines procedural 3D props, animated characters, 2D graphics and AI-assisted scene editing. Preserve all sources, rendering settings and permissions. |

### Recommended order for creative systems

1. PROC and AIM foundations: stable geometry schemas, safe transactions, structured inspection and actual preview renders. Connect to existing LAB/AI contracts.
2. CINE and ANIM runtime: deterministic timeline evaluation, transform/property animation, camera cuts and skeletal playback, with headless authoring before GUI work.
3. D2 and A2: lightweight sprite/tile rendering, 2D physics and animation integrated with Black Cinema.
4. Higher-level generators and local model adapters: validate generated assets before importing, respect resource budgets and require approval for external or destructive actions.
5. Black Studio authoring panels, advanced animation tools, offline rendering and the integrated creative showcase.

## Original quick-start packages

- Make Station 04 look AAA: ENV + MAT.
- Fix all visible rendering bugs: ENV-1, ENV-2, ENV-7, GI-1, GI-7, SHD-4, SHD-5, SHD-6, BU-6, BU-7.
- Road to 120 FPS: RHI-1, RHI-2, GI-2, GI-3, GI-4, REF-1, REF-2 and PERF.
- Build the next-generation renderer: GI + REF + SHD + BU + RHI.
- Finish planetary rendering: ATM + CLOUD + FOG + WORLD.

## New creative quick-start packages

- Build the code-first model workshop: PROC-1 through PROC-30, AIM-1 through AIM-8, AIM-13 through AIM-20.
- Build Black Cinema foundations: CINE-1 through CINE-23, ANIM-1 through ANIM-12, AIM-9.
- Build 2D games: D2-1 through D2-24, A2-1 through A2-6.
- Build 2D animation and cinematic tools: A2-1 through A2-18, CINE-1 through CINE-23, AIM-11.
- Build AI creative integration: AIM, PROC and the existing LAB/AI work, staged by permission and capability dependencies.

## Next selected batch

The preceding selector had LAB-1 through LAB-13 selected. Recorded for continuity, not authorization to begin implementation in this save-only turn.

## Source records

- [Master plan](MASTER_PLAN.md)
- [Optimization roadmap](BLACK_ENGINE_OPTIMIZATION_ROADMAP.md)
- [Black Horizon v1 roadmap](BLACK_HORIZON_V1_ROADMAP.md)
- [Current status](CURRENT_STATUS.md)
- [Active next work](NEXT.md)
- [Known failures](KNOWN_FAILURES.md)
- [Production readiness campaign](BLACK_ENGINE_PR005_PRODUCTION_READINESS.md)
- [Latest scene repair evidence](BLACK_HORIZON_QUALITY_V31_SCENE_REPAIR.md)

## Change log

- 2026-12-01: Consolidated original 291 tasks; added 215 future tasks. No engine code changed.
- 2026-12-01: Added Black Cinema and five connected creative systems; 240 additional tasks. Original 506 task rows preserved. Roadmap only; no engine code changed.
- 2026-12-01: Initial source-linked feasibility review and test-design coverage for 91 selected research/documentation/benchmark candidates; eight independent CPU experiments passed. See [coverage registry](../research/RESEARCH_COVERAGE_2026-12-01.md). No task checkbox promoted solely on review.
- 2026-12-01: Second research wave: deeper radiance transport, 2D vector/sprite rendering, animation and generative-model review; six additional CPU reference suites passed. See [integration and readiness](BLACK_ENGINE_RESEARCH_INTEGRATION_2026-12-01.md). Task IDs, priorities and completion status unchanged.
- 2026-12-01: Renderer Foundations v1: partial RHI-1/2/7/9 and PERF-2 implemented and tested; native Vulkan two-color G-buffer proof, sampled resolve, per-pass graph timing, barrier spans and bounded transient plane allocation. 1080p Station 04 pixel-exact to prior binary; 144 measured 720p frames. See [verified checkpoint](BLACK_ENGINE_RENDERER_FOUNDATIONS_V1.md). Full deferred renderer and D3D12 MRT not yet complete.
- 2026-12-01: Renderer Foundations v2: real Station 04 material G-buffer and separate diagnostic resolve, 117 opaque draws / 2.64M source triangles, full-plane CPU/forward parity within one 8-bit channel level at 720p/1080p. Optional mip-chain mode qualified; RHI-1/2 remain partial pending production PBR integration. See [verified checkpoint](BLACK_ENGINE_RENDERER_FOUNDATIONS_V2.md).
- 2026-12-01: Renderer Foundations v3: native Vulkan HDR direct GGX lighting, world-position reconstruction and 16 scene point lights; 720p/1080p captures and 200,000 CPU BRDF samples. See [verified checkpoint](BLACK_ENGINE_RENDERER_FOUNDATIONS_V3.md). Standalone prototype; production deferred integration, clustered lights, shadows and GI remain open.

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Essential native import milestone: COMPLETE (2026-12-22)

Owner marked the five essential extensions complete for their **verified native importer/runtime profile** after Batch 10. BAP-F001, F002 and F003 are closed at this milestone (three grouped roadmap entries, five unique file extensions); not a certification of every vendor extension or production-ready engine as a whole.

| Extension | Native scope | Milestone |
| --- | --- | --- |
| `.glb` | Binary glTF static meshes, materials, rig/morph animation and native curves | Complete |
| `.gltf` | JSON glTF and supported dependencies, same declared native rig/material profile | Complete |
| `.fbx` | Supported native binary/ASCII rigid and skeletal assets, textures, morphs, event-aware cooked animation | Complete |
| `.obj` | Native polygon mesh, UV/normal/tangent and material partitions | Complete |
| `.mtl` | Native supported material definitions, image maps, shared planar UV transforms | Complete |

Evidence: [Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), 58/58 fresh-package checks, 18/18 native tests, 33/33 CPU on each OS, 13 cooked assets, [Windows CI](https://github.com/kiacoder/black-engine/actions/runs/51086097327) and [Linux CI](https://github.com/kiacoder/black-engine/actions/runs/51086097533) both green on `65197e3`. Windows native Vulkan/D3D12 ordinary PBR CPU/GPU; Linux portable CPU/headless. Full-format conformance, unsupported advanced material/FBX/OBJ semantics, clean retail GUI and physical Linux GPU remain separately tracked. BAP-F095 and F098 are broader material coverage tasks and stay open; the supported MTL/glTF material importer itself is included in this completed milestone.

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).

## Scene interchange Batch 6 (2026-12-22)

Batch 6 adds bounded worker launch/cancellation, strict Linux isolation for self-contained USD and native Alembic, explicitly refused unsupported strict routes, upgraded Pillow 13.0.0, libjpeg-turbo 3.2.2 and Alembic 1.8.13, malformed-file and exact cooked replay verification. Blender 5.2.2/5.3.0 remains verified in trusted authoring mode; actual strict Blender background startup is not qualified. The Windows worker is not an OS filesystem/network sandbox. All three production rows stay open for security/platform, semantic coverage, reimport and final release gates. [Batch 6 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md).

## Scene interchange Batch 7 (2026-12-23)

Batch 7 adds the editor-facing scene asset registry with stable UUID, content-addressed cooked revisions, source/dependency/tool provenance, stale detection, bounded transactional reimport and rollback, cooperative cancellation and revision-bound character overlay namespaces. Twelve unit checks and seven real workflow scenarios per Windows/WSL passed, including strict-positive WSL USDZ/Alembic and intentional Windows strict refusals. Native Vulkan editor handoff restored all three original images bit-for-bit after source removal. All three format production rows remain open for full final qualification, broader semantics, host security, complete GUI and physical Linux graphics. [Batch 7 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md).

## Scene interchange Batch 8 (2026-12-23)

Batch 8 final planned qualification verifies an independently authored Blender DCC workload (36 parts, 33,152 triangles) through all six source extensions, three repeat cooks per OS, exact cross-platform asset hashes, exact 36 per-authored-path USD mesh/material payloads, strict WSL closed USDZ/native ABC, and 19-asset fresh packages (86/86 Windows, 28/28 WSL Linux CPU). Six public USD cases include four intentional unsupported refusals; two genuine upstream Alembic HDF5 archives refuse. Bounded trusted workflows are qualified, but all three production rows remain open because broader semantics, full host isolation, GUI, p99/physical Linux GPU and exact-revision hosted gates remain. Do not equate finishing planned batches with full production ready. [Batch 8 qualification](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md).

## Scene interchange Batch 9 (2026-12-23)

Batch 9 adds explicit USD Skel classicLinear animation baking through pinned 26.11 SDK into native source-free geometry caches. Genuine RiggedSimple (50 authored poses) and RiggedFigure (2 authored, 31 resampled poses) pass independent position/normal oracles on Windows and WSL including strict Linux with exact cooked hashes; two-root local composition, source-free registry rollback and actual native Vulkan/D3D12 render verified. Default unsupported rig refusal remains. This is a baked animation lane, not native editable USD joints or arbitrary UsdSkel. Full production rows stay open. [Batch 9 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md).

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


## Scene interchange Batch 23 (2026-12-23)

Bounded static USD texture-coordinate graphs and material-specific UV charts are implemented and qualified: up to eight chained transforms and eight named charts across partitions, one effective chart/transform per native material part, positive-axis-aligned normal-map scale/translation. 24 real four-container imports across Windows/WSL, 18 malformed refusals, 24 tangent checks, 10 legacy regression passes, 12 native Vulkan/D3D12 renders with six graph/control pairs and six cross-backend pairs all pixel-identical; maximum UV error 2.9496e-8. Strict WSL self-contained USDZ qualified; arbitrary shader networks, animated/per-map UVs, physical Linux GPU and final full-format production gates remain open. See [Batch 23 report](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) and [proof](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch23-results.json).


## Scene interchange Batch 24 (2026-12-23)

Blender 5.2.2 and 5.3.0 trusted-authoring bridge now converts bounded named relative shape-key animation into native editable .bchar, standalone or mixed with skeletal animation. 68 actual Windows/WSL host checks, exact cross-host native asset bytes, maximum source geometry error 1.491e-7 m, 8 actual native Vulkan/D3D12 runs with 5.96046e-8 CPU/GPU error and exact morph undo pixels. Legacy Blender checks passed. Static/absolute/masked/muted/nonlinear shapes, drivers/NLA, tangent-space normal maps and hostile input remain refused. [Detailed Batch 24 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md).

## Scene interchange Batch 25 (2026-12-23)

Pinned native Ogawa Alembic SDK now expands bounded archive-local acyclic mesh/hierarchy instances with use-site transforms, inherited visibility, distinct part/face-set paths and reflected winding. Actual Windows MSVC + strict WSL native cook, independent exact decoded-cache oracle, identical 1,635-byte cache, old malformed corpus unchanged, 2 source-free Vulkan/D3D12 streams with exact paired frame hashes. Missing/cyclic/expanding targets refuse. Not hardware instancing or general nontriangle schema support. [Detailed Batch 25 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md). BAP-F004/F005/F006 remain open pending final release gates.

## Scene interchange Batch 26 (2026-12-23)

Corrected a full Windows renderer link regression by making the renderer own its DQS deformation library dependency. The full Windows CI-equivalent build and 40/40 smoke tests, full Ubuntu WSL CPU build and 42/42 tests, static-CRT audit, 13 source-free headless assets and package/corpus checks pass locally. Strict Linux worker monitoring now continues after stdout/stderr close until process exit; pre-fix regression reproduced, 9/9 isolation tests on each Ubuntu/Kali WSL, actual pinned USD supervisor and Alembic visibility tests passed. Windows strict mode still refuses; periodic staged-output cap is not a disk quota. Exact new hosted CI and broader production gates remain open. [Detailed Batch 26 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md).

## Scene interchange Batch 27 (2026-12-23)

Fresh, manifest-verified ZIP release candidates cover 30 native cooked assets, retaining the 19-asset prior corpus and adding 11 recent DQS, indexed morph, material-UV, Blender shape-key and Alembic instance assets. Every asset is tested by the corrected inventory-driven verifier; same-stem cache/character launchers now have unique names. 131/131 Windows checks (including real Vulkan and D3D12 playback) and 44/44 Ubuntu WSL CPU checks pass. Both .bchar and .bgcache corruption are refused; 27/30 cross-platform cooked hashes match, with the three prior DQS numeric-equivalent but nonidentical outputs retained explicitly. Packages are source-free, not a clean independent physical hardware deployment. Full production gates remain open for strict Windows/Blender source isolation, breadth of unsupported source semantics, physical Linux graphics, independent clean-machine/performance qualification and upcoming exact-revision hosted CI. [Detailed Batch 27 evidence](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md).

## Scene interchange Batches 28–29 (2026-12-23)

Real native cache and character latency profiling adds bounded 100–2000 iteration modes, 30 warmup frames, measured CPU stage/pose/render/deform wall times and serial-matched renderer GPU Frame-scope p50/p99/max. Fixed missed GPU samples by draining every completed timestamp, requiring exact sample coverage; separates retained static playback from explicitly forced restaging. 31/31 Windows and 11/11 WSL functional qualification, 20 total 180-frame Windows native Vulkan/D3D12 timing runs with complete 3,600 GPU observations, plus 4 post-hardening native 100-frame checks and 42/42 matching prior capture images. Warehouse Blender resident GPU skin CPU-wall p50 0.779 ms Vulkan / 0.572 ms D3D12 versus CPU skin 10.592 / 10.556 ms. G-05 gains bounded real timing evidence, not displayed FPS, peak process memory or broad target budgets. Batch 26–27 exact hosted CI all green; BAP-F004/F005/F006 remain open for broader semantics, real isolation, independent clean machine and physical Linux graphics. [Batch 28](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) | [Batch 29](https://github.com/kiacoder/black-engine/blob/main/docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md).
