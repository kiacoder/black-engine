# Synchronous borrowed scene traversal - 31 December 2026

Audit A8-CPU-SCENE-01; starting main 318854c38e409d259b95dd73afeac430099ff50d. [Scene contract](../engine/scene.h) · [Regression](../tests/scene_tests.cpp) · [Outliner](../apps/engine/scene_editor_outliner.h) · [GI extraction](../engine/black_horizon_gi_scene.cpp) · [Renderer](../engine/renderer.cpp).

The original Enumerate API intentionally returns an owning snapshot, suitable for asynchronous work or mutation while consuming a snapshot. It remains unchanged. The new synchronous templated VisitEntitiesV1 visits occupied slots in the same stable order with exact handle generations and borrowed const mesh-owner and transform references instead of constructing a vector and copying all owners and matrices. Returning false stops iteration. The callback must not retain the references, mutate the scene or access it concurrently; an identity/revision check after each completed callback stops further iteration if another alias changed the scene. This is not thread-safety instrumentation or a replacement for owning snapshots.

The first migrated consumers are editor outliner synchronization (including the original 4096-node cap), synchronous GI extraction and initial GI chart receiver enumeration. GI async workers, geometry snapshots, renderer reconciliation and other owning callers remain unchanged. Extraction arithmetic, ordering and limits remain unchanged.

Regression: empty scene, holes and recycled generations, exact handle/owner/matrix parity with Enumerate, allocation-failure instrumentation confirming no traversal allocation, no owner refcount change, early stop, stop after mutation through another alias, and owning snapshot lifetime. Windows CPU-only scene and GI CTests 2/2 passed. Fresh GCC 15.2 Release scene and GI CTests 2/2 passed. Direct GCC builds of editor object tags integration (110 checks) and gizmo/project tests (18,131 checks) passed, and portable renderer BLACK_PLATFORM_WASM syntax-only compilation passed. Initial Windows and GCC CPU-only attempts included editor CMake targets that are unavailable in that configuration; the scene/GI checks and direct GCC editor builds above are the corrected qualification. Scoped ASan/UBSan scene test with scene.cpp, and GI scene test with scene.cpp plus GI extraction TU, linked against Release dependencies, both passed. No local full native renderer build or physical GPU claim.

## Controlled CPU traversal A/B

GCC 15.2 -O3, strict benchmark build, same scene and shared triangle mesh, contiguous live slots. Seven alternating pairs. Each pair consumes the identical logical entities via owning Enumerate then loop versus borrowed visitor (or reverse). Exact initial entity handles, mesh owner identity and all matrix components were compared for every entity; timed loops compare checked integer checksums of handle index/generation, translation and mesh index count; owner counts return to the same baseline. Time includes snapshot creation, minimal consumer and snapshot destruction; does not include scene construction.

| Live entities | Traversals | Snapshot median | Visitor median | Ratio |
| ---: | ---: | ---: | ---: | ---: |
| 16 | 40000 | 2.59555 ms | 0.499193 ms | 5.20x |
| 4096 | 2000 | 59.1014 ms | 8.10836 ms | 7.29x |

The 4096-entity fixture performs 8,192,000 entity visits per variant per pair; the old API creates an owning snapshot for every traversal, while the new path copies no owner or world matrix. All seven pairs at both scales match their expected checksums. This isolates traversal and a minimal consumer, not outliner/UI latency, GI baking or renderer FPS. Hosted qualification completed (see below).

Storage review: initial indexed storage gate correctly rejected the changed renderer blob until its exact source delta was reviewed. The staged diff is the single synchronous GI chart receiver loop above, 839681 to 839818 bytes, Git blob cff25e1b214bc4dd3e37dad27fafb687d69ea5ae to 09645144da374161fc28a304be043eab6965ba91. Updated only that existing identity-review entry; storage caps and all other identities unchanged.

## Hosted qualification

Exact published main 303dcaeb2b3c92364dfe5bd58a3ff5c14eff0f0a: all nine push workflows succeeded, checked 2026-12-31 04:25 Tehran. Repository integrity 52869827239; Pages 52869827229; physics 52869827116; WASM 52869827222; Linux CPU research 52869827200; CPU parser sanitizers 52869827233; Windows CPU smoke 52869827212; interchange 52869827094; software graphics 52869827199. Software graphics is not physical GPU qualification.
