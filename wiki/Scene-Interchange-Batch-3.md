# Black Asset Pipeline: Scene interchange Batch 3 — textured OpenUSD

2026-12-22 | Engine-only continuation of [Batch 2](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md), with all three Batch 2 hosted workflows passing. **Scope:** BAP-F004 OpenUSD texturing, materials, dependency and broader composition support. Blender and Alembic production rows remain open; the actual Blender exporter is used independently to validate the USD route (not to claim generalized .blend support). [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

![Actual native material oracle and Blender-exported USD capture comparison](../docs/media/scene-interchange-batch3-proof.jpg)

## 1. Supported route, not a full USD renderer

The explicit hash-pinned OpenUSD 26.11 SDK bridge now translates a bounded UsdPreviewSurface/UsdUVTexture direct image network, with genuine PNG/JPEG sidecars or package members, to self-contained native-readable GLB. The native cache or cooked character routes then decode and play independently of source and authoring SDK. This remains an optional external SDK bridge; no direct native C++ OpenUSD implementation or whole-format completeness claim.

| Material/scene property | Tested scope |
| --- | --- |
| Color and data maps | Base RGB with optional separately sampled opacity packed into alpha, scalar metal and rough packed into glTF G/B, emissive RGB, tangent normal; explicit sRGB for color and raw data maps; decoded 8-bit channels preserved. |
| UV/sampling | One literal mesh UV set including a uniquely named alias, direct UsdPrimvarReader_float2, clamp/repeat, same dimensions/wrap for packed map pairs; exact USD lower-left vs glTF upper-left V conversion, normal green inversion and corresponding flat per-triangle tangent frame. |
| Material bounds | Explicit factors/coverage mode; unsupported channel, incompatible color-space, image mismatch, nonidentity non-normal scale/bias, arbitrary material or shader graph, missing required texture parameters, UV transformations and divergent UV sets refuse rather than approximate. |
| Composition | Existing confined sublayers, local references and selected variants; eager local payloads, bounded nonidentity sublayer/reference/payload offsets; authoring dependency snapshots and SDK evaluation rather than guessed transforms. |
| Package/dependencies | Real USDZ layer + image package closure; PNG/JPEG only, hash and bounded decode preflight, safe root-relative authored paths, exact source/dependency receipts. No arbitrary resolver/plugin, network fetch, UDIM, nested packages, arbitrary asset types, image color-profile transformation or filesystem sandbox claim. |

## 2. Research basis and exact texture convention

- [OpenUSD Preview Surface specification](https://openusd.org/release/spec_usdpreviewsurface.html) describes UV texture outputs, explicit source color-space semantics, scalar channels and tangent normals. USD texture sampling uses bottom-left origin, while [glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) uses top-left image UV convention; the bridge preserves image row order, converts V and changes tangent bitangent direction consistently. Normal RGB needs the authored USD decode range; green is inverted when V flips, not an arbitrary effect.
- glTF requires color map RGB sRGB decoding and raw metallic/roughness data in blue/green, respectively. Mapping each scalar input's actual selected channel to the canonical destination and packing opacity separately is necessary; copying a file wholesale to the wrong role can look plausible and still be incorrect.
- Official [USDZ specification](https://openusd.org/release/wp_usdz.html) defines package alignment and resolution of members. A correctly hashed PNG buried in an unchecked package is not sufficient; dependency graph closure and package path/size policy are enforced before composed stage evaluation.
- The [USD toolset](https://openusd.org/release/toolset.html) and pinned SDK produce real crate/ASCII/multi-member packages; fixture generation uses those APIs, not a renamed ZIP. [Original Blender export fixture](../tests/assets/interchange_usd_dcc/README.md) independently exercises an actual DCC, and [public upstream assets](../tests/assets/interchange_usd_public/README.md) exercise external authored inputs.

Implementation: [texture material bridge](../tools/usd_texture_material.py), [SDK import bridge](../tools/usd_import_bridge.md), [pinned SDK/Pillow wheel hashes](../tools/usd_bridge_requirements.txt).

## 3. Material fidelity and independent native oracle

An asymmetric SDK-authored textured quad has three original 2x2 images in a nested library layer and produces four distinct canonical PBR textures. It exercises sRGB/linear color encodings, distinct texture wrap modes, scalar roughness and metallic channel repacking, separately sampled raw opacity, MASK cutoff, tangent normal green inversion, UV orientation and nonuniform per-pixel colors. Equivalent .usd/.usda/.usdc/.usdz source variants and a JPEG fixture exercise real image decoding. The engine's GLB static inspector reads all supported positive outputs. Report any unsupported explicit colorspace/texture scale/wrap/dependency configuration, not fallback to a guessed image.

Native cache material inspection is a new bounded user-facing command:

~~~
black_geometry_cache materials file.bgcache 0
black_geometry_cache materials file.bgcache 0 0
~~~

It decodes actual native cache bytes and generates a stable JSON diagnostic with material factors/coverage mode, image roles, dimensions/encodings/wrap values, decoded pixel byte count and FNV-1a checksum, UV and normal/tangent values if small. Full pixel values are shown only up to 64 bytes; maximum 64 parts unless an explicit part is selected; bounded attributes and malformed selection refusal. FNV is a reproducibility checksum, not a signature. BLACKGEO v1 wire format unchanged.

Independent standard-library-authored glTF reference was created without the USD bridge. The native .bgcache oracle confirms identical material receipts, exact 2x2 decoded bytes and semantics, UV + normal + tangent basis and alpha MASK. Exact native cache SHA256 on Windows and WSL: d7916a5646d488ef9fd4ee9190f0c39b72cc21f9c4bffa611175c758d3d8906b. Independent glTF reference cache hash b29c9c98dfb06dfe519a10443c5bcffe6c6bcfdd71b0bb303ec878273eb5eb4f was also OS-identical; structural cache bytes differ from USD triangulation splitting, but native material equivalence is exact. Material decoded pixel FNV: base a68ff8e14bd91563, MR efb3aa62aa7859f1, normal 46575c0fa3e8d73d, emissive 1ee5d20bb6315457.

Real Vulkan and D3D12 ordinary native PBR rendered both cooked caches: each source's images are bit-identical across APIs. USD vs direct independent glTF at 960x640 differed at **11 / 614,400 pixels** (15 of 1,843,200 RGB channels), peak difference 1/255, mean absolute RGB difference 0.000008138/255. Separate analytical native RHI material tests for base/MR, normal+emissive, reflected tangent frame and alpha mask retained correctness; GPU normal+emissive pixel (133,0,175) vs CPU analytical (133,0,176), base/MR actual and expected (1,1,7) exact. This is diagnostic pixel parity for a given scene, not all rendering and material models.

See [material oracle](../tests/geometry_cache_material_oracle.py) and [texture material tests](../tests/usd_texture_material_tests.py). Strict WSL GCC test-helper reserve/push warning fixed with exact pre-sized serialization, preserving old generated GLB bytes; no compiler-warning suppression.

## 4. Dependency snapshots, payloads and clocks

The composition module builds a bounded immutable snapshot of source layers and images and exact SHA-256 receipts, authored-layer-relative (not original working directory) asset resolution, path normalization, all authored branches checked for dangerous dependencies, no symlinks/absolute URLs/escapes/drive or platform aliases. Image paths like 0/roughness.png are accepted when safely relative and existing. USDZ data members must be stored, regular, unencrypted, 64-byte aligned, correct signature, closed reachable graph; no unrestricted extraction or duplicate/case/prefix collisions.

Budgets: 32 layers / 32 images; compressed image 8 MiB each, 4096 dimension/16M pixels per preflight image, 32M aggregate decoded pixels, total snapshot bytes 64 MiB, dependency arcs/depth limits retained. Material decoder further bounds individual 4M and aggregate 8M pixels, generated PNG budget 64 MiB. PNG chunk/CRC/deflate decoded-length/filter, JPEG marker/SOF/SOS/EOI structure checked; compressed ancillary metadata and unsupported color profile/EXIF/comment payloads refused before Pillow. Real decoder checks supported 8-bit image modes. This remains resource/data validation, not arbitrary adversarial parser isolation.

Eager payload support loads all bounded graph dependencies on composed stage, with positive offsets and finite positive scale. SDK-authoring fixture uses source animation frames 1/2, root sublayer offset 5 scale2, payload offset10 scale3, reference offset2 scale4; exact composed timeCode union [17,25,31,37], seconds code/24. Independent analytic geometry bounds and GLB frame-byte equivalence between local source and genuine package pass. Invalid escaping/missing/cyclic payload, missing active target and zero scale fail, no output. Inactive authored paths/files are checked for confinement; exhaustive inactive variant target composition, lazy load/unload controls, arbitrary resolvers, inherit/specialize arcs and unrestricted composition remain open.

[Composition/texture dependency evidence](../tests/assets/interchange_usd/composition/README.md), [dependency tests](../tests/usd_texture_dependency_tests.py).

## 5. Original public assets and actual Blender DCC verification

Pinned ASWF USD WG public corpus commit 091bb5c6f8eb665ad4cf9d6c10025cecc07eda88: AnimatedTriangle USDZ (CC0), BoxAnimated USDZ (CC BY 4.0, Cesium) and independent Unity RoughnessTest USDZ (CC0). Raw file hashes and original notices retained; no private paths or unlicensed art. Source imports from two independent animated assets and source-free runtime are now proven, following strict name-only assetInfo and bounded creator/Apple IBL environment-only metadata allowlists (not arbitrary asset references).

- AnimatedTriangle: five samples t=0/.25/.5/.75/1 sec, one part/3 vertices/1 triangle, direct SDK evaluated bounds vs native cache bounds max 1.40173e-8 m. Original and final position hashes agree, four distinct positions. OS-identical native cache SHA256 dbf8c9859ea271c68ce93fb0e8a18d7f163a0f2e3d639bc0f62a76b3c3b5f26a.
- BoxAnimated: four authored samples 0/30/60/89 at 24 tcps, 2 parts/762 vertices/254 triangles, direct SDK world bounds vs native max 4.46272e-11 m, 4 distinct position hashes. OS-identical native cache SHA256 cf8c347d3f2b4ad65588ee92d235f8747d8c9c3b2fa5bca221a88bfab76e78ac. Important: baked authored-event samples are not a claim about continuous original source transform interpolation.
- RoughnessTest original six-mesh texture-vs-constant roughness network is explicitly refused with diagnostic requiring explicit file/st/colorspace/wrap. Its authored sRGB roughness and nondefault IOR/custom shading inputs remain outside the bounded material lane; no alteration to original asset, no silent fallback. The upstream asset author also notes a transparency rendering discrepancy. This is a useful production boundary, not a successful import.

Actual installed Blender 5.2.2 exports a separately authored nonuniformly transformed asymmetric polygon and two independent 2x2 textures. Six original exports all verified through SDK bridge, native importer and native cook/player on Windows and WSL: base lane all four containers; base+normal lane actual USDA/USDZ. No normalization pretended to be untouched source. Actual fresh Windows Blender re-export also passed. Narrow metadata compatibility: Blender.generated boolean, exact Rec709/data ColorSpaceAPI agreement, canonical normal RGB scale/bias (unused alpha values finite) and neutral Blender specular=.5, not arbitrary color management or shared scene graph. Source independent geometric position max 1.685874e-7 m, UV max 3.371748e-8, per-triangle normals/winding/tangent frame and map pixel byte equality. Base uses 16 exact decoded bytes, normal lane 32. Equivalent native GLB and .bchar outputs byte-identical across containers and both platforms:
- Base GLB e2023dff9d0fe3fd48901e128abb4a8e17d208fe28f61ec30d6f04ec68b5bb2e; .bchar 7ea4829f70b046f67dd12e69236b8e0164c2caa8c7c783a614a4932c982adc9f.
- Base + normal GLB 299f5dc91cb1577e96f9ffab5d499f46be227cb144860be29df8c02fea7ec341; .bchar f8cf2d70cd8bc9d6710d848d2ef6440bffc0ed616906115aaf276ba576f05562.

Linux tested exact Windows DCC export bytes through Linux SDK and native runtime; Linux Blender authoring executable still unavailable. These are actual independent DCC and public corpus tests, not blanket production conformance.

## 6. Reproduction and verification

- 36/36 selected native engine tests passed each Windows and WSL, including default/opt-in cache and new material receipt regression. OpenUSD legacy + composition + material 18/18 each; additional dependency/payload/offset 8/8 each; independent public corpus 3/3 expected outcomes each (two accepted, one precise refusal); 6 independent DCC source imports/cooked replays each. Native analytical Windows graphics and cross-platform texture material oracle above verified; final 90/90 malformed native cache process cases refused on each OS, with valid source-free replay unchanged.
- Build the native CLI targets as in the [scene qualification workflow](../.github/workflows/scene-interchange.yml), install exact USD/Pillow hashes, then run:
~~~
python tests/usd_texture_material_tests.py --inspector path/to/black_asset_inspect
python tests/usd_texture_dependency_tests.py
python tests/usd_public_corpus_tests.py --inspector path/to/black_asset_inspect --cache-exe path/to/black_geometry_cache
python tests/assets/interchange_usd_dcc/validate_blender_usd.py --fixtures tests/assets/interchange_usd_dcc/original --inspector path/to/black_asset_inspect --cook path/to/black_character_cook --player path/to/black_character_player
python tools/usd_import_bridge.py tests/assets/interchange_usd/textures/stage_textured.usdz --output new-usd
python tools/cook_geometry_cache.py new-usd/manifest.json --cache-exe path/to/black_geometry_cache --output usd.bgcache
python tests/geometry_cache_material_oracle.py --cache-exe path/to/black_geometry_cache --output new-proof --usd-cache usd.bgcache
~~~
- CI includes all new tests and actual native cook/play using pinned Python versions on Windows MSVC and Linux GCC/Clang. Batch 2 prior hosted results [scene SDK workflow](https://github.com/kiacoder/black-engine/actions/runs/51111585871), [Windows](https://github.com/kiacoder/black-engine/actions/runs/51111585900) and [Linux](https://github.com/kiacoder/black-engine/actions/runs/51111585935) all passed. Batch 3 hosted outcomes pending at publication.

## 6.1 Fresh runtime package and capture evidence

Windows 39/39 fresh ZIP checks: nine native CPU headless assets, two raw-source refusals, eight cache render entries (four caches on two APIs) and twenty character/static PBR CPU/GPU-skin entries (five character/cooked meshes across modes and APIs). Linux CPU fresh ZIP 10/10 (nine assets plus deliberate raw refusal). These are actual checks, not a Linux graphics claim. Windows package static CRT dependency audit and immutable digest check passed; no original authoring files or SDK executables shipped.

- Windows archive SHA256 65e1efebd7c83d77e72eae78e15d7838c7314e7da3c5c80ad83194b6aa0038b4 (12,597,563 bytes; 28 immutable files).
- Linux CPU archive SHA256 5fcdc8ec7e5de8ee347f1e497b999d1b69c14f36f98a26737b1ecc4f00fe7ef1 (2,269,449 bytes; 16 immutable files). Local runtime package artifacts, not public downloadable ZIPs in Git.
- [Package and independent corpus results](../docs/media/scene-interchange-batch3-results.json); [image-comparison metrics](../docs/media/scene-interchange-batch3-proof.json). Actual USD PBR captures equal across Vulkan/D3D12; actual Blender DCC base and normal capture each differ in 2 of 614,400 pixels, mean absolute RGB 0.0001009115/255, peak 36. Both native CPU/GPU PBR static proofs pass. This does not claim bit-identical every pixel on all scenes.

## 7. Remaining production gates

The next planned batch is Blender source-scene fidelity and Linux host authoring. Beyond that, additional Alembic schemas and streaming, isolation, performance, editor workflows and final cross-platform corpus qualification remain. OpenUSD still needs broad shader and transform semantics, general color-space conversion, multi-UV, smooth tangent generation/reference, more composition/schema coverage including skel/instances/curves, edit/reimport, full external real assets, native SDK strategy and untrusted-worker isolation. Production-format rows remain unchecked.

**Next batch:** [Blender source-scene fidelity and exact Linux host qualification](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 stable qualification (2026-12-22)

Blender 5.3.0 stable (build 02f0899d78e3) and existing pinned 5.2.2 LTS now have verified Windows and WSL source-to-cooked mesh/rig/PBR/modifier profiles. Explicit backward support: 5.2.45 source on 5.3.0. 5.3.31 source on 5.2.2 refuses; no silent downgrade. All eight real 5.3 sources yield byte-identical native assets across OS. Other versions, pointcloud/Gaussian splats, arbitrary modifiers, NLA, shapes and hostile-file processing remain open. [Release and test evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md).

## Scene interchange Batch 5 (2026-12-22)

Batch 5 verifies native Alembic animated inherited visibility and independent property clocks, explicit v2 mixed empty/visible frames, bounded disk-range streaming with single encoded-frame cache, actual Blender 5.3 issued-archive numeric oracle, and source-free Windows Vulkan/D3D12 and WSL CPU. In a 64 MiB archive peak process memory fell about 89.6% Windows/82.4% Linux with identical eager playback. Fresh package 73/73 Windows and 23/23 Linux CPU. Blender hidden-frame export timing discrepancy is documented, not silently corrected. All three production rows remain open. [Detailed Batch 5 evidence](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md).
