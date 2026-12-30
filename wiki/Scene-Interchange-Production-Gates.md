# Scene interchange production acceptance matrix

Date: 2026-12-22 | Scope: BAP-F004 (OpenUSD .usd/.usda/.usdc/.usdz), BAP-F005 (.blend), BAP-F006 (.abc). All three remain open. No completed gate can be inferred from extension detection, a single rendered asset, a successful third-party process, or an unchecked roadmap row changing by itself.

The [engineering matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md#scene-interchange-batch-4-2026-12-22) records dated follow-ups. The opening assessment below describes the original December 22 review.

## Evidence by batch

Use the wiki for context and the engineering report for the exact fixtures and limits. Check [Blender 5.3 compatibility](Scene-Interchange-Blender-53.md) separately. For release decisions, read the [acceptance criteria](#release-semantics) alongside the [current engine status](../docs/CURRENT_STATUS.md).

| Batch | Wiki topic | Engineering evidence |
| ---: | --- | --- |
| 1 | [Scene and geometry cache foundations](Scene-Interchange-and-Geometry-Cache.md) | [Report 1](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md) |
| 2 | [Native rendering and cache interpolation](Scene-Interchange-Batch-2.md) | [Report 2](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_02.md) |
| 3 | [Textured OpenUSD](Scene-Interchange-Batch-3.md) | [Report 3](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md) |
| 4 | [Blender scene fidelity](Scene-Interchange-Batch-4.md) | [Report 4](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md) |
| 5 | [Alembic animation and cache streaming](Scene-Interchange-Batch-5.md) | [Report 5](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md) |
| 6 | [Worker isolation and importer hardening](Scene-Interchange-Batch-6.md) | [Report 6](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_06.md) |
| 7 | [Editor registry, provenance and reimport](Scene-Interchange-Batch-7.md) | [Report 7](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_07.md) |
| 8 | [Release boundaries](Scene-Interchange-Batch-8.md) | [Report 8](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_08.md) |
| 9 | [USD skeletal animation bake](Scene-Interchange-Batch-9.md) | [Report 9](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_09.md) |
| 10 | [Editable USD rigs](Scene-Interchange-Batch-10.md) | [Report 10](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_10.md) |
| 11 | [Normals and blend shapes](Scene-Interchange-Batch-11.md) | [Report 11](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_11.md) |
| 12 | [Mapped rigs, inbetweens and scale interpolation](Scene-Interchange-Batch-12.md) | [Report 12](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_12.md) |
| 13 | [Morph-only and mixed animated scenes](Scene-Interchange-Batch-13.md) | [Report 13](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_13.md) |
| 14 | [Cooked morph controls](Scene-Interchange-Batch-14.md) | [Report 14](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_14.md) |
| 15 | [Baked and native deformation comparison](Scene-Interchange-Batch-15.md) | [Report 15](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md) |
| 16 | [Morphs across material partitions](Scene-Interchange-Batch-16.md) | [Report 16](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_16.md) |
| 17 | [Rigid and morph transform stacks](Scene-Interchange-Batch-17.md) | [Report 17](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_17.md) |
| 18 | [Skeleton ancestry and skin bindings](Scene-Interchange-Batch-18.md) | [Report 18](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_18.md) |
| 19 | [Inherited animation and face-varying normals](Scene-Interchange-Batch-19.md) | [Report 19](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_19.md) |
| 20 | [Inherited skin attributes](Scene-Interchange-Batch-20.md) | [Report 20](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_20.md) |
| 21 | [Indexed influences and morph animation](Scene-Interchange-Batch-21.md) | [Report 21](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_21.md) |
| 22 | [Dual-quaternion skinning](Scene-Interchange-Batch-22.md) | [Report 22](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_22.md) |
| 23 | [USD texture coordinates](Scene-Interchange-Batch-23.md) | [Report 23](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_23.md) |
| 24 | [Blender relative morphs](Scene-Interchange-Batch-24.md) | [Report 24](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_24.md) |
| 25 | [Alembic archive-local instances](Scene-Interchange-Batch-25.md) | [Report 25](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_25.md) |
| 26 | [Renderer linkage and worker lifecycle](Scene-Interchange-Batch-26.md) | [Report 26](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_26.md) |
| 27 | [Source-free release checks](Scene-Interchange-Batch-27.md) | [Report 27](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_27.md) |
| 28 | [Geometry cache playback latency](Scene-Interchange-Batch-28.md) | [Report 28](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_28.md) |
| 29 | [Character and PBR skinning latency](Scene-Interchange-Batch-29.md) | [Report 29](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_29.md) |

## Fixture provenance

See the [engine-authored OpenUSD fixtures](../tests/assets/interchange_usd/README.md) for regeneration details. For upstream sample descriptions and attribution, see [AnimatedTriangle](../tests/assets/interchange_usd_public/AnimatedTriangle-README.md), [BoxAnimated](../tests/assets/interchange_usd_public/BoxAnimated-README.md), [InterpolationTest](../tests/assets/interchange_usd_public/InterpolationTest-README.md), [RiggedFigure](../tests/assets/interchange_usd_public/RiggedFigure-README.md), [RiggedSimple](../tests/assets/interchange_usd_public/RiggedSimple-README.md), [RoughnessTest](../tests/assets/interchange_usd_public/RoughnessTest-README.md).

## Release semantics

The intended destination is not a DCC replacement or universal decoder. We distinguish (1) raw source support/versions and route, (2) faithfully represented game-engine semantics and explicitly refused/out-of-scope semantics, (3) source-independent cooked runtime, and (4) separately qualified editor, runtime and platform deployments. A native C++ adapter using a pinned SDK is not the same as an external authoring bridge. An SDK can decode a source schema that the runtime cannot faithfully represent. A correct importer must report such a gap, not silently lose required content.

A feature gate is PASS only with committed code, pinned corpus and measured test evidence at the qualifying revision. A platform gate is PASS only on that platform; WSL is Linux CPU evidence, not physical Linux Vulkan evidence. Planned work, a prior commit's results, and CI configuration without completed runs are not sign-off. The overall readiness alert requires all three format rows to be qualified, with representative real workflows rather than just the first bounded profiles.

## Source-specific feature gates

| ID | OpenUSD | Evidence required |
| --- | --- | --- |
| U-01 | All four containers | Equivalent ASCII/crate/auto extension/valid multi-member USDZ, matching normalized scene payload at same declared time, invalid signature/ZIP layout refused. |
| U-02 | Composition/resolution | Root activation/overrides, sublayer precedence/offset, internal/external references, variants/payloads, bounded graphs/cycles, repeated dependency identity, closed root-contained snapshots and no network/escaping paths. Unsupported authored arcs clearly denied. |
| U-03 | Geometry and hierarchy | Transforms, reflected/nonuniform normals/tangents, UV interpolation, material subset partitioning, triangulation, instances/visibility, original stable identity; changing topology distinct from skinned deformers. |
| U-04 | Materials and assets | PreviewSurface factors/textures and color-space/channel semantics, UV transforms and texture dependency safety; independent material reference comparison. Explicit policy for shader networks that cannot be translated. |
| U-05 | Animated scene | Independently measured sample clocks, composition offsets, transforms, deforming geometry, topology changes, USD skel or explicit documented alternative route; runtime seek/replay. |
| U-06 | Authoring and operations | Native source adapter versus installed SDK route clearly named; source unchanged, repeat/reimport, editable scene metadata where claimed, cancellable worker and isolated dependency handling. |

| ID | Blender | Evidence required |
| --- | --- | --- |
| B-01 | File/version compatibility | Declared supported versions/header/compression/platform combinations; actual Windows and Linux source files imported with pinned host; version mismatch diagnostics; no automatic installation or script execution. |
| B-02 | Mesh/scene identity | Multiple objects and mesh primitives, mirrored transforms, parent hierarchy, material split, evaluated geometry and supported modifier policy, units; all required scene geometry accounted for end-to-end. |
| B-03 | Material fidelity | Packed and permitted project-scoped image resources, PBR base/metal/rough/normal/emission/alpha as supported, data vs color sampling, UV seams; reject node graphs that cannot translate. |
| B-04 | Real animation | Multiple rigs, clips, rigid animation mixed with skinned deformation, poses at known reference times, morph/shape key policy and exact authored semantics vs bake; no silent lost objects or clips. |
| B-05 | Dependencies and trust | Linked resources and external path policy, parser/version/automatic execution protections, explicit trusted source workflow; malicious and untrusted access requires genuine isolation rather than reliance on script disabling. |
| B-06 | Runtime/authoring | Native source route versus external Blender conversion explicitly named, original blend remains editable; validated cooked .bchar and CPU/GPU scene playback without Blender. Reimport/new output and failure recovery. |

| ID | Alembic | Evidence required |
| --- | --- | --- |
| A-01 | SDK/storage variants | Exact pinned SDK and license, offline C++ build Windows/Linux; Ogawa, HDF5 only if independently supported; reject incorrect headers and unsupported variants. |
| A-02 | Polygon topology | Triangles/quads/concave planar polygons, normals/UV scopes, mirrored units/up/winding, changing topology/part counts, stable named face partitions, invalid boundaries rejected. |
| A-03 | Time and geometry schemas | Property-clock floor/exact sampling, negative/nonzero seconds, transforms, visibility, subdivision/curves/points/camera/material/velocity explicit support or route/diagnostic; independent authoring application numerical oracle. |
| A-04 | Runtime cache semantics | Default exact/hold, separately enabled continuous stable-topology interpolation with formally justified correspondence, safe fallback/discontinuity, repeated seeks and large out-of-core/streaming test. |
| A-05 | Reliability | Bounded aggregate archive/work/CPU allocation, malformed cases with no state publication/crash, cache reuse, source-free headless and native render on claimed platforms. |

## Shared acceptance gates

- **G-01 Real input and source provenance:** analytic input independent of importer implementation, actual DCC/SDK-generated fixture, plus independently authored licensed public corpus; exact source hash, expected numeric geometry, material and time oracle.
- **G-02 Transactional failure:** successful import, deliberately malformed source and malformed cooked container, subsequent good import/replay; source/output hashes unchanged; runner distinguishes expected refusal exit from crash, timeout and silent acceptance.
- **G-03 Security:** allowlisted file names/roots, resource budgets (decoded as well as encoded), malformed inputs, cancellation, dependency traversal/symlinks and race handling; process isolation against untrusted native library parsing. Neither CRC nor disabled auto-run certifies security.
- **G-04 Source-free runtime:** fresh extracted package contains only intended cooked assets and specified runtime dependencies. Runtime plays after deleting temporary source copies; no network or installed authoring SDK needed. Deterministic output/version compatibility.
- **G-05 Graphics and performance:** meaningful color/shadow/motion and numerical comparison for native Vulkan and D3D12 as claimed; CPU path remains usable; target hardware/OS matrix, large-scene budget, p50/p99 CPU/GPU frame time, peak memory, cancellation/recovery and repeated lifecycle. Software rendering is a separate row.
- **G-06 Operations:** explicit route/diagnostic at public CLI/editor entry points; source provenance, safe reimport/undo/reload where present; supported platform/SDK installation, clean package and reproducible usage.
- **G-07 Final qualification:** green relevant hosted compiler/CPU tests and recorded local real host/graphics evidence at exact revision; reviewed license and documented known limitations. No whole-format green check before each necessary gate is actually demonstrated.

## First evidence and release blockers

[Batch 1](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md) establishes actual raw input across all six extensions, clear bounded adapter profiles, native .bgcache exact authored sample semantics, source-free packages and Windows graphics. It does not satisfy all gates above. [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) defines general engine practices.

The Batch 2 qualification suite adds a deterministic process-level regression for cooked cache validation: 90 specific malformed cases from a tiny independently stored GLB-based valid cooked file, including header/version/length/CRC checks, truncations, forged semantic fields with recomputed CRC, NaN and invalid chronology, and fixed-seed bit flips. Windows and WSL Linux Batch 1 executables both rejected every case with documented refusal exit (not timeout or crash), then produced the original playback output after staging files were removed. The test is a regression, not arbitrary malformed vendor-parser fuzzing. Batch 2 binaries must rerun the same gate.

## Official semantic references

- [OpenUSD 26.11 USDZ specification](https://openusd.org/release/wp_usdz.html): container layout, alignment, package-relative resolution and package dependencies. [OpenUSD overview](https://openusd.org/release/api/_usd__overview_and_purpose.html): separate stage composition and asset-resolution responsibilities. [Official USD tools](https://openusd.org/release/toolset.html): use actual tooling for independent package construction rather than just rename files.
- [Blender scripting/security manual](https://docs.blender.org/manual/en/dev/advanced/scripting/security.html): automatic execution has a trust decision; disabling it does not sandbox every native parser operation. Use explicit supported version evidence, not a generic assertion about all blend files.
- [Alembic upstream source](https://github.com/alembic/alembic/tree/1.8.9/lib/Alembic): distinct schemas and property-specific sample data; storage support and geometry interpretation are separate. [Upstream reader factory](https://github.com/alembic/alembic/blob/1.8.9/lib/Alembic/AbcCoreFactory/IFactory.cpp) distinguishes archive backends.

Keep this matrix updated with exact batch report links and status evidence, not blanket statements. If a necessary profile changes, record the changed requirement and owner-approved scope explicitly.
