"""First-party public showcase. Render only explicitly published register fields.

Never read local audit files, logs, credentials, source or arbitrary asset paths.
"""
from __future__ import annotations

import argparse
from collections import Counter
import html
import json
from pathlib import Path
import re
import shutil

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ("ridgeline.jpg", "roof.jpg", "operations.jpg")
RELEASE = "https://github.com/kiacoder/black-engine/releases/tag/project-horizon-mountain-base-dev-20261225"
DOWNLOAD = "https://github.com/kiacoder/black-engine/releases/download/project-horizon-mountain-base-dev-20261225/black-engine-project-horizon-mountain-base-windows-x64.zip"
AREAS = ("GPU", "Core", "App", "Web", "Tests", "Docs", "Repo")
SEVERITIES = ("critical", "high", "medium", "low")
STATUS_COLORS = {"critical": "#f25c54", "high": "#f1ae57", "medium": "#8f9da8", "low": "#d3dce4"}
E = html.escape


def read_public(path: Path, keys: tuple[str, ...], limit: int):
    if not path.is_file():
        return [], "Not published"
    # Bound input before parsing. No unknown fields are rendered.
    if path.stat().st_size > 2_000_000:
        raise ValueError(f"{path.name}: public dataset exceeds maximum size")
    data = json.loads(path.read_text(encoding="utf-8-sig"))
    if isinstance(data, list):
        rows, date = data, "Date not reported"
    elif isinstance(data, dict):
        rows = next((data[k] for k in keys if k in data), [])
        date = text(data, ("updated", "date", "as_of", "asOf"), 80, "Date not reported")
    else:
        raise ValueError(f"{path.name}: expected public object or array")
    if not isinstance(rows, list) or len(rows) > limit or any(not isinstance(i, dict) for i in rows):
        raise ValueError(f"{path.name}: invalid public rows")
    return rows, date


def text(row, keys, length, default=""):
    for key in keys:
        v = row.get(key)
        if isinstance(v, str) and v.strip():
            return v.strip()[:length]
        if type(v) in (int, float):
            return str(v)[:length]
    return default


def normalize_issues(rows):
    out = []
    used = set()
    for i, row in enumerate(rows):
        issue_id = text(row, ("id", "issue_id", "issueId"), 64, f"Public-{i+1}")
        if issue_id in used:
            raise ValueError("Duplicate public issue identifier")
        used.add(issue_id)
        # Keep category labels stable. Unknown labels are safe text, not CSS.
        raw = text(row, ("area", "category", "tower", "subsystem", "component"), 32, "Other")
        aliases = {"test": "Tests", "tests": "Tests", "doc": "Docs", "docs": "Docs", "application": "App", "repository": "Repo"}
        area = aliases.get(raw.casefold(), next((a for a in AREAS if a.casefold() == raw.casefold()), raw))
        severity = text(row, ("severity", "priority"), 32, "unrated").lower()
        status = text(row, ("status", "repair_status", "state"), 70, "Untriaged")
        out.append({
            "id": issue_id, "area": area, "severity": severity, "status": status,
            "title": text(row, ("title", "name", "finding"), 240, "Public finding"),
            "summary": text(row, ("summary", "description", "detail"), 1000),
            "kind": text(row, ("kind", "type"), 64, "review"),
        })
    return out


def color(issue):
    status = issue["status"].casefold()
    if status in {"fixed", "resolved", "closed", "verified", "verified fixed", "published fixed", "fixed published", "verified_fix", "fixed_verified"}:
        return "#6bd4a2"
    if "pending" in status or "partial" in status or "local" in status:
        return "#569dc7"
    if status == "historical":
        return "#897fb0"
    return STATUS_COLORS.get(issue["severity"], "#8f9da8")


def external_issues_section(records):
    links = []
    for row in records[:100]:
        if not isinstance(row, dict):
            continue
        title = text(row, ("title", "name"), 200)
        url = text(row, ("url",), 240)
        if title and re.fullmatch(r"https://github\.com/kiacoder/black-engine/issues/[1-9][0-9]*", url):
            links.append(f'<a href="{E(url, quote=True)}" class="external-issue">{E(title)} ↗</a>')
    if not links:
        return ""
    return '<aside class="external"><h3>GitHub issue tracker</h3><p class="muted">Separate public issue discussions; not duplicate tower blocks.</p><div>' + "".join(links) + "</div></aside>"


def issue_section(rows, updated):
    if not rows:
        return '<p class="notice">No public issue records have been published yet. This does not mean there are no bugs.</p>'
    groups = {a: [] for a in AREAS}
    for i, issue in enumerate(rows):
        groups.setdefault(issue["area"], []).append((i, issue))
    totals = Counter(i["status"] for i in rows)
    pills = "".join(f'<span class="pill">{E(s)} <b>{n}</b></span>' for s, n in sorted(totals.items()))
    blocks, cards = [], []
    for area, records in groups.items():
        if not records:
            continue
        cubes = []
        for i, issue in records:
            label = f'{issue["id"]} · {issue["title"]} · {issue["severity"]} · {issue["status"]}'
            cubes.append(f'<a href="#issue-{i}" class="cube" style="--cube:{color(issue)}" title="{E(label, quote=True)}" aria-label="{E(label, quote=True)}" data-index="{i}"><i></i><b></b><em></em><span class="sr">{E(label)}</span></a>')
            cards.append(
                f'<article class="issue" id="issue-{i}" data-index="{i}" data-area="{E(area, quote=True)}" data-severity="{E(issue["severity"], quote=True)}" '
                f'data-state="{E(issue["status"], quote=True)}"><div class="issue-meta"><span>{E(issue["id"])}</span><span>{E(area)}</span>'
                f'<span><span class="dot" style="--cube:{color(issue)}"></span>{E(issue["severity"])}</span><span>{E(issue["status"])}</span><span>{E(issue["kind"])}</span></div>'
                f'<h3>{E(issue["title"])}</h3><p>{E(issue["summary"])}</p></article>'
            )
        blocks.append(f'<div class="tower-group" data-area="{E(area, quote=True)}"><div class="tower-platform"><div class="blocks">{"".join(cubes)}</div></div><div class="tower-caption"><b>{E(area)}</b><span>{len(records)} records</span></div></div>')
    areaoptions = "".join(f'<option>{E(a)}</option>' for a, issues in groups.items() if issues)
    stateoptions = "".join(f'<option>{E(s)}</option>' for s in sorted(totals))
    severities = sorted({r["severity"] for r in rows})
    sevoptions = "".join(f'<option>{E(s)}</option>' for s in severities)
    return f'''
<div class="issue-top"><span class="eyebrow">{len(rows)} public records · {E(updated)}</span><div class="pills">{pills}</div></div>
<p class="muted">Each 3D block represents one published finding. Hover or focus for its name, select a block to read its details. Status is separate from original severity.</p>
<div class="legend"><span><i style="--cube:#f25c54"></i>Critical</span><span><i style="--cube:#f1ae57"></i>High</span><span><i style="--cube:#8f9da8"></i>Medium / unrated</span><span><i style="--cube:#d3dce4"></i>Low</span><span><i style="--cube:#569dc7"></i>Pending / local</span><span><i style="--cube:#6bd4a2"></i>Verified fixed</span><span><i style="--cube:#897fb0"></i>Historical</span></div>
<div class="tower-rack">{"".join(blocks)}</div>
<div class="filterbar">
<label>Find a record <input id="issue-search" type="search" placeholder="ID or keyword"></label>
<label>Subsystem <select id="issue-area"><option value="">All areas</option>{areaoptions}</select></label>
<label>Severity <select id="issue-severity"><option value="">All severities</option>{sevoptions}</select></label>
<label>Status <select id="issue-state"><option value="">All states</option>{stateoptions}</select></label>
<button id="clear-filters" type="button">Reset</button></div>
<p id="issue-count" aria-live="polite">{len(rows)} records shown.</p>
<div class="issue-list">{"".join(cards)}</div>'''


def benchmarks_section(rows, updated):
    if not rows:
        return '<p class="notice">No public benchmark records have been published yet.</p>'
    cards = []
    for row in rows:
        title = text(row, ("title", "name", "benchmark", "label"), 180, "Measurement")
        value = text(row, ("value", "result", "measurement", "metric"), 180, "Not reported")
        detail = text(row, ("detail", "description", "summary", "evidence", "notes"), 1000)
        scope = text(row, ("scope",), 500)
        if scope and scope != detail:
            detail = (detail + " · " if detail else "") + scope
        cards.append(f'<article class="metric"><p>{E(title)}</p><strong>{E(value)}</strong><small>{E(detail)}</small></article>')
    return f'<p class="muted">Published measurements · {E(updated)}. Individual scope and limitations are shown; no whole-engine FPS claim follows from a microbenchmark.</p><div class="metrics">{"".join(cards)}</div>'


CSS = """
:root{color-scheme:dark;--bg:#11171c;--panel:#1b242c;--line:#36434b;--text:#f2f7fa;--muted:#a9b5bf;--accent:#70d7cf;--gold:#ffba72;font-family:Inter,ui-sans-serif,system-ui,-apple-system,Segoe UI,sans-serif;scroll-behavior:smooth}
*{box-sizing:border-box}body{margin:0;background:radial-gradient(ellipse at 85% 0%,#233341 0,transparent 36rem),var(--bg);color:var(--text);line-height:1.55}a{color:inherit;text-underline-offset:.25em}a:focus-visible,button:focus-visible,input:focus-visible,select:focus-visible{outline:3px solid var(--accent);outline-offset:4px}button,input,select{font:inherit}button{cursor:pointer}img{max-width:100%;display:block}
nav{display:flex;align-items:center;gap:1.3rem;flex-wrap:wrap;justify-content:space-between;padding:1.05rem max(5vw,calc((100vw - 1300px)/2));border-bottom:1px solid var(--line);background:#11171ce8;position:relative;z-index:5}.brand{display:flex;align-items:center;gap:.8rem;text-decoration:none;font-weight:800;letter-spacing:.07em}.brand-cube{width:24px;height:24px;display:inline-grid;place-items:center;transform:rotate(30deg) skewY(-6deg);border:2px solid #dfeaf1;box-shadow:4px 4px 0 #53626e}.navlinks{display:flex;align-items:center;gap:1.1rem;flex-wrap:wrap;font-size:.88rem;color:#c4d2dc}.navlinks a{text-decoration:none}.navlinks a:hover{color:var(--accent)}
.shell{width:min(1300px,90%);margin:auto}.hero{position:relative;overflow:hidden;isolation:isolate;min-height:510px;display:grid;align-items:center;padding:clamp(3rem,8vw,8rem) 0}.hero:before{content:"";position:absolute;inset:0;background:linear-gradient(90deg,#0e151a 8%,#131c24de 39%,#1b25293b 79%),linear-gradient(0deg,#11171c,transparent 40%),url('assets/ridgeline.jpg') center/cover;z-index:-1}.hero-copy{max-width:730px;margin-left:max(5vw,calc((100vw - 1300px)/2));margin-right:auto}.eyebrow{font-family:ui-monospace,SFMono-Regular,Consolas,monospace;text-transform:uppercase;letter-spacing:.12em;font-size:.75rem;color:var(--accent);font-weight:700}.hero h1{font-size:clamp(3rem,7.8vw,7.3rem);line-height:.96;letter-spacing:-.07em;margin:.6rem 0 1.5rem}.hero p{max-width:52ch;color:#d9e3eb;font-size:clamp(1rem,2vw,1.2rem)}.buttons{display:flex;gap:.8rem;flex-wrap:wrap;margin:1.8rem 0}.button{display:inline-flex;align-items:center;gap:.6rem;padding:.8rem 1.05rem;text-decoration:none;font-weight:750;border:1px solid var(--line);background:#ffffff0a;border-radius:5px}.button.primary{color:#081919;background:var(--accent);border-color:var(--accent)}.button:hover{border-color:var(--accent);transform:translateY(-2px)}.hero-note{font-size:.82rem!important;color:var(--muted)!important}
section{padding:3.3rem 0;border-top:1px solid var(--line);scroll-margin-top:1rem}h2{font-size:clamp(1.7rem,3.8vw,3rem);line-height:1.1;letter-spacing:-.04em;margin:.6rem 0 1rem}h3{margin:.5rem 0;font-size:1.06rem;line-height:1.35}.muted{color:var(--muted);max-width:90ch}.architecture{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:1rem;margin-top:1.8rem}.feature,.metric,.issue,.notice{border:1px solid var(--line);background:var(--panel);padding:1.2rem;border-radius:9px}.feature{position:relative;overflow:hidden;min-height:160px}.feature .n{color:var(--accent);font:700 .75rem ui-monospace,monospace}.feature p,.issue p{color:var(--muted);font-size:.91rem;margin:.5rem 0 0}.feature:after{content:"";width:48px;height:48px;border:1px solid #70d7cf34;transform:rotate(45deg);position:absolute;right:-20px;bottom:-20px;box-shadow:0 0 0 14px #70d7cf0d,0 0 0 28px #70d7cf09}
.gallery{display:grid;grid-template-columns:1fr 1fr;gap:1rem}.gallery figure{margin:0;border:1px solid var(--line);border-radius:8px;overflow:hidden;background:var(--panel)}.gallery img{aspect-ratio:16/9;object-fit:cover;width:100%}.gallery figcaption{padding:.75rem;font-size:.87rem;color:var(--muted)}.metrics{display:grid;grid-template-columns:repeat(auto-fit,minmax(235px,1fr));gap:1rem}.metric{border-top:3px solid var(--accent)}.metric p{margin:0 0 .4rem;color:var(--muted);font-size:.9rem}.metric strong{display:block;color:#fff;font-size:clamp(1.7rem,4vw,2.4rem);line-height:1.1;letter-spacing:-.05em;overflow-wrap:anywhere}.metric small{display:block;color:var(--muted);margin-top:.7rem;line-height:1.5;font-size:.83rem}
.issue-top{display:flex;flex-wrap:wrap;gap:.9rem;align-items:center;justify-content:space-between}.pills,.legend{display:flex;flex-wrap:wrap;gap:.55rem;align-items:center}.pill{border:1px solid var(--line);font-size:.72rem;padding:.35rem .5rem;border-radius:5px;color:#cad5dc}.pill b{color:#fff}.legend{gap:1rem;color:#c1cbd2;font-size:.8rem;margin:1rem 0}.legend i,.dot{display:inline-block;width:.8rem;height:.8rem;background:var(--cube);margin-right:.3rem;border:1px solid #ffffff44;vertical-align:-.08em}
.tower-rack{display:grid;grid-template-columns:repeat(auto-fit,minmax(118px,1fr));gap:.65rem;background:linear-gradient(150deg,#27323c,#121b21);padding:2rem .8rem 1rem;border:1px solid var(--line);border-radius:9px;min-height:280px}.tower-group{display:flex;flex-direction:column;justify-content:flex-end;align-items:center;min-height:170px}.tower-platform{position:relative;width:100%;display:flex;justify-content:center;align-items:flex-end;min-height:120px;padding:12px 0 20px;isolation:isolate}.tower-platform:before{content:"";position:absolute;bottom:0;left:8%;width:84%;height:34px;background:linear-gradient(150deg,#60707b,#3e4c56);clip-path:polygon(50% 0,100% 25%,100% 74%,50% 100%,0 74%,0 25%);z-index:-1;box-shadow:0 2px 6px #000}.tower-platform:after{content:"";position:absolute;bottom:8px;left:8%;width:84%;height:28px;background:#627480;clip-path:polygon(50% 0,100% 50%,50% 100%,0 50%);z-index:-1}.blocks{display:grid;grid-template-columns:repeat(4,20px);gap:3px 4px;justify-content:center;align-content:end;padding:12px 6px 6px;filter:drop-shadow(7px 10px 4px #0005)}.cube{display:block;width:20px;height:21px;position:relative;isolation:isolate;outline-offset:4px;text-decoration:none;transition:opacity .15s,transform .15s;z-index:2}.cube i,.cube b,.cube em{position:absolute;inset:0;background:var(--cube);border:0}.cube i{clip-path:polygon(50% 0,100% 25%,50% 50%,0 25%);filter:brightness(1.23)}.cube b{clip-path:polygon(0 25%,50% 50%,50% 100%,0 74%);filter:brightness(.76)}.cube em{clip-path:polygon(50% 50%,100% 25%,100% 74%,50% 100%);filter:brightness(.95)}.cube:hover,.cube:focus-visible{transform:translateY(-3px) scale(1.2);z-index:3;filter:drop-shadow(0 0 3px #fff)}.cube.dim{opacity:.13}.tower-caption{min-height:64px;text-align:center;padding:.5rem}.tower-caption b,.tower-caption span{display:block}.tower-caption span{font-size:.72rem;color:var(--muted)}
.filterbar{display:flex;flex-wrap:wrap;gap:.7rem;align-items:flex-end;margin-top:1.3rem}.filterbar label{display:grid;gap:.35rem;flex:1;min-width:120px;color:var(--muted);font-size:.76rem}.filterbar label:first-child{flex:2;min-width:180px}.filterbar input,.filterbar select,.filterbar button{background:#121920;border:1px solid #4b5c66;border-radius:5px;color:#f4f8fa;padding:.66rem .7rem;max-width:100%;min-width:0}.issue-list{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,290px),1fr));gap:.7rem;max-height:720px;overflow:auto;scrollbar-color:#65818e #19242d;padding:.25rem}.issue{scroll-margin:1rem;min-width:0;overflow-wrap:anywhere}.issue:target,.issue.active{border-color:var(--accent);box-shadow:0 0 0 2px #70d7cf44}.issue-meta{display:flex;flex-wrap:wrap;gap:.5rem;font:600 .72rem ui-monospace,monospace;color:#bccad4}.issue-meta span{white-space:normal}.issue[hidden]{display:none}#issue-count{font-size:.82rem;color:var(--muted)}.sr{position:absolute;width:1px;height:1px;padding:0;overflow:hidden;clip:rect(0,0,0,0);white-space:nowrap;border:0}.notice{color:#d8e2e8}.ci-wrap{overflow-x:auto;border:1px solid var(--line);border-radius:8px}.ci{border-collapse:collapse;width:100%;min-width:700px;text-align:left;background:var(--panel)}.ci th,.ci td{padding:.8rem;border-bottom:1px solid var(--line);font-size:.82rem}.ci thead{background:#26333e}.ci .success{color:#80dfaa}.ci .failure{color:#ff9792}.ci .pending{color:#fbd190}.ci .other{color:#aab8c2}.external{margin-top:1.6rem;padding:1.1rem;border:1px solid var(--line);border-radius:8px;background:var(--panel)}.external h3{margin:0}.external p{margin:.35rem 0 .65rem;font-size:.85rem}.external div{display:flex;flex-wrap:wrap;gap:.45rem}.external-issue{color:#d8e6eb;display:inline-block;padding:.45rem .7rem;border:1px solid #53656f;border-radius:4px;font-size:.8rem;text-decoration:none}.external-issue:hover{border-color:var(--accent);color:var(--accent)}footer{border-top:1px solid var(--line);padding:2.4rem 0;color:var(--muted);font-size:.85rem}footer .shell{display:flex;justify-content:space-between;align-items:center;gap:.8rem;flex-wrap:wrap}
@media(max-width:650px){nav{padding:.8rem 5%;gap:.65rem}.navlinks{gap:.65rem;font-size:.78rem}.hero{min-height:460px}.hero:before{background:linear-gradient(90deg,#0d151ade,#131c2466),linear-gradient(0deg,#11171c,transparent 50%),url('assets/ridgeline.jpg') center/cover}.gallery{grid-template-columns:1fr}.tower-rack{grid-template-columns:repeat(2,minmax(0,1fr))}.issue-list{max-height:650px}section{padding:2.3rem 0}}
@media(prefers-reduced-motion:reduce){*{scroll-behavior:auto!important;transition:none!important}}
"""

JS = """
(() => {
  const search = document.getElementById('issue-search');
  if (!search) return;
  const area = document.getElementById('issue-area'), severity = document.getElementById('issue-severity'), state = document.getElementById('issue-state');
  const cards = [...document.querySelectorAll('.issue')], cubes = [...document.querySelectorAll('.cube')];
  const count = document.getElementById('issue-count');
  const byIndex = new Map(cards.map(c => [c.dataset.index, c]));
  const apply = () => {
    const query = search.value.toLowerCase().trim();
    let shown = 0;
    for (const card of cards) {
      const match = (!area.value || card.dataset.area === area.value) && (!severity.value || card.dataset.severity === severity.value) && (!state.value || card.dataset.state === state.value) && (!query || card.textContent.toLowerCase().includes(query));
      card.hidden = !match; if (match) shown++;
    }
    for (const cube of cubes) cube.classList.toggle('dim', byIndex.get(cube.dataset.index).hidden);
    count.textContent = shown + ' of ' + cards.length + ' records shown.';
  };
  const reset = () => { search.value = ''; area.value = ''; severity.value = ''; state.value = ''; apply(); };
  for (const field of [search, area, severity, state]) field.addEventListener(field === search ? 'input' : 'change', apply);
  document.getElementById('clear-filters').addEventListener('click', reset);
  for (const cube of cubes) cube.addEventListener('click', () => {
    const target = byIndex.get(cube.dataset.index);
    if (target.hidden) reset();
    document.querySelectorAll('.issue.active').forEach(el => el.classList.remove('active'));
    target.classList.add('active'); target.setAttribute('tabindex', '-1');
    window.requestAnimationFrame(() => { target.focus({preventScroll:true}); target.scrollIntoView({block:'nearest'}); });
  });
})();
"""


def ci_section(repo, rows):
    if not rows:
        return '<p class="notice">No public main-branch workflow runs have been reported.</p>'
    base = f"https://github.com/{repo}"
    rendered = []
    for row in rows:
        run = row["run"]
        name = E(row["name"])
        if run is None:
            rendered.append(f'<tr><th scope="row">{name}</th><td>No main run reported</td><td>Not reported</td></tr>')
            continue
        rendered.append(f'<tr><th scope="row"><a href="{base}/actions/runs/{run["id"]}">{name}</a></th><td class="{E(run["style"])}">{E(run["state"])}</td><td><a href="{base}/commit/{run["sha"]}"><code>{run["sha"][:12]}</code></a></td></tr>')
    return '<div class="ci-wrap"><table class="ci"><thead><tr><th scope="col">Workflow</th><th scope="col">Latest result</th><th scope="col">Exact commit</th></tr></thead><tbody>' + "".join(rendered) + "</tbody></table></div>"


def render_showcase(repo, rows, issues, issue_date, benchmarks, benchmark_date, external_issues=()):
    base = f"https://github.com/{repo}"
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="description" content="Black Engine: independent open-source C++23 game engine and real-time renderer. Project Horizon preview, public engineering benchmarks, interactive issue towers, and live CI status.">
<title>Black Engine | Game engine &amp; real-time renderer</title><style>{CSS}</style></head>
<body><a class="sr" href="#main">Skip to content</a>
<nav><a class="brand" href="#main"><span class="brand-cube" aria-hidden="true"></span>BLACK ENGINE</a><div class="navlinks"><a href="#engine">Engine</a><a href="#horizon">Showcase</a><a href="#benchmarks">Benchmarks</a><a href="#issues">Bug towers</a><a href="#ci">CI status</a><a href="{base}">GitHub ↗</a></div></nav>
<main id="main"><header class="hero"><div class="shell hero-copy"><div class="eyebrow">Independent game engine / C++23 / Development preview</div><h1>Black<br>Engine.</h1><p>A native, open-source game engine and real-time renderer. Built to make complex geometry, atmospheric worlds and interactive editing reproducible, inspectable and measurable.</p><div class="buttons"><a class="button primary" href="{DOWNLOAD}">Download Project Horizon ↓</a><a class="button" href="{base}">Explore source ↗</a></div><p class="hero-note">Project Horizon preview · Windows x64 · 201.44 MB release ZIP. Includes the public mountain-base world; development editor features may be newer than this release.</p></div></header>
<div class="shell">
<section id="engine"><div class="eyebrow">01 / Architecture</div><h2>Built from the ground up.</h2><p class="muted">Native Vulkan and Direct3D 12 are the primary rendering targets. Experimental browser and CPU paths are developed with separate qualification, not interchangeable capability claims.</p><div class="architecture">
<article class="feature"><span class="n">01 — Geometry</span><h3>Black Mesh</h3><p>Clustered virtual geometry, LOD, streaming and incremental world-mesh processing.</p></article>
<article class="feature"><span class="n">02 — Lighting</span><h3>Black Horizon</h3><p>PBR, HDR, sky, clouds, atmosphere, shadow and lighting research.</p></article>
<article class="feature"><span class="n">03 — Authoring</span><h3>Native level editor</h3><p>Individual entity selection, transforms, hierarchy tools and portable .beproject scene data in development.</p></article>
<article class="feature"><span class="n">04 — Platforms</span><h3>Tested, not assumed</h3><p>Separate CPU contracts, software graphics qualification, native hardware evidence and browser experiments.</p></article></div></section>
<section id="horizon"><div class="eyebrow">02 / Project Horizon</div><h2>Mountain Base.</h2><p class="muted">Real captures from the published development preview, not concept art. Read the release notes for exact platform requirements and known limitations.</p><div class="gallery">
<figure><img src="assets/roof.jpg" alt="Project Horizon mountain-base rooftop overlooking mountains" loading="lazy" width="1920" height="1080"><figcaption>Project Horizon · rooftop view</figcaption></figure>
<figure><img src="assets/operations.jpg" alt="Project Horizon mountain-base operations area" loading="lazy" width="1920" height="1080"><figcaption>Project Horizon · operations area</figcaption></figure></div><div class="buttons"><a class="button primary" href="{DOWNLOAD}">Download Windows preview</a><a class="button" href="{RELEASE}">Release details ↗</a><a class="button" href="{base}/wiki">Documentation ↗</a></div></section>
<section id="benchmarks"><div class="eyebrow">03 / Evidence</div><h2>Measured progress.</h2>{benchmarks_section(benchmarks, benchmark_date)}</section>
<section id="issues"><div class="eyebrow">04 / Public issue register</div><h2>What still needs work.</h2><p class="muted">Public, reviewable findings and feature gaps. Open or untriaged records are not automatically reproduced defects. Local evidence is not published CI qualification; reported observations are distinguished from confirmed fixes.</p>{issue_section(issues, issue_date)}{external_issues_section(external_issues)}</section>
<section id="ci"><div class="eyebrow">05 / Continuous integration</div><h2>Latest public workflow runs.</h2><p class="muted">Latest reported <code>main</code> run per workflow. Results may belong to different exact commits. A skipped or cancelled job is not a pass, and CI does not imply physical GPU qualification.</p>{ci_section(repo, rows)}<div class="buttons"><a class="button" href="ci.html">Full CI metadata / timestamps</a><a class="button" href="{base}/actions">Live Actions ↗</a></div></section>
</div></main><footer><div class="shell"><span>BLACK ENGINE · Development preview · Open source</span><span><a href="{base}">Repository</a> · <a href="{base}/issues">GitHub issues</a> · <a href="{base}/wiki">Wiki</a></span></div></footer><script>{JS}</script></body></html>"""


def build_showcase(repo, rows, output: Path, root: Path = ROOT):
    raw_issues, issue_date = read_public(root / "docs" / "PUBLIC_ISSUES.json", ("issues", "findings", "records"), 1000)
    benchmarks, bench_date = read_public(root / "docs" / "PUBLIC_BENCHMARKS.json", ("metrics", "benchmarks", "measurements", "records"), 100)
    issues = normalize_issues(raw_issues)
    issue_path = root / "docs" / "PUBLIC_ISSUES.json"
    external = []
    if issue_path.is_file():
        public = json.loads(issue_path.read_text(encoding="utf-8-sig"))
        if isinstance(public, dict) and isinstance(public.get("externalIssues"), list):
            external = public["externalIssues"]
    output.parent.mkdir(parents=True, exist_ok=True)
    asset_dir = output.parent / "assets"
    asset_dir.mkdir(exist_ok=True)
    # Copy only the three already-public preview images from fixed tracked paths.
    for name in ASSETS:
        shutil.copyfile(root / "docs" / "media" / "project-horizon" / name, asset_dir / name)
    output.write_text(render_showcase(repo, rows, issues, issue_date, benchmarks, bench_date, external), encoding="utf-8")
    print(f"Rendered showcase: {len(issues)} public issue records, {len(benchmarks)} benchmark records")


def self_test():
    sample = normalize_issues([
        {"id":"TEST-1", "area":"gpu", "title":"<Test & issue>", "severity":"critical", "status":"Open", "summary":"Safe summary", "private":"PRIVATE_SENTINEL"},
        {"id":"TEST-2", "tower":"test", "title":"Resolved finding", "severity":"medium", "status":"fixed"},
    ])
    page = render_showcase("kiacoder/black-engine", [], sample, "2026-12-29", [{"label":"Bench & test", "value":"6.5x", "detail":"CPU only", "scope":"single controlled sample"}], "2026-12-29")
    assert page.count('class="cube"') == 2 and page.count('class="issue"') == 2
    assert "PRIVATE_SENTINEL" not in page and "&lt;Test &amp; issue&gt;" in page
    assert "Tests" in page and "6.5x" in page and "CPU only" in page and "single controlled sample" in page
    assert 'id="issue-search"' in page and "No public main-branch workflow runs have been reported." in page
    blank = render_showcase("kiacoder/black-engine", [], [], "", [], "")
    assert "No public issue records have been published yet." in blank and "No public benchmark records" in blank
    external = external_issues_section([{"title":"Public issue", "url":"https://github.com/kiacoder/black-engine/issues/7"},
        {"title":"Bad link", "url":"javascript:alert(1)"}])
    assert "issues/7" in external and "Bad link" not in external and "javascript:" not in external
    assert color(sample[0]) == "#f25c54" and color(sample[1]) == "#6bd4a2"
    try:
        normalize_issues([{"id":"DUP"}, {"id":"DUP"}])
    except ValueError:
        pass
    else:
        raise AssertionError("Duplicate public ID was not rejected")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--preview", type=Path, help="Local showcase with no fabricated CI rows")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        print("Public showcase self-test passed")
    elif args.preview:
        build_showcase("kiacoder/black-engine", [], args.preview)
    else:
        parser.error("Use --self-test or --preview")
