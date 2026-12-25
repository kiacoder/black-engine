# Rendering bug triage: from symptom to evidence

## December 2026 audit lesson

The December audit demonstrated why viewport-relative sampling, repeated readback, collapsed canvas and actual native teardown must be tested separately. Record the exact SDK, backend, source and observed output; a passing compile or nonreproduced intermittent crash is not a proof of the historical cause. [Retrospective](../docs/BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

A single screenshot rarely establishes a cause. First collect a small reproduction, then prove which stage first turns a good signal into a bad one. Report the first bad observable even if the implementation defect is still unknown.

## Decision tree

1. **Make it repeatable.** Lock camera, resolution, scene state, seed where available, exposure, and relevant quality settings. Save the exact commit, backend, and driver for each capture.
2. **Locate the stage.** Inspect visibility, depth, material inputs, direct light, indirect light, temporal history and final display separately where capture tools allow. A constant-color replacement can test geometry and bindings without also changing the light.
3. **Choose a comparison.** Use a trusted reference image, an analytic invariant, or a previous accepted build under the same conditions. Record whether pixels are compared in linear or display space. Use thresholds fixed before reviewing the candidate.
4. **Test a counterexample.** If the proposed fix only works at one viewpoint, test motion or another depth range before accepting it. If changing a filter trades ghosting for shimmer, save both outcomes.

| First bad signal | Repro to keep | Next check |
|---|---|---|
| Missing or extra geometry | Isolated frustum edge or near-plane crossing | Coordinate or culling convention |
| Seams in a quad | Two triangles sharing an edge | Fill rule, precision, interpolation |
| Moving dark halo | Foreground over a static wall | Velocity and disocclusion |
| Upside-down texture region | Hand-labeled corners and non-tight rows | Origin, stride, orientation |
| Random spikes with correct images | Timestamp and host trace of the same captured frame | CPU waits, residency, copies, GPU work |

**Evidence rule:** Keep visual and timing acceptance separate. Repeated, matched measurements can support a performance claim. A beautiful screenshot cannot tell you whether frame pacing improved. An empty diff in a debug buffer cannot tell you the GPU executed less work.

Example to try: [Shared-edge rasterizer](Lab-Shared-Edge-Rasterizer.md). Tools and reporting: [GPU capture tutorial](Tutorial-GPU-Frame-Capture.md), [Research record template](Research-Record-Template.md), and [Khronos's Vulkan profiling and synchronization example](https://docs.vulkan.org/samples/latest/samples/performance/pipeline_barriers/README.html).

## Native interchange lessons and reusable qualification (2026-12-22)

Batch 7 Vulkan clip-Y mismatch and Batch 10 missing Fox normals were caught by actual raster evidence, not CPU import success. Cold D3D12 shader startup timeouts were isolated from steady-state rendering. Keep matched capture and failing baseline.

[Engineering retrospective](../docs/BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md) | [Importer qualification playbook](../docs/BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) | [AI authoring transfer](../docs/research/ASSET_IMPORT_AI_AUTHORING_TRANSFER_2026-12-22.md) | [Batch 10 evidence](../docs/BLACK_ASSET_INTERCHANGE_BATCH_10.md)
