"""Actual independent client to the hidden native Windows editor fixture."""
import json
import queue
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
META = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
        "io.modelcontextprotocol/clientInfo": {"name": "native-client-test", "version": "1"},
        "io.modelcontextprotocol/clientCapabilities": {}}


def receiver(child):
    records = queue.Queue()
    def read():
        for line in child.stdout:
            records.put(json.loads(line))
    threading.Thread(target=read, daemon=True).start()
    return records


def direct(exe, packet, expected):
    child = subprocess.Popen([str(exe), "--verify-editor", "--intelligence-stdio"],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    rows = receiver(child)
    try:
        grant = rows.get(timeout=15)
        assert grant == {"kind": "grant", "object": "selection",
                         "world": [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]}, grant
        if packet is None:
            child.stdin.close()
        else:
            child.stdin.write(packet)
            child.stdin.flush()
        assert rows.get(timeout=10) == {"kind": "receipt", "status": expected}
        if not child.stdin.closed:
            child.stdin.close()
        assert child.wait(timeout=90) == 0
    finally:
        if child.poll() is None:
            child.kill()
            child.wait(timeout=5)
        if not child.stdin.closed:
            child.stdin.close()
        child.stdout.close()


def mcp(exe):
    child = subprocess.Popen([sys.executable, str(ROOT / "tools/black_intelligence_mcp_live.py"),
                             "--editor-exe", str(exe), "--disposable-native-test"],
                             stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    rows = receiver(child)
    counter = 0
    def call(method, **params):
        nonlocal counter
        counter += 1
        child.stdin.write(json.dumps({"jsonrpc": "2.0", "id": counter, "method": method,
                                      "params": {"_meta": META, **params}}).encode() + b"\n")
        child.stdin.flush()
        response = rows.get(timeout=10)
        assert response["id"] == counter
        return response
    def value(name, **arguments):
        return json.loads(call("tools/call", name=name, arguments=arguments)["result"]["content"][0]["text"])
    try:
        assert [x["name"] for x in call("tools/list")["result"]["tools"]] == [
            "read_selection", "propose_translation", "review_status"]
        assert call("tools/call", name="approve")["error"]["code"] == -32602
        assert call("tools/call", name="read_selection", arguments={"path": "invalid"})["error"]["code"] == -32602
        deadline = time.monotonic() + 8
        snapshot = value("read_selection")
        while snapshot["status"] == "waiting_for_editor_user" and time.monotonic() < deadline:
            time.sleep(.15)
            snapshot = value("read_selection")
        assert snapshot["status"] == "granted_snapshot" and snapshot["world"][12] == 0
        assert value("propose_translation", direction="+X") == {"status": "pending_editor_review"}
        assert call("tools/call", name="propose_translation", arguments={"direction": "-X"})["error"]["code"] == -32602
        deadline = time.monotonic() + 8
        status = value("review_status")
        while status["status"] == "pending_editor_review" and time.monotonic() < deadline:
            time.sleep(.15)
            status = value("review_status")
        assert status == {"status": "applied"}, status
        child.stdin.close()
        assert child.wait(timeout=90) == 0, child.stderr.read()
    finally:
        if child.poll() is None:
            child.kill()
            child.wait(timeout=5)
        if not child.stdin.closed:
            child.stdin.close()
        child.stdout.close()
        child.stderr.close()


def main():
    assert len(sys.argv) == 2
    exe = Path(sys.argv[1]).resolve(strict=True)
    direct(exe, b"BE2 PROPOSE +X\n", "applied")
    direct(exe, b"BE2 PROPOSE -X\n", "applied")
    direct(exe, b"BE2 PROPOSE +X\nBE2 PROPOSE -X\n", "refused")
    direct(exe, None, "refused")
    mcp(exe)
    print("PASS native independent client: 5 sessions, actual isolated transform/undo, multiple/disconnected input refused and MCP receipt")


if __name__ == "__main__":
    main()
