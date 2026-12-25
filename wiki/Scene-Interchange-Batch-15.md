# Black Asset Pipeline: Scene Interchange Batch 15

Date: 2026-12-23. Engine-only batch. **Bounded baked/native USD deformation parity verified; not full production qualification.** Batch 14 exact-commit hosted Windows, Linux GCC/Clang, and Scene SDK CI passed.

## Implementation and source semantics

The explicit `--bake-skeleton` route now accepts the mapped joint and blend-shape source profile that the editable native path previously supported. Both routes use the pinned OpenUSD 26.11 SDK. The new shared `tools/usd_morph_source.py` validates dense/sparse offsets, normal offsets, source animation name remapping, unique nonzero corrective knots, orphan shape/animation refusal, finite bounded coefficients, and cardinality/point budgets. Native runtime metadata and .bchar version 5 are unchanged.

- The baked lane resolves source-domain blend shape coefficients with the SDK before applying classicLinear skinning. Reordered mesh-local joint indices are validated against the local palette, not the full skeleton count. Sparse/reordered animation channels use the SDK skeleton query's source rest fallback. Skinning positions use the mapped SDK query; the low-level normal operation receives an explicitly remapped palette of joint inverse transposes.
- Morph-only meshes use their own authored world transform, including sampled rigid parent motion, without creating an invented skeleton. Skeletal meshes retain the skeleton-space result with the skeleton world transform, avoiding double transform. Mixed scenes retain independent rigid motion.
- Original authored clocks determine in-between crossings. A user-selected uniform bake grid is unioned with those exact authored events, rather than deriving events from rounded sampled float weights. Each mesh resolves all times in the union, even if a time comes from another mesh's curve. Explicit `--time` returns one evaluated source snapshot; all-samples mode retains the 64-frame cap and aggregate byte/vertex limits.
- Shared code is included in the strict Linux worker's copied module allowlist and in the registry recipe tool provenance. Default unopted rig import still refuses. No source file rewriting, new runtime cache version, arbitrary procedural evaluation, DQS, or live USD runtime.
- The previous native GLB/character visualization and starter assets are preserved. Baking is a geometry-cache alternative, not a replacement for editable character playback.

## Verified numerical evidence

Same SDK-authored source and independently computed signed piecewise morph accumulation plus source world / LBS transformation. Every baked GLB corner compared with independent source oracle and the actual cooked native character CLI's corner at the same time. Maximum Euclidean errors below. The mapped fixture has 20 full joints, restricted/reverse mesh palette, four animated joints, eight influences, signed extrapolation and six expanded shape targets. MultiMorph independently animates two roots with different knot-event clocks and parent transforms. MixedScene and MixedZcm include skeletal, morph-only and rigid scene parts.

| Fixture | Baked frames | Source position error (m) | Native/baked position error (m) | Native/baked normal Euclidean error |
| --- | ---: | ---: | ---: | ---: |
| FigureMappedInbetween | 23 | 2.81912e-07 | 1.0128e-06 | 5.62707e-07 |
| MorphOnly | 15 | 9.59571e-08 | 1.23787e-07 | 1.02935e-07 |
| MultiMorph | 21 | 1.34287e-07 | 1.21234e-06 | 1.03318e-06 |
| MixedScene | 16 | 1.74973e-07 | 2.93031e-06 | 2.24378e-06 |
| MixedZcm | 16 | 2.08556e-09 | 2.9594e-08 | 2.24378e-06 |

Windows trusted and WSL Ubuntu strict routes each tested 91 baked frames (182 total), 5 explicit single-time source snapshots each, and 5 source-free cache playback packages each. All five cooked geometry-cache SHA256 hashes are identical across the two routes; all five native intermediate GLB hashes match as well. Maximum source/baked position error 2.81912e-07 m; maximum baked/native position error 2.93031e-06 m, normal Euclidean error 2.24378e-06. The mapped cache's serialized positions and normals were independently decoded and compared to the source oracle in addition to the GLB and native runtime checks. Mixed caches passed actual native playback in fresh playback directories with intermediates removed; per-corner comparisons for these fixtures are at the baked GLB/native character stage, not a separate per-corner cache decode claim.

Legacy baked test suite passed Windows and strict WSL: 50 authored RiggedSimple frames, 2 authored RiggedFigure keys and 31 resampled frames, explicit midtimes, malformed inputs, stable registry reimport/rollback, and two-root composition (trusted route). Native mapped rig and mixed suites also reran including v5 mapping, logical overrides, negative inputs and source-free character registry workflows. Existing refusal tests now reject malformed baked shape weights/mappings/relationships instead of valid sources.

## Real GPU rendering

Four Windows native geometry-cache preview runs: mapped rig and mixed scene on Vulkan and Direct3D 12. Each captured 3 different actual images (12 total). Mapped: 768 emitted vertices/256 triangles/one part; mixed: 876 vertices/292 triangles/four parts. Native cache playback uses CPU-decoded frame meshes uploaded to GPU raster, not GPU compute decode. Images are temporal comparisons within each backend, not a promise of pixel equality between backends or camera matching to the separate character-preview application.

![Actual baked cache checkpoints](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch15-baked-cache.jpg)

[Structured numeric and image hash evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch15-results.json)

## Scope and next work

The bounded mapped baked/native parity gate is closed. Source-level synchronized logical edits across multiple material-derived nodes, general shader networks, more complete USD composition and transform semantics, explicit strict Windows isolation, physical Linux hardware GPU and clean release-machine qualification remain open. No new Blender or Alembic semantics qualified here. BAP-F004/F005/F006 remain unchecked. Next: source logical driver synchronization across material-partition siblings, with transactional editing and an independent GPU proof. Hosted CI for this exact batch is pending at publication.

**Follow-up:** [Batch 16](Scene-Interchange-Batch-16.md) closes bounded material-partition morph synchronization.

Batch 15 exact-commit hosted Windows, Linux GCC/Clang, and Scene SDK CI all passed.
