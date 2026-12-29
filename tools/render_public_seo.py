"""Static metadata and crawlable editor documentation for the public Pages site.

The site uses only first-party public data. No analytics, cookies, Search Console
credentials, fabricated ratings, search-ranking claims or external scripts.
"""
from __future__ import annotations

import html
import json
from pathlib import Path
import shutil
import xml.etree.ElementTree as ET

BASE = "https://kiacoder.github.io/black-engine/"
REPO = "https://github.com/kiacoder/black-engine"
IMAGE = BASE + "assets/ridgeline.jpg"
IMAGE_ALT = "Actual Project Horizon Mountain Base render from Black Engine on Windows Vulkan"
LOGO = BASE + "assets/black-engine-logo.svg"
PAGE_INFO = {
    "home": ("", "Black Engine | Open-source C++23 game engine and real-time renderer",
             "Explore Black Engine, an independent open-source C++23 game engine with native Vulkan and Direct3D 12, virtual geometry, PBR, Project Horizon and a level editor."),
    "editor": ("editor.html", "Black Engine level editor | 3D scene authoring and .beproject format",
               "Discover Black Engine's native Windows level editor: 3D gizmos, hierarchy, portable projects, semantic deduplication, background save and recovery."),
    "geometry": ("geometry.html", "Interactive 3D geometry lab | Black Engine",
                 "Explore an original interactive WebGL illustration of terrain mesh resolution and geometry clusters. Educational visualization, not an engine benchmark."),
    'architecture': ('architecture.html', 'Black Engine architecture | Native game engine systems',
             'Explore the C++23 engine architecture, CPU ownership, frame graphs, rendering, asset pipelines and qualification boundaries.'),
    'black_mesh': ('black-mesh.html', 'Black Mesh | Virtual geometry, LOD and streaming',
             "Learn about Black Engine's clustered geometry, hierarchical LOD, streaming budgets, culling and controlled geometry evidence."),
    'black_horizon': ('black-horizon.html', 'Black Horizon | Real-time lighting, atmospheres and shadows',
             'Explore physically based shading, shadows, atmospheric and cloud rendering, and documented experimental GI scope.'),
    'platforms': ('platforms.html', 'Black Engine platforms | Vulkan, Direct3D and browser support',
             'Compare native, software graphics, CPU and experimental browser backend qualification for Black Engine.'),
    'projects': ('projects.html', 'Black Engine project formats | .beproject V5, V7 and V8',
             'Understand portable archives, embedded assets, semantic storage, managed levels, incremental saves and recovery.'),
    'download': ('download.html', 'Download Black Engine | Project Horizon Windows preview',
             'Get the published Project Horizon playable preview, checksum and source-build instructions; learn the tested platform scope.'),
    'horizon': ('horizon.html', 'Project Horizon Mountain Base | Black Engine showcase',
             'Explore genuine Black Engine Mountain Base gallery captures, playable preview, environment, controls and version distinctions.'),
    'getting_started': ('getting-started.html', 'Get started with Black Engine | Build, play and author',
             'Follow the native source build, launch the editor, navigate the scene and save a first portable project.'),
    'roadmap': ('roadmap.html', 'Black Engine development roadmap | Current priorities',
             'Read the implemented and planned engine features, remaining validation gates and development directions without invented delivery dates.'),
    'contribute': ('contribute.html', 'Contribute to Black Engine | Open-source development',
             'Find the repository, license, contribution and test evidence workflow, and public issue reporting guidance.'),
    'benchmarks': ('benchmarks.html', 'Black Engine benchmark evidence | Measured performance and size',
             'Review scoped CPU, software graphics, project storage and geometry measurements with clear workloads, comparisons and qualifications.'),
    'issues': ('issues.html', 'Black Engine public issues | Interactive engineering bug towers',
             'Browse public engineering issues, feature gaps, local fixes and verified published repairs by subsystem, severity and status.'),
    'directory': ('site-map.html', 'Explore Black Engine | Website directory',
             'Find Black Engine technology, downloads, editor, project formats, benchmarks, public issue tracker, roadmap and contributor resources.'),
    "ci": ("ci.html", "Black Engine public CI | Build, test and qualification status",
           "Check current public Black Engine GitHub Actions workflow results by commit, including CPU, software graphics and browser build qualification."),
}


def esc(value: str) -> str:
    return html.escape(value, quote=True)


def software_source() -> dict:
    return {
        "@type": "SoftwareSourceCode",
        "@id": BASE + "#engine",
        "name": "Black Engine",
        "description": "Open-source C++23 game engine and real-time renderer, development preview.",
        "codeRepository": REPO,
        "url": BASE,
        "programmingLanguage": "C++23",
        "runtimePlatform": "Windows; experimental browser and Linux CPU/headless paths",
        "license": REPO + "/blob/main/LICENSE",
        "version": "0.1.0",
        "image": IMAGE,
    }


def seo_head(page: str = "home") -> str:
    path, title, description = PAGE_INFO[page]
    url = BASE + path
    website = {"@type": "WebSite", "@id": BASE + "#website", "name": "Black Engine", "url": BASE}
    webpage = {
        "@type": "WebPage", "@id": url + "#page", "url": url, "name": title,
        "description": description, "isPartOf": {"@id": BASE + "#website"},
        "inLanguage": "en", "about": {"@id": BASE + "#engine"},
    }
    graph = {"@context": "https://schema.org", "@graph": [website, software_source(), webpage]}
    # JSON-LD is literal public metadata; escape closing-script syntax defensively.
    ld = json.dumps(graph, ensure_ascii=False, separators=(",", ":")).replace("<", "\\u003c")
    tags = [
        f"<title>{esc(title)}</title>",
        f'<meta name="description" content="{esc(description)}">',
        '<meta name="robots" content="index,follow,max-image-preview:large">',
        f'<link rel="canonical" href="{url}">',
        f'<link rel="icon" href="{LOGO}" type="image/svg+xml">',
        f'<link rel="sitemap" type="application/xml" href="{BASE}sitemap.xml">',
        '<meta name="theme-color" content="#080c12">',
        '<meta property="og:type" content="website">',
        '<meta property="og:site_name" content="Black Engine">',
        f'<meta property="og:url" content="{url}">',
        f'<meta property="og:title" content="{esc(title)}">',
        f'<meta property="og:description" content="{esc(description)}">',
        f'<meta property="og:image" content="{IMAGE}">',
        f'<meta property="og:image:alt" content="{esc(IMAGE_ALT)}">',
        '<meta property="og:image:width" content="1920">',
        '<meta property="og:image:height" content="1080">',
        '<meta name="twitter:card" content="summary_large_image">',
        f'<meta name="twitter:title" content="{esc(title)}">',
        f'<meta name="twitter:description" content="{esc(description)}">',
        f'<meta name="twitter:image" content="{IMAGE}">',
        f'<meta name="twitter:image:alt" content="{esc(IMAGE_ALT)}">',
        f'<script type="application/ld+json">{ld}</script>',
    ]
    if page == "home":
        tags.append('<link rel="preload" as="image" href="assets/ridgeline.jpg" fetchpriority="high">')
    return "\n".join(tags)


EDITOR_CSS = """
:root{color-scheme:dark;--bg:#090e15;--card:#111b26;--ink:#f1f5fa;--muted:#aab8ca;--line:#263648;--accent:#51cbff;font-family:system-ui,-apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}
*{box-sizing:border-box}body{margin:0;background:radial-gradient(ellipse at 85% 0,#173345 0,transparent 55%),var(--bg);color:var(--ink)}
a{color:var(--accent);text-underline-offset:.2em}a:focus-visible{outline:2px solid #fff;outline-offset:4px}nav,main,footer{max-width:1120px;padding:1.25rem clamp(1rem,5vw,3rem);margin:auto}nav{display:flex;flex-wrap:wrap;gap:1.25rem;align-items:center;border-bottom:1px solid var(--line)}
.brand{display:flex;align-items:center;gap:.6rem;font-weight:800;letter-spacing:.1em;color:var(--ink);text-decoration:none}.brand img{width:34px;height:34px;border-radius:4px}h1{font-size:clamp(2.4rem,7vw,5.8rem);letter-spacing:-.06em;line-height:1;margin:1.4rem 0}h2{font-size:clamp(1.7rem,4vw,2.7rem);letter-spacing:-.04em;margin:2.5rem 0 1rem}
p,li{line-height:1.65;color:var(--muted);max-width:76ch}.tag{color:var(--accent);text-transform:uppercase;letter-spacing:.15em;font-size:.8rem;font-weight:700}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,240px),1fr));gap:1rem}.card{background:linear-gradient(145deg,#172535,var(--card));border:1px solid var(--line);border-radius:1rem;padding:1.25rem}h3{margin:.2rem 0;color:var(--ink)}.card p{margin:.5rem 0 0}
figure{margin:2rem 0}figure img{display:block;width:100%;height:auto;border-radius:1rem;border:1px solid var(--line)}figcaption{font-size:.84rem;color:var(--muted);margin:.6rem 0}
table{width:100%;border-collapse:collapse}th,td{text-align:left;padding:.8rem;border-bottom:1px solid var(--line);vertical-align:top}td{color:var(--muted)}code,kbd{font-family:ui-monospace,Consolas,monospace;color:#cbe9ff}pre{padding:1rem;background:#101b27;border:1px solid var(--line);border-radius:.7rem;overflow:auto}
.btn{display:inline-block;background:var(--accent);color:#082035;text-decoration:none;padding:.75rem 1rem;border-radius:.5rem;font-weight:750;margin:.5rem .3rem .5rem 0}footer{border-top:1px solid var(--line);margin-top:3rem}
"""


def editor_page() -> str:
    from render_public_site_pages import NAV_CSS, site_navigation
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
{seo_head("editor")}<style>{EDITOR_CSS}{NAV_CSS}</style></head>
<body>{site_navigation("editor")}
<main id="main"><header><p class="tag">Native Windows authoring / Development preview</p><h1>Black Engine<br>level editor.</h1>
<p>A 3D scene editor for the independent C++23 Black Engine game engine. Select individual entities, edit transforms and materials, organize scene hierarchies, and persist authored projects using the portable <code>.beproject</code> format.</p>
<a class="btn" href="{REPO}/blob/main/docs/BLACK_ENGINE_EDITOR.md">Editor documentation</a> <a href="{REPO}/wiki/Native-Level-Editor">Read the wiki</a></header>
<figure><img src="assets/ridgeline.jpg" alt="{IMAGE_ALT}" width="1920" height="1080" decoding="async"><figcaption>Project Horizon Mountain Base, an actual engine gallery render. This image depicts the earlier public preview, not a screenshot of the current editor.</figcaption></figure>
<section><h2>Scene authoring</h2><div class="grid">
<article class="card"><h3>Transform and hierarchy</h3><p>Selection, translate/rotate/scale gizmos, numeric controls, multi-selection, named hierarchy, undo/redo and object search.</p></article>
<article class="card"><h3>Materials and viewport</h3><p>Inspect scene materials, adjust preferences, and choose supported viewport modes. Optional tags and icons organize objects without altering authored visibility.</p></article>
<article class="card"><h3>Portable assets</h3><p>Browse embedded mesh, material and texture records across managed scenes. Imported portable assets can be embedded in the project.</p></article></div></section>
<section><h2>What is a .beproject file?</h2>
<p>A versioned native project document that can embed source assets and authored scene data. Its checked directory and fragments support selective reads, exact deduplication and recovery.</p>
<table><thead><tr><th scope="col">Format</th><th scope="col">Role</th></tr></thead><tbody>
<tr><th scope="row">.bescene</th><td>Reference scene requiring its compatible source catalog.</td></tr>
<tr><th scope="row">.beproject V5</th><td>Default portable single-scene archive with named embedded assets.</td></tr>
<tr><th scope="row">V6</th><td>Earlier managed multi-scene archives, still readable.</td></tr>
<tr><th scope="row">V7</th><td>Managed projects with exact shared aligned chunks.</td></tr>
<tr><th scope="row">V8</th><td>Opt-in semantic storage and incremental encoding; verified exact fragments despite shifted scene metadata.</td></tr>
</tbody></table>
<p>Manual save, background recovery and project open use isolated CPU work before editor-thread publication. Atomic full-file replacement and exact prior-byte guards protect the original file. GPU upload and final UI publication are separate.</p>
<a href="./#benchmarks">See measured project compression and encoding benchmarks</a></section>
<section><h2>Getting started from source</h2><p>The native editor is newer than the December 25 downloadable preview. Follow the build instructions and supply the authorized demo assets before opening Horizon:</p>
<pre><code>git clone {REPO}.git
cd black-engine
cmake -S . -B build
cmake --build build --config Release --target black_engine
run-project-horizon-cumulus.cmd d3d12 --editor</code></pre>
<p>Press <kbd>F2</kbd> in a running engine to open the editor. Hold the right mouse button with WASD/QE to navigate, Q/W/E/R to select tools, and Ctrl+S to save.</p>
<p><a href="{REPO}/blob/main/docs/PLATFORM_BUILD.md">Full platform build guide</a> · <a href="{REPO}/releases">Published playable previews</a></p></section>
<section><h2>Evidence and remaining work</h2><p>Black Engine is in development. Native CPU, Windows software graphics and separate physical hardware evidence are reported with explicit scope. General asset import/cook, production GPU streaming, platform parity and some editor selection-outline artifacts remain open. No production-readiness claim follows from a controlled test.</p><a href="./#issues">Browse public issue towers</a> · <a href="ci.html">Check workflow qualification</a></section>
</main><footer><a href="./">Black Engine showcase</a> · <a href="sitemap.xml">Sitemap</a> · <a href="{REPO}">Source repository</a> · Open-source development preview</footer></body></html>"""


def sitemap() -> str:
    # A GitHub Pages project lives below /black-engine/. Do not pretend a
    # subdirectory robots.txt controls the entire github.io origin.
    locs = "".join(f"<url><loc>{BASE}{info[0]}</loc></url>" for info in PAGE_INFO.values())
    return '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">' + locs + "</urlset>\n"


def write_seo_files(output_dir: Path, root: Path) -> None:
    output_dir.mkdir(parents=True, exist_ok=True)
    assets = output_dir / "assets"
    assets.mkdir(exist_ok=True)
    # Copy only the exact existing approved logo. The gallery asset is
    # already copied by build_showcase; no new remote assets are fetched.
    shutil.copyfile(root / "design" / "logos" / "black-engine-logo.svg", assets / "black-engine-logo.svg")
    (output_dir / "sitemap.xml").write_text(sitemap(), encoding="utf-8")
    (output_dir / "editor.html").write_text(editor_page(), encoding="utf-8")
    # Optional plain-text navigation for AI readers; not a search-ranking
    # signal, indexing directive or claim that any crawler will consume it.
    guide = (
        "# Black Engine\n\n"
        "> Independent open-source C++23 game engine and real-time renderer (development preview). "
        "Native Vulkan/D3D12, virtual geometry, PBR and Windows editor. "
        "Qualification is scoped; not production-ready.\n\n"
        "## Documentation and public evidence\n"
        f"- [Official showcase]({BASE})\n"
        f"- [All site pages]({BASE}site-map.html)\n"
        f"- [Native editor and project formats]({BASE}editor.html)\n"
        f"- [Interactive geometry illustration]({BASE}geometry.html)\n"
        f"- [Live CI status by commit]({BASE}ci.html)\n"
        f"- [Source and README]({REPO})\n"
        f"- [Platform build guide]({REPO}/blob/main/docs/PLATFORM_BUILD.md)\n"
        f"- [Public benchmark records]({REPO}/blob/main/docs/PUBLIC_BENCHMARKS.json)\n"
        f"- [Public issue register]({REPO}/blob/main/docs/PUBLIC_ISSUES.json)\n"
    )
    (output_dir / "llms.txt").write_text(guide, encoding="utf-8")



def self_test() -> None:
    for key, info in PAGE_INFO.items():
        head = seo_head(key)
        assert head.count("<title>") == 1 and head.count('rel="canonical"') == 1
        assert f'href="{BASE}{info[0]}"' in head
        assert 'name="description"' in head and 'property="og:image"' in head
        ld = head.split('<script type="application/ld+json">', 1)[1].split("</script>", 1)[0]
        graph = json.loads(ld)["@graph"]
        assert graph[1]["codeRepository"] == REPO and graph[2]["url"] == BASE + info[0]
        assert "aggregateRating" not in ld
    ns = {"s": "http://www.sitemaps.org/schemas/sitemap/0.9"}
    assert {node.text for node in ET.fromstring(sitemap()).findall("s:url/s:loc", ns)} == {BASE + x[0] for x in PAGE_INFO.values()}
    page = editor_page()
    assert '<h1>' in page and 'href="./#issues"' in page and 'alt="' in page and "Production-ready" not in page
    assert 'sitemap.xml' in page
    print("Public SEO structure self-test passed")


if __name__ == "__main__":
    self_test()
