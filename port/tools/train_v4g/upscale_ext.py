#!/usr/bin/env python3
"""v4g: faithful 4x upscales of the ROM train-exterior textures (Scale4x = AdvMAME2x twice,
tile-wrapping edges). Output only uses colours/alpha values of the ROM texel grid: same motif,
palette and layout. Writes Data/Textures/Train/t<alias>.bmp for alias 0xE00+k (32-bit BGRA, upright)."""
import glob, sys, struct, numpy as np
from PIL import Image
IDS = [5, 6, 228, 299, 824, 848, 861, 862, 863, 864, 865, 1261, 1268, 1384, 1426, 1430, 1431, 1438]
ORIG = '/workspace/ge/orig'; OUT = sys.argv[1]

def scale2x(a):  # a: HxWx4 uint8, wrap edges (textures tile)
    P = a.view(np.uint32)[..., 0]
    B = np.roll(P, 1, 0); H = np.roll(P, -1, 0); D = np.roll(P, 1, 1); F = np.roll(P, -1, 1)
    c = (B != H) & (D != F)
    e0 = np.where(c & (D == B), D, P); e1 = np.where(c & (B == F), F, P)
    e2 = np.where(c & (D == H), D, P); e3 = np.where(c & (H == F), F, P)
    h, w = P.shape; o = np.empty((h * 2, w * 2), np.uint32)
    o[0::2, 0::2] = e0; o[0::2, 1::2] = e1; o[1::2, 0::2] = e2; o[1::2, 1::2] = e3
    return o.view(np.uint8).reshape(h * 2, w * 2, 4)

def bmp32(path, a):
    h, w, _ = a.shape; bgra = a[::-1][..., [2, 1, 0, 3]].tobytes()
    hdr = b'BM' + struct.pack('<IHHI', 54 + len(bgra), 0, 0, 54)
    dib = struct.pack('<IiiHHIIiiII', 40, w, h, 1, 32, 0, len(bgra), 3780, 3780, 0, 0)
    open(path, 'wb').write(hdr + dib + bgra)

for k, n in enumerate(IDS):
    a = np.ascontiguousarray(np.array(Image.open(glob.glob('%s/t%05d_*.png' % (ORIG, n))[0]).convert('RGBA')))
    u = scale2x(scale2x(a))
    assert set(map(tuple, u.reshape(-1, 4))) <= set(map(tuple, a.reshape(-1, 4)))   # palette kept
    bmp32('%s/t%05d.bmp' % (OUT, 0xE00 + k), u)
    Image.fromarray(u).save('%s/prev_%04d_rom%d.png' % (OUT, 0xE00 + k, n))
    print('alias %d (0x%X) <- ROM %d %dx%d -> %dx%d' % (0xE00 + k, 0xE00 + k, n, a.shape[1], a.shape[0], u.shape[1], u.shape[0]))
