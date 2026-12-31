#!/usr/bin/env python3
"""Offline Black Engine preview provenance, package integrity and lock checks."""
from __future__ import annotations

import argparse
import fnmatch
import hashlib
import json
from pathlib import Path
import re
import subprocess

from cli_diagnostics import parse_cli, get_logger

SCHEMA = 1
PREVIEW = "development-preview"
ENTRYPOINTS = ("engine/black_math.h", "engine/mesh.h", "engine/renderer.h",
               "engine/scene.h", "engine/rhi/rhi_device.h", "engine/rhi/rhi_types.h",
               "engine/black_echo.h", "engine/black_echo_scene.h")
HEX = re.compile(r"[0-9a-f]{64}")
REV = re.compile(r"(?:[0-9a-f]{40}|[0-9a-f]{64})")
BUILD_FIELDS = ("platform", "architecture", "compiler", "configuration", "runtime")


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
                                   stderr=subprocess.PIPE, timeout=30)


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
    clean = None if head != sha else not bool(git(
        repo, "-c", "core.safecrlf=false", "status", "--porcelain=v1", "--untracked-files=normal"))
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


def validate(manifest):
    if not isinstance(manifest, dict) or manifest.get("schema") != SCHEMA or manifest.get("channel") != PREVIEW:
        raise ValueError("unsupported manifest schema/channel")
    if manifest.get("kind") not in {"source", "package"}:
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
    if lock.get("schema") != SCHEMA or fingerprint(lock["manifest"]) != lock.get("manifest_sha256"):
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


def classify(repo, before, after):
    a, b = source_manifest(repo, before), source_manifest(repo, after)
    names = [p.decode("utf-8") for p in git(repo, "diff", "--name-only", "-z", a["source"]["revision"], b["source"]["revision"]).split(b"\0") if p]
    documentation = all(p.startswith(("docs/", "wiki/")) or p in {"README.md", "tools/repository_storage_budget.json"} for p in names)
    changed_headers = a["source"]["header_fingerprint"] != b["source"]["header_fingerprint"]
    return {"schema": SCHEMA, "before": a["source"]["revision"], "after": b["source"]["revision"],
            "change": "identical" if not names else "docs-or-storage-metadata" if documentation else
                      "headers-changed-review-api-and-abi" if changed_headers else "runtime-or-build-review",
            "source_api": "header-bytes-unchanged-not-compile-tested" if not changed_headers else "unknown-additive-or-breaking",
            "abi": "no-runtime-source-change" if documentation else "coherent-rebuild-required-preview",
            "serialized_format": "unknown-until-reviewed",
            "behavior": "unknown-until-tested",
            "changed_files": names}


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
    p = sub.add_parser("lock"); p.add_argument("--manifest", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p = sub.add_parser("check"); p.add_argument("--lock", type=Path, required=True)
    p.add_argument("--candidate", type=Path, required=True); p.add_argument("--source-root", type=Path)
    p.add_argument("--artifact-root", type=Path); p.add_argument("--require", action="append", default=[])
    p = sub.add_parser("classify"); p.add_argument("--repo", type=Path, required=True)
    p.add_argument("--before", required=True); p.add_argument("--after", required=True); p.add_argument("--output", type=Path)
    args = parse_cli(parser, "black-engine-compat")
    try:
        if args.command == "source":
            result = source_manifest(args.repo, args.revision)
        elif args.command == "package":
            result = package_manifest(load(args.source_manifest), args.artifact_root, args.pattern,
                                      {k: getattr(args,k) for k in BUILD_FIELDS},
                                      load(args.capabilities) if args.capabilities else {})
        elif args.command == "lock":
            result = lock_manifest(load(args.manifest))
            write_new(args.output, result)
        elif args.command == "check":
            result = verify_lock(load(args.lock), load(args.candidate), args.source_root,
                                 args.artifact_root, args.require)
        else:
            result = classify(args.repo, args.before, args.after)
        if args.command in {"source","package","classify"} and args.output:
            write_new(args.output,result)
        print(json.dumps(result, sort_keys=True, ensure_ascii=False))
        return 1 if result.get("result") == "refused" else 0
    except (OSError, ValueError, TypeError, KeyError, AttributeError, subprocess.SubprocessError) as exc:
        get_logger("black-engine-compat").error("%s", exc)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
