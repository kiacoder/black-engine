# Black Engine 2D reference integration

B-019 through B-024 join the runtime and CPU sprite pipeline.

SceneSprites2D binds one scene (which must outlive the store), stores one sprite per entity, retains insertion order when replacing a component, skips stale/disabled entities, and reports visible/culled counts. Stale entries can be pruned. Entity world transform composes with sprite-local transform; the camera projects the result into pixel space. Conservative visibility and optional screen clipping are applied before queue submission, retaining stable layer/order painter semantics.

ReferenceImage2D and render_reference_2d provide a small CPU oracle for untextured, flat-color quads: pixel-center sampling, top-left shared-edge fill convention, mirrored winding, integer RGBA8 source-over/opaque/additive blending and framebuffer/scissor bounds. Additive mode saturates destination RGB plus source RGB weighted by source alpha; alpha uses source-over. All commands are validated before rasterization. Texture sampling, gradient interpolation, antialiasing, sRGB conversion, GPU parity and performance are not implemented. This is a bounded reference image (maximum 4096 pixels per dimension), not the production backend.

The integration suite validates scene hierarchy, stale entities, projection, painter order, clipping, transparent shared edges, winding and unsupported-command rejection. Run the existing standalone CMake tests. No root build or RHI integration is required.

## 2D physics follow-up (2026-12-17)

A separate [rotating rectangle solver and Workbench](rigid_contacts2d.md) are available for opt-in experiments. The chapter above and the existing replay integration are not migrated to this backend.
