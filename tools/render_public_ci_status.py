"""Publish an allowlisted snapshot of public GitHub Actions workflow runs.

No source logs, jobs, artifacts, local audit data, environment values or raw
API payloads belong in the site. The display is not hardware qualification.
"""
from __future__ import annotations

from render_public_seo import seo_head
from render_public_site_pages import NAV_CSS, site_navigation

import argparse
from datetime import datetime
import html
import json
import os
from pathlib import Path
import re
import urllib.parse
import urllib.request


REPO = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+")
SHA = re.compile(r"[0-9a-f]{40}")
STAMP = re.compile(r"\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z")
PUBLISHER = ".github/workflows/public-ci-status.yml"
WAITING = {
    "queued": "Queued", "in_progress": "In progress", "requested": "Requested",
    "waiting": "Waiting", "pending": "Pending",
}
CONCLUSIONS = {
    "success": ("Success", "success"),
    "failure": ("Failure", "failure"),
    "cancelled": ("Cancelled", "other"),
    "skipped": ("Skipped", "other"),
    "neutral": ("Neutral", "other"),
    "timed_out": ("Timed out", "failure"),
    "startup_failure": ("Startup failure", "failure"),
    "action_required": ("Action required", "pending"),
    "stale": ("Stale", "other"),
}


def valid_repo(repo):
    if not REPO.fullmatch(repo):
        raise ValueError("Invalid public repository identifier")
    return repo


def integer_id(value):
    if type(value) is not int or value <= 0:
        raise ValueError("Invalid public Actions identifier")
    return value


def timestamp(value):
    if isinstance(value, str) and STAMP.fullmatch(value):
        try:
            datetime.strptime(value, "%Y-%m-%dT%H:%M:%SZ")
            return value
        except ValueError:
            pass
    return "Not reported"


def public_get(repo, path, token):
    url = f"https://api.github.com/repos/{valid_repo(repo)}{path}"
    request = urllib.request.Request(url, headers={
        "Accept": "application/vnd.github+json",
        "Authorization": f"Bearer {token}",
        "X-GitHub-Api-Version": "2022-11-28",
        "User-Agent": "Black-Engine-public-CI-status",
    })
    with urllib.request.urlopen(request, timeout=30) as response:
        return json.load(response)


def collect(repo, get):
    """Return only explicit display fields; require the repository to be public."""
    metadata = get(repo, "")
    if metadata.get("private") is not False or metadata.get("visibility") != "public":
        raise ValueError("Refusing to publish status for a non-public repository")
    if str(metadata.get("full_name", "")).casefold() != repo.casefold():
        raise ValueError("Public repository identity mismatch")
    rows = []
    for page in range(1, 11):
        data = get(repo, f"/actions/workflows?per_page=100&page={page}")
        workflows = data["workflows"]
        if not isinstance(workflows, list):
            raise ValueError("Invalid public workflow list")
        for workflow in workflows:
            if workflow.get("path") == PUBLISHER:
                continue
            workflow_id = integer_id(workflow["id"])
            name = workflow["name"]
            if not isinstance(name, str) or not name.strip():
                raise ValueError("Missing public workflow name")
            query = urllib.parse.urlencode({"branch": "main", "per_page": 1})
            data = get(repo, f"/actions/workflows/{workflow_id}/runs?{query}")
            runs = data["workflow_runs"]
            if not isinstance(runs, list):
                raise ValueError("Invalid public workflow run list")
            if not runs:
                rows.append({"name": name, "run": None})
                continue
            run = runs[0]
            if run.get("head_branch") != "main":
                raise ValueError("Public Actions response is not a main-branch run")
            head_sha = run["head_sha"]
            if not isinstance(head_sha, str) or not SHA.fullmatch(head_sha):
                raise ValueError("Invalid public commit SHA")
            state, style = run_state(run)
            rows.append({"name": name, "run": {
                "id": integer_id(run["id"]), "sha": head_sha,
                "state": state, "style": style,
                "created": timestamp(run.get("created_at")),
                "updated": timestamp(run.get("updated_at")),
            }})
        if len(workflows) < 100:
            break
    else:
        raise ValueError("Public workflow listing exceeded bounded pagination")
    return sorted(rows, key=lambda row: row["name"].casefold())


def run_state(run):
    status = run.get("status")
    if status in WAITING:
        return WAITING[status], "pending"
    if status == "completed":
        return CONCLUSIONS.get(run.get("conclusion"), ("Unknown conclusion", "other"))
    return "Unknown status", "other"


def render(repo, rows):
    base = f"https://github.com/{valid_repo(repo)}"
    e = html.escape
    rendered = []
    for row in rows:
        name = e(row["name"])
        run = row["run"]
        if run is None:
            rendered.append(
                f'<tr><th scope="row">{name}</th><td><span class="other">No main run reported</span>'
                '</td><td>Not reported</td><td>Not reported</td><td>Not reported</td></tr>'
            )
            continue
        run_id = integer_id(run["id"])
        sha = run["sha"]
        rendered.append(
            f'<tr><th scope="row"><a href="{base}/actions/runs/{run_id}">{name}</a></th>'
            f'<td><span class="{e(run["style"])}">{e(run["state"])}</span></td>'
            f'<td class="commit"><a href="{base}/commit/{sha}"><code>{sha}</code></a></td>'
            f'<td>{e(run["created"])}</td><td>{e(run["updated"])}</td></tr>'
        )
    if not rendered:
        rendered.append('<tr><td colspan="5">No public workflow runs reported.</td></tr>')
    table = "\n".join(rendered)
    return f"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
{seo_head("ci")}
<style>
:root {{color-scheme:light; font-family:system-ui,sans-serif; color:#172026; background:#e2e7e9;}}
body {{max-width:1180px; margin:0 auto; padding:2rem clamp(1rem,4vw,3rem);}}
h1 {{font-size:clamp(2rem,4.5vw,3.8rem); margin:.6rem 0;}}
p {{line-height:1.55; max-width:76ch;}}
.tag {{letter-spacing:.13em; text-transform:uppercase; font:600 .85rem ui-monospace,monospace;}}
a {{color:#174a70; text-underline-offset:3px;}}
.table-wrap {{overflow-x:auto; background:#f7f9fa; border:1px solid #aeb9bf; border-radius:8px;}}
table {{border-collapse:collapse; text-align:left; width:100%; min-width:850px;}}
caption {{text-align:left; font-size:1.05rem; font-weight:700; padding:1rem;}}
th,td {{padding:.85rem; border-top:1px solid #c9d2d7; vertical-align:top;}}
thead {{background:#d4dde2;}}
td {{font-size:.875rem;}}
.commit {{overflow-wrap:anywhere; min-width:14rem;}}
.success,.failure,.pending,.other {{display:inline-block; font-weight:700; padding:.22rem .5rem; border-radius:4px;}}
.success {{color:#14572b; background:#d8eadc;}}
.failure {{color:#861b18; background:#f3d9d7;}}
.pending {{color:#694205; background:#ffdf9a;}}
.other {{color:#344750; background:#dce4e8;}}
{NAV_CSS}
</style>
</head>
<body>
{site_navigation("ci")}
<header>
<p class="tag">Black Engine / Public GitHub Actions</p>
<h1>Continuous integration status</h1>
<p>Latest reported <code>main</code> run per public workflow, fetched from the GitHub Actions API at publication. Each row identifies its own exact commit; different workflows may have run on different commits. Pending, skipped and cancelled runs are not successes.</p>
<p><a href="./">Black Engine showcase</a> · <a href="editor.html">Native editor</a> · <a href="{base}/actions">View live GitHub Actions</a> · <a href="{base}">Source repository</a></p>
</header>
<main>
<div class="table-wrap">
<table>
<caption>Public workflow runs (UTC)</caption>
<thead><tr><th scope="col">Workflow / run</th><th scope="col">Status</th><th scope="col">Commit</th><th scope="col">Created</th><th scope="col">Updated</th></tr></thead>
<tbody>{table}</tbody>
</table>
</div>
<p>This is a periodically updated snapshot, not an aggregate verdict on the latest commit. It reports workflow metadata only, not job-level pass counts, physical GPU availability, hardware qualification, or production readiness. The status-publishing workflow is omitted to avoid reporting its own in-progress deployment.</p>
</main>
</body>
</html>
"""


def self_test():
    repo = "kiacoder/black-engine"
    synthetic_name = '<Public & workflow>'
    outcomes = [
        ("in_progress", None, "In progress"), ("queued", None, "Queued"),
        ("completed", "success", "Success"), ("completed", "failure", "Failure"),
        ("completed", "cancelled", "Cancelled"), ("completed", "skipped", "Skipped"),
    ]
    workflows = [
        {"id": i + 1, "name": f"{synthetic_name} {i}", "path": "unused"}
        for i in range(len(outcomes))
    ] + [{"id": 99, "name": "Publisher", "path": PUBLISHER},
         {"id": 98, "name": "No run", "path": "unused"}]

    def fake_get(_, path):
        if not path:
            return {"private": False, "visibility": "public", "full_name": repo}
        if path.startswith("/actions/workflows?"):
            return {"workflows": workflows}
        workflow_id = int(path.split("/")[3])
        if workflow_id == 98:
            return {"workflow_runs": []}
        status, conclusion, _ = outcomes[workflow_id - 1]
        return {"workflow_runs": [{
            "id": workflow_id, "head_branch": "main", "head_sha": "a" * 40,
            "status": status, "conclusion": conclusion, "created_at": "2026-01-02T03:04:05Z",
            "updated_at": "2026-01-02T03:05:05Z", "html_url": "https://example.invalid",
            "logs_url": "PRIVATE_LOG_SENTINEL", "path": "PRIVATE_PATH_SENTINEL",
        }]}

    rows = collect(repo, fake_get)
    assert len(rows) == len(outcomes) + 1
    page = render(repo, rows)
    for _, _, status in outcomes:
        assert f">{status}</span>" in page
    assert "No main run reported" in page
    assert "&lt;Public &amp; workflow&gt;" in page and synthetic_name not in page
    assert "PRIVATE_LOG_SENTINEL" not in page and "PRIVATE_PATH_SENTINEL" not in page
    assert "https://example.invalid" not in page and "Publisher" not in page
    assert f"{repo}/actions/runs/1" in page and "/commit/" + "a" * 40 in page
    assert timestamp("2026-99-31T12:00:00Z") == "Not reported"
    try:
        collect(repo, lambda *_: {"private": True, "visibility": "private"})
    except ValueError:
        pass
    else:
        raise AssertionError("Private repositories must be rejected")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--output", type=Path)
    parser.add_argument("--showcase", type=Path, help="Build public-only showcase using the same workflow snapshot")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        print("Public status renderer self-test passed")
        return
    if args.output is None:
        parser.error("--output is required unless running --self-test")
    repo = valid_repo(os.environ["GITHUB_REPOSITORY"])
    token = os.environ["GITHUB_TOKEN"]
    rows = collect(repo, lambda repository, path: public_get(repository, path, token))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(render(repo, rows), encoding="utf-8")
    print(f"Rendered {len(rows)} public workflow status rows")
    if args.showcase is not None:
        from render_public_showcase import build_showcase
        build_showcase(repo, rows, args.showcase)
        from render_public_site_pages import validate_site
        validate_site(args.showcase.parent)


if __name__ == "__main__":
    main()
