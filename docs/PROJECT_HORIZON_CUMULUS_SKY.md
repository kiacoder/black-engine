# Project Horizon: Stayborough cumulus preset

The playable Project Horizon mountain-base demo uses the approved Stayborough v0.17 atlas, including its large sun and six varied cumulus forms. The PNG decodes to the original RGBA bytes. No wisps/second cloud type. It keeps existing mountain, building, scene light and shadow settings; the visible backdrop is a bake, not new sun lighting, simulated weather or projected cloud shadows. The native HDR path reverses the standard Reinhard curve before presentation to avoid tone-mapping the baked sky twice.

## Tune before or after an editor exists

Edit assets/horizon/project-horizon-cumulus.sky and restart. The versioned profile selects an atlas and enables the pass; it exposes cloud yaw (degrees), wind speed (radians/sec; negative reverses it), cloud contrast and shape motion strength. Zero wind stops movement; zero shape strength preserves rigid drift. Set enabled to 0 for the original native atmosphere. Missing or invalid profiles log a warning and use the clear atmosphere rather than blocking startup. The PNG format is two stacked RGB 3×2 directional atlases, and the renderer expects 3072×4096. Use the existing compiler recipe in tools/horizon/compile_baked_sky.py when editing a shader.

Future editors can read Scene::BakedSkyLayerV1, change a field and apply Scene::SetBakedSkyLayerV1. Invalid inputs preserve the existing scene. Reuse an immutable atlas handle for sliders; the renderer only uploads when its asset handle changes. Atlas swaps wait for prior use and property changes reuse its frame-safe uniform ring. No editor UI or on-the-fly volumetric bake exists yet. The source baker at tools/horizon/bake_unified_cumulus.py requires Python, NumPy, SciPy and Pillow only for offline asset generation. Use --output with a new filename; the shipped PNG is preserved by default.

## Verify the playable demo

Build black_engine, then run run-project-horizon-cumulus.cmd. Use BLACK_HORIZON_CLOUDS_OFF=1 with the normal launcher for the original atmosphere. For repeatable captures launch black_engine.exe with BLACK_ENGINE_DEMO=project_horizon and BLACK_HORIZON_CLOUDS_CAPTURE set to an output PPM; BLACK_HORIZON_CAPTURE_SECONDS chooses the wind time. Default window-sized captures are 1280×720. The validation run used the actual v63 mountain base on NVIDIA Vulkan, the same exterior camera at clear / cumulus 0 s / cumulus 60 s, and passed the CPU setting contract. This is not a live FPS benchmark.
