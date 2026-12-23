"""Exact bounded USD xformOp chains for editable rigid/morph native animation.

USD lists operations least-to-most-local; each GLB helper is a parent of the
following operation. No animated affine fitting or per-frame TRS approximation.
"""
import math,struct
from pxr import Gf,Usd,UsdGeom
from usd_skeleton_bake import checked_matrix

U=UsdGeom.XformOp
TRANSLATE={U.TypeTranslate:None,U.TypeTranslateX:0,U.TypeTranslateY:1,U.TypeTranslateZ:2}
SCALE={U.TypeScale:None,U.TypeScaleX:0,U.TypeScaleY:1,U.TypeScaleZ:2}
EULER={getattr(U,"TypeRotate"+order):order for order in ("X","Y","Z","XYZ","XZY","YXZ","YZX","ZXY","ZYX")}
MAX_ANGLE=36000.
MAX_TRACK_KEYS=256
MAX_CHAIN_KEYS=65536

def encode_stack(rig,prim,parent,ops,tcps):
    req=rig.require
    path=str(prim.GetPath())
    ordinal=0
    start,end=rig.times[0],rig.times[-1]
    def add(matrix=None,trs=None,key_count=0):
        nonlocal parent,ordinal
        key=f"{path}#xform-op-{ordinal}"
        ordinal+=1
        req(key not in rig.rigid_nodes,"duplicate synthetic transform identity")
        rig.rigid_nodes[key]=(parent,matrix,trs);parent=key
        rig.rigid_chain_keys+=key_count
        req(len(rig.rigid_nodes)<1024 and rig.rigid_chain_keys<=MAX_CHAIN_KEYS,"rigid operation chain budget")
    def add_track(prop,convert,samples,euler=None):
        k={"translation":0,"rotation":1,"scale":2}[prop]
        trs=[([0.,0.,0.],None),([0.,0.,0.,1.],None),([1.,1.,1.],None)]
        times=sorted(set(samples)|{start,end})
        if euler is not None and rig.interpolation=="LINEAR":
            # Quaternion slerp is exact for single-axis linear angle segments
            # shorter than 180 degrees. Subdivide long/multi-turn source values
            # without changing their original authored angular trajectory.
            expanded=[times[0]]
            for a,b in zip(times,times[1:]):
                pieces=max(1,math.ceil(abs(euler(b)-euler(a))/90.))
                req(len(expanded)+pieces<=MAX_TRACK_KEYS,"animated Euler rotation subdivision budget")
                expanded.extend(a+(b-a)*j/pieces for j in range(1,pieces))
                expanded.append(b)
            times=expanded
        req(2<=len(times)<=MAX_TRACK_KEYS,"rigid operation key budget")
        clocks=[struct.unpack("<f",struct.pack("<f",(t-start)/tcps))[0] for t in times]
        req(all(a<b for a,b in zip(clocks,clocks[1:])),"rigid operation float timeline collision")
        values=[convert(t) for t in times]
        if k==1:
            for i in range(1,len(values)):
                if sum(a*b for a,b in zip(values[i-1],values[i]))<0:values[i]=[-v for v in values[i]]
        trs[k]=(values[0],(clocks,[v for row in values for v in row]))
        add(trs=trs,key_count=len(times))
    for op in ops:
        samples=op.GetAttr().GetTimeSamples()
        kind=op.GetOpType();inverse=op.IsInverseOp()
        if not samples:
            # Static op matrices may retain shear and arbitrary valid operation
            # order. Positive nonsingular affine profile remains mandatory.
            m=checked_matrix(op.GetOpTransform(Usd.TimeCode(start)),req,op.GetOpName())
            add(matrix=rig.convert_matrix(m));continue
        req(op.GetPrecision()!=U.PrecisionHalf,"animated half-precision rigid op unsupported")
        req(kind in TRANSLATE or kind in SCALE or kind in EULER or kind==U.TypeOrient,
            "animated matrix or unsupported rigid transform op")
        req(not (kind in SCALE and inverse),"animated inverse scale is not exact TRS")
        def raw(t):
            v=op.Get(Usd.TimeCode(t))
            req(v is not None,"missing rigid transform sample")
            return v
        if kind in TRANSLATE or kind in SCALE:
            translation=kind in TRANSLATE
            axis=(TRANSLATE if translation else SCALE)[kind]
            prop="translation" if translation else "scale"
            def convert(t):
                v=raw(t)
                if axis is None:values=list(map(float,v))
                else:
                    values=[0.,0.,0.] if translation else [1.,1.,1.]
                    values[axis]=float(v)
                if inverse:values=[-v for v in values]
                if not translation:req(all(math.isfinite(x) and 1e-5<=x<=1e5 for x in values),"invalid rigid scale")
                return rig.vector(values,prop)
            add_track(prop,convert,samples)
        elif kind==U.TypeOrient:
            def convert(t):
                q=raw(t);v=[*map(float,q.GetImaginary()),float(q.GetReal())]
                norm=sum(x*x for x in v)
                req(all(math.isfinite(x) for x in v) and abs(norm-1)<1e-3,"invalid rigid orient quaternion")
                if inverse:v[:3]=[-x for x in v[:3]]
                return rig.vector([x/math.sqrt(norm) for x in v],"rotation")
            add_track("rotation",convert,samples)
        else:
            order=EULER[kind]
            # XYZ values always use X/Y/Z components. The transform matrix is
            # applied in the named order, so the parent chain is reversed.
            axes=order if inverse else order[::-1]
            for letter in axes:
                axis="XYZ".index(letter)
                def angle(t):
                    v=raw(t);a=float(v if len(order)==1 else v[axis])
                    req(math.isfinite(a) and abs(a)<=MAX_ANGLE,"rigid Euler angle outside budget")
                    return -a if inverse else a
                def convert(t):
                    a=math.radians(angle(t))*.5
                    v=[0.,0.,0.,math.cos(a)];v[axis]=math.sin(a)
                    return rig.vector(v,"rotation")
                add_track("rotation",convert,samples,euler=angle)
    # Anchor retains original source path and is the parent for descendants and
    # geometry. Synthetic helper identity cannot collide with legal USD paths.
    rig.rigid_nodes[path]=(parent,rig.convert_matrix(Gf.Matrix4d(1.)),None)
    req(len(rig.rigid_nodes)<=1024,"native rigid hierarchy budget")
