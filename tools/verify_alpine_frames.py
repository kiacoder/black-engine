
"""Check the rendered Alpine Pass camera tour for the v1 near-black valley defect."""
import argparse
from hashlib import sha256
from pathlib import Path

def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("frames", type=Path)
    args = parser.parse_args()
    frames = sorted(args.frames.glob("frame-*.ppm"))
    if [frame.name for frame in frames] != [f"frame-{i:03d}.ppm" for i in range(48)]:
        raise SystemExit("Expected all 48 numbered PPM frames from the demo capture.")
    width, height, margin = 640, 360, 160
    pixels_checked = width * (height - margin)
    header = f"P6\n{width} {height}\n255\n".encode("ascii")
    digests: set[bytes] = set()
    worst = (0, frames[0].name)
    total = 0
    for frame in frames:
        data = frame.read_bytes()
        if not data.startswith(header) or len(data) != len(header) + width * height * 3:
            raise SystemExit(f"Unexpected PPM encoding: {frame.name}")
        digests.add(sha256(data).digest())
        start = len(header) + width * margin * 3
        dark = sum(
            max(data[i:i + 3]) <= 4 for i in range(start, len(data), 3)
        )
        total += dark
        worst = max(worst, (dark, frame.name))
    if len(digests) < 20:
        raise SystemExit(f"Expected a moving camera, got only {len(digests)} distinct frames.")
    fraction = worst[0] / pixels_checked
    print(
        f"{len(frames)} frames; {len(digests)} distinct; "
        f"{total} near-black ground-region pixels across all frames; "
        f"worst {worst[1]}: {worst[0]}/{pixels_checked} ({fraction:.3%})"
    )
    if fraction > 0.001:
        raise SystemExit("Ground-region near-black coverage exceeds the 0.1% preview threshold.")

if __name__ == "__main__":
    main()
