"""First-party public showcase. Render only explicitly published register fields.

Never read local audit files, logs, credentials, source or arbitrary asset paths.
"""
from __future__ import annotations

from render_public_seo import seo_head, write_seo_files
from render_public_site_pages import NAV_CSS, detail_page, navigation_links, write_site_directory

import argparse
from collections import Counter
import html
import json
from pathlib import Path
import re
import shutil

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ("approach.jpg", "crew.jpg", "cumulus.jpg", "equipment.jpg", "lookout-desk.jpg", "operations.jpg", "ridgeline.jpg", "roof.jpg", "service.jpg", "storage.jpg", "valley.jpg", "workstations.jpg", "mountain-base-gallery.mp4")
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

# Original cutaway logo geometry: top and right quads plus the triangular
# left panel, adapted directly from design/logos/black-engine-logo.svg.
# The static vector uses the exact authored silhouette; CSS faces animate
# the corresponding spatial cutaway shape. The photographic backdrop is an
# existing published Project Horizon capture, not a purported new render.
LOGO_VECTOR = """<svg viewBox="180 140 660 740" xmlns="http://www.w3.org/2000/svg" aria-hidden="true" focusable="false"><polygon points="519,537 808,370 808,680 519,846"/><polygon points="510,177 780,329 513,482 243,330"/><polygon points="215,370 486,525 221,677 215,680"/></svg>"""

CINEMATIC_CSS = """
/* Cinematic presentation: static by default, animated only when JS and the
visitor's motion preference permit it. No WebGL/CDN or expensive particles. */
:root{--stage-glow:#86f5eb;--stage-blue:#91b9ef;--stage-dark:#071015}
html{scroll-padding-top:72px}body{overflow-x:hidden}.skip-link{position:fixed;left:1rem;top:1rem;background:#fff;color:#111;z-index:99;padding:.7rem 1rem;transform:translateY(-200%);font-weight:750}.skip-link:focus{transform:none}
nav{position:sticky;top:0;padding:1rem max(5vw,calc((100vw - 1300px)/2));background:#0b141be8;-webkit-backdrop-filter:blur(14px);backdrop-filter:blur(14px);z-index:20;border-color:#58758155;box-shadow:0 6px 30px #0003}.brand-logo{width:26px;height:29px;display:block;fill:#edfaff;filter:drop-shadow(0 0 7px #8ae8df55);transition:transform .28s ease}.brand-logo svg{width:100%;height:100%;display:block}.logo-static svg{width:100%;height:100%;display:block}.brand:hover .brand-logo,.brand:focus-visible .brand-logo{transform:rotate(-9deg) scale(1.05)}.motion-control{color:#d8e6e9;border:1px solid #45606a;background:#19262c;border-radius:4px;padding:.42rem .65rem;font-size:.74rem;line-height:1.35;white-space:nowrap}.motion-control:hover{border-color:var(--accent);color:var(--accent)}.motion-control[hidden]{display:none}
.scroll-progress{position:fixed;top:0;left:0;right:0;height:3px;z-index:30;background:#193238;pointer-events:none;visibility:hidden}.motion-ready .scroll-progress{visibility:visible}.scroll-progress span{display:block;width:100%;height:100%;background:linear-gradient(90deg,#bcf9ef,#70d7cf,#91b9ef);transform:scaleX(0);transform-origin:left center}
.hero{min-height:clamp(580px,86vh,900px);padding:clamp(3.2rem,7vw,7.3rem) 0 5.2rem;display:block;background:var(--stage-dark)}.hero:before{inset:-1.5%;background:linear-gradient(90deg,#081015f5 1%,#0b151ce5 30%,#1626309c 57%,#12344839 100%),linear-gradient(0deg,#11171c 1%,transparent 35%),url('assets/ridgeline.jpg') center/cover;transform:scale(1.025);opacity:.86}.hero:after{content:"";position:absolute;inset:0;z-index:-1;pointer-events:none;background:radial-gradient(ellipse at 75% 41%,#48d6d921,transparent 58%),linear-gradient(90deg,#09121844,transparent 60%);opacity:.9}.hero-layout{display:grid;grid-template-columns: minmax(0,1.08fr) minmax(0,.92fr);align-items:center;min-height:clamp(390px,56vh,660px);gap:clamp(1rem,3vw,4rem);position:relative}.hero-copy{width:100%;max-width:740px;margin:0;z-index:2;position:relative}.hero-copy .eyebrow{display:flex;align-items:center;gap:.45rem;letter-spacing:.1em}.hero-copy .eyebrow:before{content:"";display:inline-block;width:6px;height:6px;border-radius:50%;background:#76e6d9;box-shadow:0 0 12px #80f5e7}.hero h1{font-size:clamp(4.5rem,9vw,8.5rem);line-height:.83;letter-spacing:-.088em;margin:1.1rem 0 1.8rem;font-weight:840;text-shadow:0 4px 34px #181d21b0}.hero h1 span{display:block;color:#a8e9df;background:linear-gradient(95deg,#ddfff7,#6ccbbf 68%,#90add7);background-clip:text;-webkit-background-clip:text;-webkit-text-fill-color:transparent}.hero p{color:#c6dae3}.hero .button.primary{position:relative;overflow:hidden;background:linear-gradient(120deg,#8fe7dc,#75d7cf 70%);box-shadow:0 9px 36px #64dac32b;border-color:#baffed;color:#0b2429}.hero .button.primary:before{content:"";position:absolute;top:-20%;left:-130%;width:45%;height:140%;transform:skewX(-19deg);background:linear-gradient(90deg,transparent,#ffffff66,transparent);pointer-events:none}.hero .button.primary:hover:before{left:130%;transition:left .7s ease}.hero .button{border-radius:8px;padding:.9rem 1.2rem}.hero-note{color:#b4c6cf!important;font-size:.79rem!important}.hero-bottom{display:flex;justify-content:space-between;align-items:flex-end;gap:1rem;flex-wrap:wrap;padding-top:1.1rem;border-top:1px solid #9dc9d43b;position:relative;margin-top:1rem;color:#c5d6dc;font-size:.74rem;font-family:ui-monospace,Consolas,monospace;text-transform:uppercase;letter-spacing:.12em}.hero-bottom .status{color:#a7e7d8}.hero-bottom .down{color:#cfdee3;text-decoration:none}.hero-bottom .down:after{content:" ↓";color:var(--accent)}
.logo-stage{--size:clamp(145px,20vw,255px);--tilt-x:0deg;--tilt-y:0deg;position:relative;isolation:isolate;display:grid;place-items:center;min-height:clamp(365px,48vw,560px);width:100%;perspective:1000px;touch-action:pan-y}.stage-grid{position:absolute;inset:4% 0 2%;overflow:hidden;pointer-events:none;z-index:-1;border:1px solid #95d3d326;border-radius:50%;mask-image:radial-gradient(ellipse,#000 22%,#0007 60%,transparent 79%);background:linear-gradient(#8fb9c61a 1px,transparent 1px),linear-gradient(90deg,#8fb9c61a 1px,transparent 1px);background-size:27px 27px;transform:rotate(-7deg);opacity:.65}.stage-grid:after{content:"";position:absolute;inset:0;background:linear-gradient(transparent 46%,#c9fff412 47%,transparent 49%);background-size:100% 38px}.stage-halo{position:absolute;width:95%;aspect-ratio:1;border-radius:50%;background:radial-gradient(ellipse,#79efea23 0%,#7bc6d910 35%,transparent 70%);filter:blur(13px);z-index:-2}.stage-orbit{position:absolute;width:92%;aspect-ratio:1;border:1px solid #b2eeed40;border-radius:50%;pointer-events:none;transform:rotateX(58deg) rotateZ(-29deg);box-shadow:0 0 22px #73ecea15}.stage-orbit:before,.stage-orbit:after{content:"";position:absolute;border:1px solid #b3dad6;border-radius:50%;width:6px;height:6px;background:#d0f9f0;box-shadow:0 0 15px #8fe6dc;left:50%;top:-4px}.stage-orbit:after{left:94%;top:68%;width:3px;height:3px}.stage-orbit.two{width:75%;transform:rotateX(24deg) rotateY(-46deg) rotateZ(52deg);border-color:#95b9de39}.stage-orbit.three{width:54%;border-color:#bde7ea28;transform:rotateX(69deg) rotateZ(18deg)}
.stage-cross{position:absolute;left:4%;top:11%;width:92%;height:78%;border:1px solid #86a9b327;border-radius:18px;pointer-events:none}.stage-cross:before,.stage-cross:after{content:"";position:absolute;height:20px;width:20px;border:2px solid #a4d5d69c;top:-1px;left:-1px;border-right:0;border-bottom:0;border-radius:9px 0 0 0}.stage-cross:after{inset:auto -1px -1px auto;border:0;border-bottom:2px solid #a4d5d69c;border-right:2px solid #a4d5d69c;border-radius:0 0 9px 0}
.stage-caption{position:absolute;bottom:2%;left:0;right:0;text-align:center;color:#9ebcc4;letter-spacing:.13em;text-transform:uppercase;font:700 .65rem ui-monospace,Consolas,monospace}.stage-identifier{position:absolute;top:8%;right:5%;color:#9bc0c6;font:600 .64rem ui-monospace,monospace;letter-spacing:.12em}.stage-coordinate{position:absolute;bottom:14%;left:7%;color:#80adaf;font:600 .64rem ui-monospace,monospace;letter-spacing:.09em}.stage-light{position:absolute;inset:19%;border-radius:50%;filter:blur(32px);background:radial-gradient(ellipse,#79d8d044,transparent 60%);pointer-events:none;z-index:-1}
.logo-tilt{width:var(--size);height:var(--size);transform-style:preserve-3d;transform:rotateX(var(--tilt-x)) rotateY(var(--tilt-y));transition:transform 300ms ease-out;position:relative}.logo-float{width:100%;height:100%;transform-style:preserve-3d;transform:translateY(-9px)}.logo-model{width:100%;height:100%;transform-style:preserve-3d;position:relative;transform:rotateX(-30deg) rotateY(-43deg) rotateZ(0deg)}
.logo-face{position:absolute;width:100%;height:100%;inset:0;backface-visibility:visible;border:1px solid #9fded37d;box-shadow:inset 0 0 28px #99ffff0d,0 0 9px #a5e8e62b;background:linear-gradient(140deg,#172e35,#06090c 50%,#13262b);overflow:hidden}.logo-face:after{content:"";position:absolute;inset:5px;border:1px solid #b9dbe53d;pointer-events:none}.logo-face.front{transform:translateZ(calc(var(--size)/2));clip-path:polygon(0 0,100% 0,0 100%);background:linear-gradient(135deg,#405c67,#11191c 60%,#091013);border-color:#b1dbd6}.logo-face.right{transform:rotateY(90deg) translateZ(calc(var(--size)/2));background:linear-gradient(145deg,#173e47 0%,#14242a 34%,#06090e 85%);border-color:#a6e2dba3}.logo-face.top{transform:rotateX(90deg) translateZ(calc(var(--size)/2));background:radial-gradient(ellipse at 20% 5%,#8aabae66,#293b3e 28%,#0d151a 72%);border-color:#a1e5d7}.logo-face.top:after{border-color:#ebffff4c}.logo-face.back{transform:rotateY(180deg) translateZ(calc(var(--size)/2));background:linear-gradient(130deg,#142c34,#080e12);border-color:#82b5bc50}.logo-face.left{transform:rotateY(-90deg) translateZ(calc(var(--size)/2));background:linear-gradient(140deg,#101c21,#060b0e);border-color:#77b2be53}.logo-face.bottom{transform:rotateX(-90deg) translateZ(calc(var(--size)/2));background:#080f14;border-color:#77b2be53}.logo-cut{position:absolute;width:0;height:0;left:0;bottom:0;box-shadow:0 0 0 #000}
.logo-floor{position:absolute;width:63%;height:17%;bottom:16%;border-radius:50%;transform:rotateX(25deg);background:radial-gradient(ellipse,#0009 0%,#58e0d124 34%,transparent 73%);filter:blur(8px);pointer-events:none;z-index:-1}.logo-static{display:none;width:min(64%,250px);fill:#d8fff9;filter:drop-shadow(0 12px 25px #0e1418);position:absolute}
.architecture{gap:1.25rem}.feature,.metric,.gallery figure{background:linear-gradient(145deg,#263945 0,#17232b 58%);border-color:#4b6068a6;transition:transform .25s ease,border-color .25s ease,box-shadow .25s ease;position:relative}.feature:hover,.metric:hover,.gallery figure:hover{transform:translateY(-5px);border-color:#8de1d6b3;box-shadow:0 14px 30px #0005}.feature{min-height:182px}.feature .n{color:#aff0e3}.feature:after{width:110px;height:110px;right:-58px;bottom:-50px;box-shadow:0 0 0 18px #70d7cf0d,0 0 0 36px #70d7cf0a,0 0 0 60px #70d7cf06}.feature-icon{position:absolute;right:17px;top:15px;width:39px;height:39px;background:linear-gradient(135deg,#a1f4e978,#42948c11);clip-path:polygon(50% 0,100% 25%,100% 75%,50% 100%,0 75%,0 25%);opacity:.78}.feature-icon:after{content:"";position:absolute;width:100%;height:100%;background:#142c34;inset:0;clip-path:polygon(50% 7%,91% 29%,91% 72%,50% 93%,9% 72%,9% 29%)}.feature-link{display:inline-block;margin-top:.7rem;font-size:.81rem;font-weight:700;color:#9be9dc}.feature-link:hover{color:#d8fff6}.feature-icon.two{clip-path:polygon(50% 0,90% 25%,100% 75%,50% 100%,0 75%,10% 25%)}.feature-icon.three{background:linear-gradient(120deg,#adc8f4aa,#4b91ee2f)}.feature-icon.four{background:linear-gradient(135deg,#c1d9e8a2,#426b7c1f)}
section[id]{padding:4rem 0;scroll-margin-top:2rem}section>.eyebrow{display:flex;align-items:center;gap:.65rem}section>.eyebrow:after{content:"";height:1px;width:min(10vw,110px);background:linear-gradient(90deg,#70d7cf99,transparent)}.gallery{gap:1.25rem}.gallery figure{overflow:hidden}.gallery img{transition:transform .6s ease}.gallery figure:hover img{transform:scale(1.035)}.gallery figcaption{position:relative;z-index:1;background:#1a2932}
.metrics{gap:1.1rem}.metric{border-top-color:#81e7d9;overflow:hidden}.metric strong{color:#e2fff9}.metric:before{content:"";position:absolute;left:0;right:0;top:0;height:2px;background:linear-gradient(90deg,#74e2d0,#f0ffff,#7dbbe8);opacity:.9}.metric p{color:#b8cbd3}
.tower-rack{background:radial-gradient(ellipse at 50% 0,#294652,#121d25 75%);box-shadow:inset 0 1px 0 #aad9db33,0 14px 45px #0004;perspective:1100px;position:relative;overflow:hidden;padding:2.4rem 1rem 1.2rem}.tower-rack:before{content:"";position:absolute;inset:0;background:linear-gradient(#91c2cb0c 1px,transparent 1px),linear-gradient(90deg,#91c2cb0c 1px,transparent 1px);background-size:27px 27px;pointer-events:none}.tower-group{position:relative;z-index:1}.tower-platform{backface-visibility:hidden}.tower-platform:before{background:linear-gradient(155deg,#7296a0,#284b5a)}.tower-platform:after{background:linear-gradient(135deg,#7f9fab,#374f5c)}.blocks{filter:drop-shadow(9px 11px 6px #0007)}.cube:hover,.cube:focus-visible{filter:drop-shadow(0 0 5px #fff)}
.motion-ready:not([data-motion="paused"]) .hero:before{animation:landscape-breathe 17s ease-in-out infinite alternate}.motion-ready:not([data-motion="paused"]) .logo-model{animation:logo-orbit 16s cubic-bezier(.45,.0,.55,1) infinite}.motion-ready:not([data-motion="paused"]) .logo-float{animation:logo-hover 5s ease-in-out infinite}.motion-ready:not([data-motion="paused"]) .stage-orbit{animation:orbital-drift 17s linear infinite}.motion-ready:not([data-motion="paused"]) .stage-orbit.two{animation:orbital-drift-two 22s linear infinite reverse}.motion-ready:not([data-motion="paused"]) .stage-orbit.three{animation:orbital-drift-three 13s linear infinite}.motion-ready:not([data-motion="paused"]) .stage-halo{animation:halo-pulse 4.3s ease-in-out infinite}.motion-ready:not([data-motion="paused"]) .stage-grid:after{animation:scan-grid 8s linear infinite}.motion-ready:not([data-motion="paused"]) .hero .eyebrow{animation:intro-rise .85s both}.motion-ready:not([data-motion="paused"]) .hero h1{animation:intro-rise .95s .1s both}.motion-ready:not([data-motion="paused"]) .hero p,.motion-ready:not([data-motion="paused"]) .hero .buttons{animation:intro-rise 1s .21s both}.motion-ready:not([data-motion="paused"]) .hero-bottom{animation:intro-rise 1s .35s both}.motion-ready:not([data-motion="paused"]) .logo-stage{animation:stage-enter 1.2s ease-out both}
@keyframes landscape-breathe{from{transform:scale(1.025) translate3d(0,0,0)}to{transform:scale(1.085) translate3d(-.9%,-.5%,0)}}
@keyframes logo-orbit{0%{transform:rotateX(-30deg) rotateY(-43deg) rotateZ(0deg)}100%{transform:rotateX(-30deg) rotateY(317deg) rotateZ(0deg)}25%{transform:rotateX(-17deg) rotateY(47deg) rotateZ(-5deg)}50%{transform:rotateX(-37deg) rotateY(137deg) rotateZ(1deg)}75%{transform:rotateX(-21deg) rotateY(227deg) rotateZ(-3deg)}}
@keyframes logo-hover{0%,100%{transform:translateY(-9px)}50%{transform:translateY(-23px)}}
@keyframes orbital-drift{from{transform:rotateX(58deg) rotateZ(-29deg)}to{transform:rotateX(58deg) rotateZ(331deg)}}@keyframes orbital-drift-two{from{transform:rotateX(24deg) rotateY(-46deg) rotateZ(52deg)}to{transform:rotateX(24deg) rotateY(-46deg) rotateZ(412deg)}}@keyframes orbital-drift-three{from{transform:rotateX(69deg) rotateZ(18deg)}to{transform:rotateX(69deg) rotateZ(378deg)}}@keyframes halo-pulse{0%,100%{opacity:.7;transform:scale(.94)}50%{opacity:1;transform:scale(1.08)}}@keyframes scan-grid{from{transform:translateY(-16%)}to{transform:translateY(16%)}}@keyframes intro-rise{from{transform:translateY(22px);opacity:0}to{transform:none;opacity:1}}@keyframes stage-enter{from{opacity:0;transform:scale(.9)}to{opacity:1;transform:scale(1)}}
.motion-ready:not([data-motion="paused"]) .reveal-pending:not(:focus-within):not(:target){opacity:0;transform:translateY(24px)}.motion-ready .reveal{transition:opacity .65s ease,transform .65s cubic-bezier(.24,.8,.25,1),border-color .25s ease,box-shadow .25s ease;transition-delay:var(--reveal-delay,0ms)}.motion-ready .reveal:focus-within,.motion-ready .reveal:target{opacity:1;transform:none;transition-delay:0ms}
html[data-motion="paused"] *,html[data-motion="paused"] *::before,html[data-motion="paused"] *::after{animation:none!important;transition:none!important;scroll-behavior:auto!important}html[data-motion="paused"] .reveal-pending{opacity:1!important;transform:none!important}html[data-motion="paused"] .scroll-progress{display:none}
@supports not (transform-style:preserve-3d){.logo-model{display:none}.logo-static{display:block}.logo-tilt{display:none}}
@media(max-width:850px){.hero-layout{grid-template-columns:1fr;gap:0;min-height:0}.hero-copy{padding-top:1rem}.hero{padding:3rem 0 2rem;min-height:0}.hero h1{font-size:clamp(4.5rem,14vw,7.5rem)}.logo-stage{--size:clamp(120px,32vw,200px);width:min(580px,100%);margin:0 auto;min-height:clamp(290px,66vw,445px);max-width:540px}.stage-orbit{width:70%}.stage-orbit.two{width:62%}.stage-orbit.three{width:44%}.stage-cross{inset:4% 7% 9%;width:86%;height:87%}.hero-bottom{margin-top:0}.stage-coordinate{bottom:15%;left:12%}.stage-caption{bottom:3%}}
@media(max-width:650px){html{scroll-padding-top:116px}nav{gap:.65rem}.brand-logo{width:23px;height:26px}.navlinks{gap:.6rem;justify-content:flex-start}.motion-control{font-size:.7rem;padding:.38rem .5rem}.hero:before{background:linear-gradient(110deg,#081015eb 8%,#10202884 72%,#142e3a7d),linear-gradient(0deg,#11171c 1%,transparent 37%),url('assets/ridgeline.jpg') center/cover}.hero h1{letter-spacing:-.065em;font-size:clamp(4rem,14vw,6rem);margin:.65rem 0 1.1rem}.hero p{font-size:1rem}.hero .buttons{margin:1rem 0}.hero .button{padding:.75rem .85rem;font-size:.87rem}.logo-stage{--size:clamp(110px,33vw,150px);min-height:290px}.stage-cross{border-radius:8px}.stage-caption{font-size:.56rem}.stage-coordinate,.stage-identifier{font-size:.53rem}.hero-bottom{font-size:.63rem;letter-spacing:.08em}section[id]{padding:2.8rem 0;scroll-margin-top:1.6rem}.feature{min-height:150px}.tower-rack{padding:1.5rem .3rem .6rem}}
@media(prefers-reduced-motion:reduce){*,*::before,*::after{animation:none!important;transition:none!important;scroll-behavior:auto!important}.reveal-pending{opacity:1!important;transform:none!important}.scroll-progress{display:none!important}.logo-tilt{transform:none!important}}
"""

CINEMATIC_JS = """
(() => {
  const root = document.documentElement;
  const toggle = document.getElementById('motion-toggle');
  const motionQuery = window.matchMedia('(prefers-reduced-motion: reduce)');
  const pointerQuery = window.matchMedia('(pointer: fine)');
  if (!toggle) return;
  let manuallyPaused = false;
  try { manuallyPaused = localStorage.getItem('be-showcase-motion') === 'paused'; } catch (_) {}
  const progress = document.querySelector('.scroll-progress span');
  const stage = document.querySelector('.logo-stage');
  const clearTilt = () => {
    if (!stage) return;
    stage.style.setProperty('--tilt-x', '0deg');
    stage.style.setProperty('--tilt-y', '0deg');
  };
  const effectivePause = () => manuallyPaused || motionQuery.matches;
  const updateMotion = () => {
    const paused = effectivePause();
    root.dataset.motion = paused ? 'paused' : 'active';
    toggle.setAttribute('aria-pressed', paused ? 'true' : 'false');
    toggle.textContent = motionQuery.matches ? 'Reduced motion' : paused ? 'Resume motion' : 'Pause motion';
    toggle.disabled = motionQuery.matches;
    if (paused) {
      clearTilt();
      document.querySelectorAll('.reveal-pending').forEach(el => el.classList.remove('reveal-pending'));
    }
  };
  toggle.hidden = false;
  updateMotion();
  root.classList.add('motion-ready');
  toggle.addEventListener('click', () => {
    if (motionQuery.matches) return;
    manuallyPaused = !manuallyPaused;
    try { localStorage.setItem('be-showcase-motion', manuallyPaused ? 'paused' : 'active'); } catch (_) {}
    updateMotion();
  });
  if (motionQuery.addEventListener) motionQuery.addEventListener('change', updateMotion);
  else if (motionQuery.addListener) motionQuery.addListener(updateMotion);
  if (!effectivePause() && 'IntersectionObserver' in window) {
    // Animate only presentation panels in view; never hide issue cards,
    // keyboard controls or content when JavaScript is unavailable.
    const targets = document.querySelectorAll('section > .eyebrow, section > h2, .feature, .gallery figure, .metric, .tower-group, .external');
    const observer = new IntersectionObserver(entries => {
      for (const entry of entries) if (entry.isIntersecting) {
        entry.target.classList.remove('reveal-pending');
        observer.unobserve(entry.target);
      }
    }, {threshold:0.06, rootMargin:'0px 0px 45px 0px'});
    targets.forEach((element, index) => {
      if (element.getBoundingClientRect().top > window.innerHeight + 20) {
        element.classList.add('reveal','reveal-pending');
        element.style.setProperty('--reveal-delay', ((index % 4) * 55)+'ms');
        observer.observe(element);
      }
    });
  }
  let pending = false;
  const updateProgress = () => {
    pending = false;
    if (!progress || effectivePause()) return;
    const max = root.scrollHeight - window.innerHeight;
    progress.style.transform = 'scaleX(' + Math.max(0,Math.min(1,max > 0 ? window.scrollY / max : 0)) + ')';
  };
  const queueProgress = () => {
    if (!pending) { pending = true; requestAnimationFrame(updateProgress); }
  };
  addEventListener('scroll', queueProgress, {passive:true});
  addEventListener('resize', queueProgress, {passive:true});
  queueProgress();
  if (stage) {
    stage.addEventListener('pointermove', event => {
      if (effectivePause() || !pointerQuery.matches || event.pointerType !== 'mouse') return;
      const bounds = stage.getBoundingClientRect();
      if (!bounds.width || !bounds.height) return;
      const x = Math.max(-1,Math.min(1,(event.clientX - bounds.left) / bounds.width * 2 - 1));
      const y = Math.max(-1,Math.min(1,(event.clientY - bounds.top) / bounds.height * 2 - 1));
      stage.style.setProperty('--tilt-x', (-y * 9).toFixed(2) + 'deg');
      stage.style.setProperty('--tilt-y', (x * 12).toFixed(2) + 'deg');
    }, {passive:true});
    stage.addEventListener('pointerleave', clearTilt);
    stage.addEventListener('pointercancel', clearTilt);
    document.addEventListener('visibilitychange', () => { if (document.hidden) clearTilt(); });
  }
})();
"""


def logo_stage():
    return f"""<div class="logo-stage" aria-hidden="true">
<div class="stage-grid"></div><div class="stage-halo"></div><div class="stage-orbit"></div><div class="stage-orbit two"></div><div class="stage-orbit three"></div><div class="stage-cross"></div><div class="stage-light"></div><div class="logo-floor"></div>
<span class="stage-identifier">BE / 001 · LOGOMARK</span><span class="stage-coordinate">X · Y · Z</span>
<div class="logo-static">{LOGO_VECTOR}</div>
<div class="logo-tilt"><div class="logo-float"><div class="logo-model">
<div class="logo-face front"></div><div class="logo-face right"></div><div class="logo-face top"></div><div class="logo-face back"></div><div class="logo-face left"></div><div class="logo-face bottom"></div>
</div></div></div>
<span class="stage-caption">BLACK ENGINE / 3D logo study</span></div>"""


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
{seo_head()}<style>{CSS}{CINEMATIC_CSS}{NAV_CSS}</style></head>
<body><a class="skip-link" href="#main">Skip to content</a><div class="scroll-progress" aria-hidden="true"><span></span></div>
<nav class="site-nav" aria-label="Site navigation"><a class="brand" href="#main"><span class="brand-logo">{LOGO_VECTOR}</span>BLACK ENGINE</a><div class="navlinks site-links">{navigation_links()}<button type="button" class="motion-control" id="motion-toggle" aria-pressed="false" hidden>Pause motion</button></div></nav>
<main id="main"><header class="hero"><div class="shell"><div class="hero-layout"><div class="hero-copy"><div class="eyebrow">Independent game engine / C++23 / Development preview</div><h1>Black<span>Engine.</span></h1><p>A native, open-source game engine and real-time renderer. Built to make complex geometry, atmospheric worlds and interactive editing reproducible, inspectable and measurable.</p><div class="buttons"><a class="button primary" href="{DOWNLOAD}">Download Project Horizon ↓</a><a class="button" href="{base}">Explore source ↗</a><a class="button" href="site-map.html">Explore all pages →</a></div><p class="hero-note">Project Horizon preview · Windows x64 · 201.44 MB release ZIP. Includes the public mountain-base world; development editor features may be newer than this release.</p></div>{logo_stage()}</div><div class="hero-bottom"><span class="status">Project Horizon · real preview capture</span><a class="down" href="#engine">Explore the engine</a><span>Open source · Windows preview</span></div></div></header>
<div class="shell">
<section id="engine"><div class="eyebrow">01 / Architecture</div><h2>Built from the ground up.</h2><p class="muted">Native Vulkan and Direct3D 12 are the primary rendering targets. Experimental browser and CPU paths are developed with separate qualification, not interchangeable capability claims.</p><div class="architecture">
<article class="feature"><span class="feature-icon" aria-hidden="true"></span><span class="n">01 — Geometry</span><h3>Black Mesh</h3><p>Clustered virtual geometry, LOD, streaming and incremental world-mesh processing.</p><a class="feature-link" href="black-mesh.html">Black Mesh technology →</a><a class="feature-link" href="geometry.html">Launch interactive 3D geometry lab →</a></article>
<article class="feature"><span class="feature-icon two" aria-hidden="true"></span><span class="n">02 — Lighting</span><h3>Black Horizon</h3><p>PBR, HDR, sky, clouds, atmosphere, shadow and lighting research.</p><a class="feature-link" href="black-horizon.html">Black Horizon technology →</a></article>
<article class="feature"><span class="feature-icon three" aria-hidden="true"></span><span class="n">03 — Authoring</span><h3>Native level editor</h3><p>Individual entity selection, transforms, hierarchy tools and portable .beproject scene data in development.</p><a class="feature-link" href="editor.html">Explore the native editor →</a></article>
<article class="feature"><span class="feature-icon four" aria-hidden="true"></span><span class="n">04 — Platforms</span><h3>Tested, not assumed</h3><p>Separate CPU contracts, software graphics qualification, native hardware evidence and browser experiments.</p><a class="feature-link" href="platforms.html">Platform capabilities →</a></article></div></section>
<section id="horizon"><div class="eyebrow">02 / Project Horizon</div><h2>Mountain Base.</h2><p class="muted">Real captures from the published development preview, not concept art. Read the release notes for exact platform requirements and known limitations.</p><div class="gallery">
<figure><img src="assets/roof.jpg" alt="Project Horizon mountain-base rooftop overlooking mountains" loading="lazy" width="1920" height="1080"><figcaption>Project Horizon · rooftop view</figcaption></figure>
<figure><img src="assets/operations.jpg" alt="Project Horizon mountain-base operations area" loading="lazy" width="1920" height="1080"><figcaption>Project Horizon · operations area</figcaption></figure></div><div class="buttons"><a class="button primary" href="{DOWNLOAD}">Download Windows preview</a><a class="button" href="{RELEASE}">Release details ↗</a><a class="button" href="{base}/wiki">Documentation ↗</a><a class="button" href="horizon.html">Project Horizon details →</a></div></section>
<section id="benchmarks"><div class="eyebrow">03 / Evidence</div><h2>Measured progress.</h2>{benchmarks_section(benchmarks, benchmark_date)}<div class="buttons"><a class="button" href="benchmarks.html">Full benchmark evidence →</a></div></section>
<section id="issues"><div class="eyebrow">04 / Public issue register</div><h2>What still needs work.</h2><p class="muted">Public, reviewable findings and feature gaps. Open or untriaged records are not automatically reproduced defects. Local evidence is not published CI qualification; reported observations are distinguished from confirmed fixes.</p>{issue_section(issues, issue_date)}{external_issues_section(external_issues)}<div class="buttons"><a class="button" href="issues.html">Dedicated issue register →</a></div></section>
<section id="ci"><div class="eyebrow">05 / Continuous integration</div><h2>Latest public workflow runs.</h2><p class="muted">Latest reported <code>main</code> run per workflow. Results may belong to different exact commits. A skipped or cancelled job is not a pass, and CI does not imply physical GPU qualification.</p>{ci_section(repo, rows)}<div class="buttons"><a class="button" href="ci.html">Full CI metadata / timestamps</a><a class="button" href="{base}/actions">Live Actions ↗</a></div></section>
</div></main><footer><div class="shell"><span>BLACK ENGINE · Development preview · Open source</span><span><a href="{base}">Repository</a> · <a href="{base}/issues">GitHub issues</a> · <a href="{base}/wiki">Wiki</a> · <a href="site-map.html">All pages</a> · <a href="sitemap.xml">Sitemap</a> · <a href="llms.txt">AI-readable guide</a></span></div></footer><script>{CINEMATIC_JS}{JS}</script></body></html>"""


def evidence_pages(out: Path, issues, issue_date, benchmarks, bench_date, external):
    method = (
        '<section><h2>Read the evidence correctly</h2><div class="architecture">'
        '<article class="feature"><h3>Controlled comparison</h3><p>Ratios compare two paths within the same fixture and run. A microbenchmark measures a workload, not overall frame rate.</p></article>'
        '<article class="feature"><h3>Exact data and recovery</h3><p>Size reductions use actual archive bytes; incremental encoding checks exact prior output and does not imply disk-write throughput.</p></article>'
        '<article class="feature"><h3>Software versus hardware</h3><p>WARP, Lavapipe and SwiftShader evidence is software graphics correctness. It does not establish physical GPU speed or all-driver reliability.</p></article>'
        '<article class="feature"><h3>Repository scale</h3><p>Tracked physical lines include documentation, fixtures and generated data. The engineering subtotal includes comments and blanks, not just handwritten code.</p></article></div></section>'
    )
    benchmark_body = (
        '<section><h2>Published measurements</h2>' + benchmarks_section(benchmarks, bench_date) + '</section>' + method +
        '<section><h2>Reproduce and review</h2><p>Review the exact workload, platform and comparison before interpreting a number. The measured project archive is distinct from the older downloadable preview and from the native engine binary.</p>'
        '<p><a href="https://github.com/kiacoder/black-engine/blob/main/docs/PUBLIC_BENCHMARKS.md">Full benchmark register</a> · '
        '<a href="https://github.com/kiacoder/black-engine/blob/main/docs/PUBLIC_BENCHMARKS.json">Machine-readable data</a> · '
        '<a href="https://github.com/kiacoder/black-engine/blob/main/docs/REPOSITORY_SIZE.md">Repository counting method</a> · '
        '<a href="ci.html">Current CI evidence</a></p></section>'
    )
    (out / "benchmarks.html").write_text(detail_page("benchmarks", "Measured engineering evidence", "Benchmarks and size",
        "Read real Black Engine engineering measurements with explicit workload and qualification scope. No whole-engine FPS claim follows from an isolated benchmark.",
        benchmark_body, extra_css=CSS), encoding="utf-8")
    statuses = '<section><h2>How findings are classified</h2><div class="architecture"><article class="feature"><h3>Open / untriaged</h3><p>Reported defect, improvement or qualification gap; not necessarily independently reproduced.</p></article><article class="feature"><h3>Local verified</h3><p>Scope passed locally; additional hosted or backend qualification is still pending.</p></article><article class="feature"><h3>Fixed</h3><p>Verified scoped published repair. Does not imply complete subsystem conformance.</p></article><article class="feature"><h3>Partial / historical</h3><p>Some evidence remains unresolved, disputed or retained for comparison. Original severity is not a current security score.</p></article></div></section>'
    issue_body = ('<section><h2>All public bug towers</h2>' + issue_section(issues, issue_date) + external_issues_section(external) + '</section>' + statuses +
        '<section><h2>Report and track</h2><p>Use stable record IDs and reproducible evidence. The public register intentionally omits raw audit data and sensitive reproduction details.</p><p><a href="https://github.com/kiacoder/black-engine/issues/11">GitHub tracking issue</a> · <a href="https://github.com/kiacoder/black-engine/blob/main/docs/PUBLIC_ISSUES.json">Machine-readable register</a> · <a href="contribute.html">Contribution guide</a></p></section>')
    (out / "issues.html").write_text(detail_page("issues", "Transparent engineering register", "Known issues and towers",
        "Follow the open and completed engineering records by subsystem and original audit severity. Inspect a block or search the list to find a stable ID.",
        issue_body, extra_css=CSS, script=JS), encoding="utf-8")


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
    # Copy only the twelve already-public v63 preview stills and silent montage from fixed tracked paths.
    for name in ASSETS:
        shutil.copyfile(root / "docs" / "media" / "project-horizon" / name, asset_dir / name)
    output.write_text(render_showcase(repo, rows, issues, issue_date, benchmarks, bench_date, external), encoding="utf-8")
    write_seo_files(output.parent, root)
    from render_public_geometry_demo import write_geometry_demo
    write_geometry_demo(output.parent)
    from render_public_technology import write_technology_pages
    from render_public_discover import write_discover_pages
    write_technology_pages(output.parent)
    write_discover_pages(output.parent)
    evidence_pages(output.parent, issues, issue_date, benchmarks, bench_date, external)
    write_site_directory(output.parent)
    print(f"Rendered showcase: {len(issues)} public issue records, {len(benchmarks)} benchmark records")


def self_test():
    sample = normalize_issues([
        {"id":"TEST-1", "area":"gpu", "title":"<Test & issue>", "severity":"critical", "status":"Open", "summary":"Safe summary", "private":"PRIVATE_SENTINEL"},
        {"id":"TEST-2", "tower":"test", "title":"Resolved finding", "severity":"medium", "status":"fixed"},
    ])
    page = render_showcase("kiacoder/black-engine", [], sample, "2026-12-29", [{"label":"Bench & test", "value":"6.5x", "detail":"CPU only", "scope":"single controlled sample"}], "2026-12-29")
    assert page.count('class="cube"') == 2 and page.count('class="issue"') == 2
    assert page.count('class="logo-face ') == 6 and 'id="motion-toggle"' in page
    assert 'href="editor.html"' in page and 'href="geometry.html"' in page and 'href="sitemap.xml"' in page
    assert "prefers-reduced-motion" in page and "polygon points=\"510,177 780,329 513,482 243,330\"" in page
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
        from render_public_ci_status import render
        (args.preview.parent / "ci.html").write_text(render("kiacoder/black-engine", []), encoding="utf-8")
        if args.preview.name == "index.html":
            from render_public_site_pages import validate_site
            validate_site(args.preview.parent)
    else:
        parser.error("Use --self-test or --preview")
