#!/usr/bin/env python3
"""Explicit opt-in isolated native Alembic cook, separate from trusted CLI.

The specified native executable and operating-system runtime are trusted.
Linux strict isolation is mandatory for this path; no implicit downgrade.
The published cache is created exclusively after an isolated validation pass.
"""
from __future__ import annotations

import argparse
from cli_diagnostics import parse_cli, report_error, get_logger
import hashlib
import os
from pathlib import Path
import stat
import sys
import tempfile

MAX_SOURCE = 128 * 1024 * 1024
MAX_CACHE = 256 * 1024 * 1024 + 1024 * 1024


def snapshot(source: Path, destination: Path) -> str:
    flags = os.O_RDONLY | os.O_CLOEXEC | os.O_NOFOLLOW | os.O_NONBLOCK
    fd = os.open(source, flags)
    with os.fdopen(fd, "rb") as src:
        before = os.fstat(src.fileno())
        if not stat.S_ISREG(before.st_mode) or not 16 <= before.st_size <= MAX_SOURCE:
            raise ValueError("Alembic source must be a bounded regular file")
        h = hashlib.sha256()
        total = 0
        with destination.open("xb") as out:
            first = src.read(5)
            if first != b"Ogawa":
                raise ValueError("native Ogawa source expected")
            out.write(first)
            h.update(first)
            total += len(first)
            while chunk := src.read(min(1024 * 1024, MAX_SOURCE + 1 - total)):
                total += len(chunk)
                if total > MAX_SOURCE:
                    raise ValueError("Alembic source exceeds snapshot budget")
                out.write(chunk)
                h.update(chunk)
            after = os.fstat(src.fileno())
            if (total != before.st_size or before.st_size != after.st_size
                    or before.st_mtime_ns != after.st_mtime_ns
                    or before.st_ctime_ns != after.st_ctime_ns):
                raise ValueError("source changed while snapshotting")
        destination.chmod(0o400)
        return h.hexdigest()


def trusted_runtime_paths():
    # Explicit read-only operating-system runtime roots (not user homes).
    # The supplied SDK CLI is expected to be pinned and statically linked
    # to Alembic/Imath, with only regular system dynamic libraries required.
    paths = (Path("/usr/lib"), Path("/usr/lib64"), Path("/lib"), Path("/lib64"),
             Path("/etc/ld.so.cache"))
    return tuple(sorted({p.resolve(strict=True) for p in paths if p.exists()}))


def checked_cache(path: Path) -> None:
    meta = path.lstat()
    if not stat.S_ISREG(meta.st_mode) or meta.st_nlink != 1 or not 1 <= meta.st_size <= MAX_CACHE:
        raise ValueError("native worker produced an invalid or oversized cache file")


def cook(source: Path, target: Path, cli: Path) -> None:
    # Do not import platform-specific runner or touch files on an unsupported host.
    if sys.platform != "linux":
        raise RuntimeError("Strict Alembic isolation unavailable on this OS; trusted CLI is separate")
    from import_worker_isolation import run_strict_worker

    cli = cli.resolve(strict=True)
    if not cli.is_file() or not os.access(cli, os.X_OK):
        raise ValueError("trusted native CLI executable required")
    target = target.parent.resolve(strict=True) / target.name
    if target.suffix != ".bgcache" or target.exists() or target.is_symlink():
        raise ValueError("refusing existing or invalid cache destination")
    # Staging on the target filesystem permits exclusive atomic hard-link
    # publication. Only the exact private result directory is writable by cook.
    with tempfile.TemporaryDirectory(prefix=".black-abc-isolate-", dir=target.parent) as tmp:
        private = Path(tmp)
        stage = private / "input"
        result = private / "result"
        stage.mkdir(mode=0o700)
        result.mkdir(mode=0o700)
        validation = private / "validation"
        validation.mkdir(mode=0o700)
        staged_source = stage / "source.abc"
        staged_cache = result / "cooked.bgcache"
        source_sha = snapshot(source, staged_source)
        runtime = trusted_runtime_paths()
        cooked = run_strict_worker(
            [str(cli), "alembic-cook", str(staged_source), str(staged_cache)],
            private_root=private, cwd=result, read_paths=(staged_source,),
            write_paths=(result,), runtime_read_paths=runtime,
            runtime_execute_paths=(cli,))
        if cooked.returncode:
            raise ValueError("isolated native Alembic cook refused: " + cooked.stderr[-4096:])
        checked_cache(staged_cache)
        # Re-open the output inside a separate strict worker with read-only cache access. The
        # input snapshot is not in this validation worker's read allowlist.
        played = run_strict_worker(
            [str(cli), "stream-play", str(staged_cache)],
            private_root=private, cwd=validation, read_paths=(staged_cache,),
            write_paths=(validation,), runtime_read_paths=runtime, runtime_execute_paths=(cli,))
        if played.returncode:
            raise ValueError("isolated cache playback refused: " + played.stderr[-4096:])
        checked_cache(staged_cache)
        staged_cache.chmod(0o600)
        # link() never replaces an existing destination, including a symlink.
        # The private directory is cleaned on return; original inode remains.
        os.link(staged_cache, target, follow_symlinks=False)
        print(f"STRICT_ALEMBIC_COOK PASS source_sha256={source_sha} output={target}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cli", type=Path, required=True, help="trusted native SDK-enabled CLI")
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args=parse_cli(parser,"alembic-import")
    try:
        cook(args.source, args.output, args.cli)
        return 0
    except Exception as exc:
        report_error("alembic-import","Strict Alembic cook refused",exc)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())