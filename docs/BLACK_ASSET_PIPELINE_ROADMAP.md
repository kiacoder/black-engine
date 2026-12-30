# Black Asset Pipeline: Universal Asset Import and Export Roadmap

**Roadmap consolidation (2026-12-30):** [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) is the unified development task inventory. This document retains detailed scope, original IDs and dated evidence; reconcile task status in the Forge. [Bug Towers](PUBLIC_ISSUES.md) remains separate.

**Owner selected all 98 checklist entries on 2026-12-22 for future development.** This is a roadmap, not a feature claim. The [December 22 milestone](#essential-native-import-milestone-complete-2026-12-22) covers specific profiles. Use the [coverage checklist](BLACK_ASSET_INTERCHANGE_BATCH_02.md#full-coverage-completion-checklist) for broader requirements. Overlapping items (such as PLY for meshes and scans, MTL for geometry and materials, TIFF for images and terrain) intentionally cover different semantics. Four GPU compression/fallback entries are capabilities rather than extensions. Do not silently add these counts to historical roadmap totals.

**Expanded on 2026-12-30: 243 roadmap entries** (original 98 + 82 additional import/ingestion + 63 export/delivery). Jump to the [new import profiles](#expanded-interchange-roadmap-2026-12-30) or [export plan](#export-and-delivery-roadmap-2026-12-30). These counts measure checklist work, not unique extensions or current support.

For subsequent results and limits, see the [dated scene interchange evidence](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md#scene-interchange-batch-4-2026-12-22) and [reports by batch](../wiki/Scene-Interchange-Production-Gates.md#evidence-by-batch).

## Native importer evidence

The [dispatch API](../engine/asset_import.h) treats MTL as a dependency of OBJ. For geometry, start with the [glTF](../engine/gltf_import.h), [FBX](../engine/fbx_import.h) and [OBJ](../engine/mesh_obj_import.h) readers. The [import tests](../tests/asset_import_tests.cpp) exercise supported inputs. A successful static import alone says nothing about animation, cooking or editor fidelity.

| Batch | Scope tested |
| ---: | --- |
| 1 | [Static CPU import and CLI](BLACK_ASSET_INTERCHANGE_BATCH_01.md) |
| 2 | [Multiple parts and material libraries](BLACK_ASSET_INTERCHANGE_BATCH_02.md) |
| 3 | [Sparse accessors, textures and FBX motion](BLACK_ASSET_INTERCHANGE_BATCH_03.md) |
| 4 | [glTF transform animation](BLACK_ASSET_INTERCHANGE_BATCH_04.md) |
| 5 | [glTF CPU skinning](BLACK_ASSET_INTERCHANGE_BATCH_05.md) |
| 6 | [FBX rigs and GPU skinning](BLACK_ASSET_INTERCHANGE_BATCH_06.md) |
| 7 | [Resident animation and morphs](BLACK_ASSET_INTERCHANGE_BATCH_07.md) |
| 8 | [Scene PBR animation](BLACK_ASSET_INTERCHANGE_BATCH_08.md) |
| 9 | [Cooked runtime qualification](BLACK_ASSET_INTERCHANGE_BATCH_09.md) |
| 10 | [Editor and package qualification](BLACK_ASSET_INTERCHANGE_BATCH_10.md) |

## Foundations

| ID | Engineering task | Acceptance evidence |
| --- | --- | --- |
| BAP-C01 | Versioned format registry and adapters | Header/signature and capability probing; explicit format, supported subset and route (direct, optional bridge, unavailable). |
| BAP-C02 | Shared semantic asset representation | Stable asset/object IDs, unit scale, axes, hierarchy, transforms, streams, materials, texture dependencies, skeletons and animation; explicit dropped-data diagnostics. |
| BAP-C03 | Bounded import worker | Project-contained dependency paths, size/depth limits, checked arithmetic, cancellation and timeout, malformed-file tests; no execution of embedded scripts; preserve last good result on error. |
| BAP-C04 | Mesh and animation normalization | Winding, normals, tangents, UVs, indices, rigging, morphs, animation timebase and interpolation; known-scale and axis fixtures. |
| BAP-C05 | Texture/material pipeline | Correct linear/sRGB, HDR, alpha, normal conventions, packed channels, mipmaps, arrays/cubes, UDIM, CPU decode/transcode fallback where supported. |
| BAP-C06 | Import/cook/reimport transaction | Source hashes and options, stable IDs, atomic staging, undo/redo, save/reopen, deterministic fixture output and fresh packaged launch without authoring tools. |
| BAP-C07 | Cross-platform qualification | MSVC Windows and GCC/Clang Linux CPU fixtures; Vulkan native GPU upload/render checks separately on each OS, Windows-specific backends independently; software Vulkan is not physical hardware qualification. |
| BAP-C08 | AI/editor/BlackBridge API | Same validated operations for humans and AI; structured preview, diagnostic, diff, cancel and commit. |
| BAP-C09 | Licensed optional conversions | Pin libraries and versions, review licenses and SDK OS availability; no proprietary app/SDK purchase commitment. Do not claim native support for conversion-only paths. |
| BAP-C10 | Performance and regression record | Cold/warm import time, peak memory, source/cooked bytes, malformed inputs, fixture revisions and supported features per platform. |

## Delivery milestones

- **M0:** establish shared foundations (BAP-C01–C10 are shared work, staged as needed).
- **M1:** game-ready GLB/glTF, OBJ/MTL and FBX; essential LDR/HDR and GPU texture targets; prove a three-prop editable scene, save/reopen and cook. Do not make all 98 items v1 blockers.
- **M2:** scene and animation: Blender bridge, USD, Alembic, motion capture and humanoid assets; editable hierarchy and baseline materials.
- **M3:** legacy and wider texture/interchange formats; test each subset and optional layered source conversions.
- **M4:** professional artist apps and CAD; use authorized SDKs/tool bridges as available, measure tessellation and unit/assembly fidelity. No promise of identical app-native procedural graphs.
- **M5:** scans, terrain, voxels, volumes, splats, advanced shaders/material systems; distinguish specialized renderers and data representations.
- Release only a per-format, per-version, per-platform qualified subset: parse, visual preview, editability and cooked runtime are distinct gates.

## Selected inventory

All 98 entries remain selected. Checked BAP-F001--F003 denote completion of the verified native importer/runtime milestone, not universal format-spec or all-platform sign-off. Unchecked rows remain future work; overlapping advanced material qualifications F095/F098 remain separate. See the [completion record](#essential-native-import-milestone-complete-2026-12-22).

## 1. Essential 3D interchange (highest priority)
- [x] **BAP-F001 / M1** — glTF 2.0 — .glb, .gltf - **COMPLETE - verified native support (glTF core supported static/rig/morph, exact supported curves, cooked runtime). Advanced extensions and physical Linux graphics remain separate gates.**
- [x] **BAP-F002 / M1** — Autodesk FBX — .fbx - **COMPLETE - verified native support (supported rigid/skin/morph/texture, event-aware cooking and PBR). Unsupported deformers and general FBX curve fidelity remain separate gates.**
- [x] **BAP-F003 / M1** — Wavefront geometry and materials — .obj, .mtl - **COMPLETE - verified native support (polygon geometry, material partitions, supported maps/shared UV transforms, offline runtime). Advanced/free-form semantics remain separate gates.**
- [ ] **BAP-F004 / M2** — OpenUSD — .usd, .usda, .usdc, .usdz - **Bounded profile qualified through Batch 27; universal production open: four pinned SDK container routes, bounded local composition/PBR/UV graphs, strict closed USDZ on Linux, native editable mapped/indexed classicLinear and rigid DQS skeletons, linked logical morphs and transform animation, explicit affine DQS SDK bake, source-free CPU and physical Windows Vulkan/D3D12, registry/reimport/rollback. General shader graphs/composition and additional semantics, strict Windows, physical Linux GPU and independent release/performance qualification remain.**
- [ ] **BAP-F005 / M2** — Blender — .blend - **Bounded profile qualified through Batch 27; universal production open: trusted pinned Blender 5.2.2 LTS/5.3.0 external authoring conversion (not a native .blend parser), raw/compressed, evaluated supported modifiers/rigs and relative shape-key animation, mixed skeletal+morph cooked playback, registry/reimport. Full strict source isolation, arbitrary scenes/modifiers/NLA and independent platform/editor breadth remain.**
- [ ] **BAP-F006 / M2** — Alembic animation / geometry cache — .abc - **Bounded profile qualified through Batch 27; universal production open: native optional Ogawa SDK 1.8.13, animated polygon topology/visibility, local acyclic instance hierarchy, streaming read and strict Linux cook, transactional reimport and source-free Windows Vulkan/D3D12 and Linux CPU playback. Genuine upstream HDF5 archives explicitly refused; additional schemas, streaming writer, strict Windows and physical Linux GPU remain.**
- [ ] **BAP-F007 / M3** — COLLADA — .dae
- [ ] **BAP-F008 / M3** — Polygon meshes and scans — .ply
- [ ] **BAP-F009 / M3** — Stereolithography — .stl
- [ ] **BAP-F010 / M3** — Legacy 3D Studio — .3ds
- [ ] **BAP-F011 / M3** — Modern 3D printing — .3mf
- [ ] **BAP-F012 / M3** — X3D and VRML — .x3d, .x3dv, .wrl
- [ ] **BAP-F013 / M3** — Object File Format — .off
- [ ] **BAP-F014 / M3** — OpenGEX — .ogex

## 2. Professional artist source formats
- [ ] **BAP-F015 / M4** — Autodesk Maya — .ma, .mb
- [ ] **BAP-F016 / M4** — Autodesk 3ds Max — .max
- [ ] **BAP-F017 / M4** — Cinema 4D — .c4d
- [ ] **BAP-F018 / M4** — Houdini — .hip, .hiplc, .hipnc
- [ ] **BAP-F019 / M4** — LightWave — .lwo, .lws
- [ ] **BAP-F020 / M4** — Modo — .lxo
- [ ] **BAP-F021 / M4** — ZBrush — .zpr, .ztl
- [ ] **BAP-F022 / M4** — SketchUp — .skp
- [ ] **BAP-F023 / M4** — Rhino — .3dm

## 3. Game assets and animation
- [ ] **BAP-F024 / M2** — BVH motion capture — .bvh
- [ ] **BAP-F025 / M2** — Acclaim motion capture — .amc, .asf
- [ ] **BAP-F026 / M3** — Inter-Quake Model — .iqm
- [ ] **BAP-F027 / M3** — Quake/Doom legacy models and animations — .md2, .md3, .md5mesh, .md5anim
- [ ] **BAP-F028 / M3** — Valve workflows — .smd, .dmx
- [ ] **BAP-F029 / M3** — DirectX legacy meshes — .x
- [ ] **BAP-F030 / M3** — OGRE — .mesh, .mesh.xml
- [ ] **BAP-F031 / M3** — MilkShape 3D — .ms3d
- [ ] **BAP-F032 / M3** — Blitz3D — .b3d
- [ ] **BAP-F033 / M3** — MikuMikuDance models and animation — .pmx, .pmd, .vmd
- [ ] **BAP-F034 / M2** — VRM humanoid avatars (glTF-based) — .vrm

## 4. CAD, architecture and engineering
- [ ] **BAP-F035 / M4** — STEP — .step, .stp
- [ ] **BAP-F036 / M4** — IGES — .iges, .igs
- [ ] **BAP-F037 / M4** — AutoCAD DWG/DXF — .dwg, .dxf
- [ ] **BAP-F038 / M4** — Industry Foundation Classes (IFC) — .ifc
- [ ] **BAP-F039 / M4** — ACIS — .sat, .sab
- [ ] **BAP-F040 / M4** — Parasolid — .x_t, .x_b
- [ ] **BAP-F041 / M4** — SolidWorks — .sldprt, .sldasm
- [ ] **BAP-F042 / M4** — Inventor — .ipt, .iam
- [ ] **BAP-F043 / M4** — Revit — .rvt, .rfa
- [ ] **BAP-F044 / M4** — CATIA — .CATPart, .CATProduct
- [ ] **BAP-F045 / M4** — FreeCAD — .FCStd
- [ ] **BAP-F046 / M4** — BREP — .brep
- [ ] **BAP-F047 / M4** — JT — .jt
- [ ] **BAP-F048 / M4** — AMF — .amf

## 5. Scanning, terrain and advanced geometry
- [ ] **BAP-F049 / M5** — LiDAR — .las, .laz
- [ ] **BAP-F050 / M5** — Laser scans — .e57
- [ ] **BAP-F051 / M5** — Point clouds — .pcd
- [ ] **BAP-F052 / M5** — Point data — .xyz, .pts
- [ ] **BAP-F053 / M5** — Polygon / point cloud / Gaussian splat PLY (specific schemas) — .ply
- [ ] **BAP-F054 / M5** — Gaussian splats (explicit format variants) — .splat
- [ ] **BAP-F055 / M5** — Sparse volumetric data — .vdb
- [ ] **BAP-F056 / M5** — Voxel models — .vox
- [ ] **BAP-F057 / M5** — Digital elevation data — .dem, .hgt
- [ ] **BAP-F058 / M5** — GeoTIFF terrain imagery where georeferencing is present — .tif, .tiff

## 6. Standard texture and image formats
- [ ] **BAP-F059 / M1** — PNG — .png
- [ ] **BAP-F060 / M1** — JPEG — .jpg, .jpeg
- [ ] **BAP-F061 / M1** — WebP — .webp
- [ ] **BAP-F062 / M1** — Targa — .tga
- [ ] **BAP-F063 / M3** — Bitmap — .bmp
- [ ] **BAP-F064 / M1** — TIFF — .tif, .tiff
- [ ] **BAP-F065 / M3** — AVIF — .avif
- [ ] **BAP-F066 / M3** — HEIF — .heif, .heic
- [ ] **BAP-F067 / M3** — GIF — .gif
- [ ] **BAP-F068 / M3** — JPEG 2000 — .jp2, .j2k
- [ ] **BAP-F069 / M3** — JPEG XL — .jxl
- [ ] **BAP-F070 / M3** — Netpbm — .ppm, .pgm, .pbm, .pnm
- [ ] **BAP-F071 / M3** — OpenRaster — .ora
- [ ] **BAP-F072 / M3** — Photoshop — .psd, .psb
- [ ] **BAP-F073 / M3** — Krita — .kra
- [ ] **BAP-F074 / M3** — GIMP — .xcf
- [ ] **BAP-F075 / M3** — Aseprite — .ase, .aseprite
- [ ] **BAP-F076 / M3** — SVG vector assets — .svg (rasterize or use the vector system)

## 7. GPU-ready textures and HDR
- [ ] **BAP-F077 / M1** — DDS — .dds (compressed textures, mipmaps, arrays, cubemaps)
- [ ] **BAP-F078 / M1** — KTX and KTX2 — .ktx, .ktx2 (cross-platform GPU texture containers)
- [ ] **BAP-F079 / M1** — Basis Universal — .basis (universal texture compression)
- [ ] **BAP-F080 / M1** — ASTC — .astc
- [ ] **BAP-F081 / M3** — PowerVR texture container — .pvr
- [ ] **BAP-F082 / M1** — OpenEXR — .exr (HDR and floating-point images)
- [ ] **BAP-F083 / M1** — Radiance HDR — .hdr (environment maps)
- [ ] **BAP-F084 / M3** — Portable Float Map — .pfm
- [ ] **BAP-F085 / M3** — Cinematic images — .dpx, .cin
- [ ] **BAP-F086 / M3** — Tiled / mipmapped texture caches — .tx

### GPU texture compression and fallback (not file extensions)
- [ ] **BAP-F087 / M1** — BC1–BC7 (desktop block compression)
- [ ] **BAP-F088 / M1** — ETC2 / EAC
- [ ] **BAP-F089 / M1** — ASTC
- [ ] **BAP-F090 / M1** — Uncompressed integer and floating-point texture formats
- [ ] **BAP-F091 / M1** — CPU decoding / transcoding fallback where available

## 8. Materials and shading
- [ ] **BAP-F092 / M5** — MaterialX — .mtlx
- [ ] **BAP-F093 / M5** — Compiled Substance materials — .sbsar
- [ ] **BAP-F094 / M5** — Substance source graphs — .sbs
- [ ] **BAP-F095 / M2** — Wavefront materials — .mtl - **Native supported MTL importer complete under F003; broader material qualification remains open.**
- [ ] **BAP-F096 / M5** — NVIDIA Material Definition Language — .mdl (compatible tooling)
- [ ] **BAP-F097 / M2** — USD material networks
- [ ] **BAP-F098 / M2** — glTF PBR materials and supported extensions - **Native supported glTF PBR importer complete under F001; additional extensions/material semantics remain open.**

## Expanded interchange roadmap (2026-12-30)

The original 98 BAP-F checklist entries and their historical completion evidence stay intact. This expansion adds **82 additional import/ingestion profiles and 63 export/delivery profiles** for **243 roadmap entries overall** (not unique file extensions or implemented formats). Entries are planning targets, not release claims or all-v1 blockers. Related extensions, containers and semantic lanes can overlap intentionally; do not double-count them as unique formats. Current native save/cooking and existing bounded imports retain their existing qualification; these new rows describe additional work.

### New import and ingestion profiles

### Audio and Black Echo (M1–M3)

- [ ] **BAP-I001 / M1** - PCM WAV/RF64 (.wav, .rf64): **PARTIAL** classic RIFF integer PCM import and channel metadata locally qualified (6,135 checks); RF64 large-file bounds remain open. [Evidence](BLACK_ECHO_WAV_IMPORT_2026-12-30.md).
- [ ] **BAP-I002 / M1** - FLAC (.flac): Lossless sample decode and streaming.
- [ ] **BAP-I003 / M1** - Ogg Vorbis (.ogg, .oga): Streaming, looping and seek.
- [ ] **BAP-I004 / M1** - Opus (.opus, .ogg): Container/codec detection, preroll and seek.
- [ ] **BAP-I005 / M2** - MP3 (.mp3): Decode, gapless metadata when present.
- [ ] **BAP-I006 / M2** - AAC in ADTS or MP4 (.aac, .m4a): Optional licensed decoding route.
- [ ] **BAP-I007 / M2** - AIFF/AIFC (.aiff, .aif, .aifc): Endian-aware audio and loop metadata.
- [ ] **BAP-I008 / M2** - Broadcast WAV (.wav): BWF timestamps and channel metadata.
- [ ] **BAP-I009 / M2** - CAF (.caf): Explicit supported PCM and codec profiles.
- [ ] **BAP-I010 / M2** - SOFA (.sofa): HRTF/impulse-response datasets, coordinate and sampling checks.
- [ ] **BAP-I011 / M3** - Standard MIDI (.mid, .midi): Timed events, no assumption of embedded sound.
- [ ] **BAP-I012 / M3** - Tracker modules (.mod, .xm, .s3m, .it): Optional bounded playback; no external executable code.

### Video, cinematic and frame sequences (M2–M3)

- [ ] **BAP-I013 / M2** - MP4/MOV (.mp4, .mov, .m4v): Explicit codec capability table, A/V sync.
- [ ] **BAP-I014 / M2** - WebM/Matroska (.webm, .mkv): VP8/VP9/AV1 and supported audio combinations.
- [ ] **BAP-I015 / M3** - AVI (.avi): Legacy container with allowlisted codecs.
- [ ] **BAP-I016 / M3** - MPEG transport/program streams (.ts, .m2ts, .mpg, .mpeg): Bounded optional decode.
- [ ] **BAP-I017 / M2** - Image sequences (numbered PNG, EXR, JPEG): Timing, missing-frame policy, color profile.
- [ ] **BAP-I018 / M2** - WebVTT/SubRip (.vtt, .srt): Subtitle timeline and UTF-8.
- [ ] **BAP-I019 / M3** - OpenTimelineIO (.otio, .otioz): Editorial timing and referenced-media mapping.
- [ ] **BAP-I020 / M3** - AAF/EDL (.aaf, .edl): Optional timeline interchange, explicit lossy mapping.

### 2D, UI, fonts and animation (M1–M3)

- [ ] **BAP-I021 / M1** - TrueType/OpenType (.ttf, .otf, .ttc): Glyph shaping, fallback, licensing.
- [ ] **BAP-I022 / M2** - Web font containers (.woff, .woff2): Validated bounded font decoding.
- [ ] **BAP-I023 / M2** - AngelCode BMFont (.fnt): Bitmap glyph atlas and metrics.
- [ ] **BAP-I024 / M2** - SDF/MSDF atlas metadata (.json + texture): Explicit schema and glyph metrics.
- [ ] **BAP-I025 / M1** - Tiled maps (.tmx, .tsx, .tmj, .tsj): Tile layers, objects and collision properties.
- [ ] **BAP-I026 / M2** - LDtk (.ldtk, .ldtkl): Levels, entities and external layers.
- [ ] **BAP-I027 / M2** - Spine (.json, .skel, .atlas): Version-pinned optional runtime adapter.
- [ ] **BAP-I028 / M2** - DragonBones (.json, .dbbin): Skeleton and atlas profiles.
- [ ] **BAP-I029 / M2** - Lottie (.json, .lottie): Bounded vector animation profile.
- [ ] **BAP-I030 / M3** - Rive (.riv): Optional supported-runtime adapter; state-machine fidelity gate.

### 3D, game-authoring and asset interchange (M2–M4)

- [ ] **BAP-I031 / M2** - Pixar OpenUSD asset variants: Explicit layer/reference/variant authoring profiles beyond current bounded import; track separately from F004.
- [ ] **BAP-I032 / M3** - USD-derived MaterialX document bundles (.mtlx + textures): Bound material references, preserve graph where supported.
- [ ] **BAP-I033 / M3** - Quake level geometry (.map, .bsp): Only authorized geometry; no executable game logic.
- [ ] **BAP-I034 / M3** - Doom map data (.wad): Explicit map/texture subsets; authorized assets only.
- [ ] **BAP-I035 / M3** - Skeletal retarget maps (versioned JSON): Humanoid bone mapping and unit normalization.
- [ ] **BAP-I036 / M3** - Godot project migration (project.godot, .tscn, .tres, .scn, .res and imported source dependencies): Native supported text-resource profiles; version-pinned Godot editor adapter for binary resources and complex scenes. No script execution on import; pair with E041.
- [ ] **BAP-I037 / M4** - Unity project migration (.unity, .prefab, .asset, .meta, .mat, .anim, .controller, .unitypackage): Preserve GUID/resource references and prefab relationships; version-pinned Unity Editor adapter for supported serialized objects and dependencies. No arbitrary script execution on import; pair with E042.
- [ ] **BAP-I038 / M4** - Unreal project migration (.uproject, .umap, .uasset, .uplugin and authorized source dependencies): Version-pinned Unreal Editor adapter reads supported maps/assets through engine APIs; direct package parsing is a separate optional research lane. No arbitrary Blueprint or plugin execution on import; pair with E043.
- [ ] **BAP-I039 / M3** - Open Flight (.flt): Scene hierarchy and material profile.
- [ ] **BAP-I040 / M3** - AC3D (.ac): Polygon and material subset.

### Geospatial, scientific and simulation data (M4–M5)

- [ ] **BAP-I041 / M5** - glTF mesh/point-cloud tiles and 3D Tiles (.json, .b3dm, .i3dm, .pnts, .cmpt): Spatial hierarchy, origin precision and bounded streaming.
- [ ] **BAP-I042 / M5** - GeoJSON (.geojson): Coordinate-reference and feature metadata.
- [ ] **BAP-I043 / M5** - KML/KMZ (.kml, .kmz): Bounded geometry and local resources.
- [ ] **BAP-I044 / M5** - Shapefile (.shp, .shx, .dbf, .prj): Multi-file feature/CRS dependency set.
- [ ] **BAP-I045 / M5** - GeoPackage (.gpkg): Read-only feature and tile profiles.
- [ ] **BAP-I046 / M5** - Cesium quantized mesh (.terrain): Tile bounds, seams and coordinate precision.
- [ ] **BAP-I047 / M5** - Cloud Optimized GeoTIFF (.tif, .tiff): Range-aware raster and georeference profile beyond F058.
- [ ] **BAP-I048 / M5** - VTK/VTU/VTP (.vtk, .vtu, .vtp): Explicit structured/unstructured mesh profiles.
- [ ] **BAP-I049 / M5** - NetCDF (.nc): Scientific volume/grid fields, bounded dimensions.
- [ ] **BAP-I050 / M5** - HDF5 (.h5, .hdf5): Explicit scientific datasets; does not imply Alembic HDF5 support.
- [ ] **BAP-I051 / M5** - DICOM/NIfTI (.dcm, .nii, .nii.gz): Authorized visualization data, privacy, spacing/orientation; not clinical certification.
- [ ] **BAP-I052 / M5** - OpenFOAM case data: Authorized mesh/field visualization; no execution of case utilities.

### Materials, shaders, bundles and localization (M2–M5)

- [ ] **BAP-I053 / M2** - IES photometry (.ies): Photometric units and angular distributions.
- [ ] **BAP-I054 / M2** - EULUMDAT (.ldt): Luminaire distribution and normalization.
- [ ] **BAP-I055 / M2** - Color lookup tables (.cube, .3dl): Color space, domain and interpolation.
- [ ] **BAP-I056 / M2** - ICC profiles (.icc, .icm): Explicit color transforms and invalid-profile refusal.
- [ ] **BAP-I057 / M3** - Shader sources (.hlsl, .glsl, .wgsl, .slang): Trusted authored-source compilation, target and ABI validation; never auto-run embedded code.
- [ ] **BAP-I058 / M3** - SPIR-V (.spv): Target-checked shader module; validation and explicit trusted activation.
- [ ] **BAP-I059 / M3** - Open Shading Language (.osl, .oso): Optional offline graph/bake integration.
- [ ] **BAP-I060 / M2** - Texture atlas manifests (TexturePacker JSON/XML): Regions, rotation, trim and names.
- [ ] **BAP-I061 / M2** - Localization resources (.po, .mo, .xlf, .xliff): Locale, plural and text validation.
- [ ] **BAP-I062 / M2** - Asset bundles (.zip, .tar, .tar.gz): Explicit manifest, bounded extraction and safe relative references; archive format is not asset semantics.

### Additional game-engine ingestion (M3–M4; owner selected 2026-12-30)

- [ ] **BAP-I063 / M3** - [Roblox Studio](https://create.roblox.com/docs/projects/place-files): Place/model interchange (.rbxl, .rbxlx, .rbxm, .rbxmx), owned local files; map Instances, hierarchy, transforms, terrain and supported properties. Pair with E044.
- [ ] **BAP-I064 / M3** - [Open 3D Engine (O3DE)](https://docs.o3de.org/docs/engine-dev/architecture/prefabs/): Project source scenes, JSON prefab/entity/component data, source asset manifests and material references through a pinned O3DE adapter. Pair with E045.
- [ ] **BAP-I065 / M4** - [CRYENGINE](https://www.cryengine.com/docs/static/engines/cryengine-5/categories/23756816/pages/29447695): Authorized Sandbox levels/layers and .cryasset metadata with source geometry, materials and terrain; host-mediated legacy/cooked assets. Pair with E046.
- [ ] **BAP-I066 / M3** - [Flax Engine](https://docs.flaxengine.com/manual/get-started/scenes/index.html): JSON scene/prefab assets and associated source resources; map Actors, transforms, prefab overrides and supported asset properties. Pair with E047.
- [ ] **BAP-I067 / M3** - [Stride](https://doc.stride3d.net/latest/en/manual/game-studio/scenes.html): Game Studio scene/prefab and source asset data, including .sdscene; map entities, components and references with a version-specific adapter. Pair with E048.
- [ ] **BAP-I068 / M3** - [GameMaker](https://manual.gamemaker.io/monthly/en/Additional_Information/Project_Format.htm): Project (.yyp), resource metadata (.yy) and compressed project export (.yyz); map rooms, objects, sprites, tilemaps, sequences and supported resource properties. Pair with E049.
- [ ] **BAP-I069 / M3** - [Cocos Creator](https://docs.cocos.com/creator/3.0/manual/en/asset-workflow/prefab.html): Version-pinned project scene, prefab, asset and metadata profiles; map Nodes, transforms, components, atlases and 2D/3D assets. Pair with E050.
- [ ] **BAP-I070 / M3** - [PlayCanvas](https://developer.playcanvas.com/user-manual/editor/projects/backup-and-export/): Authorized editable project backup/export ZIP with scene and asset data; map entities, transforms, components, materials and source references. Pair with E051.
- [ ] **BAP-I071 / M3** - [Defold](https://defold.com/manuals/glossary/): game.project, .collection, .go, atlas, tilemap and related authored resource files; map game-object hierarchy and supported components. Pair with E052.
- [ ] **BAP-I072 / M3** - [Construct 3](https://www.construct.net/en/tutorials/constructs-project-format-3275): Local .c3p archive or folder-based project.c3proj and JSON resources; map layouts, object types, layers, sprites, animations and supported event metadata. Pair with E053.

### Visual novels, web and code-first frameworks (owner selected 2026-12-30)

- [ ] **BAP-I073 / M3** - [Bevy](https://docs.rs/bevy/latest/bevy/scene/): Version-pinned serialized scene and ECS component data; map reflected allowlisted entities, hierarchy, transforms and asset handles, keep custom Rust components as diagnostics. Pair with E054.
- [ ] **BAP-I074 / M3** - [GDevelop](https://wiki.gdevelop.io/gdevelop5/interface/project-manager/): Single-file or multifile authored project data; import scenes, external layouts, objects, assets, supported behaviors and inspect event sheets without executing them. Pair with E055.
- [ ] **BAP-I075 / M3** - [RPG Maker (MV/MZ)](https://rpgmakerofficial.com/product/MZ_help-en/01_03.html): Version-pinned user-owned editable map/database JSON, tilesets, sprites, audio, event and dialogue data; no automatic execution of plugins. Pair with E056.
- [ ] **BAP-I076 / M3** - [Ren'Py](https://www.renpy.org/doc/html/quickstart.html): Authored .rpy source and project-owned media; parse a declarative subset of dialogue, labels, choices, scene changes and assets, never execute embedded Python during import. Pair with E057.
- [ ] **BAP-I077 / M3** - [Panda3D](https://docs.panda3d.org/1.10/python/pipeline/model-file-formats): Native EGG (.egg) and version-pinned BAM (.bam) through official SDK for scene graphs and authored model/animation data; source assets retained. Pair with E058.
- [ ] **BAP-I078 / M3** - [Babylon.js](https://doc.babylonjs.com/features/featuresDeepDive/Exporters/Save_Babylon): Serialized .babylon/JSON scenes, assets and supported materials, lights, cameras and object hierarchy; explicit versioned component mappings. Pair with E059.
- [ ] **BAP-I079 / M3** - [Three.js](https://threejs.org/docs/pages/Object3D.html): Version-pinned Object3D JSON, external assets and supported scene/material/camera metadata; do not evaluate arbitrary JavaScript from imported projects. Pair with E060.
- [ ] **BAP-I080 / M3** - [MonoGame](https://docs.monogame.net/articles/getting_to_know/whatis/content_pipeline/): Authored source assets, explicit content project/builder manifest and opt-in runtime snapshot SDK for scene data; no compiled-game or C# project reconstruction promise. Pair with E061.
- [ ] **BAP-I081 / M3** - [raylib](https://www.raylib.com/cheatsheet/cheatsheet.html): Supported source assets and explicit user-authored scene manifests or opt-in C runtime snapshots; no universal raylib scene format or arbitrary C/C++ code import claim. Pair with E062.
- [ ] **BAP-I082 / M3** - [libGDX](https://libgdx.com/wiki/managing-your-assets): Owned source assets, explicit scene/atlas manifests and opt-in Java SDK snapshots; map supported model hierarchy, textures, materials and animation; no arbitrary Java code translation. Pair with E063.

## Export and delivery roadmap (2026-12-30)

P1 = core authoring/round-trip and audio foundation; P2 = wider production interoperability; P3 = specialized or optional SDK/host work. All new export targets are unqualified until an independent consumer opens the exact produced artifact. Import support is not proof of export support.

### Core artist interchange

- [ ] **BAP-E001 / P1** - GLB/glTF static meshes, PBR materials and textures.
- [ ] **BAP-E002 / P1** - GLB/glTF skin, morph and animation export.
- [ ] **BAP-E003 / P1** - OBJ/MTL geometry and material dependencies.
- [ ] **BAP-E004 / P2** - FBX rigid meshes and scene hierarchy.
- [ ] **BAP-E005 / P2** - FBX skeletal animation and supported morphs.
- [ ] **BAP-E006 / P2** - USD/USDA editable scene hierarchy.
- [ ] **BAP-E007 / P2** - USDC/USDZ packaged and binary scene interchange.
- [ ] **BAP-E008 / P2** - Alembic Ogawa animated geometry caches.
- [ ] **BAP-E009 / P2** - Blender authoring bridge (GLB/USD round-trip; native .blend writer not promised).
- [ ] **BAP-E010 / P2** - VRM avatar profile and retarget metadata.

### Geometry, science, CAD and game delivery

- [ ] **BAP-E011 / P2** - PLY mesh and explicit scan schemas.
- [ ] **BAP-E012 / P2** - STL/3MF print mesh profiles with units.
- [ ] **BAP-E013 / P3** - DAE legacy scene interchange.
- [ ] **BAP-E014 / P3** - STEP/IGES via authorized CAD bridge; tessellated mesh is not analytic CAD.
- [ ] **BAP-E015 / P3** - IFC via authorized adapter with explicit entity mapping.
- [ ] **BAP-E016 / P3** - LAS/LAZ/E57 point clouds via optional SDKs.
- [ ] **BAP-E017 / P3** - GeoJSON/KML georeferenced authoring data.
- [ ] **BAP-E018 / P3** - VDB/VOX only for represented volume/voxel semantics.
- [ ] **BAP-E019 / P3** - 3D Tiles and glTF spatial assets.
- [ ] **BAP-E020 / P1** - Cooked Black Engine desktop/browser game packages per verified platform.

### Images, textures and cinematic output

- [ ] **BAP-E021 / P1** - PNG/JPEG/WebP stills, explicit color/alpha policy.
- [ ] **BAP-E022 / P1** - PNG sprite sheets and atlas manifests.
- [ ] **BAP-E023 / P1** - PNG transparent animation sequences.
- [ ] **BAP-E024 / P2** - EXR/HDR linear floating-point passes.
- [ ] **BAP-E025 / P2** - DDS/KTX2 texture export, mip and compression metadata.
- [ ] **BAP-E026 / P2** - SVG vector scene subset.
- [ ] **BAP-E027 / P2** - GIF animation via optional encoder.
- [ ] **BAP-E028 / P2** - MP4/MOV/WebM cinematic video with A/V timing.
- [ ] **BAP-E029 / P2** - Beauty, depth, normals, object IDs and motion multipass outputs.
- [ ] **BAP-E030 / P3** - OTIO timeline interchange and subtitle export.

### Audio, data and reusable native assets

- [ ] **BAP-E031 / P1** - WAV PCM offline Black Echo mixdown.
- [ ] **BAP-E032 / P2** - FLAC lossless audio.
- [ ] **BAP-E033 / P2** - Ogg Vorbis/Opus via qualified encoder.
- [ ] **BAP-E034 / P3** - MP3/AAC via optional licensed encoder.
- [ ] **BAP-E035 / P2** - Per-bus/stem WAV or FLAC audio.
- [ ] **BAP-E036 / P2** - Acoustic impulse response export as WAV plus measurement metadata.
- [ ] **BAP-E037 / P2** - Skeletal pose and BVH motion export.
- [ ] **BAP-E038 / P2** - MaterialX and supported PBR material graphs.
- [ ] **BAP-E039 / P1** - Portable .beproject and cooked native asset manifests with dependency reporting (extend existing writers, not a new format claim).
- [ ] **BAP-E040 / P2** - Machine-readable scene and asset inventory JSON/CSV for editor and future MCP.

### Bidirectional engine project migration (owner direction, 2026-12-30)

- [ ] **BAP-E041 / P1** - Export Black Engine work into a real Godot project: create scenes/resources and project metadata, import asset dependencies through a version-pinned Godot adapter, and open the results in the target editor.
- [ ] **BAP-E042 / P1** - Export Black Engine work into a real Unity project: generate supported scenes, prefabs, materials, animation and resource references through a version-pinned Unity Editor adapter.
- [ ] **BAP-E043 / P1** - Export Black Engine work into a real Unreal project: generate maps, levels, asset packages and supported actors/components through a version-pinned Unreal Editor adapter, with native target project resources usable in the editor.

### Additional bidirectional engine adapters (owner selected 2026-12-30)

- [ ] **BAP-E044 / P2** - Roblox Studio project export: Generate supported local place/model resources; open in Studio and verify editable Instances, models, materials and terrain where representable. Publishing to Roblox is separate and user-controlled.
- [ ] **BAP-E045 / P2** - Open 3D Engine (O3DE) project export: Generate native O3DE prefab/level and source resource dependencies, validate Asset Processor outputs and editor-open.
- [ ] **BAP-E046 / P3** - CRYENGINE project export: Create supported Sandbox levels, layer and asset metadata via a qualified editor adapter; check reference integrity and source asset processing.
- [ ] **BAP-E047 / P2** - Flax Engine project export: Generate editable Flax scene and prefab assets via a pinned editor adapter; preserve actor hierarchy and supported overrides.
- [ ] **BAP-E048 / P2** - Stride project export: Generate editable Stride scenes/prefabs and supported resources; open the game project in Game Studio and validate entities/components.
- [ ] **BAP-E049 / P2** - GameMaker project export: Create GameMaker project and resource files for supported 2D content, validate project health and open native rooms; GML behavior translation tracked separately.
- [ ] **BAP-E050 / P2** - Cocos Creator project export: Generate editable Cocos project scenes, prefabs and assets via editor adapter; validate dependencies and supported 2D/3D node layout.
- [ ] **BAP-E051 / P2** - PlayCanvas project export: Generate supported editable project backup or create project data via authorized Editor APIs, validate project reimport without automatically publishing or uploading private content.
- [ ] **BAP-E052 / P2** - Defold project export: Generate editable Defold project/collection/game-object resources and atlases; validate in editor, keeping Lua and project-specific behavior as separate translation work.
- [ ] **BAP-E053 / P2** - Construct 3 project export: Generate editable Construct project and supported layout/object resources; open in target editor, preserve unsupported event sheets and add-ons as diagnostics rather than inventing semantics.

### Additional visual novel, web and SDK export targets (owner selected 2026-12-30)

- [ ] **BAP-E054 / P2** - Bevy scene/project export: Export scene serialization and asset manifest for a version-pinned Rust sample; verify entity hierarchy, supported components and assets through Bevy's scene loader.
- [ ] **BAP-E055 / P2** - GDevelop scene/project export: Create editable project scenes and objects, resources and equivalent supported events; validate in GDevelop, report unmapped extensions and actions.
- [ ] **BAP-E056 / P2** - RPG Maker (MV/MZ) scene/project export: Generate compatible editable project maps, tilesets, database and supported events, verify in target editor and report gaps in battle systems, plugins and behavior.
- [ ] **BAP-E057 / P2** - Ren'Py scene/project export: Generate editable .rpy source and assets for supported visual-novel features; validate in Ren'Py and preserve unmapped Python, screens and custom displayables as diagnostics.
- [ ] **BAP-E058 / P2** - Panda3D scene/project export: Export supported EGG scene/model data and optionally generate BAM via pinned tools, open in Panda3D and compare hierarchy/materials/animation where supported.
- [ ] **BAP-E059 / P2** - Babylon.js scene/project export: Generate serialized editable scenes and standard asset dependencies plus a local JavaScript/TypeScript loader sample; confirm target load and preserve unsupported extensions as diagnostics.
- [ ] **BAP-E060 / P2** - Three.js scene/project export: Generate ObjectLoader-compatible scene JSON, standard assets and a local loader sample; verify scene graph and supported render semantics, not arbitrary application code.
- [ ] **BAP-E061 / P2** - MonoGame framework SDK export: Provide C# scene/content SDK, content pipeline importer/processor and example project consuming portable assets and neutral scene metadata; validate loading through pinned build/runtime.
- [ ] **BAP-E062 / P2** - raylib framework SDK export: Provide C/C++ scene/asset loader SDK and example project using raylib's verified resource APIs, preserving source assets and neutral metadata; test real runtime loading.
- [ ] **BAP-E063 / P2** - libGDX framework SDK export: Provide Java asset-manager/scene adapter and example Gradle project, export standard assets and portable manifest; verify real framework loading.

**Product goal: creator freedom, no engine lock-in.** Users should be able to move their own editable work between Black Engine and all 23 planned external integration targets: twenty engine/scene/project ecosystems (Unity, Godot, Unreal, Roblox Studio, O3DE, CRYENGINE, Flax, Stride, GameMaker, Cocos Creator, PlayCanvas, Defold, Construct 3, Bevy, GDevelop, RPG Maker, Ren'Py, Panda3D, Babylon.js and Three.js) and three code-first framework SDKs (MonoGame, raylib and libGDX), continue authoring, and move it back out. Prioritize the original three, then O3DE, Flax, Roblox and GameMaker; qualify the remaining adapters by demand and available editor/SDK versions. All additions use the same staged migration and acceptance contract below, with code-first SDKs explicitly scoped to authorized assets and declared scene metadata rather than universal project conversion. The neutral semantic representation and separate import/export adapters avoid a separate converter for each pair. This is a project/scene migration goal, not merely mesh import/export. Keep portable .beproject and standard asset interchange as independent routes; use original source assets when available, not only lossy runtime-cooked data.

- Phase A: independently versioned host adapters, capability negotiation and a neutral intermediate scene/asset manifest; inspect before importing. Start with one authored sample per engine, then prove Black Engine -> target and target -> Black Engine.
- Phase B: map levels, object hierarchy, names and identity, transforms, units/axes, mesh/texture/material assets, lights, cameras, prefabs/scenes/actors, instancing, environment, animation rigs, clips, collision/physics properties, audio emitters and basic UI where equivalent semantics exist.
- Phase C: map richer systems (terrain, particles, LODs, animation graphs, constraints, navigation, gameplay components, input, editor metadata and behavior) by capability. Preserve unsupported user-owned source as explicit archival sidecar references or export manifest entries; surface missing features and conversion loss. Shader graphs, Blueprint graphs, C#/GDScript/C++ behavior, proprietary plugins, cooked binaries, engine-specific physics and rendering are not assumed interchangeable; conversion or recreation needs its own tested lane, and no unknown executable content runs automatically.
- Phase D: transactional project-wide import/reimport and export, dependency graph, incremental updates, conflict report, version migration and rollback. Generate a separate target project or stage modifications to an explicitly selected target; preserve original projects and user source. No required proprietary SDK purchase, account or cloud upload without user approval.
- Qualification: test real authored projects, source-free reproducible fixtures, target-editor open/compile and play where applicable, round-trip edits in both directions, scene/asset counts, reference integrity, transforms and independent semantic/render comparisons. Report exact engine versions and import/export coverage per feature; do not claim perfect migration or arbitrary project compatibility before evidence.

### Shared acceptance and delivery rules

- Maintain a machine-readable capability matrix by format, variant, direction, platform, native/bridge route, semantic subset, dependency version and evidence. Distinguish preview, edit, save, conversion, cook, export and round-trip.
- Prioritize GLB/glTF and OBJ/MTL round-trip, WAV/FLAC/Ogg/Opus audio, PNG/EXR capture, DDS/KTX2, then scene/animation outputs; defer specialist formats to demand and licensing review. A container extension never guarantees all codecs or schemas.
- Preserve units, axes, winding, hierarchy, stable identities, UVs, colors, embedded/shared resources, animation time and interpolation, audio channel layout/sample clocks and color metadata where representable. Report dropped or approximated semantics before export; never silently downgrade.
- Export transactionally to a user-selected destination, with deterministic output where applicable, bounded resource use, cancellation, no partial success, dependency manifest and explicit overwrite behavior. Keep the source project unchanged.
- Round-trip with independent fixture writers/readers: import -> edit -> export -> reopen, compare geometry/materials/animation/sample data and rendered output with declared tolerances. Include malformed, truncated and oversized files, cross-platform paths, archive limits, and performance/peak memory evidence.
- Preserve CPU reference and qualify GPU acceleration separately where relevant; no GPU-only requirement for file validation. Version/license review and authorized local host bridges only; no proprietary SDK purchase or execution of embedded scripts by default. Import and export must expose the same diagnostics to the editor, CLI and eventual MCP.
- Keep audio file decoding/streaming, scene playback, offline rendering and export separate from Black Echo's already qualified mixer/acoustic processing. No codec or audio export is implied by PCM playback.

## Evidence and source references

Each format record needs exact version/variant, importer route, test fixture, expected and actual transforms, geometry, material channels, animation if applicable, diagnostics, input bounds, source/cooked sizes, CPU results on both targets, GPU results where applicable, save/reimport, and known gaps. Reuse earlier accepted fixtures without claiming full family support.

- [Blender interchange](https://docs.blender.org/manual/en/latest/files/import_export/index.html)
- [Assimp format inventory](https://github.com/assimp/assimp/blob/master/doc/Fileformats.md)
- [OpenUSD documentation](https://openusd.org/release/usdfaq.html)
- [PDAL format readers](https://pdal.io/en/stable/stages/readers.html)
- [Khronos KTX2 specification](https://registry.khronos.org/KTX/specs/2.0/ktxspec.v2.html)
- [OpenImageIO format documentation](https://openimageio.readthedocs.io/en/main/builtinplugins.html)
- [Master roadmap](BLACK_ENGINE_MASTER_ROADMAP.md) · [v1 gates](BLACK_ENGINE_V1_RELEASE_GATES.md) · [platform guide](PLATFORM_BUILD.md)

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Essential native import milestone: COMPLETE (2026-12-22)

Owner marked the five essential extensions complete for their **verified native importer/runtime profile** after Batch 10. BAP-F001, F002 and F003 are closed at this milestone (three grouped roadmap entries, five unique file extensions); not a certification of every vendor extension or production-ready engine as a whole.

| Extension | Native scope | Milestone |
| --- | --- | --- |
| `.glb` | Binary glTF static meshes, materials, rig/morph animation and native curves | Complete |
| `.gltf` | JSON glTF and supported dependencies, same declared native rig/material profile | Complete |
| `.fbx` | Supported native binary/ASCII rigid and skeletal assets, textures, morphs, event-aware cooked animation | Complete |
| `.obj` | Native polygon mesh, UV/normal/tangent and material partitions | Complete |
| `.mtl` | Native supported material definitions, image maps, shared planar UV transforms | Complete |

Evidence: [Batch 10](BLACK_ASSET_INTERCHANGE_BATCH_10.md), 58/58 fresh-package checks, 18/18 native tests, 33/33 CPU on each OS, 13 cooked assets, [Windows CI](https://github.com/kiacoder/black-engine/actions/runs/51086097327) and [Linux CI](https://github.com/kiacoder/black-engine/actions/runs/51086097533) both green on `65197e3`. Windows native Vulkan/D3D12 ordinary PBR CPU/GPU; Linux portable CPU/headless. Full-format conformance, unsupported advanced material/FBX/OBJ semantics, clean retail GUI and physical Linux GPU remain separately tracked. BAP-F095 and F098 are broader material coverage tasks and stay open; the supported MTL/glTF material importer itself is included in this completed milestone.

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

## Scene interchange geometry cache Batch 1 (2026-12-22)

BAP-F004 OpenUSD (.usd/.usda/.usdc/.usdz) has a working explicit pinned SDK bridge, F005 Blender (.blend) a trusted-local pinned Blender GLB-to-native cook bridge, and F006 Alembic (.abc) a working optional native C++ Ogawa SDK importer including changing topology. Shared .bgcache exact authored sample/previous-sample hold runtime, source-free Windows and Linux CPU packages; actual native Windows Vulkan and D3D12 ordinary PBR captures. Windows 18/18 fresh-package entry checks and Linux 5/5 passed locally. Full-format, Linux host Blender, native Linux graphical and production isolation/large streaming gates remain open; the three roadmap rows stay unchecked. [Technical evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md).

## Scene interchange Batch 2 (2026-12-22)

Batch 2 verified confined USD layer composition and multi-member layer-only USDZ; packed PBR and multi-object/mixed rigid+skin Blender conversion; native Alembic concave planar polygon/animated face-set partitions and one-open sequential cooking; explicit topology-compatible cache interpolation. Windows and WSL 36/36 selected engine regressions each, Windows 26/26 and Linux CPU 7/7 fresh-package checks; native Windows Vulkan/D3D12 proofs. All three format production rows remain open: rich source semantics, Linux authoring/graphics, isolation, large streaming and final CI gates. [Batch 2 detailed evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Scene interchange Batch 3 (2026-12-22)

Batch 3 verifies bounded USD PreviewSurface PBR textures and layer+image USDZ bundles, eager local payloads with authored offset clocks, independent public and actual Blender-exported sources, and native material oracle. Windows/WSL 36/36 engine regressions each; Windows 39/39 and Linux CPU 10/10 fresh-package checks; USD versus independent glTF native rendered images differ only one RGB intensity in 11/614400 pixels. BAP-F004 remains open for broader semantics, editor, SDK/native route and security; .blend/Alembic rows remain open. [Batch 3 report](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md). [Production acceptance matrix](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.
