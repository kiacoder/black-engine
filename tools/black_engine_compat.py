#!/usr/bin/env python3
"""Offline Black Engine preview provenance, package integrity and lock checks."""
from __future__ import annotations

import argparse
import fnmatch
import hashlib
import os
import json
from pathlib import Path
import re
import subprocess
import urllib.request

from cli_diagnostics import parse_cli, get_logger

SCHEMA = 1
PREVIEW = "development-preview"
ENTRYPOINTS = ("engine/black_math.h", "engine/mesh.h", "engine/renderer.h",
               "engine/scene.h", "engine/rhi/rhi_device.h", "engine/rhi/rhi_types.h",
               "engine/black_echo.h", "engine/black_echo_scene.h",
               "engine/black_intelligence.h", "engine/black_intelligence_provider.h")
HEX = re.compile(r"[0-9a-f]{64}")
REV = re.compile(r"(?:[0-9a-f]{40}|[0-9a-f]{64})")
BUILD_FIELDS = ("platform", "architecture", "compiler", "configuration", "runtime")
UPSTREAM = "https://api.github.com/repos/kiacoder/black-engine/commits/main"
ARCHIVE_FILE_LIMIT = 50000
ARCHIVE_BYTE_LIMIT = 8 * 1024**3
CHANGE_VALUES = {
    "source_api": {"unknown", "unchanged", "additive", "breaking"},
    "binary_abi": {"unknown", "unchanged", "rebuild-required", "breaking"},
    "serialized_format": {"unknown", "unchanged", "backward-compatible", "breaking"},
    "behavior": {"unknown", "compatible", "breaking"},
}


def unique(pairs):
    out = {}
    for key, value in pairs:
        if key in out:
            raise ValueError(f"duplicate JSON key: {key}")
        out[key] = value
    return out


def load(path):
    if path.stat().st_size > 4 * 1024 * 1024:
        raise ValueError("metadata exceeds 4 MiB")
    return json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique)


def canonical(obj):
    return json.dumps(obj, sort_keys=True, ensure_ascii=False,
                      separators=(",", ":"), allow_nan=False).encode("utf-8")


def fingerprint(obj):
    return hashlib.sha256(canonical(obj)).hexdigest()


def write_new(path, obj):
    # Exclusive creation: never replace an active consumer lock or manifest.
    with path.open("x", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(obj, sort_keys=True, indent=2, ensure_ascii=False,
                           allow_nan=False) + "\n")


def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args],
                                   stderr=subprocess.PIPE, timeout=30,
                                   env={**os.environ,"GIT_OPTIONAL_LOCKS":"0"})


def git_diff_dirty(repo,staged=False):
    args=["git","-C",str(repo),"-c","core.safecrlf=false","diff","--quiet",
          "--no-ext-diff","--no-textconv","--ignore-submodules=none"]
    if staged:args.append("--cached")
    result=subprocess.run(args+["--"],stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=120,
                          env={**os.environ,"GIT_OPTIONAL_LOCKS":"0"})
    if result.returncode not in (0,1):
        raise subprocess.CalledProcessError(result.returncode,args,stderr=result.stderr)
    return result.returncode==1


def checkout_clean(repo):
    # Git status can report stale stat/line-ending churn on a shared Windows/WSL
    # checkout. Compare Git-normalized content, staged changes and untracked
    # files explicitly; do not refresh or modify a consumer index ourselves.
    # Check inexpensive dirty categories first and stop at the first difference.
    return not (git_diff_dirty(repo,staged=True) or
                git(repo,"ls-files","--others","--exclude-standard","-z") or
                git_diff_dirty(repo))


def source_manifest(repo, revision="HEAD"):
    repo = repo.resolve(strict=True)
    # Resolve locally; no network, checkout or repository mutation.
    if revision.startswith("-"):
        raise ValueError("revision must not start with '-'")
    sha = git(repo, "rev-parse", "--verify", revision + "^{commit}").decode().strip()
    if not REV.fullmatch(sha):
        raise ValueError("invalid commit identity")
    tree = git(repo, "rev-parse", sha + "^{tree}").decode().strip()
    cmake = git(repo, "show", sha + ":CMakeLists.txt").decode("utf-8")
    match = re.search(r"project\(BlackEngine\s+VERSION\s+(\d+\.\d+\.\d+)", cmake)
    if not match:
        raise ValueError("BlackEngine project version not found")
    records = []
    for row in git(repo, "ls-tree", "-r", "-z", sha, "--", "engine").split(b"\0"):
        if not row:
            continue
        meta, name = row.split(b"\t", 1)
        path = name.decode("utf-8")
        if path.endswith((".h", ".hpp", ".inl")):
            records.append([path, meta.decode("ascii")])
    if not records:
        raise ValueError("no tracked engine headers")
    existing = {r[0] for r in records}
    head = git(repo, "rev-parse", "HEAD").decode().strip()
    clean = None if head != sha else checkout_clean(repo)
    return {"schema": SCHEMA, "kind": "source", "channel": PREVIEW,
            "source": {"revision": sha, "tree": tree, "product_version": match.group(1),
                       "observed_checkout_clean": clean,
                       "header_fingerprint": fingerprint(sorted(records)),
                       "preview_entrypoints": [p for p in ENTRYPOINTS if p in existing]},
            "capabilities": {}}


def digest_file(path):
    h = hashlib.sha256()
    size = 0
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            size += len(chunk)
            h.update(chunk)
    return {"sha256": h.hexdigest(), "bytes": size}


def safe_pattern(pattern):
    return bool(pattern and len(pattern) <= 128 and "/" not in pattern and
                "\\" not in pattern and ":" not in pattern and ".." not in pattern)


def inventory(root, patterns):
    root = root.resolve(strict=True)
    if not root.is_dir() or not patterns or any(not safe_pattern(p) for p in patterns):
        raise ValueError("artifact root or leaf patterns invalid")
    entries = {}
    matched = set()
    for path in sorted(root.iterdir(), key=lambda p: p.name):
        matches = {p for p in patterns if fnmatch.fnmatchcase(path.name, p)}
        if not matches:
            continue
        matched.update(matches)
        if path.is_symlink() or not path.is_file() or path.resolve().parent != root:
            raise ValueError(f"non-regular artifact: {path.name}")
        entries[path.name] = digest_file(path)
    if not entries or matched != set(patterns):
        raise ValueError("artifact inventory is empty or a declared pattern matched nothing")
    return entries


def safe_archive_path(name):
    if not isinstance(name,str) or not name or len(name)>1024 or "\\" in name or ":" in name or any(ord(c)<32 for c in name):
        return False
    parts=name.split("/")
    reserved={"con","prn","aux","nul",*{f"com{i}" for i in range(1,10)},*{f"lpt{i}" for i in range(1,10)}}
    return all(part not in {"",".",".."} and not part.endswith(("."," ")) and
               not any(c in part for c in '<>"|?*') and part.split('.')[0].casefold() not in reserved for part in parts)


def archive_inventory(root):
    root=root.resolve(strict=True)
    if not root.is_dir():
        raise ValueError("archive root must be a directory")
    entries={}
    folded=set()
    total=0
    def unreadable(error):
        raise error
    for directory, dirs, files in os.walk(root,followlinks=False,onerror=unreadable):
        for name in sorted(dirs+files):
            entry=Path(directory)/name
            relative=entry.relative_to(root).as_posix()
            if (not safe_archive_path(relative) or entry.is_symlink() or
                getattr(entry,"is_junction",lambda:False)() or not entry.resolve().is_relative_to(root)):
                raise ValueError("source archive contains unsafe path or link")
            if relative.casefold() in folded:
                raise ValueError("source archive contains case-colliding paths")
            folded.add(relative.casefold())
            if len(folded)>ARCHIVE_FILE_LIMIT:
                raise ValueError("source archive exceeds entry cap")
            if name==".git":
                raise ValueError("source archive must not contain Git metadata")
            if entry.is_dir():
                continue
            if not entry.is_file():
                raise ValueError("source archive contains non-regular file")
            size=entry.stat().st_size
            total+=size
            if total>ARCHIVE_BYTE_LIMIT:
                raise ValueError("source archive exceeds byte cap")
            info=digest_file(entry)
            if info["bytes"]!=size:
                raise ValueError("source archive changed during inventory")
            entries[relative]=info
    if not entries or "CMakeLists.txt" not in entries:
        raise ValueError("source archive must include CMakeLists.txt")
    return entries


def archive_manifest(source,root):
    source=validate(source)
    if source["kind"]!="source" or source["source"].get("observed_checkout_clean") is False:
        raise ValueError("archive requires a committed source identity")
    return validate({"schema":SCHEMA,"kind":"archive","channel":PREVIEW,
                     "source":source["source"],"archive_files":archive_inventory(root),
                     "capabilities":source["capabilities"]})


def validated_review(before,after,classes,evidence,migration):
    a=validate(before)["source"];b=validate(after)["source"]
    if set(classes)!=set(CHANGE_VALUES) or any(v not in CHANGE_VALUES[k] for k,v in classes.items()):
        raise ValueError("invalid compatibility change classification")
    if any(v!="unknown" for v in classes.values()) and not evidence.strip():
        raise ValueError("reviewed classification requires evidence")
    if any(v=="breaking" for v in classes.values()) and not migration.strip():
        raise ValueError("breaking classification requires migration guidance")
    return {"schema":SCHEMA,"kind":"reviewed-change","before":a["revision"],"after":b["revision"],
            "before_tree":a["tree"],"after_tree":b["tree"],"classes":classes,
            "evidence":evidence,"migration":migration,"authority":"reviewer-declared-not-independent-certification"}


def upstream_status(local_revision,allow_network):
    if not allow_network:
        raise ValueError("explicit --allow-network required; no network request made")
    if not isinstance(local_revision,str) or not REV.fullmatch(local_revision):
        raise ValueError("local revision must be an exact SHA")
    request=urllib.request.Request(UPSTREAM,headers={"User-Agent":"BlackEngine-compat-preview","Accept":"application/vnd.github+json"})
    # Fixed official upstream endpoint, no credentials, no engine downloads or checkout.
    class NoRedirect(urllib.request.HTTPRedirectHandler):
        def redirect_request(self,*args,**kwargs):
            return None
    opener=urllib.request.build_opener(NoRedirect)
    with opener.open(request,timeout=10) as response:
        if response.geturl()!=UPSTREAM:
            raise ValueError("unexpected upstream redirect")
        raw=response.read(1024*1024+1)
    if len(raw)>1024*1024:
        raise ValueError("upstream metadata exceeds cap")
    remote=json.loads(raw.decode("utf-8"),object_pairs_hook=unique).get("sha")
    if not isinstance(remote,str) or not REV.fullmatch(remote):
        raise ValueError("upstream revision missing or invalid")
    return {"schema":SCHEMA,"local":local_revision,"upstream":remote,
            "result":"same" if local_revision==remote else "different-revision-review-required",
            "compatibility":"unknown-until-qualified","engine_downloaded":False,"replaced":False}


def validate(manifest):
    if not isinstance(manifest, dict) or type(manifest.get("schema")) is not int or manifest.get("schema") != SCHEMA or manifest.get("channel") != PREVIEW:
        raise ValueError("unsupported manifest schema/channel")
    if manifest.get("kind") not in {"source", "package", "archive"}:
        raise ValueError("unsupported manifest kind")
    s = manifest["source"]
    if not all(isinstance(s.get(x), str) and REV.fullmatch(s[x]) for x in ("revision", "tree")):
        raise ValueError("invalid source identity")
    if not isinstance(s.get("header_fingerprint"), str) or not HEX.fullmatch(s["header_fingerprint"]):
        raise ValueError("invalid header fingerprint")
    if not isinstance(s.get("product_version"), str) or not re.fullmatch(r"\d+\.\d+\.\d+", s["product_version"]):
        raise ValueError("invalid product version")
    if s.get("observed_checkout_clean") is not None and type(s["observed_checkout_clean"]) is not bool:
        raise ValueError("invalid checkout status")
    caps = manifest.get("capabilities")
    if not isinstance(caps, dict):
        raise ValueError("invalid capabilities")
    for name, info in caps.items():
        if not isinstance(name, str) or not isinstance(info, dict) or info.get("status") not in {"verified", "unsupported", "unknown"}:
            raise ValueError("invalid capability status")
        if info["status"] == "verified" and (not isinstance(info.get("evidence"), str) or not info["evidence"].strip()):
            raise ValueError("verified capability requires evidence")
    if manifest["kind"] == "archive":
        entries=manifest.get("archive_files")
        if not isinstance(entries,dict) or not entries or len(entries)>ARCHIVE_FILE_LIMIT or "CMakeLists.txt" not in entries:
            raise ValueError("invalid source archive inventory")
        if len({k.casefold() for k in entries})!=len(entries):
            raise ValueError("archive paths collide")
        total=0
        for name,info in entries.items():
            if not safe_archive_path(name) or not isinstance(info,dict) or not isinstance(info.get("sha256"),str) or not HEX.fullmatch(info["sha256"]) or type(info.get("bytes")) is not int or info["bytes"]<0:
                raise ValueError("invalid archive file identity")
            total+=info["bytes"]
        if total>ARCHIVE_BYTE_LIMIT:raise ValueError("source archive exceeds byte cap")
    if manifest["kind"] == "package":
        build = manifest["build"]
        if any(not isinstance(build.get(k), str) or not build[k].strip() for k in BUILD_FIELDS):
            raise ValueError("incomplete declared build identity")
        patterns = manifest["patterns"]
        if not isinstance(patterns, list) or not patterns or any(not isinstance(p, str) or not safe_pattern(p) for p in patterns):
            raise ValueError("invalid inventory patterns")
        entries = manifest["artifacts"]
        if not isinstance(entries, dict) or not entries:
            raise ValueError("empty artifact inventory")
        for name, info in entries.items():
            if not safe_pattern(name) or not isinstance(info, dict) or not isinstance(info.get("sha256"), str) or not HEX.fullmatch(info["sha256"]):
                raise ValueError("invalid artifact identity")
            if type(info.get("bytes")) is not int or info["bytes"] < 0:
                raise ValueError("invalid artifact size")
    return manifest


def package_manifest(source, root, patterns, build, capabilities):
    source = validate(source)
    if source["kind"] != "source" or source["source"].get("observed_checkout_clean") is False:
        raise ValueError("package requires a committed source identity; dirty checkout is refused")
    return validate({"schema": SCHEMA, "kind": "package", "channel": PREVIEW,
                     "source": source["source"], "build": build, "patterns": sorted(set(patterns)),
                     "artifacts": inventory(root, patterns), "capabilities": capabilities})


def lock_manifest(manifest):
    manifest = validate(manifest)
    if manifest["source"].get("observed_checkout_clean") is False:
        raise ValueError("dirty observed checkout cannot become an exact lock")
    return {"schema": SCHEMA, "manifest": manifest, "manifest_sha256": fingerprint(manifest)}


def verify_lock(lock, candidate, source_root=None, artifact_root=None, required=()):
    if type(lock.get("schema")) is not int or lock.get("schema") != SCHEMA or fingerprint(lock["manifest"]) != lock.get("manifest_sha256"):

        raise ValueError("lock manifest checksum mismatch")
    expected = validate(lock["manifest"])
    candidate = validate(candidate)
    issues = []
    src = candidate["source"]
    exp = expected["source"]
    for field in ("revision", "tree", "product_version", "header_fingerprint"):
        if src[field] != exp[field]:
            issues.append("source " + field + " differs")
    if candidate["kind"] != expected["kind"]:
        issues.append("package/source kind differs")
    if src.get("observed_checkout_clean") is False:
        issues.append("candidate checkout observed dirty")
    if candidate["kind"] == "source":
        if source_root is None:
            issues.append("source-root required for actual checkout verification")
        else:
            actual = source_manifest(source_root)
            if actual["source"]["revision"] != src["revision"] or actual["source"]["tree"] != src["tree"] or actual["source"]["header_fingerprint"] != src["header_fingerprint"] or not actual["source"]["observed_checkout_clean"]:
                issues.append("actual source checkout does not match clean candidate")
    elif candidate["kind"]=="archive" and expected["kind"]=="archive":
        if candidate["archive_files"]!=expected["archive_files"]:
            issues.append("locked source archive inventory differs")
        if source_root is None:
            issues.append("source-root required for actual archive verification")
        else:
            try:
                actual=archive_inventory(source_root)
            except (OSError,ValueError):
                issues.append("actual archive inventory unavailable or invalid")
            else:
                if actual!=candidate["archive_files"]:issues.append("actual source archive inventory/hash differs")
    elif expected["kind"] == "package":
        if candidate["build"] != expected["build"]:
            issues.append("declared compiler/platform/config/runtime identity differs")
        if candidate["patterns"] != expected["patterns"] or candidate["artifacts"] != expected["artifacts"]:
            issues.append("locked artifact inventory differs")
        if artifact_root is None:
            issues.append("artifact-root required for actual checksum verification")
        else:
            try:
                observed = inventory(artifact_root, candidate["patterns"])
            except (OSError, ValueError):
                issues.append("actual artifact inventory unavailable or invalid")
            else:
                if observed != candidate["artifacts"]:
                    issues.append("actual artifact inventory/hash differs")
    if candidate["capabilities"] != expected["capabilities"]:
        issues.append("locked capability metadata differs")
    for cap in required:
        if candidate["capabilities"].get(cap, {}).get("status") != "verified":
            issues.append(f"required capability {cap} unverified; select a qualified fallback")
    return {"schema": SCHEMA, "result": "match" if not issues else "refused",
            "source_identity": "exact" if all(src[k] == exp[k] for k in ("revision","tree","header_fingerprint")) else "different",
            "header_identity": "exact" if src["header_fingerprint"] == exp["header_fingerprint"] else "different",
            "source_api_compatibility": "unknown-not-compile-tested",
            "binary_abi_compatibility": "unknown-not-abi-tested",
            "behavioral_compatibility": "unknown-not-runtime-tested",
            "issues": issues}


def classify(repo, before, after, review=None):
    a, b = source_manifest(repo, before), source_manifest(repo, after)
    names = [p.decode("utf-8") for p in git(repo, "diff", "--name-only", "-z", a["source"]["revision"], b["source"]["revision"]).split(b"\0") if p]
    documentation = all(p.startswith(("docs/", "wiki/")) or p in {"README.md", "tools/repository_storage_budget.json"} for p in names)
    changed_headers = a["source"]["header_fingerprint"] != b["source"]["header_fingerprint"]
    result = {"schema": SCHEMA, "before": a["source"]["revision"], "after": b["source"]["revision"],
            "change": "identical" if not names else "docs-or-storage-metadata" if documentation else
                      "headers-changed-review-api-and-abi" if changed_headers else "runtime-or-build-review",
            "source_api": "header-bytes-unchanged-not-compile-tested" if not changed_headers else "unknown-additive-or-breaking",
            "abi": "no-runtime-source-change" if documentation else "coherent-rebuild-required-preview",
            "serialized_format": "unknown-until-reviewed",
            "behavior": "unknown-until-tested",
            "changed_files": names}
    if review is not None:
        verified=validated_review(a,b,review["classes"],review["evidence"],review["migration"])
        if verified!=review:raise ValueError("reviewed-change record does not match exact revisions/trees")
        result["review"]=review
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("source"); p.add_argument("--repo", type=Path, required=True)
    p.add_argument("--revision", default="HEAD"); p.add_argument("--output", type=Path)
    p = sub.add_parser("package"); p.add_argument("--source-manifest", type=Path, required=True)
    p.add_argument("--artifact-root", type=Path, required=True); p.add_argument("--pattern", action="append", required=True)
    for k in BUILD_FIELDS:
        p.add_argument("--" + k, required=True)
    p.add_argument("--capabilities", type=Path); p.add_argument("--output", type=Path)
    p = sub.add_parser("archive"); p.add_argument("--source-manifest",type=Path,required=True)
    p.add_argument("--source-root",type=Path,required=True);p.add_argument("--output",type=Path)
    p = sub.add_parser("review-change");p.add_argument("--before-manifest",type=Path,required=True);p.add_argument("--after-manifest",type=Path,required=True)
    for key,values in CHANGE_VALUES.items():p.add_argument("--"+key.replace("_","-"),choices=sorted(values),default="unknown")
    p.add_argument("--evidence",default="");p.add_argument("--migration",default="");p.add_argument("--output",type=Path)
    p = sub.add_parser("upstream");p.add_argument("--revision",required=True);p.add_argument("--allow-network",action="store_true")
    p = sub.add_parser("lock"); p.add_argument("--manifest", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p = sub.add_parser("check"); p.add_argument("--lock", type=Path, required=True)
    p.add_argument("--candidate", type=Path, required=True); p.add_argument("--source-root", type=Path)
    p.add_argument("--artifact-root", type=Path); p.add_argument("--require", action="append", default=[])
    p = sub.add_parser("classify"); p.add_argument("--repo", type=Path, required=True)
    p.add_argument("--before", required=True); p.add_argument("--after", required=True); p.add_argument("--output", type=Path);p.add_argument("--review-file",type=Path)
    args = parse_cli(parser, "black-engine-compat")
    try:
        if args.command == "source":
            result = source_manifest(args.repo, args.revision)
        elif args.command == "package":
            result = package_manifest(load(args.source_manifest), args.artifact_root, args.pattern,
                                      {k: getattr(args,k) for k in BUILD_FIELDS},
                                      load(args.capabilities) if args.capabilities else {})
        elif args.command == "archive":
            result=archive_manifest(load(args.source_manifest),args.source_root)
        elif args.command == "review-change":
            result=validated_review(load(args.before_manifest),load(args.after_manifest),{k:getattr(args,k) for k in CHANGE_VALUES},args.evidence,args.migration)
        elif args.command == "upstream":
            result=upstream_status(args.revision,args.allow_network)
        elif args.command == "lock":
            result = lock_manifest(load(args.manifest))
            write_new(args.output, result)
        elif args.command == "check":
            result = verify_lock(load(args.lock), load(args.candidate), args.source_root,
                                 args.artifact_root, args.require)
        else:
            result = classify(args.repo, args.before, args.after,load(args.review_file) if args.review_file else None)
        if args.command in {"source","package","archive","review-change","classify"} and args.output:
            write_new(args.output,result)
        print(json.dumps(result, sort_keys=True, ensure_ascii=False))
        return 1 if result.get("result") == "refused" else 0
    except (OSError, ValueError, TypeError, KeyError, AttributeError, subprocess.SubprocessError) as exc:
        get_logger("black-engine-compat").error("%s", exc)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
