"""Optional read-only MCP stdio sample for the built-in disposable Scene.

Host chooses the exact local snapshot executable at launch. Provider requests
cannot supply file paths, commands, approvals, credentials or a live project.
No sockets, model dependencies or automatic network access.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

VERSION = "2026-07-28"
LIMIT = 16384
PREFIX = "io.modelcontextprotocol/"
TOOLS = [
    {"name": "read_scene", "description": "Read the disposable engine Scene snapshot",
     "inputSchema": {"type": "object", "additionalProperties": False}},
    {"name": "read_scene_diagnostics", "description": "Read actual disposable Scene counters",
     "inputSchema": {"type": "object", "additionalProperties": False}},
]


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate JSON member")
        result[key] = value
    return result


def invalid_constant(_):
    raise ValueError("nonfinite JSON constant")


def parse(raw):
    return json.loads(raw.decode("utf-8"), object_pairs_hook=unique,
                      parse_constant=invalid_constant)


def error(identifier, code, message, data=None):
    response = {"jsonrpc": "2.0", "error": {"code": code, "message": message}}
    if identifier is not None:
        response["id"] = identifier
    if data is not None:
        response["error"]["data"] = data
    return response


def result(identifier, **fields):
    return {"jsonrpc": "2.0", "id": identifier,
            "result": {"resultType": "complete", **fields}}


def handle(request, snapshot):
    if not isinstance(request, dict) or request.get("jsonrpc") != "2.0":
        return error(None, -32600, "Invalid request")
    method = request.get("method")
    identifier = request.get("id")
    if not isinstance(method, str):
        return error(None, -32600, "Invalid method")
    if "id" not in request:
        return None  # notifications never trigger a tool or receive a response
    if type(identifier) not in (int, str) or (isinstance(identifier, str) and len(identifier) > 128):
        return error(None, -32600, "Invalid identifier")
    params = request.get("params", {})
    if not isinstance(params, dict):
        return error(identifier, -32602, "Invalid params")
    meta = params.get("_meta")
    if not isinstance(meta, dict):
        return error(identifier, -32602, "Missing protocol metadata")
    version = meta.get(PREFIX + "protocolVersion")
    if not isinstance(version, str) or len(version) > 64:
        return error(identifier, -32602, "Missing protocol version")
    if version != VERSION:
        return error(identifier, -32022, "Unsupported protocol version",
                     {"supported": [VERSION], "requested": version})
    info = meta.get(PREFIX + "clientInfo")
    if (not isinstance(info, dict) or
            any(not isinstance(info.get(k), str) or not 0 < len(info[k]) <= 128
                for k in ("name", "version")) or
            not isinstance(meta.get(PREFIX + "clientCapabilities"), dict)):
        return error(identifier, -32602, "Invalid client metadata")
    if method == "server/discover" and set(params) == {"_meta"}:
        return result(identifier, supportedVersions=[VERSION], capabilities={"tools": {}},
                      _meta={PREFIX + "serverInfo": {"name": "black-intelligence-fixture", "version": "0.1.0"}})
    if method == "tools/list" and set(params) == {"_meta"}:
        return result(identifier, tools=TOOLS)
    if method == "tools/call":
        if set(params) - {"_meta", "name", "arguments"} or params.get("arguments", {}) != {}:
            return error(identifier, -32602, "Read-only fixture accepts no tool arguments")
        name = params.get("name")
        if name == "read_scene":
            value = snapshot["scene"]
        elif name == "read_scene_diagnostics":
            value = snapshot["diagnostics"]
        else:
            return error(identifier, -32602, "Unsupported tool")
        return result(identifier, content=[{"type": "text", "text": json.dumps(value, separators=(",", ":"))}],
                      isError=False)
    return error(identifier, -32601, "Method not supported")


def serve(snapshot, source, sink):
    while True:
        line = source.readline(LIMIT + 1)
        if not line:
            return
        if len(line) > LIMIT or not line.endswith(b"\n"):
            # Stop instead of buffering/draining attacker-controlled lengths.
            return
        try:
            response = handle(parse(line), snapshot)
        except (ValueError, UnicodeError, RecursionError):
            response = error(None, -32700, "Invalid JSON")
        if response is not None:
            sink.write(json.dumps(response, separators=(",", ":"), allow_nan=False).encode("utf-8") + b"\n")
            sink.flush()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--snapshot-exe", required=True, type=Path,
                        help="Host-selected built-in Black Intelligence fixture executable")
    args = parser.parse_args()
    executable = args.snapshot_exe.resolve(strict=True)
    # The argument is host configuration, never a protocol field.
    if executable.name not in ("black_intelligence_snapshot", "black_intelligence_snapshot.exe"):
        parser.error("expected the built-in snapshot executable")
    run = subprocess.run([str(executable)], capture_output=True, check=True, timeout=10)
    if len(run.stdout) > LIMIT:
        raise ValueError("snapshot exceeds fixed budget")
    snapshot = parse(run.stdout)
    if snapshot.get("fixture") != "disposable":
        raise ValueError("not the disposable engine fixture")
    serve(snapshot, sys.stdin.buffer, sys.stdout.buffer)


if __name__ == "__main__":
    main()
