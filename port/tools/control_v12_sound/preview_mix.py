#!/usr/bin/env python3
"""Offline preview of the v12 hatch/lift sound plan (mirrors cpSndPlan in
port_controlpatch.c; Bond close to the hatch, mono, no reverb): fan hum at
40 %, bolt clack at t30, hiss 30..234 (gain follows the leaf/ram speed),
motor 114..234 (gain + pitch follow the carriage speed). 60 Hz ticks.
usage: preview_mix.py ROM out.wav"""
import sys, wave, numpy as np
import sfx_extract as X
SEQ = [(0, 30), (30, 96), (48, 114), (114, 234)]
END = 234; OUT = 22050
def spd(t, ph):
    a, b = SEQ[ph]; u = (t - a) / (b - a)
    return 0.0 if u <= 0 or u >= 1 else 4 * u * (1 - u)
def plan(t):
    g = [0.0, 0.0, 0.0]; p = 0.45
    if 30 <= t < END:
        sp = max(spd(t, 1), spd(t, 2), spd(t, 3)); e = min(1, (t - 30 + 1) / 6, (END - t) / 12)
        g[1] = 0.55 * (0.30 + 0.70 * sp) * e
    if 114 <= t < END:
        sp = spd(t, 3); e = min(1, (END - t) / 8)
        g[2] = 0.45 * (0.45 + 0.55 * sp) * e; p = 0.45 + 0.25 * sp
    return g, p
def sample(d, ctl, rate, snds, gid):
    si = X.sound_info(ctl, snds[gid - 1]); pcm, lp = X.decode(d, ctl, si)
    km = si['km']; r = rate * 2 ** ((km[4] * 100 + (0 if km[3] & 0x20 else km[5]) + X.PITCH_SHIFT) / 1200)
    return pcm.astype(float) / 32768 * si['vol'] / 127, r, lp
def loop_render(x, r, lp, gains, pitches, n):
    out = np.zeros(n); pos = 0.0; s, e = (lp[0], lp[1]) if lp else (0, len(x))
    for i in range(n):
        t = i * 60 // OUT
        g = gains[min(t, len(gains) - 1)]
        if g <= 0: continue
        ip = int(pos); out[i] = x[ip] * g
        pos += r * pitches[min(t, len(pitches) - 1)] / OUT
        if pos >= e: pos = s + (pos - e)
    return out
def main():
    d, ctl, rate, snds = X.load(sys.argv[1])
    dur = (END + 60) / 60; n = int(dur * OUT); T = int(dur * 60) + 1
    hum = sample(d, ctl, rate, snds, 60); clack = sample(d, ctl, rate, snds, 222)
    hiss = sample(d, ctl, rate, snds, 193); mot = sample(d, ctl, rate, snds, 255)
    P = [plan(t) for t in range(T)]
    mix = loop_render(*hum, [0.40] * T, [1.0] * T, n)
    mix += loop_render(*hiss, [p[0][1] for p in P], [1.0] * T, n)
    mix += loop_render(*mot, [p[0][2] for p in P], [p[1] for p in P], n)
    cx, cr, _ = clack; st = int(30 / 60 * OUT); idx = (np.arange(int(len(cx) / cr * OUT)) * cr / OUT).astype(int)
    seg = cx[idx] * 0.85; mix[st:st + len(seg)] += seg[:n - st]
    mix = np.clip(mix / max(1.0, np.max(np.abs(mix))), -1, 1)
    w = wave.open(sys.argv[2], 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(OUT)
    w.writeframes((mix * 32767).astype('<i2').tobytes()); w.close()
    print('wrote', sys.argv[2], '%.2f s' % dur)
if __name__ == '__main__': main()
