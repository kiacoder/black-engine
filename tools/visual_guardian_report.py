"""BVG forensic reporting: evidence hashes, stable regression ledger, local HTML."""
import hashlib
import html
import json
from pathlib import Path


def digest(path):
    h=hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda:f.read(1024*1024),b""):
            h.update(chunk)
    return h.hexdigest()


def ledger(current, previous):
    """Compare like-for-like requirements only. Never promote a baseline."""
    if current["profile"]!=previous["profile"] or current["resolution"]!=previous["resolution"]:
        raise ValueError("previous report uses a different profile or resolution")
    def index(r):
        out={}
        for c in r["checks"]:
            key=c["id"]
            if key in out: raise ValueError("duplicate check id: "+key)
            out[key]=c
        return out
    a,b=index(previous),index(current)
    result={k:[] for k in ("regressions","recoveries","persistent_failures","persistent_passes","new_checks","not_retested","changed_requirements")}
    for key in sorted(a.keys()|b.keys()):
        if key not in a: group="new_checks"
        elif key not in b: group="not_retested"
        elif a[key]["requirement"]!=b[key]["requirement"]: group="changed_requirements"
        elif a[key]["status"]=="PASS" and b[key]["status"]=="FAIL": group="regressions"
        elif a[key]["status"]=="FAIL" and b[key]["status"]=="PASS": group="recoveries"
        elif b[key]["status"]=="FAIL": group="persistent_failures"
        else: group="persistent_passes"
        result[group].append(key)
    return result


def write_report(output, report):
    output=Path(output)
    esc=lambda x:html.escape(str(x),quote=True)
    lines=["<!doctype html><html lang='en'><meta charset='utf-8'>",
           "<title>Black Visual Guardian</title>",
           "<style>body{font:15px system-ui;max-width:1100px;margin:32px auto;padding:0 20px;background:#111720;color:#e3eaf3}table{border-collapse:collapse;width:100%}td,th{padding:10px;text-align:left;border-bottom:1px solid #354050}th{background:#202a38}.FAIL{color:#ff9999}.PASS{color:#9fe0bb}img{max-width:220px;max-height:140px;border:1px solid #566}code{overflow-wrap:anywhere}details{margin:8px 0}</style>",
           "<h1>Black Visual Guardian</h1>",
           f"<p class='{esc(report['status'])}'>{esc(report['status'])}: {report['passed']} passed, {report['failed']} failed</p>",
           f"<p>{esc(report['profile'])} / {esc(report['resolution'])}</p>"]
    if "ledger" in report:
        lines.append("<h2>Regression ledger</h2>")
        for k,v in report["ledger"].items():
            lines.append(f"<details><summary>{esc(k.replace('_',' '))}: {len(v)}</summary><code>{esc(', '.join(v))}</code></details>")
    if (output/"lighting-overlay.png").is_file():
        lines.append("<h2>Lighting forensics</h2><p>Red pixels are candidates for review, not certified physical errors. <a style='color:#a7cef5' href='lighting-overlay.png'>Open combined lighting overlay</a></p>")
    lines.append("<h2>Checks</h2><table><thead><tr><th>Check / stage</th><th>Status</th><th>Measurement</th><th>Requirement</th><th>Failure mask</th></tr></thead><tbody>")
    for c in sorted(report["checks"],key=lambda x:(x["status"]!="FAIL",x["id"])):
        mask=c.get("diagnostic_mask")
        picture=""
        if mask and Path(mask).name==mask and (output/mask).is_file():
            picture=f"<a href='{esc(mask)}'><img src='{esc(mask)}' alt='Affected pixels'></a>"
        detail=c.get("detail",{})
        if isinstance(detail,dict) and "largest_regions" in detail:
            picture+="<details><summary>"+esc(detail["component_count"])+" components</summary><code>"+esc(json.dumps(detail["largest_regions"],indent=1))+"</code></details>"
        label=esc(c.get("kind","invariant"))
        if c.get("kind")=="lighting_review":label+=" (candidate, not proven defect)"
        lines.append(f"<tr><td><strong>{esc(c['id'])}</strong><br>{esc(c['stage'])}<br>{label}</td><td class='{esc(c['status'])}'>{esc(c['status'])}</td><td>{esc(c['measured'])}</td><td>{esc(c['requirement'])}</td><td>{picture}</td></tr>")

    lines.append("</tbody></table><h2>Evidence</h2><p><a style='color:#a7cef5' href='report.json'>Machine-readable JSON and SHA-256 fingerprints</a></p><p>Checks are fixture-specific. A pass is not proof of photorealism.</p></html>")
    (output/"report.html").write_text("\n".join(lines),encoding="utf-8")
