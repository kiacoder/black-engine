# Frame graph evidence: resource lifetimes and cache identity

**External comparison:** the [Unreal 5.9 playbook](Unreal-59-Research-Playbook.md) proposes no-alias capture comparisons and resource-lifetime diagnostics. This is separate from Black Engine's existing measured evidence.


[Compiler](../engine/frame_graph.cpp) · [CPU tests](../tests/frame_graph_tests.cpp) · [Frame-graph contract](../docs/FRAME_GRAPH_CONTRACT.md).

## Follow one resource through a frame

A transient scene-color image is first written by an offscreen pass, then sampled by a composite. Its resource lifetime spans the first writer through the last reader. A second transient can share its physical allocation only after that end, if the allocation requirements are compatible and synchronization establishes the ordering. An imported swapchain image is not the graph’s transient allocation: it enters with an external state and lifetime contract.

The checked-in tests distinguish **first use**, **state transition** and **alias event**. The aliasing test checks not just that one planned slot is reused, but that the alias event precedes the second resource's transition. A same-state repeated write can still require an ordering dependency; equality of state enums does not imply a lack of hazard.

## Compile cache: same plan, not same contents

The BEP-002 fixtures distinguish a repeated structural graph from a resized graph or a changed imported initial state. They also check that rejecting an invalid graph does not erase the old valid cached result. A cache miss after resize is valuable: texture extent changes can invalidate compatibility and resource binding assumptions. A hit does not guarantee texture memory is retained across frames, or that work on a different queue already finished.

| Negative test | What failure would imply |
|---|---|
| Read a transient before anyone produces it | Consumers can observe uninitialized state. |
| Import with a missing or invalid state | Backend barriers start from unknown assumptions. |
| Overlap two compatible lifetimes | A slot must not be assigned to both simultaneously. |
| Switch compatible dimensions to a cube shape | A texture kind cannot safely reuse a slot solely because width and height match. |
| Fail a compile after a valid cache insertion | An invalid graph must not be returned or evict the last valid equivalent fixture. |

**Next native proof:** Check resources and barriers through an API capture, resize while old frames are in flight, then compare output with aliasing disabled. In Vulkan, stage/access scopes and queue ownership are separate from logical graph topology. [Khronos synchronization examples](https://docs.vulkan.org/guide/latest/synchronization_examples.html) · [General frame graph guide](GPU-Synchronization-and-Frame-Graphs.md).
