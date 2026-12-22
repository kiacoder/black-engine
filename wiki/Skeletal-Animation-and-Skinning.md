# Skeletal Animation and Skinning

The first native GLB/glTF CPU skin lane can deform a genuine authored rig from normalized four-influence weights and inverse bind matrices. The native Scene accepts successive immutable snapshots; this was the initial Batch 5 CPU path.

![Black Engine native CPU skin snapshots and Blender point comparison](../docs/media/skin-deformation-comparison.png)

[Full technical contract and reproducible evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_05.md) covers hierarchy, palette math, mesh stream validation, inverse-transpose normals, tangible vertex-error measurement and explicit limits. The format-neutral deformation oracle is intended to validate future FBX and GPU implementations. [Previous transform-clip lane](../docs/BLACK_ASSET_INTERCHANGE_BATCH_04.md) | [Full asset pipeline](Black-Asset-Pipeline.md).

## Batch 6: FBX, GPU compute and live playback

![Native GPU skin preview](../docs/media/skin-live-gpu-comparison.png)

[Batch 6 technical evidence and launch commands](../docs/BLACK_ASSET_INTERCHANGE_BATCH_06.md). Actual RTX 4060 D3D12/Vulkan, CPU/GPU deformation comparisons, looping 11-joint character, and FBX rig. GPU path uses synchronous readback and renderer reupload; no zero-copy claim.

## Batch 7: resident GPU playback, animation state graph and morphs

![Native CPU/GPU animation evidence](../docs/media/animation-batch7-native-proof.png)

[Technical evidence, limits and launch instructions](../docs/BLACK_ASSET_INTERCHANGE_BATCH_07.md). Direct compute-to-vertex rendering on native Vulkan/D3D12, CPU fallback, local TRS crossfades, root translation extraction, core glTF morphs, and real 32-character plus large rig benchmarks. Not yet full Scene/PBR/editor/cooked game or Linux physical GPU qualification.
