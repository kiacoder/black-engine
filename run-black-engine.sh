#!/bin/sh
# Portable preview/profile entry point; no unsupported native Linux launch.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$ROOT/tools/launch_preview.py" "$@"
