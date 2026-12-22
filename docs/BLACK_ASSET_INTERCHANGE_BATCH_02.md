# Essential 3D interchange - Batch 2 (2026-12-22)

**Status: broader static CPU import and native Scene acceptance. Not full format support.** The owner explicitly requires full feature coverage, not just listing file extensions. This is the second implementation step. The previous [Batch 1](BLACK_ASSET_INTERCHANGE_BATCH_01.md) remains the original evidence, and its Clang correction passed both hosted workflows before this batch began.

## New common API and user entry points

- `black::ImportStaticAssetParts(path, parts, error)` returns a transactional vector of `ImportedStaticPart`. Each part contains a name and a valid indexed CPU `MeshData` with its own immutable material. GLB/glTF/FBX scene transforms are baked into world space; parent/child hierarchy and animation are not yet retained in editable form. OBJ is split by material, not by authored object hierarchy.
- `black_asset_inspect --parts <mesh-file>` reports part names, vertex/triangle counts and material-bearing parts. Legacy single-mesh API and CLI remain available; use the parts entry point for multi-mesh input.
- `black::ImportMtlLibrary(path, slots, error)` and `black_asset_inspect --materials <library.mtl>` now support standalone MTL material libraries, without OBJ or UV geometry. Authored material declaration order is retained. The geometry API still correctly rejects a standalone MTL as a mesh.
- All parts are validated before publication. Common limits: 4096 parts and 12 million aggregate vertices/indices, with tighter per-adapter decode limits. No GPU or platform graphics API dependency in CPU parsing. The actual Windows native `Scene::Add` path accepted the three material-bearing parts for all four geometry formats; this is CPU runtime ownership validation, not a rendered image, physical GPU test, or Linux full Scene parity.

## Implemented this batch

| Format | Newly implemented and tested | Important unfinished coverage |
| --- | --- | --- |
| GLB 2.0 | Multiple meshes, primitives, node instances and selected scene; TRS and matrix world transforms, inverse-transpose normals, mirrored winding; non-indexed triangles converted to indexed streams; up to 256 separately bounded buffers (embedded first BIN/local/base64); normalized U8/U16 UV0; PNG buffer view, local and data URI images | All scene metadata/retained hierarchy, animation/skin/morph, sparse accessors, additional attribute channels and primitive modes, JPEG, extension-specific materials and compression |
| glTF 2.0 | Same scene and material partitions; independently bounded local/data buffers and views, PNG images, normalized U8/U16 UV0, non-indexed triangles and baked TRS/matrix transforms | Same core/extension gaps as GLB; full editable scene, save/reimport/cook and rendering gates |
| FBX (binary/ASCII) | Multiple mesh nodes/instances and per-face material partitions, world transforms, Y-up meters, mirrored winding/normal correction; single UV0 base-color PNG per material, embedded or root-contained local file; parsed material reuse | Editable nodes, skeletal animation, blend shapes, caches, additional channels/maps, JPEG and other image types, nonidentity UV transforms, layered/procedural materials, exporter/version qualification |
| OBJ | Concave simple polygon ear clipping, deterministic convex fan and winding, degenerate/self-intersecting polygons fail; split material mesh parts; mtllib lists and quoted/escaped paths | Authored object/group/smoothing semantics, vertex-color conventions, freeform curves/surfaces, alternate attribute conventions, exporter parity, editability and rendering |
| MTL | Standalone library, material declaration order, root-contained dependencies, PNG map_Kd/Ke/Pr/Pm/d, optional -clamp and scalar factors, sRGB diffuse/emission plus linear metallic/roughness channel packing and opacity | Normal/bump/specular/displacement, texture transforms/options and unsupported legacy shading semantics; full classic/PBR mapping and render appearance |

The parts API remains static: skinning, animation, morphs, advanced scene and material features are not silently advertised as supported. glTF static scene import rejects skin/animation features, FBX static import does not load animation curves and rejects deformers. OBJ's legacy lane retains older ignored-directive behavior; the new standalone MTL lane explicitly rejects unsupported texture operations. PNG support remains limited to the engine's first-party supported PNG subset. MTL packed pairs must have compatible dimensions and wrap, avoiding incorrect silent texture resampling.

## Reproducible evidence

Original fixtures in `tests/assets/interchange_parts` are generated in Blender 5.2.2 LTS. `export_fixture.py` creates a two-material panel and a second translated, rotated, nonuniformly scaled panel. The four exported geometry files yield:

- 3 separate material-bearing mesh parts across GLB, glTF, OBJ and FBX.
- 10 partitioned vertices in each format, 4 indexed triangles, complete normals and UV0.
- World bounds from (0,0,-4) to (4,0,0); all face normals point +Y. The common test checks all of these but does not equate geometry or texture counts to rendered pixel equivalence.
- All three standalone panel MTL materials load independently, without a mesh.
- `texture_fixture.py` produces a 2 x 1 red/green PNG and a Blender FBX with local or embedded references. The regression checks exact RGBA. Checked-in binary references have machine-specific absolute paths replaced with neutral same-length fixture placeholders, with relative asset paths preserved; the sanitized binaries were tested.
- `mirror_fixture.py` makes linked geometry with a negative scale instance. FBX regression checks both geometric winding and +Y normals; glTF tests cover mirrored winding and inverse-transpose normals, scene selection, matrix/TRS, cycle/singular transform and late failure rollback.
- glTF multi-buffer regressions exercise independently aligned odd-length buffers, normalized U8/U16 UVs, local+embedded+data buffer combinations and invalid indices, bounds or escaping paths; GLB local and data URI PNG image regressions preserve output on traversal failure.
- OBJ/MTL regressions cover concave geometry, invalid polygons, map channels, root containment and standalone library ordering/rollback.

### Build and verification

```sh
cmake -S . -B build-assets -DBLACK_ENGINE_CPU_ONLY=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-assets --config Release --target black_asset_inspect asset_import_tests obj_mtl_import_tests fbx_import_tests gltf_import_tests png_image_tests
ctest --test-dir build-assets -C Release -R '^(asset_import_interchange|asset_inspect_obj|asset_inspect_parts|asset_inspect_materials|asset_inspect_unsupported|obj_mtl_import|fbx_import|gltf_import|png_image)$' --output-on-failure
```

Local Windows MSVC 19.44/Ninja: nine portable CTest cases and two native CPU cases (existing mesh OBJ/LOD and new Scene acceptance). Ubuntu WSL GCC 15.2: portable sources with warnings as errors; same fixture and CLI tests. Hosted Windows/GCC/Clang validation is separate. This report does not claim GPU pixel parity or full runtime/cook support.

## Full coverage completion checklist

A file extension is not a feature-completeness metric. Qualify per format and per semantic feature, with explicit support tiers and unsupported-feature diagnostics. The following remaining gates stay open:

| Workstream | Concrete release evidence |
| --- | --- |
| Canonical editable scene | Unique IDs; node graph and instance references, local transforms and units; scene names/defaults; camera/light metadata; consistent nonuniform/negative transforms. Save/reopen edits without flattening away hierarchy. |
| Core glTF accessors and geometry | Sparse accessors (including no base bufferView), normalized weights/colors, joint indices and additional UVs, nontriangle primitive modes and extension-defined quantization; valid and invalid Khronos sample fixtures; vertex streams and index parity. |
| Texture codec coverage | Bounded baseline/progressive JPEG decoder with reproducible offline Windows/Linux build, PNG bit-depth/interlace expansion and correct color/alpha interpretation; material dependency manager. Prefer maintained [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo/releases) over an unreviewed generic image decoder; pin version/license and enforce header dimensions, decoded byte/scan budgets. JPEG is not implemented here. |
| Full material representation | Preserve multiple UV sets and texture transforms, semantic samplers, normal/tangent generation, occlusion, emission/alpha, PBR extensions, FBX material mapping and classic MTL lighting and map options; render known swatches and verify no silent approximation. |
| Animation and deformers | Canonical skeleton/inverse binds, joint weights, hierarchy evaluation, animation clips and sampling (linear/step/cubic), FBX curve interpolation and blend shapes/morph targets; CPU and GPU skinning comparisons, pose/time fixture and save/reopen. |
| FBX variants | Explicit ASCII/binary version matrix and exporter fixture corpus (Blender, Maya/Max where authorized); local/embedded images, layered materials, texture UV mapping, pivots, custom properties, hierarchy, animation and deformer paths. Proprietary unsupported variants must not be marketed as universal. |
| OBJ/MTL completeness | Group/object and smoothing semantics, normals generation, vertex color convention, lines/points/freeform surfaces/curves and tessellation, warning/error diagnostics for unsupported directives, common MTL map options and shading conversions. |
| Scene import to play | Native editor preview, editable materials and transforms, undo/redo, asset cache/cook/reimport with stable identities and offline packaged scene; validate Vulkan on Windows/Linux and other native backends separately. |
| Security/robustness | Corpus fuzzing, ASan/UBSan, in-process caps plus isolated worker/cancel/timeout, canonical/open race hardening; valid malformed fixture outcomes, CPU/memory budget. |

Core glTF 2.0 and commonly used extensions need distinct qualification; vendor-proprietary files and undocumented exporter behavior require a version/feature support matrix rather than an unbounded all FBX claim. The five extensions and overlapping MTL/glTF material roadmap rows remain open for full coverage.

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
