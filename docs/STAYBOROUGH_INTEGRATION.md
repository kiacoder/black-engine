# Stayborough + Black Engine integration

**Status, 2026-12-20:** Stayborough **v0.17 Cumulus Preview** is a standalone internal Windows walking and courtyard build. The separate playable Project Horizon mountain-base demo uses its cloud bake through the [native baked-sky scene contract](PROJECT_HORIZON_CUMULUS_SKY.md). This is not a game launch or the completed Day One campaign.

## Where each part lives

| Part | Owner / location |
| --- | --- |
| Engine sources and Project Horizon demo | Local review branch review/ahura-stayborough-movement-20261219. Shared sky implementation was committed as a3011d9. Main/public source was not changed by that release candidate. |
| Standalone Stayborough game | THINKCOCO, D:\BlackProjects\Stayborough. Current run shortcut is **Play Stayborough - Cumulus Preview**. A Windows v0.17 ZIP sits beside its README. Older previews remain archived. |
| Movement and physics | Jolt character/world adapter with the game's own collision fixture. No hotel-wide renovation, working reception doors, or dollhouse view yet. |
| Rendering | The game uses a small Black Engine Vulkan path and a CPU fallback. The mountain-base demo is a separate native HDR scene. Sharing the bake does not make the two renderers identical. |
| Audio | 16 recorded footstep clips embedded in the EXE, mixed using eight XAudio2 voices. Sound, physics, and sky are separate. |
| Cumulus source | The [approved PNG](../assets/horizon/stayborough-cumulus-v17.png) and [reproducible bake](../tools/horizon/bake_unified_cumulus.py) are in the engine checkout. The game packages its decoded atlas as an executable resource. |

## Baselines and validation

- v0.14 introduced shape variation to the existing drift. v0.15 added a separate cirrus layer; the user rejected its mixed art direction.
- v0.16 fixed a camera-turn clipping overflow in the game and kept the v0.15 sky. v0.17 removes cirrus and uses one volume model for six cumulus forms. The v0.16 clipping fix is retained.
- v0.17 passed 1,728 camera poses each on CPU and Vulkan, input/paint and pause, the recorded audio overlap check, and timed sky captures. These are bounded checks, not a guarantee of no crashes or a live FPS benchmark.
- The bigger sun, original level lighting and game layout are unchanged. The visible sky has baked lighting and no runtime cloud shadows.
- Project Horizon was verified on Vulkan with the v63 world; the attempted D3D12 demo startup timed out. Do not mix that result with the game's CPU + Vulkan verification.

## What the walkthrough taught us about the first playable slice

Keep the hotel layout, room identity, and placed items in shared state. First-person and dollhouse should be two views of that state, not two copies of a room. Proposed acceptance: interact with an object in one room, switch to dollhouse, change one item, walk back into the same room, save and reopen, then verify the item and clue state did not duplicate or disappear. Treat this as a future game test, not a feature in v0.17. See the [research-to-practice guide](RESEARCH_TO_PRACTICE.md).

## Next engine/editor handoff

Use the shared **BakedSkyLayerV1** scene fields rather than creating duplicate UI-specific shader parameters. First expose enabled, atlas, yaw, wind, contrast and shape motion with validation; then verify edits survive save/reopen and both verified host modes preserve their prior configuration when a value fails validation. Keep presets optional and never tie them to game rules or the physics tick.

See [platform build](PLATFORM_BUILD.md), [known failures](KNOWN_FAILURES.md), and [current status](CURRENT_STATUS.md) for limits and acceptance.
