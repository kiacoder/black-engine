# Black-Mesh — private snapshot checkpoint

## Current reconciliation — 2026-11-29

This remains a historical checkpoint, not current Git state. Current HEAD d85b696 with substantial uncommitted work; [CURRENT_STATUS](CURRENT_STATUS.md) and [Project Horizon findings](PROJECT_HORIZON_FINDINGS.md) supersede the old status.

---

## Historical material (retained; not current status)

> **2026-11-23 historical snapshot reminder:** This file freezes an earlier Black-Mesh private worktree and is **not the latest Git state**. See [CURRENT_STATUS](CURRENT_STATUS.md) and [NEXT](NEXT.md) for uncommitted H3.6A.1 and modular-weather design, and [last committed checkpoint](REPOSITORY_CHECKPOINT_2026-11-23.md) for H3.4.


**2026-11-21 subsequent checkpoint:** This document describes an earlier private snapshot, not the current uncommitted work. The new accumulated Black-Mesh and Black-Horizon checkpoint is documented in [REPOSITORY_CHECKPOINT_2026-11-21.md](REPOSITORY_CHECKPOINT_2026-11-21.md). Use live `git status` and `git log` for actual committed state.

**Date:** 2026-11-17
**Repository:** `C:\Users\kiacoder\black-engine`
**Branch:** `main`

This file replaces the old live “uncommitted work” inventory. The implementation checkpoint commit `41ec3021a214deb61d02eea2856e939dd35e95f7` has been pushed to the private `kiacoder/black-engine` GitHub repository. **`git status` is the canonical source for worktree state**; do not maintain a duplicated path-by-path dirty-file ledger here.

## Snapshot scope

The private snapshot includes the accumulated Black-Mesh implementation through:

- recursive spatial LOD preprocessing optimization;
- D3D12/Vulkan GPU LOD traversal and renderer integration;
- adversarial frontier/capacity/overflow/failure-recovery hardening;
- multi-view conservative projected-error selection;
- same-mesh immutable GPU and CPU atlas sharing;
- curved/non-planar, reversed-winding, near-coincident, multi-patch and simple hole-loop seam robustness;
- connected-cluster final-tail balancing;
- normal/tangent/UV0/material-ID sidecar attribute foundation;
- QEM attribute propagation and material-boundary protection;
- attribute-aware mixed-LOD seam stitching;
- private-launch README, Pages-ready (disabled) landing content, publishing checklist and GitHub templates.

## Verification baseline

Latest accepted test topology registers **42 tests: 41 enabled + 1 disabled Intel Vulkan-iGPU test**. The enabled Debug suite passes; Release milestone verification has also passed. D3D12 and Vulkan GPU LOD atlas tests are part of milestone acceptance.

The disabled Vulkan-iGPU test is **not** a pass.

## Repository policy

The repository is intended to remain **private** until the owner explicitly approves publication. Preparing README/SEO/Pages content does not authorize public visibility or GitHub Pages deployment.

No public/open-source license has been selected. Do not describe the repository as open source until a license and publication decision are made.

## Preservation rules

Do not use destructive Git cleanup (`reset --hard`, `clean`, force operations, broad restore/checkout) without explicit user instruction. Inspect `git status` and diffs before edits. Future commit/push operations require explicit approval unless the user has clearly authorized them for the current task.

## Deferred scope

Black-Mesh 1.0 is static-mesh focused. Foliage/trees and vegetation-specific thin-geometry, alpha-test, instancing/wind/deformation policies are deferred to a later phase.
