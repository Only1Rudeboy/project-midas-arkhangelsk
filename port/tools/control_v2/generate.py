#!/usr/bin/env python3
"""Build deterministic runtime buffers from the audited stock Control room 91.
No ROM/asset override: these arrays feed the live BG streaming hooks.
Only the west wall and its raised trim are clipped in the original room.
"""
from pathlib import Path
import struct, math, json, hashlib
HERE=Path(__file__).resolve().parent
OUT=HERE.parents[1]/'src'/'port_controlpatch_geo.h'
ORIGIN=(-1927,60,-552)
raw=(HERE.parent/'control_v1'/'point_table_binary_91.bin').read_bytes()
V=[list(struct.unpack_from('>hhhHhh4B',raw,i)) for i in range(0,len(raw),16)]
D=bytearray((HERE.parent/'control_v1'/'pri_mapping_binary_91.bin').read_bytes())
cache=[None]*16; states=[]; selected=[]; material_states={}; original_tris=[]
for off in range(0,len(D),8):
 w0,w1=struct.unpack_from('>II',D,off); op=w0>>24
 if op==4:
  n=((w0>>20)&15)+1; idx=(w0>>16)&15; base=(w1&0xffffff)//16
  cache[idx:idx+n]=range(base,base+n)
 elif op==0xb1:
  for k in range(4):
   a,b,c=(w1>>(k*8+4))&15,(w1>>(k*8))&15,(w0>>(k*4))&15
   if a==b==c==0:continue
   ids=[cache[a],cache[b],cache[c]]; original_tris.append(ids)
   if set(ids)<=set(range(8,16)) or set(ids)<=set(range(35,40)):
    selected.append((off,k,ids,list(states)))
   material_states[tuple(ids)]=list(states)
 elif op!=0xb8: states.append((w0,w1))
assert len(selected)==7,selected

def world(v):return [v[i]+ORIGIN[i] for i in range(3)]+v[3:]
def local(v):return [round(v[i]-ORIGIN[i]) for i in range(3)]+[round(a) for a in v[3:]]
def clip(poly,axis,bound,positive):
 out=[]
 for a,b in zip(poly,poly[1:]+poly[:1]):
  fa=(a[axis]-bound)*(1 if positive else -1);fb=(b[axis]-bound)*(1 if positive else -1)
  if fa>=-1e-8:out.append(a)
  if (fa<0)!=(fb<0):
   t=fa/(fa-fb);out.append([x+(y-x)*t for x,y in zip(a,b)])
 return out

def cut(poly):
 # disjoint pieces of triangle outside the aperture (including the raised trim)
 return [clip(poly,2,-593,False),clip(poly,2,-519,True),
         clip(clip(clip(poly,2,-593,True),2,-519,False),1,113,True)]
def area(t):
 a,b,c=[p[:3] for p in t];u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
 return sum((u[(i+1)%3]*v[(i+2)%3]-u[(i+2)%3]*v[(i+1)%3])**2 for i in range(3))
def cmd(a,b):return struct.pack('>II',a,b)
def emittris(verts,triangles):
 dl=bytearray()
 for tri in triangles:
  if area(tri)<1e-7:continue
  base=len(verts);verts.extend([local(p) for p in tri])
  dl+=cmd(0x04200030,0x0e000000+base*16)+cmd(0xb1000002,0x00000010)
 return dl

def material(snapshot):return b''.join(cmd(a,b) for a,b in snapshot)
new91=bytearray(D[:-8]); nv91=list(V); clipped=0
for off,k,ids,snapshot in selected:
 w0,w1=struct.unpack_from('>II',new91,off)
 struct.pack_into('>II',new91,off,w0&~(15<<(k*4)),w1&~(255<<(k*8)))
 polys=cut([world(V[i]) for i in ids]);tris=[]
 for p in polys:
  tris.extend([[p[0],p[i],p[i+1]] for i in range(1,len(p)-1)])
 clipped+=len([t for t in tris if area(t)>1e-7])
 new91+=material(snapshot)+emittris(nv91,tris)
new91+=cmd(0xb8000000,0)
# Room 93 uses the same origin (so raw GE coordinates remain small signed shorts).
# Material states and colors/UV scale come directly from room 91.
nv93=[];dl93=bytearray()
wallstate=next(s for o,k,ids,s in selected if min(ids)>=35)
floors=material_states[next(t for t in material_states if 70 in t)]
ceil=material_states[next(t for t in material_states if set(t)<=set(range(66,70)))]
lights=material_states[next(t for t in material_states if 86 in t)]
def vert(x,y,z,s=0,t=0,color=(135,135,132,255)):
 return [x,y,z,0,s,t,*color]
def tri(a,b,c,n):
 u=[b[i]-a[i] for i in range(3)];v=[c[i]-a[i] for i in range(3)]
 cr=[u[(i+1)%3]*v[(i+2)%3]-u[(i+2)%3]*v[(i+1)%3] for i in range(3)]
 return [a,c,b] if sum(cr[i]*n[i] for i in range(3))<0 else [a,b,c]
def quad(p,n):return [tri(p[0],p[1],p[2],n),tri(p[0],p[2],p[3],n)]
def xe(z):return -1994+(z+614)*7/114
# Floor fan, with graded edges/center like stock 91. East edge follows the real seam.
poly=[(-2128,-621),(xe(-621),-621),(xe(-593),-593),(xe(-557),-557),(xe(-519),-519),(xe(-492),-492),(-2128,-492)]
center=(-2060,-556);ts=[]
for a,b in zip(poly,poly[1:]+poly[:1]):
 p=[vert(center[0],0,center[1],(center[0]+2128)*76,(center[1]+621)*76,(255,255,255,255))]
 p += [vert(x,0,z,(x+2128)*76,(z+621)*76,(160,160,160,255)) for x,z in (a,b)]
 ts.append(tri(*p,(0,1,0)))
dl93+=material(floors)+emittris(nv93,ts)
# Ceiling, identical dark vertex shade (68) and texture to original cave ceiling.
ts=[]
for a,b in zip(poly,poly[1:]+poly[:1]):
 p=[vert(center[0],119,center[1],0,0,(68,68,68,255))]
 p += [vert(x,119,z,(x-center[0])*45,(z-center[1])*45,(68,68,68,255)) for x,z in (a,b)]
 ts.append(tri(*p,(0,-1,0)))
dl93+=material(ceil)+emittris(nv93,ts)
# West, south, north and sloped east walls. East aperture is open on both sides.
ts=[]
segments=[((-2128,-621),(-2128,-492),(1,0,0)),
          ((-2128,-621),(xe(-621),-621),(0,0,1)),
          ((-2128,-492),(-2109,-492),(0,0,-1)),
          ((-2109,-492),(-2035,-492),(0,0,-1)),
          ((-2035,-492),(xe(-492),-492),(0,0,-1))]
for z0,z1 in zip([-621,-593,-557,-519],[-593,-557,-519,-492]):
 segments.append(((xe(z0),z0),(xe(z1),z1),(-1,0,0)))
for a,b,n in segments:
 # Top midpoint brightness like the stock wall's 232; bottom 84, upper ends 75.
 for y0,y1 in [(0,113),(113,119)]:
  if n==(-1,0,0) and y0==0 and a[1]>=-593 and b[1]<=-519:continue
  if n==(0,0,-1) and a[0]==-2109 and b[0]==-2035 and y0==0:continue
  p=[]
  for (x,z),y in [(a,y0),(b,y0),(b,y1),(a,y1)]:
   c=round(84+(145*max(0,1-abs(z+556)/65))*y/119)
   p.append(vert(x,y,z,(z+621)*27 if a[0]==b[0] or n[0] else (x+2128)*27,y*17.4,(c,c,c,255)))
  ts+=quad(p,n)
dl93+=material(wallstate)+emittris(nv93,ts)
# Clone the two ceiling light quads exactly, moved into the new room.
ts=[]
for ids in original_tris:
 if set(ids)<=set(range(82,90)):
  p=[world(V[i]) for i in ids]
  for v in p:v[0]-=133;v[2]-=5
  ts.append(p)
dl93+=material(lights)+emittris(nv93,ts)+cmd(0xb8000000,0)

# Room 93's actual north face is exactly Z=-492 (flat, no adaptation).
# Armory shares that face; only the common 74x113 opening is removed.
nv94=[];dl94=bytearray()
poly94=[(-2128,-492),(-2109,-492),(-2035,-492),(-2016,-492),(-2016,-354),(-2128,-354)]
c94=(-2072,-423)
for y,normal,state,color in [(0,(0,1,0),floors,(160,160,160,255)),(119,(0,-1,0),ceil,(68,68,68,255))]:
 ts=[]
 for a,b in zip(poly94,poly94[1:]+poly94[:1]):
  vs=[vert(x,y,z,(x+2128)*45,(z+492)*45,color) for x,z in [c94,a,b]]
  if y==0:
   for v in vs:v[4]=round((v[0]+2128)*76);v[5]=round((v[2]+492)*76)
   vs[0][6:]=[255,255,255,255]
  ts.append(tri(*vs,normal))
 dl94+=material(state)+emittris(nv94,ts)
ts=[]
for a,b,n in [((-2128,-492),(-2128,-354),(1,0,0)),((-2016,-354),(-2016,-492),(-1,0,0)),((-2128,-354),(-2016,-354),(0,0,-1)),((-2128,-492),(-2109,-492),(0,0,1)),((-2109,-492),(-2035,-492),(0,0,1)),((-2035,-492),(-2016,-492),(0,0,1))]:
 for y0,y1 in [(0,113),(113,119)]:
  if a[0]==-2109 and b[0]==-2035 and y0==0:continue
  vs=[]
  for (x,z),y in [(a,y0),(b,y0),(b,y1),(a,y1)]:
   c=round(84+145*max(0,1-abs(z+423)/69)*y/119)
   vs.append(vert(x,y,z,(z+492)*27 if n[0] else (x+2128)*27,y*17.4,(c,c,c,255)))
  ts+=quad(vs,n)
dl94+=material(wallstate)+emittris(nv94,ts)
ts=[]
for ids in original_tris:
 if set(ids)<=set(range(82,90)):
  vs=[world(V[i]) for i in ids]
  for v in vs:v[0]-=145;v[2]+=128
  ts.append(vs)
dl94+=material(lights)+emittris(nv94,ts)+cmd(0xb8000000,0)

def arr(name,b):
 return 'static const u8 '+name+'[] = {\n'+''.join('    '+','.join(f'0x{x:02x}' for x in b[i:i+16])+',\n' for i in range(0,len(b),16))+'};\n'
def vbytes(vs):return b''.join(struct.pack('>hhhHhh4B',*v) for v in vs)
OUT.write_text('/* Generated by port/tools/control_v2/generate.py. Do not edit. */\n'+arr('kCp91Vtx',vbytes(nv91))+arr('kCp91Dl',new91)+arr('kCp93Vtx',vbytes(nv93))+arr('kCp93Dl',dl93)+arr('kCp94Vtx',vbytes(nv94))+arr('kCp94Dl',dl94))
meta={'version':'control_v2','room91_removed_west_triangles':len(selected),'replacement_triangles':clipped,'room91_vertices':len(nv91),'room93_vertices':len(nv93),'room91_dl_bytes':len(new91),'room93_dl_bytes':len(dl93),'portal':[[xe(-593),113,-593],[xe(-519),113,-519],[xe(-519),0,-519],[xe(-593),0,-593]],'room94_aabb':[[-2128,-2016],[0,119],[-492,-354]],'room94_vertices':len(nv94),'portal149':[[-2035,113,-492],[-2109,113,-492],[-2109,0,-492],[-2035,0,-492]],'inputs':{f.name:hashlib.sha256(f.read_bytes()).hexdigest() for f in (HERE.parent/'control_v1').glob('*.bin')}}
(HERE/'geometry.json').write_text(json.dumps(meta,indent=2)+'\n');print(json.dumps(meta,indent=2))
