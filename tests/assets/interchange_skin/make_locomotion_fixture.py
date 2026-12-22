'''Derive original three-clip locomotion fixture from our Blender walker export.
No external assets. Preserves bind geometry, skin and original walk sample values.
Adds explicit root translation and distinct idle/run timing.'''
from pathlib import Path
import copy
import json
import math
import struct

HERE = Path(__file__).resolve().parent
raw = (HERE / 'blender_walker.glb').read_bytes()
magic, version, length, size, tag = struct.unpack_from('<5I', raw)
assert magic == 0x46546c67 and version == 2 and length == len(raw) and tag == 0x4e4f534a
g = json.loads(raw[20:20+size])
bin_size, bin_tag = struct.unpack_from('<2I', raw, 20+size)
assert bin_tag == 0x004e4942
data = bytearray(raw[28+size:28+size+bin_size])
source = copy.deepcopy(g['animations'][0])
root = next(i for i, n in enumerate(g['nodes']) if n.get('name') == 'ReferenceWalkerRig')

def values(index):
    a = g['accessors'][index]
    v = g['bufferViews'][a['bufferView']]
    dim = {'SCALAR':1,'VEC3':3,'VEC4':4}[a['type']]
    start = v.get('byteOffset', 0) + a.get('byteOffset', 0)
    assert a['componentType'] == 5126 and v.get('byteStride',dim*4) == dim*4
    return [struct.unpack_from('<'+'f'*dim, data, start+i*dim*4) for i in range(a['count'])]

def append(rows, kind):
    dim = len(rows[0])
    offset = len(data)
    for row in rows:
        data.extend(struct.pack('<'+'f'*dim, *row))
    view = len(g['bufferViews'])
    g['bufferViews'].append({'buffer':0,'byteOffset':offset,'byteLength':len(data)-offset})
    a = {'bufferView':view,'componentType':5126,'count':len(rows),'type':kind}
    if kind == 'SCALAR':
        a['min'] = [min(v[0] for v in rows)]
        a['max'] = [max(v[0] for v in rows)]
    g['accessors'].append(a)
    return len(g['accessors'])-1

def mix_quat(rest, pose, factor):
    if sum(a*b for a,b in zip(rest,pose)) < 0: pose = [-p for p in pose]
    q = [a+(b-a)*factor for a,b in zip(rest,pose)]
    norm=math.sqrt(sum(x*x for x in q))
    return [x/norm for x in q]

def clip(name, duration, factor, distance):
    result = {'name':name,'channels':[],'samplers':[]}
    for c in source['channels']:
        sampler = source['samplers'][c['sampler']]
        target = c['target']
        kind = target['path']
        node = g['nodes'][target['node']]
        rest = node.get(kind, {'translation':[0,0,0],'rotation':[0,0,0,1],'scale':[1,1,1]}[kind])
        times = values(sampler['input'])
        data_rows = values(sampler['output'])
        if factor != 1 and len(times)>1:
            if kind == 'rotation':
                data_rows=[mix_quat(rest,row,factor) for row in data_rows]
            else:
                data_rows=[[a+(b-a)*factor for a,b in zip(rest,row)] for row in data_rows]
        mapped = [(max(0.,v[0]-times[0][0])*duration/(times[-1][0]-times[0][0]),) for v in times] if len(times)>1 else [(0.,)]
        inp=append(mapped,'SCALAR')
        out=append(data_rows,'VEC4' if kind=='rotation' else 'VEC3')
        result['channels'].append({'sampler':len(result['samplers']),'target':target})
        result['samplers'].append({'input':inp,'output':out,'interpolation':sampler['interpolation']})
    inp=append([(0,),(duration,)],'SCALAR')
    out=append([(0,0,0),(0,0,-distance)],'VEC3')
    result['channels'].append({'sampler':len(result['samplers']),'target':{'node':root,'path':'translation'}})
    result['samplers'].append({'input':inp,'output':out,'interpolation':'LINEAR'})
    return result

g['animations']=[clip('Idle',2,.06,0),clip('Walk',2,1,1.3),clip('Run',1.0,1.3,2.1)]
g['buffers'][0]['byteLength']=len(data)
j=json.dumps(g,separators=(',',':'),ensure_ascii=True).encode()
j+=b' ' *((-len(j))%4);data.extend(b'\0'*((-len(data))%4))
final=struct.pack('<5I',magic,2,12+8+len(j)+8+len(data),len(j),tag)+j+struct.pack('<2I',len(data),bin_tag)+data
(HERE/'blender_locomotion.glb').write_bytes(final)
print('glb',len(final),'clips',len(g['animations']),'root',root)
