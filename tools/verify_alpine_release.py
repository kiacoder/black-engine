"""Check the exact Alpine Pass ZIP against its published SHA-256 and source claim.

Checksum and embedded provenance are not a digital signature. Verify a separate
GitHub build attestation for a signed source-to-artifact claim when available.
"""
import argparse
import hashlib
import re
import sys
import zipfile
from pathlib import Path

NAME = "black-engine-alpine-pass-windows-x64.zip"
PREFIX = "Black-Engine-Alpine-Pass/"
SOURCE = "https://github.com/kiacoder/black-engine/tree/"
MAX_ZIP = 256 * 1024 * 1024


def verify(bundle, checksums, expected_commit=None):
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
        required = {PREFIX + name for name in
                    ("Black-Engine-Alpine-Pass.exe", "BUILD-INFO.txt", "LICENSE", "START-HERE.txt")}
        if not required <= names or len(names) != len(members) or len(members) > 40:
            raise ValueError("unexpected or incomplete ZIP membership")
        if sum(member.file_size for member in members) > MAX_ZIP:
            raise ValueError("unexpected uncompressed package size")
        if archive.getinfo(PREFIX + "BUILD-INFO.txt").file_size > 4096:
            raise ValueError("unexpected build info size")
        claim = archive.read(PREFIX + "BUILD-INFO.txt").decode("ascii").strip()
        match = re.fullmatch("Source: " + re.escape(SOURCE) + "([0-9a-f]{40})", claim)
        if not match or (expected_commit is not None and match.group(1) != expected_commit):
            raise ValueError("build source claim mismatch")
        if archive.testzip() is not None:
            raise ValueError("ZIP CRC mismatch")
    return actual, match.group(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("zip", type=Path)
    parser.add_argument("checksums", type=Path)
    parser.add_argument("--commit")
    args = parser.parse_args()
    try:
        digest, commit = verify(args.zip, args.checksums, args.commit)
    except (OSError, ValueError, UnicodeError, zipfile.BadZipFile) as error:
        print(f"Alpine Pass verification failed: {error}", file=sys.stderr)
        return 1
    print(f"Verified SHA-256 {digest}; embedded source claim {commit} (not signature verification)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
