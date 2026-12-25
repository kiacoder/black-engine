#!/usr/bin/env python3
"""Check that every tracked tests Python script has an explicit CI or manual entry."""
from __future__ import annotations

import collections
import json
from pathlib import Path
import re
import shlex
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
INVENTORY = ROOT / "tests/python_test_inventory.json"
WORKFLOW_PREFIX = ".github/workflows/"
MANUAL_KINDS = {"manual", "fixture-generator"}


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"duplicate inventory key: {key}")
        result[key] = value
    return result


def tracked_scripts():
    raw = subprocess.check_output(["git", "-C", str(ROOT), "ls-files", "-z", "--", "tests"])
    return {path.decode("utf-8") for path in raw.split(b"\0") if path.endswith(b".py")}


def python_invocation(text, script):
    # Check an actual shell entry line rather than a comment or a name field.
    # Current workflows use direct python/python3 invocations, optionally -B.
    return bool(re.search(r"(?m)^[ \t]*(?:run:\s*)?python(?:3)?(?:\s+-[A-Za-z]+)*[ \t]+"
                          r"[\"']?" + re.escape(script) + r"(?=[\"'\s]|$)", text))


def ctest_registration(text, script, name):
    return bool(re.search(r"(?ms)^[ \t]*add_test\(\s*NAME\s+" + re.escape(name) +
                          r"\s+COMMAND\s+[^)]*" + re.escape(Path(script).name) +
                          r"(?=[\"'\s])[^)]*\)", text))


def ctest_workflow(text, build_dir, source_dir):
    # A CTest classification must include a concrete workflow that configures
    # the standalone project and invokes its complete suite, not a filter that
    # could silently omit an individual script.
    configure = re.search(r"(?m)^[ \t]*(?:run:\s*)?cmake[ \t]+-S[ \t]+" +
                          re.escape(source_dir) + r"[ \t]+-B[ \t]+" +
                          re.escape(build_dir) + r"(?=\s|$)([^\r\n]*)", text)
    build = re.search(r"(?m)^[ \t]*(?:run:\s*)?cmake[ \t]+--build[ \t]+" +
                      re.escape(build_dir) + r"(?=\s|$)", text)
    run = re.search(r"(?m)^[ \t]*(?:run:\s*)?ctest[ \t]+--test-dir[ \t]+" +
                    re.escape(build_dir) + r"(?=\s|$)([^\r\n]*)", text)
    if not (configure and build and run):
        return False
    if source_dir == "tests/2d" and "-DBLACK_2D_REQUIRE_PYTHON_TESTS=ON" not in configure.group(1):
        return False
    args = shlex.split(run.group(1))
    filtered_prefixes = ("-R","-E","-L","-I","-N","--tests-regex","--exclude-regex",
                         "--label-regex","--label-exclude","--index","--show-only",
                         "--rerun-failed","--tests-from-file","--exclude-from-file")
    return "--no-tests=error" in args and not any(arg.startswith(filtered_prefixes) for arg in args)


def evaluate(tracked, inventory, read):
    if inventory.get("schemaVersion") != 1 or not isinstance(inventory.get("scripts"), dict):
        raise ValueError("unsupported Python test inventory")
    scripts = inventory["scripts"]
    issues = [f"unclassified Python script: {path}" for path in sorted(tracked - set(scripts))]
    issues += [f"stale inventory entry: {path}" for path in sorted(set(scripts) - tracked)]
    counts = collections.Counter()
    for path in sorted(tracked & set(scripts)):
        info = scripts[path]
        if not isinstance(info, dict):
            issues.append(f"{path}: inventory entry must be an object")
            continue
        kind = info.get("kind")
        counts[kind] += 1
        if not isinstance(info.get("reason"), str) or not info["reason"].strip():
            issues.append(f"{path}: missing coverage or manual reason")
        if kind in MANUAL_KINDS:
            if not isinstance(info.get("entry"), str) or not info["entry"].strip():
                issues.append(f"{path}: missing manual entry instructions")
            continue
        if kind not in {"workflow", "ctest"}:
            issues.append(f"{path}: unknown classification {kind}")
            continue
        workflow = info.get("workflow", "")
        if (not isinstance(workflow, str) or not workflow.startswith(WORKFLOW_PREFIX) or
                Path(workflow).parent.as_posix() != WORKFLOW_PREFIX.rstrip("/") or
                Path(workflow).suffix not in {".yml", ".yaml"}):
            issues.append(f"{path}: invalid workflow reference")
            continue
        try:
            body = read(workflow)
        except (OSError, KeyError, ValueError):
            issues.append(f"{path}: workflow not found: {workflow}")
            continue
        if kind == "workflow":
            if not python_invocation(body, path):
                issues.append(f"{path}: missing direct Python invocation in {workflow}")
        else:
            cmake, test_name = info.get("cmake", ""), info.get("test", "")
            source_dir, build_dir = info.get("sourceDir", ""), info.get("buildDir", "")
            if not all(isinstance(x, str) and x for x in (cmake,test_name,source_dir,build_dir)):
                issues.append(f"{path}: incomplete CTest classification")
                continue
            try:
                cmake_text = read(cmake)
            except (OSError, KeyError, ValueError):
                issues.append(f"{path}: CMake file not found: {cmake}")
                continue
            if not ctest_registration(cmake_text, path, test_name):
                issues.append(f"{path}: missing named CTest registration {test_name}")
            if not ctest_workflow(body, build_dir, source_dir):
                issues.append(f"{path}: workflow does not configure/build/run full CTest suite")
    return counts, issues


def read_repo_text(path):
    item = (ROOT / path).resolve()
    if not item.is_relative_to(ROOT):
        raise ValueError("inventory reference outside repository")
    return item.read_text(encoding="utf-8-sig")


def main():
    try:
        inventory = json.loads(INVENTORY.read_text(encoding="utf-8"), object_pairs_hook=unique_object)
        scripts = tracked_scripts()
        counts, issues = evaluate(scripts, inventory, read_repo_text)
    except (OSError, ValueError, TypeError, KeyError, subprocess.SubprocessError) as exc:
        print(f"Python test inventory failed: {exc}", file=sys.stderr)
        return 2
    print(f"Checked {len(scripts)} tracked Python scripts; " +
          ", ".join(f"{key}={counts[key]}" for key in sorted(counts, key=str)) +
          f"; {len(issues)} issues.")
    for issue in issues:
        print(issue, file=sys.stderr)
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
