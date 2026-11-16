#!/usr/bin/env python3
"""Engine-authored six-joint humanoid glTF, binary data embedded as base64.
Rigid per-joint limb weights make analytic keyframes and independent CPU
skinning comparisons straightforward; the mesh still uses the GPU skin path.
"""
from pathlib import Path
import json,math,struct,base64
root=Path(__file__).resolve().parents[1]/'tests/assets/animation3d'
root.mkdir(parents=True,exist_ok=True)
vertices=[];normals=[];colors=[];joints=[];weights=[];indices=[]
def box(lo,hi,joint,color):
 corners=[(x,y,z) for z in [lo[2],hi[2]] for y in [lo[1],hi[1]] for x in [lo[0],hi[0]]]
 for face,normal in [([1,3,7,5],(1,0,0)),([4,6,2,0],(-1,0,0)),([2,6,7,3],(0,1,0)),([0,1,5,4],(0,-1,0)),([5,7,6,4],(0,0,1)),([0,2,3,1],(0,0,-1))]:
  start=len(vertices)
  for i in face:vertices.append(corners[i]);normals.append(normal);colors.append(color);joints.append((joint,0,0,0));weights.append((1,0,0,0))
  indices.extend([start,start+1,start+2,start,start+2,start+3])
box((-.22,.85,-.13),(.22,1.5,.13),0,(.15,.55,.95,1))
box((-.18,1.52,-.16),(.18,1.88,.16),5,(1,.7,.35,1))
box((-.22,0,-.11),(-.02,.85,.11),1,(.15,.25,.4,1))
box((.02,0,-.11),(.22,.85,.11),2,(.15,.25,.4,1))
box((-.48,.85,-.09),(-.27,1.4,.09),3,(.8,.35,.2,1))
box((.27,.85,-.09),(.48,1.4,.09),4,(.8,.35,.2,1))
buffer=bytearray();views=[];accessors=[]
def accessor(values,fmt,kind,component):
 while len(buffer)%4:buffer.append(0)
 offset=len(buffer)
 for value in values:buffer.extend(struct.pack('<'+fmt,*value))
 view=len(views);views.append({'buffer':0,'byteOffset':offset,'byteLength':len(buffer)-offset})
 a={'bufferView':view,'componentType':component,'count':len(values),'type':kind}
 if kind=='VEC3':a.update(min=[min(x[i] for x in values) for i in range(3)],max=[max(x[i] for x in values) for i in range(3)])
 index=len(accessors);accessors.append(a);return index
pos=accessor(vertices,'3f','VEC3',5126);normal=accessor(normals,'3f','VEC3',5126);color=accessor(colors,'4f','VEC4',5126);ji=accessor(joints,'4H','VEC4',5123);we=accessor(weights,'4f','VEC4',5126);ind=accessor([(x,) for x in indices],'H','SCALAR',5123)
pivots=[(0,.85,0),(-.12,.85,0),(.12,.85,0),(-.375,1.4,0),(.375,1.4,0),(0,1.52,0)]
inverse=[]
for x,y,z in pivots:inverse.append((1,0,0,0,0,1,0,0,0,0,1,0,-x,-y,-z,1))
ibm=accessor(inverse,'16f','MAT4',5126);times=accessor([(0,),(.5,),(1,)],'f','SCALAR',5126)
nodes=[{'name':'HumanoidMesh','mesh':0,'skin':0,'children':[1]},{'name':'Hips','translation':[0,.85,0],'children':[2,3,4,5,6]}]
for i,name in enumerate(['LeftLeg','RightLeg','LeftArm','RightArm','Head'],1):
 p=pivots[i];nodes.append({'name':name,'translation':[p[0],p[1]-.85,p[2]]})
def rotation(angle):return (math.sin(angle/2),0,0,math.cos(angle/2))
clips=[]
for name,amplitude,root_z in [('idle',0,0),('walk',.55,0),('run',.9,1)]:
 samplers=[];channels=[]
 for node,sign in [(2,1),(3,-1),(4,-1),(5,1)]:
  out=accessor([rotation(amplitude*sign),rotation(-amplitude*sign),rotation(amplitude*sign)],'4f','VEC4',5126)
  channels.append({'sampler':len(samplers),'target':{'node':node,'path':'rotation'}});samplers.append({'input':times,'output':out,'interpolation':'LINEAR'})
 if root_z:
  out=accessor([(0,.85,0),(0,.85,.5),(0,.85,1)],'3f','VEC3',5126);channels.append({'sampler':len(samplers),'target':{'node':1,'path':'translation'}});samplers.append({'input':times,'output':out,'interpolation':'LINEAR'})
 clips.append({'name':name,'samplers':samplers,'channels':channels})
gltf={'asset':{'version':'2.0','generator':'GameEngine authored P17 fixture'},'buffers':[{'byteLength':len(buffer),'uri':'data:application/octet-stream;base64,'+base64.b64encode(buffer).decode()}],'bufferViews':views,'accessors':accessors,'materials':[{'pbrMetallicRoughness':{'metallicFactor':0,'roughnessFactor':.8},'doubleSided':True}],'meshes':[{'primitives':[{'attributes':{'POSITION':pos,'NORMAL':normal,'COLOR_0':color,'JOINTS_0':ji,'WEIGHTS_0':we},'indices':ind,'material':0}]}],'nodes':nodes,'skins':[{'name':'SixJointHumanoid','joints':[1,2,3,4,5,6],'inverseBindMatrices':ibm}],'animations':clips,'scenes':[{'nodes':[0]}],'scene':0}
(root/'humanoid.gltf').write_text(json.dumps(gltf,indent=2)+'\n')
# Malformed skin/animation fixtures must fail before reaching the GPU.
import copy
for name,mutate in [('bad-joint',lambda d:d['skins'][0]['joints'].__setitem__(0,999)),('bad-bind',lambda d:d['accessors'][ibm].update(count=1)),('bad-channel',lambda d:d['animations'][0]['channels'][0]['target'].update(node=999)),('bad-output',lambda d:d['accessors'][clips[0]['samplers'][0]['output']].update(count=2))]:
 bad=copy.deepcopy(gltf);mutate(bad);(root/(name+'.gltf')).write_text(json.dumps(bad))

# Binary accessor mutations cover the new skinning/sampling validation boundary.
for name,accessor_index,fmt,value in [
 ('bad-weight',we,'f',float('nan')),
 ('bad-vertex-joint',ji,'H',127),
 ('bad-time',times,'f',-1.0),
 ('bad-rotation',clips[0]['samplers'][0]['output'],'4f',(0,0,0,0))]:
 bad=copy.deepcopy(gltf); raw=bytearray(buffer)
 offset=views[accessors[accessor_index]['bufferView']]['byteOffset']
 values=value if isinstance(value,tuple) else (value,)
 struct.pack_into('<'+fmt,raw,offset,*values)
 bad['buffers'][0]['uri']='data:application/octet-stream;base64,'+base64.b64encode(raw).decode()
 (root/(name+'.gltf')).write_text(json.dumps(bad))
