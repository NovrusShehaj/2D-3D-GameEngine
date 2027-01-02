from pathlib import Path
import json,base64,struct,copy
root=Path(__file__).resolve().parents[1]/'tests/assets/gltf'
binary=struct.pack('<9f',-1,-1,0,1,-1,0,0,1,0)
gltf={'asset':{'version':'2.0'},'buffers':[{'byteLength':len(binary),'uri':'data:application/octet-stream;base64,'+base64.b64encode(binary).decode()}], 'bufferViews':[{'buffer':0,'byteLength':36}], 'accessors':[{'bufferView':0,'componentType':5126,'count':3,'type':'VEC3','min':[-1,-1,0],'max':[1,1,0]}], 'meshes':[{'primitives':[{'attributes':{'POSITION':0}}]}], 'nodes':[{'translation':[2,0,0],'children':[1]},{'mesh':0}], 'scenes':[{'nodes':[0]}],'scene':0}
(root/'triangle.gltf').write_text(json.dumps(gltf))
sparse=copy.deepcopy(gltf);data=b'\x00\x01\x02\x00'+binary;sparse['buffers'][0]={'byteLength':len(data),'uri':'data:application/octet-stream;base64,'+base64.b64encode(data).decode()};sparse['bufferViews']=[{'buffer':0,'byteLength':3},{'buffer':0,'byteOffset':4,'byteLength':36}];sparse['accessors'][0].pop('bufferView');sparse['accessors'][0]['sparse']={'count':3,'indices':{'bufferView':0,'componentType':5121},'values':{'bufferView':1}};(root/'sparse.gltf').write_text(json.dumps(sparse))
mal=root/'malformed';mal.mkdir(exist_ok=True)
for name,mutate in [
 ('range',lambda d:d['accessors'][0].update(count=1000000000)),
 ('misaligned',lambda d:d['bufferViews'][0].update(byteOffset=1,byteLength=35)),
 ('stride',lambda d:d['bufferViews'][0].update(byteStride=1)),
 ('cycle',lambda d:d['nodes'][1].update(children=[0])),
 ('escape',lambda d:d['buffers'][0].update(uri='../../outside.bin')),
 ('required-extension',lambda d:d.update(extensionsRequired=['KHR_draco_mesh_compression'])),
 ('invalid-index',lambda d:d['meshes'][0]['primitives'][0].update(indices=99)),
 ('overflow',lambda d:d['accessors'][0].update(byteOffset=18446744073709551615)),
 ('singular',lambda d:d['nodes'][0].update(scale=[0,1,1])),
]:
 d=copy.deepcopy(gltf);mutate(d);(mal/(name+'.gltf')).write_text(json.dumps(d))
(mal/'empty.glb').write_bytes(b'');(mal/'junk.gltf').write_text('{not json}');
for name,indices in [('sparse-index-range',b'\x03\x01\x02'),('sparse-index-order',b'\x00\x02\x01')]:
 bad=copy.deepcopy(sparse);bad_data=indices+b'\x00'+binary;bad['buffers'][0]={'byteLength':len(bad_data),'uri':'data:application/octet-stream;base64,'+base64.b64encode(bad_data).decode()};(mal/(name+'.gltf')).write_text(json.dumps(bad))

sparse_indices=copy.deepcopy(gltf)
data=binary+bytes([0,1,2,0])+struct.pack('<3H',0,1,2)
sparse_indices['buffers'][0]={'byteLength':len(data),'uri':'data:application/octet-stream;base64,'+base64.b64encode(data).decode()}
sparse_indices['bufferViews'] += [{'buffer':0,'byteOffset':36,'byteLength':3},{'buffer':0,'byteOffset':40,'byteLength':6}]
sparse_indices['accessors'].append({'type':'SCALAR','componentType':5123,'count':3,'sparse':{'count':3,'indices':{'bufferView':1,'componentType':5121},'values':{'bufferView':2}}})
sparse_indices['meshes'][0]['primitives'][0]['indices']=1
(root/'sparse-indices.gltf').write_text(json.dumps(sparse_indices))

# Engine-authored PNG and two equivalent image encodings (URI and GLB view).
import zlib

def chunk(kind,payload):
 return struct.pack('>I',len(payload))+kind+payload+struct.pack('>I',zlib.crc32(kind+payload)&0xffffffff)
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',2,2,8,6,0,0,0))+chunk(b'IDAT',zlib.compress(bytes([0,255,0,0,255,0,255,0,255,0,0,0,255,255,255,255,255,255])))+chunk(b'IEND',b'')
textured=copy.deepcopy(gltf);geometry=binary+struct.pack('<6f',0,1,1,1,.5,0)
textured['buffers'][0]={'byteLength':len(geometry),'uri':'data:application/octet-stream;base64,'+base64.b64encode(geometry).decode()}
textured['bufferViews'].append({'buffer':0,'byteOffset':36,'byteLength':24})
textured['accessors'].append({'bufferView':1,'componentType':5126,'count':3,'type':'VEC2'})
textured['meshes'][0]['primitives'][0]['attributes']['TEXCOORD_0']=1
textured['meshes'][0]['primitives'][0]['material']=0
textured['images']=[{'uri':'data:image/png;base64,'+base64.b64encode(png).decode()}]
textured['textures']=[{'source':0}];textured['materials']=[{'pbrMetallicRoughness':{'baseColorTexture':{'index':0},'metallicFactor':0}}]
(root/'textured.gltf').write_text(json.dumps(textured))
embedded=copy.deepcopy(textured);payload=geometry+png
embedded['bufferViews'].append({'buffer':0,'byteOffset':len(geometry),'byteLength':len(png)})
embedded['images']=[{'bufferView':2,'mimeType':'image/png'}];embedded['buffers']=[{'byteLength':len(payload)}]
json_chunk=json.dumps(embedded,separators=(',',':')).encode();json_chunk+=b' '*((-len(json_chunk))%4)
payload+=b'\0'*((-len(payload))%4)
(root/'textured.glb').write_bytes(struct.pack('<3I',0x46546c67,2,28+len(json_chunk)+len(payload))+struct.pack('<2I',len(json_chunk),0x4e4f534a)+json_chunk+struct.pack('<2I',len(payload),0x004e4942)+payload)
bad_material=copy.deepcopy(textured);bad_material['materials'][0]['pbrMetallicRoughness']['roughnessFactor']=5
(mal/'material-range.gltf').write_text(json.dumps(bad_material))

# Engine-authored unit cube with independent UVs and outward-facing normals.
# The face basis U cross V is the outward normal; each face has two triangles.
positions, normals, uvs, indices = [], [], [], []
for n, u, v in [
 ((1,0,0),(0,0,-1),(0,1,0)), ((-1,0,0),(0,0,1),(0,1,0)),
 ((0,1,0),(1,0,0),(0,0,-1)), ((0,-1,0),(1,0,0),(0,0,1)),
 ((0,0,1),(1,0,0),(0,1,0)), ((0,0,-1),(-1,0,0),(0,1,0)),
]:
 start=len(positions)//3
 for a,b in [(-1,-1),(1,-1),(1,1),(-1,1)]:
  positions.extend((n[i]+a*u[i]+b*v[i])/2 for i in range(3))
  normals.extend(n)
  uvs.extend(((a+1)/2,(1-b)/2))
 indices.extend(start+i for i in (0,1,2,0,2,3))
attrs=[struct.pack('<72f',*positions),struct.pack('<72f',*normals),
       struct.pack('<48f',*uvs),struct.pack('<36H',*indices)]
cube=copy.deepcopy(textured)
cube['buffers']=[{'byteLength':sum(map(len,attrs)),
                  'uri':'data:application/octet-stream;base64,'+base64.b64encode(b''.join(attrs)).decode()}]
cube['bufferViews']=[{'buffer':0,'byteOffset':sum(map(len,attrs[:i])),'byteLength':len(part)}
                     for i,part in enumerate(attrs)]
cube['accessors']=[
 {'bufferView':0,'componentType':5126,'count':24,'type':'VEC3','min':[-.5,-.5,-.5],'max':[.5,.5,.5]},
 {'bufferView':1,'componentType':5126,'count':24,'type':'VEC3'},
 {'bufferView':2,'componentType':5126,'count':24,'type':'VEC2'},
 {'bufferView':3,'componentType':5123,'count':36,'type':'SCALAR'}]
cube['meshes']=[{'primitives':[{'attributes':{'POSITION':0,'NORMAL':1,'TEXCOORD_0':2},
                                 'indices':3,'material':0}]}]
cube['nodes']=[{'mesh':0}]; cube['scenes']=[{'nodes':[0]}]
cube['samplers']=[{'magFilter':9728,'minFilter':9728}]
cube['textures']=[{'source':0,'sampler':0}]
(root/'textured-unit-cube.gltf').write_text(json.dumps(cube))
