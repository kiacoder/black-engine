"""Disposable Black Intelligence MCP stdio client bridge.

The trusted launcher selects a fixed fixture executable. MCP exposes only
read and proposal; approval/dispatch never appear as protocol operations.
The optional launch flag is for deterministic synthetic acceptance tests only.
"""
import argparse
import json
import os
import queue
import subprocess
import sys
import threading
from pathlib import Path

from black_intelligence_mcp import LIMIT, PREFIX, VERSION, error, handle, parse, result

MAX_REQUESTS = 32
HOST_REQUESTS = 16
IDLE_SECONDS = 20
HOST_TIMEOUT = 5
TOOLS = [
    {"name": "read_scene", "description": "Read the disposable fixture",
     "inputSchema": {"type": "object", "additionalProperties": False}},
    {"name": "propose_transform", "description": "Propose only the fixture's isolated x=2 transform",
     "inputSchema": {"type": "object", "properties": {
         "object": {"type": "string", "enum": ["object-A"]},
         "x": {"type": "integer", "enum": [2]}},
         "required": ["object", "x"], "additionalProperties": False}},
]


def frames(fd, output, stop):
    """Bounded raw fd reads avoid a buffered-stdin lock at idle shutdown."""
    pending = bytearray()
    try:
        while not stop.is_set():
            chunk = os.read(fd, 4096)
            if not chunk:
                output.put(("bad" if pending else "eof", None), timeout=1)
                return
            for value in chunk:
                pending.append(value)
                if len(pending) > LIMIT:
                    output.put(("bad", None), timeout=1)
                    return
                if value == 10:
                    while not stop.is_set():
                        try:
                            output.put(("line", bytes(pending)), timeout=0.25)
                            break
                        except queue.Full:
                            continue
                    pending.clear()
    except (OSError, queue.Full):
        return


class Fixture:
    def __init__(self, path, approve):
        self.path = path
        self.approve = approve
        self.child = None
        self.reader = None
        self.lines = queue.Queue(maxsize=8)
        self.count = 0

    def _read(self):
        try:
            while True:
                line = self.child.stdout.readline(128)
                if not line:
                    break
                if not line.endswith(b"\n"):
                    self.lines.put_nowait(None)
                    return
                self.lines.put_nowait(line.rstrip(b"\r\n"))
        except (OSError, queue.Full):
            pass

    def receive(self):
        line = self.lines.get(timeout=HOST_TIMEOUT)
        if line is None:
            raise ValueError("invalid fixture response")
        return line

    def request(self, command):
        if self.child is None:
            flags = ["--approve-disposable-fixture"] if self.approve else []
            self.child = subprocess.Popen([str(self.path), *flags], stdin=subprocess.PIPE,
                                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
            self.reader = threading.Thread(target=self._read, daemon=True)
            self.reader.start()
            if self.receive() != b"BE1 READY":
                raise ValueError("invalid fixture handshake")
        self.count += 1
        if self.count > HOST_REQUESTS:
            raise ValueError("fixture request limit")
        self.child.stdin.write(command + b"\n")
        self.child.stdin.flush()
        return self.receive()

    def finish(self, clean):
        if self.child is None:
            return
        try:
            if not clean:
                self.child.kill()  # never deliver clean EOF to an approved fixture
                self.child.wait(timeout=HOST_TIMEOUT)
                print("BE1 ADAPTER ABORTED; no approval", file=sys.stderr)
                return
            self.child.stdin.close()
            receipt = self.receive()
            if receipt == b"BE1 HOST APPROVED x=2 undo=1" and self.approve:
                undo = self.receive()
                if undo != b"BE1 HOST UNDID x=0 redo=1":
                    raise ValueError("missing fixture undo")
                print(receipt.decode(), file=sys.stderr)
                print(undo.decode(), file=sys.stderr)
            elif receipt == b"BE1 HOST DECLINED x=0 undo=0":
                print(receipt.decode(), file=sys.stderr)
            else:
                raise ValueError("unexpected fixture receipt")
            if self.receive() != b"BE1 CLOSED" or self.child.wait(timeout=HOST_TIMEOUT):
                raise ValueError("fixture did not close")
        finally:
            if self.child.poll() is None:
                self.child.kill()
                self.child.wait(timeout=HOST_TIMEOUT)
            if not self.child.stdin.closed:
                self.child.stdin.close()
            if self.reader is not None:
                self.reader.join(timeout=1)
            self.child.stdout.close()


def handle_client(request, fixture):
    # Reuse the read-only sample's JSON-RPC and protocol metadata validation,
    # including notification handling and unsupported-version diagnostics.
    if not isinstance(request, dict) or request.get("method") != "tools/call":
        response = handle(request, {})
        if response and request.get("method") == "tools/list" and "result" in response:
            response["result"]["tools"] = TOOLS
        if response and request.get("method") == "server/discover" and "result" in response:
            response["result"]["_meta"][PREFIX + "serverInfo"]["name"] = "black-intelligence-disposable-client"
        return response
    params = request.get("params")
    # Validate envelope/metadata using the shared helper without dispatch.
    if not isinstance(params, dict):
        return handle(request, {})
    validation = handle({**request, "method": "tools/list",
                         "params": {"_meta": params.get("_meta")}}, {})
    if validation is None or "error" in validation:
        return validation
    identifier = request["id"]
    if set(params) - {"_meta", "name", "arguments"}:
        return error(identifier, -32602, "Unexpected tool fields")
    name = params.get("name")
    arguments = params.get("arguments", {})
    if name == "read_scene" and arguments == {}:
        reply = fixture.request(b"BE1 READ")
        if reply != b"BE1 STATE object-A x=0 undo=0":
            raise ValueError("invalid read reply")
        value = {"fixture": "disposable", "object": "object-A", "x": 0, "undo": 0}
    elif (name == "propose_transform" and isinstance(arguments, dict)
          and set(arguments) == {"object", "x"} and arguments["object"] == "object-A"
          and type(arguments["x"]) is int and arguments["x"] == 2):
        reply = fixture.request(b"BE1 PROPOSE object-A x=2")
        if reply == b"BE1 REFUSED PENDING":
            return error(identifier, -32602, "A proposal is already pending")
        if reply != b"BE1 PROPOSED pending":
            raise ValueError("invalid proposal reply")
        value = {"status": "pending", "object": "object-A", "x": 2}
    else:
        return error(identifier, -32602, "Unsupported tool or arguments")
    return result(identifier, content=[{"type": "text", "text": json.dumps(value, separators=(",", ":"))}],
                  isError=False)


def serve(fixture):
    pending = queue.Queue(maxsize=4)
    stop = threading.Event()
    reader = threading.Thread(target=frames, args=(sys.stdin.fileno(), pending, stop), daemon=True)
    reader.start()
    clean = False
    try:
        count = 0
        while True:
            kind, line = pending.get(timeout=IDLE_SECONDS)
            if kind == "eof":
                clean = True
                break
            if kind != "line" or count >= MAX_REQUESTS:
                break
            count += 1
            try:
                request = parse(line)
            except (ValueError, UnicodeError, RecursionError):
                response = error(None, -32700, "Invalid JSON")
                sys.stdout.write(json.dumps(response) + "\n")
                sys.stdout.flush()
                break
            if not isinstance(request, dict) or request.get("jsonrpc") != "2.0":
                break
            response = handle_client(request, fixture)
            if response is not None:
                sys.stdout.write(json.dumps(response, separators=(",", ":"), allow_nan=False) + "\n")
                sys.stdout.flush()
    except (ValueError, OSError, queue.Empty, subprocess.SubprocessError):
        clean = False
    finally:
        stop.set()
        fixture.finish(clean)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fixture-exe", required=True, type=Path)
    parser.add_argument("--approve-disposable-fixture", action="store_true")
    args = parser.parse_args()
    executable = args.fixture_exe.resolve(strict=True)
    if executable.name not in ("black_intelligence_client_host", "black_intelligence_client_host.exe"):
        parser.error("expected the built-in disposable client host")
    serve(Fixture(executable, args.approve_disposable_fixture))


if __name__ == "__main__":
    main()
