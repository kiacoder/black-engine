"""Opt-in local native-editor MCP connection. Only the editor user grants
one selected transform and reviews a bounded proposal. No listening socket,
automated approval, file access or executable choice in protocol requests.
"""
import argparse
import json
import math
import queue
import subprocess
import sys
import threading
from pathlib import Path

from black_intelligence_mcp import PREFIX, error, handle, parse, result
from black_intelligence_mcp_client import frames

TOOLS = [
    {"name": "read_selection", "description": "Read the single user-shared detached transform; waiting until the editor grants it",
     "inputSchema": {"type": "object", "additionalProperties": False}},
    {"name": "propose_translation", "description": "Submit one +/-0.1 m X translation for the editor user's separate review",
     "inputSchema": {"type": "object", "properties": {"direction": {"type": "string", "enum": ["+X", "-X"]}},
                     "required": ["direction"], "additionalProperties": False}},
    {"name": "review_status", "description": "Read the native host receipt, if available",
     "inputSchema": {"type": "object", "additionalProperties": False}},
]


class Native:
    def __init__(self, path, fixture):
        self.fixture = fixture
        self.child = subprocess.Popen([str(path), "--verify-editor" if fixture else "--editor", "--intelligence-stdio"],
                                      stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                      stderr=subprocess.DEVNULL, bufsize=0)
        self.messages = queue.Queue(maxsize=3)
        self.grant = None
        self.receipt = None
        self.submitted = False
        self.closed = False
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        try:
            for _ in range(2):
                line = self.child.stdout.readline(513)
                if not line or len(line) > 512 or not line.endswith(b"\n"):
                    break
                self.messages.put_nowait(parse(line))
        except (OSError, ValueError, UnicodeError, RecursionError, queue.Full):
            pass
        finally:
            self.messages.put_nowait(None)

    def poll(self):
        while True:
            try:
                row = self.messages.get_nowait()
            except queue.Empty:
                return
            if row is None:
                self.closed = True
                return
            if not isinstance(row, dict):
                raise ValueError("invalid native reply")
            if row.get("kind") == "grant" and self.grant is None:
                world = row.get("world")
                if (set(row) != {"kind", "object", "world"} or row["object"] != "selection" or
                        not isinstance(world, list) or len(world) != 16 or
                        any(type(x) not in (int, float) or abs(x)>3.5e38 or not math.isfinite(x) for x in world)):
                    raise ValueError("invalid native transform")
                self.grant = row
            elif (row.get("kind") == "receipt" and self.grant is not None and self.receipt is None and
                  set(row) == {"kind", "status"} and row["status"] in ("applied", "refused")):
                self.receipt = row["status"]
            else:
                raise ValueError("invalid native receipt")

    def selection(self):
        self.poll()
        if self.grant is None:
            return {"status": "closed" if self.closed else "waiting_for_editor_user"}
        return {"status": "granted_snapshot", "object": "selection", "world": self.grant["world"]}

    def proposal(self, direction):
        self.poll()
        if self.grant is None or self.submitted or self.closed or self.receipt is not None:
            raise ValueError("no open grant or proposal already submitted")
        packet = b"BE2 PROPOSE +X\n" if direction == "+X" else b"BE2 PROPOSE -X\n"
        if self.child.stdin.write(packet) != len(packet):
            raise OSError("incomplete proposal")
        self.submitted = True
        return {"status": "pending_editor_review"}

    def status(self):
        self.poll()
        return {"status": self.receipt or ("closed" if self.closed else
                "pending_editor_review" if self.submitted else "waiting_for_proposal" if self.grant else
                "waiting_for_editor_user")}

    def finish(self):
        self.child.stdin.close()  # disconnect never constitutes approval
        if self.fixture:
            try:
                if self.child.wait(timeout=60):
                    raise ValueError("native disposable verification failed")
            except subprocess.TimeoutExpired:
                self.child.kill()
                self.child.wait(timeout=5)
                raise
            finally:
                self.child.stdout.close()
        # A normal user's editor may contain unsaved work. Never kill it or
        # wait indefinitely after client exit. The process owns the UI.


def handle_live(request, native):
    if not isinstance(request, dict) or request.get("method") != "tools/call":
        response = handle(request, {})
        if response and "result" in response:
            if request.get("method") == "tools/list":
                response["result"]["tools"] = TOOLS
            if request.get("method") == "server/discover":
                response["result"]["_meta"][PREFIX + "serverInfo"]["name"] = "black-intelligence-native-editor"
        return response
    params = request.get("params")
    if not isinstance(params, dict):
        return handle(request, {})
    validation = handle({**request, "method": "tools/list", "params": {"_meta": params.get("_meta")}}, {})
    if validation is None or "error" in validation:
        return validation
    ident, name = request["id"], params.get("name")
    arguments = params.get("arguments", {})
    if set(params) - {"_meta", "name", "arguments"}:
        return error(ident, -32602, "Unexpected tool fields")
    if name == "read_selection" and arguments == {}:
        value = native.selection()
    elif name == "review_status" and arguments == {}:
        value = native.status()
    elif (name == "propose_translation" and isinstance(arguments, dict) and set(arguments) == {"direction"} and
          arguments["direction"] in ("+X", "-X")):
        try:
            value = native.proposal(arguments["direction"])
        except (OSError, ValueError):
            return error(ident, -32602, "No available grant; proposal refused")
    else:
        return error(ident, -32602, "Unsupported tool or arguments")
    return result(ident, content=[{"type": "text", "text": json.dumps(value, separators=(",", ":"), allow_nan=False)}],
                  isError=False)


def serve(native):
    pending, stop = queue.Queue(maxsize=4), threading.Event()
    threading.Thread(target=frames, args=(sys.stdin.fileno(), pending, stop), daemon=True).start()
    try:
        for _ in range(128):
            kind, line = pending.get(timeout=180)
            if kind != "line":
                break
            try:
                request = parse(line)
            except (ValueError, UnicodeError, RecursionError):
                break
            if not isinstance(request, dict) or request.get("jsonrpc") != "2.0":
                break
            response = handle_live(request, native)
            if response is not None:
                print(json.dumps(response, separators=(",", ":"), allow_nan=False), flush=True)
    except (OSError, ValueError, queue.Empty):
        pass
    finally:
        stop.set()
        native.finish()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor-exe", required=True, type=Path, help="Trusted local opt-in Black Engine Windows executable")
    parser.add_argument("--disposable-native-test", action="store_true", help="Run the hidden CPU verification fixture only")
    args = parser.parse_args()
    executable = args.editor_exe.resolve(strict=True)
    if executable.name.lower() != "black_engine.exe" or sys.platform != "win32":
        parser.error("expected a Windows Black Engine executable")
    serve(Native(executable, args.disposable_native_test))


if __name__ == "__main__":
    main()
