# Alpine Pass: Windows development preview (historical)

**Retired release record (2026-12-25):** the featured Black Engine demo is now [Project Horizon](https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225). The prior Alpine Pass releases and remote tags are no longer available on GitHub. Their source commits remain in main history: [v1 source](https://github.com/kiacoder/black-engine/tree/400b1ac753161bd6d036f64f900f92af991744d0) and [v2 source](https://github.com/kiacoder/black-engine/tree/a144ae6e7593384c29bec54a9c5a4bc8260cbeac). The commands, hashes and attestation below are preserved for historical verification of already-retained artifacts/source at the relevant checkpoint only; they are not runnable instructions for current main, a live download or the current showcase.

Alpine Pass is a short, automatic camera pass through procedural terrain. The preview uses the existing Black Engine renderer, a generated heightfield, pine geometry, a daylight sky, and terrain shadows baked at scene generation. The scene data and shaders travel inside the executable. It is separate from the older Renderer Foundations v4 preview and from the larger research galleries.

## Historical launch procedure

1. The original process obtained the Alpine Pass Windows x64 ZIP with its matching SHA-256 checksum, verified it, then extracted the entire ZIP. Those old releases are retired; keep this record only for retained copies.
2. Open **Black-Engine-Alpine-Pass.exe**. The camera moves automatically. Windows 10 or 11 x64 and a Direct3D 12-capable GPU and driver are required. No editor, graphics SDK or separate asset download is needed at runtime.
3. Press **Space** to pause or resume and **Esc** to close.

The historical executable was unsigned. Verification required the matching checksum for that exact retained ZIP; the current release page is not its download source. If an organization blocks unsigned preview software, use its approved process rather than disabling the protection.

## Historical verification procedure

For previously retained ZIP and SHA256SUMS.txt from the same original release, the historical PowerShell procedure was:

~~~powershell
Get-FileHash .\black-engine-alpine-pass-windows-x64.zip -Algorithm SHA256
Get-Content .\SHA256SUMS.txt
~~~

At the historical source checkpoint that provided it, the companion verifier checked the hash, bounded ZIP membership and embedded source claim without executing the demo. This tool is retired from active main:

~~~powershell
python tools/verify_alpine_release.py black-engine-alpine-pass-windows-x64.zip SHA256SUMS.txt
~~~

For the older published v2 ZIP, checksum verification does not establish a signed link to its source; the historical executable is unsigned. At its historical main checkpoint, the Windows workflow packaged a CI candidate and a separate, restricted job generated and verified GitHub-signed build provenance for that exact ZIP. The current workflow targets Project Horizon instead. A successful candidate is a workflow artifact, **not an automatic public release**. To verify a candidate with GitHub CLI using its expected commit:

~~~powershell
gh attestation verify black-engine-alpine-pass-windows-x64.zip --repo kiacoder/black-engine --signer-workflow kiacoder/black-engine/.github/workflows/windows-build.yml --source-digest EXPECTED_COMMIT --source-ref refs/heads/main
~~~

For a CI candidate, use strict candidate verification against the locally available expected Git commit (replace EXPECTED_COMMIT with the full SHA). This verifies ZIP membership, source claim, and the inventory and license notices against the referenced Git objects; it does not replace cryptographic attestation verification.

~~~powershell
python tools/verify_alpine_release.py black-engine-alpine-pass-windows-x64.zip SHA256SUMS.txt --candidate --commit EXPECTED_COMMIT
~~~

**Verified provenance evidence (2026-12-25):** [Workflow 51802660409](https://github.com/kiacoder/black-engine/actions/runs/51802660409) successfully built, packaged, checksum-verified, and signed the exact CI candidate ZIP for commit c5610d5b0f45aaef9d63290413db2a49137855a6. Its SHA-256 is c97e579f58d0cb2d5c44733fad22c1d217c6add62edcddee2cd50c15ef90792b. The [public Sigstore attestation](https://github.com/kiacoder/black-engine/attestations/86796895) was independently checked by the workflow's GitHub CLI verification step against the expected repository, workflow, source commit, and main ref. Rekor transparency log index: 4584276506. The downloadable CI workflow artifact has a limited retention period; this is not a new public release and does not attest or replace the historical Alpine Pass v2 asset.

The provenance signature is not Windows Authenticode. Do not disable operating-system protections. For trusted Windows publisher identity, a separately authorized signing identity and signed binary are still required.

## What this preview is not

This package is a single scene, not an engine editor, performance benchmark, production-ready release, or all the scenes in the screenshots. This build of the viewer targets Direct3D 12 only. The fixed-sun heightfield shadow is baked into the terrain; it does not include moving casters or tree shadows. Performance and compatibility beyond the tested hardware are not assumed. [Share setup feedback](https://github.com/kiacoder/black-engine/discussions) or [file a reproducible engine bug](https://github.com/kiacoder/black-engine/issues).

## Historical build and test commands (old source only)

At the recorded historical source checkpoint only, in an x64 Visual Studio developer shell with a recent MSVC toolchain and CMake, give CMake the path to the official Vulkan headers' include folder. These headers are needed to compile the engine's backend library; the packaged scene itself uses D3D12.

~~~powershell
cmake -S . -B build -A x64 -DBLACK_ENGINE_VULKAN_HEADERS=C:/path/to/Vulkan-Headers/include -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build build --config Release --target black_engine_mountain frame_graph_tests black_mesh_lod_selection_tests black_horizon_shadow_pages_tests
ctest --test-dir build -C Release -R '^(black_engine_mountain_terrain|frame_graph|black_mesh_lod_selection|black_horizon_shadow_pages)$' --output-on-failure --no-tests=error
~~~

`--verify-terrain` validates the generated scene without creating a graphics device. The historical hosted Windows workflow ran this CPU smoke check and three focused CPU tests. Local D3D12 rendering from an extracted package was an independent check, not part of GPU-less hosted CI. The active Alpine executable target and verify scripts are retired.

The v2 preview uses vertex-color terrain lighting, avoiding the legacy textured material's fixed-view dropout on horizontal surfaces. Release qualification captures all 48 camera poses with the Direct3D 12 path and checks the lower image region for near-black coverage with tools/verify_alpine_frames.py. This gate is specific to the included scene.
