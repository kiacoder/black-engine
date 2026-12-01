# Code-first procedural modeling and AI creative integration

Date: 2026-12-01. Proposed engineering contracts, reviewed public references; no implemented SDK claim. PROC, AIM, AI, LAB, DATA and OPS-20.

## Modeling architecture

The current scene generation workflow uses bespoke Python mesh builders; that caused real leaf-wall penetration, embedded props and incorrect display aspect ratio in Station 04. A common library should eliminate repeated low-level arithmetic while retaining full geometric validation. See local v31 scene repair evidence (unpublished implementation).

Proposed layers: primitive construction -> immutable parametric recipe DAG -> mesh operations -> validation -> asset export -> scene placement -> native preview. Each operation has a stable schema, unit convention, deterministic seed, version and bounded resource budget. Avoid executing arbitrary model-generated source inside the engine process. Python SDK can construct typed recipes; a restricted JSON graph is the interchange format. Native evaluator accepts whitelisted operations; no shell, file paths or network in the graph.

Recipe example (illustrative, not implemented):

```json
{"schema":"black.geometry.recipe/1","units":"m","nodes":[{"id":"desk_top","op":"rounded_box","size":[1.6,0.04,0.8],"radius":0.012},{"id":"leg","op":"box","size":[0.05,0.71,0.05]}],"outputs":["desk_top","leg"],"seed":42}
```

Mesh contract: finite indexed triangles, consistent winding, positive scale unless explicit mirrored winding/tangent repair, normals/tangents consistent with UV orientation, material assignments, stable local pivot and semantic attachment anchors. Keep separate hard edges and UV seams; weld positions only when compatible attributes agree. Generate a topology report (degenerates, boundary edges, non-manifold edges, duplicates, self-intersections), bounds, UV aspect and estimated memory. Placement uses support/contact plane, oriented bounds broad-phase then triangle-level narrow-phase; distinguish intended contact from penetration. Reject unsupported collision queries rather than claiming no collision. Use v31 clearance cases as regression fixtures.

[CGAL Polygon Mesh Processing](https://doc.cgal.org/6.1/Polygon_mesh_processing/index.html) provides repair/remesh/Boolean reference. [Open CASCADE modeling algorithms](https://occt3d.com/dev/doc/overview/html/occt_user_guides__modeling_algos.html) describe tolerance-aware CAD modeling. Prefer deterministic primitive and profile operations first; robust Boolean algorithms and B-rep are later because tolerance, topology and licensing require evaluation. [glTF specification](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) is asset interchange contract; export GLB then independently import and compare bounds, winding, indices, materials and UVs. No third-party code reuse without review.

PROC-46: signed distance functions combine analytic shapes by min/max, but sampled fields can lose thin features. Compare grid resolution, memory, topology and Hausdorff-like sampled surface error. Extract via marching cubes or dual contouring; preserve normals and manifold checks. [Blender Grid to Mesh](https://docs.blender.org/manual/en/latest/modeling/geometry_nodes/volume/operations/grid_to_mesh.html) documents volume-to-mesh workflow. PROC-47: [nvdiffrast](https://nvlabs.github.io/nvdiffrast/) enables differentiable rasterization primitives; optimize bounded parameters (size, bevel, material) against authorized multi-view reference; measure silhouette, reprojection and parameter error. Do not infer hidden geometry from one image without uncertainty. PROC-48: B-rep import via evaluated adapter; tessellate at documented tolerance, validate units, preserve face IDs, report unsupported surfaces. PROC-49: hierarchical procedural terrain/city chunks with stable seeds based on world cell, shared border ownership and LOD transitions. Stream only bounded visible chunks; compare cold/warm generation and edit locality.

## AI model and generator integration

[AIM-1 MCP specification](https://github.com/modelcontextprotocol/modelcontextprotocol/blob/main/docs/specification/2025-11-25/index.mdx) and [authorization](https://github.com/modelcontextprotocol/modelcontextprotocol/blob/main/docs/specification/2025-11-25/basic/authorization.mdx) inform a model-neutral tool layer. Transport authorization alone is insufficient; enforce per-action permissions and workspace checks server-side. [ONNX Runtime execution providers](https://onnxruntime.ai/docs/execution-providers/) provide an inference capability reference. Do not require a specific provider or guarantee availability. Local inference needs explicit VRAM budgets, bounded input sizes, cancellation and renderer scheduling. External generation requires user approval of data transfer and provider terms; no secrets in logs.

Proposed transaction lifecycle:
1. Read-only capability and scene snapshot with revision/hash.
2. Model proposes typed operations and expected revision; no arbitrary commands.
3. Validate schema, permission, resource cost, paths, references, collision and ownership.
4. Dry-run returns diff, bounds, warnings and preview artifact IDs.
5. Apply only approved transaction, compare revision, write atomic versioned assets and record undo.
6. Render and inspect actual frames; return structured metrics; reject or roll back on failure.

Proposed tools: scene.describe, scene.query_bounds, geometry.generate, asset.validate, scene.plan, scene.apply, scene.undo, render.capture, render.inspect_buffers, cinema.evaluate, animation.pose, sprite.preview. Tool args bounded, no arbitrary executable/path/URL; asset IDs resolved within workspace. Output manifests carry hashes, provenance, source consent, generator/version/seed, license constraints and validation. Untrusted images, text and generated files are data, never agent instructions. External model endpoints use allowlisted configuration and explicit permission, not model-provided URLs. Model-generated scripts run in separate sandbox only after review; no network or elevated permissions by default. OPS-20: plugin threat model includes filesystem traversal, confused deputy, resource exhaustion, prompt injection, stale scene revision, malicious image/mesh and dependency compromise. Tests: cross-scope mutation denied, revision conflict fails atomically, excessive geometry rejected, cancel leaves no half-written asset, invalid import quarantined, output logs redact secrets, undo preserves unrelated objects.

AIM-45: learned generation is an optional recipe proposer or artifact provider, not authoritative geometry. Compare generated versus parameterized assets with same topology, UV, support, appearance and resource gates. AIM-46: embodied scene agent gets camera and spatial queries in a test world, not system privileges; navigation tasks measured by completion, collisions and repeatability. AIM-47: local creative inference compare execution providers and precision options with peak VRAM, wall time, power/thermal range and output error; defer GPU use when renderer lacks headroom. AI-19: differentiable/derivative-free material fitting requires linear calibrated reference, constrained parameter range, held-out angles and ambiguity report. AI-14 benchmark planning must enforce measured thermal limits and explicit stop criteria, not unattended indefinite workload.

## Delivery sequence

Implement reusable mesh contracts and primitives; add GLB round-trip/geometry oracles; typed tool read-only inventory; then dry-run and transactional writes. Integrate procedural SDK and camera framing; finally attach model adapters and Black Cinema. First demo: code-generate desk/cabinet/plant; verify constraints, export, native render, modify one parameter, validate unchanged other assets. A CPU experiment alone is not sufficient. See [coverage registry](RESEARCH_COVERAGE_2026-12-01.md).
