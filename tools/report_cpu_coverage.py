#!/usr/bin/env python3
"""Report LLVM coverage for the exact portable CPU CTest gate, not the whole engine."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

import run_ctest_gate as gate

ROOT = Path(__file__).resolve().parents[1]
SUITE = "portable-core"
EXCLUDED = {"third_party", "alembic_vendor", "shaders"}
SUFFIXES = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp"}
SCOPE = (
    "First-party engine CPU source files represented in the executed portable-core "
    "test binaries' LLVM coverage mappings. Excludes tests, tools, third-party "
    "sources, shaders and non-instrumented/unlinked files. Not whole-engine or GPU coverage."
)


def required_names():
    return gate.names_of(gate.SUITES[SUITE])


def targets():
    exceptions = {"mesh_ownership": "mesh_tests", "platform_contract": "black_platform_tests"}
    return [exceptions.get(name, name + "_tests") for name in required_names()]


def capture(command, timeout=180):
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=timeout)
    if result.returncode or result.stderr.strip():
        raise ValueError(f"{command[0]} failed or emitted diagnostics: {result.stderr.strip()} "
                         f"(exit {result.returncode})")
    return result.stdout


def discover_objects(build, ctest, names):
    command = [ctest, "--test-dir", str(build), "-R", "^(" + "|".join(names) + ")$",
               "--show-only=json-v1"]
    discovery = json.loads(capture(command))
    gate.check_discovery(names, discovery)
    objects = set()
    for test in discovery["tests"]:
        executable = Path(test["command"][0]).resolve(strict=True)
        if not executable.is_relative_to(build) or not executable.is_file():
            raise ValueError(f"{test['name']}: expected directly instrumented executable inside build")
        objects.add(executable)
    if not objects or len(objects) != len(names):
        raise ValueError("portable coverage expects a distinct executable for each named test")
    return sorted(objects)


def source_path(filename, root):
    path = Path(filename)
    if not path.is_absolute():
        path = root / path
    path = path.resolve()
    try:
        relative = path.relative_to(root)
    except ValueError:
        return None
    if len(relative.parts) < 2 or relative.parts[0] != "engine":
        return None
    if any(part in EXCLUDED for part in relative.parts[1:-1]) or relative.suffix.lower() not in SUFFIXES:
        return None
    return relative.as_posix()


def metric(summary, key):
    record = summary[key]
    count, covered = record["count"], record["covered"]
    if type(count) is not int or type(covered) is not int or not 0 <= covered <= count:
        raise ValueError(f"invalid LLVM {key} summary counts")
    return {"count": count, "covered": covered,
            "percent": round(100.0 * covered / count, 4) if count else None}


def scoped_summary(export, root=ROOT, *, allow_empty=False):
    if export["type"] != "llvm.coverage.json.export" or len(export["data"]) != 1:
        raise ValueError("unexpected LLVM coverage export shape")
    records = {}
    for file in export["data"][0]["files"]:
        path = source_path(file["filename"], root)
        if path is None:
            continue
        if path in records:
            raise ValueError(f"duplicate scoped coverage file: {path}")
        records[path] = {key: metric(file["summary"], key) for key in ("lines", "branches")}
    if not records and not allow_empty:
        raise ValueError("no scoped first-party CPU files in LLVM coverage export")
    totals = {}
    for key in ("lines", "branches"):
        count = sum(record[key]["count"] for record in records.values())
        covered = sum(record[key]["covered"] for record in records.values())
        totals[key] = metric({key: {"count": count, "covered": covered}}, key)
        if count == 0 and not allow_empty:
            raise ValueError(f"LLVM exported no scoped {key}")
    if totals["lines"]["covered"] == 0 and not allow_empty:
        raise ValueError("no first-party CPU execution evidence in coverage export")
    return {"scope": SCOPE, "totals": totals, "files": dict(sorted(records.items()))}


def report(args):
    build = args.build_dir.resolve(strict=True)
    names = required_names()
    gate.check_junit(names, ET.parse(args.receipt).getroot())
    objects = discover_objects(build, args.ctest, names)
    raw = sorted(args.profile_dir.glob("*.profraw"))
    if len(raw) < len(objects) or any(not item.is_file() or not item.stat().st_size for item in raw):
        raise ValueError("missing or empty raw LLVM profiles for portable tests")
    args.output_dir.mkdir(parents=True, exist_ok=True)
    # Do not merge unrelated executable profiles: identical inline function names
    # can have different instrumentation mappings across independent programs.
    # Each raw file is first indexed and tied to its exact ELF build ID.
    binary_ids = {}
    for obj in objects:
        notes = capture([args.llvm_readelf, "-n", str(obj)])
        match = re.search(r"Build ID:\s*([0-9a-fA-F]{40})\b", notes)
        if not match:
            raise ValueError(f"missing SHA-1 ELF build ID: {obj.name}")
        binary_ids[obj.name] = match.group(1).lower()
    if len(set(binary_ids.values())) != len(objects):
        raise ValueError("duplicate executable build ID")
    def profile_ids(profile):
        info = capture([args.llvm_profdata, "show", "--binary-ids", str(profile)])
        return {value.lower() for value in re.findall(
            r"(?<![0-9a-zA-Z])[0-9a-fA-F]{40}(?![0-9a-zA-Z])", info)}
    groups = {identity: [] for identity in binary_ids.values()}
    for index, item in enumerate(raw):
        indexed = args.output_dir / f"raw-{index}.profdata"
        capture([args.llvm_profdata, "merge", "--failure-mode=any", str(item),
                 "-o", str(indexed)])
        ids = profile_ids(indexed)
        if len(ids) != 1 or next(iter(ids)) not in groups:
            raise ValueError(f"unexpected profile identity: {item.name}")
        groups[next(iter(ids))].append(indexed)
    if any(not items for items in groups.values()):
        raise ValueError("missing profile for a required executable")
    profiles = {}
    result = {"scope": SCOPE + " Metrics are separate per test executable; "
              "shared source may repeat across executables and is not summed.",
              "suite": SUITE, "required_tests": names,
              "executable_build_ids": binary_ids, "raw_profile_files": len(raw),
              "executables": profiles}
    def format_metric(value):
        percent = f"{value['percent']:.2f}%" if value["percent"] is not None else "n/a"
        return f"{value['covered']}/{value['count']} ({percent})"
    lines = [result["scope"],
             f"Exact passing tests: {len(names)}; verified executable profiles: {len(objects)}.",
             "No cross-executable coverage percentage is asserted.",
             "Executable | Executable lines covered | Branch outcomes covered"]
    for obj in objects:
        identity = binary_ids[obj.name]
        merged = args.output_dir / (obj.name + ".profdata")
        capture([args.llvm_profdata, "merge", "--failure-mode=any",
                 *map(str, groups[identity]), "-o", str(merged)])
        if profile_ids(merged) != {identity}:
            raise ValueError(f"merged profile identity mismatch: {obj.name}")
        command = [args.llvm_cov, "export", "-summary-only", "-check-binary-ids",
                   "-instr-profile=" + str(merged), str(obj)]
        summary = scoped_summary(json.loads(capture(command, timeout=300)), allow_empty=True)
        profiles[obj.name] = summary
        lines.append(f"{obj.name} | {format_metric(summary['totals']['lines'])} | "
                     f"{format_metric(summary['totals']['branches'])}")
        for path, metrics in summary["files"].items():
            lines.append(f"  {path} | {format_metric(metrics['lines'])} | "
                         f"{format_metric(metrics['branches'])}")
    if not any(record["totals"]["lines"]["covered"] for record in profiles.values()):
        raise ValueError("no first-party CPU execution evidence in any verified executable")
    args.output_dir.joinpath("profile-binary-ids.txt").write_text(
        "\n".join(f"{name}: {identity}" for name, identity in binary_ids.items()) + "\n",
        encoding="utf-8")
    args.output_dir.joinpath("cpu-coverage.json").write_text(
        json.dumps(result, indent=2) + "\n", encoding="utf-8")
    args.output_dir.joinpath("cpu-coverage.txt").write_text(
        "\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines[:4]))


def self_test():
    sample = {
        "type": "llvm.coverage.json.export",
        "data": [{"files": [
            {"filename": str(ROOT / "engine/a.cpp"),
             "summary": {"lines": {"count": 10, "covered": 9}, "branches": {"count": 4, "covered": 1}}},
            {"filename": str(ROOT / "engine/b.h"),
             "summary": {"lines": {"count": 30, "covered": 15}, "branches": {"count": 12, "covered": 6}}},
            {"filename": str(ROOT / "engine/third_party/vendor.cpp")},
            {"filename": str(ROOT / "engine/alembic_vendor/vendor.cpp")},
            {"filename": str(ROOT / "engine/shaders/generated.h")},
            {"filename": str(ROOT / "tests/test.cpp")},
        ]}],
    }
    result = scoped_summary(sample)
    if result["totals"]["lines"] != {"count": 40, "covered": 24, "percent": 60.0}:
        raise ValueError("coverage self-test: aggregate line totals")
    if result["totals"]["branches"] != {"count": 16, "covered": 7, "percent": 43.75}:
        raise ValueError("coverage self-test: aggregate branch totals")
    if set(result["files"]) != {"engine/a.cpp", "engine/b.h"}:
        raise ValueError("coverage self-test: source scope")
    sample["data"][0]["files"].append(sample["data"][0]["files"][0])
    try:
        scoped_summary(sample)
    except ValueError:
        pass
    else:
        raise ValueError("coverage self-test: duplicate file was accepted")
    empty = scoped_summary({"type": "llvm.coverage.json.export", "data": [{"files": []}]}, allow_empty=True)
    if empty["totals"]["lines"]["percent"] is not None or empty["files"]:
        raise ValueError("coverage self-test: empty per-executable scope must be n/a")
    print("PASS: coverage scope, weighted totals, empty scope and duplicate rejection.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("targets", help="Print required portable-core CMake targets")
    sub.add_parser("self-test", help="Check coverage aggregation on synthetic summaries")
    cmd = sub.add_parser("report", help="Verify actual profile evidence and generate scoped reports")
    cmd.add_argument("--build-dir", required=True, type=Path)
    cmd.add_argument("--profile-dir", required=True, type=Path)
    cmd.add_argument("--receipt", required=True, type=Path)
    cmd.add_argument("--output-dir", required=True, type=Path)
    cmd.add_argument("--ctest", default="ctest")
    cmd.add_argument("--llvm-profdata", default="llvm-profdata-18")
    cmd.add_argument("--llvm-cov", default="llvm-cov-18")
    cmd.add_argument("--llvm-readelf", default="llvm-readelf-18")
    args = parser.parse_args()
    try:
        if args.action == "targets":
            print("\n".join(targets()))
        elif args.action == "self-test":
            self_test()
        else:
            report(args)
        return 0
    except (ValueError, KeyError, TypeError, OSError, ET.ParseError,
            subprocess.SubprocessError) as exc:
        print(f"CPU coverage failed: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
