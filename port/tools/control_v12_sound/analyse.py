#!/usr/bin/env python3
"""Deeper look at candidate samples: band energy shares, onsets, loop-region
character, fundamental (autocorrelation). usage: analyse.py ROM id..."""
import sys, math, numpy as np
import sfx_extract as X
d, ctl, rate, snds = X.load(sys.argv[1])
def bands(x, r):
    n = len(x); s = np.abs(np.fft.rfft(x * np.hanning(n))) ** 2; f = np.fft.rfftfreq(n, 1 / r)
    tot = s.sum() + 1e-12
    return [float(s[(f >= a) & (f < b)].sum() / tot) for a, b in ((0, 300), (300, 1000), (1000, 3000), (3000, 1e9))]
def f0(x, r):
    x = x - x.mean(); ac = np.correlate(x, x, 'full')[len(x) - 1:]; ac /= ac[0] + 1e-12
    lo, hi = int(r / 1000), int(r / 40)
    k = lo + int(np.argmax(ac[lo:hi])); return r / k, float(ac[k])
def onsets(x, r):
    hop = r // 200; e = np.array([np.sqrt(np.mean(x[i:i + hop] ** 2)) for i in range(0, len(x) - hop, hop)])
    de = np.diff(e); thr = max(0.02, e.max() * 0.25)
    return [round(i * hop / r, 3) for i in range(1, len(de)) if de[i] > thr * 0.5 and de[i - 1] <= thr * 0.5 and e[i + 1] > thr]
for a in sys.argv[2:]:
    g = int(a); si = X.sound_info(ctl, snds[g - 1]); pcm, lp = X.decode(d, ctl, si)
    km = si['km']; cents = km[4] * 100 + (0 if km[3] & 0x20 else km[5]) + X.PITCH_SHIFT
    r = int(round(rate * 2 ** (cents / 1200))); x = pcm.astype(float) / 32768
    seg = x[lp[0]:lp[1]] if lp and lp[2] != 0 else x
    fz, ac = f0(seg[:min(len(seg), 8192)], r)
    print('id %3d  bands<300/<1k/<3k/>3k %s  loopseg %.2fs rms %.1f dB  f0 %.0f Hz (ac %.2f)  onsets %s  loop-joint jump %.3f' % (
        g, ['%.2f' % b for b in bands(seg, r)], len(seg) / r, 20 * math.log10(np.sqrt(np.mean(seg ** 2)) + 1e-9), fz, ac,
        onsets(x, r)[:6], abs(x[lp[1] - 1] - x[lp[0]]) if lp and lp[2] != 0 else -1))
