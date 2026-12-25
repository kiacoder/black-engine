# Black Engine — next engineering checkpoint

Current verified source: [main e1d3afd](https://github.com/kiacoder/black-engine/commit/e1d3afdffc1025fbf0e6158078aacc08f8670aaa), 25 December 2026. Project version **0.1.0** (development preview). See [current implementation status](CURRENT_STATUS.md) for verified scope and [active prioritized backlog](BACKEND_OPEN_TASKS.md) for detailed subsystem tasks. [Complete prior working document (immutable e1d3afd snapshot)](https://github.com/kiacoder/black-engine/blob/e1d3afdffc1025fbf0e6158078aacc08f8670aaa/docs/NEXT.md) preserves all prior dated plans and their measurements.

## Continue from actual source and evidence

1. Reconcile remaining audit findings against main and current tests, not stale report counts. The owner's local dashboard is the per-finding repair register; only close a reported scope on actual evidence.
2. Keep the historical D3D12 intermittent crash (BE-001) open until its cause can be attributed. Preserve symbols, debug/DRED evidence and actual device teardown results. Do not induce physical device loss or claim arbitrary driver-hang recovery.
3. Prioritize remaining confirmed GPU/renderer and core correctness findings. Preserve existing CPU and GPU paths and use focused native regressions before full test runs. No new feature claim from a passing compile.
4. Keep experimental browser scope explicit. Both SDKs 4.0.9 and 7.0.0 have actual local WebGPU runtime proof on exact CI artifacts; hosted runners lacking a GPU adapter record NOT RUN. Use [the repeatable artifact replay procedure](PLATFORM_BUILD.md#experimental-browser-preview) and do not claim native production scene parity.
5. For scene/interchange work use the [essential format milestone](BLACK_ASSET_PIPELINE_ROADMAP.md), [qualification playbook](BLACK_ASSET_IMPORTER_QUALIFICATION_PLAYBOOK.md) and [scene interchange production gates](BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md). Distinguish supported profiles from full conformance.
6. Revisit BVG V58 residual masks and p99 using the existing evidence and fixed gates. [BVG current evidence](BVG_CURRENT_EVIDENCE.md). No threshold relaxation or arbitrary baseline promotion.
7. Monitor the Pillow advisory for an official patched release; do not silence the remaining Dependabot alert or remove features to fake a clean report.
8. Keep CMake product version, preview tags, scene/demo versions and subsystem checkpoint counters distinct; no version bump merely to close a documentation issue. [Version identity](VERSION_POLICY.md).

## Verification workflow

Use [platform build instructions](PLATFORM_BUILD.md). Record the actual source revision, target adapter/SDK, test command, explicit test result and any skips. A dated local experiment does not establish hosted or cross-platform equivalence. If a hardware prerequisite is unavailable, state the gap rather than lowering the gate or substituting a different backend.

The [v1 acceptance gates](BLACK_ENGINE_V1_RELEASE_GATES.md) remain the route to a production claim. [Repository research](../research/README.md) is evidence and proposed design, not an automatic feature backlog. Leave original experiments and historical reports intact; replace this concise checkpoint as work advances.
