#!/usr/bin/env python3
"""spectrogram + waveform strip per sample (preview aid). usage: spectro.py ROM out.png id..."""
import sys, math, numpy as np
from PIL import Image, ImageDraw
import sfx_extract as X
d, ctl, rate, snds = X.load(sys.argv[1])
ids = [int(a) for a in sys.argv[3:]]
W, H, WH = 600, 128, 48
img = Image.new('RGB', (W + 150, len(ids) * (H + WH + 8)), (0, 0, 0)); dr = ImageDraw.Draw(img)
for row, g in enumerate(ids):
    si = X.sound_info(ctl, snds[g - 1]); pcm, lp = X.decode(d, ctl, si)
    km = si['km']; r = rate * 2 ** ((km[4] * 100 + (0 if km[3] & 0x20 else km[5]) + X.PITCH_SHIFT) / 1200)
    x = pcm.astype(float) / 32768; y0 = row * (H + WH + 8)
    n = 256; hop = max(1, (len(x) - n) // W)
    for c in range(W):
        s = c * hop
        if s + n > len(x): break
        sp = 20 * np.log10(np.abs(np.fft.rfft(x[s:s + n] * np.hanning(n)))[:n // 2] + 1e-6)
        for k in range(H):
            v = int(max(0, min(255, (sp[int(k * (n // 2) / H)] + 60) * 4)))
            img.putpixel((c, y0 + H - 1 - k), (v, v // 2, 255 - v if v else 0))
        a = float(np.max(np.abs(x[s:s + hop]))) if hop else 0
        dr.line([(c, y0 + H + WH // 2 - a * WH / 2), (c, y0 + H + WH // 2 + a * WH / 2)], fill=(0, 255, 0))
    if lp and lp[2] != 0 and hop:
        for p in lp[:2]: dr.line([(p // hop, y0), (p // hop, y0 + H + WH)], fill=(255, 255, 0))
    dr.text((W + 5, y0 + 5), 'id %d' % g, fill=(255, 255, 255))
    dr.text((W + 5, y0 + 20), '%.2fs %d Hz' % (len(x) / r, r), fill=(255, 255, 255))
    dr.text((W + 5, y0 + 35), 'top %d Hz' % (r / 2), fill=(200, 200, 200))
img.save(sys.argv[2])
