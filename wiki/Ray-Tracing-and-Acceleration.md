# Ray tracing, acceleration structures and hybrid rendering

**Reference article.** A ray is expressed as o + t*d within an interval. An intersection query returns a hit, not a fully shaded pixel. Closest-hit, any-hit and occlusion queries have different costs and failure conditions. Path tracing is an estimator that builds paths and weights contributions from multiple events; using hardware ray queries does not imply the renderer is path traced.

## Structure and traversal
A bounding volume hierarchy stores conservative bounds over primitives and traverses much smaller regions before exact tests. A common split strategy uses the surface-area heuristic as a proxy for expected traversal work. Static meshes can often amortize a better build. For moving objects, refit is cheaper but may degrade tree quality when geometry moves far; rebuild and compare traversal counters under matched rays.

In a two-level hardware setup, bottom-level structures represent geometry and top-level structures represent instances. Instance transforms, visibility masks and opacity rules matter for ray correctness. Alpha-tested materials can force additional shader or intersection work. Mirrored transforms, self-hit epsilon and underflow at grazing angles need explicit fixtures. A ray-origin offset changes what can be seen; measure lost contact as well as acne.

## Hybrid choices
Use rasterization for first visibility if it suits the scene, then query rays for selected shadows, reflections or GI samples. Decide which rays get a fallback and whether the fallback is physically or only visually similar. Group results by origin/direction when it improves locality without breaking determinism or sampling weights. Compare rays per pixel, traversal work, build/update time, scratch memory, and denoiser cost separately.

**Fixture:** analytic triangles/boxes, a transparent and an opaque surface, animated instances, off-screen reflectors and thin geometry. Compare native ray hits with an independent CPU oracle and report disagreements near shared edges before claiming robust ray support.

**Sources:** [PBRT 4e acceleration and transport chapters](https://pbr-book.org/4ed/contents), [Khronos ray-tracing guide](https://docs.vulkan.org/guide/latest/extensions/ray_tracing.html), [Bitterli et al., ReSTIR DI](https://doi.org/10.1145/3386569.3392481).
