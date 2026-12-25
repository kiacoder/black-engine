# Project Horizon sky: tunable cumulus

**Current source UI (2026-12-25):** the native F2 Scene Editor now exposes validated atmosphere and baked-sky controls plus undo/redo; enabling the baked layer requires its atlas. It is an in-memory editor, not full persistent sky-profile authoring. The authored sky remains unchanged. The public d234696 Horizon package predates the editor; [retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).


The playable Project Horizon mountain-base demo uses one cumulus family with wide banks, tall billows and detached puffs. The 3,072 × 4,096 RGBA atlas retains the deliberately enlarged visible sun. The mountain, buildings, scene sun, indoor lighting and terrain shadows are unchanged.

For common tuning choices and a fixed-camera A/B checklist, see the [shared sky playbook](../wiki/Shared-Sky-Playbook.md).

[View the 1080p Project Horizon gallery](PROJECT_HORIZON_GALLERY.md).

## Run the preview

**[Download Project Horizon for Windows x64](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip)** · [SHA-256 checksums](https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/SHA256SUMS-Project-Horizon-20261225.txt) · [Release notes](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225)

Verify the ZIP checksum, extract the entire folder, then double-click Black-Engine-Project-Horizon.exe or Play Project Horizon.cmd. The package contains the complete world and sky; no separately downloaded scene assets are needed. Vulkan is the default renderer; launch Play Project Horizon.cmd with d3d12 for the alternative backend. The exact December 25 package passed CPU-only asset validation; no fresh packaged GPU run was performed. [Full verification scope](PUBLIC_PREVIEW.md#availability-and-verification).

For local source builds:

- For the local scene, use the Windows source launcher with Vulkan (default). The source launcher also accepts `run-project-horizon-cumulus.cmd d3d12` to opt into the corrected Direct3D 12 path.
- In the engine checkout, build the Release **black_engine** target, then run [run-project-horizon-cumulus.cmd](../run-project-horizon-cumulus.cmd). See [platform build](PLATFORM_BUILD.md) for SDK requirements.
- The scene geometry uses the complete Project Horizon artifact bundle at artifacts/project-horizon, including scenes/v63_operations_repaired/scene.txt and the scene GLBs in their original relative layout. A source-only checkout has the sky preset and shader but cannot launch the complete demo without those mountain-base assets. The separately published December 25 package includes the authorized exact world asset inventory; a source-only checkout still needs the required world files.
- The scene defaults to this preset. Set **enabled** to 0 in the profile, or set the **BLACK_HORIZON_CLOUDS_OFF** environment variable to 1 with the normal launcher, to compare the original physical atmosphere. The dedicated cumulus launcher clears that override by design.
- Controls shown by the Project Horizon window: WASD move, Shift sprint, Space jump, hold the right mouse button to look, and R reset. Close the window to exit.

## Scene settings and future editor

Edit [project-horizon-cumulus.sky](../assets/horizon/project-horizon-cumulus.sky) and restart. Version 1 accepts the six fields below in their shown order. Invalid or missing settings log the reason and start with clear atmosphere instead.

| Field | Default | Accepted values and effect |
| --- | --- | --- |
| enabled | 1 | 0 = original sky; 1 = baked backdrop. |
| atlas | project-horizon-cumulus.png | A PNG filename in the profile's directory, no path or spaces. Exact 3,072 × 4,096 RGBA8 layout. |
| cloud_yaw_degrees | 0 | -360 to 360. Rotates the clouds without moving the sun. |
| wind_radians_per_second | 0.0016 | -0.05 to 0.05. Negative reverses the drift; zero freezes drift and shape animation. |
| cloud_contrast | 1 | 0 to 2. Scales the cloud contribution; zero leaves the baked clear sky. |
| shape_strength | 1 | 0 to 2. Zero keeps rigid drift without silhouette changes. |

There is no editor UI yet. The [headless inspector core](../engine/baked_sky_editor.h) reads the current scene and commits numeric edits through **Scene::SetBakedSkyLayerV1()**. Call **Apply** once per confirmed edit; the core supports up to 16 undo/redo steps. Invalid and unchanged edits do not change the scene revision or consume history. If the scene's sky values or atlas are changed outside the inspector, the next operation returns **external_change** and drops stale history; refresh the displayed values before submitting another edit. Numeric edits reuse the existing immutable atlas. This is an in-memory, single editing-thread contract, not a save/load workflow. The editor should expose degrees for the yaw field while passing radians to the core, use the existing weather clock, and distinguish **Original sky** from **Baked clear sky, no clouds**.

## What the engine actually renders

Two stacked 3 × 2 directional atlases hold clear display RGB and signed, 128-biased cloud RGB. Direction is sampled continuously across the cube faces. The cloud lookup applies authored azimuth, wind time and a bounded shape warp; the clear lookup remains fixed. The native HDR renderer inverts the standard Reinhard mapping before the existing composite so the display-referred bake is not tone-mapped twice. The original lighting and LUT paths still feed geometry. This is a background, not a fog or cloud-density provider, reflection probe, cloud shadow map, live volumetric simulation, or editor feature. Native HDR with the standard composite is the verified configuration; alternate composites have not been qualified.

The texture is retained by asset identity. A replacement waits for the last GPU use; validated numeric edits only update the frame-safe buffer ring. The Vulkan shader is deterministically generated; the D3D12 shader now passes the native startup/capture and cloud-off smoke on the tested RTX 4060 Laptop GPU. Offline and online D3D12 output is byte-identical. Cross-API image parity remains a separate qualification. See [RHI](RHI_CONTRACT.md) and [FrameGraph](FRAME_GRAPH_CONTRACT.md).

### Rebuild the bake and shaders

- [Offline cumulus baker](../tools/horizon/bake_unified_cumulus.py): Python with NumPy, SciPy and Pillow. Use --output with a new PNG filename; --base defaults to the shipped PNG and reads its clear half. Six authored forms use the same density, erosion and directional extinction model. The game and demo do not require Python.
- [Shader builder](../tools/horizon/compile_baked_sky.py): pass the SDK glslc path; add --check to detect stale generated output. HLSL and GLSL sources are in engine/shaders.
- To author a genuinely different cloud shape or density profile, change the lobe data and rebake. The scene controls do not regenerate cloud volumes.

## Verification and release status

| Check | Result |
| --- | --- |
| CPU settings contract | CTest horizon_baked_sky_contract passed. Covers bounds, atlas shape and time packing. |
| Native Vulkan | Actual v63 scene on RTX 4060 Laptop GPU: 1,280 × 720 clear/cumulus matched-camera captures; another capture at 60 seconds verified animation. |
| Native Direct3D 12 | Original 55 s timeout corrected with built-in offline DXBC default. Integrated default cumulus 39.375 s and clear control 10.531 s; exact cumulus image parity with explicit online reference (117.266 s). [BE-002 proof](BLACK_ENGINE_BE002_STARTUP_QUALIFICATION.md). |
| Other renderers | Not qualified by this task. |

For a repeatable PPM, launch black_engine.exe with BLACK_ENGINE_DEMO=project_horizon and BLACK_HORIZON_CLOUDS_CAPTURE set to an output file. BLACK_HORIZON_CAPTURE_SECONDS chooses the wind time. Capture mode is for verification and is not a frame-time benchmark. Native evidence, clear baseline and actual asset scope are in [findings](PROJECT_HORIZON_FINDINGS.md). These dated captures are source-integration evidence, not fresh packaged executable qualification. The December 25 binary prerelease is documented above.
