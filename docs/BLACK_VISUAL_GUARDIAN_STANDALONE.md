# Black Visual Guardian 4.0 experimental

## Current BVG checkpoint (2026-12-08)

**Current-scene V58: 60/68 original, 61/71 expanded.** Best archived result: 61/68 and 62/71. V46 remains the accepted experimental baseline. The CLI documentation below is independent of the current native capture status. The capture pair and its reports are linked in the status ledger. [Current evidence and gate ledger](BVG_CURRENT_EVIDENCE.md).
This is a repository status note, not a new standalone package release. Existing package version and usage below are historical.


Standalone deterministic graphics diagnostics for Black Engine. CPU components require Python 3.11+ and NumPy/Pillow; Git is required for bisect. Native capture requires a compatible Black Engine Release executable, Windows/Vulkan and NVIDIA telemetry. No AI, network, automatic reference promotion, or automatic source changes.

## Start
From the extracted package or repository root:
```powershell
.\bvg.cmd --help
.\bvg.cmd selftest
.\bvg.cmd oracle --output runs/oracle
.\bvg.cmd fuzz --count 32 --output runs/fuzz
.\bvg.cmd motion --output runs/motion
```
The repository and portable package share the same optional developer-tool requirements. From a repository root the profile is tools/requirements.txt; from an extracted package it is requirements.txt. The optional GI profile (tools/requirements-gi.txt in the repository, requirements-gi.txt in the package) adds Numba and llvmlite. The earlier exact-version compatibility baselines were checked on Python 3.12.10; the optional Pillow pin has since been updated for dependency security. These are not a security lock or engine runtime requirements. OpenUSD and Blender keep their own isolated requirements.

**Security limitation:** Pillow is pinned to 13.0.0, matching the isolated OpenUSD bridge version and excluding advisory ranges with a first patched release of 13.0.0. The remaining [GHSA-rr9w-vmjp-9cg9](https://github.com/advisories/GHSA-rr9w-vmjp-9cg9) has no released fix as of this review and still affects this version. Use only trusted local images; the pin is not a certification of untrusted-image handling. The optional GI profile inherits the same Pillow pin. Review current security and package availability before installing:
```powershell
# repository root, in an existing isolated developer Python environment
python -m pip install -r tools/requirements.txt
# or extracted standalone package root
python -m pip install -r requirements.txt
```
After dependencies are installed, CPU commands work offline. On other platforms use python tools/bvg.py directly. Output paths must be new unless a command explicitly uses a preexisting input.

## CLI data and diagnostics contract

For the supported BVG unified CLI and scene asset editor, pass --verbose before the subcommand to include debug diagnostics on stderr. JSON-producing commands keep stdout reserved for their existing machine-readable result data and preserve report-file formats. BVG check/capture/selftest delegate to existing tools and retain their output and status protocols. Exit 0 = success, 1 = completed BVG gate failure, 2 = usage/refusal/incomplete operation; scene asset editor retains its existing exit 3 for cancellation (JSON status cancelled), 2 for refusal and 0 for successful commands including status reports that may describe a stale asset. This is a scoped CLI migration, not a claim that every historical research/benchmark script has been converted.

## Native usage
```powershell
.\bvg.cmd capture --engine-root C:\path\to\black-engine --resolution 720p --temporal --motion --output runs/station
.\bvg.cmd native-lab --engine-root C:\path\to\black-engine --seed 1 --output runs/native-lab
.\bvg.cmd check runs/station/capture --resolution 720p --temporal --motion --output runs/replay
.\bvg.cmd diagnose runs/station/diagnostics/report.json --output runs/diagnosis.json
```
Native capture defaults to repaired Station lighting and optimized planar prepass. Optional --lean-readback reduces intermediate diagnostic transfer volume and keeps the full final capture (native-tested at 720p/1080p; V6 matched 1080p pair passes strict equality; pacing remains open). Optional --fused-mrt enables the experimental three-target Vulkan geometry/emission pass. Optional --frustum enables conservative off-camera object submission rejection. Optional --boundary-gi enables the experimental prebuilt narrow-shell GI cache when its field is present. Use --legacy for historical visual policy or --full-planar for the repaired full reflection reference. Use --cross-resolution PATH to compare a matched 720p/1080p pair; --previous-report PATH for the regression ledger. Native captures are thermal-gated (start <=70 C, own process stopped >=83 C). Exit 1 means a detected gate failure, not a successful image. Exit 2 means invalid/incomplete native capture or command.

## Modules
| Command | Scope |
|---|---|
| check / capture | Station 04 native gate plus default multiscale lighting review and optional matched GI-zero attribution; actual count depends on enabled groups |
| selftest | CPU checker, standalone and lighting-forensics unit tests; --capture adds archived native-buffer mutation tests |
| lighting-rays | Independently sample opaque source mesh intersections at point-shadow atlas texel centers |
| oracle | FP64 bounded analytic diffuse sphere transport, direct/emission/sky and indirect components, per-pixel Monte Carlo standard errors; NPZ + PNG |
| lab / fuzz | Seeded analytic metamorphic experiments and automatic failing-scene reduction |
| native-lab | Generate indexed GLB box scenes, native direct-light captures and independent all-light oracle; light scaling and draw-order controls (default noncontact; --contact adversarial depth ties) |
| pair | Same-scene native GI-zero or emission-zero control comparison; capture --control MODE to obtain control |
| native-oracle | FP64 native GI-zero direct BRDF and point-atlas sampling check; uses existing maps, not independent caster raster |
| xray | Native pixel buffer values, world reconstruction, CPU-picked GLB triangles/UVs and depth match; optional --root and --manifest |
| diagnose | Automatically sample failure masks and identify candidate mesh surfaces |
| assets | GLB geometry/UV texel-space distortion and potential AABB overlap candidates |
| motion | Independent analytic camera sweep and loop closure |
| reference | Compare matched analytic HDR NPZs with reference uncertainty |
| locate | Ordered historical report transitions |
| bisect | Explicit trusted test command in disposable Git worktrees; first-parent monotonic transition only |
| frontier | Pareto rank candidates with identical explicit nonnegative cost objectives and protected failures |

## Scope and limitations
The main native gate is still a fixed Station profile. UV zero-area and bounding-box intersections are diagnostic candidates (palette UVs, intended contacts and shared volumes may be valid). X-Ray CPU picking is not native GPU object-ID instrumentation; alpha and raster edge rules may differ. The analytic path renderer supports spheres and diffuse transport only, not arbitrary Black Engine scenes, full PBR, glossy transport or dielectric refraction. Its uncertainty estimates do not account for finite bounce truncation. Native motion detection measures rough-surface reprojection stability; it does not certify TAA, animated objects or all disocclusions. Native direct oracle and controlled GI addition do not independently certify baked GI visibility/transport. Fuzz testing is bounded and seeded; native generated scenes are a separate small test-world path. Git bisect requires explicitly trusted command JSON argv, assumes monotonic first-parent history, and does not check out the active tree. Frontier consumes measured objective values supplied by the caller; it does not automatically optimize settings or certify quality. No universal photorealism certification.

## Evidence and workflows
The repo's docs/BLACK_VISUAL_GUARDIAN_V3.md records verified runs, failures, and next work. The portable package excludes native executables, scene assets, raw captures and third-party dependency binaries. Use --engine-root to connect to the installed engine. JSON and local HTML reports are intended for CI and human-readable diagnostics; no AI necessary.

Static --temporal captures now additionally enforce BVG-TMP-004 exact SHA-256 repeatability across all eight fixed-pose HDR, display and visibility frames. This is a deterministic fixture contract, not a general stochastic/TAA requirement.

Optional --stage-host defers intermediate diagnostic file writes using bounded host staging (up to 1.5 GiB); --clear-cert optionally accelerates validated boundary GI empty lists. Host telemetry is checked against output file sizes. Both are opt-in. Vulkan readback prefers cached coherent host memory.

## Lighting forensics (V4)
Default check and capture now include BVG-LFX-000 through 008: multiscale, geometry/material-conditioned localized lighting anomaly candidates. Masked foliage, metallic/glossy, dark-albedo and self-emissive receivers are excluded from this diffuse proxy. Ordinary sun transitions are excluded using the visibility buffer; legitimate local-light and GI boundaries may still trigger. All candidates have explicit thresholds, connected regions, bounding boxes and red overlay evidence. FAIL on a lighting_review check means review required, not confirmed physical error. Do not waive it automatically or equate it with an invariant failure.

Optional matched GI-zero control adds BVG-LFX-009 (negative non-leaf GI residual; 1e-5 existing tolerance), 010 and 011 (indirect/direct discontinuity attribution). Strictly verifies camera/policy, geometry, shadow atlas, light records and emission; leaf BSDF also changes in the zero control and is excluded. No automatic baseline promotion.

```powershell
.\bvg.cmd check runs/station/capture --resolution 1080p --lighting-control runs/gi-zero/capture --output runs/lighting
.\bvg.cmd lighting-rays runs/lighting/report.json --root path/to/project-horizon --manifest path/to/scene.txt --samples 64 --output runs/shadow-geometry.json
python tools/test_bvg_lighting.py --known-report runs/lighting/report.json
```

lighting-rays samples spatially stratified candidates and the strongest eligible local light, traces FP64 rays through opaque source GLBs, and compares GPU atlas depth. It tests sampled texels only; edge, cutout, alternate LOD and dynamic-transform cases are not certified. Geometry/atlas agreement is not a GI transport or soft-shadow correctness guarantee. The optional known-report positive control is specific to the archived Station 04 cart/duct screenshot areas. It does not configure the detector.

## V8 experimental scene repair

Capture flags --surface-gi --filtered-probes --area-lights select the static filtered chart and four-point rectangular emitter quadrature. Requires matching baked field. Existing default preserved. Native direct oracle and lighting-rays understand the guarded area-light atlas layout. This is not a dynamic GI certification. See BLACK_ENGINE_BVG_REPAIR_V8.md for results and open findings.

V11 optional --receiver-repair (requires --area-lights) recovers one-sided receiver normals at depth discontinuities; can combine with experimental --metric-bias. V9 remains the faster reference. tools/bvg_shadow_bias_audit.py traces flagged acne pixels to independent source mesh and atlas depth. See BLACK_ENGINE_BVG_REPAIR_V11.md.

## V12 directional shadow coverage

Optional --far-sun uses a static 128m secondary page; --wide-sun selects rejected coarse scene-wide experiment. The two-page capture automatically adds BVG-SHD-008 and 009, and retains legacy near-only compatibility. Run tools/verify_bvg_sun_atlas.py --help for independent source-mesh sampled atlas audit; requires original scene assets. See BLACK_ENGINE_BVG_REPAIR_V12.md for results and limitations.

## V13 experimental far-page receiver analysis

Use `bvg far-receiver-audit CAPTURE PRIOR --root ROOT --manifest MANIFEST --resolution 720p --output REPORT.json` with a matched V12 sun-atlas audit report. Native capture flags `--far-sun --far-plane` and optional `--far-plane-coherent` remain unqualified experiments. See [V13 evidence](BLACK_ENGINE_BVG_REPAIR_V13.md). The CPU replay is not a full filtered-shadow oracle.

## V14 directional shadow tap oracle

Use `bvg sun-tap-oracle BASE AUDIT --candidate CAPTURE --root ROOT --manifest MANIFEST --connected-patch --output REPORT.json` for sampled opaque far-sun visibility bounds. Multiple --candidate options compare matched inputs; the gate checks the final candidate. Unresolved triangle-edge weight is explicit. Optional native `--far-plane-normal-fallback` requires `--far-plane-coherent --far-plane --far-sun`; not production-qualified. See [V14 evidence](BLACK_ENGINE_BVG_REPAIR_V14.md).

## V15 primitive raster-plane audit

Use `bvg raster-plane-audit CAPTURE ORACLE --resolution 720p --output REPORT.json` with a final-candidate sun-tap oracle report. Full attachment validity and sampled source-normal agreement are distinct checks. Optional capture flags `--far-sun --far-plane --raster-plane --fused-mrt` require Vulkan four-target capability. This is not a full lighting correctness certificate. See [V15 evidence](BLACK_ENGINE_BVG_REPAIR_V15.md).

## V16 compact raster planes and contact attribution

Optional `--compact-plane` requires `--raster-plane`; existing normal audit accepts both formats. Use `bvg contact-attribution BASE CONTROL TARGET MASK --resolution 1080p --output REPORT.json` for matched GI-zero decomposition of LFX-006 candidates. Attribution is not a physical occlusion proof. See [V16 evidence](BLACK_ENGINE_BVG_REPAIR_V16.md).

## V17 local shadow geometry and contrast replay

Use `bvg local-contact-replay CAPTURE CONTROL ATTRIBUTION --resolution 1080p --output REPORT.json` then `bvg local-tap-oracle CAPTURE ATTRIBUTION --root ROOT --manifest MANIFEST --resolution 1080p --replay REPORT.json --output ORACLE.json` for targeted shadow-bias evidence. No replay flag selects spatially stratified contact pairs. Optional `--local-metric` is not production-qualified. See [V17 evidence](BLACK_ENGINE_BVG_REPAIR_V17.md).

## V18 GI chart audit and bounded refinement

Optional GI integration requires dependencies from requirements-gi.txt. Use `bvg gi-contact-chart-audit CAPTURE CONTROL ATTRIBUTION FIELD CHARTS MANIFEST --resolution 1080p --output REPORT.json` for receiver-position numerical replay. Run `tools/bvg_refine_surface_charts.py` with field, source, output and repeated --chart ID:SCALE to refine complete world-space charts; original data is retained. Optional native --refined-charts requires --mesh-charts. This is not a full physical GI oracle. See [V18 evidence](BLACK_ENGINE_BVG_REPAIR_V18.md).

## V19 native chart delta and oriented transition

Use `bvg chart-delta-audit BASE CANDIDATE OLD_FIELD NEW_FIELD --resolution 1080p --output REPORT.json` for native HDR isolation. Use `bvg gi-transition-audit CAPTURE CONTROL AUDIT FIELD CHARTS ROOT MANIFEST --resolution 1080p --delta-audit REPORT.json --output TRANSITIONS.json` for source-matched chart/fallback contrast. Delta evidence required when chart field differs from prior audit. Optional GI dependencies required. See [V19 evidence](BLACK_ENGINE_BVG_REPAIR_V19.md).

## V20 oriented surface charts

Optional GI dependencies required for baking. Run `tools/bvg_pack_oriented_charts.py FIELD CHARTS ROOT MANIFEST ASSET OUTPUT --samples 256` for source-derived rectangular patches. Native flag --oriented-charts requires refined charts and compact plane. Validate with `bvg oriented-chart-audit BASE CANDIDATE GI_ZERO FIELD CHARTS ORIENTED --resolution 1080p --transition TRANSITIONS.json --output REPORT.json`. This checks numerical regional model consistency and native isolation, not physical ground truth. See [V20 evidence](BLACK_ENGINE_BVG_REPAIR_V20.md).

## V21 multi-asset oriented chart expansion

Use `tools/bvg_expand_oriented_charts.py FIELD CHARTS ROOT MANIFEST PRIOR INVENTORY OUTPUT` to append source-derived patches while retaining prior payloads. Native --expanded-oriented requires --oriented-charts. Verify with `bvg expanded-oriented-audit BASE CANDIDATE GI_ZERO FIELD CHARTS OLD NEW ROOT MANIFEST --resolution 1080p --output REPORT.json` (optional GI dependencies). See [V21 evidence](BLACK_ENGINE_BVG_REPAIR_V21.md).

## V22 spatial mask and ridge witnesses

Optional native --oriented-grid requires --expanded-oriented; --oriented-grid-early requires --oriented-grid. Use `bvg oriented-grid-audit BASE CANDIDATE FIELD --resolution 1080p --output REPORT.json` for native exact output and candidate checks. Use `bvg dark-ridge-witness OLD_RUN NEW_RUN GI_ZERO ROOT MANIFEST --resolution 1080p --output REPORT.json` for introduced ridge source/contrast localization. See [V22 evidence](BLACK_ENGINE_BVG_REPAIR_V22.md).

## V23 triangle GI

Optional GI dependencies required for baking. Use `tools/bvg_pack_triangle_gi.py FIELD CHARTS ORIENTED ROOT MANIFEST ASSET OUTPUT --triangle ID` with repeated triangle IDs. Native --triangle-gi requires --oriented-grid-early. Verify with `bvg triangle-gi-audit BASE CANDIDATE GI_ZERO ORIENTED CHARTS TRIANGLE --resolution 1080p --witness REPORT.json --output AUDIT.json`. See [V23 evidence](BLACK_ENGINE_BVG_REPAIR_V23.md).

## V24 adaptive triangle sampling and sharp boundary witnesses

Use `bvg sharp-boundary-witness OLD_RUN NEW_RUN GI_ZERO ROOT MANIFEST --resolution 1080p --output REPORT.json` then `bvg sharp-boundary-reference CAPTURE WITNESS FIELD --output REFERENCE.json` (optional GI dependencies). BTG2 warped triangle GI requires --triangle-gi and --warped-triangle. The adaptive and warp experiment scripts preserve original fields. See [V24 evidence](BLACK_ENGINE_BVG_REPAIR_V24.md).

## V25 alternate camera and fallback profiling

Native runner --view side/close requires --capture-only. Use `bvg holdout-view CAPTURE GI_ZERO FIELD CHARTS RECT TRI --view close --resolution 720p --output AUDIT_DIR` for numerical lookup and view-independent lighting review. `bvg native-oracle CAPTURE --view close --resolution 720p` verifies direct BRDF. Optional `bvg holdout-surface-rank CAPTURE GI_ZERO AUDIT_DIR FIELD ROOT MANIFEST --output REPORT.json` requires GI dependencies. --profile-toggle on/off and --profile-no-fallback are diagnostic-only; holdout-view --profile accepts the diagnostic capture. Never treat a disabled fallback as a production optimization. See [V25 evidence](BLACK_ENGINE_BVG_REPAIR_V25.md).

## V26 fallback candidate refinement

Use `bvg fallback-workload CAPTURE GIW8 SHELL CHARTS RECT TRI --resolution 1080p --output REPORT.json` to rank bounded receiver-cell/probe pairs. Optional --refinement BFR1 evaluates fine candidate counts. Bake with `tools/bvg_pack_fallback_refinement.py GIW8 RANKING OUTPUT` (optional GI dependencies), then verify via `bvg fallback-refinement-oracle GIW8 BFR1 --output REPORT.json`. Native --fallback-fine on/reference and --fallback-shell on/reference are experimental, require warped GI; reference requires capture-only. Compare with `bvg fallback-compare REF CANDIDATE ORIGINAL --mode fine --resolution 1080p --output REPORT.json`. See [V26 evidence](BLACK_ENGINE_BVG_REPAIR_V26.md).

## V27 GPU traversal telemetry and sentinel cache

Native --traversal-telemetry requires --fallback-fine on/reference and --capture-only. Output traversal.raw is diagnostic counters, not HDR. Use `bvg traversal-telemetry REF CANDIDATE ORIGINAL --resolution 1080p --output AUDIT_DIR`. Optional GI dependencies: bake BFS1 with `tools/bvg_pack_sentinel_cache.py GIW8 OUTPUT`, test via `bvg sentinel-cache-oracle GIW8 BFS1 --output REPORT.json`, select whole cells via `tools/bvg_select_sentinel_cache.py BFS1 REPORT SELECTIVE`, then fresh seed --seed 20261204. Native --sentinel-cache on/reference is experimental; compare using `bvg fallback-compare REF CANDIDATE ORIGINAL --mode sentinel --resolution 1080p --output REPORT.json`. See [V27 evidence](BLACK_ENGINE_BVG_REPAIR_V27.md).
