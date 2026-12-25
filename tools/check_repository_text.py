"""Validate UTF-8 repository text without rewriting archived exact-byte inputs."""
from pathlib import Path
import subprocess
import argparse
import json
from cli_diagnostics import parse_cli, cli_failures, get_logger
import sys


def problems(data, index_eol):
    issues = []
    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        issues.append("invalid UTF-8")
    if b"\x00" in data:
        issues.append("NUL in repository text")
    if index_eol in {"crlf", "mixed"}:
        issues.append("non-canonical index line endings")
    return issues


def check(root):
    # Attributes, rather than a blanket suffix exclusion, protect pinned bytes.
    entries = subprocess.check_output(
        ["git", "ls-files", "--eol", "-z"], cwd=root
    ).decode("utf-8").split("\0")
    count = 0
    issues = []
    for entry in filter(None, entries):
        metadata, name = entry.split("\t", 1)
        fields = metadata.split()
        attr = metadata.split("attr/", 1)[1]
        if not attr.startswith("text ") or "eol=" not in attr:
            continue
        path = root / name
        if not path.is_file():
            issues.append((name, "missing tracked text"))
            continue
        count += 1
        issues.extend((name, issue) for issue in problems(path.read_bytes(), fields[0][2:]))
    return count, issues


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json",action="store_true",help="emit one JSON result")
    args=parse_cli(parser,"repository-text")
    log=get_logger("repository-text")
    root = Path(__file__).resolve().parents[1]
    count, issues = check(root)
    for name, issue in issues:
        log.error("%s: %s",name,issue)
    if args.json:
        print(json.dumps({"files":count,"issues":[{"path":name,"message":issue} for name,issue in issues]}))
    else:
        print(f"Checked {count} canonical UTF-8 text files: {len(issues)} issues")
    return int(bool(issues))


if __name__ == "__main__":
    with cli_failures("repository-text"):
        raise SystemExit(main())
