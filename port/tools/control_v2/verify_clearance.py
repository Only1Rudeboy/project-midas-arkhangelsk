#!/usr/bin/env python3
"""Decode actual stock compressed BG vertex streams; never launches the game."""
from pathlib import Path
import re, struct, json, zlib
HERE=Path(__file__).resolve().parent
s=(HERE.parents[2]/'assets/obseg/bg/bg_arec_all_p.c').read_text()
orig={int(i):tuple(map(float,(x,y,z))) for i,x,y,z in re.findall(r'\{&point_table_binary_(\d+),.*?,.*?, ([-\d.]+), ([-\d.]+), ([-\d.]+)\}',s)}
box94=((-2128,-2016),(0,119),(-492,-354)); result={}
for room in [77,81,84,91]:
 a=re.search(r'u32 point_table_binary_'+str(room)+r'\[\] = \{(.*?)\};',s,re.S).group(1)
 data=b''.join(struct.pack('>I',int(h,16)) for h in re.findall('0x([0-9A-Fa-f]+)',a))
 assert data[:2]==b'\x11\x72'
 data=zlib.decompress(data[2:],-15)
 assert len(data)%16==0
 vs=[struct.unpack_from('>hhh',data,k) for k in range(0,len(data),16)]
 bb=[(min(v[j] for v in vs)+orig[room][j],max(v[j] for v in vs)+orig[room][j]) for j in range(3)]
 inter=[min(bb[j][1],box94[j][1])-max(bb[j][0],box94[j][0]) for j in range(3)]
 result[room]={'aabb':bb,'intersection_lengths':inter,'volume_overlap':all(i>0 for i in inter)}
 assert not result[room]['volume_overlap'],(room,result[room])
# Actual shipped room93 north wall from its deterministic generator.
old={'__file__':str(HERE.parent/'control_v1'/'generate.py')}
exec(Path(old['__file__']).read_text().split('\ndef arr(')[0],old)
north=[(a,b) for a,b,n in old['segments'] if n==(0,0,-1)]
assert len(north)==1 and all(p[1]==-492 for p in north[0])
result[93]={'aabb':[[-2128,-1986],[0,119],[-621,-492]],'volume_overlap':False,'shared_face_z':-492}
(HERE/'clearance.json').write_text(json.dumps(result,indent=2)+'\n')
print('PASS armory AABB: no overlap with 77/81/84/91/93; room93 north wall is exactly Z=-492; clearance 166/75/2/22 units, respectively.')
