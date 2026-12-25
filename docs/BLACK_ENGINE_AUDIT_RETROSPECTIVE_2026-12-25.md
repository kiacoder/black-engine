# Black Engine — audit repair retrospective, 24–25 December 2026

**Verified code checkpoint:** [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8), 25 December 2026, 22:00:05 +03:30. This is a dated engineering record, not a declaration of production readiness. Engine project version **0.1.0**; demo, preview tag, subsystem batch and storage format versions are separate. The public playable release is the earlier [Project Horizon mountain-base development preview](PUBLIC_PREVIEW.md), not a newly rebuilt release of the final checkout.

## Executive outcome and counting contract

On 24 December the maintainer requested repository consolidation, critical repairs, then systematic remediation of the imported audit register. On 25 December the browser, GPU, documentation, repository, test and application lanes were qualified in successive batches; the old Alpine showcase was replaced by Project Horizon. The next complete audit is deliberately a fresh review of current main, not a continuation of old report assumptions.

The final pre-reset register contained **179 unique findings**, of which **100 were verified fixed within the recorded scope** (55.9%), 77 were open/untriaged, one had partial qualification pending, and one was a disputed interpretation/reference. A reported finding is not automatically a confirmed independent bug. The reset retired the 100 closed records from the active view, not from historical evidence. The active register now contains 79 records; future reports must reconcile old IDs, overlapping descriptions, exact code revision, and fresh evidence before assigning a new ID or reopening a verified fix. Retired entries remain only in the maintainer's local historical register for deduplication; raw local audit archives and private paths are not distributed as part of this public report.

| Area | Original | Verified closures | Carry-over |
| --- | ---: | ---: | ---: |
| Web | 15 | 15 | 0 |
| GPU | 57 | 22 | 35 |
| Application | 18 | 18 | 0 |
| Core | 49 | 5 | 44 |
| Tests | 11 | 11 | 0 |
| Documentation | 14 | 14 | 0 |
| Repository | 15 | 15 | 0 |
| **Total** | **179** | **100** | **79** |

Remaining severity: 1 critical (GPU), 19 high (8 GPU, 11 Core), 47 medium (22 GPU, 25 Core), 12 low (4 GPU, 8 Core). The one critical historical D3D12 issue BE-001 is still pending, not a newly reproducible crash. Three of the original four critical audit remedies (BE-002, BE-003, WEB-01) were verified. Closed test, editor and documentation findings are scoped remedies; they do not upgrade broad platform or production gates.

## 24 December: consolidation and the four critical findings

- Consolidated scattered Black Engine folders on the maintainer's Windows machine. Seven Git checkouts/worktrees and their distinct histories were reviewed before integrating to one active main. A six-checkout retirement was only performed after source, changes and recorded branch histories were preserved. 50 real directory moves and 93 loose files were checked; 333 related files (140,925,572 bytes) moved from the system drive to the project drive. Existing compatibility aliases kept necessary old absolute build paths reachable. Kept the distinct Stayborough game separate; restored its shader/movement compatibility rather than deleting game-facing interfaces. Local verification: 32/32 unified 2D tests and 5/5 Stayborough tests plus a native Vulkan smoke. No new development branch or duplicate checkout was used for subsequent maintenance.
- BE-002: startup loading/renderer initialization was bounded and instrumented; all three earlier startup checks passed. Do not equate asset preflight with GPU startup or general scene load time.
- BE-003 and related math contracts: checked matrix indexing, finite extents, homogeneous point behavior and pole-safe camera views, with focused regression tests. Invalid dimensions and extreme inputs are rejected or bounded rather than silently creating invalid geometry.
- WEB-01: the compact sample preview built locally on Emscripten 7.0.0. Initially the 4.0.9 SDK was unavailable and the audit item was left pending. It was later qualified on exact hosted artifacts, not assumed from the newer SDK.
- BE-001: preserved the historical intermittent teardown AV evidence and added diagnostic symbols and ordered lifetime checks. A historical dump implicated an internal D3D12 memory-copy routine, but the prior symbol image was unavailable. Successful symbolized Intel and NVIDIA tests are not proof of that old failure's precise root cause. The current issue remains intentionally open. No physical loss injection, uncontrolled GPU stress or driver crash reproduction was used.

Important first-parent repair checkpoints: [fa3c7c6](https://github.com/kiacoder/black-engine/commit/fa3c7c6), [180a5ca](https://github.com/kiacoder/black-engine/commit/180a5ca), [15e6fb6](https://github.com/kiacoder/black-engine/commit/15e6fb6), [af578dd](https://github.com/kiacoder/black-engine/commit/af578dd), [d14e1a0](https://github.com/kiacoder/black-engine/commit/d14e1a0). Full chronological commit ledger below.

## Web preview — 15 of 15 scoped reports closed

The original runtime fixes covered native browser context selection (WebGL 1 vs WebGL 2), WebGPU shader destruction and resize lifecycle, repeated readback, white color distinguished from a pending result, and reusable uniform pages supporting a 34-draw fixture. Shader diagnostics include actual source coordinates. Browser input releases held keys upon focus/visibility changes; Q descends to avoid colliding with the browser's Ctrl+W behavior. Actual Chrome viewport, movement, resize, pixel readback, and draw-count tests were used. A test that sampled the wrong region of a wide viewport was corrected before using its result.

25 December follow-ups repaired collapsed canvases, stale browser resize verification, pending-copy draining and fresh readback during interactive motion. Host-specific Emscripten invocation, older single-threaded WASM page reads, portable HDR parameter parsing, pinned SDK setup, wasm32 span validation and older WebGPU state dependencies were corrected after failed CI attempts. These are engineering fixes to the samples, not production native renderer parity.

- Emscripten 4.0.9 and 7.0.0: all three browser targets compile, link and have valid WASM. The exact CI-produced WebGPU artifacts 17853381274 and 17853226533 respectively were hash-verified and passed eight local actual Chrome scenarios. Artifact access/retention is separate from build reproducibility; do not assume artifacts survive indefinitely.
- [e1d3afd](https://github.com/kiacoder/black-engine/commit/e1d3afdffc1025fbf0e6158078aacc08f8670aaa): browser workflow 7/7 jobs, four hosted WebGL runtime tests; hosted WebGPU graphics steps explicitly not run on unavailable adapters. Windows, Linux and interchange brought that checkpoint to 13/13 jobs overall. A skipped graphics step is not a GPU pass.
- Source paths and instructions: [platform guide](PLATFORM_BUILD.md#experimental-browser-preview), [RHI hosting contract](RHI_HOSTING_CONTRACT.md), [known failures](KNOWN_FAILURES.md). No silent fallback or unsupported mobile native backend.

## GPU and core — actual hardware and bounded correctness

Primary native targets remain Windows Vulkan and D3D12. D3D9, D3D11 and OpenGL have narrower scope. Do not promote legacy compatibility fixes to parity. Work addressed native encoder abort/recovery, queue completion and staging lifetime, deferred retirement, optional-resource release, transient lease results, reusable allocation tails and multi-renderer transform observations. Fixes also covered legacy shader ownership, WGL initialization, D3D11 resize/view lifetime and adapter identity, and OpenGL reusable context buffer ownership.

- Native queue waits and failed submits: uncertain work remains owned until completion is proven. Command encoder abort and subsequent frames were checked with actual rendering, not only mocked status. The failed-wait resize path does not destroy resources whose completion is unknown.
- D3D12 lifetime checks included 28 device lifetimes and 24 warm-cache hits across Intel and RTX adapters. Cache publication preserved the previous valid cache when safe replacement was refused. A complete symbolized Intel UHD rendering regression with DRED/debug requested returned exit 0 after 150.15 seconds; NVIDIA regression also passed. Historical intermittent BE-001 remains unconfirmed. Keep explicit ordered teardown and diagnostic symbols.
- Threads, fences and ownership: bound diagnostics delays; use explicit retirement state rather than a numeric sentinel; independently track dirty transforms per renderer; don't clear the shared Scene's change signal from a const rendering path. Checked resource lease and shader data handling before committing active state.
- Shader/geometry: Horizon SPIR-V synchronized with the source and retained headers, shared LOD payloads indexed by owner rather than repeated linear weak-reference scans. Checked geometry or source data alone is not unique-scene scaling evidence.
- Core: BE-004/005/007 math and extent contracts, BE-061 documented actual supported native importer profile and surfaced optional fallback diagnostics. GLB/glTF/FBX/OBJ/MTL supported-profile milestone is preserved; arbitrary full-spec semantics, strict isolation across hosts and physical Linux graphics remain open.
- [GPU qualification and shader reference](PLATFORM_BUILD.md), [known failure record](KNOWN_FAILURES.md), [RHI contract](RHI_CONTRACT.md), [frame-graph contract](FRAME_GRAPH_CONTRACT.md). Later GPU and Core audit work remains the central engineering priority: 35 and 44 active records respectively.

## Security and dependency handling

Eight CodeQL alerts were repaired and confirmed fixed rather than dismissed. The later dependency triage dealt with a substantially expanded set of alerts; three remaining manifestations of one upstream Pillow advisory were reported at a subsequent check. Distinguish the unique root advisory and per-manifest alerts; later live totals may differ. The patched released baseline was adopted where available, and the still-unpatched upstream issue remained visible. Bound and revalidate trusted decode receipts and keep existing dependency provenance; do not claim a boundary hardening change is equivalent to an upstream dependency patch. Avoid publishing exploit inputs, local secret data, private audit contents or unsupported vulnerability claims. Use the [security reporting policy](../.github/SECURITY.md) for sensitive findings and [dependency notices](../THIRD_PARTY_NOTICES.md) for supported third-party provenance.

## Documentation and repository lane — 14/14 and 15/15

The audit exposed stale build claims, outdated importer descriptions, mojibake/question-mark separators, relative link errors, wiki extension errors, missing corpus references, inconsistent engine/demo version identities, unsafe marketing comparisons and duplicate status documents. Reconciled the current status, next step and handoff, kept older dated evidence reachable by Git identity, and made clean-clone links and document validation an explicit gate. The 288-commit ledger remains an immutable 22 December snapshot; at f8fb86a exactly 406 commits were reachable, not 406 independent features. The 10,485,760 effective source triangles measurement is one 32,768-triangle shared asset times 320 instances, not 10 million unique triangles.

Repository work made browser build tooling portable, reconciled template/report routes, build ignores, dependency setup instructions and private security reporting. Added enforceable UTF-8/CLI/test inventory and storage rules. The vendored dependency notices, pinned archive identity and build provenance were made explicit. Avoid unapproved self-editing tool behavior and preserve deterministic generation.

- [c5610d5](https://github.com/kiacoder/black-engine/commit/c5610d5) and [98fded1](https://github.com/kiacoder/black-engine/commit/98fded1) remove duplicate shader representations and enforce payload identity review, not merely a line-count budget. Removing 226 redundant generated headers saved 27,417,366 tracked bytes. All 226 standalone SPIR-V files retained exact object identities and sizes (9,748,052 bytes).
- At the final application code checkpoint the staged repository guard counted 2,846 tracked files, 122,950,705 bytes, 2,830 distinct blobs and 122,751,284 unique blob bytes, 20 large-path exceptions and 604 identity-reviewed payload paths. Caps: total 129,126,105, payload 96,605,336, research 64,287,306, shaders 13,101,383 bytes. Recorded payload 96,023,797, research 63,238,730, shader 12,577,095. These are exact checkpoint measurements before this retrospective, not current live values or network transfer measurements. Current tree compaction does not reclaim historical Git pack objects.
- Source code remains 0BSD; dependency adapters and redistributed media retain their own attribution/licensing. [Repository storage policy](REPOSITORY_STORAGE_POLICY.md), [documentation guide](DOCUMENTATION_STYLE.md), [version policy](VERSION_POLICY.md), [master plan](MASTER_PLAN.md).

## Test tower — 11/11 scoped remedies

The work corrected standalone 2D/3D physics CI coverage, a GCC incompatibility in a reference test, missing Python test inventory execution/intent, bounded Linux software graphics qualification, RHI shard structure, parser corpus and sanitizer qualification, shader sync source-of-truth, crash diagnostics, and duplicate local name collisions. Linux CPU/headless plus software Vulkan WSI are distinct from a physical Linux native renderer qualification. Physical Linux and historical Intel Vulkan graphics remain open as platform gates.

- [a2af25b](https://github.com/kiacoder/black-engine/commit/a2af25b), [4f40c42](https://github.com/kiacoder/black-engine/commit/4f40c42), [a6e351b](https://github.com/kiacoder/black-engine/commit/a6e351b), [9f0ce78](https://github.com/kiacoder/black-engine/commit/9f0ce78): all supported 18 native RHI phases and 2 CLI checks passed, native HDR/frame evidence inspected, replay evidence retained. Moving a timing assertion into the correct producer shard avoids a vacuous pass. Disabled historical Intel Vulkan capability remains explicit; BE-001 remains separate.
- [32ccd98](https://github.com/kiacoder/black-engine/commit/32ccd98b3e3002dfa6b68889188d909c4ce706ce): bounded native loss recovery 2/2, queue hazard 4/4, controlled seven-plane GPU pixel lineage 37,265/37,265 pixels and 34,558 independent CPU checks, 44 Python tests. Exact checkpoint CI 10/10. Controlled injection is not arbitrary physical device-loss recovery; arbitrary shader ancestry and exhaustive races remain research.
- [CPU parser testing](CPU_PARSER_TESTING.md), [Python test inventory](PYTHON_TEST_INVENTORY.md), [crash diagnostics](CRASH_DIAGNOSTICS.md), [platform guide](PLATFORM_BUILD.md).

## Project Horizon publication — exact release is not current source

On 25 December the maintainer approved replacing both old Alpine Pass releases with the Horizon mountain-base showcase. The current active release is [project-horizon-mountain-base-dev-20261225](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225). Prior Alpine releases/tags were retired after their underlying source commits were confirmed reachable in main; history remains intact. No unrequested release update was made for later editor changes.

- Engine source [d234696](https://github.com/kiacoder/black-engine/commit/d2346963df99c9194fd434f176dd6c90cd1e3df3); [hosted executable provenance](https://github.com/kiacoder/black-engine/actions/runs/51809414715). Exact source checkpoint: 17 hosted jobs passed. Attestation covers executable only, not Windows Authenticode or entire assembled world ZIP.
- 201,440,726-byte ZIP, 120 members, 151 scene entities, 104 GLB models, sky resources, launcher and notices. SHA-256 `eb8b98000feee23718b8a2394f3ad0b02e53be07257825bc9f19f2f2b6359e59`. Engine SHA-256 `bdb33e503bff7aef02fc711e7f13a28306390c3982dd0a1da50b340fee8bee2e`. Extracted executable CPU asset preflight exit 0, uploaded assets and published checksum verified independently.
- 12 genuine 20 December v63 Windows Vulkan captures and 27-second silent montage of the same renders. Not fresh gameplay footage of the release executable and not a new GPU qualification of that exact package. No music, no inference of frame rate. [Gallery](PROJECT_HORIZON_GALLERY.md), [public preview](PUBLIC_PREVIEW.md), [run guide](PROJECT_HORIZON_CUMULUS_SKY.md).

## Application tower — 18/18 scoped repairs

The first app batch ([7038b33](https://github.com/kiacoder/black-engine/commit/7038b33e71d878eb2304ebd16d62c90fa062e652), formatting follow-up [4c7c590](https://github.com/kiacoder/black-engine/commit/4c7c59043f0d2a446eee1c6c76bde8f1b2eb2ea2)) closed 11/18. Native title telemetry uses typed, stable enumeration of GPU engine and memory instances; separate double-NUL buffers avoid conflating two queries. Three actual valid idle samples and 109 MiB memory were observed. Idle 0% alone is not invalid. Mutex/RAII and concurrent access regression tested. Frame retry is bounded and independent of resize; real D3D12 and Vulkan failure/recovery produced byte-identical same-renderer pixels. Terrain movement refused airborne entry below a tall destination cliff and allowed the reachable ledge. Packaged/executable-adjacent asset roots and explicit/source fallback were checked from another working directory; each run uses a private per-process boot log. Invalid backend exits 2 with accepted values. Renderer modal dialogs were removed, app startup opt-out is explicit, runtime title/log diagnostics are nonmodal. Camera pole consistency and finite raw-input operations were verified, including saturated signed-min inversion and bounded sensitivity. CPU camera/process/grounding 3/3, applicable source+format CI 26/26 (cancelled duplicate is not an extra pass).

[4afb920](https://github.com/kiacoder/black-engine/commit/4afb92059d68eeb6c3c244f2880883a74d529b62) raised the app lane to 16/18. Portable font helper removed seven hardcoded Windows font call sites; four actual Windows tests, hosted Linux Pillow regression succeeded after local Linux lacked Pillow. Registry-driven launchers exactly match all 20 retained native profile environment deltas; Windows/Ubuntu tests 4/4 each, wrappers dry run; CPU Horizon preflight exit 0. Native launch explicitly Windows, browser smoke portable. Typed flags/finite numeric parsing and inventory of 123 literal native/launcher environment names; invalid flag exit 2. Message-owned keyboard state and IME preserved, focus/composition reset, unique remapping, keyboard arrow look, optional system XInput mapping/disconnect (physical controller unqualified). V toggles reduced idle/weather animation. Android/iOS explicitly planned/unimplemented; Linux native graphics not claimed. Source CI: six hosted workflows success, repository-integrity cancelled and was not claimed passed; subsequent editor checkpoint integrity passed.

### Visible scene editor and acceptance

[73c9780](https://github.com/kiacoder/black-engine/commit/73c9780edb096c97455136c3135b5d8ff8bdd2b0) implements the real Win32 modeless F2 scene editor. `--editor` opens at startup; actual flat Scene entity list, refresh and duplicate, validated translation (preserving rotation/scale), RGB, metallic, roughness, atmosphere, baked-sky controls and bounded undo/redo. Numeric inputs are finite and bounded. Stale generational handles/snapshots and invalid values are rejected before mutation; transform-only edits do not copy meshes, material edits isolate shared ownership and use a bounded 16 MiB copy budget. Baked-sky enable requires a valid atlas. Edits are in-memory; no nested hierarchy, save workflow or full general asset authoring is claimed. Native CPU fixture and actual control messages passed; both D3D12 and Vulkan actual editor edits changed native framebuffer 2/2; four CPU tests (camera, process diagnostics, grounding, baked sky) passed. This closed BE-029 but accessibility remained deliberately pending.

[f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8) closes the reported Windows BE-030 scope: explicit native accessibility names/roles, standard system colors, focus and live status events. The independent cross-process UI Automation regression discovered all 26 named focusable controls; list value, edit/invoke/toggle, successful edit feedback and rejected-edit preservation passed in both normal and **active** Windows high-contrast mode. Native MSAA and forward/reverse keyboard navigation each 26/26; system text contrast 21:1 normal and 16.2933:1 high contrast. Official portable NVDA 2026.3.3, independently checksum/signature verified from [NV Access](https://www.nvaccess.org/post/nvda-2026-3-3/), actually announced all 26 labels with 26 focused steps. NVDA was stopped; original contrast flags and original colors restored, temporary test reader removed. Windows scope verified; VoiceOver cannot qualify a native macOS app which does not exist. No formal full-product accessibility compliance, physical controller or all-tool qualification is claimed.

Use the documented CPU-only `--verify-editor`, visible bounded `--editor-audit`, and `tools/verify_scene_editor_accessibility.ps1 -Executable <existing black_engine.exe>`. The script never changes Windows settings or installs a reader. `-RequireHighContrast` verifies an already-active OS mode. Actual hardware probe `--verify-editor-render` is bounded and separate. [Accessibility statement](../ACCESSIBILITY.md) and [platform instructions](PLATFORM_BUILD.md).

## Mistakes, corrections and what we learned

These are engineering observations, not blame. They describe verification failures and corrections rather than undocumented assumptions.

1. The repository originally had too many working trees. Preserving distinct histories, dirty changes and dependencies before removal is necessary; simply deleting old folders would have lost work or broken a consuming game. Use one main checkout for future repairs and keep distinct projects distinct.
2. The early four-critical summary was premature. Passing several D3D12 regressions did not establish the old intermittent cause, and building a newer SDK did not qualify the older one. Keep BE-001 pending and use the exact old SDK artifact before closing WEB-01.
3. Browser checks originally confused a viewport-dependent sample location and stale readback with renderer results. Validate repeat readback, collapse/restore, movement and actual pixels at several sizes; separate compile, link, launch and rendering. Hosted runners lacking the required adapter are not evidence of physical GPU rendering.
4. CI was repeatedly red or pending after initial fixes. Repair the actual failed host/SDK dependency, not a workflow color. Retry the correct scope only; report exact head SHA and job/step result, differentiate cancelled, skipped, queued, and failed. Cached or stale CI evidence cannot establish a new revision. Record actual test inventory; tests must fail if zero expected cases ran.
5. Native queue failure paths originally risked waiting or reusing uncertain work. Completion ownership is the safety contract; prefer bounded retry and explicit terminal status to an unbounded wait, silent allocation reuse, false success, or induced physical device loss. Do not use parallel heavy graphics tests on a fragile development laptop; run single bounded cases when the device is idle and cool.
6. Storage manifests must use path-specific Git object IDs and byte counts. After one app batch the manifest formatting expanded unnecessarily, so a separate formatting-only correction restored compact form. Never relax storage gates or treat a same-size binary replacement as pre-approved. Preserve tracked source and historical commits even when obsolete generated representations are removed from the current tree.
7. Accessibility implementation initially passed in-process MSAA but an external UI Automation client saw generic-pane controls and zero focusable names. This was not an accessibility pass. Explicit native UIA patterns and metadata corrected it. The first UIAutomation header integration failed to compile because of Windows SDK include-order/COM declarations; explicit Windows, COM and accessibility includes before the UIAutomation umbrella solved it. Re-run the exact Release build and an independent process, not just the model test.
8. First GPU editor probe attempt used an unsupported backend command-line flag and returned the correct invalid-argument error. The real backend contract is the validated BLACK_ENGINE_BACKEND environment value; the subsequent controlled native D3D12/Vulkan probes succeeded. An error-path result is not a render pass.
9. Initially the accessibility audit could not qualify high contrast and NVDA, so the app lane was left 17/18. With permission, real active high contrast and signed portable NVDA were tested. The first NVDA attempt stopped rather than recording an unrelated foreground application; the editor had to be the active window. This protected unrelated user content. Only expected fixture-control names were counted. Original system settings were restored and temporary artifacts removed.
10. After retiring 100 green records, the dashboard had all 79 correct cards and cubes but visually stacked the remaining tower columns vertically. Data correctness alone was insufficient. Repacked four GPU and five Core columns into two horizontal groups aligned to their bases; actual headless Chrome measured all nine bases aligned, 79 cards/79 cubes, no green active marks and no horizontal overflow at 1226, 800 and 390 CSS pixels. Review actual browser layout after any structural change, not only JSON counters.
11. Release identity is a separate contract: the published Horizon source predates the latest editor. Gallery montage is stills, not gameplay footage. Do not silently relabel old captures, package hashes, tags or historical test scopes as current. A package checksum and executable attestation do not equal Authenticode or full hardware qualification.

12. During this retrospective update, a Windows shell-to-Python stream converted newly inserted typographic separators into question marks. The document gate caught 13 encoding issues before publication. Explicit Unicode escapes restored the intended punctuation; rerun the documentation, link and storage guards after correction. The lesson is to verify the bytes and keep the encoding guard enabled even for prose-only updates.

## Next full audit: acceptance and reproducibility checklist

- Pin the incoming audit's exact source SHA and date. Inventory only new issues against the active 79 and historical 100 retired, with stable IDs. Do not regenerate the dashboard with a new style or duplicate a repaired record because a scanner saw old source. File references to retired IDs are historical, not active counts.
- Prioritize possible correctness and lifetime bugs in GPU and Core; preserve original severity and separately identify reproduction status. Classify confirmed/reproduced, static-read, reported-only, overlapping, superseded and disputed. Never equate a report with independently established exploitability.
- For each accepted remedy record actual revision, affected symbols/files, bounded fixture, platform, backend and adapter, exact command or test target, expected vs actual, exit status, CI job IDs if applicable, remaining out-of-scope conditions, and whether hardware/SDK proof is still pending. Prefer built-in approved local tests and defensive regression for vulnerabilities; do not publish offensive exploit procedures.
- Verify parser/native data invariants before expensive rendering; never remove a feature or silently change backend to make CI green. Maintain CPU/GPU parity per feature and scope. Stop and record a gap if the prerequisite is unavailable.
- Keep one active main, explicit staged files, normal fast-forward publication and exact hosted CI evidence. Use the standard documentation, CLI, test inventory and path/identity storage checks. Do not commit unrelated local artifacts, games, logs, private archives or screenshots.
- Live dashboard updates are a separate deliverable; synchronize displayed cards, counts, tower groups and embedded data with independent JSON. New reports may expand the active total; preserve historical repair evidence internally and re-open a retired ID only with new evidence.
- No production claim until [V1 release gates](BLACK_ENGINE_V1_RELEASE_GATES.md) are met. Explicit remaining gates include historical D3D12 teardown attribution, native Linux physical GPU, mobile native targets, browser/native feature parity, real generalized scene/editor authoring and persistence, full native interchange specification and isolation, physical controller qualification, and broad renderer reliability/performance on representative workloads.

## Verified audit closure ID ledger

The following IDs identify the recorded scoped closures rather than individual newly discovered bugs. The complete raw original report details and deduplication crosswalk remain in the maintainer's register. No exploit reproductions or unrelated local data are included.


- **WEB (15):** WEB-01, WEB-02, WEB-03, WEB-04, WEB-05, WEB-06, WEB-07, WEB-08, WEB-09, WEB-10, WEB-11, BE-053, WEB-12, WEB-13, A6-F-44.

- **GPU (22):** GPU-01, GPU-02, GPU-03, GPU-04, GPU-05, GPU-06, GPU-07, GPU-09, GPU-10, GPU-11, BE-002, BE-008, GPU-12, A3-RETIRE-01, A3-SLEEP-01, A4-F-04, A4-F-05, A4-F-07, A6-F-26, A6-F-27, A6-F-29, A6-F-39.

- **APP (18):** APP-01, APP-02, APP-03, APP-04, APP-05, APP-06, APP-07, BE-014, BE-029, BE-030, BE-031, BE-032, BE-040, BE-056, BE-057, BE-065, A3-INPUT-01, A5-F-40.

- **CORE (5):** BE-003, BE-004, BE-005, BE-007, BE-061.

- **TEST (11):** TEST-01, TEST-02, TEST-03, BE-020, BE-026, BE-041, BE-048, BE-049, BE-054, BE-055, BE-064.

- **DOC (14):** DOC-01, DOC-02, DOC-03, DOC-04, DOC-05, DOC-06, BE-015, BE-016, BE-017, BE-018, BE-025, BE-033, BE-051, BE-052.

- **REPO (15):** REPO-01, REPO-02, REPO-03, REPO-04, REPO-05, BE-034, BE-035, BE-050, BE-063, BE-066, BE-070, A3-JPEG-BUILD-01, A3-SUPPLY-01, A3-LICENSE-01, A4-F-12.


## Exact final code checkpoint hosted verification (25 December 2026)

All five applicable workflows on f8fb86a completed successfully, **10/10 jobs**. The browser workflow did not trigger for the final native accessibility-only changes; the previous native editor commit 73c9780 had 7/7 browser jobs completed successfully. These results belong to the exact stated source checkpoints, not every future documentation commit. Explicit capability skips within successful jobs are still not graphics passes.

| Workflow | Exact source | Jobs |
| --- | --- | ---: |
| [Linux CPU research and Vulkan discovery](https://github.com/kiacoder/black-engine/actions/runs/51829483581) | f8fb86a | 2/2 |
| [Repository integrity and growth budget](https://github.com/kiacoder/black-engine/actions/runs/51829483503) | f8fb86a | 2/2 |
| [CPU parser sanitizers](https://github.com/kiacoder/black-engine/actions/runs/51829483527) | f8fb86a | 1/1 |
| [Windows build and CPU smoke / executable attestation](https://github.com/kiacoder/black-engine/actions/runs/51829483526) | f8fb86a | 2/2 |
| [Scene interchange SDK and cache qualification](https://github.com/kiacoder/black-engine/actions/runs/51829483528) | f8fb86a | 3/3 |
| [Browser WASM builds](https://github.com/kiacoder/black-engine/actions/runs/51828742129) | 73c9780 | 7/7 |

The final Windows and Linux CI results do not replace the independently observed NVDA, UI Automation, contrast, keyboard or physical GPU results. The earlier Horizon release remains on its original pinned build and attestation.

## First-parent repair timeline (original author dates)

This ledger is generated from the source checkpoint only, not inferred from chat timestamps. Dates include UTC offset. Merge commits here are first-parent integration points; the complete reachable history is still in Git. Documentation-only changes made after f8fb86a are not listed.

| Commit | Authored ISO 8601 | Subject |
| --- | --- | --- |
| [193746c](https://github.com/kiacoder/black-engine/commit/193746c023c8f3b92a915f79e06053bf8cbd04ef) | 2026-12-24T15:25:18+03:30 | Preserve critical audit repairs and main requalification evidence |
| [9c9279c](https://github.com/kiacoder/black-engine/commit/9c9279cb2634f619ff60428ba8362dc7915532a1) | 2026-12-24T15:25:53+03:30 | Merge BC-003 through BC-006 and preserve newer physics suites |
| [eb5f27a](https://github.com/kiacoder/black-engine/commit/eb5f27af2b5b65fe3f6a17c466534d525a64b03e) | 2026-12-24T15:26:07+03:30 | Merge original 2D foundation history; retain tested BC superset |
| [2307ac3](https://github.com/kiacoder/black-engine/commit/2307ac3901e7740f6a2c0f852de5370dd329daf6) | 2026-12-24T15:30:20+03:30 | Merge Ahura compatibility: optional movement and Vulkan sky shader without regressing current renderer |
| [6a9b835](https://github.com/kiacoder/black-engine/commit/6a9b835ee0671afcd995dc0923c7937add184f23) | 2026-12-24T15:31:37+03:30 | Merge original local documentation snapshot; keep current milestone and ignore editor-only rules |
| [61eac44](https://github.com/kiacoder/black-engine/commit/61eac447f9958f87c2a79fce55c9d1fdb49a9ca2) | 2026-12-24T15:34:50+03:30 | Merge replay-export history and recover missing move regression |
| [95b368c](https://github.com/kiacoder/black-engine/commit/95b368c8a2f974d19a002a79f13db58427c25289) | 2026-12-24T15:34:51+03:30 | Merge scene lifetime history and recover regression |
| [fa3c7c6](https://github.com/kiacoder/black-engine/commit/fa3c7c62ce143f89bc95996d50607b7069849b04) | 2026-12-24T15:39:04+03:30 | Register recovered 2D regressions and expose pinned decoder to standalone consumers |
| [180a5ca](https://github.com/kiacoder/black-engine/commit/180a5caba1b41fca8e6611a3be13a61bd5748cbe) | 2026-12-24T16:07:26+03:30 | Harden D3D12 cache publication and verified queue-wait recovery |
| [15e6fb6](https://github.com/kiacoder/black-engine/commit/15e6fb6dd1f1e998df223dd15545eda13f3d5de9) | 2026-12-24T16:15:31+03:30 | Remove blocking D3D12 staging ring wrap and verify upload reuse |
| [ee3dba5](https://github.com/kiacoder/black-engine/commit/ee3dba512cd23e235bcadf5b263aa34c6ea2ca47) | 2026-12-24T17:03:59+03:30 | Validate exact browser contexts and make runtime verification viewport-correct |
| [af578dd](https://github.com/kiacoder/black-engine/commit/af578ddc97a4579d87f818438bf0a5e6fa747bf0) | 2026-12-24T17:06:35+03:30 | Preserve D3D12 Release diagnostic symbols and record qualification |
| [5cfc6e9](https://github.com/kiacoder/black-engine/commit/5cfc6e90e742568a9406fb4c8b1500d8018c7712) | 2026-12-24T17:18:19+03:30 | Repair WebGPU shader retirement, resize and repeatable pixel readback |
| [e3bf6b4](https://github.com/kiacoder/black-engine/commit/e3bf6b49643e53b6293713877979014baa5c61fd) | 2026-12-24T17:46:29+03:30 | Grow WebGPU uniform pages per draw and surface compiler diagnostics |
| [d14e1a0](https://github.com/kiacoder/black-engine/commit/d14e1a0ef24c992aff7293f63026091ef7056f6d) | 2026-12-24T18:35:13+03:30 | Unify browser controls and release movement on focus loss |
| [037ce20](https://github.com/kiacoder/black-engine/commit/037ce20d8b56a8a2a2d8aac9026df79f1ff4d463) | 2026-12-25T09:24:21+03:30 | Qualify experimental browser preview and wire runtime smoke gate |
| [d4e83e2](https://github.com/kiacoder/black-engine/commit/d4e83e21370fe8f1b4789c651541dd98beb1dc5f) | 2026-12-25T09:30:14+03:30 | Fix stale WebGL resize verification and collapsed canvas handling |
| [ffced64](https://github.com/kiacoder/black-engine/commit/ffced64f2f5c916673d0ba112a8254169db6563c) | 2026-12-25T09:39:05+03:30 | Suspend collapsed WebGPU preview and drain interactive readback |
| [bce9120](https://github.com/kiacoder/black-engine/commit/bce91207175433f7b466320f29a46f245b29346b) | 2026-12-25T09:42:17+03:30 | Fix D3D9 shader ownership per pipeline |
| [5c19f60](https://github.com/kiacoder/black-engine/commit/5c19f60ee6f75ab20e2c00c6a218ed2b6cfab33e) | 2026-12-25T09:44:56+03:30 | Fix WGL pixel format and reject incomplete OpenGL bootstrap |
| [40269bd](https://github.com/kiacoder/black-engine/commit/40269bdd258e6d142f06a886260fded2d0f7a22e) | 2026-12-25T09:52:14+03:30 | Release D3D11 back-buffer bindings before resize |
| [f477360](https://github.com/kiacoder/black-engine/commit/f4773605e21d557fddb6bb3c29bec8e0a323b286) | 2026-12-25T09:58:18+03:30 | Protect Vulkan fence lifecycle during command recording |
| [274623d](https://github.com/kiacoder/black-engine/commit/274623d222d7079a0adeaceb876e257d4e052cec) | 2026-12-25T10:16:30+03:30 | Validate homogeneous transforms and resilient camera views |
| [534fb3c](https://github.com/kiacoder/black-engine/commit/534fb3c18035f66737bfda3558026e66515a0061) | 2026-12-25T10:30:54+03:30 | Validate renderer extents and share checked aerial-cache dimensions |
| [5545db1](https://github.com/kiacoder/black-engine/commit/5545db156ba823c1f5114cecc9bc8c94bb14b2a5) | 2026-12-25T11:01:43+03:30 | Select host-native Emscripten launcher and qualify browser CI capability |
| [f366151](https://github.com/kiacoder/black-engine/commit/f366151a447b99f2a3f2ab9432e26e76e96e97dd) | 2026-12-25T11:13:23+03:30 | Support cooperative page reads on older single-threaded WebAssembly SDKs |
| [d1a9e9d](https://github.com/kiacoder/black-engine/commit/d1a9e9ddc0e0e638c2e28f83e7e2b0bdf172d19b) | 2026-12-25T11:28:37+03:30 | Parse HDR exposure portably and collect SDK compile diagnostics |
| [b32e0bb](https://github.com/kiacoder/black-engine/commit/b32e0bb75a8fe23bf88b300aabe70093c856d0f0) | 2026-12-25T11:59:59+03:30 | Document native importer profiles and surface optional glTF fallback warnings |
| [7f7fb39](https://github.com/kiacoder/black-engine/commit/7f7fb3920a7ded8c211834565dd978f43890877a) | 2026-12-25T12:04:49+03:30 | Recover abandoned native command encoders and qualify ordered teardown |
| [83c0b27](https://github.com/kiacoder/black-engine/commit/83c0b27e59993d16ab3413c30e5ed483e792cff2) | 2026-12-25T12:33:40+03:30 | Report actual Direct3D 11 adapter identity |
| [b80c76a](https://github.com/kiacoder/black-engine/commit/b80c76a1c92bb97caabb6bd73e1ff2b9b91cb01c) | 2026-12-25T12:41:43+03:30 | Bound GPU waits and preserve uncertain native submissions |
| [aca9b85](https://github.com/kiacoder/black-engine/commit/aca9b85ee8700a6fd5bdfc2da5d876cddf2db5df) | 2026-12-25T13:32:14+03:30 | Preserve and reuse completed native arena ranges safely |
| [f385c33](https://github.com/kiacoder/black-engine/commit/f385c33c6c59f797fb9730d6c63039d1104c5b90) | 2026-12-25T13:37:10+03:30 | Track scene transform changes independently across renderers |
| [a8dce2d](https://github.com/kiacoder/black-engine/commit/a8dce2db365a3337655747068253ffcd96c61ac6) | 2026-12-25T13:46:58+03:30 | Pin browser SDK checkout refs and validate response dispatch |
| [acf84d1](https://github.com/kiacoder/black-engine/commit/acf84d1ee3748103017fada77e6c391d1cddbb2d) | 2026-12-25T13:48:15+03:30 | Revalidate bounded USD texture receipts before image decoding |
| [537caa4](https://github.com/kiacoder/black-engine/commit/537caa484a01a56cd5f613810126e395ef802a2c) | 2026-12-25T14:21:20+03:30 | Reuse OpenGL context uniform buffer and qualify D3D12 staging recovery |
| [8308d20](https://github.com/kiacoder/black-engine/commit/8308d20d939f50c39c4453ec55275021f11c1629) | 2026-12-25T14:53:05+03:30 | Reuse D3D11 swap-chain views and represent retirement tags explicitly |
| [fb0ad72](https://github.com/kiacoder/black-engine/commit/fb0ad72426c8bf128662d5d2ab5b677abf8d9a4e) | 2026-12-25T15:00:11+03:30 | Validate Vulkan shader spans and propagate transient texture lease results |
| [7cfd051](https://github.com/kiacoder/black-engine/commit/7cfd051c7d1954aac1774a21ee700cd8ab447033) | 2026-12-25T15:11:37+03:30 | Require explicit optional RHI destruction and bound replay diagnostic delays |
| [3472365](https://github.com/kiacoder/black-engine/commit/347236528cf08f607f88e60c15305dc16006c695) | 2026-12-25T17:23:22+03:30 | Synchronize Horizon SPIR-V and index shared LOD payloads by owner |
| [ff9da23](https://github.com/kiacoder/black-engine/commit/ff9da23ef34f1431e7b034271342a97806ed59c8) | 2026-12-25T17:35:04+03:30 | Validate WebGPU wasm32 spans and publish exact qualification artifacts |
| [e1d3afd](https://github.com/kiacoder/black-engine/commit/e1d3afdffc1025fbf0e6158078aacc08f8670aaa) | 2026-12-25T17:40:50+03:30 | Declare WebGPU state dependencies for Emscripten 4.0.9 runtime |
| [0038f80](https://github.com/kiacoder/black-engine/commit/0038f80dbc82d86f8a2afb6adc44a528a634b0a8) | 2026-12-25T18:05:12+03:30 | Reconcile documentation evidence, repair links and enforce doc integrity |
| [c5610d5](https://github.com/kiacoder/black-engine/commit/c5610d5b0f45aaef9d63290413db2a49137855a6) | 2026-12-25T18:22:12+03:30 | Repair repository tooling, vendor provenance and release qualification |
| [7f9f62e](https://github.com/kiacoder/black-engine/commit/7f9f62e3d8f97b0510fe49ba41d3f1d73c7ecea0) | 2026-12-25T18:32:25+03:30 | Update optional image tooling to patched Pillow baseline |
| [98fded1](https://github.com/kiacoder/black-engine/commit/98fded194b241f46c6e796a49fc44edff4fb3816) | 2026-12-25T18:39:16+03:30 | Complete repository shader deduplication and enforce storage and CLI contracts |
| [a2af25b](https://github.com/kiacoder/black-engine/commit/a2af25b79cce34372d7e154c6d7e79774d31fb46) | 2026-12-25T18:59:01+03:30 | Qualify CPU tests, shader sync and safe diagnostic contracts |
| [d234696](https://github.com/kiacoder/black-engine/commit/d2346963df99c9194fd434f176dd6c90cd1e3df3) | 2026-12-25T19:16:26+03:30 | Replace Alpine Pass showcase with portable Project Horizon mountain base |
| [7259ced](https://github.com/kiacoder/black-engine/commit/7259ced196a86387d69e61eef87334e988814fd2) | 2026-12-25T19:39:33+03:30 | Link verified public Project Horizon release and retire Alpine download references |
| [4f40c42](https://github.com/kiacoder/black-engine/commit/4f40c42bf4afda453861612bad83f54a4dea6833) | 2026-12-25T20:22:15+03:30 | Add offline material-buffer pixel diagnostics and native shard evidence |
| [a6e351b](https://github.com/kiacoder/black-engine/commit/a6e351bbe9155d2bd15ac06c716230804949f6a8) | 2026-12-25T20:35:26+03:30 | Keep Vulkan timestamp checks in producer shard and inspect native HDR frames |
| [9f0ce78](https://github.com/kiacoder/black-engine/commit/9f0ce7890e5fc08384b5a844f5acf04ede552ff7) | 2026-12-25T20:40:42+03:30 | Record all native RHI shard passes and verify retained replay evidence |
| [32ccd98](https://github.com/kiacoder/black-engine/commit/32ccd98b3e3002dfa6b68889188d909c4ce706ce) | 2026-12-25T20:55:41+03:30 | Qualify bounded Black-Lab loss recovery, queue hazards, and GPU pixel lineage |
| [7038b33](https://github.com/kiacoder/black-engine/commit/7038b33e71d878eb2304ebd16d62c90fa062e652) | 2026-12-25T21:16:25+03:30 | Repair app startup, frame recovery, terrain movement, camera and process telemetry |
| [4c7c590](https://github.com/kiacoder/black-engine/commit/4c7c59043f0d2a446eee1c6c76bde8f1b2eb2ea2) | 2026-12-25T21:16:53+03:30 | Preserve compact storage manifest formatting |
| [4afb920](https://github.com/kiacoder/black-engine/commit/4afb92059d68eeb6c3c244f2880883a74d529b62) | 2026-12-25T21:35:18+03:30 | Portable app launch profiles, typed environment inventory, fonts and focus-aware input |
| [73c9780](https://github.com/kiacoder/black-engine/commit/73c9780edb096c97455136c3135b5d8ff8bdd2b0) | 2026-12-25T21:53:58+03:30 | Add native scene editor with verified UI Automation and keyboard controls |
| [f8fb86a](https://github.com/kiacoder/black-engine/commit/f8fb86afa3c197a488843c3e8e46faa9ade8b6d8) | 2026-12-25T22:00:05+03:30 | Qualify Windows accessibility with NVDA and high contrast |
