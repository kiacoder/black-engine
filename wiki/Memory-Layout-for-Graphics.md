# Memory layout for graphics programmers

Format describes what bytes encode; layout describes where those bytes land. A 1920×1080 RGBA8 level has 8,294,400 tightly packed bytes (~7.91 MiB). This excludes padding, samples, additional allocations, and other mip levels. A large square power-of-two 2D texture with a complete uncompressed mip chain approaches 4/3 the texel count of level zero. Block-compressed textures have minimum block footprints, so count blocks rather than assuming an exact 4/3 factor.

## The address calculation

For an uncompressed interleaved buffer, the byte offset is base + y×rowStride + x×bytesPerPixel. For block compression, locate the block using integer division by block width and height; stride applies to rows of blocks. Decode within that block rather than indexing as raw colors. See the [row-stride lab](Lab-Texture-Row-Stride.md).

**Vertices:** Interleaving position, normal, and UV makes attributes adjacent for a material pass. Separate position data can be useful when a depth-only pass does not need the other streams. Neither layout wins everywhere. Hold the geometry and shaders fixed, compare GPU timings and memory counters, and check whether your capture is measuring vertex fetch or something else.

**Shader-visible structs:** A host language's size and member offsets may differ from shader layout rules. Specify offsets, use deliberate padding where required, and assert offsets and total size. Start with a tiny buffer containing distinct values in adjacent fields and inspect what the shader read.

| Symptom | First check |
|---|---|
| Image diagonally sheared | Row pitch or copy extent |
| Red and blue exchanged | Channel order and swizzle |
| Values correct in CPU inspector, wrong in shader | ABI offsets, binding size, or struct-array stride |
| Texture hues correct, lighting wrong | sRGB decode may be applied to data maps |

Primary references: [WebGPU image data layouts](https://www.w3.org/TR/webgpu/#dictdef-gputexelcopybufferlayout) and [WGSL memory layout](https://www.w3.org/TR/WGSL/#memory-layout). See also [Textures and sampling](Textures-and-Sampling.md).

## Native interchange lessons and reusable qualification (2026-12-22)

Optional aligned second joint lanes/BSX v3 preserve old binary layouts and reject truncation. .bchar v2 self-contained curves/geometry and versioned bounds; editor sidecars separate. Resource bytes in diagnostics are logical residency, not all VRAM.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
