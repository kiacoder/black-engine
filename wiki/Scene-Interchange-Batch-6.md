# Black Asset Pipeline: Scene interchange Batch 6 - worker isolation and importer hardening

2026-12-22 | Engine-only continuation of [Batch 5](../docs/BLACK_ASSET_SCENE_INTERCHANGE_BATCH_05.md). Production goal: resource-bound import, explicit trust boundaries and repeatable malformed input/refusal evidence. [Production acceptance matrix](../docs/BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md).

## 1. Dependency audit

Authenticated GitHub Dependabot API read the repository's 44 open alerts on main at Batch 5 baseline (5 critical, 24 high, 15 medium). All affect the optional authoring-side Pillow pin in `tools/usd_bridge_requirements.txt`, not all native runtime code. 43 advisories identify 13.0.0 as their first patched version; the remaining moderate [GHSA-rr9w-vmjp-9cg9](https://github.com/advisories/GHSA-rr9w-vmjp-9cg9) identifies versions through 13.0.0 and no released fix as of this check. Official [Pillow 13.0.0 release](https://github.com/python-pillow/Pillow/releases/tag/13.0.0) and [PyPI package](https://pypi.org/project/pillow/13.0.0/) confirm the latest released stable version; check exact pinned wheels and supported image semantics before updating. Do not equate upgraded version with completion of the platform security gate.

The remaining ImageMath alert involves integer arithmetic in a specific image operation not required for the accepted static PNG/JPEG PreviewSurface route. No exploit is needed to audit applicability: keep input types, Pillow modes and callable image operation surface bounded, no ImageMath eval, and explicitly track the advisory without dismissing it. Python dependency is authoring-only, not shipped in the native source-free package.

The updated exact lock uses Pillow 13.0.0 (MIT-CMU). Verified official PyPI wheel metadata and installed using `pip --require-hashes --only-binary=:all:` in new private SDK caches; prior cache directories and system packages are not overwritten. Windows CPython 3.12 x64 wheel SHA256 ff3fe9eb621fbb9db4c4be33ab946f6bac5f98ab50ca8d3260503653656c961b, Linux CPython 3.14 x86_64 manylinux wheel SHA256 e91c2b1cbeae768c98752e67e717e283d68dae45717b41f2d91eaee648e37b7d. OpenUSD SDK remains 26.11. [Baseline advisory ledger](../docs/media/scene-interchange-batch6-dependency-audit.json). The pin remediation excludes 43 reported vulnerable ranges; GitHub's actual open alert count may lag dependency graph refresh and is not asserted until checked after push.

## 2. Worker isolation and precise operating boundaries

Process jobs/resource limits and private staging alone are not a filesystem or network sandbox. Distinguish application policy, source validation, file dependency confinement, process-tree control, and OS-enforced isolation capability. Strict mode must fail closed on unsupported operating systems/kernels, never silently fall back to trusted-local conversion; no privileged host reconfiguration or external sandbox installation assumed. Actual positive and negative probes must use harmless synthetic paths, resource boundaries and denied operations.

## 3. Native dependencies and parser limits

- Alembic 1.8.13: exact release commit 2bcc4e59d5ca66c41badad7713786c79dc030d4e; archive SHA256 cbef011ec3db5f5a003bde073660a34f245178a235d2c459d1bc302c1553eea7. Compare upstream tag and commit-addressed archives by normalized member hashes. Release contains upstream Ogawa malformed-dimension/allocation-overflow hardening. Imath 3.1.12 remains pinned. Both Windows MSVC and WSL GCC strict builds (and prebuilt version probes) confirmed actual linked 1.8.13; old 1.8.9 prefix is refused. See [SDK provenance and verification](../engine/alembic_vendor/README.md).
- libjpeg-turbo 3.2.2: pin official release archive SHA256 6d47c2b56790451c118a7a5d6a905c7a0f0ca51ba7adeaf5321f576d95ed385a. Upstream release error reporting and maintenance fixes do not constitute a general security certification. See [native JPEG pin](../engine/third_party/libjpeg-turbo/README.md).
- Alembic snapshots read at most 128 MiB into a bounded source stream. Check rank-one array dimensions before allocations; cap aggregate source elements across frames/clip (12M/96M), positions, hierarchy depth, names, properties, and transformations; avoid decoding ignored velocity/bounds arrays. These are independent of cooked output limits. Six genuine fixture cache hashes match the prior SDK on both platforms. Independent Blender archive comparison maximum position error 2.92e-7 m, normal 1.24e-7, UV 2.98e-8; eager/streaming playback agrees.
- Direct malformed CLI corpus: 15 deterministic mutations on each OS, 14 explicit refusals plus one structurally valid mutation with valid runtime replay. Existing destination remains unchanged in all 15 trials. No process crash, timeout or partial publication observed. WSL ASan/UBSan adapter and test passed against the upgraded static SDK; SDK library itself was not sanitizer-instrumented.

## 4. OS-enforced worker profile

The shared strict worker uses Linux Landlock ABI >=6, libseccomp, no_new_privs and a non-root identity with no inherited capabilities. Reads are allowlisted for selected private staged inputs and necessary read-only runtime paths; writes are confined to private output. Network socket creation, process spawning (threads permitted), metadata modification, ptrace and io_uring escape paths are denied. Six actual WSL tests cover file allow/deny, synthetic read/write canaries, network/process restrictions, link rejection, file and named aggregate staged-output limits, timeout and no late writes. Windows has an explicit unsupported strict response (one portable test, five skipped). Aggregate named-file accounting is polled with a final check, not a hard disk quota; transient overshoot and open-unlinked allocations are not fully covered. Keep stage on native owner-only Linux storage; do not broaden access to host home or mounted DrvFS.

### OpenUSD

Default public SDK CLI is now a bounded subprocess (Windows Job Object, Linux resource limits and process-group supervision). The in-process function is explicitly trusted-only. Parent checks receipt/manifest/file hashes and output budgets before atomic no-replace publish; failed output is never accepted. Linux strict single-file/closed USDZ worker copies only explicit inputs and trusted code to native private staging, refuses bare sibling-dependent layers and unsupported publish filesystems without fallback. Windows resource control is not strict filesystem/network isolation. Pillow decoder format is explicit PNG/JPEG and allowed modes only; ImageMath is not used. All 35 SDK/bridge regressions passed on each OS, including 9 supervisor tests; strict positive textured and animated outputs on actual WSL were required. Strict native cache SHA256:
- animated: 5d740051c48fd87dd08dcb8de9ecc719bbe0e1f1df39614258c1078ab6da381
- textured: d7916a5646d488ef9fd4ee9190f0c39b72cc21f9c4bffa611175c758d3d8906b
Both are exactly the prior cooked bytes, source-free CPU playback verified.

### Blender

Windows launches the host suspended and assigns the Job Object before resuming; failure to assign terminates the suspended process (no unsafe launch). Cancellation drains descendants before cleanup; source staging has linked-file and aggregate limits, bounded compressed-frame preflight and no automatic scripts. WSL trusted pipeline uses private PulseAudio runtime path and denies host audio daemon connection; this avoids host runtime symlink creation. Strict Linux version-only probes on Blender 5.2.2 and 5.3.0 succeed, but actual background startup fails even on a minimal no-source Python expression; do not claim a strict .blend parser. A strict downstream native-only cooker/player consumed an actual earlier Blender 5.3 exported multirig GLB; two skins, two parts, 168 vertices and source-free playback, exact cooked SHA256 669261fa401f8606500a0ea6da7190c62c8db076746d982a3984aa735b3035e2. This does not certify the external Blender parser. Strict compressed source and Windows strict are explicitly refused. Retain the trusted authoring route and make unsupported isolation clear.

### Alembic

Linux isolated wrapper copies the bounded selected input using no-follow regular-file staging, cooks in one strict worker, separately validates source-independent playback in a read-only strict worker, then exclusively publishes a verified cache. Actual SDK 1.8.13 WSL strict test required: same 15 corpus cases, symlink/FIFO/existing destination safeguards, no staging leaks, native positive visibility SHA256 8922bbb6694cbe8b7f9939121976f21e0828c22f1323aa181076367e5dc1d801. Windows explicitly refuses strict mode. Native CLI remains a trusted path, not a secure sandbox.


## 5. Final local qualification and performance

| Check | Windows | WSL Linux |
| --- | ---: | ---: |
| Native engine CPU regressions | 36/36 | 36/36 |
| Fresh optional Alembic SDK focused CTests | 4/4 | 4/4 |
| OpenUSD regression (includes supervisor) | 35/35 | 35/35 |
| Blender portable security checks | 24 pass, 1 skip | 23 pass, 2 skips |
| Actual Blender 5.3.0 host | 32/32 | 32/32 |
| Actual Blender 5.2.2 host | 29/29 | 29/29 |
| Alembic direct malformed corpus | 15/15 | 15/15 |
| Fresh extracted runtime checks | 73/73 Vulkan/D3D12/CPU | 23/23 CPU |

Both fresh packages contain 16 cooked assets; all payload hashes equal across platforms and exactly match Batch 5. Strict-produced animated and textured USD caches are included; strict native Alembic visibility output separately compares byte-for-byte to the package asset. Actual source-free Windows renderer test captures 5/5 visibility samples plus the independent empty-frame reference bit-identical across Vulkan and D3D12 and to the preceding Batch 5 captures. [Visual side-by-side proof](../docs/media/scene-interchange-batch6-proof.jpg).

WSL end-to-end timing probe, actual tiny animated USDZ, three sequential fresh output runs per route: bounded ordinary worker median 525.1 ms, strict worker median 508.9 ms (all six outputs have identical 3 frame hashes). This is a startup-dominated single small fixture and does not establish a general strict speed improvement. Larger workload and tail latency tests remain necessary. Batch 5's measured 64 MiB disk-backed playback memory reduction remains the current streaming baseline.

[Machine-readable qualification ledger](../docs/media/scene-interchange-batch6-results.json) includes raw timing runs, exact asset hashes, package hashes and frame comparisons. Hosted CI must still finish after this revision is pushed. Windows graphics and WSL CPU are verified; physical Linux GPU is not implied.

## 6. Production gates and next batches

BAP-F004, F005, F006 stay unchecked. Native parser isolation does not guarantee security against every new malformed input; Windows strict, complete Blender-host confinement, broader format semantics, broader fuzz/adversarial coverage, editor provenance and transactional reimport, and platform qualification remain open. Batch 7: editor asset identity, safe reimport, dependency invalidation, cancellation and rollback workflows. Batch 8: independently authored corpus, replay/fidelity, security and performance release gates/CI. These are planned work packages, not an unconditional production-ready promise after a fixed count. Re-evaluate the matrix against actual evidence.

## 7. Follow-up dependency and hosted compatibility check (2026-12-23)

GitHub Dependabot now reports one open moderate advisory (GHSA-rr9w-vmjp-9cg9), down from 44; 43 previous alerts actually closed after graph refresh. No suppression or dismissal was used. The remaining advisory is still tracked. The separate GitHub wiki mirror was pushed and its remote revision verified.

Initial Batch 6 Windows hosted scene and build checks passed, but Linux GCC/Clang strict helper tests failed because hosted libseccomp did not resolve the required setxattrat syscall name. Strict worker refused before parsing, as intended; availability probing incorrectly claimed support based only on the presence of the library. Follow-up a8ec3d2 shares the exact denial names (and clone/clone3/prlimit64) between availability and enforcement, refusing missing required names early without dropping any rule. Added a synthetic old-library test and required-positive local test mode. Actual WSL: 7/7 checks with BLACK_TEST_REQUIRE_STRICT=1; Windows: 2 portable passes and 5 deliberate skips. A hosted runner without the required syscall table is explicitly unsupported for strict positive execution; ordinary bounded import remains independently tested. The follow-up hosted helper tests correctly skipped strict positive execution on unsupported libseccomp and verified fail-closed refusal. The USD supervisor regression required an explicit strict diagnostic; Batch 7 adds that diagnostic without weakening the policy. Full hosted qualification still must be checked.
