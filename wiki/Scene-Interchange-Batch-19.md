# Black Asset Pipeline: Scene Interchange Batch 19

Date: 2026-12-23. Engine only, direct main. **Inherited USD skeleton/animation relationships and face-varying authored normals qualified in the bounded classicLinear profile; not unrestricted UsdSkel or full production qualification.**

## Engineering implementation

The OpenUSD SDK's BindingAPI supports inheriting skeleton and animation-source relationships through ancestors. The bridge now resolves the nearest authored relationship, validates one absolute local prim target and its type, then independently cross-checks GetInheritedSkeleton/GetInheritedAnimationSource and the actual skeleton query's animation. The ancestral Xform and SkelRoot can carry the binding API without being deformed meshes. The set of consumed authored relationships is tracked; orphaned authored relationships, bad overrides and mismatched SDK queries fail closed. Local explicit joint indices, weights, bind matrix and joint palette are still required; more general ancestral attribute inheritance is not claimed.

The native scene route already expands geometry into ordered face corners. A normal can now differ at two corners sharing the same point in both editable rigs and the baked geometry-cache route. Baked normals distinguish vertex/varying from faceVarying cardinality, preserve original corner order, apply point-indexed normal morph offsets to every corresponding corner before skinning, expand validated point influence rows per corner, and use the SDK classicLinear normal function with mapped matrix palette. The Python SDK does not expose SkinFaceVaryingNormals, so this explicitly expanded call preserves the source per-corner semantics without averaging or replacing normals. Winding conversion selects the correct original corner after a flip. Both native and baked routes check indexed element size, valid table/index, and reject unauthored-value indices before flattening; malformed cardinality, missing or degenerate normals fail rather than being silently normalized. No cooked version change or new runtime skinning mode.

Primary reference: [OpenUSD BindingAPI](https://openusd.org/release/api/class_usd_skel_binding_a_p_i.html), [UsdSkel schema details](https://openusd.org/release/api/_usd_skel__schemas.html), [UsdGeom Primvar](https://openusd.org/release/api/class_usd_geom_primvar.html).

## Qualification

Two genuine RiggedFigure-derived moving skeleton scenes with a SkelRoot skeleton relationship, an Xform ancestor animation relationship, a directly bound marker override, affine geomBind, reordered sparse tracks, eight influences and three linked material partitions. One source uses reversed indexed face-varying primvars; the second uses the directly authored normal attribute. The marker uses the other normal representation in each case and one case reverses winding. Both include deliberately discontinuous normals on shared point corners and signed point-indexed morph normal offsets. A direct-binding control differs only in the relationship placement and emits the same GLB hash.

| Fixture | Discontinuous repeated corners | Native pose samples / OS | Logical overrides / OS | Max position difference (m) | Max normal difference | Baked frames / OS | Cache bytes match OSes? |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| InheritedIndexed | 426 | 28 | 6 | 2.16894e-06 | 1.42317e-06 | 16 | True |
| InheritedAuthored | 426 | 28 | 6 | 2.16894e-06 | 1.42317e-06 | 16 | True |

The independent reference implements weighted row-vector LBS for points and all original face corners, including local palette mapping, inverse bind, inverse-transpose normals, source world transform, units and orientation. It separately checks against the SDK's point and normal functions. Native real-time CPU poses and logical weight edits across Windows trusted and strict WSL compare 114,240 triangle corners, 112 pose samples and 24 signed edits. Max native pose error 2.16894e-06 m and normal error 1.42317e-06. All editable GLB and cooked character output pairs are byte-identical across operating systems. Both direct/inherited controls match exactly; source-free character player reopens all four outputs and reports distinct playback. Baked route compares 64 frame samples; all 53,760 decoded BLACKGEO triangle corners exactly match their baked GLB positions and normals on the same platform. Cross-platform baked maximum decoded position and normal differences: 0 m and 0. 48 native/baked malformed cases reject transactionally across the two platforms: explicit empty, wrong or multi-target overrides, orphan relationship, wrong cardinality, out-of-range normal indices. Source bytes untouched.

## GPU and regression

Eight actual Windows RTX 4060 native runs: two fixtures x Vulkan/D3D12 x resident PBR inspector and explicit compute readback. Each renders 31 sampled poses. Four actual PBR inspector control tests save/reopen, Undo/Redo, verify linked logical morph edits and exact pixel restoration for morph/bone/weight. Four explicit compute readback tests compare actual CPU/GPU output; max component error 2.38419e-07; 4/6 paired cross-backend readback images have identical bytes. Seven previous native rig variants per OS (including direct bindings, mapped joints, inbetweens, mixed native palettes) retain previous GLB, character and applicable cache hashes; registry rollback and source-free player pass. Hosted scene SDK workflow includes the new test.

![Actual native Vulkan and Direct3D 12 pose checkpoints](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch19-hard-edge-playback.jpg)

![Actual render close crops, nearest-neighbor enlargement](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch19-hard-edge-close.jpg)

[Structured numeric evidence](https://github.com/kiacoder/black-engine/blob/main/docs/media/scene-interchange-batch19-results.json)

## Scope and next gate

This closes the tested inherited relationship and authored hard-edge normal gate, not all USD feature combinations. Broader inherited influence/method/geomBind semantics, arbitrary ancestral overrides, morph-only inherited-animation combinations, animated source normals in editable rigs, dual-quaternion skinning, unrestricted USD composition/material networks, strict Windows isolation, physical Linux hardware GPU and clean release-machine qualification require independent tests. Blender and Alembic production scopes are unchanged. BAP-F004/F005/F006 remain unchecked. Exact-batch hosted CI pending at publication.

**Follow-up:** [Batch 20](Scene-Interchange-Batch-20.md) qualifies bounded inherited skin attributes.

Hosted CI for exact Batch 19 commit 17cec00 is now green: [Windows](https://github.com/kiacoder/black-engine/actions/runs/51330315065), [Linux](https://github.com/kiacoder/black-engine/actions/runs/51330315030), [scene SDK](https://github.com/kiacoder/black-engine/actions/runs/51330315016).
