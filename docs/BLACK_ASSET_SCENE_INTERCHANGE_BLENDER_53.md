# Black Asset Pipeline: Blender 5.3 stable compatibility qualification

2026-12-22 | Follow-up to [Scene interchange Batch 4](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md). User requested latest stable Blender support while retaining the LTS source workflow, before the next Alembic batch. The production acceptance matrix remains authoritative; this extends a bounded mesh/linear-rig/PBR adapter rather than claiming arbitrary Blender project fidelity.

## Release and source semantics

The official [Blender 5.3 release](https://www.blender.org/releases/5-3/) and [stable binary index](https://download.blender.org/release/Blender5.3/) identify Blender 5.3.0, released November 10, 2026. A development daily build is not a generally released stable version. The currently installed Windows portable host reports 5.3.0 Release, build hash 02f0899d78e3. Windows executable SHA-256 6670c69fbb562c0fd1fae1e35f5413a90781cdf7d44af151ee4c9c3b82a38174.

Official [5.3.0 checksums](https://download.blender.org/release/Blender5.3/blender-5.3.0.sha256) for Windows x64 ZIP (425299259 bytes) 3ac567a63d59d9934f7b9213bfb27ba05760e1fb366f8f55c381573ec3eabfa8; Linux x64 tar.xz (406944100 bytes) dacb8264197a3f7fda6001285a5a506fc97ee943881261c2c3bd63c882f22e05. Windows existing portable binary is not a claim that the archive was re-downloaded. Keep Blender separately installed and use exact supported build identity; native packages do not ship Blender or an authoring Python runtime.

Important changes from the official 5.3 release notes:
- [Python API](https://developer.blender.org/docs/release_notes/5.3/python_api/): image color spaces can carry interoperability IDs and name remapping on file load. Color and data maps must preserve semantics, not just string names.
- [Core](https://developer.blender.org/docs/release_notes/5.3/core/): optional project-wide context and stable-saving improvements. Use the private source snapshot, explicitly disable scripts, don't discover or authorize unrelated project content; this is not hostile input isolation.
- [Pipeline and I/O](https://developer.blender.org/docs/release_notes/5.3/pipeline_io/): new glTF extension support and collection-level import/export workflows; unsupported fields must not silently disappear. The [5.3 glTF documentation](https://docs.blender.org/manual/en/5.3/addons/scene_gltf2.html) distinguishes baked scene animation, NLA and editable action semantics.
- [Rendering](https://developer.blender.org/docs/release_notes/5.3/rendering/): point cloud/Gaussian splat editing is a distinct semantic lane. Mesh conversion by itself is not Gaussian splat support.
- [Blend file compatibility guidance](https://developer.blender.org/docs/handbook/guidelines/compatibility_handling_for_blend_files/): correct decoding and preservation are not guaranteed from a version string; new-to-old downgrade must be deliberately constrained.

## Qualification matrix

| Source envelope / actual internal data version | Host exact version/build | Status |
| --- | --- | --- |
| 5.2 `BLENDER17-01v0502`, data 5.2.45 | 5.2.2 LTS d13f752e3b9c | Qualified existing profile retained, Windows and WSL |
| 5.2 same source profile | 5.3.0 02f0899d78e3 | Qualified backward route; eight old-source assets byte-identical to old-host cooks |
| 5.3 `BLENDER17-01v0503`, data 5.3.31 | 5.3.0 02f0899d78e3 | Qualified latest stable bounded profile |
| 5.3 same source profile | 5.2.2 LTS | Refused before opening source; all eight matrix cases, including Zstd |
| Other source headers, data subversions, builds | Any | Explicit refusal until independently qualified |

Exact Linux 5.3 ELF SHA256 baaa36cb5d7a35092388e6d123739b0829012c252b0705bc2debec292e4ebffb. The verified official Linux archive was downloaded once and extracted privately under the user cache; the two prior hash-verified libSM/libICE files were added only if missing. Dependency inspection reported no missing libraries; no privileged or global system changes, overwrites or Linux physical GPU claims.

### Correctness and trust boundaries

- Independently validate the exact source header/allowed host identity before opening; validate Blender's actual internal file data version and returned receipt before cooking/publication. No wildcard 5.x support. The v0502/v0503 envelopes identify source major/minor, not all patch data versions. Source and host are independent compatibility dimensions.
- 5.3's glTF exporter replaced the WebP-specific option with newer compressed-image selection options. Set the supported per-host options so WebP/KTX and extra compressed images remain disabled. Retain core PNG/JPEG, exact 64 packed PBR map bytes, sRGB/data and normal strength; on 5.3 also verify the color interoperability identifiers `srgb_rec709_display` and `data` plus expected names/flags.
- A 5.3 host with old 5.2 source may convert directly; it does not rewrite, upgrade or save the source. 5.3-created source must not enter 5.2's loader. Archive-level compression still explicitly opt-in and bounded.
- 5.3 project marker `.blender_project` is refused in staging/output ancestry before launch and worker validates no active project before/after source load. User extensions directory isolated alongside private config/scripts/data. The pointcloud fixture is refused with specific unsupported object diagnostic; do not assume Gaussian splats are carried as ordinary meshes.
- Found stale previous static CRT cooker during independent matrix bring-up: it dropped the rigid tag in mixed rigs just as the previously corrected native issue. Accounting guard refused, publishing no output. Repeated the actual latest raw source through the current Ninja cooker: 3 parts/172 vertices/290 triangles restored, identical to actual Linux output. No change to native importer was needed. Use a current built cooker, not a stale demo executable. This also verifies safety of native accounting against older tool binaries.

## Actual independent source and same-source cross-platform proof

All eight Windows-authored 5.3 source scenes were converted using separately installed real 5.3 host on Windows and WSL Linux, and the original source SHA, decoded source SHA, GLB SHA, native BCHAR SHA/size, expected native parts/skins, and source-free runtime status match between platforms. Identical cooked byte payload for each asset. The three relevant advanced lanes:
- Evaluated modifier mesh: 18 triangles, 6/12 separate material buckets, independent native cooked rest oracle max error 2.66560e-7 m.
- Packed four-role PBR, raw and actual three-frame compressed .blend: exact native data, raw/compressed cooked SHA equality, independently decoded 64 texture bytes and encoding/normal strength. Windows pinned zstandard 0.25.0 and Linux 3.14 stdlib compressed decode both prove matching source bytes.
- Two independent rig palettes: 168 vertices, 288 triangles, 2 mesh parts/2 skins and scene clip; real Blender world-point vs native cooked comparison at 0/.5/1 s max 3.60e-7 m. Both OS source-free player passes.

Actual full suite: 18 portable bridge checks; fresh pinned 5.3 source on current host 32 reported checks, pinned 5.2 on LTS 29, and pinned 5.2 authored source on 5.3 host backward suite 29 on Windows. The Linux current 5.2/5.3 integration suites and 32 actual public CLI host matrix also pass. All eight accepted assets per lane are replayed after removing generated temporary sources/intermediate GLBs. Test results are reported checks, not a percentage of the overall Blender specification.

## Reproduce the version matrix

~~~text
python tests/blender_asset_bridge_tests.py
python tests/blender_bridge_integration.py --blender /path/to/Blender-5.3 --cook /path/to/current/black_character_cook --player /path/to/current/black_character_player --inspect /path/to/current/black_asset_inspect
python tests/blender_bridge_integration.py --blender /path/to/Blender-5.3 --author-blender /path/to/Blender-5.2 --cook /path/to/current/black_character_cook --player /path/to/current/black_character_player --inspect /path/to/current/black_asset_inspect
python tests/blender_host_matrix_integration.py --lts /path/to/Blender-5.2 --stable /path/to/Blender-5.3 --cook /path/to/current/black_character_cook --player /path/to/current/black_character_player --report new-matrix.json --backward
~~~

Both host executables must be supplied explicitly. The matrix generates actual files in fresh temporary roots, compares all eight 5.2 cooked outputs on the two hosts, checks newer-to-older refusals without publication, verifies source unchanged and replays all accepted .bchar assets source-free. Keep the separately installed optional host and [trusted-local restriction](../tests/assets/interchange_blend_bridge/README.md).

## Fresh package and visual regression

![Actual 5.3-native source-to-cooked captures](media/scene-interchange-blender53-proof.jpg)

Final strict host matrix Windows/WSL **32/32 each**: 24 accepted combinations and eight newer-to-older expected refusals. Every old-to-new cooked payload matches the corresponding old-to-old payload byte-for-byte; the exact diagnostic for mismatch is checked. All accepted assets play after removal of all temporary Blend sources. Native regression suite 36/36 each OS. Portable suite 18/18 each OS. Batch 4 prior hosted CI subsequently all green: [scene interchange](https://github.com/kiacoder/black-engine/actions/runs/51121920133), [Windows](https://github.com/kiacoder/black-engine/actions/runs/51121920259) and [Linux](https://github.com/kiacoder/black-engine/actions/runs/51121920154). New hosted CI pending publication.

Fresh packages contain 12 cooked assets, with all Blender slots populated from actual 5.3 sources. Windows 57/57 including both native graphics APIs and CPU/GPU paths; WSL Linux 15/15 CPU; actual external raw .blend/.abc refuse, no mutable authoring data or SDK in package. Immutable manifest and static CRT audit pass.
- Windows local ZIP SHA256 7ad7e4577097915275ecfe2643abb0172629e82a2c6b43eff885522e366b9f14 (12602756 bytes, 34 immutable files).
- Linux local CPU ZIP SHA256 afbc915d2d07f8cffa2a7ded72ce49a5df70cd776297f58698ebbf9e81d9fe47 (2273710 bytes, 19 immutable files).
- The latest 5.3 package's capture hashes and entire measured screenshot comparison ledger are identical to the Batch 4 5.2 package. That includes all three diagnostic lanes: native Vulkan/D3D12 CPU/GPU comparisons and start/end intent. Compressed PBR and multirig midpoint equal across four paths; evaluated static GPU cross-API differences 198/614400 pixels, mean 0.0022054/255, peak 15. No visual degradation across the qualified versions.

[Exact version/host matrix and native receipt ledger](media/scene-interchange-blender53-results.json) | [Actual image metrics](media/scene-interchange-blender53-proof.json). No full Blender authoring semantics claim. Proceed to [production gates](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md) and next planned Alembic batch.

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).


## Batch 6 security qualification boundary

The trusted-local Blender 5.2.2/5.3.0 compatibility matrix above remains in
scope: actual fresh Windows and WSL integrations passed both versions.
Windows now creates workers suspended and assigns a memory-bounded Job Object
before resuming the primary thread; cancellation/timeout drains descendants.
Private stages are partitioned and aggregate byte/entry limits are polled
(768 MiB, 2048 entries), not an operating-system disk quota.

The experimental Linux strict route is separately fail-closed. Actual
Blender --version succeeds, but strict background startup or worker loading
fails/times out on both exact host pins; raw .blend hostile-file conversion
is therefore **not qualified**. Strict compressed source refuses before
decoder invocation, and strict Windows refuses because no equivalent
filesystem/network sandbox has been implemented. Actual Blender-exported
multi-rig GLB downstream native cooker/player succeeds under the Linux
strict helper (2 skins, 168 vertices, 31 distinct poses), which does not
prove strict Blender-source loading. See the [fixture threat boundaries
and Batch 6 evidence](../tests/assets/interchange_blend_bridge/README.md#batch-6-worker-hardening-and-strict-route-boundary-2026-12-22).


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
