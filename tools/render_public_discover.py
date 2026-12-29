"""Public Black Engine discovery pages; all claims reference public project evidence."""
from __future__ import annotations

import argparse
from html import escape
from pathlib import Path

REPO = "https://github.com/kiacoder/black-engine"
DOCS = REPO + "/blob/main/docs/"
RELEASE_BASE = REPO + "/releases/download/project-horizon-mountain-base-dev-20261225/"
RELEASE = REPO + "/releases/tag/project-horizon-mountain-base-dev-20261225"
ZIP_NAME = "black-engine-project-horizon-mountain-base-windows-x64.zip"
ZIP = RELEASE_BASE + ZIP_NAME
CHECKSUMS = RELEASE_BASE + "SHA256SUMS-Project-Horizon-20261225.txt"
GALLERY = RELEASE_BASE + "Project-Horizon-Mountain-Base-Renders-20261225.zip"
MONTAGE = RELEASE_BASE + "mountain-base-gallery.mp4"
ZIP_SHA256 = "eb8b98000feee23718b8a2394f3ad0b02e53be07257825bc9f19f2f2b6359e59"
ENGINE_SHA256 = "bdb33e503bff7aef02fc711e7f13a28306390c3982dd0a1da50b340fee8bee2e"


def code_block(text: str) -> str:
    return "<pre><code>" + escape(text.strip()) + "</code></pre>"


def link(url: str, label: str, primary: bool = False) -> str:
    return f'<a class="button{" primary" if primary else ""}" href="{escape(url, quote=True)}">{escape(label)}</a>'


def cards(items: list[tuple[str, str, str]]) -> str:
    """Static trusted presentation strings; no private or dynamic report data."""
    return '<div class="architecture">' + "".join(
        f'<article class="feature"><p class="eyebrow">{k}</p><h3>{title}</h3><p>{body}</p></article>'
        for k, title, body in items
    ) + "</div>"


def metrics(items: list[tuple[str, str, str]]) -> str:
    return '<div class="metrics">' + "".join(
        f'<article class="metric"><p>{label}</p><strong>{value}</strong><small>{detail}</small></article>'
        for label, value, detail in items
    ) + "</div>"


def section(title: str, content: str) -> str:
    return f'<section><h2>{title}</h2>{content}</section>'


def table(head: tuple[str, ...], rows: list[tuple[str, ...]]) -> str:
    return ('<div class="ci-wrap"><table class="ci"><thead><tr>'
        + "".join(f'<th scope="col">{v}</th>' for v in head)
        + "</tr></thead><tbody>"
        + "".join("<tr>" + "".join(
            f'<th scope="row">{v}</th>' if i == 0 else f"<td>{v}</td>"
            for i, v in enumerate(row)
        ) + "</tr>" for row in rows)
        + "</tbody></table></div>")


def buttons(*links: str) -> str:
    return '<div class="buttons">' + "".join(links) + "</div>"


def release_summary() -> str:
    return metrics([
        ("Complete release ZIP", "201.44 MB", "201,440,726 bytes · all world resources included"),
        ("Extracted file bytes", "201.42 MB", "201,416,344 bytes · exact archive-member sum, not disk allocation"),
        ("Engine executable", "20.50 MB", "20,498,944 bytes · executable alone does not include the scene"),
        ("Published scene", "151 entities", "104 GLB models · 120 total verified ZIP members"),
    ])


def download_body() -> str:
    verify_cmd = f'Get-FileHash -LiteralPath ".\\{ZIP_NAME}" -Algorithm SHA256'
    d3d12_cmd = r'& ".\Play Project Horizon.cmd" d3d12'
    return (
        section("Choose your package",
            '<p class="muted">The portable preview is a self-contained playable world; the source repository is a different product surface, intended for building and studying the current engine.</p>'
            + cards([
                ("PLAY · WINDOWS X64", "Project Horizon — Mountain Base", "The December 25, 2026 development prerelease contains the complete world, engine, sky resources, launcher, inventory and notices. No installer, external world download or graphics SDK is required."),
                ("BUILD · CURRENT SOURCE", "Black Engine source", "The repository contains C++23 implementation, build scripts, tests and research. It includes a newer native level editor, but the complete authorized Horizon world is not part of a source-only clone."),
            ])
            + buttons(link(ZIP, "Download full Windows ZIP", True), link(CHECKSUMS, "Download SHA-256 checksums"), link(RELEASE, "Release notes and attestation"), link(REPO, "Source repository"))
            + release_summary()
            + '<p class="notice">Development preview 0.1.0. The portable release predates the new editor; a historical package is not proof of the current native build or current hosted CI.</p>')
        + section("Install the portable preview",
            '<ol><li>Download the ZIP and SHA-256 checksum file into a folder you control.</li><li>Open PowerShell in that download folder and run:</li></ol>'
            + code_block(verify_cmd)
            + f'<p>The released ZIP SHA-256 is <code class="digest">{ZIP_SHA256}</code>. Compare the complete hash, not a prefix. A mismatch means the file is not the documented package; do not launch it.</p>'
            + '<ol start="3"><li>Extract the entire ZIP into a normal folder. Keep the executable, launcher and resources in their relative locations.</li><li>Double-click <code>Black-Engine-Project-Horizon.exe</code> or <code>Play Project Horizon.cmd</code>. Vulkan is the default.</li><li>For the Direct3D 12 route, open PowerShell in the extracted folder and use the explicit launcher argument:</li></ol>'
            + code_block(d3d12_cmd)
            + '<p class="muted">Use your normal OS trust and security procedures. Do not disable antivirus, driver checks or Windows security protections to make a development preview run.</p>')
        + section("Requirements and compatibility",
            table(("Target", "What is supported"), [
                ("Windows 10/11 x64", "Portable preview and primary native graphics targets: compatible Vulkan driver (default) or Direct3D 12-capable GPU."),
                ("Memory / graphics power", "No comprehensive minimum RAM, VRAM or hardware performance guarantee has been established. The published package’s asset preflight was CPU-only."),
                ("Linux", "Portable CPU/headless tools and separately tested software Vulkan research probes. No production native Linux GPU release."),
                ("Browsers", "Experimental WebGL 1/2 and WebGPU RHI sample scenes; not the downloadable Horizon world or native editor."),
                ("macOS / Android / iOS", "Native graphics renderer not qualified or implemented in the current preview."),
            ])
            + buttons(link("getting-started.html", "Source build and editor guide"), link(DOCS + "PLATFORM_BUILD.md", "Full platform build documentation")))
        + section("What was actually verified",
            cards([
                ("IDENTITY", "Exact file inventory", "The 120-member archive and hashes were verified. The extracted engine passed <code>--verify-horizon-assets</code> with exit 0 without opening a graphics device."),
                ("PROVENANCE", "Executable attestation", "The release executable is tied to source d234696 and a verified GitHub build attestation; the independently checksummed world ZIP is not itself covered by that executable attestation."),
                ("EVIDENCE BOUNDARY", "Not fresh GPU qualification", "The earlier Horizon v63 gallery shows genuine Windows Vulkan renders. The separately published December 25 executable was not run on a GPU during release preparation."),
            ])
            + f'<p>Engine executable SHA-256 (from the release evidence): <code class="digest">{ENGINE_SHA256}</code>.</p>'
            + buttons(link(DOCS + "PUBLIC_PREVIEW.md#availability-and-verification", "Exact release evidence"), link("ci.html", "Current public CI"), link("horizon.html", "Explore Mountain Base")))
    )


GALLERY_FIGURES = (
    ("ridgeline.jpg", "Wide view of the Horizon outpost and steep mountains under authored cumulus clouds", "Ridgeline and outpost", "Terrain scale, baked cloud backdrop, forest placement and the mountain station."),
    ("valley.jpg", "The outpost at the bottom of a pine-studded valley", "Wide valley", "The terrain and outpost in the broader mountain landscape."),
    ("approach.jpg", "Ground-level view of entrance stairs, windows and exterior supplies", "South entrance", "Small props, steps and a ground-level approach to the station."),
    ("cumulus.jpg", "Low view through pine branches toward a mast and cloud bank", "Pines and cumulus", "Foreground vegetation, distant mountain silhouettes and the authored sky."),
    ("roof.jpg", "High view over the mountain-base roof with solar panels and steep slopes", "Rooftop solar", "Geometry layers, material surfaces, exposed equipment and mountain-valley detail."),
    ("service.jpg", "Closer view of side facade, conduit and utility equipment", "Service exterior", "The station’s external utility equipment and material detail."),
    ("operations.jpg", "Native Black Engine interior of operations floor with windows, wall display and workstations", "Operations room", "Physically based material response, windows, props and room-level lighting."),
    ("equipment.jpg", "Rolling equipment cart and field-operations display", "Field equipment", "Interior prop composition and the station’s field-operations facilities."),
    ("workstations.jpg", "Desks, monitors and window light inside the operations room", "Workstation detail", "Furniture, monitors and interior lighting."),
    ("lookout-desk.jpg", "Small two-monitor desk near a doorway to the valley", "Lookout desk", "The interior/exterior boundary and workstation details."),
    ("crew.jpg", "Bunks and a window looking onto the pines", "Crew quarters", "A lived-in room overlooking the terrain."),
    ("storage.jpg", "Lockers, shelves and supply cases in the utility room", "Equipment storage", "Interior organization, repeated assets and material variation."),
)


def horizon_body() -> str:
    gallery = '<div class="gallery">' + "".join(
        f'<figure><a href="assets/{name}"><img src="assets/{name}" alt="{escape(alt, quote=True)}" width="1920" height="1080" loading="lazy"></a>'
        f'<figcaption><strong>{title}</strong><br>{detail}</figcaption></figure>'
        for name, alt, title, detail in GALLERY_FIGURES
    ) + "</div>"
    return (
        section("An authored world, not a concept image",
            '<p>Project Horizon is a playable mountain outpost used to exercise Black Engine’s real-time renderer and world assets: steep ridges, forests, roof equipment, operations interiors and crew quarters. '
            'These captures are from the actual Windows Vulkan renderer, not Blender, AI-generated concept art or screenshots from another engine.</p>'
            '<p class="muted">Captured December 20, 2026 from the v63 scene at source revision <code>7c9e41d</code>, 1920 × 1080. The authored cumulus sky is a configurable baked backdrop; this does not demonstrate live cloud-volume simulation.</p>'
            + '<figure class="gallery-video"><video controls preload="none" playsinline poster="assets/ridgeline.jpg" width="1280" height="720" style="display:block;width:100%;height:auto;border-radius:8px"><source src="assets/mountain-base-gallery.mp4" type="video/mp4">Your browser does not support embedded video.</video><figcaption>27-second silent montage of the same original stills (720p, 24 fps). Not live gameplay footage or a fresh GPU qualification of the released executable.</figcaption></figure>'
            + gallery
            + buttons(link(GALLERY, "Download all 12 full-resolution renders", True), link(MONTAGE, "Download silent gallery montage"), link(DOCS + "PROJECT_HORIZON_GALLERY.md", "Full gallery and capture evidence")))
        + section("Walk through the mountain base",
            table(("Control", "Action"), [
                ("W / A / S / D", "Move through the world."),
                ("Right mouse button", "Hold to look around."),
                ("Shift", "Sprint."),
                ("Space", "Jump."),
                ("R", "Reset."),
                ("Close window", "Exit the preview."),
            ])
            + buttons(link(ZIP, "Download the playable scene", True), link("download.html", "Installation, checksums and hardware scope")))
        + section("Two different scene identities",
            cards([
                ("RELEASE · DECEMBER 25", "151 authored entities", "104 GLB models in the published portable world, with the player and real-time native renderer. The released package <strong>predates</strong> the current editor."),
                ("SOURCE · DECEMBER 29", "3,420 editable authored objects", "The native source editor separates independently manipulable props, scenery and vegetation. The full fixture contains 3,492 entities including the 72 player rig pieces."),
                ("EDITOR · SOURCE BUILD", "Author your own scene state", "The current source editor supports hierarchy, real 3D transform handles, local portable projects and staged saves. Build from source and supply the authorized demo assets to open Mountain Base."),
            ])
            + '<p class="notice">Use the image gallery and downloadable preview as historical release evidence. Do not infer the new source editor or its 3,492-entity fixture was shipped in the December 25 binary.</p>'
            + buttons(link("editor.html", "Native editor details", True), link("getting-started.html", "Build and save a first project"), link(DOCS + "BLACK_ENGINE_EDITOR.md", "Current source editor evidence")))
        + section("What to look for technically",
            cards([
                ("GEOMETRY", "Terrain and world assets", "Black-Mesh research covers clustered static geometry, LOD, streaming and independent ownership. This specific scene illustrates assets; it is not a general geometry-performance benchmark."),
                ("LIGHTING", "Physical materials and authored sky", "Black-Horizon includes PBR, HDR, clustered lighting, atmosphere, shadow and experimental GI work. Horizon’s backdrop uses an authored configurable sky."),
                ("TRANSPARENCY", "Known limitations remain visible", "Directional shadow observations, terrain / vegetation LOD differences and native editor selection issues remain publicly tracked; published gallery images are not evidence that every defect is resolved."),
            ])
            + buttons(link("geometry.html", "Explore interactive 3D geometry lab"), link("index.html#issues", "View the public issue towers"), link(DOCS + "PROJECT_HORIZON_FINDINGS.md", "Technical scene findings")))
    )


def getting_started_body() -> str:
    command = """
git clone https://github.com/kiacoder/black-engine.git
cd black-engine
cmake -S . -B build
cmake --build build --config Release --target black_engine horizon_baked_sky_contract_tests --parallel 3
ctest --test-dir build -C Release -R "^horizon_baked_sky_contract$" --output-on-failure --no-tests=error
"""
    vulkan_override = 'cmake -S . -B build "-DBLACK_ENGINE_VULKAN_HEADERS=C:/path/to/include"'
    strictly_native = 'cmake -S . -B build -DBLACK_ENGINE_REQUIRE_NATIVE_GRAPHICS=ON'
    run_editor = r'.\run-project-horizon-cumulus.cmd d3d12 --editor'
    cpu_check = r'.\build\Release\black_engine.exe --verify-editor'
    return (
        section("Decide which path you need",
            cards([
                ("PLAY", "No build required", "Download the documented Windows ZIP if you only want to explore Mountain Base. It does not contain the new source editor."),
                ("AUTHOR", "Build the native editor", "Use a current Windows source build for the hierarchy, gizmos and portable project system. Horizon’s complete world assets must also be present locally to open that scene."),
                ("RESEARCH", "Portable CPU or browser", "Use the platform guide for CPU/headless Linux work and separate experimental WebGL/WebGPU samples. Neither is the native Windows authoring environment."),
            ])
            + buttons(link("download.html", "Get the playable preview"), link(DOCS + "PLATFORM_BUILD.md", "Platform build guide")))
        + section("1. Build on Windows x64",
            '<p>Install Visual Studio with Desktop development with C++, a Windows SDK, CMake 3.25+ and Vulkan SDK headers. Use an x64 Developer PowerShell and a normal writable project directory you control. The commands below are the documented native source route:</p>'
            + code_block(command)
            + '<p>If Vulkan headers are not found, configure with their actual installed include directory:</p>'
            + code_block(vulkan_override)
            + '<p>For a build that must contain native graphics, use the explicit configuration guard below. It rejects non-Windows or CPU-only builds rather than silently giving you a different target.</p>'
            + code_block(strictly_native)
            + '<p class="muted">The source tree does not contain the complete redistributed Project Horizon world. Supply the authorized world files in the documented relative layout to use the Horizon source launcher, or use the standalone portable release to play.</p>')
        + section("2. Open the source editor",
            '<p>With a current Windows source build, press F2 in the running native application or use <code>black_engine.exe --editor</code>. From a checkout that already contains the authorized demo assets, launch Mountain Base on the Direct3D 12 backend using:</p>'
            + code_block(run_editor)
            + '<p>The same launcher without the <code>d3d12</code> argument chooses Vulkan. The source-only editor maintains an independent free-fly camera; look for selected entities in the Outliner and their world transforms in Details. The portable release download will not open this current editor.</p>'
            + table(("Editor input", "Action"), [
                ("Hold RMB + WASD / Q / E", "Free-fly editor camera; mouse wheel while looking changes fly speed."),
                ("Left click / Ctrl or Shift + click", "Select an entity or a group of live entities."),
                ("Q / W / E / R", "Selection / Translate / Rotate / Scale."),
                ("X / F", "Cycle transform space / focus selection."),
                ("Ctrl+Z / Ctrl+Y", "Undo / redo an editor transaction."),
                ("Ctrl+D / Delete", "Duplicate / delete selected entities."),
                ("Ctrl+,", "Persistent editor preferences."),
                ("Ctrl+S / Ctrl+Shift+S / Ctrl+O", "Save current / Save As / Open."),
            ])
            + buttons(link("editor.html", "Full editor overview"), link(DOCS + "BLACK_ENGINE_EDITOR.md", "Native authoring and controls")))
        + section("3. Make and reopen a first project",
            '<ol><li>Start from a supported native scene. Choose one ordinary static prop in the viewport or Outliner.</li>'
            '<li>Use W to move it a small amount. Check the Details values, then use undo and redo to verify the transaction behaves as expected.</li>'
            '<li>Choose <strong>File &gt; Save As</strong> and save a separate <code>.beproject</code> file. For a standalone scene, V5 is the normal portable format.</li>'
            '<li>Use Ctrl+O to open the saved project after completion. Confirm selection, entity count and transforms agree. Keep the original demo assets unchanged.</li>'
            '<li>When a managed project is needed, use <strong>Tools &gt; Manage Project Scenes</strong>. It supports up to 32 named levels with project-local IDs and a selected startup level.</li>'
            '<li>Managed V7 shares aligned chunks between levels. <strong>File &gt; Save Semantic Project As (V8)</strong> chooses opt-in semantic fragment storage. No global asset UUID or cryptographic authenticity claim is made.</li>'
            '<li>Use normal Save for authored changes and File &gt; Recovery Snapshots for independent recovery copies. A recovered project opens as unsaved; verify it and choose a new Save As path deliberately.</li></ol>'
            '<p class="notice">Save/open/recovery and level activation use staged background CPU jobs in current source. A capture represents its own revision: edits made after capture remain dirty. Stale open results are discarded; final renderer/UI publication and close-confirmation save remain synchronous.</p>'
            + buttons(link("editor.html", "Project formats / recovery"), link(DOCS + "PUBLIC_BENCHMARKS.md", "Scoped project storage measurements")))
        + section("4. Verify before diagnosing",
            '<p>For a default Visual Studio multi-config build, the bounded CPU-only native editor verification probe can be run from the checkout as:</p>'
            + code_block(cpu_check)
            + '<p>This checks supported editor behavior without claiming a GPU rendering pass. Read the actual process exit status. For different CMake generators, use the corresponding executable output location.</p>'
            + table(("Symptom", "First check"), [
                ("Native executable not built", "Check the selected generator, x64 compiler/Windows SDK, configure/build result and the output path. Do not substitute a CPU target for a failed native build."),
                ("Vulkan headers unavailable", "Verify SDK headers and configure with the real include directory override shown above."),
                ("Mountain Base missing", "A source-only clone does not include the full world. Use the complete authorized world layout from the Project Horizon guide or play the released portable ZIP."),
                ("Old package has no new editor", "Expected: the December 25 release predates the current source editor. Rebuild current source for authoring."),
                ("Scene load/save refused", "Check file format, bounds and available space; preserve the original. Inspect the reported error rather than renaming or rewriting an incompatible format."),
                ("Rendering/capability differences", "Record backend, GPU and driver: physical hardware, WARP/software Vulkan, CPU and browser sample results are independent test scopes."),
            ])
            + buttons(link("contribute.html", "Report a reproducible problem"), link("ci.html", "Public CI status"), link(DOCS + "KNOWN_FAILURES.md", "Known limitations")))
    )


def roadmap_body() -> str:
    return (
        section("Where the project stands",
            '<p>Black Engine is a development preview with the declared engine version 0.1.0. Date-stamped prereleases, demo scene versions, file format revisions and engine versions are separate identities. '
            'The following goals are derived from the December 29 source checkpoint, the public current-status document, the next engineering checkpoint and proposed v1 acceptance gates. They are work areas, not timed release promises.</p>'
            + cards([
                ("IMPLEMENTED · SCOPED", "Native project authoring", "Independent objects, hierarchy, 3D transform tools, V5 standalone projects, V7/V8 managed projects, asset browsing, separate recovery snapshots and background CPU document staging."),
                ("IMPLEMENTED · SCOPED", "Essential asset profile", "Native GLB, glTF, FBX, OBJ and MTL supported import/runtime profiles; wider full-format conformance, arbitrary asset authoring and production interchange gates remain separate."),
                ("IMPLEMENTED · SCOPED", "Primary RHI", "Documented Windows Vulkan and D3D12 native regression evidence, bounded software GPU and CPU reference tests. This is not exhaustive cross-device qualification."),
                ("EXPERIMENTAL", "Portable and browser paths", "Linux CPU/headless and software Vulkan surface probes; experimental WebGL 1/2 and WebGPU sample rendering. Native desktop parity is unqualified."),
            ])
            + buttons(link(DOCS + "CURRENT_STATUS.md", "Current implementation status"), link("index.html#issues", "Public issue register"), link("ci.html", "Revision-specific CI")))
        + section("Current engineering focus",
            '<p class="muted">The tracked priorities come from <a href="' + DOCS + 'NEXT.md">NEXT.md</a>. Work can proceed independently; this is not a fixed sequence or promised delivery schedule.</p>'
            + cards([
                ("01 · CORRECTNESS", "Renderer and core reliability", "Reproduce and attribute confirmed GPU/core findings with targeted native regressions. Keep the historical intermittent D3D12 teardown cause open until supported by evidence; preserve existing CPU/GPU paths."),
                ("02 · AUTHORING", "Editor robustness and file workflow", "Resolve complex geometry selection-outline artifacts; qualify physical-GPU interaction, capture-time conflicts, active-user autosave, arbitrary asset import/cook, project asset identities and GPU streaming."),
                ("03 · PLATFORM", "Independent platform gates", "Keep Windows primary routes qualified on documented hardware. Validate native Linux X11/Wayland and physical adapter behavior before advertising production Linux graphics. Browser experiments need independent input, memory and payload gates."),
                ("04 · INTERCHANGE", "Broader semantic coverage", "Extend supported profiles for source-to-cooked assets and safe runtime workflows. Verify exact units, axes, material channels, animation, cooked restart and source-free packaging; do not mark every vendor extension as supported."),
                ("05 · RESEARCH", "Measure real costs", "BVG V58 residual masks and tail latency remain a scoped follow-up. Measure end-to-end UI/disk latency independently of isolated CPU encode/decode results; preserve actual failure/skip evidence."),
                ("06 · AGENT WORKFLOW", "Future native engine MCP", "Design the engine-specific MCP after editor APIs and command transactions stabilize. This is a future design effort, not a current full-control feature."),
            ]))
        + section("Proposed v1 acceptance gates",
            '<p>A narrow, evidence-led release scope is more useful than a large unchecked feature list. The public gate document describes these proposed smallest reviewable deliverables:</p>'
            + table(("Gate", "Acceptance evidence"), [
                ("1 · Import and edit", "Three neutral assets in one editable test scene; verify units, axes, pivots, bounds and material channels; matched camera/weather visual comparison; undo/redo and invalid-edit rejection."),
                ("2 · Save, reopen, cook, package", "Restart from saved data, prove shared stable asset identities across rename, refuse corrupt/missing inputs while keeping previous bundle, run package from an empty directory without authoring checkout or Blender."),
                ("3 · Diagnosability", "Graph dump and aliasing-off reference; compare images through resize and frames in flight; separate compile, upload, waits and misses; measure p95/p99, adapter and peak memory."),
                ("4 · Independent advertised targets", "Windows Vulkan/D3D12 startup, first pixel and resize; production Linux and web qualification require separate scoped results. No native desktop parity from browser sample tests."),
            ])
            + '<p class="notice">A 5-million-line count, giant worlds, every research proposal, generative art services, render farms and Nanite/Lumen-class parity are not release gates. No scheduled production release date is promised.</p>'
            + buttons(link(DOCS + "BLACK_ENGINE_V1_RELEASE_GATES.md", "Full v1 gate document"), link(DOCS + "BLACK_ENGINE_MASTER_ROADMAP.md", "Master engineering roadmap"), link(DOCS + "BLACK_ASSET_PIPELINE_ROADMAP.md", "Asset roadmap")))
        + section("How progress is counted",
            '<p>The public issue register distinguishes reported observations, confirmed defects, feature gaps, local-only verification, pending evidence and published fixes. Earlier counts describe their dated checkpoints. '
            'An unchanged count or a higher count is not necessarily a regression; reconciling new reports can identify additional work.</p>'
            '<p>Performance records include their exact workload and scope: a CPU encoding comparison, a software-GPU readback and native GPU frame timing are different measurements. '
            'A skipped hardware test is not a pass. Review the current result and its exact revision before sharing a claim.</p>'
            + buttons(link("index.html#benchmarks", "Measured progress"), link(DOCS + "PUBLIC_BENCHMARKS.md", "Benchmark methods and limitations"), link("contribute.html", "Contribute evidence")))
    )


def contribute_body() -> str:
    report = """
Title: brief reproducible defect
Source commit or release:
OS / version:
CPU, GPU and driver:
Backend (Vulkan / D3D12 / software / CPU / Web sample):
Resolution, settings, asset or scene:
Steps to reproduce:
Expected result:
Actual result:
Reproduces how often:
Tests / evidence / relevant redacted screenshots:
Known limitations or skipped checks:
"""
    perf = """
Commit before / after:
Adapter + driver, OS, CPU and GPU:
Workload, resolution and render settings:
Warmup and sample count:
Metric (ms, p95/p99, bytes, draw / query counts):
Correctness comparison (reference image, pixels, hash or oracle):
Runs / variance / known limits:
"""
    return (
        section("Start with the right public channel",
            '<p>Black Engine welcomes reproducible reports and feedback. A formal contribution program has not opened yet. Discuss substantial code changes with maintainers before starting a pull request; do not assume a proposed patch is accepted.</p>'
            + cards([
                ("BUGS", "GitHub Issues", "Use for reproducible defects with exact source/release, environment and minimal reproduction. Search the existing issue register first."),
                ("QUESTIONS", "GitHub Discussions", "Use for setup help, preview feedback and design proposals. Keep suggestions distinct from already implemented or verified features."),
                ("SENSITIVE REPORTS", "Private vulnerability reporting", "Do not post sensitive vulnerability material in public Issues or Discussions. Use GitHub’s private vulnerability reporting or an existing trusted private channel if the form is unavailable."),
            ])
            + buttons(link(REPO + "/issues", "Browse issues", True), link(REPO + "/discussions", "Open discussions"), link(REPO + "/security/advisories/new", "Private vulnerability report"), link(REPO + "/blob/main/.github/CONTRIBUTING.md", "Contribution guide")))
        + section("Report a defect other people can reproduce",
            '<p>Record the exact backend, adapter/driver and commit or public release. For a rendering regression, compare matched camera, resolution, settings and scene, and include before/after screenshots if available. '
            'For authoring problems, use a small neutral fixture or an accurately described scene; state whether the initial file is a V5 standalone project or managed V7/V8.</p>'
            + code_block(report)
            + '<p class="muted">Only share evidence you are allowed to publish. Do not attach private logs, credentials, personal information, unredacted crash dumps, unauthorized world assets or sensitive proof material. A focused reproduction in a shareable fixture is often more useful than a full machine dump.</p>'
            + buttons(link("index.html#issues", "Search the public issue towers"), link(REPO + "/issues/new/choose", "Open a public issue")))
        + section("Report a performance improvement honestly",
            '<p>Many Black Engine measurements are small controlled experiments. Include hardware, resolution, settings, test scope and timing definition. '
            'Show whether the reference and candidate use the same scene and produce equivalent output; keep CPU encoding, disk I/O, software-GPU verification and physical frame timing separate.</p>'
            + code_block(perf)
            + '<p>Preserve the previous result and the actual failure or skip reason. A skipped graphics step must never be reported as a successful graphics run.</p>'
            + buttons(link(DOCS + "PUBLIC_BENCHMARKS.md", "Existing benchmark records"), link("ci.html", "Revision-specific workflow results")))
        + section("Before proposing a code change",
            '<ol><li>Discuss significant design changes with the maintainer; agree the affected interface and acceptance test first.</li>'
            '<li>Use a focused change and preserve the existing supported behavior. Keep backend capability differences explicit; do not widen platform claims by silently dropping a feature.</li>'
            '<li>Build and run the relevant scoped regression tests. For shared code, preserve Windows and Linux CPU contracts; for Black-Mesh changes, include scoped CPU correctness and modern-backend validation.</li>'
            '<li>For renderer changes, use matched-settings evidence and the documented RHI contract. Include failures, skips and unavailable hardware, not just successful output.</li>'
            '<li>Review your diff, test receipts, assets and screenshots for private data and licensing. Make commit/PR metadata and the exact evidence easy to inspect.</li></ol>'
            + buttons(link(REPO + "/blob/main/.github/PULL_REQUEST_TEMPLATE.md", "Pull request template"), link(DOCS + "RHI_CONTRACT.md", "RHI contract"), link(DOCS + "PLATFORM_BUILD.md", "Build/test instructions"), link(REPO + "/blob/main/CODE_OF_CONDUCT.md", "Code of conduct")))
        + section("Licensing and reuse",
            cards([
                ("ORIGINAL SOFTWARE", "0BSD", "Original Black Engine software is available under the BSD Zero Clause License, permitting personal and commercial use, modification and redistribution without mandatory attribution or source publication."),
                ("THIRD-PARTY WORK", "Separate terms", "Dependencies, assets, fonts, research papers, slides and screenshots remain under their own terms. Repository visibility does not grant 0BSD rights to third-party material."),
                ("YOUR OWN WORK", "Asset responsibility", "The engine license does not set licensing terms for games, animations, videos or other work you create. Use assets you are entitled to use and distribute; branding/logos are outside the original software license."),
            ])
            + '<p>Project Horizon’s release includes an authorized world asset inventory and notices; that does not make every world asset 0BSD or establish production readiness. See the licensing scope and package documentation.</p>'
            + buttons(link(REPO + "/blob/main/LICENSE", "Read the 0BSD license"), link(DOCS + "LICENSING.md", "Licensing scope"), link(REPO + "/blob/main/ACCESSIBILITY.md", "Accessibility statement"), link(REPO + "/blob/main/.github/SECURITY.md", "Security policy")))
    )


PAGES = (
    ("download", "download.html", "Distribution / 01", "Download Black Engine", "Choose the released Windows world or build the current open-source engine. Exact package identity, verification, installation and supported platform limits.", download_body),
    ("horizon", "horizon.html", "Showcase / 02", "Project Horizon · Mountain Base", "Explore an actual rendered mountain outpost. Dated Vulkan captures, playable release controls, technical scope, and how the newer native source editor differs.", horizon_body),
    ("getting_started", "getting-started.html", "Learning / 03", "Build, open, and edit your first project", "A practical start for the Windows source build: prerequisites, exact build commands, real editor controls, portable scene files and common problems.", getting_started_body),
    ("roadmap", "roadmap.html", "Engineering / 04", "Roadmap and release gates", "What is implemented for a scoped profile, what is under qualification, and which concrete acceptance criteria govern future claims. No invented schedule.", roadmap_body),
    ("contribute", "contribute.html", "Community / 05", "Contribute with evidence", "Help improve Black Engine with clear reports, matched test evidence, reviewable code changes and responsible public sharing.", contribute_body),
)


def write_discover_pages(output_dir: Path) -> None:
    """Publish only the five explicit, static public detail pages."""
    from render_public_site_pages import detail_page
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=True)
    for key, filename, eyebrow, heading, intro, build_body in PAGES:
        page = detail_page(key, eyebrow, heading, intro, build_body())
        (output_dir / filename).write_text(page, encoding="utf-8")
    print(f"Rendered {len(PAGES)} public discovery pages")


def self_test() -> None:
    from tempfile import TemporaryDirectory
    from html.parser import HTMLParser

    class Links(HTMLParser):
        def __init__(self):
            super().__init__()
            self.hrefs: list[str] = []
            self.images: list[str] = []
            self.video: list[dict] = []

        def handle_starttag(self, tag, attrs):
            values = dict(attrs)
            if tag == "a" and "href" in values:
                self.hrefs.append(values["href"])
            if tag == "img" and "src" in values:
                self.images.append(values["src"])
            if tag == "video":
                self.video.append(values)

    assert len(PAGES) == 5 and len({key for key, *_ in PAGES}) == 5
    with TemporaryDirectory(prefix="black-engine-discover-test-") as root:
        output = Path(root)
        write_discover_pages(output)
        assert sorted(p.name for p in output.iterdir()) == sorted(row[1] for row in PAGES)
        for key, filename, _, heading, _, builder in PAGES:
            body = builder()
            page = (output / filename).read_text(encoding="utf-8")
            parser = Links()
            parser.feed(page)
            assert body in page and heading in page, filename
            assert body.count("<h2>") >= 4 and len(body) >= 3000, filename
            assert parser.hrefs and not any("file://" in url or "javascript:" in url for url in parser.hrefs), filename
            if key == "horizon":
                gallery_paths = {"assets/" + name for name, *_ in GALLERY_FIGURES}
                assert len(gallery_paths) == 12 and gallery_paths.issubset(parser.images)
                assert len(parser.video) == 1 and parser.video[0].get("preload") == "none"
        download = download_body()
        assert ZIP_SHA256 in download and ENGINE_SHA256 in download and "201,440,726" in download
        assert ZIP in download and CHECKSUMS in download and "not run on a GPU" in download
        horizon = horizon_body()
        assert "3,420" in horizon and "3,492" in horizon and "151" in horizon and GALLERY in horizon and MONTAGE in horizon
        start = getting_started_body()
        assert "cmake -S . -B build" in start and "--verify-editor" in start and ".beproject" in start
        roadmap = roadmap_body()
        assert "no scheduled" in roadmap.lower() and "3D" in roadmap and "acceptance" in roadmap.lower()
        contribute = contribute_body()
        assert "0BSD" in contribute and "/security/advisories/new" in contribute and "A formal contribution program has not opened yet" in contribute
    print("Public discovery self-test passed: five detailed public pages")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--output-dir", type=Path)
    args = parser.parse_args()
    if args.self_test:
        self_test()
    elif args.output_dir is not None:
        write_discover_pages(args.output_dir)
    else:
        parser.error("Use --self-test or --output-dir")
