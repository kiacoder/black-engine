# Scene interchange production acceptance matrix

**Roadmap consolidation (2026-12-30):** [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) is the unified development task inventory. This document retains detailed scope, original IDs and dated evidence; reconcile task status in the Forge. [Bug Towers](PUBLIC_ISSUES.md) remains separate.

Date: 2026-12-22 | Scope: BAP-F004 (OpenUSD .usd/.usda/.usdc/.usdz), BAP-F005 (.blend), BAP-F006 (.abc). All three remain open. No completed gate can be inferred from extension detection, a single rendered asset, a successful third-party process, or an unchecked roadmap row changing by itself.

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

[Batch 1](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_01.md) establishes actual raw input across all six extensions, clear bounded adapter profiles, native .bgcache exact authored sample semantics, source-free packages and Windows graphics. It does not satisfy all gates above. [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) defines general engine practices.

The Batch 2 qualification suite adds a deterministic process-level regression for cooked cache validation: 90 specific malformed cases from a tiny independently stored GLB-based valid cooked file, including header/version/length/CRC checks, truncations, forged semantic fields with recomputed CRC, NaN and invalid chronology, and fixed-seed bit flips. Windows and WSL Linux Batch 1 executables both rejected every case with documented refusal exit (not timeout or crash), then produced the original playback output after staging files were removed. The test is a regression, not arbitrary malformed vendor-parser fuzzing. Batch 2 binaries must rerun the same gate.

Batch 3 adds bounded image/material and local payload/offset semantics, genuine Blender USD exports, original public assets and exact native material/cache receipts. All three archived Batch 3 CI workflows passed. It strengthens U-01/02/03/04/05 and G-01/04/05 evidence for its bounded routes, not full USD semantics. [Batch 3 results](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_03.md).

Batch 4 closes the prior missing exact Linux Blender-host proof for the bounded source profile (B-01, not the general version matrix), adds evaluated static topology (B-02), genuine opt-in compressed file support with common preflight (B-01/B-05), and separate skin palettes with independent numerical/cooked checks (B-04/B-06). Blender source handling remains external, explicit and trusted-local; dependencies/hostile input isolation and editor/reimport remain unsatisfied. Physical Linux GPU is still a separate open gate. [Batch 4 results](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Official semantic references

- [OpenUSD 26.11 USDZ specification](https://openusd.org/release/wp_usdz.html): container layout, alignment, package-relative resolution and package dependencies. [OpenUSD overview](https://openusd.org/release/api/_usd__overview_and_purpose.html): separate stage composition and asset-resolution responsibilities. [Official USD tools](https://openusd.org/release/toolset.html): use actual tooling for independent package construction rather than just rename files.
- [Blender scripting/security manual](https://docs.blender.org/manual/en/dev/advanced/scripting/security.html): automatic execution has a trust decision; disabling it does not sandbox every native parser operation. Use explicit supported version evidence, not a generic assertion about all blend files.
- [Alembic upstream source](https://github.com/alembic/alembic/tree/1.8.9/lib/Alembic): distinct schemas and property-specific sample data; storage support and geometry interpretation are separate. [Upstream reader factory](https://github.com/alembic/alembic/blob/1.8.9/lib/Alembic/AbcCoreFactory/IFactory.cpp) distinguishes archive backends.

Keep this matrix updated with exact batch report links and status evidence, not blanket statements. If a necessary profile changes, record the changed requirement and owner-approved scope explicitly.

## Scene interchange Batch 4 (2026-12-22)

Batch 4 qualifies the exact Blender 5.2.2 host on both Windows and WSL Linux, explicitly opted-in seekable Zstd source containers, bounded evaluated Mirror/Array/Triangulate geometry and independently animated rig palettes. It retains source-free native playback and exact Blender/engine validation. BAP-F005 remains open for broader semantics, version matrix, dependency isolation and editor/reimport qualification. [Detailed Batch 4 evidence](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_04.md).

## Blender 5.3 compatibility target (2026-12-22)

Blender 5.3.0 released 2026-11-10 ([official Blender 5.3 release](https://www.blender.org/releases/5-3/)). Track it as an explicit second compatibility target alongside 5.2 LTS (including newer maintenance builds). The tested pin remains 5.2.2 d13f752e3b9c; do not broaden the file-header/host allowlist without testing actual 5.3-created raw and compressed files, re-exported geometry/PBR/multi-rig fidelity, malformed refusals and source-free outcomes on Windows and Linux. New 5.3 scene types (including Gaussian splats) need a separate explicit semantic lane, not silent mesh substitution.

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
