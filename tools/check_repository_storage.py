#!/usr/bin/env python3
"""Check tracked Git blob sizes and explicit repository-storage budgets."""
import argparse
import codecs
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
LARGE_BLOB = 512 * 1024
OID = re.compile(r"(?:[0-9a-f]{40}|[0-9a-f]{64})\Z")
PAYLOAD_SUFFIXES = frozenset({
    ".7z", ".abc", ".bin", ".blend", ".bmp", ".dae", ".dds", ".dll", ".dylib",
    ".exr", ".exe", ".fbx", ".field", ".gif", ".glb", ".gltf", ".gz", ".hdr", ".ico",
    ".jpeg", ".jpg", ".ktx", ".ktx2", ".lib", ".mp3", ".mp4", ".mtl", ".obj",
    ".ogg", ".otf", ".pdf", ".ply", ".png", ".so", ".spv", ".stl", ".svg", ".tar", ".tga", ".tif", ".tiff", ".ttf", ".usd",
    ".usda", ".usdc", ".usdz", ".wav", ".webm", ".webp", ".zip",
})
BUDGET_KEYS = ("trackedBytes", "payloadBytes", "researchBytes", "shaderBytes")


def git(*args, input=None):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], input=input)


def resolve_commit(ref):
    # Resolve first, so an arbitrary input cannot be interpreted as a Git option.
    commit = git("rev-parse", "--verify", "--end-of-options", ref + "^{commit}").decode().strip()
    if not OID.fullmatch(commit):
        raise ValueError("invalid commit ID")
    return commit


def tree_rows(ref):
    commit = resolve_commit(ref)
    rows = []
    for record in git("ls-tree", "-r", "-l", "-z", "--full-tree", commit).split(b"\0"):
        if not record:
            continue
        meta, name = record.split(b"\t", 1)
        mode, kind, oid, size = meta.split()
        if kind == b"blob":
            rows.append((name.decode("utf-8"), oid.decode("ascii"), int(size)))
    return rows


def index_rows():
    entries = []
    for record in git("ls-files", "--stage", "-z").split(b"\0"):
        if not record:
            continue
        meta, name = record.split(b"\t", 1)
        mode, oid, stage = meta.split()
        if stage != b"0":
            raise ValueError("unmerged index entry: " + name.decode("utf-8"))
        if mode == b"160000":  # submodule commit, not a local tracked blob
            continue
        oid = oid.decode("ascii")
        if not OID.fullmatch(oid):
            raise ValueError("invalid index object ID")
        entries.append((name.decode("utf-8"), oid))
    objects = sorted({oid for _, oid in entries})
    if not objects:
        return []
    raw = git("cat-file", "--batch-check=%(objectname) %(objecttype) %(objectsize)",
              input=("\n".join(objects) + "\n").encode("ascii"))
    sizes = {}
    for line in raw.decode("ascii").splitlines():
        fields = line.split()
        if len(fields) != 3 or fields[1] != "blob":
            raise ValueError("missing or non-blob index object: " + line)
        sizes[fields[0]] = int(fields[2])
    if set(sizes) != set(objects):
        raise ValueError("index object size query incomplete")
    return [(path, oid, sizes[oid]) for path, oid in entries]


def payload_path(path):
    return (path.startswith("engine/shaders/generated/") or
            Path(path).suffix.lower() in PAYLOAD_SUFFIXES)


def binary_stream(stream, size):
    """Classify a bounded blob stream without loading it into memory."""
    decoder = codecs.getincrementaldecoder("utf-8")("strict")
    binary = False
    remaining = size
    while remaining:
        data = stream.read(min(remaining, 65536))
        if not data:
            raise ValueError("truncated Git blob contents")
        remaining -= len(data)
        if not binary:
            if b"\0" in data:
                binary = True
            else:
                try:
                    decoder.decode(data, final=False)
                except UnicodeDecodeError:
                    binary = True
    if not binary:
        try:
            decoder.decode(b"", final=True)
        except UnicodeDecodeError:
            binary = True
    return binary


def binary_oids(rows):
    # Known payload paths require identity review without reading contents.
    # Inspect the other unique tracked blob bodies for NUL/non-UTF8 bytes.
    objects = {oid: size for path, oid, size in rows if not payload_path(path)}
    binary = set()
    if not objects:
        return binary
    with subprocess.Popen(["git", "-C", str(ROOT), "cat-file", "--batch"],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            for oid, size in sorted(objects.items()):
                if not OID.fullmatch(oid):
                    raise ValueError("invalid blob ID")
                proc.stdin.write((oid + "\n").encode("ascii"))
                proc.stdin.flush()
                header = proc.stdout.readline().decode("ascii").split()
                if header != [oid, "blob", str(size)]:
                    raise ValueError("unexpected Git blob header: " + " ".join(header))
                if binary_stream(proc.stdout, size):
                    binary.add(oid)
                if proc.stdout.read(1) != b"\n":
                    raise ValueError("invalid Git blob terminator")
        except BaseException:
            proc.kill()
            raise
        finally:
            proc.stdin.close()
        if proc.wait() != 0:
            raise ValueError("Git blob classification failed")
    return binary


def reviewed_payloads(rows, binary):
    return {path: (oid, size) for path, oid, size in rows
            if payload_path(path) or oid in binary}


def review_plan(rows, manifest, binary):
    current = reviewed_payloads(rows, binary)
    old = manifest["reviewedPayloads"]
    # A formerly reviewed binary path may not silently turn into a text pointer.
    approved_oids = {identity[0] for identity in old.values()}
    current.update({path: (oid, size) for path, oid, size in rows
                    if path in old or oid in approved_oids})
    return {
        "payloadReviewRequired": {path: list(identity) for path, identity in sorted(current.items())
                                  if old.get(path) != list(identity)},
        "unusedPayloadIdentities": sorted(set(old) - set(current)),
    }


def metrics(rows, binary=frozenset()):
    distinct = {oid: size for _, oid, size in rows}
    return {
        "trackedFiles": len(rows),
        "trackedBytes": sum(size for _, _, size in rows),
        "distinctBlobs": len(distinct),
        "distinctBlobBytes": sum(distinct.values()),
        "payloadBytes": sum(size for _, size in reviewed_payloads(rows, binary).values()),
        "payloadFiles": len(reviewed_payloads(rows, binary)),
        "researchBytes": sum(size for path, _, size in rows if path.startswith("research/")),
        "shaderBytes": sum(size for path, _, size in rows
                           if path.startswith("engine/shaders/generated/") or
                           (path.startswith("engine/shaders/") and path.lower().endswith(".spv"))),
        "largeFiles": sum(size >= LARGE_BLOB for _, _, size in rows),
    }


def check(rows, manifest, binary=frozenset()):
    stat = metrics(rows, binary)
    issues = []
    if manifest.get("schemaVersion") != 2 or manifest.get("thresholdBytes") != LARGE_BLOB:
        raise ValueError("unsupported storage manifest schema or threshold")
    exceptions = {}
    for item in manifest["exceptions"]:
        path, oid, size = item["path"], item["oid"], item["bytes"]
        if path in exceptions or not OID.fullmatch(oid) or type(size) is not int or size < LARGE_BLOB:
            raise ValueError("invalid or duplicate exception: " + path)
        if not isinstance(item.get("reason"), str) or not item["reason"].strip():
            raise ValueError("exception missing rationale: " + path)
        exceptions[path] = (oid, size)
    actual = {path: (oid, size) for path, oid, size in rows if size >= LARGE_BLOB}
    for path, identity in sorted(actual.items()):
        if path not in exceptions:
            issues.append("unapproved large blob: " + path + " (" + str(identity[1]) + " bytes)")
        elif exceptions[path] != identity:
            issues.append("large blob identity changed; review exception: " + path)
    # An exception may be unused after removal or reduction below the threshold.
    # Keeping it temporarily does not permit any different large identity.
    for path, identity in manifest["reviewedPayloads"].items():
        if (not isinstance(path, str) or not path or not isinstance(identity, list) or
                len(identity) != 2 or not isinstance(identity[0], str) or
                not OID.fullmatch(identity[0]) or type(identity[1]) is not int or identity[1] < 0):
            raise ValueError("invalid payload identity: " + path)
    plan = review_plan(rows, manifest, binary)
    for path in plan["payloadReviewRequired"]:
        kind = "payload identity changed" if path in manifest["reviewedPayloads"] else "unapproved payload"
        issues.append(kind + "; review exact object: " + path)
    budgets = manifest["budgets"]
    if set(budgets) != set(BUDGET_KEYS):
        raise ValueError("storage budget keys do not match policy")
    for key in BUDGET_KEYS:
        limit = budgets[key]
        if type(limit) is not int or limit <= 0:
            raise ValueError("invalid budget: " + key)
        if stat[key] > limit:
            issues.append(f"{key} exceeds budget: {stat[key]} > {limit} bytes")
    return stat, issues


def unique_json_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate manifest key: " + key)
        result[key] = value
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--ref", default="HEAD", help="commit to inspect (default HEAD)")
    source.add_argument("--index", action="store_true", help="inspect staged tree instead")
    parser.add_argument("--json", action="store_true", help="emit structured metrics and issues")
    parser.add_argument("--review-plan", action="store_true", help="report proposed identity changes; never write the manifest")
    args = parser.parse_args()
    try:
        # In a precommit index check use the staged manifest, not unstaged edits.
        ref = None if args.index else resolve_commit(args.ref)
        manifest = json.loads(git("show", ":tools/repository_storage_budget.json" if args.index
                                  else ref + ":tools/repository_storage_budget.json").decode("utf-8"),
                              object_pairs_hook=unique_json_object)
        rows = index_rows() if args.index else tree_rows(ref)
        binary = binary_oids(rows)
        stat, issues = check(rows, manifest, binary)
    except (KeyError, TypeError, ValueError, OSError, subprocess.SubprocessError) as exc:
        print("Repository storage check failed: " + str(exc), file=sys.stderr)
        return 2
    if args.json or args.review_plan:
        output = {"metrics": stat, "issues": issues}
        if args.review_plan:
            output["reviewPlan"] = review_plan(rows, manifest, binary)
        print(json.dumps(output, sort_keys=True))
    else:
        print(f"Tracked {stat['trackedFiles']} files, {stat['trackedBytes']} bytes; "
              f"{stat['distinctBlobs']} unique blobs, {stat['distinctBlobBytes']} unique bytes; "
              f"{stat['largeFiles']} large files; {stat['payloadFiles']} identity-reviewed payload paths.")
        for key in BUDGET_KEYS:
            print(f"{key}: {stat[key]} / {manifest['budgets'][key]} bytes")
        for issue in issues:
            print(issue, file=sys.stderr)
        print(f"Repository storage budget: {'FAIL' if issues else 'PASS'} ({len(issues)} issues)")
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
