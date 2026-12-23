# Black Asset Pipeline: Scene Interchange Batch 14

Date: 2026-12-23. Engine-only change, direct main. **Verified bounded logical USD morph controls through native cooked runtime and editor; not full-format production qualification.** Batch 13 hosted Windows, Linux GCC/Clang and scene SDK CI all passed.

## What changed

Previously UsdSkel in-between shapes were flattened into separate glTF target lanes. This reproduced animation visually but exposed the primary and corrective shapes as unrelated sliders, so editing the original source weight could produce a wrong shape. Batch 14 preserves the original named driver and each authored nonzero knot from the actual OpenUSD 26.11 SDK. The intermediate GLB stores these in mesh extras `blackUsdMorphDrivers`, aligned with the existing `targetNames` and target arrays. Ordinary glTF consumers can still sample the original flattened core animation; Black Engine uses the metadata in its own authoring layer.

- The cooked envelope writes v5 only for USD driver-bearing assets; v1-v4 remain readable and ordinary assets retain the existing appropriate version. Per-target name and knot serialization is protected by existing bounded archive, payload length and CRC checks. Metadata is validated again after read; a mapping cannot omit the primary knot at 1, use zero as a serialized target, duplicate knots, mix mapped and unmapped lanes, exceed the finite bounds, or disagree across mesh primitives. The neutral point at zero is implicit.
- Native inspector groups targets by original logical driver name and exposes one control, not a corrective slider. Setting a logical scalar computes the adjacent two knot coefficients with signed interpolation and bounded endpoint extrapolation; all other lanes in that driver are cleared. Other drivers retain their sampled values. Both USD primary-only and multi-knot shapes are handled. For ordinary glTF/FBX legacy morphs, direct target controls are unchanged.
- Stable source node and logical index identify the non-destructive editor override. The metadata maps that index to disjoint, contiguous expanded target indices. Legacy project identity remains bound to its asset fingerprint; a recooked v5 package has a different identity. Source USD is never rewritten. Clearing restores authored playback; editor project saving/reopening, undo/redo and actual GPU deformation use the existing expanded runtime arrays. Resolving extreme edits checks the same finite coefficient budget; failure leaves edited state and sampled weights transactional.
- New read-only CLI `black_character_cook inspect-morph <asset.bchar> <seconds> <node-source-id> <logical-index> <weight>` exposes named driver, resolved lanes and deformed corners. It runs the same editor logic, then proves undo/redo yields the original edited weights. It is an inspection tool, not a source editor.
- Native UI labels display USD driver and expanded shape count. Verification explicitly selects a corrective multi-lane driver when available. It saves real edited/cleared PBR frames at identical camera/time and requires exact pixel restoration after Undo.

## Validation

| Fixture | Logical edit test values | Maximum edited corner/normal Euclidean error, across routes |
| --- | --- | ---: |
| MorphOnly | -0.3, 0, .2, .4, .75, 1, 1.3 | 5.09526e-8 |
| MixedScene | same | 4.68428e-7 |
| MixedZcm | same | 2.64751e-7 |

Three routes: Windows MSVC trusted, Ubuntu WSL GCC trusted, WSL strict isolation. Real SDK-authored shape fixture, independently calculated source-domain interpolation and original transform/skin oracle. Each route tested seven edited scalar values for each of three fixtures (63 edit comparisons total), plus all 145 original animation sample times per route (435 total). All three intermediate GLB hashes match across all routes. Two cooked assets byte-identical across routes; MixedZcm Windows/WSL bytes differ with successful numerical parity. Original playback, source-free registry reimport/rollback, seven source refusal tests and forged duplicate-knot GLB refusal pass. Mapped native rig regression including FigureMappedInbetween passed on both platforms, with v5 protected from a forged downgrade to v4. Existing direct facial and FBX rig/editor/cooked tests pass on Windows and WSL. Nine independent synthetic logical cases cover negative knots, neutral, exact knots, interpolation and signed extrapolation; verify unrelated control preservation, clear and undo, save/reopen, mismatched primitive identity and invalid/missing/duplicate/nonfinite knots. Actual older Batch 13 v2 and two v4 cooked character packages reopened and sampled with the new Windows reader.

### Actual renderer and inspector

Four real Windows resident-GPU editor runs, NVIDIA RTX 4060 Laptop GPU: two fixtures x Vulkan/D3D12, 31 sampled poses each. Each verified a logical `stretch` driver with two expanded lanes, Win32 control handlers, save/reopen, edit/reset/undo exact pixel restoration and GPU status. MixedScene retains 4 meshes/876 vertices and skeletal bone/weight proof. Changed pixel counts at fixed time: MorphOnly Vulkan 91,994, D3D12 91,937; MixedScene Vulkan 2,777, D3D12 2,771. These compare edited and cleared states, not cross-backend numerical equality. Maximum channel change 204/255 in each pair. The small mixed-scene changes are expected because the morph occupies a small part of the frame.

![Native GPU images: logical edit versus cleared animation](media/scene-interchange-batch14-logical-driver.jpg)

[Structured three-route and GPU evidence](media/scene-interchange-batch14-results.json)

## Scope and next gate

Logical overrides are per imported node, not cross-partition synchronized authoring across distinct material-derived nodes, and not full source animation-curve or USD file reauthoring. Playback still uses validated flattened core animation; this is intentional, preserving source-free playback and existing GPU kernels. Baked/native parity for mapped rig plus shape remains open, as do arbitrary transform stacks, broader shader/composition coverage, strict Windows isolation, physical Linux hardware GPU, larger corpus and release-machine qualifications. Blender and Alembic qualifications are unchanged; BAP-F004/F005/F006 remain unchecked. Hosted CI is pending at publication; do not treat local passes as hosted CI completion.

Next batch: independent baked/native oracle parity for mapped rigs with shapes, including partition synchronization and robust release corpus expansion.

Primary references: [UsdSkel schemas](https://openusd.org/release/api/_usd_skel__schemas.html), [UsdSkel blend shape query](https://openusd.org/release/api/class_usd_skel_blend_shape_query.html), [USD introduction](https://openusd.org/release/api/_usd_skel__intro.html).

**Follow-up:** [Batch 15](BLACK_ASSET_SCENE_INTERCHANGE_BATCH_15.md) closes bounded mapped baked/native parity; cross-partition logical editing remains open. Batch 14 exact-commit hosted CI passed.
