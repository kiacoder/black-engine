"""Matched native Station 04 GI and foliage repair invariants."""
import argparse
import json
from pathlib import Path
import numpy as np

p = argparse.ArgumentParser()
p.add_argument("baseline", type=Path)
p.add_argument("candidate", type=Path)
p.add_argument("--foliage", action="store_true")
a = p.parse_args()
before, after = a.baseline, a.candidate
def raw(root, name, dtype, n=4):
    return np.fromfile(root / name, dtype).reshape(-1, n)
h0 = raw(before, "plane3.raw", "<f4")
h1 = raw(after, "plane3.raw", "<f4")
assert h0.shape == h1.shape
assert np.isfinite(h1).all() and (h1[:, :3] >= 0).all()
assert np.array_equal(h0[:, 3], h1[:, 3]), "changed receiver distance"
for f in ("plane0.raw", "plane1.raw", "plane2.raw", "shadow_depth.raw", "point_depth.raw", "visibility.raw"):
    assert (before / f).read_bytes() == (after / f).read_bytes(), f
e0 = raw(before, "emission.raw", "<f2")
e1 = raw(after, "emission.raw", "<f2")
assert np.array_equal(e0[:, :3], e1[:, :3]), "emission changed"
lum = np.array([.2126, .7152, .0722])
l0, l1 = h0[:, :3] @ lum, h1[:, :3] @ lum
result = {"pixels":len(h0), "geometry_shadow_emission_rgb_exact":True,
          "near_black_before":int((l0<.001).sum()), "near_black_after":int((l1<.001).sum())}
if a.foliage:
    assert (before / "camera.raw").read_bytes() == (after / "camera.raw").read_bytes()
    leaf = e1[:, 3] > 1
    assert leaf.any() and (~leaf).any()
    assert np.all(e0[:, 3] <= 1), "baseline already carries leaf tags"
    d = np.max(np.abs(h1[:, :3]-h0[:, :3]), axis=1)
    scale = np.maximum(.1, np.max(h0[:, :3], axis=1))
    error = float(np.max(d[~leaf]/scale[~leaf]))
    assert error < 1e-5, "unexpected non-foliage changes"
    assert np.median(l1[leaf]) > np.median(l0[leaf]), "foliage remains dark"
    result.update(leaf_pixels=int(leaf.sum()), leaf_median_before=float(np.median(l0[leaf])),
                  leaf_median_after=float(np.median(l1[leaf])), max_nonleaf_scaled_error=error)
print(json.dumps(result, indent=2))
(after / ("foliage_invariants.json" if a.foliage else "gi_invariants.json")).write_text(json.dumps(result, indent=2))
