"""Shared navigation, page frame and index for the public Black Engine website."""
from __future__ import annotations

import html
from pathlib import Path
from html.parser import HTMLParser
from urllib.parse import urlsplit, unquote
import argparse
import xml.etree.ElementTree as ET

from render_public_seo import BASE, PAGE_INFO, REPO, seo_head

E = html.escape
GROUPS = (
    ("Technology", (("architecture", "Engine architecture"), ("black_mesh", "Black Mesh"), ("black_horizon", "Black Horizon"), ("platforms", "Platforms and RHI"), ("geometry", "Interactive 3D geometry lab"))),
    ("Create", (("getting_started", "Getting started"), ("editor", "Level editor"), ("projects", "Project file formats"), ("download", "Download and build"), ("horizon", "Project Horizon"))),
    ("Evidence", (("benchmarks", "Benchmark evidence"), ("issues", "Known issue towers"), ("ci", "CI status"), ("roadmap", "Development roadmap"), ("contribute", "Contribute"))),
)
NAV_CSS = """
.site-nav{display:flex;align-items:center;justify-content:space-between;gap:1rem;flex-wrap:wrap;width:100%;margin:0;max-width:none;padding:.9rem max(4vw,calc((100vw - 1300px)/2));background:#0b141bf5;color:#edf6fb;border-bottom:1px solid #304451;position:sticky;top:0;z-index:25;backdrop-filter:blur(14px)}
.site-brand{display:flex;align-items:center;gap:.55rem;color:#f0f9fc;text-decoration:none;font-size:.95rem;letter-spacing:.1em;font-weight:800;white-space:nowrap}.site-brand svg{width:24px;height:28px;fill:#d7fff5}
.site-links{display:flex;gap:.75rem;align-items:center;flex-wrap:wrap;color:#c5d5e0;font-size:.83rem}.site-links a{color:inherit;text-decoration:none;line-height:1.35}.site-links a:hover,.site-links a:focus-visible,.site-links a[aria-current=page]{color:#8bf5e8}.site-links details{position:relative;margin:0}.site-links summary{cursor:pointer;list-style:none;padding:.35rem .15rem;white-space:nowrap;font-weight:650}.site-links summary::-webkit-details-marker{display:none}.site-links summary::after{content:" ▾";font-size:.75em;color:#9bccd0}.site-links details[open] summary{color:#8bf5e8}.site-links .site-menu{position:absolute;top:100%;left:0;min-width:215px;width:max-content;max-width:min(280px,86vw);padding:.5rem;display:grid;gap:.25rem;background:#111e29;border:1px solid #395261;border-radius:10px;box-shadow:0 12px 30px #0007;z-index:40}.site-menu a{display:block;padding:.45rem .6rem;border-radius:5px}.site-menu a:hover,.site-menu a:focus-visible,.site-menu a[aria-current=page]{background:#233b46}
.site-links .site-download{border:1px solid #65c8c0;background:#16323a;padding:.46rem .7rem;border-radius:6px;color:#b9f4ed;font-weight:750}.site-links a:focus-visible,.site-links summary:focus-visible{outline:2px solid #e8ffff;outline-offset:3px}
@media(max-width:850px){.site-links{gap:.65rem}.site-links .site-menu{position:static;width:auto;max-width:100%;box-shadow:none;padding:.25rem;min-width:0}.site-links details[open]{flex:1 1 100%;order:5}.site-nav{position:relative;padding:.9rem 5%;gap:.6rem}}
@media(prefers-reduced-motion:reduce){.site-nav *{scroll-behavior:auto!important}}
"""
DETAIL_CSS = """
:root{color-scheme:dark;--bg:#0b1219;--panel:#17222d;--line:#354754;--text:#f2f7fa;--muted:#a9bac8;--accent:#70d7cf;--gold:#ffba72;--ink:#f2f7fa;--card:#17222d;font-family:Inter,ui-sans-serif,system-ui,-apple-system,Segoe UI,sans-serif}
*{box-sizing:border-box}html{scroll-behavior:smooth;scroll-padding-top:84px}body{margin:0;min-height:100vh;background:radial-gradient(ellipse at 82% 0,#223847 0,transparent 37rem),linear-gradient(180deg,#0b1219,#121b22);color:var(--text);line-height:1.6}
a{color:var(--accent);text-underline-offset:.2em}a:focus-visible,button:focus-visible,select:focus-visible,input:focus-visible{outline:2px solid #eafffa;outline-offset:4px}a:hover{color:#c3fff4}
.skip-link{position:fixed;left:1rem;top:1rem;z-index:99;background:white;color:#111;padding:.6rem 1rem;transform:translateY(-200%)}.skip-link:focus{transform:none}
.detail-shell{width:min(1200px,92vw);margin:0 auto;padding:clamp(2rem,4vw,4rem) 0}.detail-shell header{padding-bottom:2rem;border-bottom:1px solid var(--line);margin-bottom:2.4rem}
.detail-shell .tag,.eyebrow{font-size:.76rem;font-weight:750;letter-spacing:.15em;text-transform:uppercase;color:var(--accent)}.detail-shell header .crumbs{font-size:.78rem;color:var(--muted);margin:0 0 1.8rem}.detail-shell h1{font-size:clamp(2.8rem,6.6vw,5.8rem);line-height:.96;letter-spacing:-.055em;margin:.75rem 0 1.2rem;max-width:19ch}.detail-shell .intro{font-size:clamp(1.03rem,2vw,1.3rem);max-width:70ch;color:#bacbd6;line-height:1.6}
.detail-shell section{padding:1.6rem 0;border-top:1px solid #2a3945}.detail-shell h2{font-size:clamp(1.6rem,3.8vw,2.7rem);line-height:1.1;letter-spacing:-.035em;margin:.5rem 0 1rem}.detail-shell h3{line-height:1.25;color:var(--text);font-size:1.17rem;margin:.5rem 0}
.detail-shell p,.detail-shell li{max-width:83ch;line-height:1.65;color:var(--muted)}.detail-shell strong{color:var(--text)}.detail-shell code,kbd{font-family:ui-monospace,Consolas,monospace;color:#c6efff;overflow-wrap:anywhere}
.detail-shell pre{background:#0d1720;border:1px solid var(--line);border-radius:8px;padding:1rem;overflow:auto;line-height:1.5}.detail-shell pre code{overflow-wrap:normal}
.detail-shell table{width:100%;border-collapse:collapse;min-width:540px}.detail-shell th,.detail-shell td{text-align:left;vertical-align:top;padding:.8rem;border-bottom:1px solid var(--line)}.detail-shell th{color:#dbe8f0}.detail-shell td{color:var(--muted)}.table-wrap{overflow:auto;border:1px solid var(--line);border-radius:10px}.detail-shell table:not(.table-wrap table){display:block;overflow:auto}
.detail-shell .grid,.detail-shell .card-grid,.detail-shell .feature-grid,.detail-shell .architecture,.detail-shell .metrics,.detail-shell .gallery{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,245px),1fr));gap:1rem;margin:1.25rem 0}.detail-shell .card,.detail-shell .feature,.detail-shell .metric{background:linear-gradient(145deg,#172c38,#14202a);border:1px solid var(--line);border-radius:12px;padding:1.2rem;transition:transform .25s,border-color .25s}.detail-shell .card:hover,.detail-shell .feature:hover{transform:translateY(-3px);border-color:#6bcac0}.detail-shell .card p{margin:.5rem 0}.detail-shell .metric p{margin:0;color:#9eb8c7}.detail-shell .metric strong{display:block;font-size:clamp(1.3rem,3vw,2rem);line-height:1.15;color:var(--accent);margin:.55rem 0}.detail-shell .metric small{display:block;color:var(--muted);line-height:1.5}.detail-shell .gallery figure{margin:0}.detail-shell .buttons{display:flex;flex-wrap:wrap;gap:.45rem;margin:1rem 0}.detail-shell .ci-wrap{overflow:auto}.detail-shell .feature .n{color:var(--accent);font-size:.76rem;text-transform:uppercase;letter-spacing:.1em}
.detail-shell figure{margin:1.2rem 0}.detail-shell figure img,.detail-shell figure svg{display:block;width:100%;height:auto;border-radius:10px;border:1px solid var(--line);background:#101b25}.detail-shell figcaption{font-size:.86rem;color:var(--muted);margin-top:.45rem}.detail-shell svg{max-width:100%}.detail-shell .notice,.detail-shell .callout{border-left:3px solid var(--accent);background:#1b2933;padding:1rem;border-radius:5px;color:#c7d7e2}.detail-shell .btn,.detail-shell .button{display:inline-block;background:var(--accent);color:#08202a;text-decoration:none;padding:.7rem 1rem;border-radius:7px;font-weight:760;margin:.3rem .4rem .3rem 0}
.detail-shell .secondary,.detail-shell .muted{color:var(--muted)}.detail-footer{width:min(1200px,92vw);margin:0 auto 2rem;border-top:1px solid var(--line);padding:1.25rem 0;display:flex;flex-wrap:wrap;gap:.85rem;color:var(--muted);font-size:.87rem}
.page-index{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,260px),1fr));gap:1rem;margin:1rem 0}.page-index a{display:block;padding:1rem;border:1px solid var(--line);background:#15232c;border-radius:10px;text-decoration:none}.page-index a:hover{border-color:var(--accent);background:#1e3440}.page-index a b{color:#eaf9fa;display:block;font-size:1.03rem}.page-index a span{display:block;color:var(--muted);font-size:.84rem;margin-top:.4rem}
.site-search{padding:.75rem 1rem;width:min(34rem,100%);color:var(--text);background:#0f1b24;border:1px solid var(--line);border-radius:8px;font:inherit}.page-index [hidden]{display:none!important}
@media(max-width:850px){html{scroll-padding-top:1rem}.detail-shell{padding:2rem 0}.detail-shell header{margin-bottom:1.4rem}.detail-shell table{min-width:440px}}
@media(prefers-reduced-motion:reduce){*,*::before,*::after{animation:none!important;transition:none!important;scroll-behavior:auto!important}}
"""

LOGO = '<svg viewBox="180 140 660 740" xmlns="http://www.w3.org/2000/svg" aria-hidden="true" focusable="false"><polygon points="519,537 808,370 808,680 519,846"/><polygon points="510,177 780,329 513,482 243,330"/><polygon points="215,370 486,525 221,677 215,680"/></svg>'


def navigation_links(current: str = "home") -> str:
    def link(key, label, cls=""):
        path = PAGE_INFO[key][0] or "./"
        aria = ' aria-current="page"' if key == current else ""
        extra = f' class="{cls}"' if cls else ""
        return f'<a href="{E(path)}"{aria}{extra}>{E(label)}</a>'
    groups = []
    for label, pages in GROUPS:
        groups.append(f'<details><summary>{E(label)}</summary><div class="site-menu">{"".join(link(key, title) for key,title in pages)}</div></details>')
    return "".join(groups) + link("directory", "All pages") + link("download", "Get Black Engine", "site-download")


def site_navigation(current: str = "home") -> str:
    return f'<nav class="site-nav" aria-label="Site navigation"><a class="site-brand" href="./">{LOGO}BLACK ENGINE</a><div class="site-links">{navigation_links(current)}</div></nav>'


def detail_page(page_key: str, eyebrow: str, heading: str, intro: str, body_html: str, *, extra_css: str = "", script: str = "") -> str:
    # Body markup comes only from first-party generators and escaped public data.
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
{seo_head(page_key)}<style>{extra_css}{DETAIL_CSS}{NAV_CSS}</style></head>
<body><a class="skip-link" href="#main">Skip to content</a>{site_navigation(page_key)}
<main class="detail-shell" id="main"><header><p class="crumbs"><a href="./">Black Engine</a> / <a href="site-map.html">Explore</a> / {E(heading)}</p>
<p class="tag">{E(eyebrow)}</p><h1>{E(heading)}</h1><p class="intro">{E(intro)}</p></header>
{body_html}</main>
<footer class="detail-footer"><span>BLACK ENGINE · Open-source development preview</span><a href="./">Home</a><a href="site-map.html">All pages</a><a href="{REPO}">Source</a><a href="{REPO}/wiki">Wiki</a><a href="sitemap.xml">XML sitemap</a><a href="llms.txt">AI-readable guide</a></footer>
{"<script>" + script + "</script>" if script else ""}</body></html>"""


def directory_page() -> str:
    groups = []
    for label, pages in GROUPS:
        cards = "".join(f'<a href="{E(PAGE_INFO[key][0])}"><b>{E(title)}</b><span>{E(PAGE_INFO[key][2])}</span></a>' for key,title in pages)
        groups.append(f'<section><h2>{E(label)}</h2><div class="page-index">{cards}</div></section>')
    body = '<label>Find a page <input class="site-search" id="page-search" type="search" placeholder="Architecture, Vulkan, benchmark…"></label><p id="page-count" aria-live="polite">All pages available.</p>' + "".join(groups)
    script = """(() => {const q=document.getElementById('page-search'), count=document.getElementById('page-count'), links=[...document.querySelectorAll('.page-index a')]; if(!q)return; q.addEventListener('input',()=>{let n=0,v=q.value.trim().toLowerCase();for(const a of links){a.hidden=!!v&&!a.textContent.toLowerCase().includes(v);if(!a.hidden)n++;}count.textContent=n+' pages shown.';});})();"""
    return detail_page("directory", "Site directory", "Explore Black Engine", "Browse the engineering architecture, native editor and project formats, playable showcase, public evidence, and contribution guides. All pages are readable with JavaScript disabled.", body, script=script)


def write_site_directory(output_dir: Path) -> None:
    (output_dir / "site-map.html").write_text(directory_page(), encoding="utf-8")


class PageAudit(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.ids, self.references, self.canonicals = set(), [], []
        self.in_head = False
        self.titles = self.descriptions = self.headings = 0

    def handle_starttag(self, tag, attrs):
        values = dict(attrs)
        if tag == "head":
            self.in_head = True
        if tag == "title" and self.in_head:
            self.titles += 1
        if tag == "meta" and values.get("name") == "description" and self.in_head:
            self.descriptions += 1
        if tag == "h1":
            self.headings += 1
        if values.get("id"):
            self.ids.add(values["id"])
        if tag == "link" and values.get("rel") == "canonical":
            self.canonicals.append(values.get("href", ""))
        for attr in ("href", "src", "poster"):
            if tag in ("a", "img", "source", "video", "script", "link") and values.get(attr):
                self.references.append(values[attr])
        if tag == "img" and "alt" not in values:
            raise ValueError("Image without alt attribute")

    def handle_endtag(self, tag):
        if tag == "head":
            self.in_head = False


def validate_site(output_dir: Path) -> None:
    root = output_dir.resolve()
    expected = {key: root / (path or "index.html") for key, (path, _, _) in PAGE_INFO.items()}
    audits = {}
    for key, path in expected.items():
        page = PageAudit()
        page.feed(path.read_text(encoding="utf-8"))
        if (page.titles, page.descriptions, page.headings, page.canonicals) != (1, 1, 1, [BASE + PAGE_INFO[key][0]]):
            raise ValueError(f"{path.name}: title, description, H1 or canonical contract failed")
        audits[path] = page
    link_count = 0
    for path, audit in audits.items():
        for ref in audit.references:
            address = urlsplit(ref)
            if address.scheme or address.netloc:
                continue
            target = (path.parent / unquote(address.path)).resolve() if address.path else path
            if target.is_dir():
                target = target / "index.html"
            if not target.is_relative_to(root) or not target.is_file():
                raise ValueError(f"{path.name}: missing/escaping local target {ref}")
            if address.fragment and target in audits and unquote(address.fragment) not in audits[target].ids:
                raise ValueError(f"{path.name}: missing local anchor {ref}")
            link_count += 1
    namespace = {"s": "http://www.sitemaps.org/schemas/sitemap/0.9"}
    locs = {element.text for element in ET.parse(root / "sitemap.xml").findall("s:url/s:loc", namespace)}
    if locs != {BASE + x[0] for x in PAGE_INFO.values()}:
        raise ValueError("Sitemap does not match canonical public pages")
    if not (root / "llms.txt").is_file():
        raise ValueError("AI-readable site guide missing")
    print(f"Public site contract passed: {len(audits)} canonical pages, {link_count} local references and fragments, exact sitemap.")


def self_test() -> None:
    page = directory_page()
    assert page.count('class="page-index"') == len(GROUPS)
    for _, pages in GROUPS:
        for key, _ in pages:
            assert f'href="{PAGE_INFO[key][0]}"' in page
    assert 'aria-current="page"' in page and 'id="page-search"' in page
    assert '<h1>Explore Black Engine</h1>' in page
    print("Public site navigation and directory self-test passed")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", type=Path, help="Validate a generated complete public site")
    args = parser.parse_args()
    if args.verify:
        validate_site(args.verify)
    else:
        self_test()
