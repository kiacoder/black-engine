"""Independent CPU research fixtures, not Black Engine runtime code.
Run: python research/experiments/creative_reference_spikes.py
No external packages, filesystem writes, network, or GPU required.
"""
import json
import math
import random
from fractions import Fraction
from collections import Counter

RNG = random.Random(20261201)


def hzb():
    # Normal depth: conservative farthest depth for occlusion.
    count = 0
    for w in range(1, 34):
        for h in range(1, 34):
            a = [[RNG.random() for _ in range(w)] for _ in range(h)]
            expected = max(map(max, a))
            while len(a) > 1 or len(a[0]) > 1:
                a = [[max(a[y][x] for y in range(j, min(j+2, len(a)))
                           for x in range(i, min(i+2, len(a[0]))))
                      for i in range(0, len(a[0]), 2)]
                     for j in range(0, len(a), 2)]
            assert a[0][0] == expected
            count += 1
    return {"dimensions": count, "max_reduction_mismatches": 0}


def quantized_bounds():
    # Reference scalar quantization, outward padding in FP64 only.
    n = 30000
    max_expansion = 0
    for _ in range(n):
        low = RNG.uniform(-10000, 10000)
        width = 10 ** RNG.uniform(-3, 3)
        high = low + width
        x, y = sorted([RNG.uniform(low, high), RNG.uniform(low, high)])
        levels = 65535
        q0 = max(0, math.floor((x-low)/(high-low)*levels))
        q1 = min(levels, math.ceil((y-low)/(high-low)*levels))
        a = math.nextafter(low+(high-low)*q0/levels, -math.inf)
        b = math.nextafter(low+(high-low)*q1/levels, math.inf)
        assert a <= x <= y <= b
        max_expansion = max(max_expansion, (b-a)-(y-x))
    return {"scalar_boxes": n, "containment_failures": 0,
            "max_expansion": max_expansion, "precision": "FP64"}


def reservoir():
    # Weighted choice only, NOT full ReSTIR or a radiance estimator.
    weights = [0, 1, 3, 6]
    n = 100000
    hist = Counter()
    for _ in range(n):
        total = 0
        choice = None
        for i, w in enumerate(weights):
            if w <= 0:
                continue
            total += w
            if RNG.random() * total < w:
                choice = i
        hist[choice] += 1
    errors = [abs(hist[i]/n - w/sum(weights)) for i, w in enumerate(weights)]
    assert hist[0] == 0 and max(errors) < .008
    return {"trials": n, "counts": [hist[i] for i in range(len(weights))],
            "max_probability_error": max(errors)}


def timeline():
    fps = Fraction(30000, 1001)
    samples_per_second = 48000
    frames = 30000
    last = -1
    for i in range(frames+1):
        exact = Fraction(i, 1)/fps*samples_per_second
        # nearest integer, ties upward; explicit rounding contract
        sample = (2*exact.numerator + exact.denominator)//(2*exact.denominator)
        assert sample > last
        assert abs(Fraction(sample)-exact) <= Fraction(1,2)
        last = sample
    assert last == 1001 * samples_per_second
    return {"frame_boundaries": frames+1, "end_audio_sample": last,
            "duration_seconds": 1001, "maximum_allowed_sample_error": .5}


def alpha_order():
    # Premultiplied RGBA source-over in linear color.
    def over(src, dst):
        return tuple(src[i] + dst[i]*(1-src[3]) for i in range(4))
    red = (.5, 0, 0, .5)
    blue = (0, 0, .5, .5)
    clear = (0, 0, 0, 0)
    a = over(red, over(blue, clear))
    b = over(blue, over(red, clear))
    assert a == (.5, 0, .25, .75) and b == (.25, 0, .5, .75)
    return {"red_over_blue": a, "blue_over_red": b,
            "maximum_rgb_difference": max(abs(x-y) for x,y in zip(a[:3], b[:3]))}


def rollback():
    # Integer toy state; not a network or physics implementation.
    def step(state, command):
        p, v = state
        v = max(-20, min(20, v + command))
        return p+v, v
    commands = [RNG.choice((-1, 0, 1)) for _ in range(1000)]
    history = [(0, 0)]
    for cmd in commands:
        history.append(step(history[-1], cmd))
    for _ in range(300):
        start = RNG.randrange(len(commands))
        changed = commands.copy()
        changed[start] = -changed[start] if changed[start] else 1
        restored = history[start]
        for cmd in changed[start:]:
            restored = step(restored, cmd)
        direct = (0, 0)
        for cmd in changed:
            direct = step(direct, cmd)
        assert restored == direct
    return {"ticks": len(commands), "late_input_cases": 300, "mismatches": 0}


def sdf():
    # Circle SDF with analytic ray-circle oracle; finite segment,
    # no grazing tangent claims, no sampled grid.
    n = 4000
    hits = 0
    steps = 0
    checked = 0
    for _ in range(n):
        x, y = RNG.uniform(-4, 4), RNG.uniform(-4, 4)
        theta = RNG.uniform(-math.pi, math.pi)
        dx, dy = math.cos(theta), math.sin(theta)
        if math.hypot(x, y) <= 1:
            continue
        length = 8.0
        along = -(x*dx+y*dy)
        closest = min(length, max(0, along))
        clearance = math.hypot(x+dx*closest, y+dy*closest)-1
        if abs(clearance) < .01:
            continue
        expected = clearance < 0
        t = 0.0
        hit = False
        for j in range(256):
            steps += 1
            dist = math.hypot(x+dx*t, y+dy*t)-1
            if dist <= 1e-6:
                hit = True
                break
            t += dist
            if t > length:
                break
        assert hit == expected
        checked += 1
        hits += hit
    return {"seeded_rays": n, "non_grazing_external_rays": checked,
            "hits": hits, "mismatches": 0, "total_steps": steps}


def procedural_box():
    # Closed indexed cube; check face normals, signed volume and edge use.
    v = [(-1,-1,-1),(1,-1,-1),(1,1,-1),(-1,1,-1),
         (-1,-1,1),(1,-1,1),(1,1,1),(-1,1,1)]
    f = [(0,2,1),(0,3,2),(4,5,6),(4,6,7),(0,1,5),(0,5,4),
         (3,7,6),(3,6,2),(0,4,7),(0,7,3),(1,2,6),(1,6,5)]
    def cross(a,b):
        return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
    def dot(a,b):
        return sum(x*y for x,y in zip(a,b))
    def sub(a,b):
        return tuple(x-y for x,y in zip(a,b))
    edges = Counter()
    volume6 = 0
    for i,j,k in f:
        a,b,c = v[i],v[j],v[k]
        normal = cross(sub(b,a),sub(c,a))
        assert dot(normal,normal) > 0 and dot(normal,a) > 0
        volume6 += dot(a,cross(b,c))
        for x,y in [(i,j),(j,k),(k,i)]:
            edges[tuple(sorted((x,y)))] += 1
    assert all(n == 2 for n in edges.values()) and volume6 == 48
    return {"vertices": len(v), "triangles": len(f), "closed_edges": len(edges),
            "signed_volume": volume6/6}


def main():
    report = {}
    for fn in (hzb, quantized_bounds, reservoir, timeline, alpha_order,
               rollback, sdf, procedural_box):
        report[fn.__name__] = fn()
    print(json.dumps({"seed": 20261201, "passed": len(report), "results": report},
                     indent=2, sort_keys=True))


if __name__ == "__main__":
    main()
