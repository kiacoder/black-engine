# Skeletal Animation and Skinning

The first native GLB/glTF CPU skin lane can deform a genuine authored rig from normalized four-influence weights and inverse bind matrices. The native Scene accepts successive immutable snapshots; there is no real-time GPU animation pipeline yet.

![Black Engine native CPU skin snapshots and Blender point comparison](../docs/media/skin-deformation-comparison.png)

[Full technical contract and reproducible evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_05.md) covers hierarchy, palette math, mesh stream validation, inverse-transpose normals, tangible vertex-error measurement and explicit limits. The format-neutral deformation oracle is intended to validate future FBX and GPU implementations. [Previous transform-clip lane](../docs/BLACK_ASSET_INTERCHANGE_BATCH_04.md) | [Full asset pipeline](Black-Asset-Pipeline.md).
