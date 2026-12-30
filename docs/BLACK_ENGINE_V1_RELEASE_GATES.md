# Black Engine v1: proposed release gates

**Roadmap consolidation (2026-12-30):** [Black Forge](BLACK_FORGE_TASK_ROADMAP.md) is the unified development task inventory. This document retains detailed scope, original IDs and dated evidence; reconcile task status in the Forge. [Bug Towers](PUBLIC_ISSUES.md) remains separate.

## 29 December 2026 editor checkpoint

The source editor now implements hierarchy, bounded project authoring, V5/V7/V8 storage and checked background save/open/recovery. This advances the proposed gate but does not establish full-tool accessibility, arbitrary imported-content conformance, cross-platform production rendering, large-scale latency or crash/power-cut behavior. The published playable package predates the new editor; do not promote source changes into a release claim. See [native editor evidence](BLACK_ENGINE_EDITOR.md), [public benchmark scope](PUBLIC_BENCHMARKS.md) and [current reported issues](PUBLIC_ISSUES.md).

## Audit checkpoint (2026-12-25)

100/179 scoped audit findings are verified at [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8); 79 GPU/Core records carry over. Native Windows minimal visible Scene Editor and actual assistive-technology qualification now exist, but persistent asset/project authoring, nested scene editing, arbitrary tool accessibility, broader backend and production gates below are not closed by this narrow milestone. [Retrospective and exact evidence](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

**Project history:** [Founding dates, development phases and evidence](BLACK_ENGINE_HISTORY.md) · [288-commit historical ledger](BLACK_ENGINE_COMMIT_LEDGER_2026-12-22.md).

**Planning checkpoint, 21 December 2026.** This is a proposed scope for an independent engine, not a feature announcement. Current implementation evidence belongs in [Current status](CURRENT_STATUS.md). See the [Epic source and papers review](research/UNREAL_59_ENGINE_LESSONS_2026-12-21.md) and [two video reviews](research/UNREAL_SENSEI_VIDEO_REVIEW_2026-12-21.md).

| Order | Smallest reviewable deliverable | Acceptance evidence |
| --- | --- | --- |
| 1 | Import three neutral assets and show one editable test scene. Put the existing sky controls in the first panel. | Verify axes, units, pivots, bounds and material channels from Blender to a real engine view. Pin the camera and weather time for visual comparison. Confirm undo/redo, invalid edit rejection, and untouched save on cancel. |
| 2 | Save, reopen, cook and package that same scene. | Restart from the saved profile; prove two scenes share stable asset identities across a rename. Corrupt/missing inputs fail loudly, preserving the previous bundle. Run the package from an empty directory without the authoring checkout or Blender. |
| 3 | Make stalls and render-state errors diagnosable. | Add a graph dump and aliasing-off reference; compare images through resize and frames in flight. Separate cold PSO misses, compile time, upload time and waits. Record p95/p99, adapter, peak memory, and an asset or pass ID where possible. |
| 4 | Qualify advertised targets independently. | Match the primary Windows Vulkan route against a D3D12 startup/first-pixel/resize control. Keep the existing Linux track separate: production native Linux GPU graphics is unsupported in this development preview; physical hardware and renderer qualification must pass before any support claim. Web preview needs its own input, memory, browser and payload gates; no desktop parity claim. |

**Not release blockers:** a 5M line count, a new full editor framework, giant streaming worlds, generative art services, a render farm, advanced animation generation, Nanite- or Lumen-class features, or every target on the roadmap. Keep original demos and archived negative results; this scope does not promote or remove them.

**Testing rule:** introduce thresholds from a measured baseline before comparing an optimization. Show what failed, what was untested, and where the quality threshold came from. Report generated lines apart from maintained code.

**Future inventory:** [Black Asset Pipeline](BLACK_ASSET_PIPELINE_ROADMAP.md) lists all 98 selections. They are not all v1 release blockers; the narrow first three-prop import/cook/reopen workflow remains the gate.

## Blender Lab and community MCP dual benchmark (2026-12-23)

A complete 1,766-cue English caption review of Unreal Sensei's 70-minute tutorial identified the separate official Blender Lab MCP; local Blender 5.2/5.3 add-ons are the Siddharth Ahuja community implementation. The prior audit remains valid for community source only. The new dual benchmark freezes both source implementations, evaluates identical isolated scene fixtures through actual MCP calls, records editability, latency, numeric/render parity, errors and capability limits, and separates transport tests from AI art quality. The creator roadmap now explicitly prioritizes reference selection, segmented asset manifests, graybox, editable modular geometry, local catalog reuse, typed material variants, scoped repair, native runtime proof and opt-in external generation. No new production readiness claim. [Detailed source review and protocol](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

## Measured MCP and Marso benchmark results (2026-12-23)

The controlled Windows benchmark ran four real MCP sessions using identical Blender scripts and reverse order; all exported the same GLB bytes, identical independent editable geometry/animation data, and zero pairwise render pixel differences. Query medians approximately 51-54 ms on both. Official Lab provided 26 negotiated tools and community 13; different scope, not capability ranking. Marso source inventory 34 skills; four reviewed local helpers tested without external provider access, including an observed nonfinite-box validation gap. Production and AI visual generation claims remain unqualified. [Measured report](research/BLENDER_MCP_DUAL_BENCHMARK_2026-12-23.md).

Related evidence · [Native import test history](BLACK_ASSET_PIPELINE_ROADMAP.md#native-importer-evidence) · [Native importer milestone](BLACK_ASSET_PIPELINE_ROADMAP.md#essential-native-import-milestone-complete-2026-12-22) · [Scene interchange reports by batch](../wiki/Scene-Interchange-Production-Gates.md#evidence-by-batch)
