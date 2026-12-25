# Traces the Black Engine logo PNG into exact SVG polygons.
# Pure Pillow + stdlib: threshold, label components, convex hull, corner reduction.
import io
from collections import deque
from pathlib import Path
from PIL import Image

SRC = Path(__file__).resolve().with_name("logo-1-black-cube.png")
OUT = Path(__file__).resolve().with_name("black-engine-logo.svg")

img = Image.open(SRC).convert("RGB")
W, H = img.size
px = img.load()

dark = [[False] * W for _ in range(H)]
color_sum = [0, 0, 0]
color_count = 0
for y in range(H):
    for x in range(W):
        r, g, b = px[x, y]
        if r < 60 and g < 60 and b < 60:
            dark[y][x] = True
            color_sum[0] += r; color_sum[1] += g; color_sum[2] += b
            color_count += 1
avg = tuple(c // max(color_count, 1) for c in color_sum)
print(f"size {W}x{H}, dark pixels {color_count}, avg color {avg}")

seen = [[False] * W for _ in range(H)]
components = []
for sy in range(H):
    for sx in range(W):
        if dark[sy][sx] and not seen[sy][sx]:
            q = deque([(sx, sy)])
            seen[sy][sx] = True
            pixels = []
            while q:
                x, y = q.popleft()
                pixels.append((x, y))
                for nx, ny in ((x+1,y),(x-1,y),(x,y+1),(x,y-1)):
                    if 0 <= nx < W and 0 <= ny < H and dark[ny][nx] and not seen[ny][nx]:
                        seen[ny][nx] = True
                        q.append((nx, ny))
            if len(pixels) > 500:
                components.append(pixels)

components.sort(key=len, reverse=True)
print(f"components: {[len(c) for c in components]}")

def convex_hull(points):
    points = sorted(set(points))
    if len(points) <= 2:
        return points
    def cross(o, a, b):
        return (a[0]-o[0])*(b[1]-o[1]) - (a[1]-o[1])*(b[0]-o[0])
    lower = []
    for p in points:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    upper = []
    for p in reversed(points):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]

def reduce_corners(hull, tol=3.0):
    # Remove near-collinear hull points until the count stops shrinking.
    changed = True
    pts = hull[:]
    while changed and len(pts) > 4:
        changed = False
        best_idx, best_dist = -1, 1e18
        n = len(pts)
        for i in range(n):
            a, p, b = pts[i-1], pts[i], pts[(i+1) % n]
            ax, ay = a; bx, by = b; px_, py_ = p
            dx, dy = bx-ax, by-ay
            length = (dx*dx + dy*dy) ** 0.5
            if length == 0:
                continue
            dist = abs(dx*(ay-py_) - dy*(ax-px_)) / length
            if dist < best_dist:
                best_dist, best_idx = dist, i
        if best_dist < tol:
            pts.pop(best_idx)
            changed = True
    return pts

polygons = []
for comp in components:
    hull = convex_hull(comp)
    corners = reduce_corners(hull)
    xs = [p[0] for p in corners]; ys = [p[1] for p in corners]
    area_ratio = len(comp) / max(1, (max(xs)-min(xs)+1) * (max(ys)-min(ys)+1))
    print(f"comp {len(comp)} px -> {len(corners)} corners: {corners} fill-ratio {area_ratio:.2f}")
    polygons.append(corners)

# Sanity: keep only quadrilateral components (the three faces).
faces = [p for p in polygons if len(p) == 4]
print(f"quadrilateral faces: {len(faces)}")

lines = [
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d">' % (W, H),
    '  <rect width="%d" height="%d" fill="#ffffff"/>' % (W, H),
]
hexcol = "#%02x%02x%02x" % avg
for corners in faces:
    pts = " ".join(f"{x},{y}" for x, y in corners)
    lines.append(f'  <polygon points="{pts}" fill="{hexcol}"/>')
lines.append("</svg>")
svg = "\n".join(lines) + "\n"

with io.open(OUT, "w", encoding="utf-8") as f:
    f.write(svg)
print(f"wrote {OUT}")
