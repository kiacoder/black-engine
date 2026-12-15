# GPU synchronization and frame graphs

A frame graph describes passes and the resources they read or write. The graph provides enough information to determine ordering, lifetimes, and candidate barriers. It is an engine design pattern, not a graphics API or a guarantee of higher frame rate.

| Pass | Reads | Writes |
|---|---|---|
| Depth | Mesh buffers | Scene depth |
| Clustering | Scene depth | Light lists |
| Opaque | Scene depth, light lists, textures | HDR color |
| Present preparation | HDR color | Output image |

## Three hazards to reason about

**Read after write:** Clustering produces lists before the opaque shading stage reads them. The producer's writes must be made available and visible to the consumer. **Write after read:** A later pass must not overwrite data before readers finish. **Write after write:** Incompatible writes need ordered execution; do not assume submission alone supplies every required guarantee. Declare the actual ranges or subresources when supported and include external uses, such as upload and presentation, at graph boundaries.

On Vulkan, precise synchronization describes stages and accesses; images may need layout transitions, and work across queues can require semaphore synchronization and ownership transfers for exclusive resources. Direct3D 12 uses its own barriers and state model. A fence used to avoid reusing CPU-managed frame memory is not a universal substitute for GPU resource transitions.

## Lifetimes and aliasing

A transient resource can reuse memory once all real consumers have finished. Graph order on paper is not enough if two queues can overlap. Keep temporal history, cross-frame readbacks, and externally held resources outside naive same-frame reuse. Compare an aliasing-off capture against an aliasing-on capture, and measure savings with residency and bandwidth in mind.

**Qualification:** Dump the sorted passes and declared accesses. Enable API validation. Stress resize, frames in flight, async processing, and optional passes; compare output to a conservative reference. Validation is necessary but does not prove a graph is complete or that a barrier is inexpensive.

Primary sources: [Khronos Vulkan synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html) and [Direct3D 12 engineering specifications](https://microsoft.github.io/DirectX-Specs/). Related: [GPU architecture](GPU-Architecture.md).

See [Black Engine frame graph evidence](Frame-Graph-Evidence.md) for tests of slot reuse, cache identity, and invalid graphs.

Practice the scheduling step with the [pass dependency lab](Lab-Pass-Dependency-Graph.md).
