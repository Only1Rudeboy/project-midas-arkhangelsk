#!/usr/bin/env python3
"""Offline mesh tests: no renderer, window or game process is launched."""
from pathlib import Path
import struct, math
import generate as g

def triangles(vtx,dl):
 cache=[None]*16;out=[];tex=None
 for off in range(0,len(dl),8):
  w0,w1=struct.unpack_from('>II',dl,off);op=w0>>24
  if op==4:
   n=((w0>>20)&15)+1;idx=(w0>>16)&15;base=(w1&0xffffff)//16
   assert base+n<=len(vtx)
   cache[idx:idx+n]=range(base,base+n)
  elif op==0xc0:tex=w1&0xfff
  elif op==0xb1:
   for k in range(4):
    a,b,c=(w1>>(k*8+4))&15,(w1>>(k*8))&15,(w0>>(k*4))&15
    if a==b==c==0:continue
    out.append((tex,[g.world(vtx[cache[i]]) for i in (a,b,c)]))
  elif op==0xb8:break
 return out

def key(t):return t[0],tuple(tuple(v) for v in t[1])
def sub(a,b):return [x-y for x,y in zip(a,b)]
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def cross(a,b):return [a[(i+1)%3]*b[(i+2)%3]-a[(i+2)%3]*b[(i+1)%3] for i in range(3)]
def hit(tri,origin,direction):
 a,b,c=[p[:3] for p in tri];ab=sub(b,a);ac=sub(c,a);q=cross(direction,ac);det=dot(ab,q)
 if abs(det)<1e-7:return False
 inv=1/det;v=sub(origin,a);u=dot(v,q)*inv
 if u < -1e-6 or u > 1.000001:return False
 r=cross(v,ab);w=dot(direction,r)*inv
 if w < -1e-6 or u+w > 1.000001:return False
 t=dot(ac,r)*inv
 return 0<t<1
old=triangles(g.V,g.D);new=triangles(g.nv91,g.new91);room=triangles(g.nv93,g.dl93)
removed=set(tuple(ids) for _,_,ids,_ in g.selected)
untouched=[]
# Compare triangle attributes rather than command order; all non-west triangles
# (including original door route and ceiling lights) must remain byte exact.
for ids in g.original_tris:
 if tuple(ids) not in removed:
  k=tuple(tuple(g.world(g.V[i])) for i in ids)
  assert any(tuple(tuple(v) for v in tri)==k for _,tri in new)
assert g.nv91[:98]==g.V
assert {tex for tex,_ in room}<={tex for tex,_ in old}
for y in [1,13,48,50,53,75,100,112]:
 for z in [-592,-590,-575,-557,-556,-535,-520]:
  assert not any(hit(t,[-1970,y,z],[-130,0,0]) for _,t in new+room),(y,z)
for z,y in [(-605,13),(-505,13),(-556,116)]:
 assert any(hit(t,[-1970,y,z],[-130,0,0]) for _,t in new),(y,z)
assert min(v[0] for v in g.nv93)+g.ORIGIN[0]==-2128
assert min(v[1] for v in g.nv93)+g.ORIGIN[1]==0
assert max(v[1] for v in g.nv93)+g.ORIGIN[1]==119
print('PASS mesh: all non-west stock triangles and first 98 vertices byte-identical; 56 aperture rays clear; surrounding wall/header rays closed; stock materials only; room93 0..119 high.')

# Baseline comparison without running the v1 generator's file-writing tail.
baseline={"__file__":str(Path(__file__).parents[1]/"control_v1"/"generate.py")}
exec((Path(baseline["__file__"]).read_text().split("\ndef arr(")[0]),baseline)
assert g.vbytes(g.nv91)==g.vbytes(baseline["nv91"])
assert g.new91==baseline["new91"],"room91 MUST remain identical to shipped v1"
old93=triangles(baseline["nv93"],baseline["dl93"])
nonnorth=lambda ts:[key((tex,t)) for tex,t in ts if not all(v[2]==-492 for v in t)]
assert nonnorth(old93)==nonnorth(room),"room93 geometry except north wall unchanged"
arm=triangles(g.nv94,g.dl94)
assert {tex for tex,_ in arm}<={tex for tex,_ in old}
for axis,expected in [(0,(-2128,-2016)),(1,(0,119)),(2,(-492,-354))]:
 vs=[v[axis]+g.ORIGIN[axis] for v in g.nv94]
 assert (min(vs),max(vs))==expected
# Shared face rays, including both directions and positions near the jambs.
for x in [-2108,-2100,-2072,-2040,-2036]:
 for y in [1,13,50,100,112]:
  assert not any(hit(t,[x,y,-515],[0,0,50]) for _,t in room+arm),(x,y)
  assert not any(hit(t,[x,y,-465],[0,0,-50]) for _,t in room+arm),(x,y)
for x,y in [(-2118,13),(-2025,13),(-2072,116)]:
 assert any(hit(t,[x,y,-515],[0,0,50]) for _,t in room),(x,y)
 assert any(hit(t,[x,y,-465],[0,0,-50]) for _,t in arm),(x,y)
print('PASS v2: room91 streams byte-identical to shipped v1; room93 unchanged except north face; armory AABB exact; 50 shared aperture rays clear; both jambs/header closed; stock textures only:',sorted({tex for tex,_ in arm}))
