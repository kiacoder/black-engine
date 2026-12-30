# Scoped CORE repairs: OBJ face attributes and page demand
Snapshot: 30 December 2026. Starting source: e5f117412d4f18cfce1a7fa5f9a3f2df0ffb4e50.

## A5-F-29 — OBJ mixed face attribute presence
The old global consistency check rejected valid separate polygons when one supplied normals or UVs and another omitted them. The importer now validates consistent reference syntax per polygon, retains authored normal values, and generates missing normals using the existing hard-edge and smoothing-group rules. Generated contributions come only from faces lacking authored normals. If any face has UVs, the complete mesh sidecar includes deterministic placeholders for unmapped faces with missing UVs. Mapped materials still require complete UVs on every face using that material; invalid input leaves the caller's mesh unchanged. Mixed reference syntax within one polygon remains unsupported.

[Importer](../engine/mesh_obj_import.cpp) · [Contract](../engine/mesh_obj_import.h) · [Regression tests](../tests/obj_mtl_import_tests.cpp).

Windows Release: OBJ/MTL importer, mesh OBJ importer and parser-negative tests passed (3/3). Clean Ubuntu WSL GCC 15.2 Release: OBJ/MTL and parser-negative executables passed, including 11 negative-format rejection and preservation checks. The initial WSL wrapper failed before compilation because of shell quoting/default-distribution tooling; the explicit Ubuntu retry built and passed.

## A9-DEEP-010 — virtual geometry page priority
Neighbor speculation previously overwrote newer direct page demand and could overflow its uint32 radius bound. Direct observations, both speculative request paths, and CPU retries now preserve the maximum recorded priority; neighbor ranges are clamped without wrapping and speculative neighbors skip active, pinned and GPU-resident pages. CPU/GPU touch serials are not rewound by older requests. The diagnostic is read-only and refuses invalid or stopped pages.

[Virtual geometry runtime](../engine/black_mesh_virtual_geometry_runtime.cpp) · [Asset tests](../tests/black_mesh_asset_tests.cpp) · [Software graphics gate](../.github/workflows/software-graphics.yml).

Native Windows Release: explicit verified CPU Direct3D 12 WARP adapter, full Black-Mesh asset suite and page residency CTest passed. Tests assert priority preservation for newer direct demand, older direct and speculative requests, maximum radius without wrap, active demand, invalid batch preflight and stopped diagnostics. A dedicated WARP CTest now runs in the software graphics workflow. This is software-adapter correctness, not physical-GPU qualification or an FPS claim. An initial command lacked CMake on PATH and ran a stale executable; that result is excluded. The corrected absolute CMake build ran the newly compiled tests.

The strict Windows named-test receipt confirmed all 5/5 required tests, with no skips or omissions, after fixing a local CTest PATH error. Documentation: 711 Markdown files, 3,825 local references and four checker tests passed; canonical text, storage and public showcase checks passed. Both repairs are locally verified pending the exact hosted gates. A9-DEEP-009 (failure handling across a partially admitted batch) is separate and remains open.

## Hosted qualification

All eleven push workflows passed on exact 810296c445f244a5f1da1904c70c69676a978cfa: Windows, Linux, scene interchange, repository integrity, CPU parser sanitizers, WASM, standalone physics, dependency review, Pages, BVG CPU, and software graphics. Software graphics run 52805172387 included black_mesh_asset_warp (passed in 1.27 seconds); all six named WARP tests passed with no skips or omissions. This is software-adapter evidence only. Both scoped records are now published verified.
