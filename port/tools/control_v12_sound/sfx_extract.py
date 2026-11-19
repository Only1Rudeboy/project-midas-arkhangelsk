#!/usr/bin/env python3
"""control_v12 sound: decode SFX samples straight from the stock ROM's sfx bank
(sfx.ctl/sfx.tbl, SGI bank format 'B1', VADPCM) to WAV, plus a short analysis.

Read-only on the ROM. Index convention: the game's sndPlaySfx(bank, N) reads
ALInstrumentAlt.soundArray[N], whose array starts 4 bytes before the SGI
ALInstrument.soundArray (12-byte header instead of 16), so game id N =
SGI sound N-1 (id 0 = NOTHING).

usage: sfx_extract.py ROM OUTDIR id [id ...]     (ids decimal; 'all' = every id)
"""
import struct, sys, os, wave, math
import numpy as np

CTL_OFF, CTL_LEN, TBL_OFF = 0x2EBDE0, 0x5BC0, 0x2F19A0
PITCH_SHIFT = -0x1770  # snd.c DEFAULT_SETUP_PITCH_SHIFT (cents)

def be(fmt, b, o): return struct.unpack_from('>' + fmt, b, o)

def load(rom):
    d = open(rom, 'rb').read()
    if d[:4] != b'\x80\x37\x12\x40': raise SystemExit('not a big-endian z64 ROM')
    ctl = d[CTL_OFF:CTL_OFF + CTL_LEN]
    rev, nb = be('hh', ctl, 0)
    assert rev == 0x4231, hex(rev)
    bank = be('i', ctl, 4)[0]
    instc, flags, pad, rate, perc = be('hBBii', ctl, bank)
    inst = be('i', ctl, bank + 12)[0]
    nsnd = be('h', ctl, inst + 14)[0]
    snds = [be('i', ctl, inst + 16 + 4 * i)[0] for i in range(nsnd)]
    return d, ctl, rate, snds

def sound_info(ctl, so):
    env, km, wt, span, svol, fl = be('iiiBBB', ctl, so)
    att, dec, rel, avol, dvol = be('iiiBB', ctl, env)
    vmin, vmax, kmin, kmax, kbase, det = be('BBBBBb', ctl, km)
    base, ln, typ = be('iiB', ctl, wt)
    loop, book = be('ii', ctl, wt + 12)
    return dict(env=(att, dec, rel, avol, dvol), km=(vmin, vmax, kmin, kmax, kbase, det),
                base=base, len=ln, type=typ, loop=loop, book=book, vol=svol, pan=span)

def build_table(ctl, book):
    order, npred = be('ii', ctl, book)
    raw = be('%dh' % (order * npred * 8), ctl, book + 8)
    tab = np.zeros((npred, 8, order + 8), dtype=np.int64)
    for i in range(npred):
        for j in range(order):
            for k in range(8):
                tab[i][k][j] = raw[(i * order + j) * 8 + k]
        for k in range(1, 8):
            tab[i][k][order] = tab[i][k - 1][order - 1]
        tab[i][0][order] = 2048
        for k in range(1, 8):
            for j in range(k, 8):
                tab[i][j][k + order] = tab[i][j - k][order]
    return order, tab

def ip(n, v1, v2):
    out = int(sum(int(v1[i]) * int(v2[i]) for i in range(n)))
    return out // 2048  # floor, as aifc_decode inner_product

def vadpcm(data, order, tab):
    state = [0] * 16
    out = []
    for f in range(len(data) // 9):
        fr = data[f * 9:f * 9 + 9]
        scale = 1 << (fr[0] >> 4); p = fr[0] & 15
        ix = []
        for b in fr[1:]:
            for n in (b >> 4, b & 15):
                ix.append((n - 16 if n > 7 else n) * scale)
        for j in range(2):
            inv = [0] * (order + 8)
            for i in range(order): inv[i] = state[(16 if j == 0 else 8) - order + i]
            for i in range(8):
                ind = j * 8 + i
                inv[order + i] = ix[ind]
                v = ip(order + i, tab[p][i], inv) + ix[ind]
                v = max(-32768, min(32767, v))
                state[ind] = v
        out.extend(state)
    return np.array(out, dtype=np.int16)

def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v

def vadpcm_rsp(data, ctl, book):
    """exact port/src/audio_pc.c portAcmdAdpcm (aspMain): order-2 book,
    cross terms on the unclamped residuals, >>11, clamp16"""
    order, npred = be('ii', ctl, book)
    if order != 2: raise ValueError('book order %d (aspMain needs 2)' % order)
    bk = be('%dh' % (order * npred * 8), ctl, book + 8)
    out = [0] * 16
    for f in range(len(data) // 9):
        fr = data[f * 9:f * 9 + 9]
        shift = fr[0] >> 4; ti = fr[0] & 15
        t0 = bk[ti * 16:ti * 16 + 8]; t1 = bk[ti * 16 + 8:ti * 16 + 16]
        for h in range(2):
            p1, p2 = out[-1], out[-2]
            ins = []
            for b in fr[1 + h * 4:5 + h * 4]:
                for n in (b >> 4, b & 15):
                    n = n - 16 if n > 7 else n
                    ins.append(s16(n << shift))
            for j in range(8):
                acc = t0[j] * p2 + t1[j] * p1 + (ins[j] << 11)
                for k in range(j): acc += t1[j - k - 1] * ins[k]
                acc >>= 11
                out.append(max(-32768, min(32767, acc)))
    return np.array(out[16:], dtype=np.int16)

def decode(d, ctl, si):
    data = d[TBL_OFF + si['base']:TBL_OFF + si['base'] + si['len']]
    if si['type'] == 0:
        pcm = vadpcm_rsp(data, ctl, si['book'])
    else:
        pcm = np.frombuffer(data[:len(data) // 2 * 2], dtype='>i2').astype(np.int16)
    lp = None
    if si['loop']:
        s, e, c = be('IIi', ctl, si['loop'])
        lp = (s, e, c)
    return pcm, lp

def analyse(pcm, rate):
    x = pcm.astype(np.float64) / 32768.0
    if len(x) == 0: return {}
    rms = math.sqrt(float(np.mean(x * x))) + 1e-12
    n = min(len(x), 1 << int(math.log2(max(256, len(x)))))
    spec = np.abs(np.fft.rfft(x[:n] * np.hanning(n)))
    fr = np.fft.rfftfreq(n, 1.0 / rate)
    cen = float(np.sum(fr * spec) / (np.sum(spec) + 1e-12))
    flat = float(np.exp(np.mean(np.log(spec + 1e-9))) / (np.mean(spec) + 1e-9))
    # envelope: 10 ms RMS frames -> attack (to peak), share of frames above -20 dB of peak
    hop = max(1, rate // 100)
    env = np.array([math.sqrt(float(np.mean(x[i:i + hop] ** 2))) for i in range(0, len(x), hop)])
    pk = float(env.max()) + 1e-12
    return dict(dur=len(x) / rate, rms_db=20 * math.log10(rms), peak_db=20 * math.log10(float(np.max(np.abs(x))) + 1e-12),
                centroid=cen, flatness=flat, t_peak=float(np.argmax(env)) * hop / rate,
                sustain=float(np.mean(env > pk * 0.1)))

def main():
    rom, outd = sys.argv[1], sys.argv[2]
    d, ctl, rate, snds = load(rom)
    ids = range(1, len(snds) + 1) if sys.argv[3:] == ['all'] else [int(a) for a in sys.argv[3:]]
    os.makedirs(outd, exist_ok=True)
    print('bank rate %d Hz, %d sounds' % (rate, len(snds)))
    for gid in ids:
        si = sound_info(ctl, snds[gid - 1])
        pcm, lp = decode(d, ctl, si)
        kb, det = si['km'][4], si['km'][5]
        cents = kb * 100 + (0 if (si['km'][3] & 0x20) else det) + PITCH_SHIFT
        prate = int(round(rate * 2 ** (cents / 1200.0)))
        a = analyse(pcm, prate)
        loops = lp and lp[2] != 0
        nxt = si['km'][0] + ((si['km'][2] & 0xC0) * 4)
        sustain = si['env'][1] == -1
        fn = os.path.join(outd, 'sfx_%03d.wav' % gid)
        out = pcm
        if loops and lp[1] > lp[0]:   # play the loop 3 extra times so it can be judged
            out = np.concatenate([pcm[:lp[1]]] + [pcm[lp[0]:lp[1]]] * 3)
        w = wave.open(fn, 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(prate)
        w.writeframes(out.astype('<i2').tobytes()); w.close()
        print('id %3d  %-5s %6.2fs @%5d Hz  rms %6.1f dB  centroid %6.0f Hz  flat %.3f  tpeak %.2fs  sus %.2f  loop %s  envDecay %s  vol %d  next %d  -> %s' % (
            gid, 'adpcm' if si['type'] == 0 else 'raw', a.get('dur', 0), prate, a.get('rms_db', 0), a.get('centroid', 0),
            a.get('flatness', 0), a.get('t_peak', 0), a.get('sustain', 0), lp if lp else '-', 'HOLD' if sustain else si['env'][1], si['vol'], nxt, fn))

if __name__ == '__main__':
    main()
