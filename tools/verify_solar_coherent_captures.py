"""Verify exact paired RGBA16F captures from the BC018 coherent benchmark."""
import argparse
from pathlib import Path
import hashlib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--root", type=Path, default=Path("build/Testing/SolarCoherent"))
parser.add_argument("--api", choices=("dx","vk"), action="append")
parser.add_argument("--resolution", choices=("smoke","720p","1080p"), action="append")
args = parser.parse_args()
for api in args.api or ("dx","vk"):
    for resolution in args.resolution or ("smoke","1080p"):
        w,h={"smoke":(320,180),"720p":(1280,720),"1080p":(1920,1080)}[resolution]
        tracks=5 if resolution=="smoke" else 3
        count=0
        for track in range(tracks):
            for frame in (0,7):
                prefix=args.root/f"{api}_{resolution}_{track}_{frame}"
                paths=[Path(str(prefix)+f"_{mode}.rgba16f") for mode in (0,1)]
                for path in paths:
                    if not path.is_file() or path.stat().st_size != w*h*8:
                        raise SystemExit(f"Missing or malformed capture: {path}")
                digests=[hashlib.sha256(path.read_bytes()).hexdigest() for path in paths]
                if digests[0]!=digests[1]:
                    raise SystemExit(f"RGBA16F mismatch: {prefix}")
                count+=1
        print(f"{api} {resolution}: {count}/{tracks*2} exact RGBA16F pairs")
