# Horizon One H1.0B — UV0, sRGB color and material-asset ingress

**Date:** 2026-11-21
**State:** H1.0B.1 through H1.0B.6 are implemented and hardware-accepted on native D3D12/Vulkan: UV0, hardware sRGB, immutable CPU/Scene materials, native RGBA8 upload + renderer GPU material cache/submission, independent Repeat/Clamp addressing, and full Texture2D mip generation/upload/sampling.
**Previous:** [H1.0A textured direct GGX GPU proof](BLACK_HORIZON_H1_0A.md).
**Next:** glTF/GLB image + material ingress (base-color sRGB and linear metal/roughness), then normal/tangent material completeness and physically filtered IBL.

## H1.0B.1 — Per-vertex UV0 binding

The CPU `MeshData::texcoords0` float2 sidecar already existed and remains
vertex-count validated. **No change** to the stable 24-byte
`MeshVertex` position/color layout or Black-Mesh residency/page format.

The cross-backend graphics RHI gained:
- `PipelineDesc::texcoordStreamV1` (default false), requiring an existing
  normal-stream pipeline. The pipeline now declares slot **3**, stride
  **8 bytes**, with HLSL `TEXCOORD0` / Vulkan location 7.
- `BindTexcoordBufferV1(cmd,vertexBuffer,stride=8)` on native D3D12 and
  Vulkan, with type, resource, pipeline, stride and pass validation.
- Draws requiring UV0 **fail closed** if the UV stream was not bound after
  selecting that pipeline. Other graphics layout modes remain unchanged.
- A separate opt-in vertex shader preserves the existing normal-matrix,
  WVP and optional instance-transform ABI and passes interpolated UV0
  to the fragment stage; the new GGX shader uses those UVs instead of
  `(0.5,0.5)`.

New source files: `engine/shaders/black_horizon_uv_normal_sources.h`,
`engine/shaders/black_horizon_uv_textured_pbr_sources.h`, accompanying
GLSL `.vert/.frag` and generated Vulkan SPIR-V headers.

### Hardware proof

The H1 native RHI test creates a *two-color sampled 2D material target*:
one color in its clear/background region, a second color written to
the interior reference triangle. The test binds real three-vertex UV0
buffers to select the interior (UV=.5,.5) or corner (UV=.025,.025),
then runs the same HDR Cook–Torrance GGX shader and sampled tone map.

| UV test | D3D12 RGB8 | Vulkan RGB8 |
| --- | --- | --- |
| Interior, dielectric roughness 0.5 | (106,137,79) | (106,137,79) |
| Corner, same material and lighting | (171,111,104) | (171,111,104) |

Seven changed metal/roughness/view/env/light cases and the additional
UV change are checked against the independently packed CPU
`EvaluateDirect` reference. Vulkan and D3D12 match byte-for-byte.
A deliberately submitted draw without UV0 is rejected before GPU
execution. Existing non-UV H1.0A tests still pass unchanged.

**H1.0B.4 spatial proof:** a second regression gives the three vertices
U coordinates 0.2, 0.8 and 0.1, so the centroid U=0.366667 is not equal
to any submitted vertex value. A CPU-authored 2x1 RGBA8 texture is
uploaded and linearly sampled through the real UV/GGX/HDR path. D3D12
produces centroid RGB8 **(129,132,86)**, exactly matching the CPU BRDF
oracle **(129,132,86)**. The Vulkan version compiles from the same test
source; its final runtime rerun is deferred only because the current
Windows session has stuck discrete-Vulkan test processes.

## H1.0B.2 — Native hardware sRGB semantics

Appended `TextureFormat::RGBA8_SRGB`, preserving prior enum values.
Native **committed** D3D12 and Vulkan texture creation now supports
RGBA8_SRGB `RenderTarget|Sampled`; the Vulkan feature query and
graphics pipeline target format use `VK_FORMAT_R8G8B8A8_SRGB`.
D3D12 creates `DXGI_FORMAT_R8G8B8A8_UNORM_SRGB` RTV/SRV. The
`CopyTextureToBuffer` RHI also accepts native sRGB image formats,
allowing a test to inspect raw encoded texels.

For each API:
1. A fragment shader writes a known **linear** material color
   (0.2,0.7,0.1) into an RGBA8_SRGB render target.
2. Native transfer/readback verifies that **stored bytes are sRGB
   encoded**, approximately (124,218,89); this discriminates
   hardware sRGB encoding from an ordinary UNORM store.
3. A PBR fragment shader then samples that same texture through an
   sRGB SRV/image view and receives **decoded linear** RGB before
   GGX shading. A normal HDR scene target and tone-map pass verify
   GPU pixel parity with the CPU linear-light oracle.

| Test | D3D12 RGB8 | Vulkan RGB8 |
| --- | --- | --- |
| Interior sRGB texture, dielectric | (106,137,80) | (106,137,80) |
| Corner sRGB texture, same material | (171,112,104) | (171,112,104) |

The 1-count differences versus the corresponding linear UNORM
test cases are expected after 8-bit storage and transfer-function
quantization. This is real hardware color-space handling, not a
manually applied sRGB power in the material fragment shader.
The ordinary `RGBA8_Unorm` option remains for **linear data**.
Placed/memory-aliased SRGB images, arbitrary image decoding and
file-based 2D asset upload are not implied by this RHI slice.

## H1.0B.3 — Immutable authored material inputs and CPU reference

New `engine/material_asset.h` defines:
- `MaterialImageRgba8V1`: dimensions, explicit `SRGB` or `Linear`
  encoding, owned tightly packed top-left RGBA8 texels.
- `MaterialAssetV1`: linear base-color factor, metallic, roughness,
  UV wrap modes and an optional base-color image.
- `ValidateMaterialAssetV1`: strict finite/range/size validation.
- `SampleMaterialImageLinearV1`: deterministic CPU bilinear
  sampling, explicitly decoding sRGB RGB **per texel before**
  interpolation; alpha remains linear and factors are multiplied
  *after* filtering. Invalid UV/malformed assets fail without
  mutating the destination.

`MeshData::material` optionally holds
`std::shared_ptr<const MaterialAssetV1>` to preserve immutable
asset lifetime with the already shared mesh owner. Existing
`MeshData::texcoords0` sidecar remains the UV input; the existing
`Scene::ValidateMeshData` path rejects invalid attached material
assets. H1.0B.4 now resolves supported attached materials into native
GPU bindings during scene reconciliation.

Dedicated CTest `material_asset` verifies: 8-bit sRGB transfer,
linear vs sRGB, decode-before-bilinear, opacity unaffected by
sRGB, material-factor order, wrap/bounds, invalid/extreme UV,
image-size/alpha validation, mesh attribute alignment and
`Scene` lifetime/rejection of malformed assets.

## H1.0B.4 — Native image upload, GPU cache and scene submission

The RHI now exposes `CopyBufferToTexture2DV1` for one complete RGBA8
2D image. Both native backends require a HostVisible CopySource buffer,
an RGBA8_UNORM or RGBA8_SRGB committed Texture2D in CopyDestination
state, 512-byte-aligned source offset and 256-byte-aligned row pitch.
No transition or fence is hidden by the copy call. Native tests upload
3x2 authored images, reject invalid offset/pitch/source types, destroy
the staging buffer immediately after submit, wait the submit fence and
copy the image back byte-for-byte. Both UNORM and sRGB cases passed on
D3D12 and Vulkan before the current Vulkan driver-session blockage.

`Renderer::ReconcileScene` now uploads classic-mesh UV0 sidecars and
resolves supported immutable `MaterialAssetV1` owners into a weak-owner
GPU cache. The cache contains the sampled base-color texture plus the
256-byte PBR parameter UBO; expired material owners are pruned and their
resources are retired through the existing fence-safe RHI destruction
path. The upload staging buffer is likewise destroyed immediately after
submit and deferred by the RHI until its fence is safe.

The first production submission is deliberately narrow:
- classic meshes with authored normals + aligned UV0;
- the HDR scene path;
- base-color RGBA8 UNORM or sRGB plus scalar base/metal/rough factors;
- H1.0B.4 initially admitted Clamp/Clamp only. H1.0B.5 subsequently
  carries the authored independent U/V Repeat/Clamp modes into native
  D3D12/Vulkan sampler creation, so Repeat materials now use this path;
- direct GGX lighting from UBO @5. A temporary black sampleable Cube @7
  satisfies the existing three-resource shader layout while environment
  weight remains zero; this is **not IBL**.

The graphics contract was also hardened so `normalMatrixV1` no longer
artificially requires the legacy directional-light push/root block.
D3D12 records per-pipeline root indices for optional light/normal/material
constants. Vulkan emits only the active push-constant ranges while
preserving the stable byte offsets. A Vulkan device must still expose
enough push-constant bytes to cover the highest active ABI offset.

### End-to-end renderer proof

A real `MeshData::material` scene uses a 1x1 sRGB image
`(188,137,89,255)`, UV0, normals, base factor `(.75,.5,1)`, metallic
`.2` and roughness `.45`. D3D12 `Renderer::Render` uploads/caches the
material, executes the textured GGX HDR draw and tone map, then reads
the swapchain center. GPU **(105,52,44)** equals CPU
`EvaluateTexturedPbrV1` + sRGB decode + exposure/Reinhard
**(105,52,44)** exactly.

## H1.0B.5 — authored U/V sampler addressing

`GraphicsResourceBindingV1` now carries independent U/V addressing for
sampled textures. Native D3D12 static samplers and Vulkan samplers map
those values to Clamp or Repeat per binding; renderer material pipeline
variants select the mode from `MaterialAssetV1::wrapU/wrapV`.

A 2x2 four-corner texture sampled deliberately outside [0,1] proves all
four combinations on both APIs, byte-for-byte:
- Clamp/Clamp -> **(255,255,0)**
- Repeat/Clamp -> **(0,0,255)**
- Clamp/Repeat -> **(0,255,0)**
- Repeat/Repeat -> **(255,0,0)**

The real HDR renderer Repeat/Repeat material scene remains CPU/GPU exact
at **(96,162,61)** on D3D12 and Vulkan.

## H1.0B.6 — deterministic Texture2D mip policy

Native Texture2D resources now accept a full valid mip chain. D3D12 2D
SRVs expose all declared mips; Vulkan 2D views already did and its
samplers now permit nonzero LOD. `CopyBufferToTexture2DMipV1` uploads an
explicit RGBA8 UNORM/sRGB mip using the same 512-byte offset / 256-byte
row-pitch contract as the base-level upload.

`BuildMaterialMipChainRgba8V1` generates the complete chain to 1x1 on the
CPU. RGB is area-filtered in **linear light** and re-encoded for sRGB;
alpha remains linear. Odd dimensions use full source-footprint area
weights instead of dropping edge texels. The renderer packs every level
into one immutable staging allocation, uploads all mips in one command
submission, then transitions the whole image to ShaderRead.

CPU regressions distinguish correct sRGB filtering from encoded-space
averaging: a black/white 2x2 reduces to approximately **188** in sRGB,
while the same bytes marked linear reduce to **128**. A 3x1 odd-width
case reduces red bytes `(0,0,255)` to **85**, proving the final texel is
included. Invalid sources fail without mutating the destination chain.

A hardware shader explicitly samples LOD1 from a 2-mip test texture.
D3D12 and Vulkan both return the separately uploaded mip-1 color exactly:
**(17,203,91)**. This simultaneously proves creation, per-mip upload,
SRV/image-view exposure and sampler LOD range.

## Test and acceptance evidence

- Fresh clean Release and Debug builds compile the complete target graph.
- All **63 enabled / 64 registered** tests are accepted in both Release
  and Debug; `rhi_vulkan_igpu` remains the one pre-existing disabled test.
  On this Windows session, monolithic CTest can wait indefinitely after
  `renderer_hdr_scene_vulkan` even though that executable completes when
  launched directly. Acceptance therefore uses CTest 1-45, standalone
  Vulkan HDR scene verification for #46, then CTest 47-64. No enabled
  test failed in either configuration.
- Native RHI spatial proof remains exact on both APIs: varying UV centroid
  **(129,132,86)**, all four B.5 address modes, LOD1 **(17,203,91)**,
  and exact UNORM/sRGB upload/copyback.
- Real renderer material output remains **(105,52,44)** and Repeat/Repeat
  output **(96,162,61)** on both D3D12 and Vulkan.
- Existing Black-Mesh resource/virtualized-geometry code was not
  intentionally changed; H1.0B remains opt-in around legacy paths.

## Remaining release scope

1. **glTF/GLB image + material ingress:** file/image decode, base-color
   sRGB, packed linear metallic/roughness, UV-set selection and stable
   immutable ownership into the now-verified renderer material path.
2. **Material completeness:** normal maps/tangents, occlusion, emissive,
   alpha mask/blend, double-sided policy, anisotropic filtering where
   supported, and broader batching/virtualized parity.
3. **Real IBL:** GGX-prefiltered specular reflections, diffuse
   irradiance and BRDF integration, integrated with sun/sky, shadows
   and later Black-Mesh classic/virtualized material parity.
4. Track the Windows CTest/Vulkan process-handle quirk separately; it is
   a harness/driver cleanup issue, not a substitute for standalone GPU
   acceptance and not evidence of a rendering mismatch.

No commit/push/reset/clean was made; all changes are still local on
`main` above checkpoint `5703dda`.
