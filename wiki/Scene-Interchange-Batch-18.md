# Black Asset Pipeline: Scene Interchange Batch 18

Date: 2026-12-23. Engine-only change, direct main. **Animated USD skeleton-root ancestry and authored skin-binding fidelity qualified for the bounded classicLinear native profile; not unrestricted UsdSkel or full production qualification.**

## Engineering implementation

The OpenUSD schema skins geometry in skeleton space and applies the Skeleton primitive's world transform once. Common ancestor motion of both a skinnable primitive and its Skeleton must not be added again to the skinned mesh node. World-space joint transforms combine skeleton-space pose and Skeleton world motion. The authored geomBindTransform maps original geometry into bind space before joint deformation.

Primary references: [OpenUSD UsdSkel schema details](https://openusd.org/release/api/_usd_skel__schemas.html), [UsdSkel introduction and space definitions](https://openusd.org/dev/api/_usd_skel__intro.html), [SkeletonQuery](https://openusd.org/release/api/class_usd_skel_skeleton_query.html) and [SkinningQuery](https://openusd.org/release/api/class_usd_skel_skinning_query.html).

- The native route now registers the Skeleton's effective source lineage through Batch 17's bounded operation-chain adapter. It accepts moving SkelRoot, common Xform ancestry, and local Skeleton operations. Reset stacks detach the effective lineage at its reset anchor. Multiple animated skeletons can share an actual source carrier node instead of duplicating its motion.
- An animated skeleton skin root is an identity child of the source skeleton anchor; its joints retain their independently authored local TRS, inverse bind matrices, reordered sparse rest fallback, 4–8 influence palettes and mapped mesh-local joint order. Static rigs retain their old root allocation and byte layout.
- Skinned GLB mesh nodes stay untransformed scene roots. Their original points, normals and morph deltas are converted through authored geomBindTransform before native skinning. The source ordinary mesh xform does not enter the world palette a second time. This supports multiple parts and multiple skinned meshes sharing one Skeleton, including constant rigid joint influences. Unskinned rigid siblings still follow the ordinary source lineage.
- Animated mesh-only branch ancestry (not in the Skeleton's effective chain), animated geomBindTransform, singular binds and nonrepresentable animated affine matrices remain explicitly refused in the native route. No DQS, animated inverse-scale or arbitrary shader/composition claim. No new runtime or cooked format version. Native logical morph material partitions still share one logical control.

## Independent qualification

The public RiggedFigure derivative has an independently authored animated pivot transport, SkelRoot and local Skeleton rotation/scale, nonidentity affine geometry bind containing shear, a deliberately different ordinary mesh transform, 20-joint sparse/reordered animation, eight-influence and reverse local palettes, three linked material partitions, a second constant-influence mesh bound to the same skeleton, and an unskinned witness. DualRigResetZcm adds the genuine two-joint RiggedSimple with detached reset ancestry, separate rigid witness, Z-up centimeter conversion and the shared source morph animation. SharedCarrierZcm moves both rigs beneath one SDK-authored animated common carrier and checks actual shared node ancestry. No synthetic source rig is added to a mesh merely to simulate motion.

| Fixture | Skins / joints | Native pose samples | SDK/native matrices | Max matrix scalar error | Position error (m) | Normal error | Baked frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| MovingRig | 1 / 20 | 52 | 1144 | 2.87494e-06 | 2.16894e-06 | 1.1936e-06 | 16 |
| DualRigResetZcm | 2 / 22 | 123 | 3198 | 2.90567e-06 | 2.31981e-08 | 1.22265e-06 | 63 |
| SharedCarrierZcm | 2 / 22 | 123 | 3198 | 3.45336e-06 | 1.08778e-07 | 2.60129e-06 | 63 |

The pinned SDK supplies skeleton-space joint transforms, composed Skeleton world matrices and source skin queries. An independent row-vector LBS oracle applies the authored geometry bind, mapped influences and source Skeleton world matrix, then compares every native deformed triangle corner including morph edits. Windows trusted and WSL strict each pass 7540 skeleton/joint matrix comparisons, 298 native pose checks, 21 signed logical edits and 142 baked/native frame checks; total across routes: 15080 matrix comparisons, 596 native pose samples, 42 logical edits and 284 baked sample comparisons. Maximum matrix scalar error 3.45336e-06; maximum corner position difference 2.16894e-06 m. All three native GLB/character pairs are byte-identical across platforms. Four negative cases per source, 12 per OS, fail transactionally with expected diagnostics. Registry reimport/rollback, exact source-time snapshots and source-free .bchar and cache playback pass.

## Baked cache cross-platform audit

The new independent bounded BLACKGEO v1 numeric oracle parses the actual serialized cache and verifies header/CRC, frame and mesh part identity, triangle index order, full vertex/normal streams and material payload boundaries. Each of 194880 decoded cache triangle corners per OS exactly equals its baked GLB position and normal in the same route, zero numeric delta (total 389760). This is in addition to the SDK/native independent corner comparison in the preceding section.

| Fixture | Byte-identical across Windows/WSL? | Frames with numerical differences | Max position difference (m) | Max normal difference |
| --- | --- | ---: | ---: | ---: |
| MovingRig | True | 0 | 0 | 0 |
| DualRigResetZcm | False | 2 | 2.63418e-09 | 6.14391e-08 |
| SharedCarrierZcm | False | 1 | 2.0825e-09 | 6.14391e-08 |

For the two dual-rig packages, the binary SHA256 differs, but direct decoding confirms identical timeline, part topology, material bytes, colors, UVs and tangents; max cross-platform position difference 2.63418e-09 m and normal difference 6.14391e-08. Do not claim identical bytes when numeric floating-point differences remain. The native character packages remain byte-identical.

## Native GPU and editor evidence

Twelve Windows runs on RTX 4060 Laptop GPU: three fixtures x Vulkan/Direct3D 12 x resident PBR and explicit GPU readback modes. Each samples 31 poses; all six readback runs compare CPU/GPU positions, normals, tangents and indices at three checkpoints. Maximum CPU/GPU component difference 2.38419e-07; 9/9 readback render image pairs identical across backends. All six resident Win32 inspector paths pass save/reopen, Undo/Redo, actual logical morph and bone edit/reset/undo and actual vertex-weight pixel restoration. Initially the default proof vertex on the very small first rig in the two Zcm scenes had no visible pixel change; do not count those failed proofs. Added optional verify-editor-part selector to exercise the independently bound, visible second rig at part 5/vertex 0, without disabling any existing assertion. MovingRig still uses the default part 0/vertex 0. Resident 5 meshes/840 vertices or 7 meshes/1440 vertices, with verified GPU status.

![Actual resident GPU motion checkpoints](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch18-moving-skeleton-playback.jpg)

![Actual editor clear/edit and RGB difference](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch18-moving-skeleton-editor.jpg)

[Structured measured evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch18-results.json)

## Regression, scope and next gate

Thirteen existing native rig, mixed and transform-stack fixtures per Windows and WSL route preserve their prior GLB/character hashes and prior applicable baked hashes. Batch 17 exact-commit hosted Windows, Linux GCC/Clang, and Scene SDK CI all passed. New moving skeleton qualification is added to the hosted SDK CI matrix.

The bounded animated skeletal ancestry gate is now closed. Inherited skin binding relationships and face-varying authored normals are still important source semantics to qualify next; mesh-only animated transforms, DQS, more general USD composition/material networks, corpus, strict Windows isolation, physical Linux hardware GPU and clean release-machine qualification remain pending. Blender and Alembic production scopes are unchanged. BAP-F004/F005/F006 remain unchecked. Hosted CI for this exact batch is pending at publication.

**Follow-up:** [Batch 19](Scene-Interchange-Batch-19.md) qualifies bounded inherited bindings and hard-edge normals.
