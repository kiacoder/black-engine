# Black Asset Pipeline: Scene Interchange Batch 16

Date: 2026-12-23. Engine-only change, direct main. **Synchronized logical morph authoring across source-mesh material partitions qualified, not full production readiness.**

## Root cause and design

Earlier native USD conversion created an independent GLB mesh/node per material subset, each with its own weight animation channel. The visual authored samples were correct, but node-keyed morph overrides could edit only one of those subsets. Editing each subset independently could tear the shared source seam. Simply joining all identical driver names globally would also incorrectly couple unrelated meshes.

- For the bounded native morph lane, group material primitives by their exact actual USD source mesh path. The source mesh becomes one glTF node and one mesh with multiple primitives. Each primitive retains its own material, triangle corner position/normal/UV/color streams and expanded morph deltas. The node shares one authored weights track, one logical driver mapping and one skin binding or rigid-parent attachment.
- Keep the original material-part path in primitive extras blackUsdPartPath for split morph source meshes, and retain the original flat per-part manifest path order. Grouping rejects disagreement in logical names, driver knots, clocks, weights, skin or rigid ancestry. No name-based guesses, no runtime magic synchronization, no merge of unrelated meshes.
- The existing portable editor node identity and logical target index now naturally address the entire source mesh. All primitives consume the same resolved weight row. One state command changes all material partitions, so undo, redo, clear and persisted overlay remain atomic. The Win32 UI shows linked part count and still allows individual mesh/primitive selection for vertex weights.
- The engine continues writing .bchar v5 for these logical controls; no new cache or editor file version, no new API dependency. Ordinary unsplit native assets and the static/baked bridge are unchanged. Recooking a previously split asset may change its node IDs/fingerprint; the old revision remains independently readable and a stale overlay must not silently open against the new identity.

## Qualification

Two genuine SDK-authored fixtures: a morph-only cube with animated parent and a derivative of the public RiggedFigure skeletal source with sparse/dense morph offsets and corrective shape. Each has three differently colored material primitives (red and blue subsets, green residual/base faces), plus an unrelated mesh with identical driver names. One original source mesh has one weights channel; the three material primitives retain separate material IDs. The independent piecewise source and skin/world oracles compare every corner, and independently compare identical source vertex indices crossing partition boundaries.

| Fixture | Native sample times | Signed logical edits | Shared source seam vertices | Max seam gap (m) | Edited pos. error (m) | Edited normal error | Baked frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| PartitionedMorph | 28 | 7 | 8 | 0 | 4.68428e-07 | 2.64751e-07 | 16 |
| PartitionedRig | 27 | 7 | 204 | 0 | 1.17774e-06 | 1.27044e-06 | 15 |

Windows trusted and WSL Ubuntu strict each ran 55 native pose checks, 14 signed logical edits and 31 baked/native frame comparisons. Across routes: 110 native samples, 28 edits and 62 baked sample comparisons; 4 explicit-time snapshots, 4 source-free baked cache packages, and 4 source-free character packages plus registry revisions. All 212 shared source vertex identities stayed exactly coincident in the printed native corner receipts during the seven edits. Both intermediate GLBs, both v5 cooked characters and both independently baked geometry caches are byte-identical across platforms. The unrelated same-name morph mesh remains numerically unchanged and all three material parts change. Maximum edited position/normal Euclidean error 1.27044e-06; maximum baked/native error 1.5199e-06. The test also rejects a forged missing primitive target lane and overlapping source material subset without output or source modification. Registry import/reimport/rollback retained the stable asset UUID, distinct cooked revision, immutable prior package and source-free runtime playback.

Portable character-editor and character-cook unit suites passed on both OSes. Batch 15 mixed/morph regressions reran on both: all four native GLB, character and baked cache hashes match their respective prior platform outputs exactly. The hosted Scene SDK workflow now runs the new partitioned morph qualification on Windows MSVC, Linux GCC and Linux Clang.

## Actual resident-GPU editor comparison

Four real Win32 native editor/PBR runs, RTX 4060 Laptop GPU: morph-only and skeletal partitioned fixtures on Vulkan and Direct3D 12. Each chose a multi-knot logical driver, reported three linked parts and a single node override, proved UI save/reopen and Undo/Redo, performed an actual edit/clear/Undo with exact whole-frame restoration, and sampled 31 rendered poses with verified GPU status. Rig runs also passed native bone and vertex-weight edit/reset/undo. Morph-only 4 GPU meshes/72 vertices; rig 4 GPU meshes/804 vertices. Below are actual captured cleared/edited and absolute RGB difference, first full view then a common crop per row.

![Actual native editor material partition comparison](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch16-material-linked.jpg)

![Same capture, magnified color partitions](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch16-material-linked-close.jpg)

| Fixture | Backend | Changed pixels | Red-dominant changed | Green-dominant changed | Blue-dominant changed |
| --- | --- | ---: | ---: | ---: | ---: |
| morph | vulkan | 3913 | 2168 | 2027 | 723 |
| morph | d3d12 | 3911 | 2168 | 2027 | 723 |
| rig | vulkan | 5924 | 2450 | 2255 | 2685 |
| rig | d3d12 | 5899 | 2441 | 2251 | 2675 |

The pixel classifier counts a changed pixel when at least one of the two states has a dominant RGB channel >=45 and >=25 above the next channel. Counts may overlap when a pixel changes color. This documents visible changes in every color group, not a per-object ID buffer or pixel equality claim between backends. Numerical seam testing is performed independently with the source vertex indices.

[Structured measured evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch16-results.json)

## Status and next gate

Bounded material-partition synchronization is closed for USD logical morphs. Broader source curve reauthoring, more complete transform stacks and shader/composition semantics, expanded real-world independent corpus, strict Windows isolation, physical Linux hardware GPU and clean release-machine qualification remain pending. Blender and Alembic production scopes are unchanged. BAP-F004/F005/F006 remain unchecked. Next proposed batch: qualify broader USD transform stack fidelity (animated pivots/reset stacks and transform order) against independent SDK world-matrix evidence, retaining native editable TRS only where exact representation is possible. Hosted CI for this batch is pending at publication.

**Follow-up:** [Batch 17](Scene-Interchange-Batch-17.md) qualifies bounded rigid/morph transform-stack fidelity.

Batch 16 exact-commit hosted Windows, Linux GCC/Clang, and Scene SDK CI all passed.
