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
from urllib.parse import quote, unquote, urlsplit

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


WIKI_ORIGIN = "https://github.com/kiacoder/black-engine/"


def wiki_route(target: str) -> str:
    if target == "wiki/README.md":
        return "Home"
    return quote(PurePosixPath(target).stem, safe="-._~")


def wiki_destination(owner: str, dest: str, files: set[str], directories: set[str]) -> str:
    parsed = urlsplit(dest)
    target = resolve(owner, dest)
    if target is None:
        return dest
    if target in files and target.startswith("wiki/") and \
            target.count("/") == 1 and target.lower().endswith(".md"):
        result = wiki_route(target)
    elif target in files:
        result = WIKI_ORIGIN + "blob/main/" + quote(target, safe="/-._~")
    elif target in directories:
        result = WIKI_ORIGIN + "tree/main/" + quote(target, safe="/-._~")
    else:
        raise ValueError(f"{owner}: missing tracked link {dest!r}")
    if parsed.query:
        result += "?" + parsed.query
    if parsed.fragment:
        result += "#" + parsed.fragment
    return result


def render_wiki_page(owner: str, text: str, files: set[str], directories: set[str]) -> str:
    # Mask comments and inline code without changing offsets, and skip fenced
    # blocks altogether. Only replace the actual destination spans.
    def mask(match):
        return re.sub(r"[^\r\n]", " ", match.group(0))
    visible = re.sub(r"<!--.*?-->", mask, text, flags=re.S)
    fence = None
    rendered = []
    for original, line in zip(text.splitlines(keepends=True), visible.splitlines(keepends=True)):
        marker = FENCE.match(line)
        if marker:
            token = marker.group(1)
            if fence is None:
                fence = token
            elif fence[0] == token[0] and len(token) >= len(fence):
                fence = None
            rendered.append(original)
            continue
        if fence is not None:
            rendered.append(original)
            continue
        line = CODE.sub(mask, line)
        spans = {}
        for regex in (INLINE, REFERENCE, HTML_LINK):
            for match in regex.finditer(line):
                group = 1 if match.group(1) is not None else 2
                start, end = match.span(group)
                dest = original[start:end]
                spans[(start, end)] = wiki_destination(owner, dest, files, directories)
        for (start, end), replacement in sorted(spans.items(), reverse=True):
            original = original[:start] + replacement + original[end:]
        rendered.append(original)
    return "".join(rendered)


def render_wiki(root: Path, output: Path) -> int:
    files = tracked(root)
    directories = {"."}
    for path in files:
        directories.update(str(parent) for parent in PurePosixPath(path).parents)
    sources = sorted(p for p in files if p.startswith("wiki/") and p.count("/") == 1 and p.endswith(".md"))
    pages = {}
    for source in sources:
        name = unquote(wiki_route(source)) + ".md"
        if name in pages:
            raise ValueError(f"Duplicate wiki page {name}")
        pages[name] = render_wiki_page(source, (root / source).read_text(encoding="utf-8-sig"), files, directories)
    output.mkdir(parents=True, exist_ok=True)
    if any(output.iterdir()):
        raise ValueError("Wiki render output must be empty; never overwrite a live checkout")
    for name, page in pages.items():
        (output / name).write_text(page, encoding="utf-8", newline="\n")
    return len(pages)


def check_wiki(root: Path, directory: Path) -> tuple[list[str], int, int]:
    files = tracked(root)
    repo_dirs = {"."}
    for path in files:
        repo_dirs.update(str(parent) for parent in PurePosixPath(path).parents)
    pages = sorted(directory.glob("*.md"))
    names = {page.stem for page in pages}
    if not pages:
        return ["No wiki Markdown pages found"], 0, 0
    errors = []
    count = 0
    for page in pages:
        for line, dest in destinations(page.read_text(encoding="utf-8-sig")):
            parsed = urlsplit(dest)
            if not parsed.path:
                continue
            if parsed.scheme or parsed.netloc:
                if dest.startswith(WIKI_ORIGIN + "blob/main/"):
                    target = unquote(parsed.path.split("/blob/main/", 1)[1])
                    invalid = target not in files
                elif dest.startswith(WIKI_ORIGIN + "tree/main/"):
                    target = unquote(parsed.path.split("/tree/main/", 1)[1])
                    invalid = target not in repo_dirs
                elif dest.startswith(WIKI_ORIGIN + "wiki/"):
                    invalid = unquote(parsed.path.split("/wiki/", 1)[1]) not in names
                else:
                    continue
            else:
                # Wiki routes are extensionless flat page names, not repo paths.
                invalid = unquote(parsed.path) not in names
            count += 1
            if invalid:
                errors.append(f"{page.name}:{line}: invalid wiki route {dest!r}")
    return errors, len(pages), count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--json",action="store_true",help="emit one JSON result")
    wiki = parser.add_mutually_exclusive_group()
    wiki.add_argument("--render-wiki",type=Path,help="render tracked wiki source into an empty staging directory")
    wiki.add_argument("--check-wiki",type=Path,help="validate wiki routes in an existing local checkout")
    args=parse_cli(parser,"documentation-check")
    root=args.root.resolve()
    if args.render_wiki:
        render_wiki(root,args.render_wiki.resolve())
        errors,files,links=check_wiki(root,args.render_wiki.resolve())
    elif args.check_wiki:
        errors,files,links=check_wiki(root,args.check_wiki.resolve())
    else:
        errors, files, links = check(root)
    log=get_logger("documentation-check")
    for issue in errors:
        log.error("%s",issue)
    if args.json:
        print(json.dumps({"files":files,"links":links,"issues":errors}))
    else:
        summary = (f"Checked {files} wiki pages and {links} routed links; {len(errors)} issues"
                   if args.render_wiki or args.check_wiki else
                   f"Checked {files} tracked Markdown files and {links} local file references; {len(errors)} issues")
        print(summary)
    return int(bool(errors))


if __name__ == "__main__":
    with cli_failures("documentation-check"):
        raise SystemExit(main())
