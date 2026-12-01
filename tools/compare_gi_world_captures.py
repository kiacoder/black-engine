"""Strict cross-version pixel regression for world GI (all APIs and modes)."""
import argparse
import json
from pathlib import Path
import numpy as np
from PIL import Image


def compare(reference, candidate):
    report = {}
    for api in ("vulkan", "d3d12"):
        for mode in range(5):
            name = f"{api}_{mode}.png"
            with Image.open(reference / name) as old, Image.open(candidate / name) as new:
                if old.size != new.size:
                    raise ValueError(f"{name}: resolution mismatch {old.size} != {new.size}")
                a = np.asarray(old.convert("RGBA"), dtype=np.int16)
                b = np.asarray(new.convert("RGBA"), dtype=np.int16)
            delta = np.abs(a - b)
            report[name] = {"changed_pixels": int(np.any(delta != 0, axis=2).sum()),
                            "max_channel_delta": int(delta.max())}
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    args = parser.parse_args()
    report = compare(args.reference, args.candidate)
    print(json.dumps(report, indent=2))
    return int(any(row["changed_pixels"] for row in report.values()))


if __name__ == "__main__":
    raise SystemExit(main())
