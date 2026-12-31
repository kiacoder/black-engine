"""Run a separate MCP client process against the disposable host bridge."""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
META = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
        "io.modelcontextprotocol/clientInfo": {"name": "external-fixture-test", "version": "1"},
        "io.modelcontextprotocol/clientCapabilities": {}}


def req(identifier, method, **params):
    return {"jsonrpc": "2.0", "id": identifier, "method": method,
            "params": {"_meta": META, **params}}


def encode(*rows):
    return b"".join(json.dumps(row).encode() + b"\n" for row in rows)


def main():
    if len(sys.argv) != 2:
        raise SystemExit("usage: black_intelligence_mcp_client_tests.py HOST_EXE")
    exe = Path(sys.argv[1]).resolve(strict=True)
    command = [sys.executable, str(ROOT / "tools/black_intelligence_mcp_client.py"),
               "--fixture-exe", str(exe)]
    flag = ["--approve-disposable-fixture"]
    read = req(1, "tools/call", name="read_scene")
    propose = req(2, "tools/call", name="propose_transform", arguments={"object": "object-A", "x": 2})
    messages = [req(10, "server/discover"), req(11, "tools/list"), read, propose,
                req(3, "tools/call", name="approve_transform"),
                req(4, "tools/call", name="propose_transform", arguments={"object": "object-A", "x": 2}),
                req(5, "tools/call", name="propose_transform", arguments={"object": "object-A", "x": True}),
                req(6, "tools/call", name="read_scene", arguments={"path": "not permitted"}),
                req(7, "tools/call", name="read_scene")]

    def run(flags, payload):
        completed = subprocess.run(command + flags, input=payload, capture_output=True,
                                   timeout=25, check=True)
        return {row.get("id"): row for row in map(json.loads, completed.stdout.splitlines())}, completed.stderr

    def payload(row):
        return json.loads(row["result"]["content"][0]["text"])

    for flags in ([], flag):
        rows, evidence = run(flags, encode(*messages))
        assert len(rows) == len(messages), rows
        assert rows[10]["result"]["supportedVersions"] == ["2026-07-28"]
        assert [x["name"] for x in rows[11]["result"]["tools"]] == ["read_scene", "propose_transform"]
        baseline = {"fixture": "disposable", "object": "object-A", "x": 0, "undo": 0}
        assert payload(rows[1]) == payload(rows[7]) == baseline
        assert payload(rows[2]) == {"status": "pending", "object": "object-A", "x": 2}
        assert all(rows[i]["error"]["code"] == -32602 for i in (3, 4, 5, 6))
        if flags:
            assert b"BE1 HOST APPROVED x=2 undo=1" in evidence and b"BE1 HOST UNDID x=0 redo=1" in evidence
        else:
            assert b"BE1 HOST DECLINED x=0 undo=0" in evidence
    for invalid in (b"not-json\n", b"x" * 16385 + b"\n", b"{",
                    encode(*[req(i + 100, "tools/list") for i in range(32)])):
        rows, evidence = run(flag, encode(propose) + invalid)
        assert payload(rows[2])["status"] == "pending"
        assert b"BE1 ADAPTER ABORTED; no approval" in evidence and b"HOST APPROVED" not in evidence
    # Keep stdin open after a valid proposal; idle timeout must abort, not
    # convert the pending proposal into the test-host approval path.
    child = subprocess.Popen(command + flag, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        child.stdin.write(encode(propose))
        child.stdin.flush()
        child.wait(timeout=30)
        evidence = child.stderr.read()
        row = json.loads(child.stdout.readline())
        assert payload(row)["status"] == "pending"
        assert child.returncode == 0 and b"BE1 ADAPTER ABORTED; no approval" in evidence
    finally:
        if child.poll() is None:
            child.kill()
            child.wait(timeout=5)
        child.stdin.close()
        child.stdout.close()
        child.stderr.close()
    print("PASS independent MCP stdio client: 7 sessions; discovery, read, proposal-only, "
          "host decline/undo, malformed/oversize/request-cap/idle abort")


if __name__ == "__main__":
    main()
