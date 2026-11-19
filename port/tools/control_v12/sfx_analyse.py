#!/usr/bin/env python3
"""control_v12: pick room-93 sound effects from the ROM's own sound bank.

Reads the stock sfx.ctl/sfx.tbl straight out of the (read-only) ROM, decodes
the VADPCM samples of candidate SFX IDs (the same instArray[0]->soundArray[id]
lookup and keymap chain as snd.c sndPlaySfx), writes WAVs and spectrograms
and prints objective features: playback length, loop, attack/decay of the
RMS envelope, spectral centroid, spectral flatness (noise vs tone), the
strongest steady partial and the strongest amplitude-modulation rate.

usage: sfx_analyse.py <rom.z64> <outdir> [ID ...]
"""
import sys, struct, math, re, wave
from pathlib import Path
import numpy as np
ROOT = Path(__file__).resolve().parents[3]
CTL_OFF, CTL_LEN = 0x2EBDE0, 0x5BC0          # port/generated/romseg_list.h
TBL_OFF, TBL_LEN = 0x2F19A0, 0x0C2AB0
names = re.findall(r'"(\d+)_([A-Z0-9_]+)"', (ROOT/'src/bondconstants.h').read_text())
SFXNAME = {int(i): n for i, n in names}
SFXID = {n: i for i, n in SFXNAME.items()}

def u32(b, o): return struct.unpack_from('>I', b, o)[0]
def s16(b, o): return struct.unpack_from('>h', b, o)[0]
class Bank:
    def __init__(self, rom):
        self.ctl = rom[CTL_OFF:CTL_OFF+CTL_LEN]; self.tbl = rom[TBL_OFF:TBL_OFF+TBL_LEN]
        c = self.ctl
        assert struct.unpack_from('>hh', c, 0) == (0x4231, 1), 'not an ALBankFile'
        bank = u32(c, 4)
        self.instCount = s16(c, bank); self.rate = struct.unpack_from('>i', c, bank + 4)[0]
        inst = u32(c, bank + 12)
        self.soundCount = s16(c, inst + 14)
        self.sounds = [u32(c, inst + 16 + 4*i) for i in range(self.soundCount)]
    def sound(self, idx):
        c = self.ctl; o = self.sounds[idx]
        env, km, wt = u32(c, o), u32(c, o + 4), u32(c, o + 8)
        pan, vol, flags = c[o + 12], c[o + 13], c[o + 14]
        E = dict(attack=struct.unpack_from('>i', c, env)[0], decay=struct.unpack_from('>i', c, env + 4)[0],
                 release=struct.unpack_from('>i', c, env + 8)[0], attackVol=c[env + 12], decayVol=c[env + 13])
        K = dict(velMin=c[km], velMax=c[km + 1], keyMin=c[km + 2], keyMax=c[km + 3], keyBase=c[km + 4], detune=struct.unpack_from('>b', c, km + 5)[0])
        base, length, typ = u32(c, wt), u32(c, wt + 4), c[wt + 8]
        loop = book = None
        if typ == 0:
            lo, bo = u32(c, wt + 12), u32(c, wt + 16)
            if lo: loop = dict(start=u32(c, lo), end=u32(c, lo + 4), count=u32(c, lo + 8))
            order, npred = struct.unpack_from('>ii', c, bo)
            book = np.array(struct.unpack_from('>%dh' % (order*npred*8), c, bo + 8), float).reshape(npred, order, 8)
        return dict(index=idx, env=E, keymap=K, base=base, len=length, type=typ, loop=loop, book=book, pan=pan, vol=vol, flags=flags)
    def chain(self, sid):
        """the sounds sndPlaySfx starts for one SFX ID (keymap chain), each with its start delay"""
        out = []; idx = sid; t = 0.0
        while idx and idx < self.soundCount:
            s = self.sound(idx); s['delay_s'] = t; out.append(s)
            t += s['keymap']['velMax']*0.033
            idx = s['keymap']['velMin'] + ((s['keymap']['keyMin'] & 0xC0)*4)
            if len(out) > 8: break
        return out
    def decode(self, s):
        data = self.tbl[s['base']:s['base'] + s['len']]
        if s['type'] == 1:   # raw 16-bit
            return np.frombuffer(data[:len(data)//2*2], '>i2').astype(float)
        book = s['book']; order = book.shape[1]
        out = []; hist = [0.0]*8
        for f in range(0, len(data) - 8, 9):
            hdr = data[f]; scale = 1 << (hdr >> 4); pred = hdr & 15
            nib = []
            for b in data[f + 1:f + 9]:
                for v in (b >> 4, b & 15): nib.append((v - 16 if v >= 8 else v)*scale)
            for half in range(2):
                ins = nib[half*8:half*8 + 8]; outs = []
                for i in range(8):
                    acc = ins[i]*2048.0
                    for k in range(order): acc += book[pred][k][i]*hist[8 - order + k] if order <= 2 else 0
                    # libultra: acc = sum_k book[pred][k][i]*last[k] + sum_{j<i} book[pred][order-1][i-j-1]*ins[j]
                    for j in range(i): acc += book[pred][order - 1][i - j - 1]*ins[j]
                    v = max(-32768, min(32767, acc/2048.0)); outs.append(v)
                hist = outs[:]; out.extend(outs)
        return np.array(out)
def pitch(s):
    K = s['keymap']; cents = K['keyBase']*100 - 6000 + (0 if (K['keyMax'] & 0x20) else K['detune'])
    return 2.0**(cents/1200.0)
def features(x, rate):
    if len(x) < 64: return {}
    x = x/32768.0
    n = 512; hop = 256
    frames = [x[i:i + n]*np.hanning(n) for i in range(0, max(1, len(x) - n), hop)] or [np.pad(x, (0, n - len(x)))*np.hanning(n)]
    S = np.abs(np.fft.rfft(np.array(frames), axis=1)) + 1e-9
    f = np.fft.rfftfreq(n, 1/rate)
    rms = np.sqrt((np.array(frames)**2).mean(1))
    loud = rms > rms.max()*0.1
    cen = float((S[loud]*f).sum(1).sum()/S[loud].sum(1).sum())
    flat = float(np.mean(np.exp(np.log(S[loud]).mean(1))/S[loud].mean(1)))
    spec = S[loud].mean(0); spec[f < 40] = 0
    peak = float(f[int(np.argmax(spec))])
    # amplitude modulation: spectrum of the RMS envelope
    env = rms - rms.mean(); fr = rate/hop
    am = np.abs(np.fft.rfft(env*np.hanning(len(env)))) if len(env) > 8 else np.zeros(2)
    amf = np.fft.rfftfreq(len(env), 1/fr) if len(env) > 8 else np.zeros(2)
    am[amf < 2] = 0
    ai = int(np.argmax(am)) if len(am) > 1 else 0
    t_peak = float(np.argmax(rms)*hop/rate)
    above = np.where(rms > rms.max()*0.5)[0]
    return dict(dur=len(x)/rate, rms=float(np.sqrt((x**2).mean())), peak_t=t_peak,
                loud_span=float((above[-1] - above[0] + 1)*hop/rate) if len(above) else 0.0,
                centroid=cen, flatness=flat, peak_hz=peak, am_hz=float(amf[ai]) if ai else 0.0,
                am_depth=float(am[ai]/(np.abs(env).sum() + 1e-9)) if ai else 0.0)
def spectrogram(x, rate, path, title):
    from PIL import Image, ImageDraw
    n, hop = 512, 128
    x = x/32768.0
    fr = [x[i:i + n]*np.hanning(n) for i in range(0, max(1, len(x) - n), hop)] or [np.pad(x, (0, n - len(x)))]
    S = 20*np.log10(np.abs(np.fft.rfft(np.array(fr), axis=1)) + 1e-6)
    S = np.clip((S - S.max() + 70)/70, 0, 1).T[::-1]
    img = (np.stack([S**0.7, S**1.4, S**3], -1)*255).astype(np.uint8)
    im = Image.fromarray(img).resize((max(200, min(900, img.shape[1]*2)), 257))
    can = Image.new('RGB', (im.width, 300), (0, 0, 0)); can.paste(im, (0, 0))
    env = np.sqrt(np.array([np.mean(f**2) for f in fr])); env = env/(env.max() + 1e-9)
    d = ImageDraw.Draw(can)
    for i in range(1, len(env)):
        d.line([((i - 1)*can.width/len(env), 298 - env[i - 1]*38), (i*can.width/len(env), 298 - env[i]*38)], fill=(80, 255, 80))
    d.text((4, 4), title, fill=(255, 255, 255))
    can.save(path)
def wav(x, rate, path):
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(int(rate))
        w.writeframes(np.clip(x, -32768, 32767).astype('<i2').tobytes())
if __name__ == '__main__':
    rom = Path(sys.argv[1]).read_bytes(); out = Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
    B = Bank(rom)
    ids = [SFXID[a] if a in SFXID else int(a) for a in sys.argv[3:]] or list(range(1, B.soundCount))
    print('bank: %d instruments, sample rate %d, %d sounds' % (B.instCount, B.rate, B.soundCount))
    for sid in ids:
        ch = B.chain(sid)
        for k, s in enumerate(ch):
            x = B.decode(s); r = B.rate*pitch(s)
            F = features(x, r)
            lp = s['loop']; looped = s['env']['decay'] == -1
            name = '%03d_%s%s' % (sid, SFXNAME.get(sid, '?'), '' if k == 0 else '_part%d' % k)
            wav(x, r, out/(name + '.wav'))
            spectrogram(x, r, out/(name + '.png'), '%s  %.2fs  %s' % (name, F.get('dur', 0), 'LOOP' if looped else 'one-shot'))
            print('%-34s snd %3d %s %5.2fs rate %5.0f  loop=%s  rms %.3f  centroid %5.0f Hz  flatness %.2f  peak %5.0f Hz  AM %4.1f Hz (%.2f)  loud %.2fs  attack %.0fms' % (
                name, s['index'], 'LOOP' if looped else 'once', F.get('dur', 0), r,
                ('%d..%d x%d' % (lp['start'], lp['end'], lp['count'] if lp['count'] < 1 << 31 else -1)) if lp else '-',
                F.get('rms', 0), F.get('centroid', 0), F.get('flatness', 0), F.get('peak_hz', 0), F.get('am_hz', 0), F.get('am_depth', 0), F.get('loud_span', 0), F.get('peak_t', 0)*1000))
