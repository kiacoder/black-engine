"""Check the reviewed top-level Python tool interface inventory (no imports/run).

Each tool must have an explicit role; supported public CLIs must continue to
use the shared diagnostics helper and acknowledge stdout result sites.
"""
from pathlib import Path
import argparse
import ast
import json
from cli_diagnostics import parse_cli, get_logger

ROOT = Path(__file__).resolve().parents[1]
ROLES = {"supported-cli", "build-generator", "release-protocol",
         "verification-fixture", "report-data-producer", "research-fixture", "library"}


def facts(path):
    tree = ast.parse(path.read_bytes(), filename=str(path))
    names = {node.id for node in ast.walk(tree) if isinstance(node, ast.Name)}
    prints = [node for node in ast.walk(tree) if isinstance(node, ast.Call)
              and isinstance(node.func, ast.Name) and node.func.id == "print"]
    helper = any(isinstance(node, ast.ImportFrom) and node.module == "cli_diagnostics"
                 and any(alias.name in {"parse_cli", "add_verbose"} for alias in node.names)
                 for node in ast.walk(tree))
    helper_call = any(isinstance(node, ast.Call) and isinstance(node.func, ast.Name)
                      and node.func.id in {"parse_cli", "add_verbose"}
                      for node in ast.walk(tree))
    return {"main_guard": any(isinstance(node, ast.If) and "__name__" in ast.unparse(node.test)
                              and "__main__" in ast.unparse(node.test) for node in tree.body),
            "argparse": "argparse" in names, "helper": helper and helper_call,
            "print_sites": len(prints),
            "stderr_prints": sum(any(k.arg == "file" and "stderr" in ast.unparse(k.value)
                                     for k in node.keywords) for node in prints)}


def check(root=ROOT):
    tools = root / "tools"
    entries = json.loads((tools / "tool_cli_inventory.json").read_text(encoding="utf-8"))
    errors = []
    actual = {p.name: p for p in tools.glob("*.py")}
    inventory = entries["tools"]
    if entries.get("schema") != 1:
        errors.append("unsupported inventory schema")
    for name in sorted(set(actual) - set(inventory)):
        errors.append(f"{name}: unclassified tool; review its interface and add inventory entry")
    for name in sorted(set(inventory) - set(actual)):
        errors.append(f"{name}: stale inventory entry")
    for name, info in sorted(inventory.items()):
        if name not in actual:
            continue
        if info.get("role") not in ROLES or not info.get("reason"):
            errors.append(f"{name}: missing role/reason")
        try:
            actual_facts = facts(actual[name])
        except (OSError, SyntaxError, UnicodeError) as exc:
            errors.append(f"{name}: cannot parse: {exc}")
            continue
        if info.get("role") == "supported-cli":
            if not actual_facts["helper"]:
                errors.append(f"{name}: shared logging/verbose parser not used")
            if actual_facts["stderr_prints"]:
                errors.append(f"{name}: diagnostics must use the shared stderr logger")
            if actual_facts["print_sites"] != info.get("stdout_print_sites"):
                errors.append(f"{name}: stdout result sites changed; review and update contract")
            if not info.get("stdout") or not info.get("exit_status"):
                errors.append(f"{name}: missing stdout/exit status contract")
    # Nested shader tools have their own explicit verification/build protocol.
    shader_entries = entries.get("shader_tools", {})
    shaders = {p.name: p for p in (tools / "shaders").glob("*.py")}
    for name in sorted(set(shaders) ^ set(shader_entries)):
        errors.append(f"shaders/{name}: unclassified or stale shader-tool entry")
    for name, info in shader_entries.items():
        if info.get("role") not in {"build-generator", "verification-fixture", "library"} or not info.get("reason"):
            errors.append(f"shaders/{name}: missing shader-tool role/reason")
        if name in shaders:
            try:
                facts(shaders[name])
            except (OSError, SyntaxError, UnicodeError) as exc:
                errors.append(f"shaders/{name}: cannot parse: {exc}")
    counts = {role: sum(row.get("role") == role for row in inventory.values())
              for role in sorted(ROLES)}
    return {"count": len(actual), "shader_tools": len(shaders), "roles": counts, "issues": errors}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", action="store_true", help="emit inventory check result as JSON")
    args = parse_cli(parser, "tool-cli-contract")
    result = check()
    logger = get_logger("tool-cli-contract")
    for issue in result["issues"]:
        logger.error("%s", issue)
    if args.json:
        print(json.dumps(result, sort_keys=True))
    else:
        print(f"Checked {result['count']} top-level tools: {len(result['issues'])} issues")
    return int(bool(result["issues"]))


if __name__ == "__main__":
    raise SystemExit(main())
