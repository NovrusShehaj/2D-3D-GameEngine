#!/usr/bin/env python3
"""Independent, deterministic ray/triangle GGX reference for the Khronos cube.
No engine, cgltf, OpenGL, third-party Python libraries or captured GPU images.
The GLB accessors, camera rays, perspective interpolation, BRDF, tone curve and
sRGB transfer are evaluated directly. Run from any directory; outputs committed.
"""
import json, math, struct
from pathlib import Path
root=Path(__file__).resolve().parents[1]
blob=(root/'tests/assets/gltf/BoxVertexColors/BoxVertexColors.glb').read_bytes()
json_size=struct.unpack_from('<I',blob,12)[0]
d=json.loads(blob[20:20+json_size]);binary=blob[28+json_size:]
def accessor(index):
    a=d['accessors'][index];v=d['bufferViews'][a['bufferView']];n={'SCALAR':1,'VEC3':3}[a['type']];fmt={5123:'H',5126:'f'}[a['componentType']]
    stride=v.get('byteStride',struct.calcsize('<'+fmt*n));start=v.get('byteOffset',0)+a.get('byteOffset',0)
    return [struct.unpack_from('<'+fmt*n,binary,start+i*stride) for i in range(a['count'])]
p=d['meshes'][0]['primitives'][0];positions=accessor(p['attributes']['POSITION']);normals=accessor(p['attributes']['NORMAL']);colors=accessor(p['attributes']['COLOR_0']);indices=[v[0] for v in accessor(p['indices'])]
def add(a,b):return tuple(x+y for x,y in zip(a,b))
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def mul(a,s):return tuple(x*s for x in a)
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def norm(a):return mul(a,1/math.sqrt(dot(a,a)))
eye=(2.,1.5,3.);target=(.5,.5,.5);forward=norm(sub(target,eye));right=norm(cross(forward,(0,1,0)));up=cross(right,forward);sun=norm((1,2,1));size=128
triangles=[]
for i in range(0,len(indices),3):
    a,b,c=indices[i:i+3];e1=sub(positions[b],positions[a]);e2=sub(positions[c],positions[a]);triangles.append((a,b,c,e1,e2))
for name,metal,rough in [('cube-metal',1.,1.),('cube-dielectric',0.,.25),('cube-mixed',.5,.7)]:
    image=bytearray()
    for y in range(size):
        for x in range(size):
            ray=norm(add(forward,add(mul(right,(2*(x+.5)/size-1)*math.tan(math.pi/6)),mul(up,(1-2*(y+.5)/size)*math.tan(math.pi/6)))))
            hit=None;closest=1e9
            for a,b,c,e1,e2 in triangles:
                h=cross(ray,e2);det=dot(e1,h)
                if det<=1e-9:continue
                s=sub(eye,positions[a]);u=dot(s,h)/det
                if u<0 or u>1:continue
                q=cross(s,e1);v=dot(ray,q)/det
                if v<0 or u+v>1:continue
                t=dot(e2,q)/det
                if t>.1 and t<closest:closest=t;hit=(a,b,c,u,v)
            if hit is None:image.extend((0,0,0));continue
            a,b,c,u,v=hit;weights=(1-u-v,u,v);ids=(a,b,c)
            n=norm(tuple(sum(normals[j][k]*w for j,w in zip(ids,weights)) for k in range(3)))
            albedo=tuple(sum(colors[j][k]*w for j,w in zip(ids,weights)) for k in range(3));view=mul(ray,-1);h=norm(add(view,sun));nv=max(dot(n,view),.001);nl=max(dot(n,sun),0);nh=max(dot(n,h),0);hv=max(dot(h,view),0)
            aa=rough**4;distribution=aa/max(math.pi*(nh*nh*(aa-1)+1)**2,.00001);k=(rough+1)**2/8;geometry=nv/(nv*(1-k)+k)*nl/(nl*(1-k)+k)
            for color in albedo:
                f0=.04*(1-metal)+color*metal;f=f0+(1-f0)*(1-hv)**5
                value=((1-f)*(1-metal)*color/math.pi+distribution*geometry*f/max(4*nv*nl,.001))*3*nl
                mapped=max(0,min(1,value*(2.51*value+.03)/(value*(2.43*value+.59)+.14)))
                srgb=12.92*mapped if mapped<.0031308 else 1.055*mapped**(1/2.4)-.055
                image.append(round(max(0,min(1,srgb))*255))
    path=root/'tests/render3d/references'/f'{name}.ppm';path.write_bytes(f'P6\n{size} {size}\n255\n'.encode()+image);print(path.relative_to(root))
