# Black Engine — documentation map

**Two roadmaps:** [Black Forge - development tasks](BLACK_FORGE_TASK_ROADMAP.md) and [Bug Towers - audit findings](PUBLIC_ISSUES.md). Keep task progress and bug status separate.

Black Engine is a **development preview**. Declared project version 0.1.0, distinct from demo and research checkpoints: [version policy](VERSION_POLICY.md). The [public README](../README.md) is the showcase, build and preview entry point.

## Current source of truth

| Goal | Start here |
| --- | --- |
| Understand implementation and verified scope | [CURRENT_STATUS](CURRENT_STATUS.md) |
| Final physical RTX 4060 shadow/terrain evidence | [GPU qualification](GPU_SHADOW_QUALIFICATION_2026-12-30.md) |
| Documentation audit method, evidence and remaining limits | [December 30 documentation review](DOCUMENTATION_REVIEW_2026-12-30.md) |
| December 24–25 audit, exact repair IDs, CI, mistakes/lessons | [Engineering retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md) |
| Native level editor and portable project formats | [Editor guide](BLACK_ENGINE_EDITOR.md), [editor wiki](../wiki/Native-Level-Editor.md) |
| Known bugs, dated benchmarks and live CI | [Public issue register](PUBLIC_ISSUES.md), [benchmarks](PUBLIC_BENCHMARKS.md), [Black Engine website](https://kiacoder.github.io/black-engine/) |
| Optional model-independent typed scene API | [Black Intelligence V1](BLACK_INTELLIGENCE.md) |
| Audio engine and environmental acoustics | [Black Echo roadmap](BLACK_ECHO_AUDIO_ROADMAP.md), [audio wiki](../wiki/Black-Echo-Audio.md) |
| Continue active engineering | [NEXT](NEXT.md), [AI handoff](AI_HANDOFF.md), [GPU qualification handoff](GPU_QUALIFICATION_HANDOFF_2026-12-30.md), [Black Forge task roadmap](BLACK_FORGE_TASK_ROADMAP.md), [dated Black-Mesh detail and evidence](BACKEND_OPEN_TASKS.md) |
| Build and qualify platforms | [Platform build guide](PLATFORM_BUILD.md), [Linux capability status](BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md), [RHI hosting contract](RHI_HOSTING_CONTRACT.md) |
| Rules and architecture | [Master plan / Article Zero](MASTER_PLAN.md), [RHI](RHI_CONTRACT.md), [FrameGraph](FRAME_GRAPH_CONTRACT.md) |
| Unresolved risks and claims | [Known failures](KNOWN_FAILURES.md), [v1 release gates](BLACK_ENGINE_V1_RELEASE_GATES.md), [master roadmap](BLACK_ENGINE_MASTER_ROADMAP.md) |
| Explore / play Project Horizon | [Mountain-base run guide](PROJECT_HORIZON_CUMULUS_SKY.md), [public preview and availability](PUBLIC_PREVIEW.md), [Project Horizon gallery](PROJECT_HORIZON_GALLERY.md) |
| Public website and 3D geometry lab | [Showcase and SEO maintenance](PUBLIC_WEBSITE.md) |
| Learn graphics and physics | [Graphics workshop](../wiki/Learn.md), [2D examples](../wiki/2D-and-Vector-Rendering.md#engine-examples), [2D physics](2d/physics2d.md), [3D Crate Lab](3d/crate_lab.md) |
| Research systems and demos | [Research index](../research/README.md), [research to practice](RESEARCH_TO_PRACTICE.md), [case studies](../wiki/Black-Engine-Case-Studies.md) |

## Asset and scene pipelines

- [Asset pipeline roadmap](BLACK_ASSET_PIPELINE_ROADMAP.md), owner-approved essential format milestone, [qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md), [engineering lessons](BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md).
- [Batch 10 native interchange evidence](BLACK_ASSET_INTERCHANGE_BATCH_10.md), [Batch 9 acceptance plan](BLACK_ASSET_INTERCHANGE_BATCH_09_PLAN.md), [Batch 8 ordinary native PBR animation/fidelity](BLACK_ASSET_INTERCHANGE_BATCH_08.md), [Batch 7 GPU resident animation](BLACK_ASSET_INTERCHANGE_BATCH_07.md). Prior reports keep their historical status.
- [Scene interchange reports by batch](../wiki/Scene-Interchange-Production-Gates.md#evidence-by-batch), [production gates](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md), [Blender 5.3 qualification](BLACK_ASSET_SCENE_INTERCHANGE_BLENDER_53.md), [public inventory](../wiki/Public-Document-Inventory.md).
- [AI Creator research](../wiki/AI-Creator-Research.md), [benchmark protocol](research/AI_CREATOR_BENCHMARK_PROTOCOL.md), [editor design](BLACK_ENGINE_V1_RELEASE_GATES.md). Research is not an implemented general AI editor.

## Engineering references

- Before changing tools or shaders, check the [Python CLI contract](PYTHON_TOOL_CLI_CONTRACT.md) and [shader sync policy](SHADER_SYNC_POLICY.md).
- For platform investigations, compare the [Linux dependency audit](BLACK_ENGINE_LINUX_DEPENDENCY_AUDIT.md) and [RHI audit](BLACK_ENGINE_RHI_AUDIT.md) with the current platform guides above.
- For historical reproductions, see the BVG repair reports for [v35](BLACK_ENGINE_BVG_REPAIR_V35.md) and [v36](BLACK_ENGINE_BVG_REPAIR_V36.md) and the [December 11 Horizon playtest changes](PROJECT_HORIZON_PLAYABLE_POLISH_2026-12-11.md).

## Project history and maintenance

[Development history](BLACK_ENGINE_HISTORY.md) — [288-commit historical ledger, pinned Dec 22 snapshot](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md) — [archive index](archive/INDEX.md) — [repository size methodology](REPOSITORY_SIZE.md) — [repository storage and clone policy](REPOSITORY_STORAGE_POLICY.md).

Current pages are concise maintained checkpoints: CURRENT_STATUS is the implementation snapshot, NEXT the continuation, AI_HANDOFF the engineering workflow. Keep detailed evidence in one canonical report. Older snapshots are available via immutable Git links, not copied into every live page. Existing dated material remains historical and must not be reinterpreted as current qualification.

For document changes use the [editorial guide](DOCUMENTATION_STYLE.md) and [pull request template](../.github/PULL_REQUEST_TEMPLATE.md). Tracked relative file links must resolve in a clean clone. Local raw capture paths are identified as local-only text, never misleading public links. [Licensing](LICENSING.md) and [third-party dependency notices](../THIRD_PARTY_NOTICES.md) describe scope.

[Complete prior working document (immutable e1d3afd snapshot)](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/README.md) retains the previous extensive documentation navigation and dated notes.

**Test and diagnostic contracts:** [Python test inventory](PYTHON_TEST_INVENTORY.md) | [CPU parser testing](CPU_PARSER_TESTING.md) | [Windows crash diagnostics](CRASH_DIAGNOSTICS.md).
