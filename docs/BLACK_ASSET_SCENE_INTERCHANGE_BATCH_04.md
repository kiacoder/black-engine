# Black Asset Pipeline: Scene interchange Batch 4 - Blender scene fidelity

2026-12-22 | Engine-only continuation of [Batch 3](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). All three Batch 3 hosted workflows passed. Scope: BAP-F005 Blender source authoring and cross-platform conversion. [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## 1. Source authoring route and installed hosts

The Blender import route is an explicit trusted-local bridge to a native GLB importer and .bchar cooker/player, not a native SDNA reader or a Blender-compatible editor. Blender remains an optional, separately installed authoring host; the final game does not require Blender or Python.

This batch qualified the **actual Blender 5.2.2 LTS Linux x86-64 executable** under WSL Ubuntu in addition to the already pinned Windows host. Both report build hash d13f752e3b9c. The Linux archive was downloaded once from the official [Blender release index](https://download.blender.org/release/Blender5.2/) and checked before extraction.

| Provenance item | SHA-256 / metadata |
| --- | --- |
| Official [5.2.2 checksum manifest](https://download.blender.org/release/Blender5.2/blender-5.2.2.sha256) Linux x64 tar.xz | 84098912789dc450e95697c4184fb8a90acbe5111c2ba4aede3fecb57806a168; 383295504 bytes |
| Extracted Linux ELF | bafec183e960819c76fe213c000cdb2284c53a87ef6791812f8728b51f07145b |
| Windows x64 ZIP official checksum (metadata only; existing Windows installation used) | 3849d17a682cba006075aaa3f3597ecb5c9c30ec31035b2e092c53e40679b535 |
| Ubuntu resolute amd64 libsm6, 2:1.2.6-1build1 | 8f0d18029ed6918c8a422c8108d5efe6bc3a0e264dc65844b47132aad426536c |
| Ubuntu resolute amd64 libice6, 2:1.1.1-1build1 | d755a3f99a4895165703aad60ff15cf931e04da41b35facb15393d7d4b2c0242 |

Only the two missing host libraries were extracted privately from the official Ubuntu HTTPS archive after checking apt package metadata and lengths. No system package installation, root changes, or replacement of user Blender installs. The original host executable is unchanged. Blender is GPL-licensed ([Blender licensing](https://www.blender.org/about/license/)); this is an installed tool workflow, not redistribution of Blender inside Black Engine runtime packages.

Frozen Batch 3 source bridge ran using the real Linux host and passed its static, sleeve, four-map PBR, multi-skinned and mixed rigid/skin cases plus nine precise refusals. Independent evaluated Blender world coordinates and native CPU skin at frames 1/13/25 were within 3e-7 m; native playback passed after removing all temporary .blend and GLBs. This closes the missing *exact Linux host for that profile* evidence; it does not qualify arbitrary Blender versions or physical Linux graphics.

## 2. Research basis and scope

- Official [Blender 5.2 glTF manual](https://docs.blender.org/manual/en/5.2/addons/scene_gltf2.html) distinguishes compatible mesh/morph/skin properties and animation export modes. An evaluated mesh is not the same as a live procedural modifier stack, and a sampled scene clip is not a library of editable source actions. Keep explicit source/target semantics and verify exported geometry independently.
- [Zstandard seekable format](https://github.com/facebook/zstd/blob/dev/contrib/seekable_format/zstd_seekable_compression_format.md) defines independent compressed frames followed by a skippable table and footer. A magic signature alone is not safe acceptance. The decoded .blend envelope must pass the same preflight as an uncompressed source.
- [Python 3.14 compression.zstd](https://docs.python.org/3.14/library/compression.zstd.html) and [python-zstandard](https://github.com/indygreg/python-zstandard) (BSD-3-Clause) supply bounded decoding; the authoring-time dependency is not shipped with the native runtime.

## 3. Independent native multi-armature proof

The existing native glTF adapter already supported independent joint palettes. We added regression fixtures to prove the feature rather than rewriting the implementation: two- and three-joint palettes with disjoint skeleton roots, a joint index valid only in the second skin, 50:50 weights, independent tracks, material and UV retention, inverse-bind and per-part source identities. Invalid cross-palette index, wrong skeleton root and omitted scene root must refuse without replacing the accepted source/cooked file. See [fixture generator](../tests/assets/interchange_skin/create_skin_fixture.py), [native skin tests](../tests/gltf_skin_import_tests.cpp) and [cooker tests](../tests/character_cook_tests.cpp).

A second original fixture [generated using Blender](../tests/assets/interchange_blend_bridge/generate_multirig.py) contains two separate two-joint sleeve rigs, offset independent opposite motion. Native GLB and 60 Hz source-free cooked playback on Windows and WSL retain 2 skins, 2 parts, 168 vertices, 288 triangles, one exact glTF timeline clip with 31/31 distinct sampled poses. Blender world-space vs CPU skin maximum position errors across all vertices at frames 1/13/25 were 4.44e-16, 2.68e-7 and 3.60e-7 m. Both OS native cooked SHA256 974508fa7b8a6ab8e8d4a9fcc213eb73facfdde1140e9f88879a00f85cf2baea. This is native direct GLB qualification; the full Blender bridge uses a separate 120 Hz cook profile.

Native Windows Vulkan/D3D12 ordinary PBR preflight with CPU and GPU skinning passed all four cases for the same 60 Hz native asset. Both GPU paths reported 2 GPU scene meshes, 168 vertices, 240 palette bytes and verified GPU status. Physical Linux GPU remains untested.

## 4. Bridge qualification evidence



### 4.1 Bounded compressed Blender source

The CLI requires `--allow-compressed` in addition to `--trusted-local-project`; raw files still use the same path without the flag. Real Blender 5.2.2 seekable Zstd save (three frames) is accepted only after source snapshot, terminal seek-table magic/size/frame coverage checks, per-frame encoded and decoded cap 16 MiB, frame count <=8192 and aggregate decoded cap 128 MiB. Verify dictionary/window/content size and exact single-frame decoding, reject concatenation/trailing data/short or oversized declarations; scan the decoded v1 envelope before Blender opens it. The original source SHA and decoded payload SHA are distinct receipt fields. Python 3.12 requires exact hash-pinned zstandard 0.25.0 [requirements](../tools/blender_zstd_requirements.txt); Linux Python 3.14 stdlib decoder requires no added Python wheel. Windows's exact PyPI wheel was separately downloaded using pip require-hashes and its digest verified. Neither codec nor Blender ships in the native runtime.

The same real Windows-authored compressed source passed both Windows zstandard and Linux stdlib decoder with identical decoded bytes, GLB and .bchar output. Native asset contains four packed PBR map roles, 3 parts/10 split vertices/4 triangles and 64 embedded material bytes. The uncompressed PBR source cooks to the identical .bchar. Source SHA256 974f9a3dbd20f0aa166aa048a9c07ffb5f7ed5d7d6b159b72e04f0f3ce2be206; decoded SHA256 4bd9911aa5c0e7623d6e1756d3041a48289366f275f30aa88c67fe68cdc0b11d. Tests include missing opt-in, invalid seek footer/table, truncated and trailing data, oversized extents, declared content size mismatch and the original forbidden datablock/source policies. A Windows raw regression (renaming a snapshot with an open read handle) was caught and fixed by closing the handle before rename. This is not a general zstd archival decoder or hostile-native-parser sandbox.

### 4.2 Static evaluated modifiers

Trusted static mesh chains with 1..4 supported fixed operations are evaluated in the private Blender worker: Mirror (local selected axis, no external/bisect object), fixed-count Array (1..16, bounded finite offsets, no cap/curve/object dependencies or nonfixed fit), Triangulate. Refuse disabled/render-different modifiers, animated modifier owners and unsupported types. Bound conservative pre-evaluation growth and actual cumulative source/evaluated vertices and loops. Preserve data-linked material assignment; do not mutate original source or claim an editable procedural stack in the engine.

An asymmetric authored mesh of 5 vertices with a nontrivial transform evaluates to 30 vertices, 18 triangles and two material subsets; native .bchar splits vertices along primitive boundaries (54 vertices). PanelHigh has 6 triangles, PanelLow has 12. All 18 triangles independently measured from Blender's evaluated dependency graph and compared one-to-one with native cooked world-space geometry had maximum error 2.66464239e-7 metres (0.267 micrometres), preserving the 6/12 part division. Wrong dynamic-fit and excess-budget modifiers refuse. Asset retains its original editable modifier stack in the source .blend.

### 4.3 Real multi-armature bridge

Supported animated source profile extends separate linear armatures up to eight, with total 256 bones and prior limits on scene count, objects, normalized weights, frame range, transform channels and supported material graphs. Match each skinned object to its source armature and joint names/indices in the exported GLB; compare native part and skin counts, not merely exporter success. Preserve separate skin roots even when joint names repeat. Scene frame sampling produces one merged clip with native exact glTF curves. Multiple clips/NLA, shape keys and mixed morph/skin in this .blend route, constraints, external resources and untrusted imports remain open. No fallback to a guessed result.

The actual two-rig Blender source above directly passed the final full public bridge on both operating systems. A separate native C++ cooked reader independently sampled the 120 Hz bridge output at frames 1/13/25, again yielding maximum 3.60e-7 m world-position error against the authored Blender oracle. Both 120 Hz cooked outputs have 2 skins/2 parts/168 vertices/288 triangles, source ownership preserved and 31 distinct CPU playback poses. Native 60 Hz direct route and 120 Hz bridge both demonstrate actual scene fidelity, not identical file layout across cook rates.

| Actual final source lane | Original source SHA256 | GLB SHA256 (both OS) | Cooked SHA256 (both OS) |
| --- | --- | --- | --- |
| Evaluated static | 4376e8d12071d01887df7f9ab5b69f01a140abf0f202860faf7cdd82c738376f | 146090020afeb973940c410e6916e9544e9741abd0035197416f80d65015b2fe | 66c0e5cfef43dc1749ff9abbd19f955b26595823a8f7f61e5cd8885fcaae917d |
| Compressed PBR | 974f9a3dbd20f0aa166aa048a9c07ffb5f7ed5d7d6b159b72e04f0f3ce2be206 | 241f7a489e402f7b23b613f3c8631545724183b69196422a79217df559c653eb | 401c5ca085d4788aa041edfd3aa1567bfcd5c9db8059c82b3725521a41e726c7 |
| Independent rigs | c1f7abda91e374f2c64917b30388f1aec2b476c17e92bd2243fc1acf956a8023 | 3cd2b1a7c72cc8bb7ac64478eeb730a5a54d80c6b254ff755852959a6b973055 | 669261fa401f8606500a0ea6da7190c62c8db076746d982a3984aa735b3035e2 |

## 5. Reproduction

Use an exact separately obtained host and native cooker/player/inspector; this is a trusted authoring operation. Windows uses Python 3.12; WSL evidence uses Python 3.14.

~~~text
python -m pip install --require-hashes --only-binary=:all: -r tools/blender_zstd_requirements.txt
python tests/blender_asset_bridge_tests.py
python tests/blender_bridge_integration.py --blender /path/to/blender --cook /path/to/black_character_cook --player /path/to/black_character_player --inspect /path/to/black_asset_inspect
python tools/blender_asset_bridge.py --source project/asset.blend --project-root project --output output/asset.bchar --blender /path/to/blender --cook /path/to/black_character_cook --player /path/to/black_character_player --mode static --trusted-local-project --allow-compressed
~~~

Install the optional wheel on Python 3.12 only; Python 3.14 uses its stdlib decoder. Animated sources select `--mode animated`. Output parent must already exist, output must not. See [fixture generator, profile and trust boundary](../tests/assets/interchange_blend_bridge/README.md).

- 36/36 selected native engine regressions passed on each Windows/WSL, including new multi-armature tests. USD bridge legacy/composition/material/dependency (26 expected test outcomes total) and 90/90 native cache malformed cases passed on each platform.
- 16/16 portable Blender bridge tests on Windows and WSL. Hosted CI adds pinned compressed-decoder wheel on Python 3.12, plus native skin regressions on MSVC/GCC/Clang. Host Blender tests are real local qualification, not an automatic download inside importer CI.
- The final actual pinned Windows and Linux Blender integration suites each passed all 28 reported checks: eight accepted assets, 11 precise negative cases, 12 deformation frame comparisons, independent evaluated mesh/material oracle, compressed/raw equality and source-free runtime playback after ALL generated .blend and GLB files are removed. Same-source cross-OS receipts match source, decoded, GLB and native asset SHA, native part counts and sizes. Evaluated material bucket errors in the fresh fixture runs were 2.45756e-7 and 2.66560e-7 m. No production host isolation claim.

## 6. Fresh source-free offline package proof

![Four actual native capture paths for each new Blender lane](media/scene-interchange-batch4-proof.jpg)

Fresh packages preserve all nine Batch 3 assets and add three named assets (compressed demonstrates equivalence to the prior uncompressed PBR bytes). Windows 57/57 checks: 12 native headless plays, five refusal tests including real external source files, eight cache render entries (four caches on two APIs) and 32 character render entries (eight .bchar assets, two modes and two APIs). WSL Linux 15/15 CPU checks: 12 source-free plays and three raw format refusal cases including genuine existing .blend/.abc files. Fresh extraction, unrelated cwd, restricted environment, immutable manifest, Windows static CRT audit. No authoring SDK, Blender executable, source .blend or GLB shipped in the package.

- Windows local ZIP SHA256 1cba6613b2c3ce87cf508b6203373702f39189dceea5dd464f39ded9da739de3, 12602756 bytes, 34 immutable files.
- Linux CPU local ZIP SHA256 6567e51f3c5a1a520a74304e2ec5ff42d12f3ae58770547240a887b58f45776d, 2273710 bytes, 19 immutable files. Both payload inventories byte-identical across OS. ZIPs remain local artifacts, not public release uploads.
- Midpoint native rendering at 960x640: compressed PBR and animated independent rigs are pixel-identical across four Windows paths (Vulkan CPU/GPU and D3D12 CPU/GPU). Evaluated static GPU cross-API differences 198/614400 pixels, mean 0.0022054/255, peak 15. GPU animation start/end differs in 7,670 pixels on Vulkan. Both GPU paths prove 2 scene meshes, 168 vertices, 240 palette bytes and valid GPU status. These are diagnostic geometry/lighting captures, not art-quality certification.
- [Exact package and cross-platform bridge receipt ledger](media/scene-interchange-batch4-results.json), [actual screenshot comparison metrics](media/scene-interchange-batch4-proof.json).

## 7. Remaining production gates

BAP-F004 OpenUSD, F005 Blender and F006 Alembic remain open. The next planned batch is Alembic additional schema/time/geometry-cache streaming. Blender version/compression variants, external resources and broad dependency graphs, shape keys and NLA/multiple clip semantics, arbitrary modifiers, cameras/lights, correct editable scene interchange, cancellation/security isolation, independent public source corpus and physical Linux graphics remain separate gaps. Batch 6 isolation/performance, Batch 7 editor/reimport and Batch 8 final corpus/QA remain planned. Production readiness is measured from all necessary gates, never from the calendar or batch number.

## Blender 5.3 compatibility target (2026-12-22)

Blender 5.3.0 released 2026-11-10 ([official Blender 5.3 release](https://www.blender.org/releases/5-3/)). Track it as an explicit second compatibility target alongside 5.2 LTS (including newer maintenance builds). The tested pin remains 5.2.2 d13f752e3b9c; do not broaden the file-header/host allowlist without testing actual 5.3-created raw and compressed files, re-exported geometry/PBR/multi-rig fidelity, malformed refusals and source-free outcomes on Windows and Linux. New 5.3 scene types (including Gaussian splats) need a separate explicit semantic lane, not silent mesh substitution.

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).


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
