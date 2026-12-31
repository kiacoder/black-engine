# Black Engine — next engineering checkpoint

**Two roadmaps:** [Black Forge - development tasks](BLACK_FORGE_TASK_ROADMAP.md) and [Bug Towers - audit findings](PUBLIC_ISSUES.md). Keep task progress and bug status separate.

## Immediate GPU task - 30 December 2026

The [final GPU qualification](GPU_SHADOW_QUALIFICATION_2026-12-30.md) is published at 02bc48e: 43/43 native CTests, shadow-enabled v47 parity and 10/10 hosted push workflows plus the dynamic main check passed. Record the scoped #7 repair and #8 investigation separately; do not promote unrelated audit IDs. Continue outstanding shadow quality, physical-device and renderer coverage without lowering gates.

Current engineering checkpoint: 30 December 2026. Project version **0.1.0** (development preview). See [current implementation status](CURRENT_STATUS.md) for verified scope and [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) for active development tasks, [Bug Towers](PUBLIC_ISSUES.md) for audit findings, and [dated Black-Mesh detail and evidence](BACKEND_OPEN_TASKS.md) for subsystem context. [Complete prior working document (immutable e1d3afd snapshot)](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/NEXT.md) preserves all prior dated plans and their measurements.

## Continue from actual source and evidence

1. Reconcile the [public issue register](PUBLIC_ISSUES.md) against the current source, exact CI results and the [December retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md). Preserve exact IDs; separate reported issues, feature gaps, pending qualification and verified fixes. Reopen only on new evidence.
2. Keep the historical D3D12 intermittent crash (BE-001) open until its cause can be attributed. Preserve symbols, debug/DRED evidence and actual device teardown results. Do not induce physical device loss or claim arbitrary driver-hang recovery.
3. Prioritize remaining confirmed GPU/renderer and core correctness findings. Preserve existing CPU and GPU paths and use focused native regressions before full test runs. No new feature claim from a passing compile.
4. Keep experimental browser scope explicit. Both SDKs 4.0.9 and 7.0.0 have actual local WebGPU runtime proof on exact CI artifacts; hosted runners lacking a GPU adapter record NOT RUN. Use [the repeatable artifact replay procedure](PLATFORM_BUILD.md#experimental-browser-preview) and do not claim native production scene parity.
5. For scene/interchange work use the [essential format milestone](BLACK_ASSET_PIPELINE_ROADMAP.md), [qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) and [scene interchange production gates](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md). Distinguish supported profiles from full conformance.
6. Revisit BVG V58 residual masks and p99 using the existing evidence and fixed gates. [BVG current evidence](BVG_CURRENT_EVIDENCE.md). No threshold relaxation or arbitrary baseline promotion.
7. Monitor the Pillow advisory for an official patched release; do not silence the remaining Dependabot alert or remove features to fake a clean report.
8. Keep CMake product version, preview tags, scene/demo versions and subsystem checkpoint counters distinct; no version bump merely to close a documentation issue. [Version identity](VERSION_POLICY.md).

9. Continue the [source-only native level editor](BLACK_ENGINE_EDITOR.md): verify selection outline on complex geometry (including stray interior edges), native physical-GPU interaction, capture-time conflicts across background saves and load jobs, full active-user autosave behavior, arbitrary asset import/cook, project asset identities and GPU streaming. Keep the released Horizon package separate. Do not equate the earlier NVDA/high-contrast test with whole-product accessibility certification.
10. Keep [benchmark evidence](PUBLIC_BENCHMARKS.md) tied to exact fixtures, hardware, commit and scope; measure full end-to-end UI/disk latency separately from the isolated CPU encode/decode improvements. Design the future native engine MCP only after the editor API and command transactions are stable.

11. Continue [Black Echo](BLACK_ECHO_AUDIO_ROADMAP.md) from verified late-room reverb, Scene bindings and room selection: classic PCM WAV decode now locally qualified; RF64, other codecs and streaming, anti-aliased conversion, persistent editor components, room portals, optional GPU propagation and non-Windows device/HRTF qualification. Preserve basic CPU playback and avoid claiming physical acoustics.

## Verification workflow

Use [platform build instructions](PLATFORM_BUILD.md). Record the actual source revision, target adapter/SDK, test command, explicit test result and any skips. A dated local experiment does not establish hosted or cross-platform equivalence. If a hardware prerequisite is unavailable, state the gap rather than lowering the gate or substituting a different backend.

The [v1 acceptance gates](BLACK_ENGINE_V1_RELEASE_GATES.md) remain the route to a production claim. [Repository research](../research/README.md) is evidence and proposed design, not an automatic feature backlog. Leave original experiments and historical reports intact; replace this concise checkpoint as work advances.
