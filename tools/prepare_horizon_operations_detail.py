"""Build the separate Horizon research-operations set dressing scene."""
from pathlib import Path
import math, json, io
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from upgrade_horizon_furniture import ROOT, Mesh, install, save, append
OUT=ROOT/"architecture/v62_operations_detail"
SCENE=ROOT/"scenes/v62_operations_detail"
rng=np.random.default_rng(42)
mats={
 "graphite":([.045,.065,.078],.32,.68),
 "steel":([.29,.34,.37],.65,.42),
 "teal":([.035,.13,.14],.06,.58),
 "orange":([.76,.29,.045],.04,.62),
 "paper":([.76,.77,.69],0,.91),
 "rubber":([.024,.028,.03],0,.9),
 "leaf":([.055,.23,.09],0,.78),
 "leaf_light":([.11,.34,.13],0,.73),
 "soil":([.075,.046,.023],0,.96),
 "ceramic":([.49,.51,.47],0,.47),
 "blue":([.045,.085,.16],.03,.64)
}
meshes={k:Mesh() for k in mats}
def box(k,lo,hi,r=0):
    lo=np.array(lo);hi=np.array(hi)
    if r:meshes[k].rounded_box(lo,hi,r);return
    m=meshes[k]
    for axis in range(3):
        for sign in (-1,1):
            u,v=(axis+1)%3,(axis+2)%3
            if sign<0:u,v=v,u
            n=np.eye(3)[axis]*sign;t=np.eye(3)[u];a=len(m.p)
            for x,y in [(0,0),(1,0),(1,1),(0,1)]:
                p=lo.copy();p[axis]=hi[axis] if sign>0 else lo[axis];p[u]=hi[u] if x else lo[u];p[v]=hi[v] if y else lo[v]
                m.vertex(p,n,(x,y),[*t,1])
            m.idx.extend((a,a+1,a+2,a,a+2,a+3))
def lathe(k,x,z,profile,N=24,caps=True):
    m=meshes[k];a=len(m.p)
    for i,(y,r) in enumerate(profile):
        dy=profile[min(i+1,len(profile)-1)][0]-profile[max(i-1,0)][0]
        dr=profile[min(i+1,len(profile)-1)][1]-profile[max(i-1,0)][1]
        for j in range(N+1):
            th=j*2*math.pi/N;d=np.array([math.cos(th),0,math.sin(th)]);n=d*dy+np.array([0,-dr,0]);n/=np.linalg.norm(n)
            m.vertex(np.array([x,y,z])+d*r,n,(j/N,i/(len(profile)-1)),[-math.sin(th),0,math.cos(th),1])
    for i in range(len(profile)-1):
        for j in range(N):
            v=a+i*(N+1)+j;w=v+N+1;m.idx.extend((v,v+1,w,v+1,w+1,w))
    if caps:
        for i,sign in [(0,-1),(len(profile)-1,1)]:
            y,r=profile[i];start=len(m.p);n=[0,sign,0]
            m.vertex([x,y,z],n,(.5,.5),[1,0,0,1])
            for j in range(N):
                th=j*2*math.pi/N; m.vertex([x+r*math.cos(th),y,z+r*math.sin(th)],n,(.5+.5*math.cos(th),.5+.5*math.sin(th)),[1,0,0,1])
            for j in range(N):m.idx.extend((start,start+1+j,start+1+(j+1)%N))
def plant(x,z,y,scale):
    # Tapered pot with raised rim and a soil surface; leaves have shaped
    # curved midribs rather than intersecting flat rectangular billboards.
    S=scale
    lathe("ceramic",x,z,[(y,.15*S),(y+.012*S,.17*S),(y+.03*S,.18*S),(y+.265*S,.216*S),(y+.278*S,.225*S),(y+.307*S,.225*S),(y+.32*S,.218*S)],32)
    lathe("soil",x,z,[(y+.32*S,.21*S),(y+.324*S,.21*S)],24)
    for i in range(21):
        a=i*2.399963;d=np.array([math.cos(a),0,math.sin(a)]);side=np.array([-d[2],0,d[0]])
        length=rng.uniform(.36,.72)*S;width=rng.uniform(.07,.14)*S
        base=np.array([x,y+.32*S,z]);mesh=meshes["leaf_light" if i%4==0 else "leaf"]
        pts=[]
        for t in np.linspace(0,1,11):
            c=base+d*length*(.12*t+.60*t*t)+np.array([0,length*(1.55*t-.65*t*t),0])
            w=width*(.03+.97*math.sin(math.pi*t)**.85)
            pts.append([c-side*w,c+np.array([0,w*.25,0]),c+side*w])
        for j in range(10):
            for k in range(2):
                q=np.array([pts[j][k],pts[j+1][k],pts[j][k+1],pts[j+1][k+1]])
                for sign in (1,-1):
                    n=np.cross(q[1]-q[0],q[2]-q[0]);n=n/np.linalg.norm(n)*sign
                    t=q[2]-q[0];t=t/np.linalg.norm(t);start=len(mesh.p)
                    for l,v in enumerate(q):
                        mesh.vertex(v,n,((k+(l>=2))/2,(j+(l%2))/10),[*t,1])
                    mesh.idx.extend((start,start+1,start+2,start+2,start+1,start+3))
def write_mesh(name,m,material):
    j={"asset":{"version":"2.0"},"buffers":[{"byteLength":0}],"bufferViews":[],"accessors":[],"materials":[material],"meshes":[{"primitives":[{"material":0}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0}
    b=bytearray();count=install(j,b,m,j["meshes"][0]["primitives"][0])
    if name.startswith("leaf"):
        im=Image.new("RGB",(256,512),(190,190,190));d=ImageDraw.Draw(im)
        for y in range(12,510,30):
            d.line((128,y,18,max(0,y-54)),fill=(218,218,218),width=2)
            d.line((128,y,238,max(0,y-54)),fill=(218,218,218),width=2)
        d.line((128,0,128,512),fill=(234,234,234),width=4)
        texture(j,b,im)
    save(OUT/(name+".glb"),j,b);return count
def texture(j,b,im):
    f=io.BytesIO();im.save(f,format="PNG");data=f.getvalue();b+=b"\0"*((-len(b))%4);v=len(j["bufferViews"])
    j["bufferViews"].append({"buffer":0,"byteOffset":len(b),"byteLength":len(data)});b+=data
    j.update(images=[{"bufferView":v,"mimeType":"image/png"}],textures=[{"source":0}])
    j["materials"][0]["pbrMetallicRoughness"]["baseColorTexture"]={"index":0}
def labels():
    im=Image.new("RGB",(1024,1024),(25,33,40));d=ImageDraw.Draw(im)
    def font(n,b=False):return ImageFont.truetype("C:/Windows/Fonts/"+("segoeuib.ttf" if b else "segoeui.ttf"),n)
    for i,(tag,sub) in enumerate([("WX-04","SENSOR KIT"),("PV-02","SOLAR TEST"),("NET-06","RELAY SPARES"),("CAL-01","CALIBRATION")]):
        y=i*128;d.rectangle((0,y,1023,y+125),fill=(219,226,223));d.rectangle((0,y,17,y+125),fill=(31,101,103))
        d.text((40,y+12),tag,font=font(43,True),fill=(22,36,43));d.text((350,y+24),sub,font=font(36),fill=(22,36,43))
    d.rectangle((0,512,1023,1023),fill=(18,33,40));d.text((28,535),"HORIZON  /  DIAGNOSTIC UNIT",font=font(37,True),fill=(193,224,220))
    d.rounded_rectangle((36,614,640,930),radius=15,fill=(8,22,26),outline=(57,87,92),width=4)
    d.text((57,635),"INPUT  /  24 V",font=font(35),fill=(118,225,199));d.text((57,701),"24.08",font=font(106,True),fill=(118,225,199));d.text((398,768),"V DC",font=font(44),fill=(118,225,199))
    for k in range(3):d.rounded_rectangle((713,620+k*95,970,690+k*95),radius=12,fill=(41,61,68));d.text((733,628+k*95),("MODE","HOLD","ZERO")[k],font=font(35,True),fill=(215,226,225))
    m=Mesh()
    def quad(x,y0,y1,z0,z1,v0,v1):
        a=len(m.p)
        for p,uv in [([x,y0,z0],[0,v1]),([x,y0,z1],[1,v1]),([x,y1,z1],[1,v0]),([x,y1,z0],[0,v0])]:m.vertex(p,[-1,0,0],uv,[0,0,1,1])
        m.idx.extend((a,a+1,a+2,a,a+2,a+3))
    for i,(y,z) in enumerate([(.955,-.51),(.955,-.02),(1.385,-.49),(1.385,.03)]):
        quad(8.864,y+.045,y+.081,z+.08,z+.31,(i*128+2)/1024,((i+1)*128-2)/1024)
    quad(7.021,1.66,1.715,-.57,-.28,514/1024,1022/1024)
    j={"asset":{"version":"2.0"},"buffers":[{"byteLength":0}],"bufferViews":[],"accessors":[],"materials":[{"pbrMetallicRoughness":{"baseColorFactor":[1,1,1,1],"metallicFactor":0,"roughnessFactor":.85}}],"meshes":[{"primitives":[{"material":0}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0}
    b=bytearray();n=install(j,b,m,j["meshes"][0]["primitives"][0]);texture(j,b,im);save(OUT/"equipment_labels.glb",j,b);im.save(OUT/"equipment_labels.png");return n
def board():
    # Mount flush to the solid wall between the windows, facing the room.
    box("graphite",[9.345,2.38,-1.71],[9.405,3.54,.48],.012)
    im=Image.new("RGB",(1536,800),(19,34,41));d=ImageDraw.Draw(im)
    def font(n,b=False):return ImageFont.truetype("C:/Windows/Fonts/"+("segoeuib.ttf" if b else "segoeui.ttf"),n)
    teal=(111,221,204);white=(228,238,238);gray=(148,175,181);orange=(245,174,77)
    d.rectangle((0,0,1536,13),fill=teal);d.text((55,38),"HORIZON  /  FIELD OPERATIONS",font=font(54,True),fill=white)
    d.text((58,114),"STATION 04     •     ALPINE RESEARCH OUTPOST",font=font(29),fill=gray)
    d.line((55,170,1480,170),fill=(59,83,91),width=3)
    d.text((55,195),"CURRENT SHIFT",font=font(31,True),fill=teal)
    for i,(a,b) in enumerate([("07:10","Weather array calibrated"),("08:40","Solar inspection complete"),("11:30","Sample run / pending"),("14:00","Relay maintenance")]):
        y=260+i*100;d.rounded_rectangle((55,y,730,y+75),radius=10,fill=(32,52,60));d.text((75,y+18),a,font=font(27,True),fill=orange if i==2 else teal);d.text((190,y+18),b,font=font(26),fill=white)
    d.text((800,195),"SENSOR TELEMETRY",font=font(31,True),fill=teal)
    for y in range(280,620,65):d.line((800,y,1470,y),fill=(48,68,76),width=2)
    for x in range(800,1470,96):d.line((x,280,x,605),fill=(48,68,76),width=2)
    pts=[(x,440+55*math.sin(i*.48)+22*math.sin(i*1.7)) for i,x in enumerate(range(806,1465,18))]
    d.line(pts,fill=teal,width=6)
    d.text((800,635),"LINK  /  ONLINE",font=font(36,True),fill=teal)
    d.text((55,733),"CHECKLIST  HZ-04     •     KEEP AISLE CLEAR",font=font(24,True),fill=gray)
    m=Mesh();x=9.34;lo=-1.67;hi=.44;y0=2.42;y1=3.50
    # viewed along +X, screen right is +Z
    for p,uv in [([x,y0,lo],[0,1]),([x,y0,hi],[1,1]),([x,y1,hi],[1,0]),([x,y1,lo],[0,0])]:m.vertex(p,[-1,0,0],uv,[0,0,1,1])
    m.idx.extend((0,1,2,0,2,3))
    j={"asset":{"version":"2.0"},"buffers":[{"byteLength":0}],"bufferViews":[],"accessors":[],"materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0},"baseColorFactor":[1,1,1,1],"metallicFactor":0,"roughnessFactor":.83}}],"meshes":[{"primitives":[{"material":0}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0}
    b=bytearray();count=install(j,b,m,j["meshes"][0]["primitives"][0]);f=io.BytesIO();im.save(f,format="PNG");data=f.getvalue();b+=b"\0"*((-len(b))%4);v=len(j["bufferViews"]);j["bufferViews"].append({"buffer":0,"byteOffset":len(b),"byteLength":len(data)});b+=data
    j.update(images=[{"bufferView":v,"mimeType":"image/png"}],textures=[{"source":0}]);save(OUT/"mission_board.glb",j,b)
    im.save(OUT/"mission_board.png");return count
def main():
    assert not OUT.exists() and not SCENE.exists()
    OUT.mkdir(parents=True);SCENE.mkdir(parents=True)
    # Low wall rack in the gap between cargo and cabinet.  Four structural
    # posts, 3 shelves and arranged instrument cases; no random clutter.
    x0,x1,z0,z1=8.84,9.30,-.60,.55
    for x in (x0,x1-.045):
        for z in (z0,z1-.045):box("steel",[x,.76,z],[x+.045,1.94,z+.045])
    for y in (.91,1.34,1.77):box("graphite",[x0,y,z0],[x1,y+.045,z1])
    for y,z,k in [( .955,-.51,"teal"),(.955,-.02,"orange"),(1.385,-.49,"blue"),(1.385,.03,"graphite")]:
        box(k,[8.87,y,z],[9.22,y+.245,z+.39],.016)
        box("rubber",[8.865,y+.155,z+.105],[8.875,y+.195,z+.285])
        for v in (z+.04,z+.31):box("steel",[8.858,y+.09,v],[8.873,y+.13,v+.035])
    # Work in progress: a test meter and samples on top.
    box("teal",[8.92,1.815,-.46],[9.20,1.98,-.10],.012)
    box("graphite",[8.908,1.855,-.41],[8.92,1.94,-.15])
    for i in range(4):lathe("blue" if i%2 else "steel",9.09,.02+i*.11,[(1.815,.036),(1.835,.041),(1.975,.041),(2.00,.031)],16)
    # Mobile diagnostic trolley, kept beside the back wall rather than
    # blocking the central route to the workstations.
    for x in (6.99,7.53):
        for z in (-.70,-.06):
            # A horizontal tire axle, with metal fork and hub rather than
            # vertical cylinders pretending to be wheels.
            for k,profile in [("rubber",[(.795,.042),(.802,.057),(.812,.06),(.828,.06),(.838,.057),(.845,.042)]),("steel",[(.788,.024),(.795,.024)]),("steel",[(.845,.024),(.852,.024)])]:
                m=meshes[k];start=len(m.p);lathe(k,x,z,profile,24)
                for i in range(start,len(m.p)):
                    px,py,pz=m.p[i];m.p[i]=np.array([px,.82-(pz-z),z+(py-.82)])
                    nx,ny,nz=m.n[i];m.n[i]=np.array([nx,-nz,ny])
                    tx,ty,tz,sg=m.t[i];m.t[i]=[tx,-tz,ty,sg]
            for dz in (-.039,.028):
                box("steel",[x-.023,.815,z+dz],[x+.023,.91,z+dz+.011])
            box("steel",[x-.027,.89,z-.039],[x+.027,.94,z+.039])
            box("steel",[x-.024,.94,z-.024],[x+.024,1.56,z+.024])
    for y in (1.01,1.51):box("teal",[6.92,y,-.78],[7.60,y+.05,.02],.012)
    box("graphite",[7.04,1.56,-.63],[7.46,1.76,-.22],.018)
    box("steel",[7.035,1.61,-.58],[7.045,1.72,-.27])
    for i in range(4):box("orange",[7.025,1.63,-.55+i*.075],[7.036,1.65,-.53+i*.075])
    box("blue",[7.10,1.06,-.64],[7.48,1.33,-.18],.018)
    box("paper",[6.98,1.56,-.15],[7.35,1.575,-.025])
    # Plant on the floor, second compact plant at the open workstation end.
    plant(9.02,2.35,.76,1.0)
    plant(6.08,3.60,1.615,.32)
    # Desk items occupy clear strips between existing mouse/notepad zones
    # and monitor stands. Bottles are capped; notebooks have layered pages.
    for x,z in [(7.85,3.58),(5.16,3.58),(7.85,-3.83)]:
        lathe("teal",x,z,[(1.615,.041),(1.63,.045),(1.80,.045),(1.84,.027)],20)
        lathe("steel",x,z,[(1.84,.028),(1.865,.028)],20)
    for x,z in [(8.02,3.49),(5.34,3.49),(8.03,-3.96)]:
        box("blue",[x,1.615,z],[x+.21,1.637,z+.16])
        box("paper",[x+.008,1.637,z+.008],[x+.202,1.655,z+.152])
        box("blue",[x,1.655,z],[x+.21,1.663,z+.16])
    # Cabinet top: organized manuals and a portable radio.
    for i in range(3):box(["blue","paper","teal"][i],[7.79,1.684+i*.033,1.04],[8.13,1.714+i*.033,1.29])
    box("graphite",[8.30,1.684,1.10],[8.52,1.86,1.36],.014)
    lathe("rubber",8.47,1.30,[(1.86,.009),(2.04,.009)],12)
    total=board()+labels();paths=["mission_board","equipment_labels"]
    for k,m in meshes.items():
        if not m.idx:continue
        color,metal,rough=mats[k]
        mat={"pbrMetallicRoughness":{"baseColorFactor":[*color,1],"metallicFactor":metal,"roughnessFactor":rough}}
        total+=write_mesh(k,m,mat);paths.append(k)
    old=(ROOT/"scenes/v59_cable_quality/scene.txt").read_text().splitlines();header,count=old[0].split();count=int(count)
    entries=old[2:2+count];entries += [f"architecture/v62_operations_detail/{k}.glb 0.0 32.0 0.0 1.0 1.0 0" for k in paths]
    (SCENE/"scene.txt").write_text("\n".join([f"{header} {len(entries)}",old[1],*entries,*old[2+count:]])+"\n")
    report={"new_mesh_batches":len(paths),"added_triangles":total,"scene_entities":len(entries),"story":"Alpine field operations: shift schedule, sensor telemetry, maintenance cases, diagnostic trolley, personal desk equipment and indoor vegetation"}
    (OUT/"metrics.json").write_text(json.dumps(report,indent=2));print(report)
if __name__=="__main__":main()
