"""Count physical and nonblank lines in a committed Black Engine Git tree."""
import argparse
from cli_diagnostics import parse_cli, cli_failures, get_logger
from collections import defaultdict
import json
from pathlib import PurePosixPath
import subprocess

SOURCE_SUFFIXES = {
    ".h", ".hpp", ".c", ".cc", ".cpp", ".py", ".cmake", ".cmd", ".ps1", ".sh",
    ".glsl", ".hlsl", ".vert", ".frag", ".comp", ".js", ".mjs", ".rc", ".yml", ".yaml",
}


def category(path):
    item = PurePosixPath(path)
    if path.startswith("engine/shaders/generated/"):
        return "Generated shader headers"
    if item.suffix.lower() == ".md":
        return "Documentation (Markdown)"
    if item.suffix.lower() in SOURCE_SUFFIXES or item.name == "CMakeLists.txt":
        if path.startswith("engine/"):
            return "Engine source"
        if path.startswith("tests/"):
            return "Test and sample source"
        return "App, tooling, build and CI source"
    return "Other tracked text"


def decoded_text(data):
    if data.startswith((b"\xff\xfe", b"\xfe\xff")):
        encoding = "utf-16"
    elif b"\0" in data:
        return None
    else:
        encoding = "utf-8-sig"
    try:
        text = data.decode(encoding)
    except UnicodeDecodeError:
        return None
    if any(ord(c) < 32 and c not in "\r\n\t\f\v" for c in text):
        return None
    return text


def count(revision):
    commit = subprocess.check_output(
        ["git", "rev-parse", "--verify", f"{revision}^{{commit}}"], text=True
    ).strip()
    rows = subprocess.check_output(["git", "ls-tree", "-r", "-z", commit])
    stats = defaultdict(lambda: {"files": 0, "lines": 0, "nonblank": 0})
    totals = {"text_files": 0, "lines": 0, "nonblank": 0, "non_text": 0, "symlinks": 0, "other": 0}
    with subprocess.Popen(["git", "cat-file", "--batch"], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as blobs:
        for record in rows.split(b"\0"):
            if not record:
                continue
            entry, path = record.split(b"\t", 1)
            mode, kind, oid = entry.split()
            if mode == b"120000":
                totals["symlinks"] += 1
                continue
            if kind != b"blob":
                totals["other"] += 1
                continue
            blobs.stdin.write(oid + b"\n")
            blobs.stdin.flush()
            header = blobs.stdout.readline().split()
            if len(header) != 3 or header[:2] != [oid, b"blob"]:
                raise RuntimeError(f"Unexpected git cat-file record: {header!r}")
            length = int(header[2])
            data = blobs.stdout.read(length)
            if len(data) != length or blobs.stdout.read(1) != b"\n":
                raise RuntimeError("Truncated git blob")
            text = decoded_text(data)
            if text is None:
                totals["non_text"] += 1
                continue
            # Normalize Git text line endings, not Unicode separators in prose.
            lines = text.replace("\r\n", "\n").replace("\r", "\n").split("\n") if text else []
            if lines and not lines[-1]:
                lines.pop()
            nonblank = sum(bool(line.strip()) for line in lines)
            group = stats[category(path.decode("utf-8", "surrogateescape"))]
            group["files"] += 1
            group["lines"] += len(lines)
            group["nonblank"] += nonblank
            totals["text_files"] += 1
            totals["lines"] += len(lines)
            totals["nonblank"] += nonblank
        blobs.stdin.close()
        if blobs.wait():
            raise RuntimeError("git cat-file failed")
    return {"commit": commit, "groups": dict(stats), "totals": totals}


if __name__ == "__main__":
    with cli_failures("repository-lines"):
        parser = argparse.ArgumentParser(description=__doc__)
        parser.add_argument("revision", nargs="?", default="HEAD")
        args=parse_cli(parser,"repository-lines")
        print(json.dumps(count(args.revision), indent=2))
