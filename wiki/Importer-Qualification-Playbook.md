# Black Engine importer qualification playbook

**Reusable acceptance procedure | adopted after essential native interchange Batch 10 | 2026-12-22**

Use this for each new format, format version, decoder, geometry stream, animation feature or editor workflow. It converts the [engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) into reproducible release gates. It is not a statement that all gates are presently implemented. The [roadmap](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md) remains the owner-approved inventory; the five essential format extensions are closed for their supported native profile only.

## 1. Scope card: define the work before coding

For each candidate, record:

| Field | Required information |
| --- | --- |
| ID and extension | BAP-F ID; exact extension(s); textual/binary/container forms and version ranges. |
| Source of semantics | Pinned normative standard/API or upstream developer documentation and license, source commit/version, references to exact fixture provenance. |
| Native route | Native engine adapter, vendored library, optional external conversion bridge, or unavailable; never conflate the routes. |
| Accepted semantic lane | Geometry primitive type, attributes, transform hierarchy, materials, texture maps, rig/morph/curve support, dependencies, units and axis behavior. |
| Refused semantics | Precisely state unsupported required extensions/deformers/image encodings/material effects and how diagnostics distinguish invalid versus unsupported. |
| Runtime route | Static part, skinned/morph source, cooked .bchar, BSX where appropriate, CPU/GPU, supported Scene renderer profile, target platforms. |
| Authoring | Stable source ID/editability, what can change, undo/reload, source preservation, output loss policy. |
| Evidence | At least one analytic fixture, one independent exporter or licensed public file, malformed and source-removal cases, cross-platform tests and actual native renderer if part of claim. |
| Release blockers | Which unsupported features are outside this declared profile, which missing requirements block sign-off, exact platform and hardware evidence. |

The extension picker or inspector listing is Stage 0 discovery; it does not mean parsing, rendering, editing, reimport or offline packaging is production-ready.

## 2. Fixture design

Test independent failure dimensions; do not generate every fixture using the same importer logic you are testing.

**Analytic fixture:**
- A small known mesh with measured coordinates, mirrored/nonuniform transforms, negative and positive winding, shared corners, two materials, source object/group identities and UV seams.
- Strict attribute cardinality, float/integer normalization edge cases, sparse accessors and malformed indices/offset lengths. For formats that support point/line/surface primitives, either provide explicit tested representation or reject those primitives before publishing a triangle result.
- One embedded image and one root-contained sidecar image, known RGB and alpha/linear data samples. Test optional/required unsupported features, nonidentity per-map UVs, color-space rules, malformed image signatures and decoded dimension budgets.
- For skeletal formats, two joints with nontrivial bind offsets, one deliberately offset mesh node to catch double transforms, mixed weights, malformed weight sum/index and mirrored tangent sign. If supporting 8 influences, exact equal lanes with known expected vertex position; test both four and eight.
- For native curves, key times that do not align with chosen bake rate, exact STEP before/at/after boundaries, linear midpoints, analytic cubic tangents scaled by interval, antipodal quaternion signs, nonfinite sample and invalid time. Include simultaneous morph and skin, negative/signed morph deltas and distinct node defaults.

**Independent authored/exporter fixture:**
- Author a small asset in a real exporter (e.g. original Blender source) and save its generator/parameters. Record exporter version, output hashes, dependency names and license classification.
- Export corresponding evaluated positions at known poses from the independent authoring application. Compare bidirectional nearest-point coverage if exporter splits/reorders vertices, rather than assuming index order. Normal/color/UV or material comparisons are separate since equal positions do not prove equal shading.
- Include at least one genuinely independently authored public model rather than only generated own-file examples. Record raw file bytes, source URL and pinned commit, copyright and license; verify SHA-256 on both platforms and preserve byte-exact archive notices with Git attributes. No unlicensed sample or personal path in checked-in fixture.
- Capture the real scene on CPU and GPU with identical camera, timing, light/materials and renderer settings. Compare actual image values and shadow/coverage diagnostics. Use original inputs and store evidence, not illustrative image generation.
- Test missing normals on real files (Fox lesson), mixed source object types (FBX rigid-and-skinned lesson), four/eight influence cases, multi-material/shared and divergent UVs, special cases of absent/invalid declared data.

**Malformed suite:**
- Reject malformed headers, lengths, envelope versions/checksum, independent stream size mismatch, overflow/NaN/Inf, invalid weight indices, parent cycles, corrupt or missing dependencies, external paths, path traversal, unexpected binary signature, unsupported required features and singular transforms.
- Invalid asset/load/edit/sample/reload leaves previous accepted object unchanged. Invalid GPU frame must not strand state, resource bindings or fence bookkeeping. Always execute a known-valid follow-up after the bad input.
- Bounds and negative tests are not a security certification. A truly isolated worker, fuzzing, cancellation/timeouts, aggregate project limits and symlink/TOCTOU race prevention need tracked security tasks.

## 3. Implementation order and gates

1. **Parse/probe**: establish a bounded format-specific source adapter and structured diagnostic. Validate before allocation, then construct a candidate result. A file extension is only dispatch selection.
2. **Representation**: adapt to the canonical runtime streams and explicit metadata. Keep source identity, dependency metadata, node hierarchy and material partitions separate from rendering. Define exactly which transforms are baked and which stay local.
3. **CPU validation**: compare measured attributes/positions/curves/material bytes against independently calculated/exported reference at multiple times. Test bad-input transactional behavior. Reuse shared codecs and CPU oracle.
4. **Scene integration**: ensure actual native Scene ownership/update path consumes valid immutable mesh/material. For animated assets derive palette/shape from stable source state, not material-specific hacks. Native Scene adoption is not a GPU draw proof.
5. **GPU/CPU comparison**: run ordinary PBR color + shadow paths on each named hardware backend; capture matched frames and compare pixel/vertex metrics. Maintain a distinct useful CPU path. Validate bounds/state/retirement, invalid frame recovery, resize/rebind, repeated drawing and multiple independent owners.
6. **Cook/versioning**: version schema before storing new streams. Preserve accepted data, old version golden readers, explicit rejection by incompatible readers. Validate deterministic source-independent load/save; test static vs animated explicit operation. Record whether curves are exact original tracks, adaptive sampled approximations or unsupported.
7. **Editor**: use same validated operations for GUI and automation. Stable IDs and immutable source; edit/reopen/undo must preserve all unrelated data. Prove actual rendered/deformed behavior for meaningful changes, not merely button success. Rebind immutable GPU geometry upon weight edits and verify no stale bindings.
8. **Distribution**: inspect native executable PE imports/delay imports and relevant dynamic loader requirements. Build a deterministic archive, reject malformed/colliding/unsafe names and verify fresh extraction. Move/copy source inputs to temporary private authoring root, cook, remove only that temporary copy, then launch the shipped runtime from an unrelated CWD with reduced PATH and no authoring resources. Verify every expected file digest before and after. Package mutable projects separately.
9. **Cross-platform**: Windows MSVC and Linux GCC and Clang CPU approvals; actual Vulkan/D3D12 hardware testing per claimed platform. Hosted Linux software presentation tests only validate surface path and pixel readback under software driver. Independent headless tests do not certify a clean retail GUI.
10. **Sign-off**: publish test identities, source revision, quantified results, fixture licenses, supported matrix, remaining gates and release labels. Mark only the declared milestone complete after all required gates pass. Format-wide claims require all required semantics; do not promote a bounded release candidate to whole-engine readiness.

## 4. Example evidence commands (current essential lane)

These commands exercise real entry points in the source checkout. They are an example, not commands required of every image/material adapter. Build output paths differ with Visual Studio multi-config vs Ninja; below use a single-config Release Ninja-style build. On Windows run from a configured x64 MSVC developer environment and set Vulkan headers to the project's validated SDK include path if discovery requires it.

```sh
cmake -S . -B build-cpu -DBLACK_ENGINE_CPU_ONLY=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-cpu --target black_asset_inspect black_character_cook black_character_player character_cook_tests character_editor_session_tests interchange_corpus_tests
ctest --test-dir build-cpu -R '^(character_cook|character_editor_session|interchange_corpus)$' --output-on-failure --no-tests=error
build-cpu/black_asset_inspect --parts tests/assets/interchange_corpus/khronos/Box/Box.gltf
build-cpu/black_asset_inspect --skin tests/assets/interchange_corpus/khronos/Fox/Fox.glb
build-cpu/black_character_cook cook tests/assets/interchange_corpus/khronos/Fox/Fox.glb fox.bchar --hz 120
build-cpu/black_character_cook inspect fox.bchar
build-cpu/black_character_player fox.bchar
python3 tests/interchange_corpus_manifest_tests.py
python3 tests/audit_windows_pe_dependencies_tests.py
python3 tests/archive_character_package_tests.py
python3 tools/verify_headless_release.py --player build-cpu/black_character_player --cook build-cpu/black_character_cook
```

```powershell
cmake -S . -B build-native -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build build-native --target black_skin_preview black_character_cook skin_scene_gpu_tests
$env:BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS='1'
$env:BLACK_ENGINE_D3D12_OFFLINE_SHADERS='1'
ctest --test-dir build-native -R 'skin_scene_gpu_(d3d12|vulkan)(_point|_crowd)?' --output-on-failure --timeout 300 --no-tests=error
python tools/audit_windows_pe_dependencies.py build-native/black_skin_preview.exe --vulkan --require-static-crt
python tools/package_character_demo.py --runtime build-native/black_skin_preview.exe --cook build-native/black_character_cook.exe --output package --hz 120 --require-static-crt
python tools/archive_character_package.py create package package.zip
python tools/archive_character_package.py extract package.zip fresh-package
python tools/verify_character_package.py fresh-package proof --backend both --isolated-environment --rig-editor
python tools/render_batch10_evidence.py proof cpu-gpu-comparison.jpg
```

All package/proof outputs must be new paths; do not delete the user's previous packages to get an apparently clean run. The native GPU tests use real physical Windows hardware; avoid overlapping heavy GPU cases and record thermals/driver. The capture montage is optional documentation-only Pillow, not a packaged dependency. Do not equate exact SHA-256 manifest bytes with a signature or security trust chain.

## 5. Acceptance checklist to copy for each new format or capability

- [ ] Scope contract and exact format/version / backend route documented.
- [ ] License and source revision verified; independent test copies are byte-exact.
- [ ] Source size, decoded dimensions, aggregate counts and arithmetic caps declared.
- [ ] Valid analytic fixtures and independent reference/exporter pass.
- [ ] Unknown required features and malformed dependencies fail with clear diagnostics.
- [ ] Multiple materials/parts/object IDs and transform/topology semantics preserved where supported.
- [ ] Correct color/normal/tangent/UV, texture dependency and image decode route.
- [ ] Animated rigs/morphs/curve samples match independent reference where supported.
- [ ] CPU source and cooked runtime deformation agree within measured tolerance; exact lanes tested at subframe boundaries.
- [ ] Native renderer CPU and GPU results independently verified on each claimed backend/profile.
- [ ] GPU resources are stable over multiple frames/actors; invalid input, resize, rebind and retirement recover.
- [ ] Existing engine fixtures and prior format behavior regressions preserved.
- [ ] Versioned deterministic cook/load; older versions still read or fail explicitly.
- [ ] Editor retains stable identity and unrelated data; meaningful actual visible edit/undo/save/reopen demonstrated if claimed.
- [ ] New package builds, audits, verifies manifest, extracts and runs without source or authoring-tool dependency.
- [ ] Windows local and hosted, Linux GCC and Clang local or hosted gate passed; physical GPU evidence per claimed platform.
- [ ] Published run/commit/test identifiers, quantitative evidence and known limitations; all required gates pass before changing milestone checkbox.

For an image-only format, skip skeletal or mesh criteria only with a written not-applicable explanation. Keep material color, decode, upload/sampling, alpha, mip behavior and packaged runtime evidence as relevant. For an optional bridge, label it a conversion route; do not pass it off as native.

## 6. Next format family handoff: texture ingress

Current PNG/JPEG decoder paths are established but their supported subsets are not an automatic completion of all PNG/JPEG variants or the whole texture family. Baseline PNG/JPEG inventories first; then add remaining selected LDR/HDR/container formats using a common image descriptor/channels/encoding contract. Prioritize image decoding separate from GPU texture containers. Lossless formats compare exact channel values; lossy codecs compare known color/tolerance and dimensions; HDR tests must retain values above one without LDR clamp. Document embedded vs external texture routing, mip semantics, alpha and normal-map color spaces. A decoder alone is not texture sampling qualification.

Future GLTF extensions, FBX DQ/cache, OBJ freeform, USD/Blender/Alembic bridge, GPU compression and CAD need their own declared contracts. Preserve source/authoring identity and package independence; use the same release ladder. See [98 selected entry roadmap](../docs/BLACK_ASSET_PIPELINE_ROADMAP.md) and [platform matrix](../docs/PLATFORM_BUILD.md).

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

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

## Scene interchange Batch 20 (2026-12-23)

Batch 20 qualifies inherited USD classicLinear joint palettes, indices, weights, affine geometry binds and skinning method, including split providers, shared constant influence rows, local overrides, preserved hard-edge normals and mapped eight-weight rigs. Windows and strict WSL pass 40 inherited owner checks, 1528 authored point influence rows, 112 native pose samples, 24 edits, 116,688 native triangle corners, 64 baked samples and 54,912 exact decoded cache/GLB corners. 80 transactional rejection cases and eight actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07); direct-to-inherited registry reimport retains cooked hash and overlay but records distinct source revisions, failed reimport retains active, rollback plays source-free. This closes the bounded skin attribute gate, not universal format support; indexed influences, DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 20 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md).

## Scene interchange Batch 21 (2026-12-23)

Batch 21 qualifies indexed USD classicLinear joint-index/weight row primvars and inherited morph-only animation, including independent inherited tables, shared constant influences, mixed indexed/unindexed streams, nearest override and independent logical morph controls. Windows and strict WSL pass 28 indexed attribute accesses, 3718 authored row indices, 12 morph-only animation target checks, 246 native pose samples, 108 edits, 241,848 native corners, 150 baked samples and 102,744 exact decoded cache/GLB corners. 116 transactional rejection cases and sixteen actual Vulkan/D3D12 runs pass (max CPU/GPU difference 2.38419e-07). Direct/expanded-to-indexed/inherited registry reimport retains cooked hash/overlay while recording distinct source revisions; invalid index reimport and source-free rollback pass. This closes the bounded indexed influence/morph-only gate, not universal format support; DQS, additional source semantics, strict Windows, physical Linux GPU and release gates remain. BAP-F004/F005/F006 remain unchecked. [Batch 21 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md).

## Scene interchange Batch 22 (2026-12-23)

Batch 22 qualifies native rigid DQS (CPU, actual Vulkan/D3D12 GPU plus resident PBR) and explicit positive-affine SDK DQS baked caches, with per-mesh policy and version-6 cooked assets; prior LBS bytes preserved. Deterministic heaviest-joint hemisphere sign masks resolve near-180-degree GPU precision ambiguity. Across Windows and strict WSL 102 native poses, 12 signed edits, 8,208 native corners and 6,048 exact cache/GLB corners pass; 24 malformed inputs reject. Six native and four baked GPU rendering runs pass; max CPU/GPU component error 2.68221e-07. Cross-platform numeric equivalence verified rather than byte identity. Native nonrigid DQS and broader production gates still open; use explicit SDK bake for nonrigid DQS. [Batch 22 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md).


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
