# Shared sky playbook: Project Horizon

## December 2026 audit lesson

Current native F2 Scene Editor exposes the existing validated atmosphere and baked-sky controls and undo/redo. Live edits are in-memory and atlas enable requires valid assets. The published earlier Horizon preview has its original controls; broad profile persistence remains open. [Retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

**Worked example.** Keep one authored look across two renderers without tying gameplay, geometry lighting or the future editor to the background pass. Start with the [native scene guide](../docs/PROJECT_HORIZON_CUMULUS_SKY.md) for executable, profile values and capture flags.

## Tune the thing you actually want to change

| If the goal is… | Use… | Do not change… |
|---|---|---|
| Move the cloud banks in the frame | Cloud yaw | Camera, sun direction or scene geometry |
| Freeze weather for a side-by-side | Wind set to zero, or a fixed capture time | Fixed-step physics or input |
| Keep drift but stop changing silhouettes | Shape strength set to zero | Wind speed |
| Compare clouds against the same baked clear sky | Contrast set to zero | The sun and clear bake |
| Compare against the original physical atmosphere | Disable the baked layer | Treat this as the same control as contrast zero |
| Add a broad bank or a tall billow | Change the lobes and rebake; retain one cumulus family | Do not stack a separate wisp layer into the accepted preset |
| Change illumination on the mountain or nearby fog | Use a separate lighting or depth-aware weather experiment | Do not infer this from a brighter background |

The approved sky uses a display-referred clear atlas (including the deliberately oversized visible sun) and a signed cloud contribution. The runtime warps only the cloud lookup. Native HDR applies an inverse mapping for the expected composite; the game consumes the same bake through a different path. Exact decoded input bytes are not a promise of identical screenshots from different renderers. Alternate compositing, cloud shadows, reflections and live volume integration are not proven by this work.

## Compare the right frames

1. Capture the old look and the candidate at the same camera transform, resolution, exposure/composite and weather time. If testing only motion, use the same preset at 0 and 60 seconds instead.
2. Label the actual backend, adapter, scene revision and preset. Keep clear and cloud captures side by side. When testing cloud-only changes, check recognizable background landmarks and foreground lighting for unintended changes.
3. Inspect the horizon and cube-face boundaries, the sun disc at the same field of view, small cloud silhouettes, and foreground occlusion. Do not judge motion from one frame.
4. Use a separate warmed run to claim performance. PPM readback and isolated render-pass timing do not measure displayed FPS.

**Evidence boundary:** Actual Windows Vulkan captures ran on the RTX 4060 Laptop GPU with the native v63 scene. Native D3D12 startup was corrected on 2026-12-23: integrated default cumulus 39.375 s, explicit offline 11.329 s, default clear 10.531 s; earlier online-only reference 117.266 s. All cumulus D3D12 captures are byte-identical. Cold driver/PSO costs and cross-API image parity remain distinct qualification items. See [BE-002 proof](../docs/BLACK_ENGINE_BE002_STARTUP_QUALIFICATION.md) and [Horizon findings](../docs/PROJECT_HORIZON_FINDINGS.md).

## Future editor acceptance (not implemented)

Load the existing scene profile; preserve units and validated bounds from the [scene contract](../engine/black_horizon_baked_sky.h). Apply numeric edits through the scene setter using the same atlas handle. Replace the handle only on asset replacement. Confirm an invalid edit keeps the prior preview. Test undo/redo and save/reopen, then repeat a fixed-camera capture from the reopened scene. Never change the baseline preset when the user is editing a scene override.
