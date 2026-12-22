# Editable 3D research: the cabinet handle test

**2026-12-21 · Reference test executed in Blender 5.2.2 LTS on THINKCOCO. This is not a Black Engine runtime test or a model shootout.**

## What we learned from the literature and projects

| Candidate | Best use in Black Engine | Evidence and limitations |
| --- | --- | --- |
| [LL3M](https://threedle.github.io/ll3m/) | Guide the procedural lane: editable structure, named parts, iterate using renders and model inspection. | The authors demonstrate programmatic edits and visual self-critique. Their examples do not establish preservation of all untouched state. Use fixed, typed recipes rather than granting generated scripts unrestricted machine or editor access. |
| [TripoSR](https://github.com/VAST-AI-Research/TripoSR) | First local image-to-mesh comparison: turn a front/three-quarter reference into a candidate silhouette, then measure the work to make it usable. | Upstream documents single-image reconstruction, about 6 GB VRAM under default settings, and MIT licensing. The RTX 4060 Laptop has 8,188 MiB reported total VRAM, not necessarily enough free. This is a feasibility candidate, not a Windows compatibility or quality result. |
| [Stable Fast 3D](https://github.com/Stability-AI/stable-fast-3d) | A later challenger if UVs and texture workflow dominate artist time. | The project documents UV unwrapping, disentangling illumination and about 6 GB VRAM; confirm current model terms and dependency compatibility before integration. |
| [TRELLIS.2](https://github.com/microsoft/TRELLIS.2#prerequisites) and [Hunyuan3D-Part](https://github.com/Tencent-Hunyuan/Hunyuan3D-Part) | Higher-end PBR reconstruction and an independent avenue for part decomposition, respectively. | Upstream TRELLIS.2 documents Linux and at least 24 GB VRAM, so it is not the first local comparison on the current GPU. Segmenting a handle does not prove it has an authored hinge, animation, collision, or stable identity. |

**Recommendation:** use the constrained procedural lane first for furniture, mechanical props and objects that must animate. Use an image-to-mesh candidate for appearance or irregular forms, then normalize it into the same editable parts. This is a design hypothesis, not a measured model ranking. Don't rerun a whole-object generator for “replace only this handle”; build or generate a candidate for the selected part and merge only after the rest of the scene matches its baseline.

## What ran

The fixture creates a neutral gray cabinet with independently editable parts, a door/handle parented to a hinge, PBR-style material factors, two fixed cameras, and static lighting. It builds a baseline, swaps a vertical pull for a horizontal tab at the same mounting area, then saves, reopens and compares the revised Blender file. One pass is roughly 16 seconds including four CPU Cycles renders; that is not AI timing. All geometry and images here are fixture-generated. No private game asset, paid service, or external reference upload was used.

- **Exactly one of 22 tracked records changed:** `cabinet.handle`. The chosen material channels, fixed lights/cameras, other evaluated meshes and sampled hinge animation were unchanged.
- **Four negative controls detected:** unrelated geometry moved, camera framing changed, door roughness changed, and hinge opening angle changed. A complete report is stored with the fixture. The checker uses rounded numbers and normalizes signed zero; the first dry run exposed why exact restoration of the previous field values matters.
- **Saved revision reopened successfully.** The closed pose and 95° open pose remained at the same authored frames; across all 72 sampled frames, the conservative separation check for the door and handle returned the same **8 mm** minimum before and after. This is a geometric check for this fixture only, not the engine's physics solver or proof of gap between samples.
- **Matched images:** at 640×500, 3,864 front pixels and 3,148 three-quarter pixels exceeded the 4/255 RGB-channel difference threshold. The changed boxes were 80×88 and 65×82 pixels including endpoints, around the handle area. This is a supporting visual test; controlled comparisons still need structural checks. This fixture uses material factors, not generated PBR textures.

![Two matched Blender camera angles before and after the handle replacement.](fixtures/Cabinet-Before-After.png)

The runner, measurement JSON, and comparison are in [fixtures](fixtures). Run the fixture to reproduce both editable `.blend` files and all four renders:

```text
blender --background --factory-startup --disable-autoexec --threads 4 --python-exit-code 1 --python run_cabinet_fixture.py -- NEW_OUTPUT_DIRECTORY
```

Use a new output directory to avoid overwriting the baseline. This standalone research fixture is not a general scene hash design: it observes evaluated state at the defined times and only the material/camera/light channels it declares. Production approval must validate dependency changes, persistent IDs, save state, accepted patch identity, safety boundaries, and model-generated outputs separately.

## The real A/B to run next

1. **Same evidence:** give both routes the same front image for the common-input trial and reserve the three-quarter image for judging. Then run a separate best-capability trial with both views and dimensioned brief where supported. Normalize to the same units and framing; don't treat single-view hidden geometry as observed. Repeat at least three times per route, preserving failures and recording exact versions and available memory.
2. **Lane A** uses a planner producing a typed part recipe; the fixed Blender worker bakes geometry. **Lane B** uses TripoSR locally, with all scale fixes, cleanup, UV adjustments and part/hinge authoring counted. Image-to-mesh has not run in this fixture; neither lane has a measured live model result yet.
3. **Score:** blinded silhouette preference from held-out view; metric bounds; usable UV/material mapping; triangle count; editable door and handle; time and human fixes; unrelated-record count after the same revision. An unsupported input or failed import counts as a failed run, not a win for the other model.
4. **Engine handoff:** export each rigid part as one GLB within the engine's supported subset, run the real Black Engine importer, then add door interaction and a timed cue to the fixture. Verify save/reopen, collision in play and a clean offline package. Those steps are still pending. Don't claim a playable cabinet based on Blender alone.

## Native interchange lessons and reusable qualification (2026-12-22)

New verified engine contracts include source/part/rig identities, exact supported GLTF curves, real inspector bone/weight/clip edits, undo/reload, reference-safe immutable sources and offline native/runtime qualification. Apply them to authoring benchmarks as independent acceptance gates. Full AI text/image/audio provider, model creation, general scene and game-generation workflows remain proposals, not implemented services.

[Engineering retrospective](../BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../BLACK_ASSET_INTERCHANGE_BATCH_10.md)
