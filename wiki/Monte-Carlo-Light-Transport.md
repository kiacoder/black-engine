# Monte Carlo light transport

A pixel estimates incoming light integrated over directions, surfaces, and paths. A practical path tracer samples a tiny subset of those possibilities. Sample count, variance, and bias are three different reasons an image can look wrong.

## From integral to estimator

If X is drawn with probability density p(x), the contribution f(X)/p(X) has expectation ∫ f(x) dx when p is nonzero wherever f contributes and the integral exists. Average N independent contributions; when variance is finite, standard error scales as 1/√N. Four times the paths generally halves the standard error in that setting. For a direction sample, use the correct measure; a density per square meter cannot be compared directly to a density per steradian. For a visible emitter point at distance r and light-normal angle θ, pω = pA r² / |cos θ|, away from degenerate cases.

## Pick techniques for the problem

- **Cosine-weighted hemisphere:** For Lambertian reflection, pω = cos θ/π. Useful when exploring diffuse incoming directions; it does not ensure hitting a tiny emitter.
- **Next-event estimation:** Sample a light and test visibility. Helps when important light directions cover a small solid angle.
- **Multiple importance sampling:** Combine available sampling strategies using their comparable densities. With one sample per strategy, balance weights use pᵢ/Σpⱼ. Specular delta events require special handling; they are not ordinary finite directional densities.
- **Russian roulette:** At a continuation probability q, divide surviving throughput by q. Simply dropping paths without compensation changes the estimator. A fixed depth limit can omit real transport.

## What to measure

Use a tiny emitter above a diffuse surface, then introduce a glossy material. Compare equal ray budgets and wall-clock costs. Save linear HDR outputs, use multiple seeds, and report both error and visible artifacts. Outlier clamping can reduce fireflies but may remove legitimate energy. A denoiser's result is a separate comparison, not direct evidence of estimator correctness.

Start with [the integral lab](Lab-Importance-Sampling.md). Primary implementation reference: [pbrt fourth edition: Improving Efficiency](https://pbr-book.org/4ed/Monte_Carlo_Integration/Improving_Efficiency). Related: [Global illumination](Global-Illumination.md).

## A variance sanity check

The [importance-sampling lab](Lab-Importance-Sampling.md) has a known answer and two analytic variances. It tests weighting independently of scene visibility. In a renderer, also check whether multiple sampled points can map to one direction. For a many-to-one mapping the directional density must account for every relevant preimage.
