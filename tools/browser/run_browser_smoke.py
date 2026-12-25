#!/usr/bin/env python3
"""Run the actual browser preview smoke gates against one existing WASM build.

Serves only the four generated preview artifacts on ephemeral loopback. Uses
the installed browser's normal graphics capabilities: no unsafe flags,
external web server, port downloads, or silent fallback to a different API.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

TARGETS = {
    "webgl2": ("black_engine", "WebGL 2.0"),
    "webgl1": ("black_engine_webgl1", "WebGL 1.0"),
    "webgpu": ("black_engine_webgpu", "WebGPU"),
}
TOOLS = Path(__file__).resolve().parent


def find_chrome(explicit: str | None) -> str:
    if explicit:
        resolved = shutil.which(explicit)
        if resolved:
            return resolved
        if Path(explicit).is_file():
            return str(Path(explicit).resolve())
        raise RuntimeError(f"Browser executable not found: {explicit}")
    for name in ("google-chrome", "google-chrome-stable", "chrome", "chromium", "chromium-browser"):
        if resolved := shutil.which(name):
            return resolved
    for var in ("PROGRAMFILES", "PROGRAMFILES(X86)", "LOCALAPPDATA"):
        if base := os.environ.get(var):
            candidate = Path(base) / "Google/Chrome/Application/chrome.exe"
            if candidate.is_file():
                return str(candidate)
    raise RuntimeError("No installed Chrome/Chromium found; pass --chrome")


def verify(target: str, build: Path, chrome: str, *, probe_webgpu: bool = False) -> int:
    stem, expected = TARGETS[target]
    artifacts = {
        "/index.html": ("text/html; charset=utf-8", build / "index.html"),
        "/browser_input.js": ("text/javascript; charset=utf-8", build / "browser_input.js"),
        f"/{stem}.js": ("text/javascript; charset=utf-8", build / f"{stem}.js"),
        f"/{stem}.wasm": ("application/wasm", build / f"{stem}.wasm"),
    }
    for _, path in artifacts.values():
        if not path.is_file() or path.stat().st_size == 0:
            raise RuntimeError(f"Missing generated browser artifact: {path.name}")
    if b"Experimental browser preview" not in artifacts["/index.html"][1].read_bytes():
        raise RuntimeError("Build is stale: browser experimental scope label missing")
    if artifacts[f"/{stem}.wasm"][1].read_bytes()[:8] != b"\x00asm\x01\x00\x00\x00":
        raise RuntimeError("Expected WebAssembly module header is missing")

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if probe_webgpu and urlsplit(self.path).path == "/capability.html":
                body = b"<!doctype html><title>Black Engine WebGPU availability</title>"
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                return
            item = artifacts.get(urlsplit(self.path).path)
            if item is None:
                self.send_error(404)
                return
            mime, path = item
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(path.stat().st_size))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            try:
                with path.open("rb") as stream:
                    shutil.copyfileobj(stream, self.wfile)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        url = f"http://127.0.0.1:{server.server_port}/index.html"
        try:
            # Explicitly reset optional gates so an ambient environment cannot
            # accidentally skip or change what these qualification checks mean.
            base = dict(os.environ, BLACK_ENGINE_BROWSER_VERIFY_BACKEND=expected,
                        BLACK_ENGINE_BROWSER_PROBE_WEBGPU="0")
            if probe_webgpu:
                base["BLACK_ENGINE_BROWSER_PROBE_WEBGPU"] = "1"
                probe = subprocess.run(
                    ["node", str(TOOLS / "verify_webgpu.mjs"), chrome,
                     f"http://127.0.0.1:{server.server_port}/capability.html"],
                    timeout=100, env=base)
                if probe.returncode not in (0, 77):
                    probe.check_returncode()
                return probe.returncode
            for key in ("INPUT", "DRAWS", "RESIZE", "SHADER_DIAGNOSTICS", "COLLAPSE", "PENDING_INPUT"):
                base["BLACK_ENGINE_BROWSER_VERIFY_" + key] = "0"
            scenarios = [
                ("standard + collapse + live resize + movement", "320x200",
                 {"INPUT": "1", "RESIZE": "1", "COLLAPSE": "1"}),
                ("ultrawide", "518x101", {}),
            ]
            if target == "webgpu":
                scenarios.append(("draw pages + live resize + shader diagnostics", "320x200",
                                  {"DRAWS": "1", "RESIZE": "1", "SHADER_DIAGNOSTICS": "1"}))
                scenarios.append(("interactive input during pending copy", "320x200", {"PENDING_INPUT": "1"}))
            for label, viewport, flags in scenarios:
                env = dict(base, BLACK_ENGINE_BROWSER_VERIFY_VIEWPORT=viewport)
                env.update({"BLACK_ENGINE_BROWSER_VERIFY_" + key: value for key, value in flags.items()})
                print(f"{target}: {label} ({viewport})", flush=True)
                subprocess.run(["node", str(TOOLS / "verify_webgpu.mjs"), chrome, url],
                               check=True, timeout=100, env=env)
        finally:
            server.shutdown()
            thread.join(timeout=5)
    print(f"PASS: {target} experimental browser preview smoke gates", flush=True)
    return 0


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=TARGETS)
    parser.add_argument("--out", type=Path, required=True, help="Existing generated WASM output")
    parser.add_argument("--chrome", help="Installed Chrome/Chromium executable")
    parser.add_argument("--probe-webgpu", action="store_true",
                        help="Probe normal browser WebGPU adapter availability only; exit 77 if unavailable")
    args = parser.parse_args()
    if args.probe_webgpu and args.target != "webgpu":
        parser.error("--probe-webgpu requires the webgpu target")
    raise SystemExit(verify(args.target, args.out.resolve(), find_chrome(args.chrome),
                            probe_webgpu=args.probe_webgpu))


if __name__ == "__main__":
    main()
