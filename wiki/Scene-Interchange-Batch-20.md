# Black Asset Pipeline: Scene Interchange Batch 20

Date: 2026-12-23. Engine only, direct main. **Inherited UsdSkel skin attributes qualified for the bounded classicLinear native and baked profile; not unrestricted USD or full production qualification.**

## Engineering implementation

The SDK's SkinningQuery resolves composed skin attributes from the closest applicable provider on a skinned mesh or ancestor. Batch 19 already handled skeleton and animation-source relationships. The new shared resolver validates nearest authored skinning attributes: skel:joints, primvars:skel:jointIndices, jointWeights, geomBindTransform and skinningMethod. Permitted providers are Mesh, Xform and SkelRoot with applied SkelBindingAPI. The SDK query's actual attribute prim path is cross-checked against the nearest provider; the effective ordered palette is independently checked against the skeleton and SDK mapper. The native and baked paths now share that validated effective palette instead of independently assuming that a mesh-local palette was authored.

Each composed skin attribute is consumed by a valid skinning target or refused as orphaned. An explicit blocked/missing/animated value is refused rather than silently falling back. Both index and weight rows require equal supported vertex/constant interpolation and element size 1–8, full matching effective row cardinality, valid local palette indices, finite normalized weights and positive affine geometry bind. SDK expansion of constant and vertex rows is checked against the declared interpolation. The classicLinear method can be inherited or use its default; DQS is still refused. Indexed influence arrays remain outside the bounded lane, distinct from supported indexed face-varying authored normals. No runtime or cooked format version change.

Primary references: [OpenUSD SkinningQuery](https://openusd.org/release/api/class_usd_skel_skinning_query.html), [BindingAPI](https://openusd.org/release/api/class_usd_skel_binding_a_p_i.html), [UsdSkel schema details](https://openusd.org/release/api/_usd_skel__schemas.html).

## Independent qualification

Two genuine RiggedFigure-derived moving skeletal scenes with linked material morphs and hard-edge authored normals. RootInheritedVertex inherits all four core attributes from a SkelRoot, with a marker retaining local overrides; an inherited method is shared. SplitVertexConstant splits the vertex influence providers between SkelRoot and intermediate Xform, and two sibling constant-influence markers share a different local palette/constant influence provider; the second marker overrides only the geometry bind. The latter case proves actual shared data, not duplicated local fields, with 8-weight mapped vertex and 1-weight constant streams in one rig. Direct controls keep exactly the same scene paths but place equivalent attributes locally.

| Fixture | Bound meshes | Inherited / audited attribute accesses | Point rows audited | Native pose samples / OS | Max position difference (m) | Max normal difference | Baked frames / OS | Cache bytes match OSes? |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| RootInheritedVertex | 2 | 6/10 | 378 | 28 | 2.16894e-06 | 1.42317e-06 | 16 | True |
| SplitVertexConstant | 3 | 14/15 | 386 | 28 | 2.27949e-06 | 1.42317e-06 | 16 | True |

The independent reference walks composed source ancestry for the authored palette, uses SDK source-space joint transforms and weighted row-vector LBS with inverse-transpose normals, and checks the SDK's actual owner, palette order and fully expanded rows against raw authored attributes. Across Windows trusted and strict WSL: 40 inherited attribute accesses, 1528 point influence rows, 112 native pose samples, 24 signed logical edits and 116,688 native triangle corners pass. Maximum native pose error 2.27949e-06 m and normal error 1.42317e-06. Equivalent local/inherited controls emit identical GLB bytes in each OS; both native GLB/character outputs match across platforms. 64 baked frame samples and 54,912 cache triangle corners exactly match their baked GLB positions and normals on the same platform. Cross-platform baked maximum decoded position and normal differences 0 m and 0. 80 native/baked malformed cases reject transactionally across two OSes, including blocked inherited weight, invalid palette, wrong row width/cardinality, singular bind, DQS method, orphan provider, animated inherited weight, invalid index and invalid weight. Source bytes untouched.

## Real asset registry

The actual scene_asset_editor CLI imports the split local-control source, replaces it with equivalent inherited-source attributes, and reimports under the same asset ID. The source hashes and immutable revisions differ but the cooked SHA256 and compatible editor overlay path remain exactly the same. Reimport of a malformed inherited bind is rejected and retains the prior active revision. After removal of the source file, rollback and source-free runtime playback pass. Both Windows and strict WSL report the same cooked hash. Strict reimport uses the saved strict recipe (no unsupported command-line flag).

## Native GPU and regression

Eight actual Windows RTX 4060 native runs: two fixtures x Vulkan/D3D12 x resident PBR inspector and explicit compute readback. Each renders 31 sampled poses. Four actual PBR inspector tests exercise save/reopen, Undo/Redo, linked logical morphs and exact pixel restoration after morph/bone/weight edits. Four explicit compute readback tests compare actual CPU/GPU outputs, max component error 2.38419e-07; 4/6 paired cross-backend readback images have identical bytes. Nine previous native rig and inherited-normal fixtures per OS retain their prior GLB/character hashes and applicable baked cache hashes. Legacy registry rollback passes. The new rig and registry test is included in the hosted SDK CI workflow.

![Actual native Vulkan and Direct3D 12 pose checkpoints](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch20-inherited-skin-playback.jpg)

![Actual render close crops, nearest-neighbor enlargement](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch20-inherited-skin-close.jpg)

[Structured numeric evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch20-results.json)

## Scope and next gate

This closes the tested inherited static skin-attribute lane. Indexed skin influences, additional source deformation methods (DQS), morph-only inherited-animation combinations, animated source normals in editable rigs, broader USD composition/material networks, strict Windows isolation, physical Linux hardware GPU and clean release-machine qualification still require independent tests. Blender and Alembic production scopes are unchanged. BAP-F004/F005/F006 remain unchecked. Exact-batch hosted CI pending at publication.

**Follow-up:** [Batch 21](Scene-Interchange-Batch-21.md) qualifies bounded indexed influences and inherited morph-only animation.
