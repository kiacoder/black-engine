# Black Engine essential-interchange corpus

This bounded regression corpus supplements original analytic fixtures with independently authored and independently exported models. It is not a comprehensive specification certification suite.

## Licensed upstream assets (unmodified, 35,758 bytes payload)

Both models are from [Khronos glTF-Sample-Assets](https://github.com/KhronosGroup/glTF-Sample-Assets) at pinned upstream commit `6927e3f720516e33929f0361d564a2c075f4b3d2`. [The manifest](khronos/MANIFEST.json) records the exact source URL, byte length, SHA-256, license and author for every file. The copies are unchanged.

- [Box](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/Box), copyright 2017 Cesium, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The GLB and separate JSON/glTF + BIN exports are included with attribution. Source [legal notice](https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/Box/README.md).
- [TextureTransformTest](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/TextureTransformTest), copyright 2018 Microsoft, [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). Includes the model, geometry buffer and five original PNG images. Source [legal notice](https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/6927e3f720516e33929f0361d564a2c075f4b3d2/Models/TextureTransformTest/README.md).

The importer test checks six upstream texture-transform cases (offset U/V/both, rotation, scale, and combined TRS) against source-buffer UV coordinates, independently applying the documented affine formula to 48 scalar UV outputs. Reference: [Khronos KHR_texture_transform normative extension](https://github.com/KhronosGroup/glTF/tree/main/extensions/2.0/Khronos/KHR_texture_transform). This is an analytic UV equivalence check, not a claim that the engine matches the upstream sampler's filtering or visual screenshot pixel for pixel.

## Independent exporter fixture corpus already in the repository

The original Black Engine [Blender panel authoring/export script](../interchange_parts/export_fixture.py) generates `panels.glb`, `panels.gltf` with `panels.bin`, `panels.fbx`, and `panels.obj` with `panels.mtl` through Blender's actual exporters. These are author-created test shapes, not downloaded art. All selected extensions are represented: 3 material parts, 4 triangles per geometry export and 3 named MTL materials. Existing asset_import tests additionally check matched world bounds, normals, and UV stream presence. The independent Blender textured FBX skin/morph [fixture and reference generator](../interchange_fbx_skin_fidelity/export_fixture.py) covers the rigged lane, while the [mirrored normal-map OBJ/MTL](../interchange_obj_mtl/mirrored_normals.obj) covers a separate tangent/texture/poly material edge case.

The corpus's scope is static interoperable asset fidelity plus targeted rig/morph regressions. It deliberately does not certify every glTF extension, arbitrary FBX deformer, legacy MTL shading effect, nonpolygon Wavefront geometry or general production renderer parity. Unsupported inputs must fail or report their specific bounded limitation; importing successfully is not equivalent to full round-trip editing support.
