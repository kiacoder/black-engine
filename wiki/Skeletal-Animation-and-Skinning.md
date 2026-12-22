# Skeletal Animation and Skinning

The first native GLB/glTF CPU skin lane can deform a genuine authored rig from normalized four-influence weights and inverse bind matrices. The native Scene accepts successive immutable snapshots; there is no real-time GPU animation pipeline yet.

![Black Engine native CPU skin snapshots and Blender point comparison](../docs/media/skin-deformation-comparison.png)

[Full technical contract and reproducible evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_05.md) covers hierarchy, palette math, mesh stream validation, inverse-transpose normals, tangible vertex-error measurement and explicit limits. The format-neutral deformation oracle is intended to validate future FBX and GPU implementations. [Previous transform-clip lane](../docs/BLACK_ASSET_INTERCHANGE_BATCH_04.md) | [Full asset pipeline](Black-Asset-Pipeline.md).

## Batch 6: FBX, GPU compute and live playback

![Native GPU skin preview](../docs/media/skin-live-gpu-comparison.png)

[Batch 6 technical evidence and launch commands](../docs/BLACK_ASSET_INTERCHANGE_BATCH_06.md). Actual RTX 4060 D3D12/Vulkan, CPU/GPU deformation comparisons, looping 11-joint character, and FBX rig. GPU path uses synchronous readback and renderer reupload; no zero-copy claim.
