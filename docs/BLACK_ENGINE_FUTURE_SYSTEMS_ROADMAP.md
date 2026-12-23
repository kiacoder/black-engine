# Black Engine — Future Systems and Discoveries Roadmap

**Animation milestone:** [Batch 8](BLACK_ASSET_INTERCHANGE_BATCH_08.md) adds ordinary native Scene PBR GPU skeletal/morph animation, eight influences and import fidelity. Windows D3D12/Vulkan hardware and portable Linux CPU verified; physical Linux GPU, advanced rendering modes and cooked/editor runtime remain [Batch 9 gates](BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md).

**AI Creator research stage:** [Production research map](research/AI_CREATOR_PRODUCTION_RESEARCH_MAP_2026-12-21.md). The Blender fixture is a control; it does not qualify engine integration or model selection.

**Multimodal creator track (2026-12-21):** [design and prompt playbook](research/BLACK_ENGINE_AI_CREATOR_2026-12-21.md). The goal is real editable mesh, PBR, animation and scene output from text/image/audio through project-scoped tools. Start with one actor-ready prop and one audio cue fixture; editor and provider support remain proposed.

**MCP benchmark:** [Editable asset → playable game-object workflow](research/BLENDER_MCP_BLACK_ENGINE_BENCHMARK_2026-12-21.md).


## Research input: deterministic authoring first (2026-12-21)

Start with a scene patch that can be inspected, validated, committed and undone through the same operations as the editor. Defer a hosted editor, generative canvas and remote GPU work until the local [v1 release gates](BLACK_ENGINE_V1_RELEASE_GATES.md) pass. See the [video review](research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md) for the distinction between demos and qualification.


## Editor-ready data already available (2026-12-20)

Use the baked-sky scene getter/setter as the first reusable editor property group. Design validation, reset, undo, scene serialization and asset selection. The engine has typed scene state and a startup profile; there are no implemented editor controls yet.

[Project Horizon cumulus guide](PROJECT_HORIZON_CUMULUS_SKY.md)

2026-12-16. Durable record of the design discussion. All systems below are proposals, not implemented features. See [universal roadmap](BLACK_ENGINE_UNIVERSAL_ROADMAP.md) and [Linux roadmap](BLACK_ENGINE_LINUX_ROADMAP.md).

## Findings and decisions

- RHI graphics APIs and window-system integration are separate layers. Native Wayland/X11 Vulkan probes do not establish full renderer parity. Preserve Windows and finish Linux presentation first.
- The user wants development on consoles, mobile and VR, not just game export. Console-hosted creation can use data-driven projects and sandboxed scripts; native standalone publishing remains subject to platform rules. Unreal's desktop editor and console export are distinct from a native console editor; immersive editing has existing industry precedents. No novelty or universal support claim.
- Black Studio VR should offer miniature world editing, human-scale editing and precision object editing, sharing the same scene model and undo history as desktop.
- Black Compute should schedule independent build, test, asset, baking and rendering jobs. A console is not a plug-in GPU for a PC; remote workers require authorized applications and network scheduling. Real-time distributed rendering is a separate feasibility question, not promised.
- User reports a powerful CPU-only Ubuntu server; CPU/RAM/storage and available capacity have not been verified. Use it first for bounded Linux builds and tests, then CPU asset jobs and software rendering. Lavapipe/LLVMpipe/SwiftShader are correctness tools, not evidence of physical GPU performance. Embree is a CPU ray tracing library; OSMesa is an offscreen interface. Do not disturb existing server services or deploy without explicit authorization.
- Black Live shares projects, edits and previews across devices. Black Device Simulator tests synthetic input and capability limits without pretending to emulate proprietary hardware.
- No PlayStation, Xbox Series X or controller is available to the user; no headset assumed available. No mandatory hardware purchases. Apple development remains deferred indefinitely, with no paid Apple requirements. Use free tools, CI and opt-in community testers; real-device evidence and legitimate SDK access gate official claims.

## Execution order

Keep Linux and Windows regression work active. First establish a bounded CPU build worker and shared editor/project contracts; then simulator and desktop editor, remote jobs and sync, VR authoring simulation, mobile/handheld editor, and authorized console/VR hardware qualification. No production service changes, hardware purchase or release implied by this roadmap.

## Black Studio shared editor and console/mobile authoring (30 tasks)

- [ ] **FUT-STU-001** Separate editor document model from UI and renderer.
- [ ] **FUT-STU-002** Version scene schema and stable entity identifiers.
- [ ] **FUT-STU-003** Transactional command bus and undo/redo.
- [ ] **FUT-STU-004** Asset database and dependency graph.
- [ ] **FUT-STU-005** Crash recovery and autosave.
- [ ] **FUT-STU-006** Portable project format and migrations.
- [ ] **FUT-STU-007** Scene hierarchy and inspector.
- [ ] **FUT-STU-008** Transform gizmos and snapping.
- [ ] **FUT-STU-009** Material and lighting editor.
- [ ] **FUT-STU-010** Terrain and procedural editing.
- [ ] **FUT-STU-011** Animation timeline and cinematic camera.
- [ ] **FUT-STU-012** Visual scripting graph.
- [ ] **FUT-STU-013** Sandboxed interpreted scripting with quotas.
- [ ] **FUT-STU-014** Play-in-editor and resettable simulation.
- [ ] **FUT-STU-015** Portable editor UI layout and accessibility.
- [ ] **FUT-STU-016** Controller-first focus navigation.
- [ ] **FUT-STU-017** Keyboard/mouse and virtual keyboard input.
- [ ] **FUT-STU-018** TV safe-area and readable typography.
- [ ] **FUT-STU-019** Touch-first mobile editor layout.
- [ ] **FUT-STU-020** Offline project editing and import/export.
- [ ] **FUT-STU-021** Console-hosted project creation without PC.
- [ ] **FUT-STU-022** Xbox Developer Mode feasibility and resource limits.
- [ ] **FUT-STU-023** PlayStation editor feasibility gated by authorized SDK.
- [ ] **FUT-STU-024** Nintendo editor feasibility gated by authorized SDK.
- [ ] **FUT-STU-025** Steam Deck native editor qualification.
- [ ] **FUT-STU-026** Separate in-editor playable projects from standalone publishing.
- [ ] **FUT-STU-027** Console storage and suspend/resume.
- [ ] **FUT-STU-028** Platform policy review for user-created scripts and content.
- [ ] **FUT-STU-029** Shared desktop/mobile/console editor conformance.
- [ ] **FUT-STU-030** Volunteer real-device editor acceptance.

## Black Studio VR immersive authoring (30 tasks)

- [ ] **FUT-VR-001** Shared editor command bus XR adapter.
- [ ] **FUT-VR-002** OpenXR session and action lifecycle.
- [ ] **FUT-VR-003** Simulated head and hand poses.
- [ ] **FUT-VR-004** Stereo desktop preview.
- [ ] **FUT-VR-005** Ray and direct-grab selection.
- [ ] **FUT-VR-006** Two-hand translation rotation and scaling.
- [ ] **FUT-VR-007** World-scale miniature God Mode.
- [ ] **FUT-VR-008** Human-scale walkthrough editing.
- [ ] **FUT-VR-009** Precision object enlargement mode.
- [ ] **FUT-VR-010** Terrain sculpting brushes.
- [ ] **FUT-VR-011** Mesh sculpting and geometry editing.
- [ ] **FUT-VR-012** Spatial material painting.
- [ ] **FUT-VR-013** Lighting placement and live preview.
- [ ] **FUT-VR-014** Architecture construction and snapping.
- [ ] **FUT-VR-015** Spatial audio source placement.
- [ ] **FUT-VR-016** Character skeleton manipulation.
- [ ] **FUT-VR-017** Animation keyframe editing.
- [ ] **FUT-VR-018** Virtual camera and cinematic recording.
- [ ] **FUT-VR-019** Floating inspector and asset browser.
- [ ] **FUT-VR-020** Spatial visual scripting nodes.
- [ ] **FUT-VR-021** VR play/edit transition.
- [ ] **FUT-VR-022** Teleport and snap-turn comfort.
- [ ] **FUT-VR-023** Seated and standing accessibility.
- [ ] **FUT-VR-024** Hand tracking optional capability.
- [ ] **FUT-VR-025** Controller haptics and input remapping.
- [ ] **FUT-VR-026** Tracking loss and recenter recovery.
- [ ] **FUT-VR-027** Stereo performance and frame pacing.
- [ ] **FUT-VR-028** Multiplayer immersive editing integration.
- [ ] **FUT-VR-029** PC VR hardware acceptance.
- [ ] **FUT-VR-030** Standalone Android headset acceptance.

## Black Compute distributed processing (42 tasks)

- [ ] **FUT-CMP-001** Inventory Ubuntu CPU RAM disk network and existing service load before deployment.
- [ ] **FUT-CMP-002** Define isolated unprivileged worker account and workspace.
- [ ] **FUT-CMP-003** Pin compiler CMake and dependency versions.
- [ ] **FUT-CMP-004** Create reproducible Linux CPU build worker.
- [ ] **FUT-CMP-005** Configure bounded parallelism and memory budgets.
- [ ] **FUT-CMP-006** Implement authenticated job submission.
- [ ] **FUT-CMP-007** Use encrypted transport and scoped credentials.
- [ ] **FUT-CMP-008** Define versioned job manifest and capability advertisement.
- [ ] **FUT-CMP-009** Implement queue scheduler and worker heartbeat.
- [ ] **FUT-CMP-010** Implement cancellation timeout and retry policy.
- [ ] **FUT-CMP-011** Enforce CPU RAM disk and concurrency limits.
- [ ] **FUT-CMP-012** Restrict jobs to approved task types and isolated execution.
- [ ] **FUT-CMP-013** Content-addressed artifact and input storage.
- [ ] **FUT-CMP-014** Validate artifact hashes and provenance.
- [ ] **FUT-CMP-015** Collect logs and test reports.
- [ ] **FUT-CMP-016** Implement compilation and incremental cache jobs.
- [ ] **FUT-CMP-017** Implement shader compilation jobs.
- [ ] **FUT-CMP-018** Implement unit and conformance test jobs.
- [ ] **FUT-CMP-019** Implement Android and WASM cross-build jobs.
- [ ] **FUT-CMP-020** Implement asset conversion jobs.
- [ ] **FUT-CMP-021** Implement texture compression jobs.
- [ ] **FUT-CMP-022** Implement Black Mesh cluster generation jobs.
- [ ] **FUT-CMP-023** Implement procedural terrain jobs.
- [ ] **FUT-CMP-024** Implement deterministic physics batch jobs.
- [ ] **FUT-CMP-025** Evaluate CPU ray tracing and Embree licensing.
- [ ] **FUT-CMP-026** Implement CPU light baking tiles.
- [ ] **FUT-CMP-027** Implement offline cinematic frame jobs.
- [ ] **FUT-CMP-028** Implement Mesa Lavapipe Vulkan correctness worker.
- [ ] **FUT-CMP-029** Implement LLVMpipe and OSMesa OpenGL correctness worker.
- [ ] **FUT-CMP-030** Evaluate SwiftShader optional worker.
- [ ] **FUT-CMP-031** Implement screenshot comparison and visual validation.
- [ ] **FUT-CMP-032** Separate software-rendering results from hardware performance.
- [ ] **FUT-CMP-033** Implement GPU worker capability and backend selection.
- [ ] **FUT-CMP-034** Implement local Windows GPU worker with thermal limits.
- [ ] **FUT-CMP-035** Investigate authorized Xbox compute worker restrictions.
- [ ] **FUT-CMP-036** Investigate authorized PlayStation compute worker restrictions.
- [ ] **FUT-CMP-037** Design network latency and transfer cost accounting.
- [ ] **FUT-CMP-038** Implement distributed job aggregation and deterministic seeds.
- [ ] **FUT-CMP-039** Test interrupted workers and corrupt artifacts.
- [ ] **FUT-CMP-040** Document local-only deployment and rollback.
- [ ] **FUT-CMP-041** Measure CPU server baseline before throughput claims.
- [ ] **FUT-CMP-042** Qualify end-to-end remote build and artifact retrieval.

## Black Live cross-device development (18 tasks)

- [ ] **FUT-LIVE-001** Define project sync protocol and version negotiation.
- [ ] **FUT-LIVE-002** Authenticate and pair devices with explicit approval.
- [ ] **FUT-LIVE-003** Encrypt transport and scope project access.
- [ ] **FUT-LIVE-004** Content-addressed asset transfer and delta sync.
- [ ] **FUT-LIVE-005** Versioned scene command replication.
- [ ] **FUT-LIVE-006** Conflict detection and merge policy.
- [ ] **FUT-LIVE-007** Offline edits and reconnection.
- [ ] **FUT-LIVE-008** Remote play preview and input routing.
- [ ] **FUT-LIVE-009** Remote logs and crash diagnostics.
- [ ] **FUT-LIVE-010** Live material and scene updates.
- [ ] **FUT-LIVE-011** Safe hot reload and rollback.
- [ ] **FUT-LIVE-012** Collaborative presence and ownership.
- [ ] **FUT-LIVE-013** Multiplayer editing permissions and audit log.
- [ ] **FUT-LIVE-014** Bandwidth limits and resumable transfer.
- [ ] **FUT-LIVE-015** Desktop-to-mobile preview qualification.
- [ ] **FUT-LIVE-016** Desktop-to-console preview qualification when authorized.
- [ ] **FUT-LIVE-017** Desktop-to-VR editing continuity.
- [ ] **FUT-LIVE-018** Cross-device project compatibility and recovery tests.

## Black Device Simulator and zero-purchase qualification (20 tasks)

- [ ] **FUT-SIM-001** Define declarative device capability profiles.
- [ ] **FUT-SIM-002** Simulate controller buttons axes deadzones and disconnects via keyboard.
- [ ] **FUT-SIM-003** Simulate touch multitouch gestures and rotation.
- [ ] **FUT-SIM-004** Simulate VR head and controller poses.
- [ ] **FUT-SIM-005** Simulate stereo views and tracking loss.
- [ ] **FUT-SIM-006** Simulate TV safe area and focus navigation.
- [ ] **FUT-SIM-007** Simulate screen sizes DPI and aspect ratios.
- [ ] **FUT-SIM-008** Enforce configurable memory and storage budgets.
- [ ] **FUT-SIM-009** Model feature availability and fallback selection.
- [ ] **FUT-SIM-010** Simulate suspend resume and lifecycle events.
- [ ] **FUT-SIM-011** Inject network latency loss and disconnection.
- [ ] **FUT-SIM-012** Test low-resource and headless modes.
- [ ] **FUT-SIM-013** Automate input replay and golden scene tests.
- [ ] **FUT-SIM-014** Label synthetic performance separately from hardware.
- [ ] **FUT-SIM-015** Maintain free SDK and CI availability matrix.
- [ ] **FUT-SIM-016** Document no mandatory hardware purchases and no Apple costs.
- [ ] **FUT-SIM-017** Recruit opt-in community testers with reproducible builds.
- [ ] **FUT-SIM-018** Record device model driver runtime and test evidence.
- [ ] **FUT-SIM-019** Require real hardware for official compatibility claims.
- [ ] **FUT-SIM-020** Require restricted SDK approval and prohibit unauthorized workarounds.

## Inventory

140 new tasks across 5 areas. Combined inventory: 1171 entries (746 historical + 64 LNX + 221 UNI + 140 FUT). Cross-track dependencies overlap; these are not completed features or unique implementation efforts.

## Batch 9 asset runtime qualification (2026-12-22)

Native cooked .bchar static/animated assets, BSX v3 eight-influence storage, native Win32 character inspector, per-actor GPU residency lifecycle and licensed interchange corpus now have scoped acceptance evidence. The 11-asset offline Windows package passed 46/46 entry checks on RTX 4060 Vulkan/Direct3D 12 CPU/GPU paths; the identical cooked assets passed Linux CPU playback. Full format conformance, arbitrary source curves, full rig/mesh authoring, advanced animated render modes, clean-machine packaging and physical Linux graphics remain open. BAP-F001/F002/F003 are not marked fully complete. See [Batch 9 evidence](BLACK_ASSET_INTERCHANGE_BATCH_09.md).

## Batch 10: asset production qualification (2026-12-22)

Cooked .bchar v2 preserves supported native glTF curves exactly (v1 reader compatibility); FBX adds authored event/STEP boundary sampling and mixed rigid/skinned geometry. Core UV1 and shared OBJ/MTL material UV transforms expanded; native inspector now supports additive existing-bone TRS keys, numeric normalized vertex weights, clip transitions and persistent undo/redo. Static CRT, independent Fox GLB, dense 32-actor Scene PBR tests and source-independent offline archive verification were added. Windows and Linux CPU/headless suites are green; full specification coverage, rig/topology/paint-brush authoring, diverse clean retail GUI and physical Linux GPU remain unqualified. See [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md).

## Native interchange lessons and reusable qualification (2026-12-22)

GLB, glTF, FBX, OBJ and MTL are complete at the owner-approved native importer milestone. Ten batches established the validated CPU reference, native GPU residency and ordinary Scene PBR shadow parity, .bchar v2 native glTF curves / FBX event-aware sampling, versioned storage, real Win32 bone-key/weight editability and a verified source-free package. Batch 10 passed 58/58 Windows archive entry checks, 18/18 native tests, 33/33 CPU cases on each OS, and both hosted CI workflows. Full-spec semantics, independent clean retail GUI and physical Linux graphics remain open.

[Engineering retrospective](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md)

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

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

### Sensei environment workflow: implementation research (2026-12-23)

[Source audit and Black Engine transfer plan](research/SENSEI_ENVIRONMENT_WORKFLOW_AUDIT_2026-12-23.md) records the pinned workflow, reference/camera/object-mask comparisons, scoped transactions, geometry and material gates, bounded review loops, editable kit contracts and future benchmark acceptance criteria. These are research targets, not shipped features; scene-interchange qualification remains independent. No external generation was run.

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
