# Tutorial: Follow a draw through a GPU frame capture

**Goal:** Observe where a pixel came from. **Prerequisite:** access to a GPU debugging tool compatible with the sample app and backend. This is a workflow exercise, not a claim that every tool/version supports every backend. Use an app you own or a small public graphics sample with no private scene assets.

## Steps

1. Run a tiny test scene with a flat-color triangle or cube. Freeze the camera if possible and record your app's build, backend, and resolution. Turn off overlays that are unrelated to the test.
2. Use your graphics debugger to capture one ordinary frame. Find the render target that is ultimately displayed. Work backwards to the pass that wrote the scene color, before UI and tone mapping.
3. Select the draw for the triangle or cube. Inspect its vertex/index inputs, raster and depth settings, and output attachment. Confirm your hypothesis: did it write the color directly, or produce G-buffer values used later?
4. Change only the object color or clear color and capture again. Keep the two captures separate. Explain why a geometry pass and a composition pass may both write images without representing the same data.
5. Intentionally point the camera away and locate the first stage where the object disappears. Compare this with editing only the app's display transform.

**Expected outcome:** You can identify a draw or dispatch, name the resource it wrote, and trace the next reader. If events cannot be attributed reliably, use a simpler scene rather than guessing.

**Try it:** Render two cubes that overlap. Explain which one's depth wins and which data you would inspect if the far cube suddenly bleeds through.

**Tools and sources:** [Nsight Graphics capture guide](https://docs.nvidia.com/nsight-graphics/UserGuide/graphics-capture-overview.html), [RenderDoc project and documentation](https://renderdoc.org/). See [GPU architecture](GPU-Architecture.md) and [image formation](Image-Formation.md) for concepts.

## Record the observation

Save the backend, build revision, camera, frame index, event number, attachment and pixel coordinate. Check the same coordinate before and after the event. If capture changes scheduling, use a separate uninstrumented run for timing and retain both configurations.
