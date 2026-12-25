"""Check the exact Alpine Pass ZIP against its published SHA-256 and source claim.

Checksum and embedded provenance are not a digital signature. Verify a separate
GitHub build attestation for a signed source-to-artifact claim when available.
"""
import argparse
import hashlib
import re
import stat
import subprocess
import sys
import zipfile
from pathlib import Path

NAME = "black-engine-alpine-pass-windows-x64.zip"
PREFIX = "Black-Engine-Alpine-Pass/"
SOURCE = "https://github.com/kiacoder/black-engine/tree/"
MAX_ZIP = 256 * 1024 * 1024
ROOT = Path(__file__).resolve().parents[1]
BASE_MEMBERS = {"Black-Engine-Alpine-Pass.exe", "BUILD-INFO.txt", "LICENSE", "START-HERE.txt"}
CANDIDATE_SOURCE_FILES = {
    "LICENSE": "LICENSE",
    "THIRD_PARTY_NOTICES.md": "THIRD_PARTY_NOTICES.md",
    "third-party-native.cdx.json": "third-party-native.cdx.json",
    "ufbx-LICENSE.txt": "engine/third_party/ufbx/LICENSE",
    "libjpeg-turbo-LICENSE.md": "engine/third_party/libjpeg-turbo/LICENSE.md",
    "README.ijg": "engine/third_party/libjpeg-turbo/README.ijg",
    "ALEMBIC-LICENSE.txt": "engine/alembic_vendor/ALEMBIC-LICENSE.txt",
    "IMATH-LICENSE.md": "engine/alembic_vendor/IMATH-LICENSE.md",
}


def source_file(commit, path):
    # All expected inventory/notice members are text. A checkout can translate
    # LF to CRLF on Windows; otherwise bytes must match the pinned Git object.
    return subprocess.check_output(
        ["git", "-C", str(ROOT), "show", f"{commit}:{path}"]
    ).replace(b"\r\n", b"\n")


def verify(bundle, checksums, expected_commit=None, candidate=False):
    if expected_commit is not None and not re.fullmatch(r"[0-9a-f]{40}", expected_commit):
        raise ValueError("expected a full lowercase Git commit SHA")
    if candidate and expected_commit is None:
        raise ValueError("candidate verification requires the expected source commit")
    if bundle.name != NAME or bundle.stat().st_size > MAX_ZIP:
        raise ValueError("unexpected ZIP name or size")
    if checksums.stat().st_size > 4096:
        raise ValueError("unexpected checksum file size")
    expected = re.fullmatch(r"([0-9a-fA-F]{64})[ \t]+" + re.escape(NAME),
                            checksums.read_text(encoding="ascii").strip())
    if not expected:
        raise ValueError("expected exactly one checksum for Alpine Pass")
    with bundle.open("rb") as stream:
        actual = hashlib.file_digest(stream, "sha256").hexdigest()
    if actual != expected.group(1).lower():
        raise ValueError("SHA-256 mismatch")
    with zipfile.ZipFile(bundle) as archive:
        members = archive.infolist()
        names = {member.filename for member in members}
        required = {PREFIX + name for name in BASE_MEMBERS}
        allowed = {PREFIX + name for name in BASE_MEMBERS | CANDIDATE_SOURCE_FILES.keys()}
        if candidate:
            required = allowed
        if not required <= names or not names <= allowed | {PREFIX} or len(names) != len(members):
            raise ValueError("unexpected or incomplete ZIP membership")
        for member in members:
            mode = stat.S_IFMT(member.external_attr >> 16)
            if member.flag_bits & 1:
                raise ValueError("encrypted package member refused")
            if member.filename == PREFIX:
                if not member.is_dir() or mode not in (0, stat.S_IFDIR) or member.file_size:
                    raise ValueError("invalid package root directory")
            elif member.is_dir() or mode not in (0, stat.S_IFREG):
                raise ValueError("nonregular package member refused")
        if sum(member.file_size for member in members) > MAX_ZIP:
            raise ValueError("unexpected uncompressed package size")
        if archive.getinfo(PREFIX + "BUILD-INFO.txt").file_size > 4096:
            raise ValueError("unexpected build info size")
        claim = archive.read(PREFIX + "BUILD-INFO.txt").decode("ascii").strip()
        match = re.fullmatch("Source: " + re.escape(SOURCE) + "([0-9a-f]{40})", claim)
        if not match or (expected_commit is not None and match.group(1) != expected_commit):
            raise ValueError("build source claim mismatch")
        if candidate:
            for name, path in CANDIDATE_SOURCE_FILES.items():
                member = archive.getinfo(PREFIX + name)
                if member.file_size > 1024 * 1024:
                    raise ValueError("unexpected inventory/notice size")
                if archive.read(member).replace(b"\r\n", b"\n") != source_file(expected_commit, path):
                    raise ValueError("candidate source inventory/notice mismatch: " + name)
        if archive.testzip() is not None:
            raise ValueError("ZIP CRC mismatch")
    return actual, match.group(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    parser.add_argument("checksums", type=Path)
    parser.add_argument("--commit")
    parser.add_argument("--candidate", action="store_true", help="Require all notices/inventory and compare with --commit Git source blobs")
    args = parser.parse_args()
    try:
        digest, commit = verify(args.zip, args.checksums, args.commit, args.candidate)
    except (OSError, ValueError, UnicodeError, subprocess.CalledProcessError, zipfile.BadZipFile) as error:
        print(f"Alpine Pass verification failed: {error}", file=sys.stderr)
        return 1
    print(f"Verified SHA-256 {digest}; embedded source claim {commit} (not signature verification)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
