# Black Asset Pipeline: Scene Interchange Batch 17

Date: 2026-12-23. Engine-only change, direct main. **Bounded editable native USD rigid/morph transform-stack fidelity verified, not unrestricted transform or production qualification.**

## Engineering lesson

A USD Xformable is an ordered stack of independently authored operations. Fitting a single animated TRS to its evaluated matrix can lose pivot motion, shear, transform order, and rotations of more than one revolution. An inherited reset stack can be entirely wrong if its original ancestor is retained. The source schema operates least-to-most-local, with explicit inverse pairs; Euler vector entries are X/Y/Z even when the order differs.

References: [OpenUSD 26.11 Xformable schema](https://openusd.org/release/api/class_usd_geom_xformable.html) and [XformOp](https://openusd.org/release/api/class_usd_geom_xform_op.html). The implementation and tests use the actual pinned OpenUSD 26.11 SDK. No source transform curves were rewritten.

## Implementation

- Canonical ordered translate/orient/scale transforms retain the prior compact native representation byte-for-byte. The new isolated usd_rigid_stack.py adapter converts noncanonical animated rigid/morph stacks into a chain of native glTF helper nodes in source operation order. A terminal anchor retains the original USD path; helper names use a separator that cannot collide with legal USD prim paths.
- Each exact representable operation owns its own native track: animated vector and single-axis translation, positive scale and single-axis scale, orient quaternions, and single-axis or all six ordered Euler rotations. Animated inverse translation (including paired pivots), inverse orient and inverse Euler order are retained. Static valid affine operation matrices may preserve shear and inverse scale, rather than forcing decomposition. Static transforms under sampled ancestors remain immutable.
- Multi-axis Euler rotations are represented by a sequence of single-axis local rotations, not interpolation between combined quaternion endpoints. Linear large or multi-turn rotations subdivide source angle intervals into at most 90-degree segments; source authored key times remain intact, each axis retains its exact intended linear trajectory in the float-native representation. Avoid shortest-path collapse of a 425-degree or negative 720-degree turn. Float timeline collisions, non-finite/out-of-range values and resource budget excess fail closed.
- The lineage stops at resetXformStack, so detached children do not inherit an ancestor's animation, while ordinary siblings still do. The rigid/morph lane accepts sampled SkelRoot transforms when representable; animated skinned skeleton ancestry is deliberately still refused. Native morph edits, material partitions, animation clock and .bchar v5 remain compatible. The new operation module is explicitly copied in the strict Linux worker and included in registry tool provenance.
- Exact animated general affine matrix tracks and animated inverse scale (reciprocal is not linear TRS) remain explicitly unsupported. Animated half-precision rigid ops, mirrored/singular matrices, invalid/unused animated ops, excessive angles and hierarchy/key budgets are rejected rather than approximated. Bound limits: 1024 rigid helper nodes, 256 keys per operation track, 65,536 aggregate synthetic operation keys, angle magnitude <=36,000 degrees plus subdivision budget.
- Added read-only black_character_cook inspect-node-pose <asset.bchar> <seconds>, exposing actual cooked local and world matrices by source node ID. This is diagnostic native output, not source-file rewriting or arbitrary transform-curve editing.

## Independent source/native matrix and geometry verification

PivotMorph has animated SkelRoot translation, parent travel, independently animated pivot and inverse, rotateXYZ spanning more than one revolution, nonuniform scaling, inherited rigid sibling and detached rotating child, plus corrective morph animation. TransformGalleryZcm adds all six Euler orders with long ± multi-turn values, inverse Euler and orient pairs around static affine shear/nonuniform scaling, axis translation/scale, inverse static scale, negative 720-degree rotation and both dynamic and static reset ancestry. Z-up centimeters are converted through an independently constructed source-to-engine basis.

| Fixture | Time samples | Source anchors | Matrix comparisons | Max world matrix scalar error | Max corner pos. error (m) | Max normal Euclidean error | Baked frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| PivotMorph | 52 | 6 | 312 | 9.2194e-07 | 1.08943e-06 | 7.07332e-07 | 16 |
| TransformGalleryZcm | 52 | 26 | 1352 | 7.11847e-07 | 1.05702e-08 | 9.49923e-07 | 16 |

The independent oracle uses the SDK's composed world matrices at authored times, corrective-shape events and fractional evaluation times, compares against actual native cooked world matrices, and samples each emitted primitive's source positions and normal transformation. Each Windows trusted and strict WSL route ran 1664 source-anchor matrix comparisons and 104 pose/corner samples, 14 signed logical edits and 32 baked/native frame checks. Across the two routes: 3328 matrix comparisons, 208 pose times, 28 logical morph edits and 64 baked sample checks. Max world matrix scalar error 9.2194e-07, max source/native position error 1.08943e-06 m. Both GLBs, both native characters and both baked caches are byte-identical across the two platforms. Explicit selected-time snapshot, source-free CPU playback, registry reimport/rollback, 10 bounded refusals per OS (animated affine matrix, inverse animated scale, excessive Euler angle, subdivision budget and animated half precision on both fixtures), with exact expected refusal diagnostics and unchanged source/output state, all pass. The earlier mixed-morph refusal suite is updated to use truly unsupported animated matrix/inverse scale cases, and actual pivot/reset cases are positive here.

Regression: six prior B16 fixtures per OS (four mixed, two material-partitioned) retain all their previous exact GLB, character and baked cache hashes on the same platform. Windows MSVC and Linux native builds succeeded; the new qualification is wired into the Windows MSVC/Linux GCC/Clang SDK workflow.

## Real GPU/CPU verification

Eight runs on Windows NVIDIA RTX 4060 Laptop GPU: two fixtures x Vulkan/D3D12 x resident PBR editor and explicit GPU readback modes. Each runs 31 frame samples. Four readback runs compare native GPU positions, normals, tangents/indices against CPU at 3 checkpoints; max absolute component difference 1.19209e-07. All six paired Vulkan/D3D12 readback-mode checkpoint image bytes are identical, not a PBR pipeline equivalence claim. Four actual resident PBR runs (3 meshes/108 vertices or 12 meshes/432 vertices) verify native Win32 inspector logical edits, Save/Open, exact edit/reset/Undo restoration and GPU status. Edited vs cleared changed pixel counts (PivotMorph VK/D3D12, Gallery VK/D3D12): 7074, 7057, 671, 672. Gallery morphology is small in the full-scene camera.

![Native resident transform playback, three checkpoints](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch17-transform-playback.jpg)

![Native editor cleared/edited and absolute RGB difference](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch17-transform-editor.jpg)

[Structured measured evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch17-results.json)

## Scope and next gate

Bounded rigid/morph animated transform stacks are qualified; no claim of arbitrary matrix or source curve authoring. Next: animated skeleton-root ancestry with reset and exact skin world binding, with independent SDK LBS/corner, native CPU and GPU resident proofs. More complete USD shaders/composition, broader corpus, strict Windows isolation, physical Linux hardware GPU and clean release-machine qualification remain pending. Blender and Alembic production scopes are unchanged. Existing Pillow ImageMath moderate advisory remains open and no patched version is listed in the repository alert; no direct bridge ImageMath use was found. BAP-F004/F005/F006 remain unchecked. Hosted CI for this batch is pending at publication.

**Follow-up:** [Batch 18](Scene-Interchange-Batch-18.md) qualifies bounded animated skeletal ancestry. Batch 17 hosted Windows/Linux/SDK CI passed.
