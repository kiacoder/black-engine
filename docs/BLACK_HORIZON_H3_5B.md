# Black-Horizon H3.5B.1 — Local aerial-perspective preview

> **2026-11-23 documentation navigation note:** This is **dated milestone / test-probe evidence**, not the latest whole-engine status. Use [CURRENT_STATUS](CURRENT_STATUS.md) for versions and qualified 81-test registry, [NEXT](NEXT.md) for active research, and the [modular-weather ADR](BLACK_HORIZON_MODULAR_WEATHER_ARCHITECTURE.md) for approved **design only**. Earlier pass counts are valid for their dated checkpoint, not automatically for the current worktree.


**Checkpoint:** November 23, 2026. This is an opt-in, physically *informed*
single-scattering **preview** in the classic GGX renderer, not the full H3.5B
volumetric/froxel integration or H4 environment lighting.

## What changed

1. **Physical reference** — The new
   `EvaluateAerialPerspectiveSegmentV1` CPU function integrates RGB
   atmospheric transmittance and first-order Sun in-scattering over an
   explicitly finite camera-to-surface segment. Its midpoint integration
   uses the same altitude-density/extinction functions and ground-occluded
   Sun transmittance from H3.1. Planet and atmosphere boundaries limit the
   segment. Zero distance is an identity; invalid inputs are transactional.
2. **GPU local approximation** —
   `EvaluateLocalAerialPreviewV1` samples a 1000 m horizontal ray at the
   camera's valid atmosphere-reference altitude and derives an average
   effective extinction coefficient plus RGB single-scattered source
   radiance. The *classic five-sphere GGX preview* receives these coefficients
   through otherwise unused fields of its existing **64-byte lighting
   push-constant ABI**; the authoritative Scene Sun, atmosphere sky UBOs,
   textured/glTF PBR UBO layouts and all other renderer modes are unchanged.
   Fragment shader equation:
   `radianceOut = radianceSurface * exp(-sigma*distanceMetres) +
                  sourceRGB * (1-exp(-sigma*distanceMetres))`.
   This applies before the legacy studio-preview display transfer.
3. **Camera depth per API** — D3D12 `SV_POSITION.w` uses clip-W directly in
   our vertex/pixel shader path. Vulkan `gl_FragCoord.w` uses reciprocal
   clip-W. Separate expressions are required or the effect becomes weaker
   with distance. Depth is clamped to nonnegative values for the preview.
4. **Vulkan shader artifacts** — Our Vulkan RHI matches canonical GLSL
   and loads a **precompiled SPIR-V binary** from a generated uint32 header.
   Changes to `black_horizon_preview_sources.h` therefore require rebuilding:
   - `engine/shaders/black_horizon_preview.frag`
   - `engine/shaders/black_horizon_preview_frag.spv`
   - `engine/shaders/generated/black_horizon_preview_frag.h`

   Use `python tools/compile_preview_shader.py --write` to regenerate all
   three from the canonical GLSL and validate SPIR-V, or `--check` to verify
   canonical source and artifacts are synchronized. The new CTest gate
   performs a source/SPIR-V check to prevent silent stale-shader parity.

## Test it interactively

The ordinary `run-black-horizon.cmd` remains the original H3.5A showcase.
The new opt-in mode adds *local aerial preview*:

```powershell
# Run these commands from your Black Engine repository root.
.\run-black-horizon.cmd aerial
.\run-black-horizon.cmd vulkan aerial
```

The launch flag `BLACK_ENGINE_AERIAL_WORLD_SCALE=2500` interprets each demo
world unit as **2500 physical metres** when evaluating local extinction.
That is intentionally magnified for visibility in a tiny five-sphere stage,
NOT a statement that the scene's literal units are kilometers. The renderer
also accepts 1..10000 metres/world-unit as a bounded opt-in environment
parameter. With the flag absent, the previous image is preserved.

## Real GPU evidence

The same matte object was captured at camera distances of **4 and 25 world
units**, first with the local aerial preview disabled and then enabled.

| Frame | No aerial preview, both APIs | Preview enabled, both APIs |
|---|---|---|
| Near (4) | RGB (197, 189, 172) | RGB (196, 187, 171) |
| Far (25) | RGB (197, 189, 172) | RGB (186, 178, 169) |

D3D12 and Vulkan center-pixel values are identical in both configurations.
Full-frame D3D12/Vulkan mean RGB differences for enabled images were
around 0.003 and 0.008–0.010 per channel, without image normalization or
post-flipping. That demonstrates a stronger optical change with distance,
not that the full image matches physically based terrain or volumetric fog.

The permanent GPU regression `renderer_horizon_h35b_aerial_preview`
captures both distances with preview on/off on both APIs and rejects
incorrect or absent distance response and substantial cross-API divergence.
It also checks the Vulkan shader artifact sync.

## Boundaries and next steps

- Only **classic GGX preview** geometry uses this shader effect. UV textured
  glTF/PBR materials do not yet receive aerial perspective. The physical sky
  continues through the existing H3.4 background pass, unaffected.
- The production GPU preview uses one **scalar effective extinction** derived
  from physical RGB transfer and one RGB source sampled at camera-reference
  altitude. It assumes a homogeneous medium along each view ray. It is not
  direction-specific near the Sun, nor a full numerical integral over surface
  depth. The CPU oracle, in contrast, integrates RGB optical extinction and
  single scattering along the segment.
- Preview shader still includes *temporary studio reflection cards* and
  its own LDR display transform, so these test colors are not calibrated
  reference radiances. This patch does not add filtered IBL or GI.
- No shadow maps, cloud scattering, interiors, terrain lighting, physical
  night environment or depth-buffer aerial composite are claimed.
- **Next:** a production aerial-perspective path with true camera-relative
  depth/world-position for all material families, directionally varying RGB
  transmittance and in-scattering (preferably depth-aware HDR post pass or a
  froxel volume), with benchmark/validation hooks and new Black-Lab captures.

No commit, push, automatic baseline rewrite or mutation of external assets.

## Final acceptance (November 23, 2026)

Release `ALL_BUILD` compiled successfully and the focused H3.5 checks all passed **4/4 on Release and Debug** (`black_horizon_atmosphere`, `renderer_horizon_h35_sun_coupling`, `renderer_horizon_camera_boundary_flight`, `renderer_horizon_h35b_aerial_preview`). Debug native harness and interactive app targets compiled. Complete Release project registry **80 CTests, 79 enabled PASS, one deliberately disabled Vulkan iGPU**. The broad 77 enabled tests passed together; two known-slow D3D12 RHI wrapper entries passed separately (43.51 s, 41.70 s). Canonical GLSL/precompiled SPIR-V sync check passed. `git diff --check` returned 0 (only normal Windows LF/CRLF conversion notices). This is not a claim of a full Debug whole-project regression or of completed H3.5B physical volumetric aerial perspective. All changes saved in the working tree; no commit/push.
