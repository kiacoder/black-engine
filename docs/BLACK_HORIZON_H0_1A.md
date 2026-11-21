# Horizon One H0.1A — D3D12 Sampled Graphics Texture (2026-11-21)

**2026-11-21 milestone follow-up:** The historical H0.1A next step has since completed through H0.1C.2; current next H0.1C.3. See [checkpoint](REPOSITORY_CHECKPOINT_2026-11-21.md). Original milestone measurements are preserved.

**Historical H0.1A status:** implemented and verified on native D3D12. At that intermediate stage, Vulkan intentionally refused sampled graphics pipelines. **H0.1B has since completed Vulkan support; see [BLACK_HORIZON_H0_1B.md](BLACK_HORIZON_H0_1B.md).** This was the first narrow building block of H0 in [BLACK_HORIZON_V1_SCOPE_CHARTER.md](BLACK_HORIZON_V1_SCOPE_CHARTER.md).

## Contract and implementation

- Opt-in `PipelineDesc::sampledColorTextureV1` adds one graphics RGBA8 Texture2D sampled resource and linear-clamp static sampler. No existing shader/pipeline or vertex ABI changes required.
- `IDevice::BindSampledColorTextureV1(command, texture)` uses the already-extant `TextureUsage::Sampled` and `TextureState::ShaderRead`. Unsupported backends return false.
- D3D12 native implementation creates a shader-visible SRV heap for a sampled RGBA8 committed color texture, adds a t0 descriptor table and s0 linear-clamp static sampler to the graphics root signature, and binds the texture while a graphics render pass is active.
- Graphics root table index is the *first active slot* after the pipeline's existing optional constant blocks, so it works for minimal WVP-only pipelines and leaves the larger BH-001 shader layout intact.
- Validation rejects non-sampled textures, incorrect tracked texture states, inactive graphics contexts and unbound sample-capable pipelines. Descriptor resources are retired fence-safely with the texture.
- Sampled placed/aliased textures are explicitly rejected for now; they require additional SRV lifetime and alias validation before activation. Sampled depth, cubemaps, arrays, mip chains, runtime content upload, persistent descriptor pools and general samplers are **NOT implemented**.
- Vulkan `CreatePipeline` explicitly rejects `sampledColorTextureV1` until H0.1B; an existing backend test now verifies fail-closed behavior rather than pretending Vulkan texture sampling works.

## Hardware proof

- `tests/rhi_d3d12_tests.cpp` renders two different clear colors to a GPU offscreen image, issues `ColorAttachment -> ShaderRead`, samples with HLSL `Texture2D.SampleLevel()`, and reads actual swapchain pixels after GPU fence completion.
- Verified GPU center pixel color A = `(217,20,33)` and B = `(20,217,33)`, matching the two intended red/green source colors.
- Negative test checks that a render target without Sampled usage is rejected by `BindSampledColorTextureV1`.
- Debug and Release native `rhi_d3d12` / `rhi_vulkan` focused suites both passed.
- **Full engine Debug and Release builds passed**; full CTest in each configuration: **58 registered, 57 enabled passed, 0 failed, 1 intentionally disabled Vulkan iGPU test**.
- Logs in `build/h0-1a-*build.log` and `build/h0-1a-full-*-ctest.log`. `git diff --check` passed; CRLF Git warnings were cosmetic.
- No commit/push/reset/clean. Prior Black-Mesh modifications left intact.

## Design boundaries / tech debt

- The D3D12 binding uses a per-texture shader-visible one-descriptor SRV heap. This is a **proof path**, NOT a scalable material binding allocator; a descriptor heap/page allocator and immutable snapshots are next after cross-API verification. One sampled RGBA8 texture per compatible draw only.
- The operation is opt-in and not wired into the production renderer or Black-Horizon preview yet. No skybox/atmosphere is visible from this milestone alone.
- End-to-end texture state barriers and source lifetime need continued tests when adding many textures per frame, in-flight descriptor reuse, mip levels, arrays, cubemaps and depth sampling.
- The Vulkan backend's compute descriptor snapshot/pool implementation is an existing model for graphics descriptors; reuse its per-frame fence-epoch discipline in H0.1B rather than mutating descriptors that a queued draw still references.

## Immediate next step: H0.1B

Implement Vulkan descriptor-set layout `set=0, binding=0` combined image sampler, sampler lifetime, descriptor snapshots with frame-fence-based reuse, tracked ShaderRead validation, and graphics descriptor-set bind. Compile `kSampledPixelGlsl` to SPIR-V, register it and perform the same red/green source render-and-readback test. The old Vulkan fail-closed assertion must then become a positive GPU test. Re-run complete Debug/Release/Black-Mesh regression.

After B succeeds: H0.1C proper pooled D3D12 descriptors and general capability contract; H0.2 HDR textures and proper descriptor-backed constants.
