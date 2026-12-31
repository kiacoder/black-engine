"""Exercise the optional local MCP sample against the built C++ fixture."""
import json
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
exe = Path(sys.argv[1]).resolve(strict=True)
meta = {"io.modelcontextprotocol/protocolVersion": "2026-07-28",
        "io.modelcontextprotocol/clientInfo": {"name": "fixture-test", "version": "1"},
        "io.modelcontextprotocol/clientCapabilities": {}}


def req(i, method, **params):
    return {"jsonrpc": "2.0", "id": i, "method": method, "params": {"_meta": meta, **params}}


messages = [req(1, "server/discover"), req(2, "tools/list"),
            req(3, "tools/call", name="read_scene", arguments={}),
            req(4, "tools/call", name="read_scene_diagnostics"),
            req(5, "tools/call", name="approve_transform"),
            req(6, "tools/call", name="read_scene", arguments={"path": "not permitted"}),
            {"jsonrpc": "2.0", "id": 7, "method": "tools/list", "params":
                {"_meta": {**meta, "io.modelcontextprotocol/protocolVersion": "1900-01-01"}}},
            {"jsonrpc": "2.0", "method": "notifications/cancelled"},
            {"jsonrpc": "2.0", "id": 8, "method": "tools/list"},
            req(9, "tools/call", name="read_scene")]
raw = b"".join(json.dumps(row).encode() + b"\n" for row in messages)
raw += b'{"jsonrpc":"2.0","id":10,"id":11,"method":"tools/list"}\n'
raw += b"x" * 16385 + b"\n" + json.dumps(req(12, "tools/list")).encode() + b"\n"
run = subprocess.run([sys.executable, str(root / "tools/black_intelligence_mcp.py"),
                      "--snapshot-exe", str(exe)], input=raw, capture_output=True,
                     timeout=20, check=True)
rows = [json.loads(line) for line in run.stdout.splitlines()]
by_id = {row.get("id"): row for row in rows}
assert len(rows) == 10 and 12 not in by_id
assert by_id[1]["result"]["supportedVersions"] == ["2026-07-28"]
assert [tool["name"] for tool in by_id[2]["result"]["tools"]] == ["read_scene", "read_scene_diagnostics"]
scene = json.loads(by_id[3]["result"]["content"][0]["text"])
diag = json.loads(by_id[4]["result"]["content"][0]["text"])
assert len(scene["records"]) == diag["entities"] == 2
assert scene["records"][1]["world"][12] == 2 and scene["records"][0]["triangles"] == 1
assert by_id[5]["error"]["code"] == by_id[6]["error"]["code"] == -32602
assert by_id[7]["error"]["code"] == -32022 and by_id[8]["error"]["code"] == -32602
assert json.loads(by_id[9]["result"]["content"][0]["text"]) == scene
assert by_id[None]["error"]["code"] == -32700
print("Black Intelligence MCP stdio disposable fixture: 10 responses, exact scene/diagnostics, unsupported mutation, malformed and oversized input refused")


# Deterministic repetitive protocol boundary: every request is independently
# validated, valid reads must remain detached and unsupported requests must
# not affect the sample. No network, secrets or live project data involved.
stress = []
expected = {}
def add(method, params, code=None):
    i = len(stress) + 1
    stress.append({"jsonrpc": "2.0", "id": i, "method": method, "params": params})
    expected[i] = code

for i in range(64):
    add("tools/call", {"_meta": meta, "name": "read_scene"})
    add("tools/call", {"_meta": meta, "name": "read_scene_diagnostics"})
    add("tools/call", {"_meta": meta, "name": "approve_transform", "arguments": {}}, -32602)
    add("tools/call", {"_meta": meta, "name": "read_scene", "arguments": {"unexpected": i}}, -32602)
    add("tools/call", {"_meta": meta, "name": "open_file"}, -32602)
    add("unknown_method", {"_meta": meta}, -32601)
    add("tools/list", {"_meta": {**meta, "io.modelcontextprotocol/protocolVersion": "1900-01-01"}}, -32022)
    add("tools/list", {"_meta": {}}, -32602)
stress_input = b"".join(json.dumps(row).encode() + b"\n" for row in stress)
stress_run = subprocess.run([sys.executable, str(root / "tools/black_intelligence_mcp.py"),
                             "--snapshot-exe", str(exe)], input=stress_input, capture_output=True,
                            timeout=20, check=True)
stress_rows = [json.loads(line) for line in stress_run.stdout.splitlines()]
assert len(stress_rows) == 512
baseline_scene = None
baseline_diagnostics = None
for response in stress_rows:
    code = expected.pop(response["id"])
    if code is not None:
        assert response["error"]["code"] == code
        continue
    payload = json.loads(response["result"]["content"][0]["text"])
    if "records" in payload:
        assert len(payload["records"]) == 2
        if baseline_scene is None:
            baseline_scene = payload
        assert payload == baseline_scene
    else:
        assert payload["entities"] == 2
        if baseline_diagnostics is None:
            baseline_diagnostics = payload
        assert payload == baseline_diagnostics
assert not expected
print("Offline MCP boundary stress: 512 replies, 128 reads, 384 refusals, snapshot unchanged")
