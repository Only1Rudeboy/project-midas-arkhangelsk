"""Reads the ROM's sfx.ctl (SGI 'B1' bank, romseg 0x2EBDE0 + 0x5BC0) like
control_v12/v13's test (game id N = SGI sound N-1): envelope (decayTime -1 =
held loop), ADPCM length, key map. Used to choose and pin the generator sounds."""
import struct, sys
ROM = '/workspace/ge/rom.z64'
def be32(c, o): return struct.unpack_from('>I', c, o)[0]
def load(rom=ROM):
    d = open(rom, 'rb').read(); assert d[:4] == b'\x80\x37\x12\x40'
    c = d[0x2EBDE0:0x2EBDE0 + 0x5BC0]; assert c[:2] == b'B1'
    bank = be32(c, 4); rate = be32(c, bank + 4); inst = be32(c, bank + 12)
    cnt = struct.unpack_from('>h', c, inst + 14)[0]
    out = {}
    for i in range(cnt):
        so = be32(c, inst + 16 + 4*i); env, km, wt = be32(c, so), be32(c, so + 4), be32(c, so + 8)
        att, dec, rel = struct.unpack_from('>iii', c, env)
        vel_min, vel_max, key_min, key_max, key_base, detune = struct.unpack_from('>BBBBBb', c, km)
        out[i + 1] = dict(decay=dec, held=(dec == -1), attack=att, release=rel, adpcm_len=be32(c, wt + 4), type=c[wt + 8],
                          loop=be32(c, wt + 12), keybase=key_base, detune=detune, vol=c[so + 13], rate=rate)
    return out
if __name__ == '__main__':
    B = load()
    for gid in [int(x) for x in sys.argv[1:]] or [60, 67, 101, 102, 204, 216, 246, 255, 193]:
        print(gid, B[gid])
