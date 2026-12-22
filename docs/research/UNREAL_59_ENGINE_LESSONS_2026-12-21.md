# What Black Engine should learn from Unreal Engine 5.9

**Research pass 01 · 2026-12-21 · Black Engine baseline `8a1570b` · no runtime changes**

**Recommendation:** Make Black Engine v1 the first version that can reliably **import, edit, save, reopen, cook, and ship a small 3D project** from a clean checkout. Make Windows Vulkan that first proof; require a matched D3D12 smoke before calling it a supported v1 backend. Keep the existing Linux work on its own milestones. Do not equate any test fixture with platform-wide support.

The published snapshot counts **1,137,621 physical tracked text lines**, including **786,134 generated shader-header lines**, **27,006 Markdown lines**, and **249,863 nonblank source lines** including comments, tests, samples and tools. These measures overlap and are not additive. Track 5M as an optional scale milestone, not a feature quota or release gate. The release dashboard should show completed workflows, crash-free runs, tail frame times, build reproducibility and supported backend/driver pairs. Keep generated text, dependencies, tests, docs and hand-authored runtime/tool code separately labeled.

## What was actually reviewed

- The public [Unreal Engine 5.9.0 release source](https://github.com/UnrealEngine/UnrealEngine/tree/3eff67728f3af055923319b71972e86b39cc77bd) was pinned to `3eff67728f3af055923319b71972e86b39cc77bd`. This was a targeted source review, not a full clone, build, performance test or audit of Unreal.
- Epic's current [source-access FAQ](https://www.unrealengine.com/ue-on-github?lang=en-US) and [5.9 licensing announcement](https://www.unrealengine.com/news/whats-changing-in-the-unreal-engine-eula-with-5-9) distinguish studying techniques from licensing Unreal code itself. For this 0BSD project, keep the Epic implementation out of the repo: no copying source, shaders, assets or licensed code into Black Engine. Use independently written design and tests. The pinned links and notes are the handoff.
- Five original PDFs are archived outside the checkout. The adjacent manifests record retrieval URLs, page counts, file digests and useful page hits. Search hits are navigation aids, not claims that all pages were read.

Four official documentation HTML snapshots are in the adjacent `reference-docs` folder. Epic's blog and three issue-tracker pages were read online but refused the direct archival request; their source links remain in the report. HTML snapshots are reference captures and may require internet access for site styling.

## 1. Observe the renderer before expanding it

**Epic evidence:** [RenderGraphBuilder.h](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Runtime/RenderCore/Public/RenderGraphBuilder.h#L72), [RenderGraphBuilder.cpp](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Runtime/RenderCore/Private/RenderGraphBuilder.cpp#L1375), and [RenderGraphValidation.cpp](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Runtime/RenderCore/Private/RenderGraphValidation.cpp#L589) separate the pass declaration, compilation/barrier work and validation paths. Epic's [RDG guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/render-dependency-graph-in-unreal-engine) describes immediate execution, graph visualization and switches to isolate transient-resource artifacts. [Frostbite's GDC talk](https://media.gdcvault.com/gdc2017/Presentations/ODonnell_Yuriy_FrameGraph.pdf) explains why overlapping queues can extend resource lifetimes and increase peak memory; it is a separate EA source, not Epic code.

**Black Engine already has:** [FrameGraph contract](../FRAME_GRAPH_CONTRACT.md), compiled transitions, descriptor-compatible aliasing, a fence-aware allocation ring, and [BEP-002 schedule caching](../BLACK_ENGINE_BEP002_FRAME_GRAPH_CACHE.md). Its isolated scheduling benchmark improved dramatically without a proven whole-frame gain. Do not rewrite this just to look like Unreal.

**Proposal:** add a deterministic graph dump with pass name, inputs/outputs, declared/observed access, resource lifetimes, alias slots, transition and fence events, plus a bounded **aliasing-off** reference mode for a tiny fixture. Replay resize and two/three in-flight frames. Require identical output between normal and no-alias runs on a known scene, deliberate invalid plans rejected, and explicit peak transient bytes for both modes. Keep multi-queue work deferred until a representative trace shows why it is needed.

## 2. Make first-use shader stalls explainable

**Epic evidence:** [ShaderPipelineCache.cpp](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Runtime/RenderCore/Private/ShaderPipelineCache.cpp#L65) has distinct batch sizes and progress accounting. [PipelineStateCache.cpp](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Runtime/RHI/Private/PipelineStateCache.cpp#L5012) separates a precache request from lookup/completion. Epic's [shader-stutter account](https://www.unrealengine.com/tech-blog/game-engines-and-shader-stuttering-unreal-engines-solution-to-the-problem) explains why manually collected cache coverage was a poor fit for Fortnite and why asynchronous compilation still trades CPU, RAM and startup time for fewer stalls.

**Documented failures, translated into independent tests:**
- [UE-413325](https://issues.unrealengine.com/issue/UE-413325), marked fixed for 5.9: a depth-pass cache key used 1 sample while runtime used the configured MSAA count. Where Black Engine supports the two sample configurations, prove a cache warmup and first draw share the same descriptor; assert that 1× and 4× cannot alias. Audit blend, depth, formats, layouts and shader versions by the same rule.
- [UE-404796](https://issues.unrealengine.com/issue/UE-404796), marked fixed: a component could unregister, lose its precache state, and re-register without running the initial load path. Exercise unload → reattach → draw in a **packaged** Black Engine fixture, not just editor preview.
- [UE-204070](https://issues.unrealengine.com/issue/UE-204070) is a vendor/configuration-sensitive PSO hang report. A good NVIDIA result alone does not qualify every vendor or graphics configuration.

**Proposal:** inventory current PSO producers before creating a cache. Start with one renderer path and one canonical descriptor used by creation and warmup. Log hit, missing descriptor, compile and wait separately; record cold and warm runs with the same settings on Vulkan and D3D12. Report startup-to-first-pixel and frame p95/p99, worst-frame cause and peak RSS. Count PSO waits only on the measured route, never claim system-wide zero stutter. Do not clear the user's global GPU caches for a test.

## 3. Treat import, asset discovery, cooking and packaging as different jobs

**Epic evidence:** [IAssetRegistry.h](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Runtime/AssetRegistry/Public/AssetRegistry/IAssetRegistry.h#L500) exposes dependency and referencer queries. [AssetManager.cpp](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Runtime/Engine/Private/AssetManager.cpp#L2440) assembles a load list by primary asset, bundle and recursion policy. [Cooking Content](https://dev.epicgames.com/documentation/en-us/unreal-engine/cooking-content-in-unreal-engine) distinguishes authoring inputs from target objects. [Derived Data Cache](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-derived-data-cache-in-unreal-engine?lang=en-US) treats cached data as regenerable. The [pinned cache-key source](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Developer/DerivedDataCache/Public/DerivedDataCacheKey.h#L92) separates the cache bucket and key identity.

**Black Engine already has:** `gltf_import`, `mesh_obj_import`, `black_mesh_asset` and material validation. A separate project demonstrated a game-specific package/import route; this does not qualify an engine-wide content system. Only original neutral assets belong in this test.

**Proposal:** use one neutral engine sample (mesh/material/textures + two scenes referencing the same asset). Assign stable IDs independent of paths; generate a sorted dependency manifest using source content IDs, normalized import settings, tool/schema versions, target and backend-dependent inputs. Cache only outputs that can be rebuilt. A missing dependency must fail the cook and preserve the previous output. Required proof: rename without broken references; identical manifest and payload for repeated identical inputs where outputs are deterministic; only the affected dependency closure rebuilds; cache-off rebuild works; packaged game runs from a fresh directory without source assets, Blender, build tools or the dev checkout.

## 4. Undo is not a save system

**Epic evidence:** [ScopedTransaction.cpp](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Editor/UnrealEd/Private/ScopedTransaction.cpp#L13) makes transaction lifetime explicit, including a cancel path. [EditorTransaction.cpp](https://github.com/UnrealEngine/UnrealEngine/blob/3eff67728f3af055923319b71972e86b39cc77bd/Engine/Source/Editor/UnrealEd/Private/EditorTransaction.cpp#L1678) checks and runs undo/redo as editor operations. [UE-270089](https://issues.unrealengine.com/issue/UE-270089) documents loss of unsaved deletion state in World Partition when history is cleared and only some deletes are saved; the issue was listed as backlogged when checked. [Core Redirects](https://dev.epicgames.com/documentation/unreal-engine/core-redirects-in-unreal-engine) documents why changing names without migrating serialized references loses data.

**Black Engine already has:** generation-tagged scene handles and a local (not yet committed) headless sky inspector with validated edits and 16 undo/redo entries. Use it as the first small integration, not the whole scene editor.

**Proposal:** keep undo buffers, dirty records and persistent entity identities separate. Use versioned scene/profile files with stable IDs; save via a validated, atomic replacement that preserves the last good file on failure. Acceptance: edit → undo/redo → save → restart; interrupted or malformed save; deleted entity + cleared history + save selected; renamed field migration; one asset reused by two scenes without stale references. Do not silently clamp or discard authored settings. Use a disposable fixture for corruption tests.

## 5. Big rendering ideas to study, not v1 requirements

| Primary reading (all PDFs archived) | Lesson for an independent Black Engine design |
| --- | --- |
| [Real Shading in Unreal Engine 4](https://cdn2.unrealengine.com/Resources/files/2013SiggraphPresentationsNotes-26915738.pdf), Karis's section pp. 1–8 | Limit the material vocabulary; prove roughness, metallic, normal-map and exposure responses against reference swatches rather than adding many shader variants. |
| [Nanite SIGGRAPH 2021](https://advances.realtimerendering.com/s2021/Karis_Nanite_SIGGRAPH_Advances_2021_final.pdf), pp. 30–42 and 121–129 | The useful principle is a valid, crack-free fallback cut under a bounded residency budget. Exercise Black Engine's existing mesh assets and LODs with deliberately late/missing pages before designing virtual geometry. |
| [Lumen SIGGRAPH 2022](https://advances.realtimerendering.com/s2022/SIGGRAPH2022-Advances-Lumen-Wright%20et%20al.pdf), pp. 31, 77, 192–197 | Report actual internal resolution, temporal behavior, separate GI/reflection cost and coverage errors. Don't tune BVG thresholds to hide leaks or sell a static screenshot as proof of temporal stability. |
| [A Scalable and Production Ready Sky and Atmosphere Rendering Technique](https://diglib.eg.org/server/api/core/bitstreams/f17c98cb-60c8-4a58-b459-181dd009ef4e/content), PDF pp. 3–9 | Separate atmosphere evaluation from cloud art and validate against multiple altitudes/time-of-day. Retain the approved cumulus bake while qualifying LUTs, reflections and shadows independently. |
| [FrameGraph: Extensible Rendering Architecture in Frostbite](https://media.gdcvault.com/gdc2017/Presentations/ODonnell_Yuriy_FrameGraph.pdf), PDF pp. 30–33 and 43–50 | Show the memory watermark next to the frame-time result; asynchronous scheduling and aliasing are separate performance levers. |

## Ordered Black Engine v1 work

1. **First deliverable: a tiny editor-to-runtime loop.** Make the existing sky inspector visible; use a neutral engine sample; prove undo, save/reopen and invalid edit rejection, then export a runnable bundle from a clean path. This tests the real bottleneck once, end-to-end.
2. **Make the pipeline dependable.** Add a strict asset manifest and rebuildable local cache, fail cleanly on missing inputs, and test a standalone packaged build from a clean machine or clean profile.
3. **Make performance debuggable.** Add graph/PSO events and an aliasing-off baseline; collect reproducible cold/warm runs on THINKCOCO. Compare with the [existing frame-graph qualification](../BLACK_ENGINE_BEP002_FRAME_GRAPH_CACHE.md); avoid new performance claims without a matched scene.
4. **Broaden supported backends by evidence, not by promise.** Matched Vulkan/D3D12 startup/capture and resize gates; Linux on its own native track. Add explicitly unsupported cells until qualified. No mobile, console, high-end virtual geometry, full dynamic GI or production multiplayer requirement for this first cut.

**Proposed release gate:** Unassisted third-party import → edit → save → reopen → cook → play on a clean Windows install; no dropped dependencies; valid fallback after corrupt input; undo matches prior scene; repeatable reference images and comparable cold/warm timing traces. Set numeric performance requirements from measured baseline and target hardware before optimizing; don't change a gate after seeing an unfavorable run.

**This pass made no engine implementation changes, did not benchmark Unreal, and made no commit or push.**

## Native interchange lessons and reusable qualification (2026-12-22)

New verified engine contracts include source/part/rig identities, exact supported GLTF curves, real inspector bone/weight/clip edits, undo/reload, reference-safe immutable sources and offline native/runtime qualification. Apply them to authoring benchmarks as independent acceptance gates. Full AI text/image/audio provider, model creation, general scene and game-generation workflows remain proposals, not implemented services.

[Engineering retrospective](../BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_10.md)
