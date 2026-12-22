# Black Asset Pipeline: Scene interchange and geometry cache, Batch 2

2026-12-22 | Engine-only continuation of [Batch 1](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md). **Real feature and qualification progress; not whole-format production sign-off.** BAP-F004, F005 and F006 remain unchecked. The explicit [production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md) describes the evidence required before the all-format readiness notification.

![Actual native Vulkan and Direct3D 12 comparison of Batch 2 assets and interpolated cache](../docs/media/scene-interchange-batch2-proof.jpg)

## 1. User-visible results

| Route | Batch 2 implemented and tested | Not yet qualified |
| --- | --- | --- |
| OpenUSD (.usd/.usda/.usdc/.usdz) | Confined local sublayer/reference composition, selected variants/stronger opinions, genuine multi-member USDZ layer package, dependency receipts, opaque/mask/presence blend metadata. | Full USDZ texture assets, shader graphs, broader composition/payload/instances, skeletal and additional geometry schemas, native C++ adapter, hostile-file isolation and representative independent commercial scenes. |
| Blender (.blend) | Explicit pinned Blender 5.2.2 host bridge: four packed PBR map roles, multi-object/rigid+skin animation, exact object/triangle/material accounting, native mixed geometry fix, process-tree/resource protections. | General .blend revisions/scene graph, arbitrary shader/modifier/deformer/linked resource features, Linux authoring executable, general hostile parser sandbox. |
| Alembic (.abc) | Optional native C++ SDK: simple concave planar mesh faces, animated named face-set partitions, one-open one-scan sequential cooker with aggregate budgets. | HDF5, SubD, curves/points/camera/volumes, authored material/visibility/velocity schemas, hostile parser isolation and large out-of-core playback. |
| .bgcache | Opt-in stable-index correspondence interpolation, exact endpoint preservation, full previous-frame fallback on incompatibility, CPU sample plus both native GPU raster proofs, 90 malformed process cases. | Persistent authored point identity, regular interactive interpolation path, GPU decode, streaming/large frame budgets, motion vectors and physical Linux graphics. Default hold remains unchanged. |

## 2. OpenUSD composition

The bridge creates a bounded private local dependency snapshot, validates normalized relative layer paths, rejects remote/escaping paths and checks every authored variant branch, dependency hashes and declared references/targets. Layer/path/ZIP restrictions are validated before composed evaluation. Official SDK resolves selected variants and stronger layer opinions rather than emulated Python composition.

Budgets: 32 layers / 64 MiB total / 128 dependency arcs / depth 8 / 32,768 cumulative authored and estimated expanded specs; existing geometry and output limits remain. A multi-member USDZ must use reachable, regular, unencrypted, stored and aligned layers only. Member names, length, CRC, duplicate and case collisions and malformed alignment are checked. No arbitrary images or nested package members yet. Native SDK loading precedes some complexity validation; no OS sandbox claim.

The original SDK-authored fixture has a weaker sublayer, selected variant, referenced nested child triangle and stronger translate opinion. Expected native bounds exactly (10,0,0) to (12,0,2); 1 part/3 vertices/1 triangle. Four equivalent .usd, .usda, .usdc and .usdz files produced byte-identical GLB snapshots and matching source/dependency receipts. Seven new qualification tests plus six retained = **13/13 Windows and WSL Linux**, **23 native GLB imports per OS**, with invalid path/cycle/depth/missing target/variant and malformed ZIP tests. PreviewSurface float32 default checking and opaque/MASK/presence BLEND metadata are explicit; alpha compositing behavior is not certified by native inspector acceptance. Real composed USDZ was cooked to native .bgcache and rendered on both APIs.

Sources: [SDK bridge documentation](../tools/usd_import_bridge.md), [composition code](../tools/usd_composition.py), [qualification tests](../tests/usd_composition_tests.py), [fixture generator](../tests/assets/interchange_usd/generate_usd_composition.py).

## 3. Blender PBR, multi-object rig and mixed rigid animation

Four-map fixture (base color, metallic/roughness with canonical G/B channels, tangent normal and emission) verifies exact decoded 2x2 RGBA source values, verified color-space encoding, normal strength 0.65, 64 map bytes; two authored materials and three native parts. Unsupported channel mapping, arbitrary graph, unsupported action channels, compressed or linked-library source and unsafe resources are refused. Per-object triangle/assignment counts are compared at authored Blender evaluation, GLB output and native cooked boundary.

**Critical regression found and corrected:** a real mixed scene had two deforming sleeves plus an animated rigid tag. The old native glTF/cook route returned success with only 168 of 172 vertices, dropping the tag. Added fail-closed count check and native glTF scene selection/deformation fixes so rigid objects retain own/ancestor transforms, normals, materials, UVs and mirror-winding behavior on the CPU path. Old cooker refuses the same input without publishing; corrected route produces all 3 parts/172 vertices/290 triangles and one exact scene-timeline clip. Source malformed rigid geometry rejects the whole load/cook transactionally.

Independently exported Blender evaluated mesh geometry vs native poses at 0/0.5/1 s: max error 4.44e-16 / 1.69e-7 / 3.00e-7 m. The multi-skinned-only fixture (168 vertices/288 triangles, 2 parts, one clip) and mixed fixture both play 31 distinct frames after source removal. Native mixed test Windows and WSL 4/4 targeted suites, and direct same-GLB cooked bytes identical SHA256 a0d8a1a18800d56c4e3d28e116424e3e9cb5245627e2730d9a9adb26cad7d629. Bridge-generated final mixed .bchar uses explicit single scene timeline export and verified 172 vertices/3 parts in native player on both OSes. **12/12 portable bridge unit tests per platform**, actual full Windows Blender integration 20 reported checks including nine measured pose comparisons, source hashes and source-file removal. Both Windows Vulkan and D3D12 ordinary PBR CPU-skin/GPU-skin positive mixed fixtures passed. Animated mirrored GPU culling and legacy GPU readback of standalone rigid parts are not yet qualified.

Resource containment now uses Windows kill-on-close Job Objects with 4 GiB per-process/6 GiB job commit limits, Linux bounded process group and address-space/file-size/core limits, encoded image dimension/aggregate decode budgets, process timeout and descendant cancellation. Windows launch-before-job-assignment race and actual OS filesystem/network sandbox remain open; only declared trusted-local sources can use the installed Blender bridge. Linux source-free native playback is verified; exact Linux Blender host is unavailable and source conversion there remains open.

Sources: [bridge and fixture qualification](../tests/assets/interchange_blend_bridge/README.md), [mixed native tests](../tests/gltf_skin_import_tests.cpp), [native cooked regression](../tests/character_cook_tests.cpp).

## 4. Alembic native geometry and sequential cooker

Native Ogawa simple planar concave polygons (3–128 corners) are projected onto dominant-axis plane; deterministic ear clipping preserves original corner UV/normal indices; self-intersection/contact, collinearity/duplicates, invalid geometry and work budgets reject rather than fabricate. Convex fan order retained. Named face-set membership splits visible shape geometry into stable nonoverlapping draw-ready parts; unassigned faces keep original shape path, empty partitions emit no draw, time-varying membership contributes independent authored sample events. Overlapping, repeated or out-of-range memberships refused. Face-set names preserve material-slot identity, not shader values.

An independently exported Blender 5.2.2 L-shaped six-corner surface plus detached quad verifies 3+1 area, 6+4 corners, 4+2 triangles, Stone/Metal part paths, engine +Y winding/normals/indexed UV, sample heights 0/.5/1. Binary source fixture SHA256 602066538d8bd7e642369111f23cf93da2fedbf12208c42ea683c2c21dc99220. Windows MSVC and strict GCC WSL C++ tests passed for both independent Blender exports and analytic SDK fixtures.

New ForEachAlembicSample opens a scope-owned archive once and scans its schedule once. Per-frame validated output is delivered synchronously to a staging callback; false cancels, any failure stops before the CLI publishes cache. No global mutable cache. Limits include 16M clip vertices, 48M indices, 128M polygon predicates, 16M object visits; per-sample limits also apply. A 240-frame synthetic Ogawa fixture measured previous repeated open+scan 85.47 ms vs new 16.04 ms Windows (~5.3x), 15.91 vs 4.52 ms WSL (~3.5x). Exact 240-frame position/topology comparison, opens=1, scans=1, 480 object visits, cancellation/4097-frame pre-delivery refusal. This small analytic benchmark is not a general large-scene speed promise.

Actual CLI sequential cook of independent concave fixture on both platforms: 1 open, 1 scan, 3 delivered samples, peak 10 vertices/18 indices; 2 parts/10 vertices/6 triangles each, position hashes 10048377960646653141, 16062948137995143157, 18022003311419127541. Byte-identical to previous reader and cross-platform SHA256 8a90966d2567d1c47fd7ba851a8b0425e9a822c415135ec73d1738638df51c37. Source-free native playback and native rendering both passed. The cache builder/runtime still retains bounded whole encoded archive; this improves authoring reads, not out-of-core playback.

Sources: [Alembic fixture details](../tests/assets/interchange_alembic/README.md), [public SDK API](../engine/alembic_import.h), [tests](../tests/alembic_import_tests.cpp).

## 5. Geometry cache: opt-in interpolation and compatibility

BLACKGEO v1 wire bytes and default exact authored / previous-sample hold are unchanged. SampleInterpolated/CLI opt-in interpolates positions and normalized directions, reprojects tangent basis when valid, preserves endpoint samples unchanged. Caller must explicitly assert stable authored slot correspondence; identical index layout alone cannot prove semantic point identity. Part identity/order/vertex/index streams, color/UV/material data, handedness or incompatible normal/tangent bases cause **whole previous frame fallback**, never blend different topology/material identities. Errors leave output and result unchanged. No GPU interpolation, time-varying texture blending or streaming promise.

~~~
black_geometry_cache sample file.bgcache 0.0625 --interpolate
black_geometry_cache_preview file.bgcache --vulkan --verify new-proof --verify-interpolation
~~~

Actual new source-free concave Alembic midpoint between 1/24 and 2/24 sec at .0625 sec independently rasterized on both GPUs/APIs through same staged immutable Scene path. Three authored checkpoints hashes 4640566853682213121 / 13802576880348738545 / 17006234914174624061; midpoint 16304879017323607469 distinct from endpoints, identical on Vulkan and D3D12. Native lit draws=3, shadow/readback gates passed. Midpoint PPM SHA256 5faa6695c03088b3d9ac5696c1493eec1908b54c83b39e0c9848979020652296 identical across APIs. Diagnostic opt-in render, not continuous interactive GPU interpolation. Old Batch 1 cache also renders its new midpoint using unchanged wire bytes.

New deterministic process-level cache boundary runner exercised **90 malformed cooked files per platform**, with fixed-seed bit flips, header/version/length/CRC, forged semantic counts/chronology including recalculated CRC, invalid doubles and truncations. Every case refused with expected exit rather than crash/timeouts, then exact original source-free replay succeeded. Both Batch 1 and Batch 2 runtime executables passed on Windows and WSL, proving backwards compatibility for this tested profile; not a third-party parser fuzz certification.

## 6. Reproducible release evidence

- **36/36** selected portable engine regression tests passed on Windows and WSL after rebuilding updated native code, covering asset routes, original glTF/FBX/OBJ, morph/skin/mixed regression, cache/geometry/mesh/LOD tests. Native Alembic optional SDK and bridge suites independently passed. Existing Windows MSVC 14.44 cached Ninja needed matched 14.44 dev environment rather than 14.52 headers; this was a toolchain environment mismatch, not a source regression.
- **26/26** Windows fresh ZIP package entry checks (6 CPU headless, 2 deliberate raw-path refusals, 6 native cache raster, 12 Blender CPU/GPU across both APIs); **7/7** Linux CPU fresh package (6 assets and raw-cache refusal), no physical Linux graphics claim. Six native cooked assets, no original authoring files or installed SDK needed. Native Windows static CRT audit and immutable digest check passed.
- Windows ZIP SHA256 506fd116a710437b8c288fd025a7e694f585e7acc0e50162a72fe362786c33a9 (12,590,690 bytes; 22 immutable files). Linux CPU ZIP 25cd26fb5b1d7d8607c47f14779b21135fc11ce324115c134d1c8b6c12e9ab4a (2,263,776 bytes; 13 immutable files). Local runtime package artifacts, not public downloadable ZIPs in Git.
- [Package results and archive hashes](../docs/media/scene-interchange-batch2-results.json); [image-comparison metrics](../docs/media/scene-interchange-batch2-proof.json). USD composed/concave Alembic/PBR static/explicit midpoint captures bit-identical at measured checkpoint; multi-rig RGB mean abs error 0.0002376302/255 peak 31, mixed scene 0.0002473958/255 peak 16. Diagnostic fixtures demonstrate correct rendering and motion, not art-quality certification.
- Batch 1 Windows CI passed; the new scene-interchange workflow failed to load due to the unquoted YAML plain scalar containing pip --only-binary=:all:. Batch 2 changes this step to a YAML block scalar, locally parses workflow and adds composition, concave cache and corruption cases. Actual Batch 2 hosted outcomes pending at publication, not green by assumption.

## 7. Next qualification milestones

1. OpenUSD bounded textured asset bundles and richer material networks, payload/instance/visibility coverage, stable scene identities, broader source corpus and native SDK approach.
2. Blender host on Linux, broader scene/deformer/material cases, mixed multi-armature/clip and mirrored GPU evidence, reliable sandbox and reimport/editability.
3. Alembic next geometry schemas and explicit material/visibility channels, large authored scene/streaming design and resource-failure tests, HDF5 separately if supported.
4. Production-sized source corpus, platform matrices, cancellation, strict isolated hostile parsing; editor operations and runtime performance. See [production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

Do not close BAP-F004/F005/F006 merely because the expanded bounded profiles pass. Native and external bridge routes remain distinct, and production readiness notification should follow the actual gate evidence.

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

[Scene Interchange Batch 3](Scene-Interchange-Batch-3.md)

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).
