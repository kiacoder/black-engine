# Black Engine / Black-Mesh — publishing checklist

## 25 December release and source identity

Project Horizon replaced the Alpine downloadable releases after owner-approved redistribution and exact package/engine provenance checks. Keep release tag, exact build SHA, executable attestation, ZIP checksum, asset preflight and original captured-media dates separate. The later f8fb86a source fixes do not alter the published package. [Public preview](PUBLIC_PREVIEW.md) · [retrospective](BLACK_ENGINE_AUDIT_RETROSPECTIVE_2026-12-25.md).

**2026-12-25:** The [Project Horizon mountain-base development prerelease](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225) is published; its exact package hashes, executable-only signed provenance, asset preflight and remaining hardware qualification are documented in the [public preview guide](PUBLIC_PREVIEW.md#availability-and-verification). Earlier Renderer Foundations and Alpine Pass release/tag references are historical, no longer live public downloads. GitHub Pages activation remains separate.

**2026-12-08 status:** [Black Engine](https://github.com/kiacoder/black-engine) is public as a development preview. The [public preview guide](PUBLIC_PREVIEW.md) describes the scope. Original software is now [0BSD-licensed](../LICENSE); GitHub Pages activation remains a separate decision. The November visibility instructions below are historical.

**2026-11-21 checkpoint:** This Git operation is an explicitly authorized private commit/push only; **do not change GitHub repository visibility or enable Pages**. GitHub CLI confirmed the remote repository was PRIVATE. A future public release still requires licensing, rights audit and explicit approval.

**Historical November status:** private development repository at `https://github.com/kiacoder/black-engine`. The repository is **PRIVATE** and GitHub Pages is disabled. This file prepares a future public launch; it is not authorization to change visibility or enable Pages.

## Before the next broader release

- Re-run full Debug and Release builds/tests from a clean checkout.
- Verify the exact Project Horizon candidate, including the complete required world/sky asset inventory, executable/build identity, ZIP checksum, and expected source commit; require successful signed build provenance with explicit artifact scope before publication. Review the [Project Horizon launch guide](PROJECT_HORIZON_CUMULUS_SKY.md) and [public preview](PUBLIC_PREVIEW.md). Do not advertise Windows code signing until a trusted publisher signature is present. The [historical release verification record](ALPINE_PASS.md) remains evidence for its own prior tag only.
- Include the native source inventory and third-party notices; verify license and binary dependency scope for the exact release. No automatic release publication.
- Re-run direct D3D12 and Vulkan Black-Mesh atlas acceptance tests.
- Run `git diff --check` and confirm the worktree is clean.
- Re-scan the repository for credentials, private keys, tokens, machine-only files and private datasets.
- Verify the [0BSD license](../LICENSE) and [third-party material boundaries](LICENSING.md) for the next release.
- Replace any machine-specific or internal-only documentation that should not be public.
- Verify every performance claim against raw evidence and current hardware/build provenance.
- Capture reproducible 10M+ static-mesh acceptance scenes before making scale claims.
- Perform equivalent-quality Unreal Nanite comparisons before making parity/superiority claims.
- Review screenshots, videos and third-party assets for redistribution rights.
- Decide whether research/archive material should ship publicly or remain private.

## Repository presentation

Suggested repository description:

> C++23 real-time engine and Black-Mesh GPU-driven virtualized geometry research for dense static meshes, with D3D12/Vulkan traversal, LOD, culling and indirect rendering.

Suggested GitHub topics:

`cpp23`, `game-engine`, `rendering`, `real-time-rendering`, `virtualized-geometry`, `gpu-driven`, `level-of-detail`, `mesh-simplification`, `direct3d12`, `vulkan`

Suggested public short name: **Black Engine**
Featured subsystem: **Black-Mesh**

## GitHub Pages

A Pages-ready landing page exists at [index.md](index.md). Do **not** enable GitHub Pages while the repository is intended to remain private/secret.

Before a separate Pages launch:

1. Confirm the repository visibility decision.
2. Set the final canonical project URL in `docs/_config.yml`.
3. Add final Open Graph/social preview artwork.
4. Enable Pages from the `/docs` directory only after reviewing everything under `docs/`.
5. Verify title, description, canonical URL, social preview and mobile rendering.
6. Submit the final public URL to search engines only after launch.

## SEO / discoverability principles

Use accurate technical phrases naturally: **C++23 game engine**, **virtualized geometry**, **GPU-driven rendering**, **mesh LOD**, **mesh simplification**, **D3D12**, **Vulkan**, **indirect rendering**, **real-time rendering**.

Do not SEO-spam competitor names. Use “Unreal Nanite” only for factual comparison context and only when equivalent-workload evidence exists.

## Deferred scope

Black-Mesh 1.0 is static-mesh focused. Foliage/trees, alpha-tested thin geometry, wind/deformation and vegetation-specific LOD/visibility policies are explicitly deferred to a later phase.
