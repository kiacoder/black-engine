"""Deterministic portable font choice for Black Engine offline artwork.

Windows keeps the original Segoe UI face when installed; other platforms
use an available sans-serif font, then Pillow's bundled default.
Explicit overrides fail clearly instead of silently substituting.
"""
from __future__ import annotations

import os
from pathlib import Path
from PIL import ImageFont


def portable_font(size: int, bold: bool = False):
    if type(size) is not int or not 1 <= size <= 1024:
        raise ValueError("Font size must be an integer in 1..1024")
    override = (os.environ.get("BLACK_ENGINE_FONT_BOLD") if bold else None) or os.environ.get("BLACK_ENGINE_FONT")
    if override:
        try:
            return ImageFont.truetype(override, size)
        except OSError as exc:
            raise OSError("Explicit BLACK_ENGINE_FONT override could not be loaded") from exc
    windows = os.environ.get("WINDIR") or os.environ.get("SystemRoot")
    candidates = []
    if windows:
        candidates.append(str(Path(windows) / "Fonts" / ("segoeuib.ttf" if bold else "segoeui.ttf")))
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    candidates.extend((name, str(Path("/usr/share/fonts/truetype/dejavu") / name),
                       "/System/Library/Fonts/Supplemental/Arial Bold.ttf" if bold else
                       "/System/Library/Fonts/Supplemental/Arial.ttf",
                       "Arial Bold.ttf" if bold else "Arial.ttf"))
    for source in candidates:
        try:
            return ImageFont.truetype(source, size)
        except OSError:
            continue
    try:
        return ImageFont.load_default(size=size)
    except TypeError:  # Older supported Pillow fallback has no scalable default.
        return ImageFont.load_default()
