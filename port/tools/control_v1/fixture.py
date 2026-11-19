"""Pack the stock stan C description as a native test image (not game data)."""
from pathlib import Path
import re, struct, sys
s=Path('assets/obseg/stan/Tbg_arec_all_p_stanZ.c').read_text()
b=bytearray(12);tiles=0
for m in re.finditer(r'StandTile tile_(\d+) = \{(.*?)\n\};',s,re.S):
 v=[int(x,0) for x in re.findall(r'-?0x[0-9a-fA-F]+|-?\d+',m[2])]
 ident,room,special,r,g,blue,n,c,d,e=v[:10]
 if not ident:break
 assert len(v)==10+n*4
 assert len(b)-12+0x80<=0xffff*8
 tile=struct.pack('<IHH',ident|(room<<24),special|(r<<4)|(g<<8)|(blue<<12),n|(c<<4)|(d<<8)|(e<<12))
 tile+=b''.join(struct.pack('<hhhH',*v[i:i+4]) for i in range(10,len(v),4))
 tile+=bytes(max(32,8+n*8)-len(tile));b+=tile;tiles+=1
b+=bytes(16)
assert tiles==2275
Path(sys.argv[1]).write_bytes(b)
print('stock stan fixture:',tiles,'tiles,',len(b),'bytes')
