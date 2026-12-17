"""Check flat playtest ZIP contents and local Markdown links without network access."""
import hashlib
import pathlib
import posixpath
import re
import sys
import urllib.parse
import zipfile

EXPECTED = {
    "ghost": {"black_2d_win32_sample.exe", "LICENSE",
              "ghost_circuit.md", "ghost_circuit_playtest.md"},
    "physics": {"black_2d_physics_workbench.exe", "black_2d_impact_lab.exe",
                "LICENSE", "physics2d.md", "rigid_contacts2d.md",
                "rotating_ccd2d.md", "physics-rigid-body-roadmap-2026-12-17.md"},
}


def check(condition, message):
    if not condition:
        raise RuntimeError(message)


def verify(kind, archive, build):
    with zipfile.ZipFile(archive) as z:
        names = z.namelist()
        check(len(names) == len(set(names)), "duplicate ZIP members")
        check(set(names) == EXPECTED[kind], f"unexpected inventory: {names}")
        check(z.testzip() is None, "corrupt ZIP member")
        links = 0
        for name in names:
            data = z.read(name)
            if name.endswith(".exe"):
                check(data[:2] == b"MZ", f"not a PE file: {name}")
                check(data == (build / name).read_bytes(), f"binary differs from build: {name}")
            if not name.endswith(".md"):
                continue
            doc = data.decode("utf-8-sig")
            for target in re.findall(r"\]\(([^)]+)\)", doc):
                url = urllib.parse.urlsplit(target)
                if url.scheme or url.netloc or not url.path:
                    continue
                path = posixpath.normpath(posixpath.join(posixpath.dirname(name), urllib.parse.unquote(url.path)))
                check(path in names, f"{name}: unresolved local link {target}")
                links += 1
        print(f"{kind}: {len(names)} files, {links} local links, binary parity PASS")
    print(f"SHA256 {hashlib.sha256(archive.read_bytes()).hexdigest()} {archive.name}")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit("usage: offline_package_test.py ghost.zip physics.zip Release-directory")
    verify("ghost", pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[3]))
    verify("physics", pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3]))
