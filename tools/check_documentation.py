"""Check tracked Markdown's local file references, UTF-8, and active checkpoint size.

The inventory comes from Git, not the working directory: an ignored local
artifact is not a valid link in a public clean clone. External URLs and
anchor existence are outside this file-target check. Fenced/inline code and
HTML comments are excluded; reference definitions and HTML images/links are
included. No network access or optional dependencies are required.
"""
from __future__ import annotations

import argparse
import json
from cli_diagnostics import parse_cli, cli_failures, get_logger
from pathlib import Path, PurePosixPath
import posixpath
import re
import subprocess
from urllib.parse import unquote, urlsplit

ROOT = Path(__file__).resolve().parents[1]
ACTIVE = ("docs/CURRENT_STATUS.md", "docs/NEXT.md", "docs/AI_HANDOFF.md", "docs/README.md")
DEST = r"(?:<([^>\n]+)>|((?:\\.|[^\s()]|\([^()\n]*\))+))"
INLINE = re.compile(r"\]\(\s*" + DEST)
REFERENCE = re.compile(r"^\s{0,3}\[(?!\^)[^\]\n]+\]:\s*" + DEST)
HTML_LINK = re.compile(r'<(?:img|a)\b[^>]*?\b(?:src|href)\s*=\s*["\']([^"\']+)["\']', re.I)
FENCE = re.compile(r"^\s{0,3}(\x60{3,}|~{3,})")
CODE = re.compile(r"(\x60+).*?\1")
MOJIBAKE = re.compile(r"\ufffd|\u00c3\u00a2\u00e2|\u00e2\u20ac[\u201c\u201d\u2122]|\u00c2\u00b7| \? |(?<=\d)\?(?=(?:[vV]?\d|[A-Z][a-z]+ \d))|child\?parent|object\?s")


def tracked(root: Path) -> set[str]:
    return set(subprocess.check_output(["git", "ls-files", "-z"], cwd=root).decode("utf-8").split("\0")) - {""}


def visible_lines(text: str):
    # Preserve line numbers when suppressing multi-line comments.
    text = re.sub(r"<!--.*?-->", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    fence = None
    for number, line in enumerate(text.splitlines(), 1):
        m = FENCE.match(line)
        if m:
            marker = m.group(1)
            if fence is None:
                fence = marker
            elif marker[0] == fence[0] and len(marker) >= len(fence):
                fence = None
            continue
        if fence is None:
            yield number, CODE.sub("", line)


def destinations(text: str):
    for line, visible in visible_lines(text):
        for regex in (INLINE, REFERENCE):
            for m in regex.finditer(visible):
                yield line, m.group(1) or m.group(2)
        for m in HTML_LINK.finditer(visible):
            yield line, m.group(1)


def resolve(owner: str, dest: str) -> str | None:
    # URI fragments and external URLs do not identify tracked repository files.
    parsed = urlsplit(dest)
    if parsed.scheme or parsed.netloc or not parsed.path:
        return None
    path = unquote(parsed.path).replace("\\(", "(").replace("\\)", ")")
    if path.startswith("/"):
        return posixpath.normpath(path.lstrip("/"))
    return posixpath.normpath(posixpath.join(posixpath.dirname(owner), path))


def check(root: Path) -> tuple[list[str], int, int]:
    files = tracked(root)
    directories = {"."}
    for path in files:
        directories.update(str(parent) for parent in PurePosixPath(path).parents)
    errors: list[str] = []
    markdown = sorted(f for f in files if f.lower().endswith(".md"))
    count = 0
    for file in markdown:
        try:
            text = (root / file).read_text(encoding="utf-8-sig")
        except (OSError, UnicodeDecodeError) as error:
            errors.append(f"{file}: cannot read UTF-8: {error}")
            continue
        for line, visible in visible_lines(text):
            if MOJIBAKE.search(visible):
                errors.append(f"{file}:{line}: possible corrupted separator or encoding")
        for line, dest in destinations(text):
            target = resolve(file, dest)
            if target is None:
                continue
            count += 1
            if target not in files and target not in directories:
                errors.append(f"{file}:{line}: missing tracked target {dest!r} ({target})")
    for path in ACTIVE:
        if path not in files:
            errors.append(f"{path}: active checkpoint is not tracked")
        elif len((root / path).read_text(encoding="utf-8-sig").splitlines()) >= 200:
            errors.append(f"{path}: active checkpoint must be under 200 lines")
    return errors, len(markdown), count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--json",action="store_true",help="emit one JSON result")
    args=parse_cli(parser,"documentation-check")
    errors, files, links = check(args.root.resolve())
    log=get_logger("documentation-check")
    for issue in errors:
        log.error("%s",issue)
    if args.json:
        print(json.dumps({"files":files,"links":links,"issues":errors}))
    else:
        print(f"Checked {files} tracked Markdown files and {links} local file references; {len(errors)} issues")
    return int(bool(errors))


if __name__ == "__main__":
    with cli_failures("documentation-check"):
        raise SystemExit(main())
