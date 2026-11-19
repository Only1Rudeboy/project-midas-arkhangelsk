"""control_v14: every Control room's BG triangles straight from the unmodified ROM BG
(bg_arec_all_p.bin as extracted by control_v13/extract_rom.py). Authored units
(vertex + room origin), the same frame as pads and room 93's generated data.
Primary (opaque) and secondary (translucent) display lists are both returned."""
import struct, zlib
def _ptr(v): return v & 0xffffff if v else 0
def _blob(D, off):
    assert D[off:off+2] == b'\x11\x72', hex(off)
    return zlib.decompress(D[off+2:], -15)
def _dl(dl, V, org, out, room, layer):
    cache = [None]*32
    for o in range(0, len(dl), 8):
        w0, w1 = struct.unpack_from('>II', dl, o); op = w0 >> 24
        if op == 0x04:
            n = ((w0 >> 20) & 15) + 1; idx = (w0 >> 16) & 15; base = (w1 & 0xffffff)//16
            cache[idx:idx+n] = range(base, base+n)
        elif op == 0xb1:
            for k in range(4):
                a, b, c = (w1 >> (k*8+4)) & 15, (w1 >> (k*8)) & 15, (w0 >> (k*4)) & 15
                if a == b == c == 0: continue
                out.append((room, layer, [W(V[cache[i]], org) for i in (a, b, c)]))
        elif op == 0xbf:
            a, b, c = ((w1 >> 16) & 0xff)//10, ((w1 >> 8) & 0xff)//10, (w1 & 0xff)//10
            out.append((room, layer, [W(V[cache[i]], org) for i in (a, b, c)]))
        elif op == 0xb8: return
        elif op == 0x06: raise SystemExit('romrooms: unexpected G_DL in room %d' % room)
    raise SystemExit('romrooms: room %d DL without G_ENDDL' % room)
def W(v, org): return (v[0] + org[0], v[1] + org[1], v[2] + org[2])
def load(bgpath):
    D = open(bgpath, 'rb').read()
    hdr = struct.unpack_from('>5I', D, 0)
    rt = _ptr(hdr[1]); rooms = {}; tris = []
    r = 1
    while True:
        p, pri, sec, x, y, z = struct.unpack_from('>3I3f', D, rt + 24*r)
        if p == 0: break
        org = (x, y, z)
        if D[_ptr(p):_ptr(p)+2] != b'\x11\x72':      # stock room 92: no geometry (points at padding)
            rooms[r] = dict(origin=org, nvtx=0, empty=True); r += 1; continue
        VB = _blob(D, _ptr(p))
        V = [struct.unpack_from('>hhhHhh4B', VB, i) for i in range(0, len(VB) - 15, 16)]
        rooms[r] = dict(origin=org, nvtx=len(V))
        _dl(_blob(D, _ptr(pri)), V, org, tris, r, 'pri')
        if sec: _dl(_blob(D, _ptr(sec)), V, org, tris, r, 'sec')
        r += 1
    return rooms, tris
def portals(bgpath):
    """[(room_a, room_b, [points])] from the ROM portal table (authored units)."""
    D = open(bgpath, 'rb').read()
    pt = _ptr(struct.unpack_from('>5I', D, 0)[2]); out = []; i = 0
    while True:
        ptr, a, b, _ = struct.unpack_from('>IBBH', D, pt + 8*i)
        if ptr == 0: break
        o = _ptr(ptr); n = D[o]
        pts = [struct.unpack_from('>3f', D, o + 4 + 12*k) for k in range(n)]
        out.append((a, b, pts)); i += 1
    return out
if __name__ == '__main__':
    import sys
    R, T = load(sys.argv[1]); P = portals(sys.argv[1])
    print(len(R), 'rooms', len(T), 'tris', len(P), 'portals')
