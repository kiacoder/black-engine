# Black Asset Pipeline: Scene interchange and geometry cache, Batch 1

2026-12-22 | Engine-only implementation following the completed [basic native interchange milestone](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) and the [qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md).

**Status:** working and locally qualified first scene/cache profiles. The new BAP-F004 OpenUSD, F005 Blender, F006 Alembic roadmap items remain in progress. Do not equate an optional SDK/authoring bridge with a native file parser, or validated bounded support with complete format-spec production readiness.

![Actual native Vulkan and Direct3D 12 captures from four cooked assets](../docs/media/scene-interchange-batch1-proof.jpg)

## 1. Route and current support matrix

| Format / route | Actual bounded implementation | Remaining production gates |
| --- | --- | --- |
| OpenUSD .usd, .usda, .usdc, .usdz | **Explicit optional official OpenUSD Python SDK bridge**, usd-core 26.11. Single local polygon layer; transforms, scopes, static and sampled geometry, authored units/up, concave planar triangulation, UV0 and display RGB, constant UsdPreviewSurface factors/material subsets. Genuine ASCII, crate, extension autodetection and single-member USDZ containers. Outputs native-readable timed GLBs, then .bgcache. | Native C++ integration, composition/arcs/dependencies, layer stacks, variants, instancing, full shading/textures, Stage/prim editing, skel/curves/SubD, topology animation, full USDZ packages, isolated hostile-file worker, real independent external scenes. |
| Blender .blend | **Explicit trusted-local Blender 5.2.2 LTS conversion bridge** (build d13f752e3b9c), GLB export then native .bchar static/animated cook. Static triangle meshes, packed image/basic Principled, existing armature rigs and sampled animation; native glTF curves after export. | Native .blend parsing or general scene import not claimed. Linked libraries, unpacked resources, unsupported graph/modifier/physics/constraints/NLA/drivers/shape-key semantics, multiple scenes and full animation curves are outside profile; Linux authoring executable unqualified; isolated worker needed. |
| Alembic .abc | **Native optional upstream C++ SDK** Alembic 1.8.9 + Imath 3.1.12, pinned offline source, binary Ogawa. Hierarchy transforms, authored exact sample union, convex planar polygon meshes (including changing topology), normals and UV scopes/indexing, units/up/winding options, point animation. Native cook to .bgcache. | HDF5, SubD, curves, cameras, points-only/volumes, instances, authored face sets/materials, arbitrary geometry parameters, velocity, concave/nonplanar geometry, hidden/animated visibility, huge-stream cache and interpolation, hostile-file isolation. |
| .bgcache | **Native core runtime**, explicit absolute seconds, sampled worlds and materials, variable topology/part counts, exact authored sample with previous-frame hold. All data self-contained, no SDK after cook. | Continuous interpolation, editing scene graphs, material dedup, streaming/out-of-core large caches, GPU direct decoding, skinning integration, motion vectors and advanced rendering. |

The route registry (`black_asset_inspect --route file.ext`) distinguishes native geometry/material/cooked, OpenUSD bridge, trusted-local Blender bridge, and optional Alembic SDK. It reports a route, not actual installed dependency availability or full support. Standard native static/rig calls never launch an authoring application implicitly.

## 2. OpenUSD SDK bridge

See [official SDK dependency, commands, security limits and profile](../tools/usd_import_bridge.md), [hash-pinned platform wheels](../tools/usd_bridge_requirements.txt) and [fixture generator](../tests/assets/interchange_usd/generate_usd_fixtures.py). The two verified wheels are Windows CPython 3.12 and WSL Linux CPython 3.14; the package metadata includes TOST 1.0, and no SDK wheel is redistributed. Python dependency is explicitly installed only for the bridge. Ordinary native builds have no OpenUSD dependency.

The bridge preflights single local layers and archive members, refuses composition/external asset references before opening the composed stage, evaluates actual SDK transforms and time samples, corrects reflected winding and inverse-transpose normals, converts authored Z-up centimeters to engine Y-up meters, supports const material factors and named face subsets. Per-material GLB nodes retain path labels. Negative/nonzero time codes retain absolute seconds. Snapshot manifest includes source digest and each frame's basename, size, SHA-256, absolute seconds/time code and parts. The separate cache cooker hashes/stages authorized generated GLB-only samples, uses native static importer, removes the staged inputs and replays the candidate before exclusive publication. SDK code runs before all bridge complexity gates; this is not isolated hostile-file handling.

**Verified:** six test cases each on Windows and WSL; four static and twelve animated native GLB snapshot outputs per platform, all 16 accepted, equivalent containers byte-identical per corresponding frame. Analytic concave 0.75 m2 area, winding, normals, axis/unit, material and UV tests; time codes -2/1/13 at 24 tcps plus explicit intermediate sample. Rejects external references/payloads, sublayers, variants, subdivision, malformed geometry, compression/traversal in USDZ, spoofed signature, unsafe input and overwrite. Animated USDZ produces 3 cache samples, 3 parts, 15 vertices, 5 triangles; times -0.0833333, 0.0416667, 0.5416667 seconds. Native sample position hashes 5633634970139718264, 2575163073134521301, 12457326026846838901. Actual Vulkan/D3D12 ordinary PBR captures at all 3 samples differed over time and matched backend-to-backend at measured checkpoints.

## 3. Blender trusted-local bridge

See [fixture generation and actual test measurements](../tests/assets/interchange_blend_bridge/README.md), [bridge](../tools/blender_asset_bridge.py) and [fixed worker](../tools/blender_bridge_worker.py). The tool requires explicit trusted-local acknowledgment, explicit local executable and cooker paths, pinned 5.2.2 LTS version/build hash, project-contained source, and exclusive new output. It does not open arbitrary untrusted .blend from external sources. No autoexec, no user addons or UI scripts, factory startup, bounded envelope and denied block type preflight, controlled subprocess without shell, timeout/log/source and output budgets, graph/material audit before export. The loader itself still executes native parser code; no OS sandbox or untrusted parser certification.

Native cooked output is immutable: source+intermediate stage copies removed before native inspection/playback; both output and original source digest verified. The animated route uses existing mesh armature, normalized weights and frame sampling. It does not preserve general Blender F-curves. Source docs show supported simple packed textures/shaders; unsatisfied semantics refused rather than silently exported.

**Bug discovered:** the initial GLB exporter left frame 1 at 1/24 s, producing ~0.0995 m error at native game time 0.5. After explicitly sliding exported animation to zero, independent Blender evaluated 84-vertex sleeve vs engine CPU world-space comparison at 0/0.5/1 s gave maximum errors 4.44e-16 / 1.69e-7 / 2.38e-7 m. Nine portable validation unit tests passed on Windows and WSL; Windows actual integrated static/rig, source hash, overwrite, wrong-mode, procedural/unpacked/script rejection and source-removal playback passed. Static 2 authored meshes, 3 cooked parts, 10 vertices, 4 triangles, 16 embedded image bytes. Rig 2 bones, 84 vertices, 144 triangles, at most 2 positive influences, 1 clip. Windows native GPU/CPU ordinary PBR playback and Linux headless cooked playback independently verified; Linux host Blender conversion unqualified.

## 4. Native Alembic import

[SDK provenance and pinned source archives](../engine/alembic_vendor/README.md), [native reader](../engine/alembic_import.h), [actual importer tests](../tests/alembic_import_tests.cpp), [Blender export + analytical geometry fixture](../tests/assets/interchange_alembic/README.md). CMake `BLACK_ENGINE_ENABLE_ALEMBIC=ON` opts into SDK; default OFF leaves ordinary builds unchanged. Offline native C++ builds only Ogawa static libraries, no HDF5/tools/Python bindings. Explicit matching SDK prefix is an optional faster developer route. Engine build/CRT compatibility is required.

The adapter exposes InspectAlembicArchive (absolute sample event union) and SampleAlembicArchive (per-property floor sampling, full path identity, normalized world-space geometry); CLI `alembic-inspect` and `alembic-cook`. Source units and winding are explicit because Alembic does not guarantee a unit/up convention. Default right-handed Y-up meters and clockwise input faces; `--meters-per-unit`, `--up y|z`, `--face-order cw|ccw` allow caller overrides. Negative/positive nonzero absolute seconds retain their authored coordinates. UV/normal scope and index checks, inherit transforms and mirrored winding are tested. Missing normals become flat per-face normals. Degenerate/concave/nonplanar polygons are explicitly refused; no fabricated material data claim.

**Verified:** native C++ binary Ogawa writer test for mismatched geometry/transform clocks (2, 2.25, 2.5 authored seconds), indexed scoped UV/normal, time/coordinate/winding/unit handling, transactional malformed/hidden/concave rejection, changing topology quad to triangle at exact 2.5 with old quad held at 2.49. Independent Blender native exporter generated a separate 24 FPS 3-frame source, with X bounds [1,2], [2,3], [3,4], world Z [-1,0], Y deformation heights 0,0.5,1. Windows MSVC and strict GCC WSL optional SDK builds passed, including independently authored fixture; Windows/Linux cooked .bgcache bytes **exactly equal**, SHA-256 `f8d07a94ef7a8ba8b5f7a6ccba78305770bc9d25de75d647a40f04f326c86b1c`. Actual cache 3 frames at 1/24, 2/24, 3/24 seconds, 1 part/4 vertices/2 triangles, native Vulkan and D3D12 captures changed over time and matched at measured checkpoints.

## 5. Geometry cache and runtime contract

`BLACKGEO` little-endian v1 magic, length and CRC32 (accidental corruption only, not a signature), source-route category, strictly ordered absolute timestamp table and bounded encoded per-frame world-space named MeshData parts. Reuses the character cooker's bounded mesh/material wire representation without changing .bchar or BSX version semantics. Up to 4096 samples, 256 MiB encoded cache, one-hour authored duration, bounded per-frame geometry/texture budgets, unique part names, no authored rig streams in this baked frame route. Reject invalid or trailing payloads, CRC failure, out-of-range time and nonfinite/duplicate frame time. Builder validates candidate before appending, saves atomically; loader validates all frame data before publishing source; sampling is exact authored frame or previous-sample hold, no interpolation. Per-frame decode does not require the original archive or external image/dependency; source cache is immutable in memory, not a streaming/mmap large-cache solution.

Use `black_geometry_cache inspect` or `play` for native CPU headless verification, `black_geometry_cache_preview` for Windows native ordinary PBR raster: computes all-sample camera bounds, stages new immutable Scene owners before retiring old handles, renders actual changed geometry and permits topology/part count changes. This is native GPU rasterization of CPU-decoded geometry frames, not GPU compute decode or GPU-resident cache streaming. Generated vertex/tangent/normal handling remains bounded and the cache source is unchanged.

**Cross-compiler fix:** GCC strict Release warned on reserve/push integer byte serialization and a test unchecked vector end; pre-sized exact output byte buffer and checked writes preserve the same wire bytes, bounds-checked negative fixture mutation. Final strict CPU tests pass on both Windows and WSL. The cache regression includes deterministic bytes, changing topology, distinct material/UV data, source file deletion, checksum/version/truncation/forged count with recomputed CRC, failed-load previous source preservation, and separate importer-route discovery.

## 6. Reproduction

Build a portable Release CPU configuration; use the actual generator path (Ninja single config at build root; Visual Studio multi-config under Release). The native Alembic SDK is optional and its vendored offline sources and licenses are included; do not install system SDKs for this route.

```sh
cmake -S . -B build-scenes -DCMAKE_BUILD_TYPE=Release -DBLACK_ENGINE_CPU_ONLY=ON -DBUILD_TESTING=ON -DBLACK_ENGINE_ENABLE_ALEMBIC=ON
cmake --build build-scenes --target black_geometry_cache_cli geometry_cache_tests alembic_import_tests black_asset_inspect black_character_cook
ctest --test-dir build-scenes -R '^(geometry_cache|alembic_import|character_cook|asset_import_interchange)$' --output-on-failure --no-tests=error
build-scenes/black_geometry_cache alembic-inspect tests/assets/interchange_alembic/blender_animated_quad.abc
build-scenes/black_geometry_cache alembic-cook tests/assets/interchange_alembic/blender_animated_quad.abc example.bgcache
build-scenes/black_geometry_cache play example.bgcache
```

OpenUSD explicit environment (see pinned setup docs), then:

```sh
python tools/usd_import_bridge.py tests/assets/interchange_usd/stage_animated.usdz --output usd-samples --all-samples
python tools/cook_geometry_cache.py usd-samples/manifest.json --cache-exe build-scenes/black_geometry_cache --output usd.bgcache
```

Blender uses its explicit trusted-local CLI [documented here](../tests/assets/interchange_blend_bridge/README.md). Native Windows graphics target `black_geometry_cache_preview` consumes .bgcache independently of optional authoring SDK; `--vulkan` or `--d3d12`, Space pause, Escape close, `--verify new-directory --expect-motion` for capture proof. Native Blender output is a .bchar played with `black_skin_preview --pbr --gpu-skin --asset source.bchar`.

## 7. Source-free package evidence

Local Windows static CRT release package contains native runtime executables, four cooked assets only (USD animated, Alembic animated, Blender static and animated), license/provenance and digest manifest; no OpenUSD wheel, Blender executable, native authoring SDK or raw source scene included. PE audit finds no dynamic VC runtime/UCRT import; Windows system components and graphics driver/loader stay prerequisites. Linux package contains portable CPU-only player and cache reader with the optional Alembic SDK disabled at runtime. Both use a deterministic ZIP with safe names, digest checks and exclusive publication; test fresh extraction from unrelated reduced-environment CWD.

- **Windows 18/18** package entries: 4 headless plays, 2 deliberate raw-path refusals, 4 native cache renders and 8 Blender native GPU and CPU runs over both backend APIs.
- **Linux 5/5**: all 4 cooked assets source-free CPU playback plus deliberate raw-cache refusal.
- Windows x64 ZIP SHA256 `5593fdde85f90ba59d6852570fe76683c8f060634861a67c327ee15564a90a9a`; Linux CPU x64 ZIP SHA256 `9ea80b046dcd5d0db6744c764be9eafc2d257f4a538a04ef0a19bc0dd507c957`. Local test artifacts, not public release uploads.
- [Machine-readable entry results](../docs/media/scene-interchange-batch1-results.json), [native comparison metrics](../docs/media/scene-interchange-batch1-proof.json). Measured cross-backend pose-1 screenshots were bit-identical for USD, Alembic and static Blender; animated Blender mean absolute RGB error 0.00030436/255, peak 33. These are diagnostic geometry/lighting captures, not art-quality certification.
- New hosted scene-interchange workflow covers Windows MSVC and Linux GCC/Clang, optional pinned offline SDK, USD hash-pinned SDK, native cache/bridge regression, actual USDZ/native ABC cook and headless playback and portable Blender validation. Actual local Blender host conversion is not part of CI; no physical Linux graphics or independent clean retail Windows GUI claim. Hosted CI pending at publication.

## 8. Next batch gates

1. Broader OpenUSD local composition/resolution with blocked external network and bounded layer graph, USDZ dependencies, textures/material fidelity, variants/instances and changing topology, editable stage/prim hierarchy; research native C++ SDK integration separately.
2. Broader Blender trusted-local source semantics (shape keys, rigid animation, modifiers and existing evaluated meshes, mixed material/texture channels), independently qualify supported Linux host runtime, preserve source editability/provenance rather than claim exported GLB reopens as full .blend.
3. Native Alembic expand polygon and source schema/material handling, independent larger archives, bounded out-of-core streaming, interpolation contract (floor versus exact continuous), motion vectors/visibility and cache/editor UI. HDF5 separate optional dependency and compatibility lane.
4. Production isolation/resource cancel, clean runtime install outside dev machine, physical Linux graphical renderer and GPU testing, additional independent corpus and failure recovery under load. Keep BAP-F004/F005/F006 unchecked until the owner-approved declared production profile has passed required gates; no universal conformance claim.

Batch 1 proves concrete real assets from all six requested extensions (four USD variants plus .blend and .abc) and their cooked runtime route, not all features of those formats.

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

[Scene Interchange Batch 2](Scene-Interchange-Batch-2.md) | [Production acceptance matrix](Scene-Interchange-Production-Gates.md)

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).

## Scene interchange Batch 6 (2026-12-22)

Batch 6 adds bounded worker launch/cancellation, strict Linux isolation for self-contained USD and native Alembic, explicitly refused unsupported strict routes, upgraded Pillow 13.0.0, libjpeg-turbo 3.2.2 and Alembic 1.8.13, malformed-file and exact cooked replay verification. Blender 5.2.2/5.3.0 remains verified in trusted authoring mode; actual strict Blender background startup is not qualified. The Windows worker is not an OS filesystem/network sandbox. All three production rows stay open for security/platform, semantic coverage, reimport and final release gates. [Batch 6 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md).

## Scene interchange Batch 7 (2026-12-23)

Batch 7 adds the editor-facing scene asset registry with stable UUID, content-addressed cooked revisions, source/dependency/tool provenance, stale detection, bounded transactional reimport and rollback, cooperative cancellation and revision-bound character overlay namespaces. Twelve unit checks and seven real workflow scenarios per Windows/WSL passed, including strict-positive WSL USDZ/Alembic and intentional Windows strict refusals. Native Vulkan editor handoff restored all three original images bit-for-bit after source removal. All three format production rows remain open for full final qualification, broader semantics, host security, complete GUI and physical Linux graphics. [Batch 7 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md).

## Scene interchange Batch 8 (2026-12-23)

Batch 8 final planned qualification verifies an independently authored Blender DCC workload (36 parts, 33,152 triangles) through all six source extensions, three repeat cooks per OS, exact cross-platform asset hashes, exact 36 per-authored-path USD mesh/material payloads, strict WSL closed USDZ/native ABC, and 19-asset fresh packages (86/86 Windows, 28/28 WSL Linux CPU). Six public USD cases include four intentional unsupported refusals; two genuine upstream Alembic HDF5 archives refuse. Bounded trusted workflows are qualified, but all three production rows remain open because broader semantics, full host isolation, GUI, p99/physical Linux GPU and exact-revision hosted gates remain. Do not equate finishing planned batches with full production ready. [Batch 8 qualification](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md).

## Scene interchange Batch 9 (2026-12-23)

Batch 9 adds explicit USD Skel classicLinear animation baking through pinned 26.11 SDK into native source-free geometry caches. Genuine RiggedSimple (50 authored poses) and RiggedFigure (2 authored, 31 resampled poses) pass independent position/normal oracles on Windows and WSL including strict Linux with exact cooked hashes; two-root local composition, source-free registry rollback and actual native Vulkan/D3D12 render verified. Default unsupported rig refusal remains. This is a baked animation lane, not native editable USD joints or arbitrary UsdSkel. Full production rows stay open. [Batch 9 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md).

## Scene interchange Batch 10 (2026-12-23)

Batch 10 implements a separate explicit OpenUSD native editable classicLinear rig route through the pinned SDK into GLB joint hierarchy/TRS/4-8 influence skinning and native .bchar. Genuine public rigs, Z-up centimeters, eight influences and independent palettes pass native deformation oracles on Windows and WSL bounded/strict; actual Vulkan/D3D12 GPU skinning and Win32 bone/weight editing, save/reopen, registry reimport/rollback pass. Native blended-affine normal policy intentionally differs from SDK-weighted normals and is documented; physical Linux GPU, broad source semantics, strict Windows and full editor/release qualification remain open. Blender/Alembic scope is unchanged; BAP-F004/F005/F006 remain unchecked. [Batch 10 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md).

## Scene interchange Batch 11 (2026-12-23)

Batch 11 closes the bounded editable USD source-normal convention gap with weighted individual joint inverse transposes in C++ CPU, Vulkan/D3D12 compute and resident PBR, serialized in backward-compatible .bchar v3; ordinary assets still write v2. Native dense/sparse UsdSkel blend shapes and animated weights are retained, independently checked against the actual USD SDK across six cases and 214 time evaluations per Windows/WSL route. 36/36 selected CPU regressions each OS; 12 native render runs and both Win32 inspector paths pass. Full source semantics, strict Windows, physical Linux graphics and release gates remain open; Blender/Alembic scope unchanged. BAP-F004/F005/F006 remain unchecked. [Batch 11 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md).

## Scene interchange Batch 12 (2026-12-23)

Batch 12 qualifies mapped USD mesh-local palettes, reordered sparse animation joints with rest fallback, corrective inbetween native morph tracks, and actual USD binary16 scale interpolation in .bchar v4 (v1-v3 readers remain compatible). Real 20-joint/19-mesh-joint/4-animated-joint and six-morph test; 239 time evaluations per Windows/WSL route, 36/36 selected CPU regressions each OS and 12 real native render runs plus both Win32 inspector proofs. Source logical shape editing, broader USD/Blender/Alembic semantics and platform/security/release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 12 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md).

## Scene interchange Batch 13 (2026-12-23)

Batch 13 qualifies native OpenUSD morph-only assets without a synthetic source skeleton, and mixed skeletal, morph and rigid animation in one cooked scene. Canonical independently sampled translation, orientation and scale tracks retain parent-child hierarchy; dense, sparse and corrective in-between morphs use the native runtime. Three independent routes evaluated 435 source/runtime sample times, Windows and WSL CPU suites passed 36/36 each, and 18 physical Windows GPU/CPU render runs plus four actual inspector edit/reset/undo proofs passed. All F004-F006 production gates remain open; no full specification or physical Linux GPU claim. [Batch 13 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md).

## Scene interchange Batch 14 (2026-12-23)

Batch 14 preserves original named USD logical morph drivers and nonzero primary/in-between knots in GLB metadata and backward-readable .bchar v5. Native Win32 inspector edits one logical scalar, resolves the correct signed adjacent knot coefficients, leaves other drivers unchanged, and verifies exact edit/clear/Undo pixel restoration on Vulkan and Direct3D 12. Three Windows/WSL routes passed 63 independent edit comparisons (maximum error 4.68428e-7), 435 original animation samples and registry checks; four native GPU editor runs passed. Older v2/v4 assets reopened; ordinary glTF/FBX direct morph edits unchanged. This supersedes the logical-overlay gap in Batch 13; cross-node/partition synchronization, source curve reauthoring, mapped baked/native parity, broader format semantics, strict Windows, physical Linux hardware GPU and clean release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 14 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md).

## Scene interchange Batch 15 (2026-12-23)

Batch 15 extends the explicit baked USD route to reordered sparse joint mappings, dense/sparse morph targets, signed corrective inbetweens, morph-only and mixed animated scenes. Shared SDK shape validation and original authored knot-event timing preserve parity. Windows trusted and WSL strict each pass 91 baked samples across five independent fixtures, 5 explicit-time snapshots, 5 source-free caches and all five byte-identical cross-platform cache hashes; maximum native/baked position difference 2.93031e-06 m. Four physical Windows GPU cache-render runs yield 12 distinct temporal checkpoints. This closes bounded mapped baked/native parity, not full production qualification. Cross-partition synchronized editor changes, broader source semantics, strict Windows, physical Linux graphics and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 15 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md).

## Scene interchange Batch 16 (2026-12-23)

Batch 16 retains one native GLB node/mesh and logical weights channel per actual USD morph source mesh across multiple material primitives, not one override per subset. Source path groups preserve separate materials, skin/rigid binding and independent same-name drivers. Windows and strict WSL each pass 55 native pose checks, 14 signed edits, 31 baked/native checks and 212 shared source seam vertices with zero printed positional gaps; both cases have byte-identical GLB/character/cache packages across platforms. Four actual Vulkan/D3D12 resident GPU edit/reset/Undo proofs pass with visible changes in all three material colors. This closes bounded partition synchronization, not full production readiness. General transform/shader/composition, source authoring, host security, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 16 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md).

## Scene interchange Batch 17 (2026-12-23)

Batch 17 preserves bounded USD rigid/morph animated xform stacks through native exact operation chains: animated paired pivots, vector/axis TRS, orient inverses, all six Euler orders and multi-turn rotation subdivision, static affine shear and reset hierarchy inheritance. Windows and strict WSL each pass 1664 independent source/native matrix comparisons, 104 native pose checks, 14 logical edits and 32 baked/native samples, with max matrix scalar error 9.2194e-07; both GLB/character/cache outputs byte-identical. Eight physical Windows Vulkan/D3D12 readback and resident editor runs pass, max CPU/GPU component difference 1.19209e-07; six prior fixtures per OS preserve exact artifact hashes. Animated skinned ancestry and nonrepresentable animated matrix/inverse scale remain outside the bounded native lane, and full production gates stay open. BAP-F004/F005/F006 remain unchecked. [Batch 17 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md).

## Scene interchange Batch 18 (2026-12-23)

Batch 18 qualifies animated USD skeleton-root ancestry and nonidentity geometry bind in the bounded classicLinear native lane: skeleton world moves once, reset and shared carrier preserve independent palettes, mapped sparse/eight-weight rig animation, constant-influence mesh, linked material morphs and rigid siblings. Windows and strict WSL each pass 7540 source/native joint/world matrix comparisons, 298 native pose samples, 21 logical edits, 142 baked/native checks and 194880 exact cache-to-baked-GLB triangle corners. All three native GLB/character outputs match across OSes; two baked cache hashes differ but exhaustive decoded max position difference is 2.63418e-09 m with exact topology/materials. Twelve real Vulkan/D3D12 GPU runs pass with maximum CPU/GPU component difference 2.38419e-07. This closes bounded moving skeletal ancestry, not full production readiness. Inherited binding, face-varying normals, DQS, source semantics, strict Windows, physical Linux GPU and release gates remain open. BAP-F004/F005/F006 remain unchecked. [Batch 18 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md).

## Scene interchange Batch 19 (2026-12-23)

Batch 19 qualifies inherited USD classicLinear skeleton/animation relationships and authored face-varying normals, including indexed normal primvars, shared-point hard edges, sparse mapped palettes, nonidentity skin bind, signed logical morph changes, and reversed winding. Across Windows and strict WSL, 112 native pose samples, 24 edits, 114,240 native triangle corners, 64 baked samples and 53,760 exact decoded cache/GLB corners pass; 48 transactional rejection cases. Eight actual native Vulkan/D3D12 runs pass (max CPU/GPU component error 2.38419e-07). Direct and inherited binding GLBs match; native cross-platform bytes match. This closes the bounded relationship and hard-normal gate, not universal format support; broader skin/animation inheritance, DQS, independent corpus, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 19 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md).
