"""Numerical GI reference on actual oriented receiver surfaces.

Reintegrates the same regional probe lobes and finite support using a
geometry-oriented origin and shading-normal squared lobe weights.
This is not a full-scene path tracer or physical truth oracle.
"""
import numpy as np
from numba import njit,prange
from bvg_bake_surface_transport import trace
from bvg_bake_filtered_probes import radical

@njit(parallel=True)
def integrate_oriented(points,geometric,shading,samples,support,origin,spacing,dims,bias,lobes,nodes,bounds,a,e1,e2):
    out=np.zeros((len(points),3),np.float64)
    for i in prange(len(points)):
        p=points[i];gn=geometric[i];n=shading[i]
        o=p+gn*bias
        u=np.minimum(np.maximum((p-origin)/spacing,0.),dims-1)
        cell=np.minimum(u.astype(np.int64),dims-2);f=u-cell
        coverage=0.;energy=np.zeros(3)
        for k in range(8):
            corner=cell+np.array((k&1,(k>>1)&1,(k>>2)&1))
            w=1.
            for j in range(3):w*=f[j] if (k>>j)&1 else 1-f[j]
            if w<=0:continue
            q=origin+spacing*corner;clear=0
            for j in range(samples):
                off=np.array((radical(j+1,2),radical(j+1,3),radical(j+1,5)))*2-1
                end=np.minimum(np.maximum(q+support*off,origin),origin+spacing*(dims-1))
                d=end-o;dist=np.sqrt(np.dot(d,d))
                if dist<=bias or trace(o,d/dist,dist,nodes,bounds,a,e1,e2,True)[0]<0:clear+=1
            w*=clear/samples
            probe=(corner[2]*dims[1]+corner[1])*dims[0]+corner[0]
            for j in range(3):
                face=2*j+(1 if n[j]<0 else 0)
                energy+=lobes[probe,face]*(w*n[j]*n[j])
            coverage+=w
        out[i]=energy/max(coverage,.25)
    return out.astype(np.float32)

@njit(parallel=True)
def integrate_lobes(points,geometric,samples,support,origin,spacing,dims,bias,lobes,nodes,bounds,a,e1,e2):
    out=np.zeros((len(points),6,3),np.float64)
    for i in prange(len(points)):
        p=points[i];gn=geometric[i]
        o=p+gn*bias
        u=np.minimum(np.maximum((p-origin)/spacing,0.),dims-1)
        cell=np.minimum(u.astype(np.int64),dims-2);f=u-cell
        coverage=0.;energy=np.zeros((6,3))
        for k in range(8):
            corner=cell+np.array((k&1,(k>>1)&1,(k>>2)&1))
            w=1.
            for j in range(3):w*=f[j] if (k>>j)&1 else 1-f[j]
            if w<=0:continue
            q=origin+spacing*corner;clear=0
            for j in range(samples):
                off=np.array((radical(j+1,2),radical(j+1,3),radical(j+1,5)))*2-1
                end=np.minimum(np.maximum(q+support*off,origin),origin+spacing*(dims-1))
                d=end-o;dist=np.sqrt(np.dot(d,d))
                if dist<=bias or trace(o,d/dist,dist,nodes,bounds,a,e1,e2,True)[0]<0:clear+=1
            w*=clear/samples
            probe=(corner[2]*dims[1]+corner[1])*dims[0]+corner[0]
            energy+=lobes[probe]*w
            coverage+=w
        out[i]=energy/max(coverage,.25)
    return out.astype(np.float32)
