# Black Asset Pipeline: Engineering Lessons From Batches 1-10

**Technical retrospective | 2026-12-22 | Engine-only evidence**

The essential native interchange milestone was closed by the owner after [Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md) and both hosted CI workflows passed: **GLB, glTF, FBX, OBJ and MTL** (BAP-F001/F002/F003). This is a declared, tested native profile, not a certificate of every possible feature of these formats or a completed game engine. The remaining 95 inventory rows in the broader 98-entry roadmap are separate tasks, including advanced overlapping material coverage. [Current completion ledger](BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22).

## 1. What actually changed, in order

Each batch created a narrower proof before the next layer was allowed to depend on it. The commits below describe the historical source tree; no later code or test result is retrospectively attributed to an earlier batch.

| Batch / commit | Deliverable | Lesson |
| --- | --- | --- |
| [1](BLACK_ASSET_INTERCHANGE_BATCH_01.md), 121789f; afcb2c1 | Static shared import routing; real Blender quad; glTF JSON/GLB, FBX, OBJ/MTL cases; Clang correction | Do not start with the renderer. Match units, axes, winding, indices and material ownership first. Build the same CPU adapters on multiple standard libraries. |
| [2](BLACK_ASSET_INTERCHANGE_BATCH_02.md), cc1f9cb | Static parts and material libraries; per-part immutable material, multiple source nodes/materials/buffers, contained image dependencies | One flattened mesh cannot express all source semantics. Provide separate single-mesh, multi-part and material-library APIs. |
| [3](BLACK_ASSET_INTERCHANGE_BATCH_03.md), ecff532 | Sparse attributes, smoothing/UV/material seams, RGB and tangent spaces, shared pinned JPEG, FBX CPU node motion | A new attribute lane must carry validity, orientation and loss semantics through every existing route. Share codecs, not security assumptions. |
| [4](BLACK_ASSET_INTERCHANGE_BATCH_04.md), b567acb | Native glTF transform sampling for LINEAR, STEP, CUBICSPLINE, validated parent hierarchy | The pose evaluator is independent of geometry and renderer. It must handle unsorted parent tables, exact key boundaries, finite outputs and transactional failure. |
| [5](BLACK_ASSET_INTERCHANGE_BATCH_05.md), dfff719 | Native glTF rigs, inverse binds, four-weight CPU skinning, Blender geometry oracle | A correct CPU reference comes before optimization. Stable hierarchy and joint palette are different index spaces. |
| [6](BLACK_ASSET_INTERCHANGE_BATCH_06.md), 7e00f40; c50bc96 | FBX skeletal source, reusable synchronous native GPU compute, CPU/GPU readback parity | Synchronous diagnostics prove compute math, not a resident renderer or gameplay FPS. Compiler warnings in vendored-style vector math must be validated on all compilers. |
| [7](BLACK_ASSET_INTERCHANGE_BATCH_07.md), 9e1db16 | Same-device GPU raster from computed streams, morphs, animation state transitions, root translation, scale | No normal-frame deformed vertex round trip. Actual screen-space comparisons uncover backend convention bugs that a compute oracle cannot. |
| [8](BLACK_ASSET_INTERCHANGE_BATCH_08.md), 21f23de | Native Scene PBR + shadow integration, 8 weights, textured FBX blendshapes, quantization and OBJ normal maps | A flat-color preview is not a PBR test. Geometry, normal, tangent and shadow passes must share the same current deformation. |
| [9](BLACK_ASSET_INTERCHANGE_BATCH_09.md), d0cf7ed | BSX v3, .bchar v1 self-contained static/animated package, inspector, per-actor residency, corruption and retirement tests | Cooking and reloading without source files are independent gates. Old storage must reject rather than lose new streams. |
| [10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), 65197e3 | .bchar v2 native glTF curves, event-aware FBX, editable numeric keys/weights, independent Fox GLB, deterministic archives, static CRT, 32-actor Scene stress | Test real external assets and actual edit->render->undo, not only synthetic API success. Package validation is distinct from clean-machine GUI and physical Linux graphics. |
| Milestone close, 1e74ccd | Owner approved declared native completion; roadmap, desktop and live wiki updated | Three grouped completed rows cover five unique extensions. Advanced specification and platform gates remain separately visible. |

## 2. Architecture that future importers should reuse

The pipeline is intentionally not an automatic sequence of lossy conversions. Each arrow is a contract with its own acceptance tests.

```text
source (.glb/.gltf/.fbx/.obj/.mtl + contained dependencies)
       |
       +-- static parts / standalone material library --> MeshData + material
       |
       +-- motion / rig / morph source --> stable nodes, parts, skins, curves
                    |
          validated CPU pose and bind-space deformation
                    |
       cook-static OR cook --> .bchar (versioned, self-contained)
                    |
          read-only runtime source, immutable bind owner
                    |
         editor sidecar .bedit (explicit edits; source immutable)
                    |
        sample + authored pose / weights + morph / palette
          |                                |
          +-- CPU mesh snapshot             +-- GPU resident Scene binding
                    |                                 |
                    +-- ordinary Scene PBR + shadows --+
                                  |
                             actual capture
                                  |
                   archive + manifest + isolated launch
```

**Entry-points and lifetime contracts**

| Boundary | Code / public entry point | Why it exists |
| --- | --- | --- |
| Static geometry | [asset_import.h](../engine/asset_import.h): ImportStaticAsset, ImportStaticAssetParts | A format dispatcher reports unsupported/failed input. Multi-part return is all-or-nothing. Static paths cannot silently discard authored deformation. |
| Materials | [mesh_obj_import.h](../engine/mesh_obj_import.h), [material_asset.h](../engine/material_asset.h): ImportMtlLibrary | MTL is a library rather than geometry. First-use material slots and authored declaration order are different. |
| glTF source | [gltf_import.cpp](../engine/gltf_import.cpp), [gltf_skin_import.h](../engine/gltf_skin_import.h) | Bounded GLB/JSON accessors, source hierarchy, immutable rig/shape data and native track sampling. |
| FBX source | [fbx_motion_import.h](../engine/fbx_motion_import.h), [fbx_skin_import.h](../engine/fbx_skin_import.h) | Source event schedules, geometryWorld transformation and normalized scene data through pinned ufbx. |
| CPU oracle | [skin_deform.h](../engine/skin_deform.h), [animation_runtime.h](../engine/animation_runtime.h) | Reference deformation and pose blending, independent of GPU or editor. |
| Resident renderer | [renderer.h](../engine/renderer.h), [skin_scene_gpu.h](../engine/skin_scene_gpu.h) | Explicit Scene entity owner and generation; immutable bind input, per-actor mutable output; status and fence retirement. |
| Cooked runtime | [character_cook.h](../engine/character_cook.h), [bsx_asset.h](../engine/bsx_asset.h) | .bchar v2 reads v1; BSX v3 reads v1/v2 and stores aligned secondary skin lanes. A flat resource format is not a scene/animation envelope. |
| Editing | [character_editor_session.h](../engine/character_editor_session.h), [character_inspector_win.h](../apps/engine/character_inspector_win.h) | Stable source IDs, intent as discrete transactional edits, .bedit v2 sidecar, undo/redo; material/geometry source preserved. |
| Packaged acceptance | [package_character_demo.py](../tools/package_character_demo.py), [archive_character_package.py](../tools/archive_character_package.py), [verify_character_package.py](../tools/verify_character_package.py) | Fresh deterministic archive, immutable digest inventory, no authoring dependency, native CPU/GPU and independent CI headless test. |

The CPU path must remain a useful product path rather than merely a debugging implementation. GPU is an explicit choice; do not silently fall back or count CPU rendering as a GPU pass.

## 3. Geometry, material and coordinate lessons

### 3.1 Topology and index spaces

- Use indexed triangle lists in the canonical MeshData runtime. Validate every index, per-vertex stream cardinality and per-triangle material ID. An OBJ position index, normal index and UV index are independent; splitting a vertex at a discontinuity is correct, even if it increases memory.
- Part identity is not position equality. Preserve source node, mesh, primitive and skin identity; use one material per immutable Scene mesh owner in the ordinary PBR renderer. Avoid flattening materials or object/group names out of an editable import.
- glTF non-indexed triangles become explicit indexed geometry in supported cases. Convex fan triangulation alone is insufficient for arbitrary polygons; test concavity, reversed winding, self-intersection and malformed inputs rather than assuming convexity.
- Normal generation must respect hard/smooth boundaries. OBJ default/off/0 is flat, named smoothing groups share normal accumulation across material/UV seams without sharing UVs. Mirrored UV tangent signs require deterministic corner splits. Existing normals/tangents must be validated and preserved; an unsupported mixed authored/missing stream is preferable to a fake result.
- Distinguish source geometry from runtime convenience geometry: RC2 generated flat per-corner bind normals for Fox without altering its cooked original. It copied all joint indices, joint weights, UV and color with each duplicated corner. Missing-normal geometry with morph remapping or nonidentity editable vertex mapping still requires a stronger authoring representation.

### 3.2 Coordinate conventions and matrix math

Canonical engine transforms use row vectors and right-handed Y-up meters in these import paths. Convert external axis/units once at the ingest boundary. Static geometry may bake world transforms; skeletal bind vertices stay in bind space. In row-vector convention the world palette is **inverseBind * jointWorld**; glTF's column-vector expression is jointWorld * inverseBind. Do not apply a skinned mesh node world matrix a second time. Ribbon fixture deliberately sets mesh-node offset to 10 m to detect that double transformation.

For a normalized nonnegative weight set, LBS forms the weighted affine matrix. Positions use that transform; surface normals use the inverse transpose of the blended linear part, tangents use forward transform plus orthogonalization against the transformed normal. Reflection changes tangent sign; variable per-vertex determinants cannot be corrected by one global winding flip. Reject singular or nonfinite direction bases. CPU double intermediates and GPU FP32 results are compared with measured numeric tolerances, not assumed bitwise identical.

For FBX retain local, world and geometryWorld separately: a bone-parented rigid pendant needs the actual geometric transform rather than the bone palette. Negative determinant/mirrored rigid winding needs a separate fixture. Mixed rigid/skinned source scenes must not discard the rigid mesh because it has no skin. UINT32_MAX means no authored skin: the internal synthetic preview joint is a technical adapter, not source skeleton data.

### 3.3 Materials, images, UVs

- Decode PNG/JPEG to a bounded shared image representation. Color maps/ordinary emissive are sRGB; normals and roughness/metallic are linear. Preserve encodings via source import, cook, load and shader upload. Apply base/alpha factors and channel mapping deliberately.
- Material wraps, UV transforms and normal channel handedness cannot be guessed. FBX normal-map Y conversion is tested alongside V flip. OBJ shared planar -s/-o is applied in authored V-up before V-down conversion; divergent per-map transforms require multiple UV streams or per-map sampling transforms. For common glTF material textures, Batch 10 can select shared TEXCOORD_1; required divergent UV transform semantics are rejected.
- glTF KHR_mesh_quantization includes strict normalized signed integer behavior and alignment; unsigned normal/tangent and unsupported layouts not treated as floats. Sparse overlays require ordered indices and validated byte extents before allocation/output.
- MTL -imfchan and -mm are finite channel/range options in the supported opacity/roughness/metallic lanes; Rec.709 luminance is a declared approximation. RGB tangent-space normal map support is distinct from scalar bump or displacement. Separate transparency representation from proof it renders with correct coverage and shadows.
- A texture codec decoding successfully is not material fidelity. PNG/JPEG tests validate image bytes and decoded colors; native material tests compare normal map on/off and restore the exact/near-exact expected result. The JPEG implementation does not claim ICC/EXIF, CMYK or high-precision support.
- The pinned ufbx and libjpeg-turbo sources are vendored with license/provenance and source digests. Native Black Engine support does not mean handwritten parsing of every format; it means source is read in the engine's declared adapter without requiring an external application.

## 4. Animation, editability and cooked formats

### 4.1 Curves versus sampled data

glTF native LINEAR / STEP / CUBICSPLINE are not interchangeable. Time is in seconds relative to the clip start. A STEP endpoint switches at the authored key time, arbitrary early/late samples hold endpoint values under defined behavior. For cubic Hermite, authored tangents scale by the key interval; normalize quaternion results and apply shortest-path interpolation where appropriate. Near-zero quaternions, incompatible matrix bases, nonunit authored keys, duplicate channels and nonfinite time are not silently repaired.

Batch 9 .bchar v1 baked regular frames plus endpoints. That made a self-contained offline asset, but uniform samples and interpolation cannot exactly preserve a discontinuity or arbitrary cubic source. Batch 10 v2 carries glTF native curve metadata and reuses the native evaluator, while FBX records authored event times, one-sided discontinuity samples and regular bounded samples. Do not generalize exact glTF curve retention to arbitrary layered FBX. Tests compare just before, at and just after key boundaries (including +/-1e-11 s), plus arbitrary midpoints and source/cooked comparison; never test only a frame rate grid.

### 4.2 Authoring versus source editing

The editor stores additive parent-space bone translation/rotation/positive-scale keys on existing clips/rest, shortest quaternion interpolation, held endpoints, stable source IDs, and complete normalized numeric per-vertex palette weight replacements (1-8 influences). Node weights and morph overrides are not the same quantity. It reuses the same pose and palette math as the runtime and applies morph deltas in bind space before skinning. The original source/cooked asset remains immutable.

On a clip change, the inspector takes the last displayed edited pose/morph and blends to the new clip over the configured interval. Root-motion axes are an explicit audition setting in the parent coordinate system; accumulated displacement is not a physics controller. The underlying runtime uses allowed caller-configured state transitions and fixed-duration blending. Root rotation extraction, retargeting, IK, curve tangent editing, new skeleton creation, topology and a weight painting brush are different capabilities.

Editor persistence has two complementary protections: an asset SHA-256 identity prevents wrong-asset reuse, and CRC32 detects accidental corrupt sidecar bytes. .bedit BECHED1 v2 reads v1; 512 KiB file budget, 2048 bone keys, 2048 vertex overrides, 128 history changes, bounded morph weights. Neither of those digests is a digital signature. Discrete edits (not every playback frame) enter history; undo reconstructs from immutable original bind geometry and current normalized overrides. A successful file save alone is not editor acceptance: native GUI handler, visible rendering change, exact image restoration where measured, save, reopen and playback are required.

### 4.3 Storage and bounds

- .bchar v2 holds native asset/clip representation, supported textures/geometry and curve data. Read v1 legacy static fixture to verify version migration. 256 MiB budget, 8192 nodes, explicit bounded bake cadence and event/track tables; validate reader counts, time ordering and section sizes before allocation. CRC32 is accidental damage detection, not authentication. Atomically replace only after a complete valid write. Never silently replace a failed animation cook with a static bake.
- BSX v3 secondary indices/weights are paired streams. v1/v2 layouts retain their exact historical golden bytes and old readers reject v3. Black-Mesh older hierarchy cooking deliberately refuses extended weights rather than reduce them to four.
- MeshData stream validation is a reusable contract across import, source cook, user authoring, Scene adoption and GPU/CPU deformation. Tight per-format limits matter in addition to aggregate budget. E.g. glTF 128 MiB source/buffer aggregate, JSON 8 MiB / depth 64, 256 buffers, 8192 motion nodes, 256 clips, 2 million motion input/output elements; read current source for authoritative version-specific limits.
- Source paths are canonical root-contained and remote/executable/unsupported dependencies rejected in the bounded paths. Untrusted file workers, cancellation, fuzzing coverage and path race hardening remain separate safety engineering. No external authoring program or embedded script execution is required by the native asset import/cook route.

## 5. Renderer and resource lifecycle lessons

A mesh may be immutable while its animation pose changes every frame. Batch 7's resident flat path proved compute-to-vertex state transition, no deformed vertex reupload, palette/morph upload only. Batch 8 integrated real Scene PBR and sun/point shadow paths, including position, normal, tangent streams. Batch 9 proved two independently animated entities sharing immutable source ownership, with independent per-entity GPU buffers. Batch 10 verified numeric weight edits require replacing the immutable resource owner and re-binding; new validated replacement entities are bound before retiring old handles. Undo reconstructs original streams and rebinds again; never mutate shared bind data in-place.

GPU resources have explicit entity index/generation/owner identity; stale scene/handle invalidation is normal. After invalid status, finish submission bookkeeping before rejecting the frame, preserve the previous accepted captured output, retire only after fence completion, then run a valid following frame. Bounds are conservatively computed from transformed joint and signed morph ranges, not a host scan of every GPU-deformed vertex. Shader status checks per-vertex deformation against the advertised bounds. Deliberately corrupt only the bounds to exercise the failure/recovery path. Pose changes invalidate relevant shadow caches conservatively.

Normal run must not require deformed polygon readback; diagnostic readback exists for comparison. Host submission time includes application work, not GPU elapsed render nanoseconds or playable FPS. Resource counts in test logs are logical residency, not whole process VRAM. Keep native ordinary PBR profile explicitly bounded; alpha blending, advanced GI/temporal history, streamed animated Black-Mesh/LOD and selective shadow paths remain separate work.

## 6. Failure ledger: the bugs that taught us something

| Observation | Cause / correction | Retained regression / rule |
| --- | --- | --- |
| Batch 1 Windows/GCC green, Clang rejected recursive JSON pair | Incomplete recursive std::pair type in a vector; changed to complete named members and defined special members after complete type | Nested object/array and duplicate-key tests; compile multiple standard libraries. |
| Batch 1 isolated MSVC 19.52 STL internal compiler error; Batch 6 full MSVC 19.44 generated shader-string limit | Different toolchains failed on different translation units; portable 19.44 and native 19.52 were separately used, not one compiler's success generalized | Pin and record compiler/toolchain, warnings-as-errors in first-party portable code. Do not edit away tests to accommodate a compiler. |
| Batch 3 hosted Clang aggregate-initializer warning treated as error | FBX ufbx vector aggregate missing braces; changed to explicit member assignment. Later native FBX vector math Clang correction c50bc96 | Hosted GCC + Clang both needed; local compiler syntax is not the whole portability gate. |
| Batch 5 test mesh node intentionally displaced by 10 m | Applying mesh node world again produces a false second bind transform | Analytic ribbon expected world positions; distinct palette and node indices. |
| Batch 7 GPU math matched but native Vulkan image orientation wrong | Missing Vulkan clip-Y adaptation in first direct resident raster path | CPU/GPU rendered comparisons on vertical + horizontal motion; single canonical camera convention, not a camera workaround. |
| Batch 8 cold D3D12 startup timed out before 120 s | Native shader compile wall time, not evidence that deformation was broken. Established offline exact-source DXBC path reduced qualified test startup (1.42 s on tested run) | Preserve exact-source whitelist and online fallback for unknown shaders; record cold startup separately from steady-state. |
| Batch 8 old four-weight storage cannot represent eight weights | Fixed layout, potential silent truncation | Explicit failure in old readers/hierarchy cook; BSX v3 secondary pairs; old golden bytes preserved. |
| Batch 9 invalid GPU bounds / binding could poison next frame | Status failure must still close submission/residency bookkeeping; validate conservative bound | Deliberate bounds-only bad frame refuses result, keeps last accepted capture, next valid frame succeeds using reused resources. |
| Batch 9 manifest sorted differently across Windows/Linux | Native Path comparison case folding diverged | Case-preserving canonical portable path sort; digest verification on each OS, reject duplicate/colliding names. |
| Batch 10 draft 54/58 package checks, all four Fox PBR entries rejected | Real Fox GLB omitted authored normals. Static-only fallback previously restricted skin geometry. Introduced bounded flat bind normals preserving all indexed weights/UVs in a runtime copy | Final RC2 58/58 reran entire matrix. No arbitrary morph remapping, no generated-vertex editor ID guess. |
| Batch 10 face inspector has one effective joint; changing to identical weight did not change image | A valid UI action need not be a visible deformation. It was not a meaningful weight proof | Multi-joint eight-influence rig must change native pixels on edit and restore after undo; face separately validates morph/key/clip fade. |
| Batch 10 /MD executable could load on dev machine despite missing runtime on another machine | PE direct imports, delay imports and dynamically loaded Vulkan loader need auditing | Static /MT build; PE parser includes VC/UCRT API-set checks, archive and reduced PATH; clean retail GUI remains unverified. |
| Batch 10 archive path test detected unsafe/nonportable entries | ZIP entries and filesystem paths differ across OS; permissions-only ZIP mode can be valid, links never should become package payload | Deterministic canonical ZIP; reject traversal, device names, duplicates/case collision, symlink and size excess; compare fresh extracted inventory. |

These observations should become general regressions, not ad-hoc filename-based exceptions. Distinguish deliberately malformed fixtures from accidentally broken user assets. Learn from a failed test, preserve evidence and rerun the qualifying matrix after fixing the root cause.

## 7. Measured evidence and what the numbers mean

| Evidence | Actual result | Interpretation |
| --- | --- | --- |
| Batch 1 four original cross-format Blender quad exports | 4 vertices, 2 triangles, 4 normals, 4 UVs each | Cross-format geometry contract for one controlled simple fixture. |
| Batch 5 Blender sleeve | 84 vertices, 144 triangles; symmetric nearest geometry max 0.2474 micrometers on 3 poses | Position matching independent of exporter vertex ordering; not arbitrary surface fidelity. |
| Batch 6 Blender FBX ribbon | max 3.58e-7 m | Authored offset and mixed influence geometry, not all FBX. |
| Batch 7 Blender face rig+shape | 289 native split vertices; max 4.7707e-8 m at five frames | Signed/mixed morph and skin oracle. |
| Batch 8 GPU compute checkpoint | max CPU/GPU component 1.19209e-7, 67 vertices, four poses including eight weights | FP32 GPU deformation vs CPU oracle. |
| Batch 8 native scene | 29/29 portable each OS, 11/11 native; 30 CPU/GPU capture pairs, 18 bit-identical; worst mean abs RGB 0.003322/255 | Actual raster and shadow checks; not invented/global image parity. |
| Batch 9 UV transform | 48 independently computed scalar UV outputs, max 5.49e-8 | Licensed Khronos texture chart oracle. |
| Batch 9 package | 46/46 entry checks, 16/16 native, 33/33 CPU each OS; 11 cooked assets | Actual source-free release candidate. |
| Batch 10 glTF native curves | STEP rig error 0 (even nominal 1 Hz cook); STEP/cubic morph data bit-identical, standalone normal rounding 3.72529e-9 | Exact supported track semantics, not just dense samples. |
| Batch 10 mixed FBX | Blender independent rigid attachment 2.92289e-7 m; mixed source/cooked 2.38419e-7; constant sides around key error 0 | Event-aware cooking remains an approximation away from complex key boundaries. |
| Batch 10 weight authoring | Native source vertex deltas 0.735 m (glTF 8 weights), 0.0502241 m (FBX 6 weights), key midpoint +0.3 m and authored pose half blend +0.15 m | Numeric changes affect real geometry; win32 input alone would not prove it. |
| Batch 10 dense ordinary Scene PBR | 32 actors, 131072 animated vertices, 254016 triangles, 4096 joint matrices; 27985280 logical resident bytes; 30 frames. Vulkan host-submit p50 1.0312 ms/max 3.4332; D3D12 p50 0.861 ms/max 2.2343 | Actual RTX 4060 native load fixture. Host-submit time is not GPU render time or FPS. |
| Batch 10 final archive | 58/58 entry checks (56 actual native runs + 2 path rejections), 18/18 targeted native, 33/33 local CPU each OS, all 13 cooked assets byte-identical across packaged Windows/Linux CPU; 12 exact independent corpus file hashes | V1 declared Windows ordinary runtime profile release candidate, portable Linux CPU qualification. |

Batch 10 paired Vulkan pose-1 images: Fox mean RGB absolute difference 0.00534 on 0-255 scale (max 38); face editor 0.01416 (max 30); eight-weight rig editor, mixed FBX, OBJ/MTL, texture-transform all exactly equal in those measured pairs. [Actual native images](media/animation-batch10-package-proof.jpg), [metrics JSON](media/animation-batch10-package-proof.json), [58 checks JSON](media/animation-batch10-package-results.json). Measurements are retained evidence under the test scene, not all driver/lighting conditions.

Hosted exact commit `65197e3`: [Windows CI](https://github.com/kiacoder/black-engine/actions/runs/51086097327) and [Linux GCC/Clang CI](https://github.com/kiacoder/black-engine/actions/runs/51086097533) completed successfully, including independent headless packaging. The later docs-only milestone commit does not change compiled code.

## 8. Transfer to the next format family

Use the [reusable importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) before extending formats. Recommended immediate next family is texture/image and runtime material ingress (PNG/JPEG scope audits first, then new LDR/HDR/container formats according to roadmap). PNG/JPEG already have supported decode subsets, not automatically complete image-format milestones. Next formats should reuse codec validation, provenance, image/texture semantics, color-management policy, and immutable runtime assets rather than implement bespoke pipelines.

For Blender/AI/BlackBridge, generation success is not success of this pipeline: record reference/source/changes, stable identities, original editability, exact dependencies, before/after geometry or pixel comparisons, undo/save/reopen, offline engine launch. Existing project-specific asset paths are not a general untrusted dependency resolver or a general AI editor. Do not run embedded authoring scripts supplied by a source model.

## 9. Remaining qualification gates

Full advanced glTF material/extension and independent UV streams, FBX DQ/cache/general layers and source curve fidelity, OBJ freeform/scalar bump, richer material semantics, full topology/skeleton/brush-based weight painting and curve-tangent editor, real project scene/reimport orchestration, comprehensive parser fuzzing/process isolation, advanced animated render modes, clean retail GUI and dedicated native Linux physical GPU remain open. Linux X11/Wayland software presentation and CPU jobs are not equivalent to shipping a native graphics app. WSL exposed host RTX hardware but actual available Vulkan device was CPU llvmpipe. No engine-wide or all-format readiness claim.

Historical authoritative evidence lives in the ten individual batch reports, the [roadmap](BLACK_ASSET_PIPELINE_ROADMAP.md), [platform guide](PLATFORM_BUILD.md), [V1 release gates](BLACK_ENGINE_V1_RELEASE_GATES.md), and [corpus provenance](../tests/assets/interchange_corpus/README.md).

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

## Black-Mesh eight-influence CPU atlas and unpaged BSX (2026-12-26)

A6-F36: explicit CPU atlas assembly preserves both joint ID/weight pairs across 580 vertices, 39 clusters and nine LOD nodes in the qualification grid. The unpaged asset uses outer BSX v3 and Black-Mesh payload v2; its 64-byte header is unchanged in size, with flags for inverse-transpose normals (bit 0) or dual-quaternion deformation (bit 1), mutually exclusive. Typed section IDs 0x100D and 0x100E carry atlas secondary joints/weights, separately from the source mesh's existing v3 sidecars. Legacy hierarchy v1 and BSX v1/v2 readers retain their original compatibility behavior; extended CPU asset loads require explicit opt-in. The writer checks lossless base source/atlas corner correspondence and refuses a page layout instead of storing an incomplete page. Disk round-trip, mismatched source rejection, malformed secondary weights, prior-file preservation and legacy refusal passed strict GCC, ASan/UBSan and four Windows CPU tests. Page schema, residency, GPU upload and actual deformation qualification remain outstanding; A6-F36 is not closed.

## Black-Mesh eight-influence streamable CPU pages (2026-12-26)

The CPU page-layout opt-in accounts for both joint ID/weight pairs; outer BSX v3/hierarchy v2 now supports page-layout v2 and independent stream-page v2. The 144-byte v1 stream prefix is unchanged, with v2 appending two 64-bit offsets (160-byte header). Attribute-mask bits 5, 6 and 7 indicate secondary joints, inverse-transpose normals and dual-quaternion policy respectively. The legacy decoder rejects v2, and the new decoder checks exact offsets/counts, combined normalized weights and resident-byte accounting. Qualification reads 39 individual pages containing 580 atlas vertices and 72,952 resident bytes with exact primary and secondary weights; malformed/truncated headers and bad weights are rejected transactionally. A separate three-page CPU reader/residency fixture tests pinned fallback, bounded eviction and exact reloading of unequal per-page joint IDs. Legacy GPU cache initialization and upload still reject extended CPU layouts. Native GPU upload, packed streams, deformation and visual parity remain open.

## Black-Mesh eight-influence software GPU upload (2026-12-26)

An explicitly opted-in GPU page cache now uploads both skinning pairs as device-local buffers; the packed v2 layout appends two streams to the eight v1 slots and charges real 256-byte alignment overhead. Legacy cache initialization continues to reject extended layouts unless explicitly opted in. A verified Microsoft Basic Render Driver (WARP) test passed 1/1 in 0.37 seconds: all ten streams and packed padding byte-exact (340 separate bytes, 2,352 packed bytes), fence-gated publication, invalid weights/policy rejection, evict/reload, and separate fallback under a tight budget. The software-graphics workflow now requires the focused WARP test; this is actual software-device buffer readback, not physical GPU rendering or skeletal deformation qualification. The renderer/virtual runtime remains on its legacy path until extended batches, deformation and visual parity are implemented.

## Black-Mesh eight-influence resident draw-plan handoff (2026-12-26)

The virtual geometry runtime explicitly opts in to extended page uploads, and its draw-plan builder separately requires an extended-aware consumer. Every batch carries both joint pairs, the deformation policy, real logical byte extents for ten streams and packed v2 ranges. Legacy draw-plan calls refuse extended residency rather than drawing bind-pose data. Extended-aware pinned fallback and refinement prefetch topology are validated with explicit options. A verified WARP end-to-end test builds a recursive asset, writes paged BSX, reads it independently, streams pinned and demand pages, groups and deduplicates selected clusters, and reads their actual resident joint streams exactly: five pages, five unique draw arguments and 82 vertices (0.50 seconds including the prior upload test). Missing residency and legacy consumers refuse the plan. This proves the GPU draw-plan handoff, not an actual animated raster result: direct page deformation, conservative animated bounds and production renderer integration/visual parity remain gates.

## Black-Mesh resident page deformation and animated draw handoff (2026-12-26)

The explicit extended runtime now builds a complete posed draw plan: a device-resident compute pass repacks the page's actual two uint16 joint-ID/float-weight pairs into the existing Scene skin shader ABI, without a CPU vertex upload. The shared conservative palette preparation supplies outward-rounded per-page posed bounds; every GPU status word is checked before the entire plan publishes. Deformed vertex/normal/tangent streams, original selected R32 index ranges, optional copied UVs, protected source pages and fixed-count indirect arguments form a renderer-facing draw adapter. Legacy production Scene skin/LOD profile restrictions are intentionally unchanged: the new scoped adapter is not yet attached to ordinary Scene Render or animated LOD selection.

The verified WARP regression ran the actual cooked paged asset through packed DQS and separate-buffer LBS (ordinary and inverse-transpose normals): five pages and 82 vertices per mode (246 posed vertices), with motion exclusively from joints five through eight. CPU reference positions, colors, normals and tangents agreed within 2e-4; all posed vertices were inside their conservative bounds; invalid short palettes refused the plan transactionally. Full WARP test passed 1/1 in 1.46 seconds on the rebuilt native libraries. The canonical GLSL compiled and validated, its SPIR-V is embedded in Vulkan, and new exact DXBC is archived while 110 previous containers remain byte-identical. Exact shader/asset storage checks passed without increasing budgets. No physical GPU was used and no animated pixel result or production Scene integration is claimed. Next gates: exercise the renderer-facing indirect draw adapter with actual pixels, connect the ordinary Scene pose/LOD/visibility policy and retain conservative animated culling, qualify native backend parity.

## Streamed animated Scene renderer, batch 1/3 (2026-12-26)

The ordinary Legacy flat-color Renderer now exposes an explicit Scene-bound streamed-skin API (one LOD-enabled, unmaterialed entity; exact BSX source identity and entity generation, object-local palette). It uses the initialized native device, camera/view-projection and swapchain, asynchronously requests complete selected GPU pages, verifies the complete posed plan, draws its actual indirect arguments, and presents. Ordinary bind-pose Render refuses while the binding exists; unrelated native PBR/multi-entity integration is intentionally not claimed. Default lossless selection requests every base cluster rather than guessing an animated screen-space QEM error. Coarse preview is an explicit choice using the proven pinned root frontier. Both paths apply conservative current posed-page AABB frustum culling, never bind-pose or stale HZB decisions; finite capacity checks, protected pages and ordered fences precede drawing.

Verified software WARP Scene renderer test 1/1 in 1.13 seconds: submitted/presented 128 lossless source triangles, explicit coarse 56 triangles, secondary-only animated motion into view where bind-pose culling would be wrong, then eight wholly outside posed pages culled. Legacy Render rejected while bound. Strict GCC existing extended atlas/page suite passed including three posed culling cases; 17 CI guards passed. The focused Scene WARP test is now required in software graphics CI. No pixel-level or physical GPU qualification is implied; next batch captures actual animated frames and independently compares CPU/GPU raster outputs, then broader integration/qualification.

## Streamed animated framebuffer parity, batch 2/3 (2026-12-26)

The WARP test now reads the real 96x96 swapchain after each successful streamed Scene frame and independently rasterizes a CPU-deformed static mesh through the ordinary renderer after unbinding. Coarse CPU geometry is independently reconstructed from the canonical atlas root clusters, not from GPU page data or indirect arguments. Three eight-influence policies (ordinary LBS, inverse-transpose LBS, rigid DQS) each exercise bind pose, explicit coarse bind pose, secondary-only moving pose, coarse moving pose, non-translation scaling/rotation and a fully out-of-frustum posed frame. A vertex-color gradient ensures the test checks interpolated color as well as silhouette; at least 32 distinct foreground colors, nonempty foreground, 12-pixel minimum horizontal movement, changed nontranslation image and uniformly clear culled frame are mandatory independently of parity. Every RGBA pixel is compared with a maximum per-channel tolerance of one.

On the locally verified Microsoft Basic Render Driver, all 18 frame pairs matched exactly: 165,888/165,888 pixels, zero channel delta, 1,444 distinct bind-pose foreground colors, 18-pixel actual motion for all three policies, 128 lossless versus 56 explicit coarse triangles and eight posed pages culled per mode. The required CTest passed 1/1 in 3.33 seconds. This is native software D3D12 raster parity for one explicit Legacy flat-color Scene entity with a CPU deformation oracle; it is not CPU-only rasterization, physical GPU, material lighting, multi-entity or automatic animated geometric-error qualification.

The previous hosted batch 1 exposed two mistakes: the shared browser compiler source list omitted black_mesh_page_skin.cpp (WASM undefined deformer destructor), and the storage policy's exact reviewed large-renderer fingerprint had not been refreshed after its source change. The common WASM source list now includes that actual dependency; strict GCC browser-defined source syntax passed, but hosted Emscripten compile/link/smoke is the required final evidence. The exact 796,841-byte renderer Git blob is reviewed without loosening any storage limit. Neither failed prior workflow is reclassified as passed. Next gate: broader supported integration/qualification, keeping unsupported paths explicitly rejected.

## Streamed animated multi-instance Scene, batch 3/3 (2026-12-26)

A6-F-36's original scope is the failure of eight-influence rigs to enter Black-Mesh clustering, QEM, BSX serialization and virtual-geometry streaming. The complete opt-in data path now preserves both influence pairs and deformation policy through lossless clustering, parent/seam simplification, recursive spatial hierarchy, extended BSX v3/hierarchy v2 and independently decoded stream-page v2, packed/separate resident GPU buffers, page-skin compute and actual raster output. Legacy formats and consumers continue to reject unsupported extended data instead of silently truncating weights.

The explicit Legacy flat-color Scene lane now accepts up to 16 registered animated actors, with a matching object-local palette and explicit lossless or coarse preview selection per live entity. Multiple instances may reference the same immutable MeshData and BSX file, but each has independent page protection, budget, deformation and transform. Stable entity-slot draw order, shared depth/render pass and all-ready presentation preserve occlusion and avoid drawing incomplete scenes. Validate exact owner, Scene identity, generation, duplicate/missing poses, palette capacity and integer/budget bounds before requesting any actor's pages. Retain all submitted posed buffers until completion is proven; removing a generation requires fence-safe explicit retirement before reusing its slot. Reject reinitialization with active registrations and incompatible native PBR, mixed unregistered/static, browser compute and offscreen replay paths rather than silently dropping entities. The API does not claim automatic animated screen-space QEM error selection.

For callers: opt in through ClusterBuildOptions::preserveSecondarySkinning (including recursive merged and parent clustering), BuildGpuLodHierarchy's extended argument and BlackMeshPageLayoutOptions::preserveSecondarySkinning; write the source plus atlas and page layout using WriteBlackMeshAsset, then LoadBlackMeshRuntimeAsset with its explicit extended argument. Add each exact source owner to a Scene, enable its Black-Mesh LOD flag, and call Renderer::BindGpuStreamedSkinMeshV1 per actor with bounded page-cache budgets. Supply one Renderer::StreamedSkinPoseV1 per registration to RenderGpuStreamedSkinSceneV1, retaining palettes through the call; streaming means retry without displaying a partial frame. The single-actor RenderGpuStreamedSkinV1 convenience method remains compatible. Explicit UnbindGpuStreamedSkinMeshV1 retires the original entity generation.

Verified local software D3D12 WARP: all three skin policies passed the original 18 single-actor frame comparisons and six new two-actor comparisons, 221,184/221,184 exact RGBA pixels, max channel delta zero. Two actors sharing one BSX used independent poses and LODs (128 + 56 = 184 triangles); one actor moved out of the frustum, four of its coarse pages were culled without changing its neighbor, and the slot was reused after explicit retirement with a pixel-identical frame. Duplicate, stale, partial and short-palette inputs are rejected without presenting a partial frame. The original audit implementation is complete in the explicit supported lane; current hosted qualification must be checked before declaring dashboard verification. Physical GPU/production native Horizon material integration and mixed static/streamed scenes are separate unqualified scope, not implied by this repair.
