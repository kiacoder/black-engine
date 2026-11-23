# Horizon One H0.2C.3A — Radiance RGBE file decoding

Date: 2026-11-21
Status: Implemented, GPU-verified on native D3D12 and Vulkan.
Previous: [H0.2C.1/.2](BLACK_HORIZON_H0_2C.md)
Next: H0.2C.3B scene HDR frame-graph and material/environment bindings.

## Implemented

- `engine/black_horizon_rgbe.h/.cpp`: a bounded Radiance RGBE decoder.
- `DecodeRadianceHdr(bytes, out, error)`: binary data to linear RGB32F.
- `LoadRadianceHdrFile(path, out, error)`: reads a real binary file.
- `DecodedRadianceHdr`: width, height, cumulative exposure, linear pixels.
- `tests/black_horizon_rgbe_tests.cpp`: dedicated decoding tests.
- `tests/black_horizon_rgbe_fixture.h`: independent compressed/flat fixtures.
- D3D12/Vulkan RHI suites now load a binary HDR fixture from a temporary
  .hdr file, convert its decoded pixels to six cubemap faces and two mip
  levels, upload all twelve GPU subresources, and sample them in shaders.

## Format handling

Accepts the Radiance or RGBE signature, exact
`FORMAT=32-bit_rle_rgbe`, a blank header terminator, and all eight
signed X/Y major/minor resolution layouts. Modern per-channel RLE
including repeated and literal packets and flat RGBE are supported.
The RGBE shared exponent converts to linear RGB32F; cumulative
EXPOSURE metadata is applied by division according to the Radiance
specification. Gamma metadata is not used as a display transfer.

Unsupported XYZE, custom primaries/color correction and old sentinel
RLE fail with diagnostic errors rather than silently returning
incorrect colors.

The decoder limits files to 64 MiB, headers to 16 KiB, each dimension
to 16384 and decoded pixels to 16,777,216. It rejects malformed
headers, duplicate FORMAT fields, bad exposure, invalid dimensions,
truncated RLE, overlong runs, unexpected bytes and float overflow.

## GPU and regression evidence

The dedicated CPU test covers all eight orientations, correct
exponent/exposure, modern RLE, flat scans, malformed/truncated files,
and real .hdr disk loading followed by cubemap staging.

Both native GPU RHI suites verify a disk-backed compressed RGBE
fixture is decoded, converted to RGBA16F staging bytes, uploaded to
a six-face/two-mip GPU Cube, sampled in the fragment shader and
compared against expected pixel readbacks.

**Exact Release GPU evidence:** D3D12 and Vulkan both read back RGB
**(204,127,50)** for all six cubemap directions and mip level 1 after
the diagnostic Reinhard mapping. The source RGBE fixture decodes to
approximately (3.992,0.992,0.242) linear radiance, preserving
brightness greater than white before display mapping.

- Full Debug build: passed; 59/59 enabled tests passed.
- Full Release build: passed; 59/59 enabled tests passed.
- 60 registered total, one pre-existing disabled Vulkan iGPU test.
- Existing Black-Mesh and renderer tests remain green.

The source .hdr is an encoded test fixture, not a downloaded
environment photograph. Neither real-time sky light nor production
PBR environment reflections are implied.

## Remaining work

H0.2C.3B must integrate an actual HDR scene color target with
frame-graph transitions and output tone mapping. A joint environment
Cube + material textures + lighting uniform descriptor layout is
not yet implemented. GGX prefiltering, diffuse irradiance, atmosphere,
sun, shadows and Black-Mesh lighting remain separate future gates.

## References

- Radiance header/orientation: Greg Ward, radiance-online.org discussion
- RGBE scanline encoding: Radiance source color.c
- Radiance filefmts.pdf: cumulative EXPOSURE metadata

Git work remains local and uncommitted above checkpoint 5703dda.
