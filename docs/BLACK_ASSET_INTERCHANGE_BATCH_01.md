# Essential static 3D interchange - Batch 1 (2026-12-22)

This is the first executable **CPU import slice** of BAP-F001, F002, F003 and the overlapping F095 material item. It is not complete glTF/FBX/OBJ interchange, and does not qualify the editor, full material rendering, save/reimport, asset cooking or GPU paths. All 98 selections remain on the roadmap.

## Entry point

- C++: `black::ImportStaticAsset(path, mesh, error)` in `engine/asset_import.h`; it routes case-insensitive GLB, glTF, OBJ and FBX extensions and returns a structured outcome. The result also carries OBJ first-use material slots. In failure, the previously supplied mesh is left unchanged.
- CLI: `black_asset_inspect <source mesh file>`. It prints the actual imported vertex, index/triangle, normal, UV and material counts; it exits nonzero on invalid/unsupported assets. MTL is not a mesh file: put it beside/referenced from an OBJ using `mtllib`.
- CPU-only portable build:
  ```sh
  cmake -S . -B build-assets -DBLACK_ENGINE_CPU_ONLY=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
  cmake --build build-assets --config Release --target black_asset_inspect asset_import_tests obj_mtl_import_tests fbx_import_tests gltf_import_tests png_image_tests
  ctest --test-dir build-assets -C Release -R '^(asset_import_interchange|asset_inspect_obj|asset_inspect_unsupported|obj_mtl_import|fbx_import|gltf_import|png_image)$' --output-on-failure
  ```
  Use the actual build's executable path; on Windows multi-config generators it is under Release. Both Windows and Linux compile the same CPU import targets through `cmake/BlackAssetImport.cmake`. No GPU SDK or Autodesk installation is required for this slice.

## Implemented format contracts

| Format | Accepted static subset | Explicit remaining work |
| --- | --- | --- |
| GLB 2.0 | Existing binary single-mesh, single indexed TRIANGLES primitive, optional float normals/tangents/UV0 and supported PBR material inputs; embedded PNG buffer views | Multiple meshes/primitives/materials, hierarchy/scene transforms, skinning, animation, morphs, sparse/normalized accessors, additional compression/extensions, JPEG |
| glTF 2.0 JSON | Same import core, one local relative BIN or supported base64 data URI, PNG through bufferView, local URI or PNG data URI; percent-decoded relative dependencies | Same geometry/scene/PBR limits; multiple buffers, JPEG and broad texture coverage; paths with non-ASCII source filenames on Linux not qualified |
| OBJ / MTL | Positions, normals, UVs, positive/relative indices, convex polygon fan triangulation; `usemtl` and local `mtllib` resolution, Kd/Ke/Pr/Pm/Ns/d/Tr and PNG map_Kd with optional -clamp. Single resolved material populates MeshData.material; multiple slots retained in the CPU result table and triangle IDs | Concave polygon triangulation, full MTL authoring semantics and texture options/other image types, renderer material splitting, general scene and animation. Unknown legacy MTL fields are ignored. |
| FBX (binary and ASCII) | Pinned ufbx 0.23.1 parser embedded in build. One polygon mesh with one instance, triangulated, world transform baked to right-handed Y-up meters, existing or generated normals and first UV set; one untextured scalar/color PBR material | Multiple meshes/instances/materials, skin/morph/cache deformers, animation (not loaded), external/embedded textures, full node hierarchy, editor round-trip, extra attribute channels. Legacy material conversion is approximate. |

The CPU representations remain subject to the MeshData static triangle contract. OBJ and FBX material/color conversion is not a guarantee of matching final appearance. There is no claim of general animated FBX import, complete material tables at render time, or a full scene importer.

## Input boundaries

- GLB container limit 128 MiB; glTF JSON 8 MiB, one buffer at most 128 MiB and URI PNG limit 16 MiB. Relative local data is resolved within the asset's canonical parent, rejecting traversal, remote schemes and malformed base64. Existing PNG decoder validates its supported 8-bit noninterlaced subset.
- OBJ geometry input 64 MiB, MTL 2 MiB each, encoded PNG 32 MiB, aggregate decoded textures further bounded; practical geometry/material/line caps. Relative dependencies must remain under the asset root; unsafe Windows device names and paths are refused.
- FBX file 128 MiB, parser temporary and result allocations each capped at 256 MiB, node depth 128, at most 3 million mesh corner indices and 4096 corners per polygon; external-file loads disabled. Reject invalid indices, empty/point/line faces, unsupported deformers/textures, multiple instances/materials, invalid transforms and nonfinite streams.
- These are in-process bounded parsing paths, not a fully isolated hostile-file worker; fuzzing, cancellation, path race hardening and aggregate policy are later BAP-C03 work. Do not equate bounds with an unlimited or security-certified parser.

## Test evidence

The checked-in `tests/assets/interchange_quad` fixture was exported from an original simple 2 x 1 m Blender quad (Blender 5.2.2 LTS) via the adjacent `export_fixture.py`. Each geometry format imported **4 vertices, 2 triangles, 4 normals, 4 UVs, 2 material IDs and one mesh material**. OBJ additionally retained its MTL slot. The common test checks measured bounds from (0,0,-1) to (2,0,0), up-facing normals, aligned streams and rejection of a standalone MTL without mutation. The same geometry is compared across formats, not merely successful parsing. The hand-authored ASCII FBX triangle checks missing-normal generation, and a binary Blender FBX verifies geometry plus material; a mismatched input cannot replace the last valid mesh.

- Windows: MSVC 19.44, CMake/Ninja Release portable build, **7/7 CTest** passed, including original GLB and PNG regression suites, new OBJ/MTL and FBX tests, real Blender interchange test, and CLI accept/reject cases. The pre-existing full native Windows mesh OBJ/LOD regression also passed (1/1), for eight Windows CTest cases overall. MSVC 19.52 on this machine had an internal compiler error in a standard-library header in isolated OBJ compilation; 19.44 passed.
- Ubuntu WSL2: GCC 15.2, C++23 with -Wall -Wextra -Wpedantic -Werror for first-party import code, same adapters with pinned C99 parser; GLB/glTF, OBJ/MTL, FBX and cross-format tests passed with all four CLI imports.
- Full editor view, UV-orientation visual comparison, material-appearance parity, native GPU render/presentation, scene save/reopen, offline cooked launch and GCC/Clang hosted CI for this exact revision remain separate gates. Neither engine-wide GPU nor full release readiness follows from these checks.

## Cross-compiler correction (2026-12-22)

The first hosted CI run passed Windows and Linux GCC, but Clang 18/libstdc++ 14 rejected a recursive `std::pair` in the internal JSON parser. The parser now stores complete named members in its recursive vector and defines special members only after the member type is complete. Public import APIs, accepted JSON semantics, depth bounds and duplicate-key rejection are unchanged. Added nested object/array and nested duplicate-key regressions for both GLB and textual glTF. The corrected code passed all seven local Windows CTest cases and the Ubuntu GCC importer/CLI suite; the corrected revision passed [hosted Windows](https://github.com/kiacoder/black-engine/actions/runs/51031760337) and [hosted Linux GCC and Clang](https://github.com/kiacoder/black-engine/actions/runs/51031759913), including Linux Vulkan software WSI smoke. See [Batch 2](BLACK_ASSET_INTERCHANGE_BATCH_02.md) for subsequent support expansion.

Initial evidence: [Windows pass](https://github.com/kiacoder/black-engine/actions/runs/51029603647) and [Linux GCC pass / Clang compile failure](https://github.com/kiacoder/black-engine/actions/runs/51029603255).

## References and provenance

- [Khronos glTF 2.0 specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html)
- [Wavefront MTL historical documentation](https://www.loc.gov/preservation/digital/formats/fdd/fdd000508.shtml)
- [ufbx loading and normalizing axes/units](https://ufbx.github.io/getting-started/)
- [ufbx mesh triangulation reference](https://ufbx.github.io/elements/meshes/)
- [Vendored ufbx version, upstream license and hashes](../engine/third_party/ufbx/README.md)
- [Full pipeline roadmap](BLACK_ASSET_PIPELINE_ROADMAP.md), [platform support](PLATFORM_BUILD.md), [v1 gates](BLACK_ENGINE_V1_RELEASE_GATES.md).

## Native interchange lessons and reusable qualification (2026-12-22)

This report preserves the historical stage and the exact evidence obtained at that time. The later Batch 10 results and owner-approved native support completion supersede early planned gates only where explicitly verified; do not reinterpret historical unsupported features or test counts as current claims. The retrospective records the chronology, compiler failures, renderer bugs and resulting reusable regressions.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)
