# Shadow maps, clipmaps and contact shadows

**Reference article.** A shadow map is sampled visibility from a light. Compare the receiver against depth stored from the light's view. Depth precision, sample positions, projection, receiver slope, and the world-space filtering footprint all affect the result.

## Diagnosing the four common failures

| Appearance | Likely family | How to tell |
|---|---|---|
| Speckling on a lit surface | Self-shadowing / insufficient bias | Move the light or rotate the receiver at constant depth |
| Shadow detached from the caster | Excessive bias, coarse projection, or missing contact coverage | Use a known tangent caster/receiver and inspect unfiltered depth |
| Stair steps or flickering during a pan | Texel-to-pixel mismatch or unstable placement | Sweep at sub-texel and page-crossing increments |
| A line between cascades or pages | Wrong page ownership, blend, cache revision or inconsistent projections | Log coverage and depth in both regions before the blend |

Percentage-closer filtering filters the results of several depth comparisons; blurring stored depth before a single comparison is not equivalent. For a finite area emitter, a wider kernel is not generally a physically correct penumbra; light extent, blocker arrangement and receiver distance all matter. Separate hard sun, point, and area-light controls when debugging.

Cascades divide view depth into ranges, while directional clipmaps retain multiple spatial scales around an area of interest. Snap compatible projections when advantageous to reduce shimmer. Cache keys must reflect relevant light trajectories, casters, clip levels, page layout and projection. Track newly demanded, resident, reused and invalidated pages and the transient memory used during turnover.

**Fixture:** plane, vertical and sloped casters, thin edges and a moving object crossing a clip boundary. Capture the light-space map, receiver coordinates, per-tap comparison, direct-only image, and camera sequence. Validate on a second view before treating a local mask as solved.

**Sources:** [Reeves et al., Rendering Antialiased Shadows with Depth Maps](https://doi.org/10.1145/37402.37435), [Microsoft cascaded shadow mapping](https://learn.microsoft.com/en-us/windows/win32/dxtecharts/cascaded-shadow-maps), [Project Horizon research](../research/22-project-horizon-empirical-findings.md).

## A point-shadow check

The [receiver table](../engine/black_horizon_local_shadow.h) occupies 80 bytes with 16-byte alignment. Test a valid face, an absent face and an out-of-range receiver separately. Unshadowed visibility does not grant a light unlimited range. See the [receiver fixture](../tests/black_horizon_point_shadow_receiver_gpu_test.h).
