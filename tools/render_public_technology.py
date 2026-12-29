"""Public Black Engine technology reference pages.

Source links are pinned to the December 29 integrated engine checkpoint. The
diagrams are explanatory, not traces, measurements, or claims of backend parity.
These pages contain only public source and evidence; no downloads or API calls
are performed during generation.
"""
from __future__ import annotations

import html
from html.parser import HTMLParser
from pathlib import Path
import tempfile

from render_public_site_pages import detail_page

REPO = "https://github.com/kiacoder/black-engine"
CHECKPOINT = "7ce321b08d30212896625385e3f2ca55a156bd92"
TREE = f"{REPO}/blob/{CHECKPOINT}/"
RELEASE = f"{REPO}/releases/tag/project-horizon-mountain-base-dev-20261225"
DOWNLOAD = f"{REPO}/releases/download/project-horizon-mountain-base-dev-20261225/"
ROOT = Path(__file__).resolve().parents[1]
PAGES = (
    ("architecture", "architecture.html"),
    ("black_mesh", "black-mesh.html"),
    ("black_horizon", "black-horizon.html"),
    ("platforms", "platforms.html"),
    ("projects", "projects.html"),
)


def esc(value: str) -> str:
    return html.escape(value, quote=True)


def src(path: str, title: str) -> str:
    """Use a pinned Git blob link to an existing public tracked document."""
    if not (ROOT / path).is_file():
        raise ValueError(f"Technology reference does not exist: {path}")
    return f'<a href="{TREE}{esc(path)}">{esc(title)}</a>'


def docs(path: str, title: str) -> str:
    return src("docs/" + path, title)


def table(headers: tuple[str, ...], rows: tuple[tuple[str, ...], ...]) -> str:
    """Cell bodies are first-party static HTML assembled in this module."""
    assert all(len(row) == len(headers) for row in rows)
    heading = "".join(f'<th scope="col">{esc(item)}</th>' for item in headers)
    body = "".join("<tr>" + "".join(f'<td>{cell}</td>' for cell in row) + "</tr>" for row in rows)
    return ('<div class="table-wrap" style="overflow-x:auto"><table><thead><tr>'
            + heading + "</tr></thead><tbody>" + body + "</tbody></table></div>")


def diagram(key: str, title: str, caption: str, steps: tuple[tuple[str, str], ...]) -> str:
    """Accessible conceptual pipeline figure with a responsive vertical layout."""
    width = 560
    height = 40 + len(steps) * 86
    items: list[str] = []
    for i, (name, note) in enumerate(steps):
        y = 16 + i * 86
        items.append(f'<rect x="28" y="{y}" width="504" height="62" rx="8" fill="#152938" stroke="#527c90"/>'
                     f'<text x="48" y="{y + 23}" font-size="16" font-weight="650" fill="#e1f3fc">{esc(name)}</text>'
                     f'<text x="48" y="{y + 44}" font-size="12.5" fill="#b9d1e0">{esc(note)}</text>')
        if i != len(steps) - 1:
            items.append(f'<path d="M280 {y+62} V{y+78} l-5 -6 m5 6 l5 -6" fill="none" stroke="#76e2ec" stroke-width="2"/>')
    return (f'<figure style="max-width:560px;margin:1.5rem auto"><svg xmlns="http://www.w3.org/2000/svg"'
            f' viewBox="0 0 {width} {height}" width="100%" role="img" aria-labelledby="{key}-title {key}-desc">'
            f'<title id="{key}-title">{esc(title)}</title><desc id="{key}-desc">{esc(caption)}</desc>'
            f'<rect width="{width}" height="{height}" rx="16" fill="#09151e"/>'
            + "".join(items) + f'</svg><figcaption>{esc(caption)}</figcaption></figure>')


def architecture() -> str:
    body = f"""
<section>
<h2>One authoritative scene, multiple consumers</h2>
<p>Black Engine is an independently developed C++23 game engine and real-time renderer. The native application owns a Scene containing world-space mesh instances, authored lights and environment state. Entity handles use a slot index and generation, so deleting and recycling an entity cannot silently make an old handle valid again. Shared immutable MeshData and material owners let many objects reuse geometry without coupling their transforms.</p>
<p>The editor works with the same authoritative Scene and a separate hierarchy/history representation. Renderer-side revisions and observation caches help decide what changes need reconciliation; a transform edit should not cause an unnecessary rebuild of static geometry. The source editor supports transactional structural batches and generation-safe history; it is not a distributable runtime plugin system or a complete authoring suite.</p>
{diagram("arch", "Conceptual engine data path", "Conceptual responsibilities, not an exact capture of the renderer's pass order.", (
    ("Asset import and cooked data", "Supported format profiles → normalized mesh, material, animation"),
    ("Scene and editor transactions", "Generation-safe objects, transforms, lights and weather"),
    ("Geometry and lighting systems", "Black-Mesh visibility / LOD; Black-Horizon shading"),
    ("Renderer and FrameGraph", "Resources, declared passes, barriers and execution"),
    ("RHI backend and presentation", "Native D3D12 / Vulkan or capability-limited alternatives"),
))}
<p>Start in {src("engine/scene.h", "Scene and EntityHandle")}, {src("engine/renderer.h", "Renderer")}, and {src("engine/renderer_views.h", "device / Horizon views")}. These references are pinned to the December 29 integrated source checkpoint.</p>
</section>
<section>
<h2>Subsystem responsibilities and boundaries</h2>
{table(("Subsystem", "What it owns", "Evidence / implementation"), (
    ("Scene, editor, assets", "Object identity, transform and authoring data; source/cooked mesh material catalog. Native editor and portable project transactions.", src("engine/scene.h", "Scene API") + " · " + docs("BLACK_ENGINE_EDITOR.md", "Editor proof")),
    ("Black-Mesh", "Cluster bounds and hierarchy, LOD, culling, streaming page residency and indirect draw arguments on qualified native paths.", '<a href="black-mesh.html">Geometry architecture</a> · '+src("engine/black_mesh_asset.h","Asset payload")),
    ("Black-Horizon", "Physically based materials, HDR, lighting, atmosphere, shadow work, layered weather contracts and experimental GI.", '<a href="black-horizon.html">Lighting architecture</a> · '+src("engine/black_horizon.h","Lighting API")),
    ("FrameGraph", "Pass declarations and resource usage compilation, dependency/transition checks, optional-pass policy, and execution.", src("engine/frame_graph.h","FrameGraph API")+" · "+docs("FRAME_GRAPH_CONTRACT.md","Contract")),
    ("RHI", "Backend-independent typed capabilities and resource/command lifetime contracts. Each graphics API implements a bounded scope.", src("engine/rhi/rhi_device.h","IDevice")+" · "+docs("RHI_CONTRACT.md","RHI contract")),
    ("2D and physics", "CPU sprite/tile paths, collision and fixed-step deterministic simulation/reference tooling; qualification varies by feature.", docs("2d/physics2d.md","2D physics")+" · "+docs("3d/crate_lab.md","3D Crate Lab")),
))}
</section>
<section>
<h2>Scheduling, ownership and CPU/GPU verification</h2>
<p>The FrameGraph validates required producers and dependencies before execution. Disabled optional passes do not initialize outputs. An explicitly optional read-only pass can acknowledge a skip under its documented eligibility rules, while its compiled barriers still run. Resource aliases and lifetimes must not be hidden by high-level scheduling. A compiled graph and an actual GPU execution are separately testable.</p>
<p>CPU paths are not synonymous with rendering parity: they are useful for deterministic math, geometry building, format validation, lighting/reference oracles and test coverage; native GPU work still requires compatible APIs and devices. D3D12 WARP and Mesa Lavapipe produce software graphics evidence, not measurements of physical GPU performance. Browser samples expose their own capabilities rather than claiming native feature parity.</p>
<p>Read {docs("FRAME_GRAPH_CONTRACT.md","the scheduling contract")}, {docs("BLACK_ENGINE_BEP002_FRAME_GRAPH_CACHE.md","frame graph caching experiment")}, {docs("MASTER_PLAN.md","the engineering and dependency plan")}, and <a href="platforms.html">the platform qualification matrix</a>.</p>
</section>
<section>
<h2>Authoring and capture workflow</h2>
<ol>
<li>Use a supported import profile or a compatible portable .beproject catalog. Keep source geometry separate from instances, and retain known material/texture dependencies.</li>
<li>Make bounded scene edits through the native editor; actual static geometry remains attached to independently editable instances.</li>
<li>Save to portable projects: V5 single-scene, V7 managed multi-scene, or explicitly selected V8 semantic storage. Background work stages CPU data; revision-checked publication stays on the UI thread.</li>
<li>Render through the chosen backend. Check the specific device and feature contract; use capture tests, CPU oracles and explicit failure traces when qualifying changes.</li>
</ol>
<p><a href="editor.html">Native editor guide</a> · <a href="projects.html">Project format internals</a> · {docs("PUBLIC_BENCHMARKS.md","Measured benchmark records")} · <a href="ci.html">Revision-specific CI</a>.</p>
</section>
"""
    return detail_page("architecture", "Engine design / source architecture", "From assets to pixels",
                       "Inspect the actual responsibilities of Black Engine's scene model, renderer, geometry and lighting systems, frame graph and graphics backend. All diagrams are conceptual source maps, not performance or parity claims.", body)


def black_mesh() -> str:
    body = f"""
<section>
<h2>What is virtualized geometry?</h2>
<p>Black-Mesh is Black Engine's virtual-geometry subsystem. Instead of treating every mesh instance as an independent full-resolution geometry allocation, its supported paths organize source triangles into clusters with bounds, simplify geometry into hierarchical coarse representations, choose suitable levels of detail, and build a bounded resident working set for drawing. How much work moves from CPU to GPU depends on the selected renderer path and backend capabilities.</p>
{diagram("mesh", "Black-Mesh conceptual asset and draw pipeline", "Conceptual pipeline for supported paths; CPU preparation and capability-checked GPU work are both involved.", (
    ("Mesh data and cooking", "Mesh streams, material identity, source-triangle tracking"),
    ("Clusters and hierarchy", "Cluster bounds, parent representations and geometric error"),
    ("LOD / visibility selection", "View-dependent demand, culling and HZB-based tests"),
    ("Page residency / streaming", "CPU and GPU budgets; protected active working set"),
    ("Indirect draw batches", "Resident cluster IDs and qualified draw arguments"),
))}
<p>This site has an <a href="geometry.html">interactive browser geometry laboratory</a> to explore clustered tiles and LOD. That exhibit is an independently written educational WebGL illustration; it is not executing Black-Mesh.</p>
</section>
<section>
<h2>Read the implementation</h2>
{table(("Stage", "Implemented concern", "Pinned source"), (
    ("Cluster preparation", "Build and track bounded clusters, vertex/index data and source-triangle IDs; retain bounds for later visibility and selection.", src("engine/black_mesh_clusters.h","Cluster interface")+" · "+src("engine/black_mesh_asset.h","BSX Black-Mesh layout")),
    ("LOD hierarchy", "Build parent representations and progressively coarser geometry; local and cumulative geometric errors travel with node bounds.", src("engine/black_mesh_lod_hierarchy.h","LOD hierarchy")+" · "+src("engine/black_mesh_geometric_error.h","Error evaluation")),
    ("Visibility", "Cull and select clusters using bounded CPU/GPU paths; hierarchical depth-buffer evidence is distinct from general production occlusion guarantees.", src("engine/black_mesh_culling.h","Culling")+" · "+src("engine/black_mesh_hzb_gpu.h","GPU HZB")),
    ("Streaming", "Request and prefetch checked pages, maintain CPU/GPU budgets and protect the exact active page set from speculative eviction.", src("engine/black_mesh_streaming_runtime.h","Streaming runtime")+" · "+src("engine/black_mesh_page_residency.h","Residency")),
    ("GPU records", "Build resident draw batches with vertex/index and optional material/skinning streams and indirect records. Reject missing residency or unsupported skinning rather than promising every path.", src("engine/black_mesh_virtual_geometry_runtime.h","Virtual geometry runtime")+" · "+src("engine/black_mesh_gpu_page_cache.h","GPU page cache")),
))}
</section>
<section>
<h2>Measured scale, precisely defined</h2>
<p><strong>10,485,760 effective source triangles</strong> in a controlled shared-static workload: 32,768 source triangles per mesh × 320 instances before selection. This is the repeated referenced triangle count, not the number of unique triangles in memory, the visible triangle count, frame FPS, or proof of arbitrary production-world scale.</p>
<p>The December 26 eight-influence asset path added CPU clustering/QEM/BSX/streamed GPU deformation evidence with per-actor LOD/culling and independent shared-ownership generation reuse. A bounded software Direct3D 12 WARP Legacy flat-color comparison recorded 24 paired frames and 221,184 exact pixels across ordinary LBS, inverse-transpose LBS and DQS. This does not qualify streamed native Horizon PBR on physical GPUs or arbitrary animated assets.</p>
<p>The December 28 transform/refit changes in <a href="{REPO}/pull/5">PR #5</a> preserve complete initial vertex data and change only positions during refits while keeping attributes. The selected regression produced bit-exact results; the isolated transform microbenchmark was near parity/noisy, so no renderer-wide speedup is claimed.</p>
<p>{docs("BLACK_ENGINE_BEP003_GEOMETRY_BENCHMARK.md","BEP-003 benchmark methodology")} · {docs("BLACK_ENGINE_BEP008_SHARED_INSTANCE_GEOMETRY.md","Shared instance geometry")} · {docs("BLACK_ASSET_INTERCHANGE_ENGINEERING_LESSONS.md","Animation and interchange evidence")} · {docs("PUBLIC_BENCHMARKS.md","Current benchmark register")}.</p>
</section>
<section>
<h2>What is not established yet?</h2>
<ul>
<li>Unique-geometry scalability and general streamed PBR for arbitrary production meshes are distinct acceptance gates.</li>
<li>A synthetic workload, bounded WARP proof, or a compiled GPU path is not a physical-driver or gameplay performance measurement.</li>
<li>Black-Mesh is not claimed to be equivalent to or superior to Unreal Nanite. Meaningful comparisons require the same geometry, camera, image criterion, device and timing procedure.</li>
<li>Platform-specific and experimental backend capabilities do not imply automatic support for every draw, resource layout, or material path.</li>
</ul>
<p>Review the {docs("KNOWN_FAILURES.md","documented limits")}, {docs("PUBLIC_ISSUES.md","public issue register")} and {docs("BLACK_ENGINE_V1_RELEASE_GATES.md","release gates")} before broader claims.</p>
</section>
"""
    return detail_page("black_mesh", "Rendering subsystem / geometry", "Black-Mesh virtualized geometry",
                       "Clusters, hierarchical simplification, visibility, residency and indirect submission, with explicit CPU and GPU scope. Includes pinned source references and the precise boundaries of the shared-geometry workload.", body)


def black_horizon() -> str:
    body = f"""
<section>
<h2>Lighting architecture</h2>
<p>Black-Horizon is the engine's lighting and atmosphere subsystem: physically based material evaluation, HDR scene lighting, local lights, a sun/shadow system, atmospheric scattering, bounded weather composition and experimental global illumination. An authored Scene owns lighting, atmosphere and weather state; the renderer consumes validated data with the selected RHI's supported resource and shader layout.</p>
{diagram("horizon", "Conceptual lighting and presentation", "Conceptual signal flow; actual passes, resources and dependencies are defined by the qualified renderer and FrameGraph configuration.", (
    ("Authored Scene", "Geometry, material values, sun, local lights and weather"),
    ("Visibility and shadow work", "Directional shadow pages, local shadows, light clusters"),
    ("HDR material/shading inputs", "GGX/PBR, texture color spaces, normal and light evaluation"),
    ("Atmosphere / weather / GI", "Configured sky, fog and cloud models; experimental GI"),
    ("Tone map and presentation", "HDR output mapped to the supported display path"),
))}
<p>Start with {src("engine/black_horizon.h","lighting contract")}, {src("engine/black_horizon_material.h","material representation")} and {src("engine/black_horizon_clustered_lighting.h","clustered lighting")}.</p>
</section>
<section>
<h2>Lighting features and scope</h2>
{table(("Feature", "Implementation and distinction", "Source"), (
    ("Physically based materials", "Supported native GGX/PBR material and texture profiles; linear/sRGB handling, HDR resources and tone mapping are qualified in bounded fixtures. Full arbitrary material authoring/format support is open.", src("engine/black_horizon_textured_pbr.h","Textured PBR")+" · "+src("engine/black_horizon_rgbe.h","RGBE decode")),
    ("Direct and clustered local lights", "Authored local-light data is validated and packed for qualified native processing. The recent CPU change adds exact early-outs for zero-energy / black-light cases.", src("engine/black_horizon_clustered_lighting.h","Light clustering")+" · "+src("engine/scene.h","Scene lights")),
    ("Directional/local shadows", "Directional shadow-page and local-shadow systems use explicit caster and resource contracts. Project Horizon demonstrated first-frame matrix reuse; individual shadow artifacts remain reported.", src("engine/black_horizon_shadow_pages.h","Directional pages")+" · "+src("engine/black_horizon_local_shadow.h","Local shadows")),
    ("Fog, clouds, atmosphere", "Backend-independent validation/parameters, analytic exponential fog, cloud layer placement and density/lighting inputs. Current native cloud editing does not imply a general multi-layer renderer.", src("engine/black_horizon_weather.h","Weather")+" · "+src("engine/black_horizon_atmosphere.h","Atmosphere")),
    ("Global illumination", "Experimental GI scene/probe and region-oriented reference/runtime research. Evidence is dated and bounded; no full production Lumen-equivalence claim.", src("engine/black_horizon_gi_scene.h","GI scene")+" · "+src("engine/black_horizon_gi_reference.h","GI reference")),
))}
</section>
<section>
<h2>The sky you see in Project Horizon</h2>
<p>The December 20 public gallery used the v63 mountain base with an authored, configurable baked cumulus backdrop. It is not a live general volumetric-cloud benchmark or evidence of arbitrary cloud density authoring. The baked sky layer replaces the original atmosphere background draw in the HDR scene pass; the scene can still supply atmosphere inputs to geometry. More varied forms are authored and rebaked using the documented toolchain.</p>
<p>{docs("PROJECT_HORIZON_CUMULUS_SKY.md","Sky asset, controls and shader guide")} · {docs("PROJECT_HORIZON_GALLERY.md","12 genuine Windows Vulkan captures")} · {docs("FRAME_GRAPH_CONTRACT.md","FrameGraph sky integration boundary")}.</p>
</section>
<section>
<h2>Recent controlled optimization evidence</h2>
{table(("Experiment","Result","What it means"),(
    ("Cloud density, CPU","Approximately 6–9% faster, nonempty cases; 25–35% faster for tested sparse empty masks.","Bit-exact tested outputs. Invariant lattice/weights and empty masks, not measured frame FPS."),
    ("Analytic fog, CPU","17.52 → 12.26 ms in one run of 300,000 evaluations.","Stable segment integration and ground-crossing handling, with exact structured outputs and separate randomized reference checks."),
    ("Native directional shadow trace","14,672 draws; 566 matrix writes; 14,107 recorded reuses.","One local RTX 4060 native D3D12 Project Horizon first frame on December 29. Counters do not establish an FPS improvement."),
))}
<p>Cloud/fog changes merged in <a href="{REPO}/pull/5">PR #5</a>, verified in CPU tests and scoped qualification. The new scene APIs for cloud layer replacement, placement and density/lighting parameter editing use validated transactional operations; current single-active-cloud rendering limitations remain.</p>
<p>{docs("PUBLIC_BENCHMARKS.md","Public benchmark evidence")} · {docs("PUBLIC_ISSUES.md","Reported renderer and shadow issues")} · {docs("KNOWN_FAILURES.md","Known scope and failures")}.</p>
</section>
"""
    return detail_page("black_horizon", "Rendering subsystem / lighting", "Black-Horizon real-time lighting",
                       "Understand Black Engine's physically based shading, HDR, shadow, weather and atmosphere layers. See build-specific visual and microbenchmark evidence without substituting a demo image for full graphics qualification.", body)


def platforms() -> str:
    body = f"""
<section>
<h2>Current platform qualification matrix</h2>
<p>Black Engine is a Windows-native-first C++23 development preview. Backend support is a capability contract rather than a single checkbox: compiling a target, running deterministic CPU checks, executing a software-graphics probe and qualifying actual physical GPU rendering are separate outcomes.</p>
{table(("Target", "Verified scope", "Not claimed"), (
    ("Windows x64 / Direct3D 12", "Primary native device, scene renderer and source editor. Physical-device fixtures, software WARP checks, and native editor tests are documented separately.", "Production-wide content, drivers, visual parity, full-tool accessibility or crash/power-cut qualification."),
    ("Windows x64 / Vulkan", "Primary native graphics path with real device/framebuffer and CPU regressions. December 20 gallery captured with this backend.", "A fresh GPU pass of the exact December 25 release, or all new editor interactions."),
    ("Linux / CPU and software Vulkan", "CPU/headless and selected software Vulkan surface/compute probes; GCC and Clang scopes. Lavapipe and SwiftShader evidence is explicitly software.", "Production native physical-GPU renderer or full Windows editor equivalence."),
    ("WebGL 1 / WebGL 2", "Experimental RHI samples, reduced layout/feature contracts. Actual hosted browser sample proof in documented SDKs.", "Complete native scene renderer, PBR and virtual geometry parity."),
    ("WebGPU", "Experimental indexed preview, matrix instancing, bounded compute/indirect and sampled texture paths with exact local adapter proof on tested artifacts.", "General native WebGPU feature parity, arbitrary material layouts, or hosted GPU graphics where adapters are absent."),
    ("Legacy D3D9 / D3D11 / OpenGL", "Reduced-scope compatibility paths, subject to backend capability checks.", "Equal feature and performance scope with D3D12/Vulkan."),
    ("macOS / ARM64 / other systems", "Selected portable CPU build/test coverage on documented architecture jobs; see actual CI.", "Qualified native graphics renderer on macOS, iOS or Android."),
))}
<p>{docs("RHI_CONTRACT.md","Detailed RHI contract")} · {docs("BLACK_ENGINE_LINUX_CAPABILITY_STATUS.md","Linux capability status")} · {docs("PLATFORM_BUILD.md","Build and test instructions")} · <a href="ci.html">Public CI by revision</a>.</p>
</section>
<section>
<h2>RHI: explicit capabilities, not vague parity</h2>
{diagram("plat", "Capability-gated backend flow", "Supported renderer features are negotiated against the selected backend; a separate CPU reference or fallback proves only its own scope.", (
    ("Select a target", "Platform, graphics API, compatible runtime / driver"),
    ("Initialize backend and query capabilities", "Resource layouts and operation support are explicit"),
    ("Choose a supported path", "Native primary or capability-limited preview"),
    ("Run exact correctness checks", "CPU, physical graphics and software graphics distinguished"),
))}
<p>The backend-agnostic interface in {src("engine/rhi/rhi_device.h","rhi_device.h")} defines resource/command contracts. D3D12 and Vulkan implementations retain their own synchronization and ownership semantics. For browser paths, a qualified optional feature does not imply that broad native flags such as SupportsCompute or SupportsIndirectDraw have been enabled. A fallback is not a lie about unsupported capability: it must be documented and tested.</p>
</section>
<section>
<h2>Browser proof in more detail</h2>
<p>Both Emscripten 4.0.9 and 7.0.0 compile tested preview targets. Earlier exact-artifact local WebGPU checks verified matrix instancing with nonzero offsets, a renderer transform ring, bounded compute/storage and indirect dispatch/draw, aligned GPU copies and asynchronous readback, and sampled RGBA8 and sRGB mip paths. An actual GPU adapter proof is required for these assertions. Hosted steps without a GPU adapter record a skipped/not-run graphics result; they are not counted as graphics passes.</p>
<p>The textured preview's explicit UV stream and fixed linear sampler have their own bounded proof. Instanced textured layouts, arbitrary material layouts, GPU-generated draw counts, synchronous readback and broad general native resource transitions remain distinct work. See the latest {docs("RHI_CONTRACT.md","RHI preview contract")} and {docs("PLATFORM_BUILD.md","browser build/replay procedure")}.</p>
</section>
<section>
<h2>Software graphics and portable CPU labs</h2>
<p>Microsoft WARP is a CPU software Direct3D 12 device. Mesa Lavapipe and SwiftShader are independent software graphics implementations used for selected Vulkan proofs. Explicit selection matters: a test requesting a software adapter should not silently fall back to physical hardware. Likewise, software-renderer correctness is useful for CI without a physical GPU but says nothing by itself about graphics-driver reliability or RTX frame timing.</p>
<p>Selected cross-architecture CPU jobs and CPU sanitizer/coverage gates help catch portability and ownership defects; ARM64/macOS CPU execution does not constitute a native rendering target. Check the <a href="ci.html">actual workflow status</a> rather than treating the presence of a job definition as a successful run.</p>
</section>
<section>
<h2>Getting started on Windows</h2>
<p>For the published Mountain Base preview, use Windows 10/11 x64 with a compatible Vulkan driver (default) or Direct3D 12-capable GPU. For source work, install Visual Studio C++ desktop tools, Windows SDK, CMake 3.25+ and Vulkan SDK headers; follow the {docs("PLATFORM_BUILD.md","build guide")} and exact scope notes. The public source checkout does not contain the complete redistributed demo world.</p>
<p><a href="{RELEASE}">Published preview release</a> · <a href="editor.html">Native editor from source</a> · {docs("PUBLIC_ISSUES.md","Open platform and backend issues")}.</p>
</section>
"""
    return detail_page("platforms", "Engineering / platform support", "Cross-platform support, with honest boundaries",
                       "Compare native Windows graphics, portable CPU targets, software rendering and experimental browser paths. Understand which results measure correctness, and which hardware or feature combinations are still unqualified.", body)


def projects() -> str:
    body = f"""
<section>
<h2>Project Horizon: Mountain Base</h2>
<p>Project Horizon is the featured original playable preview: a mountain outpost with steep ridges, pines, rooftop solar arrays, interiors and an authored cumulus backdrop. The 12 public 1920 × 1080 stills are real Windows Vulkan framebuffer captures of the December 20 v63 scene. The 27-second silent montage assembles those stills; it is not live gameplay footage or a qualification of a newer executable.</p>
<figure><img src="assets/ridgeline.jpg" width="1920" height="1080" alt="Project Horizon mountain station beneath the cumulus sky, backed by a steep ridge" loading="lazy" decoding="async" style="width:100%;height:auto;border-radius:12px"><figcaption>Actual Project Horizon v63 Windows Vulkan capture, December 20, 2026.</figcaption></figure>
<p><a href="{DOWNLOAD}black-engine-project-horizon-mountain-base-windows-x64.zip">Download the published Windows x64 preview (201.44 MB ZIP)</a> · <a href="{DOWNLOAD}SHA256SUMS-Project-Horizon-20261225.txt">SHA-256 checksums</a> · <a href="{RELEASE}">Release details</a> · {docs("PROJECT_HORIZON_GALLERY.md","Full gallery")}.</p>
<p>Extract the entire ZIP and run the supplied executable/launcher. WASD moves, Shift sprints, Space jumps, hold right mouse button to look, R resets. The published package is the earlier December 25 playable preview; it contains the engine and redistributable demo world, not the later source editor.</p>
{table(("Identity","Contents","Evidence"),(
    ("Published playable preview","151 authored entities / 104 GLB models; 20,498,944-byte executable; 201,440,726-byte ZIP.","Exact archive checksum, executable provenance and extracted CPU asset preflight."),
    ("Latest integrated source editor fixture","3,420 authored objects; 3,492 including 72 existing player parts; 3,415 embedded source records and 119 materials in the CPU project fixture.","Native/editor/WARP and CPU asset fixture scopes. Not a new released playable ZIP."),
    ("December 29 merged Windows verification build","21,340,672-byte local Release executable.","11/11 scoped CTests and native editor, WARP and asset preflight; not the downloadable December 25 executable."),
))}
</section>
<section>
<h2>Portable authored projects: .beproject</h2>
<p>Portable editor projects embed the compatible scene assets, environment data and document metadata rather than depending on the original project folder. Catalog source IDs and scene IDs are local to the file/project. The format is evolving; it is not an arbitrary DCC importer or globally addressed asset database.</p>
{table(("Format","Storage approach","Use"),(
    (".bescene","Reference document, with compatible original source catalog required.","Reference-only workflows; embedded portable assets require .beproject."),
    ("V1–V4","Earlier self-contained, chunked and indexed versions remain readable.","Compatibility and explicit upgrade on supported Save paths."),
    ("V5","Named semantic catalog; independently checked compressed chunks and bounded directory reads.","Current default standalone scene format; mesh/material/texture browser."),
    ("V6","Managed manifest with independent scene snapshots.","Earlier multi-scene storage, readable and upgradable."),
    ("V7","Project-wide exact aligned chunk reuse across managed scenes.","Ordinary current managed-project format; maximum 32 named scenes."),
    ("V8","Semantic fragments aligned to logical mesh/material/texture records; exact byte comparisons determine reuse.","Explicit Save Semantic Project As (V8); optimized incremental save where verified backing permits."),
))}
{diagram("project", "Background safe project save", "Conceptual CPU save path. File storage is atomically replaced in full; publication is revision-guarded and remains on the UI thread.", (
    ("Capture live editor state", "Immutable scene/catalog/metadata snapshot and revision stamp"),
    ("Prepare / encode on worker", "Checked semantic directories, fragments and exact reuse"),
    ("Atomic file write", "Bounded content; conflict guard and full-file replacement"),
    ("Publish on UI thread", "Record saved state; later live edits remain unsaved"),
))}
<p>Managed opens check outer storage, then lazily activate the selected startup scene; deferred inactive scenes are not reconstructed until required. Background open or level switch refuses stale results instead of replacing a changed scene. Recovery snapshots are independent, and recovery opens as unsaved. Final renderer/upload and UI refresh remain synchronous.</p>
</section>
<section>
<h2>Storage and encode evidence</h2>
{table(("Fixture","Measured result","Scope"),(
    ("Standalone V5 full Horizon","455,443,562 logical bytes → 206,834,727 stored bytes.","Single in-memory CPU scene fixture, 419/435 chunks compressed; exact document/source validation."),
    ("V7 two lighting variants","413,669,872 V6 → 206,307,420 V7 bytes (50.13% smaller).","870 references, 410 unique exact chunks; both original scene snapshots reconstructed."),
    ("V8 two shifted-metadata variants","412,250,040 V7 → 197,392,013 V8 bytes (52.12% smaller).","16,530 references, 3,989 unique semantic fragments; exact reconstruction."),
    ("One V8 metadata edit","22,694.9 ms full rebuild → 3,220.05 ms incremental (7.05x).","Latest merged-source in-memory CPU encode, editor open; 3,986 old fragments reused, three new; byte-identical result."),
    ("V8 selected startup activation","14,647.9 ms eager → 5,199 ms lazy (2.82x).","Latest merged-source in-memory CPU measurement; inactive archives deferred; not end-to-end UI or GPU load latency."),
))}
<p>These fixture ratios are not general compression, disk-write throughput or gameplay FPS claims. A prior full-project unchanged V5 save reused all 435 chunks but did not make that run faster. See {docs("PUBLIC_BENCHMARKS.md","exact scoped benchmark records")} and {docs("BLACK_ENGINE_EDITOR.md","editor and format implementation")}. File integrity digests detect accidental corruption, not authenticity. Arbitrary foreign-format cooking, global IDs and continuous-active autosave guarantees remain open.</p>
</section>
<section>
<h2>Build your own authored scene</h2>
<p>The source editor provides hierarchy and individually editable static objects, 3D transform handles, materials, search, optional tags, preferences and undo/redo. Use File &gt; Save As, Tools &gt; Manage Project Scenes, the asset browser, and File &gt; Recovery Snapshots for portable work. For a new asset format, distinguish the engine's supported import/cook profile from full file-format conformance.</p>
<p><a href="editor.html">Start with the native level editor</a> · {docs("BLACK_ENGINE_EDITOR.md","Full editor controls")} · {docs("BLACK_ASSET_PIPELINE_ROADMAP.md","Asset pipeline roadmap")} · {docs("BLACK_ASSET_SCENE_INTERCHANGE_PRODUCTION_GATES.md","Interchange qualification gates")}.</p>
</section>
<section>
<h2>Explore the smaller engineering labs</h2>
<p>In addition to Project Horizon, the public repository documents bounded 2D and physics work, including CPU sprite/tile rendering, deterministic replay and the separate 3D Crate Lab reference physics experiments. These provide smaller, reproducible tests without representing the full renderer or engine release.</p>
<p>{docs("2d/physics2d.md","2D physics and deterministic simulation")} · {docs("3d/crate_lab.md","3D Crate Lab")} · {docs("PUBLIC_PREVIEW.md","Public release scope and verification")}.</p>
</section>
"""
    return detail_page("projects", "Projects / reference scenes and persistence", "Project Horizon and portable project files",
                       "Explore the actual mountain-base scene and understand the compatible project formats built by the native editor. Published demo content and the newer source authoring workflow are documented separately.", body)


RENDERERS = {
    "architecture": architecture, "black_mesh": black_mesh,
    "black_horizon": black_horizon, "platforms": platforms, "projects": projects,
}


def write_technology_pages(output_dir: Path) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    for key, filename in PAGES:
        (output_dir / filename).write_text(RENDERERS[key](), encoding="utf-8")


class _StructureCheck(HTMLParser):
    def __init__(self) -> None:
        super().__init__()
        self.h1 = 0
        self.h2 = 0
        self.tables = 0
        self.hrefs: list[str] = []

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        data = dict(attrs)
        if tag == "h1":
            self.h1 += 1
        if tag == "h2":
            self.h2 += 1
        if tag == "table":
            self.tables += 1
        if tag == "a" and data.get("href"):
            self.hrefs.append(str(data["href"]))
        if tag == "script":
            assert "src" not in data, "No external scripts in the technology pages"


def self_test() -> None:
    required = {
        "architecture": ("Generation-safe objects", "FrameGraph", "software graphics"),
        "black_mesh": ("10,485,760", "virtualized geometry", "Black-Mesh"),
        "black_horizon": ("17.52", "HDR", "14,107"),
        "platforms": ("D3D12", "WARP", "Emscripten 4.0.9"),
        "projects": ("197,392,013", "21,340,672", ".beproject"),
    }
    with tempfile.TemporaryDirectory() as folder:
        destination = Path(folder)
        write_technology_pages(destination)
        assert sorted(p.name for p in destination.glob("*.html")) == sorted(n for _, n in PAGES)
        for key, filename in PAGES:
            page = (destination / filename).read_text(encoding="utf-8")
            check = _StructureCheck()
            check.feed(page)
            assert check.h1 == 1, (key, check.h1)
            assert check.h2 >= 4 and check.tables >= 1, key
            assert len([href for href in check.hrefs if href.startswith(TREE)]) >= 5, key
            assert f"https://kiacoder.github.io/black-engine/{filename}" in page, key
            assert all(marker in page for marker in required[key]), key
            assert len(page.encode("utf-8")) < 100_000, key
    print("Technology pages self-test passed: 5 pages.")


if __name__ == "__main__":
    self_test()
