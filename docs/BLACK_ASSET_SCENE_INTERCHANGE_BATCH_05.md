# Black Asset Pipeline: Scene interchange Batch 5 - Alembic animation and bounded geometry-cache streaming

2026-12-22 | Engine-only continuation of [Batch 4](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md) and [Blender 5.3 qualification](BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md). Scope: BAP-F006 native Alembic SDK source semantics and shared .bgcache runtime. [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Research and design distinctions

- [Pinned Alembic 1.8.9 visibility implementation](https://github.com/alembic/alembic/blob/1.8.9/lib/Alembic/AbcGeom/Visibility.cpp) distinguishes explicit visible, hidden and deferred inheritance. Walk up the hierarchy to the nearest explicit authored value, rather than treating visibility as a conjunction of every ancestor flag. A property may change at a separate sample clock from mesh geometry or transforms.
- [Official time sampling wiki](https://github.com/alembic/alembic/wiki/Time-Sampling) and [SDK TimeSampling API](https://github.com/alembic/alembic/blob/1.8.9/lib/Alembic/AbcCoreAbstract/TimeSampling.h): uniform and cyclic clocks express repeating time intervals, acyclic clocks explicit event times. Store absolute seconds and build the exact supported property-time union. Native cached default semantics remain previous authored sample hold; explicit index-correspondence interpolation must not invent visibility or topology between discrete changes.
- An absent draw is a legitimate frame state, not missing data or failed import. Older BLACKGEO v1 deliberately rejected zero-part frames; preserve its byte-level meaning and introduce a v2 mixed-visibility lane rather than silently accepting a new interpretation in old files. Use independently established empty-scene raster evidence so stale geometry is detectable.
- File-backed playback and cooking are different memory problems. An out-of-core reader can validate the full archive in a sequential bounded scan then range-read individual decoded frames on demand without retaining the archive. This is not an unlimited-sized cache, background asynchronous I/O, GPU decoding, or streaming cooker claim. Keep a measurable frame budget and publish no state on failed validation; detect file mutation at reread rather than silently showing unverified bytes.
- Points, Curves, SubD, camera and arbitrary procedural schemas require their own faithful native representation and renderer/editor semantics. Refusal is preferable to silently treating them as polygon mesh topology.

## Implementation and evidence

### Bounded range-reader and versioned visibility cache

Existing BLACKGEO v1 byte layout and default eager reader remain. The explicit empty-frame build policy selects wire version 2 only for a mix of at least one visible and one zero-part frame; canonical empty payload is four zero bytes, zero part/vertex/triangle counts and finite zero bounds. All-empty and noncanonical v2 mixes refuse. Old v1 stays a strict nonempty frame format. The existing native codec remains responsible for regular meshes/materials. Interpolation holds the previous frame rather than inventing matching topology across visible/hidden boundaries.

The new opt-in file-backed reader first validates header, length, entire archive CRC, chronology, per-frame extent and decoded payloads. It records frame offsets and per-frame CRC and keeps one open verified source file handle. Sequential validation retains only a bounded frame buffer and sample metadata (no whole byte archive). Playback uses direct range reads with per-frame CRC checking and a one-encoded-frame cache, evicting before a new allocation. Post-validation in-place corruption is rejected when an uncached frame is reread. A cached already-verified encoded frame may continue to play from its previously verified bytes. CRC catches corruption, does not authenticate malicious input. Existing 256 MiB total v1/v2 archive and 4096-frame/one-hour limits remain; streaming default encoded frame budget 32 MiB, configurable up to 64 MiB. Decoded geometry, native codec input copy and OS cache are separate memory costs. This is not a streaming writer or asynchronous GPU decoding path.

### Measured streaming benefit and tradeoff

A deterministic 67,139,104-byte native stress archive contains 64 frames with a 1 MiB embedded texture each, SHA256 c4c502f90b2e7fe7853a55d51d91298f2af4164b38a3392620a480124d78fbc6. Eager and streamed full headless playback transcripts agree exactly across Windows and WSL (134 lines including position hashes). Native frame encoded buffer peak and retained count each 1,049,032 bytes, decoder input-copy peak the same. Full upfront validation reads 67,139,104 bytes, full replay range reads 64 / 67,138,048 bytes. Repeated/out-of-order seven queries executed five physical frame range reads with two encoded cache hits. A 1 MiB requested frame budget refuses this archive rather than allocating beyond it.

| Separate-process metric | Eager | Streamed |
| --- | ---: | ---: |
| Windows peak Working Set (psutil process observation) | 73,723,904 B (70.31 MiB) | 7,651,328 B (7.30 MiB) |
| Windows wall | 262 ms | 564 ms |
| WSL Linux peak child RSS (getrusage) | 73,904,128 B (70.48 MiB) | 13,041,664 B (12.44 MiB) |
| WSL Linux wall | 400 ms | 1054 ms |

Measured process memory is about 89.6% lower on Windows and 82.4% lower on WSL; streamed full playback is slower due to upfront validation plus repeated range reads and CRC. Those are bounded stress observations on the same laptop, not throughput or physical Linux graphics guarantees. Short-lived process sampling and platform RSS definitions differ; report each metric separately rather than pretending they are identical. These observations exclude OS page cache as a process-owned allocation. Retain the eager path for small assets.

### Native graphics proof

On Windows actual Vulkan and D3D12 ordinary native PBR preview, `--stream` and eager paths are separately loaded. For the pre-existing v1 Alembic animation and a small native v2 visible/empty/visible fixture, all eight render runs passed and all fourteen same-API authored capture comparisons are pixel-identical eager vs streamed. The empty v2 frame exactly matches a separately captured floor-only scene reference, with visible-before and visible-after hashes distinct. Native visibility fixture logs at times 0/1/2 show 1/0/1 parts, 4/0/4 vertices and 2/0/2 triangles; lit draw counts 2/1/2 (floor plus visible meshes). Native v2 streaming proof: 1004 bytes archive, 460 bytes peak encoded buffer, 3 ranges / 924 bytes. Physical Linux GPU is not claimed.

The preview now supports `--stream`, `--verify-all` (maximum 32 authored frames), and `--verify-visibility` (visible-empty-visible sequence and exact floor-only reference). Empty frames are excluded from camera framing bounds, staged as an empty entity set, and do not manufacture a shadow-casting dummy. The source-free native player can show disappearance/reappearance with no original Alembic source or installed authoring SDK.

### Native Alembic visibility and independent property clocks

The optional pinned 1.8.9 C++ Ogawa SDK lane now tracks nearest explicit visibility opinion at the correct property floor time and respects inherited transforms and transform inheritance resets. Mesh position, normals, UVs, face membership, xform value/inheritance and visibility event clocks participate in supported time unions. Hidden source geometry is still validated at authored events before skipping draw parts; a hidden malformed mesh is not a loophole, and invalid future visibility is refused during validation. No dummy mesh is inserted for a fully hidden event; v2 enabled only for actual zero-part frames. Unsupported schemas retain explicit Points/Curves/SubD/Camera diagnostics.

Actual SDK-authored independent visibility fixture `tests/assets/interchange_alembic/visibility_sdk.abc` (4862 bytes, SHA256 e2efb1a39c41418af47e5de9392232fcef5c8e15b0b4896f766653712389af96) exercises 17 exact mixed cyclic/acyclic union events, positions/UV/normals, independent transform values/inheritance clocks, visibility override/deferred inheritance, fully hidden/reappear events and malformed cases. Pinned optional SDK tests pass strict MSVC and GCC builds. Original source was removed after cook for eager and file-backed runtime tests.

Three genuine unmodified Blender 5.3 native .abc exports ([original fixture and authored/independent archive oracle](../tests/assets/interchange_alembic/blender53_visibility/README.md)) exercise five absolute sample events at 30 Hz (frames 11..15), nonuniform affine transforms, deforming geometry, face sets, UV and normal data, partial visibility and complete disappearance. Correct source-derived part counts:
- Affine: 3,3,3,3,3. Against pre-export evaluated Blender geometry max position 2.682e-7 m, normal 1.125e-7 and UV 2.98e-8.
- Animated partial visibility: 3,1,1,3,3.
- Complete visibility (v2): 3,1,0,3,3. Both visibility assets match a separate actual-archive Blender reimport oracle with maximum position 2.920e-7 m, normal 1.238e-7 and UV 2.98e-8.

**Exporter discrepancy, preserved rather than hidden:** The pre-export scene's live deformation at reappearance differs from the actual original Blender 5.3 ABC. One frame14 comparison showed 0.1064 m position discrepancy; the complete worst corner is 0.1638598 m, normal difference 0.0454500 and UV difference 0. The independent raw Alembic SDK dump confirmed affine positions had five samples at .3666667/.4/.4333333/.4666667/.5 with local deformation values 0,.0625,.125,.1875,.25. Both visibility ABCs instead contain three position samples on .3666667/.4/.4333333 carrying 0,.1875,.25. At frame14 (.4666667) the source property floor selector correctly returns final index 2 value .25; fresh reimport of the original ABC in Blender itself produces the same result. This is a DCC export timing/data discrepancy, not an engine failure to represent the data actually written. Keep both oracles and do not claim perfect author-scene round-trip or infer the missing intended samples. The native adapter reads encoded sample times/data, not an invented correction.

All four exact source-derived cooked artifacts byte-identical across Windows/WSL:
| Asset | Cooked SHA256 |
| --- | --- |
| SDK 17-event visibility | 8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801 |
| Blender 5.3 affine | bca87c4655e2efff8e3b858a43d4db379fcad124595dd8aa2993a1988405148d |
| Blender 5.3 partial visibility | cd61475406ba05d9dcc1e05bd1f5be92b64d2b8019b279a4879c6b6deb722e7b |
| Blender 5.3 full-empty visibility | d89d6cf4b04f668b664a4c28fd7ab2540eeadec7bacb63f35ca4ecc767ebf6fd |

Source-free eager and streaming playback match; step holds and opt-in interpolation correctly preserve visibility discontinuities. Source-independent archive profile is verified, not unrestricted Blender exporter authoring fidelity.

## Reproduction and fresh source-free package

![Actual streamed visible-hidden-empty-reappear five authored captures](media/scene-interchange-batch5-proof.jpg)

All 36 selected native engine tests passed both Windows and WSL. Existing USD 26, generic cache bridge 4 and Blender portable 18 tests each passed on both platforms. Strict pinned SDK tests passed MSVC and GCC. Process boundary test runs 90 malformed v1 cases plus 4 malformed v2 wire cases on each of eager and file-backed readers, **188 expected refusals per OS**; valid source-free v1/v2 replay unchanged, no native crash/timeouts. CI includes actual checked-in 5.3 DCC archive numeric oracles, original SDK fixture and native eager/streamed replay, plus strict native/portable tests. Hosted CI pending publication.

Windows **73/73** fresh-package entry checks: 16 headless native assets, four extra streamed playback entries, five real/missing source refusals, sixteen cache raster entries on both APIs and 32 character render entries. WSL Linux **23/23** CPU including 16 assets, four streamed entries and three source refusal checks. Each new DCC/SDK cache is played with opt-in streamed Vulkan and D3D12 raster; the real Blender complete visibility archive's five actual captures are bit-identical across APIs and the fully hidden sample precisely matches the independently staged floor-only reference (3,1,0,3,3 parts). The 17-event SDK archive has 11 distinct visible/hidden images and passes the floor-only reference guard. Source-free package payloads are byte-identical across OS; immutable manifest and Windows static CRT dependency checks.
- Windows local ZIP SHA256 601c368a0cdaf7d54a92897a5c6536aa3b4cc799bf2c73960633cf020855c76c (12620263 bytes, 42 immutable files).
- WSL Linux CPU local ZIP SHA256 3169061db49140bdebf253c779cb6d56e44e7c7cb494afc3efa4b3cb2593fc41 (2284437 bytes, 23 immutable files).

~~~text
black_geometry_cache alembic-cook input.abc output.bgcache
black_geometry_cache stream-play output.bgcache [--frame-mib N]
black_geometry_cache stream-seek output.bgcache seconds... [--interpolate]
black_geometry_cache sample output.bgcache seconds --stream
black_geometry_cache_preview output.bgcache --vulkan --stream --verify new-folder --verify-all --verify-visibility
python tests/geometry_cache_process_boundary_tests.py --cache-exe path/to/black_geometry_cache
python tests/assets/interchange_alembic/blender53_visibility/validate.py --cache path/to/Alembic-enabled/black_geometry_cache --streaming
~~~
Use the visibility verification option only for clips with visible-empty-visible events. Streaming still requires the cooked archive to remain available. [Package, DCC receipt, memory and parity ledger](media/scene-interchange-batch5-results.json) | [Actual cross-API image comparison](media/scene-interchange-batch5-proof.json).

## Remaining production gates

BAP-F004 OpenUSD, F005 Blender and F006 Alembic remain open. Three planned batches remain: 6 isolation, malformed native source and performance hardening (including dependency alert review); 7 editor/reimport and Windows/Linux workflows; 8 independent corpus and final QA. Alembic Points/Curves/SubD/Camera and HDF5, broader source schemas/deformers and material semantics, streaming cooker/async I/O and larger archive profile, complete platform GPU validation and hostile source isolation remain open. GitHub has reported repository dependency alerts, including critical severity; investigate current alert applicability and remediation before final release, not evidence that every alert affects these specific importers.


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
