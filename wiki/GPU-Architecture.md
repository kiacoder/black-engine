# GPU architecture, RHI and frame graphs

**Reference article.** An RHI describes GPU resources and commands across backends. A frame graph describes what passes read and write, in what order evidence requires, and when resources can be reused. A frame graph is not a driver, and the same feature name does not guarantee equivalent limits across devices.

## One pass chain, three distinct obligations
A depth pass writes depth. A compute pass reads depth to build light lists. A shading pass reads those lists:

- **Execution order:** the consumer cannot execute the dependency before the producer.
- **Memory availability and visibility:** producer writes must be made visible to the consumer's access. Vulkan scopes stage and access masks separately.
- **Resource state and ownership:** match image layouts, subresources, and queue-family ownership when applicable. D3D12 resource states and barriers express related obligations, but the vocabulary and rules are not interchangeable.

A graph edge should derive from declared resource uses, not pass names. A resource must stay alive until its last GPU reader retires; the CPU recording its last command does not mean the GPU finished. Transient allocations may alias when lifetimes do not overlap *and* the backend meets the aliasing and initialization requirements. Previous-frame resources, imported back buffers and readbacks need explicit lifetime contracts.

## Queues, capabilities and cost
Graphics, compute, and copy can overlap only if dependencies, hardware resources and workload permit it. An async queue may cost more when synchronization, cache traffic or shared bandwidth dominates. Measure both per-pass intervals and the critical path. Distinguish a missing feature from a lower limit: renderer-level features may depend on several API capabilities together.

Keep a capability and fallback table. Describe the minimum limits, actual accepted backends, invalid-input behavior, and whether a fallback preserves output or simply remains valid. A reference mode is invaluable: one queue, fewer pools, no aliasing, explicit barriers. Compare complex modes against it rather than turning on every optimization at once.

## Falsification tests
Stress two in-flight frames, resize, a shader-to-copy barrier, two subresources with different lifetimes, and reuse while a deliberately delayed read still depends on the old data. Record validation output and a capture. Report correctness separately from throughput.

**Related:** [Geometry](Geometry-and-Visibility.md) · [Validation](Validation-and-Benchmarks.md)

**Sources:** [Khronos synchronization](https://docs.vulkan.org/spec/latest/chapters/synchronization.html), [D3D12 resource barriers](https://learn.microsoft.com/en-us/windows/win32/direct3d12/using-resource-barriers-to-synchronize-resource-states-in-direct3d-12), [WebGPU specification](https://www.w3.org/TR/2026/CRD-webgpu-20261116/), [Black Engine frame-graph contract](../docs/FRAME_GRAPH_CONTRACT.md).

## Next steps

Continue with [GPU synchronization and frame graphs](GPU-Synchronization-and-Frame-Graphs.md) and [Memory layout](Memory-Layout-for-Graphics.md).
