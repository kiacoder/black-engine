"""Second-wave independently authored CPU oracles. No dependencies or GPU.
Not implementations of HRC, Vello, ReSTIR, or engine runtime features.
Run with Python 3.10+; deterministic seed, JSON stdout.
"""
import math
import random
import json
from bisect import bisect_right

RNG = random.Random(20261202)


def intervals():
    # A transport segment maps incident light L to E + T*L.
    # This is the basic composition law, not a radiance cascade.
    def merge(a, b):
        return (a[0]+a[1]*b[0], a[1]*b[1])
    max_error = 0.0
    for _ in range(12000):
        a,b,c = [(RNG.random()*4, RNG.random()) for _ in range(3)]
        left,right = merge(merge(a,b),c),merge(a,merge(b,c))
        max_error = max(max_error, *(abs(x-y) for x,y in zip(left,right)))
        assert all(abs(x-y)<1e-12 for x,y in zip(left,right))
        assert merge(a,(0.,1.)) == a
        assert merge((2.,0.),a)==(2.,0.)
        # independent direct evaluation with a background radiance
        bg = RNG.random()*8
        direct=a[0]+a[1]*(b[0]+b[1]*(c[0]+c[1]*bg))
        assert abs(left[0]+left[1]*bg-direct)<1e-12
    return dict(triples=12000,max_associativity_error=max_error)


def tiled_sprites():
    # Integer premultiplied source-over (8-bit quantized each operation).
    # Rectangle coverage only; test stable order and odd tile edges.
    w,h,tile=73,51,8
    layers=[]
    for i in range(180):
        x,y=RNG.randrange(-15,w+8),RNG.randrange(-15,h+8)
        x1,y1=x+RNG.randrange(1,21),y+RNG.randrange(1,21)
        a=RNG.randrange(256)
        rgba=tuple(RNG.randrange(a+1) for _ in range(3))+(a,)
        layers.append((x,y,x1,y1,rgba))
    def over(src,dst):
        return tuple(src[i]+(dst[i]*(255-src[3])+127)//255 for i in range(4))
    def pixel(x,y,ids):
        p=(0,0,0,0)
        for i in ids:
            x0,y0,x1,y1,src=layers[i]
            if x0<=x<x1 and y0<=y<y1:p=over(src,p)
        return p
    tx,ty=(w+tile-1)//tile,(h+tile-1)//tile
    bins=[[] for _ in range(tx*ty)]
    for i,(x0,y0,x1,y1,_) in enumerate(layers):
        a,b=max(0,x0),max(0,y0)
        c,d=min(w,x1),min(h,y1)
        if a>=c or b>=d:continue
        for yy in range(b//tile,(d-1)//tile+1):
            for xx in range(a//tile,(c-1)//tile+1):
                bins[yy*tx+xx].append(i)
    tests=0
    for y in range(h):
        for x in range(w):
            ids=bins[y//tile*tx+x//tile]
            assert pixel(x,y,range(len(layers)))==pixel(x,y,ids)
            tests+=len(ids)
    return dict(pixels=w*h,rectangles=len(layers),tile_count=len(bins),
                brute_candidate_checks=w*h*len(layers),binned_candidate_checks=tests,
                mismatched_pixels=0)


def bezier_bounds():
    # Cubic extrema from derivative roots vs dense independent samples.
    def value(p,t):
        u=1-t
        return u**3*p[0]+3*u*u*t*p[1]+3*u*t*t*p[2]+t**3*p[3]
    def bounds(p):
        a=-p[0]+3*p[1]-3*p[2]+p[3]
        b=3*p[0]-6*p[1]+3*p[2]
        c=-3*p[0]+3*p[1]
        A,B,C=3*a,2*b,c
        roots=[]
        if abs(A)<1e-12:
            if abs(B)>1e-12:roots.append(-C/B)
        else:
            d=B*B-4*A*C
            if d>=0:
                q=-.5*(B+math.copysign(math.sqrt(d),B))
                if q==0:roots.append(-B/(2*A))
                else:roots.extend((q/A,C/q))
        v=[p[0],p[3]]+[value(p,t) for t in roots if 0<t<1]
        return min(v),max(v)
    maximum_slack=0.
    for _ in range(1500):
        p=[RNG.uniform(-100,100) for _ in range(4)]
        lo,hi=bounds(p)
        dense=[value(p,i/256) for i in range(257)]
        assert lo<=min(dense)+1e-10 and hi>=max(dense)-1e-10
        maximum_slack=max(maximum_slack,min(dense)-lo,hi-max(dense))
    return dict(curves=1500,samples=1500*257,violations=0,
                max_dense_sampling_slack=maximum_slack)


def quaternion():
    # SLERP unit-length and antipodal equivalence under a sign change.
    def norm(a):
        l=math.sqrt(sum(x*x for x in a))
        return tuple(x/l for x in a)
    def dot(a,b):return sum(x*y for x,y in zip(a,b))
    def slerp(a,b,t):
        d=dot(a,b)
        if d<0:b=tuple(-x for x in b);d=-d
        d=min(1.,max(-1.,d))
        if d>.9995:return norm(tuple((1-t)*x+t*y for x,y in zip(a,b)))
        th=math.acos(d);s=math.sin(th)
        return norm(tuple((math.sin((1-t)*th)*x+math.sin(t*th)*y)/s for x,y in zip(a,b)))
    max_norm_error=0.;max_sign_error=0.
    for i in range(12000):
        a=norm([RNG.gauss(0,1) for _ in range(4)])
        b=a if i%10==0 else norm([RNG.gauss(0,1) for _ in range(4)])
        t=RNG.random()
        q=slerp(a,b,t);r=slerp(a,tuple(-x for x in b),t)
        ne=abs(dot(q,q)-1);se=1-abs(dot(q,r))
        assert ne<1e-12 and se<1e-12
        assert abs(abs(dot(slerp(a,b,0),a))-1)<1e-12
        assert abs(abs(dot(slerp(a,b,1),b))-1)<1e-12
        max_norm_error=max(max_norm_error,ne);max_sign_error=max(max_sign_error,se)
    return dict(cases=12000,max_norm_error=max_norm_error,max_sign_error=max_sign_error)


def clip_lookup():
    # Exact half-open time ranges, gaps, boundaries and random seek.
    intervals=[];t=0
    for _ in range(150):
        t+=RNG.randrange(0,4)
        end=t+RNG.randrange(1,20)
        intervals.append((t,end));t=end
    starts=[a for a,b in intervals]
    for _ in range(20000):
        q=RNG.randrange(-5,t+6)
        k=bisect_right(starts,q)-1
        fast=k if k>=0 and q<intervals[k][1] else None
        slow=next((i for i,(a,b) in enumerate(intervals) if a<=q<b),None)
        assert fast==slow
    return dict(sections=len(intervals),seeks=20000,mismatches=0)


def shading_order():
    # Toy nonlinear response f(x)=x^2, not a BRDF implementation.
    # Shows why averaging inputs and averaging shaded outputs differ.
    error=0.;variance=0.
    for _ in range(10000):
        a,b=RNG.random(),RNG.random()
        before=((a+b)/2)**2
        after=(a*a+b*b)/2
        delta=after-before
        expected=(a-b)**2/4
        assert abs(delta-expected)<1e-12
        error+=delta;variance+=expected
    return dict(pairs=10000,mean_filter_before_bias=error/10000,
                mean_analytic_variance=variance/10000)


def main():
    report={}
    for fn in (intervals,tiled_sprites,bezier_bounds,quaternion,clip_lookup,shading_order):
        report[fn.__name__]=fn()
    print(json.dumps(dict(seed=20261202,passed=len(report),results=report),indent=2,sort_keys=True))


if __name__=="__main__":
    main()
