#!/usr/bin/env python3
"""music/intrinsic.mod: hoffman's soundtrack of Intrinsic Gravity for four channels.
   mkmod.py SOUNDTRACK.wav (44100 Hz stereo).  170 BPM, a row is a 16th: 16 rows a bar, 4 bars a pattern.
   The instruments are cut from the soundtrack at places where they stand alone, or filtered out of it.
   Channels 1 and 2 (left and right) play the same: kick, snare, and the bass where neither sounds. 3 (right): the pads and
   melodies. 4 (left): the hats. The periods are ProTracker's with finetune -1; a row of the bass is 512 bytes, so 9xx starts at any row."""
import struct, sys, wave
import numpy as np
from scipy import fft as sfft
w = wave.open(sys.argv[1]); SR = w.getframerate(); assert SR == 44100 and w.getnchannels() == 2
m = np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1, 2).mean(1)/32768
ROW = 60/170/4*SR; OFF = .035*SR                # the first beat of the file is that late
PAL = 3546895
rng = np.random.default_rng(1)

SPEC = {}                                       # of the whole track, once
def band(x, lo, hi):
    """Hz, with slopes a fifth of the frequency wide"""
    n = sfft.next_fast_len(len(x)+SR, True); fr = np.fft.rfftfreq(n, 1/SR)
    if x is m and 0 not in SPEC: SPEC[0] = sfft.rfft(x, n)
    f = SPEC[0].copy() if x is m else sfft.rfft(x, n)
    if lo: f *= .5-.5*np.cos(np.pi*np.clip((fr/lo-.8)/.2, 0, 1))
    if hi: f *= .5+.5*np.cos(np.pi*np.clip((fr/hi-1)/.2, 0, 1))
    return sfft.irfft(f, n)[:len(x)]
def rows(x, a, b, per_row):
    """rows a to b, per_row samples each"""
    i = np.arange(int((b-a)*per_row))/per_row*ROW+a*ROW+OFF
    k = i.astype(int); t = i-k; k = np.clip(k, 1, len(x)-3)
    p, q, r, s = x[k-1], x[k], x[k+1], x[k+2]
    return q+.5*t*(r-p+t*(2*p-5*q+4*r-s+t*(3*(q-r)+s-p)))
def only(x, keep, n, ramp=60):
    """the rows of a loop where keep is 1, with short ramps; n samples a row"""
    g = np.asarray(keep, float)[np.minimum(np.arange(len(x))/n, len(keep)-1).astype(int)]; return x*np.convolve(np.r_[g[-ramp:], g, g[:ramp]], np.ones(ramp)/ramp, 'same')[ramp:-ramp]

INS = []; TOTAL = 0
def ins(name, x, per, gain=1., loop=0):
    """per: Paula's period; its volume keeps the level it had, times gain"""
    x = x[:len(x)//2*2].copy(); peak = np.abs(x).max(); v = 64*peak*gain*LEVEL
    if v > 64: print(f'{name}: volume {v:.0f}, the peaks rounded off'); k = 64/v; x = np.tanh(x/peak/k*1.0)*peak*k; peak = np.abs(x).max(); v = 64
    v = max(1, round(v))
    b = np.clip(np.round(x*126/peak+rng.uniform(-.4, .4, len(x))), -127, 127).astype(np.int8)
    if not loop: b[:2] = 0; b[-2:] = 0
    assert len(b) < 131072
    INS.append((name, b, v, len(b) if loop else 0, per)); return len(INS)

LEVEL = .7                                      # room for the hats
SIDE = 1.5                                      # what only one speaker plays
bar = 16
LOW, MID, KICK_, HIGH = 610, 407, 305, 152       # F#1, C#2, F#2, F#3
per_row = lambda per: PAL/per*ROW/SR             # samples
# ---- kick and snare
k = rows(band(m, 0, 1500), 18*bar, 18*bar+3, per_row(KICK_))
def ends(x, a, b): return x*np.minimum(1, np.arange(len(x))/a)*np.minimum(1, np.arange(len(x))[::-1]/b)      # up in a samples, down in b
KICK = ins('kick', ends(k, 12, 768), KICK_)
KICK2 = ins('kick, two rows', ends(k[:int(1.98*per_row(KICK_))], 12, 512), KICK_)       # where the bass follows
snare = band(m, 90, 9000); s = rows(snare, 27*bar+8, 27*bar+10, per_row(HIGH)); s *= np.minimum(1, np.arange(len(s))[::-1]/1200)*np.minimum(1, np.arange(len(s))/12)
SNARE = ins('snare', s, HIGH)
# ---- bass: under 300 Hz, eight bars, and its sweep. Only the rows that bass() plays, each stretch from and to nothing: a start or
#      a stop within a wave clicks
low = band(m, 25, 300)
STRETCH = [(3, 8), (12, 14)], [(0, 8), (10, 16)]        # the rows between the drums, in an even and an odd bar
def stretches(x):
    y = np.zeros(len(x))
    for b in range(len(x)//(512*bar)):
        for a, e in STRETCH[b & 1]: i, j = (b*bar+a)*512, (b*bar+e)*512; y[i:j] = ends(x[i:j], 24, 40)
    return y
BASS = ins('bass, eight bars', stretches(rows(low, 40*bar, 48*bar, 512)), LOW)
SWEEP = ins('bass, the sweep', stretches(rows(low, 46*bar, 48*bar, 512)), LOW)
# ---- hats, two bars each: where a kick sounds only what is over 1.5 kHz, at the snare nothing
nosnare = ([1]*8+[0]*2+[1]*6)*2
kicks = [1, 1, 1]+[0]*7+[1, 1, 0, 0, 1, 1]+[0]*16
def hats(name, b, lo, hi, drums, gain=1.):
    n = per_row(HIGH)
    f = band(m, lo, hi); x = rows(f, b*bar, (b+2)*bar, n)
    if not drums: k = 400; u = np.arange(k)/k; x[-k:] = x[-k:]*(1-u)+rows(f, b*bar-k/n, b*bar+1, n)[:k]*u    # the seam: into what comes before the start
    if drums:
        y = rows(band(m, 1500, hi), b*bar, (b+2)*bar, n)
        x = only(x, np.array(nosnare)*(1-np.array(kicks)), n)+only(y, np.array(nosnare)*np.array(kicks), n)
    return ins(name, x, HIGH, SIDE*gain, 1)
TICKS = hats('ticks', 2, 900, 9500, 0, 1.4)
HATS1 = hats('hats, still', 12, 2500, 9500, 0, 1.4)
HATS2 = hats('hats', 28, 330, 9500, 1)
HATS3 = hats('hats, open', 100, 1500, 9500, 1)
# ---- pads and melodies: what the drums and the bass leave
N = 2048; WIN = np.hanning(N+1)[:-1]
def stft(x): return np.array([np.fft.rfft(x[i:i+N]*WIN) for i in range(0, len(x)-N, N//4)])
def drums_of(bars):                             # the usual strength of each place in two bars
    a = [np.abs(stft(rows(m, b*bar, (b+2)*bar+2, ROW))) for b in bars]
    return np.median(a, 0)
def phrase(b, n, drums, hi=3600):
    x = rows(m, b*bar, (b+n)*bar+2, ROW)
    if drums is not None:
        out = np.zeros(len(x)); two = 2*bar*ROW
        X = stft(x)
        for k, f in enumerate(X):
            at = (k*N//4) % two; D = drums[min(int(round(at/(N//4))), len(drums)-1)]
            g = np.sqrt(np.clip(1-1.6*(D/(np.abs(f)+1e-9))**2, 0, 1)); out[k*N//4:k*N//4+N] += np.fft.irfft(f*g)*WIN/1.5
        x = out
    x = band(x, 170 if drums is not None else 60, hi); t = np.arange(int(n*bar*per_row(MID)))/per_row(MID)*ROW
    return np.interp(t, np.arange(len(x)), x)
D2 = drums_of([20, 22, 24, 26, 28]); D3 = drums_of([32, 34, 36, 40, 42, 44])
PH = {}
def band48(x):                                  # over 200 Hz, of a phrase
    f = np.fft.rfft(x, 2*len(x)); fr = np.fft.rfftfreq(2*len(x), MID/PAL); return np.fft.irfft(f*np.clip((fr-160)/80, 0, 1))[:len(x)]
def ph(b, n, drums=None, gain=1., kick=0):       # kick: one sounds with its first note, and stays out
    x = phrase(b, n, drums)
    if kick: j = 768*4; x[:j] = band48(x[:j*2])[:j]*np.linspace(1, 0, j)+x[:j]*np.linspace(0, 1, j)
    k = 192; x[:k] *= np.arange(k)/k; x[-k:] *= np.arange(k)[::-1]/k
    PH[b] = ins(f'phrase, bar {b}', x, MID, SIDE*gain)
def rest(b, a, e):                              # the phrase itself from its row a, a quiet one, to a stop at row e, the last half row to nothing
    _, x, v, _, _ = INS[PH[b]-1]; n = per_row(MID); x = x[int(a*n):][:int((e-a)*n)//2*2].astype(float)
    x = np.round(ends(x, 1, n/2)).astype(np.int8); x[:2] = 0
    INS.append(('its end', x, v, 0, MID)); return len(INS)
Q = 1.4                                         # where no drums play
ph(4, 4, gain=Q); ph(8, 7, gain=Q)
ph(48, 8, D3)
ph(80, 8, gain=Q, kick=1); ph(88, 8, gain=Q)
ph(96, 8, D3); ph(104, 8, D3)
END = rest(104, 110, 111.8)              # bar 111's last two rows: the next note is not to start
ph(128, 4, gain=Q, kick=1); ph(132, 4, gain=Q); ph(136, 4, gain=Q); ph(143, 6, gain=Q)

# ------------------------------------------------------------------ the song
BARS = 152
song = [[(0, 0, 0, 0)]*(BARS*bar) for _ in range(4)]
def put(ch, r, i, e=0, v=0): song[ch][r] = (INS[i-1][4], i, e, v)
def centre(r, i, e=0, v=0): put(0, r, i, e, v); put(1, r, i, e, v)
def vol(ch, r, v): a, i, _, _ = song[ch][r]; song[ch][r] = (a, i, 0xC, v)
def bass(b, r):                                 # from there on, until something else
    if b in (46, 47, 110, 111): centre(b*bar+r, SWEEP, 9, ((b & 1)*bar+r)*2)
    else: centre(b*bar+r, BASS, 9, ((b & 7)*bar+r)*2)
HASBASS = set(range(32, 78))-{63} | set(range(96, 127)); HASBASS |= {64}
for b in range(15, 129):
    r = b*bar
    if 81 <= b < 95: continue
    even = b % 2 == 0 and b not in (80, 128)
    if b in (80, 128): centre(r, KICK); continue
    if b == 95 or b in (63, 127): centre(r+8, SNARE); continue
    if b == 79: centre(r, KICK); centre(r+8, SNARE); centre(r+12, KICK); continue
    if even:
        centre(r, KICK); centre(r+8, SNARE); centre(r+10, KICK2 if b in HASBASS else KICK)
        if b != 78: centre(r+14, KICK2 if b+1 in HASBASS else KICK)
        if b in HASBASS:
            bass(b, 3); bass(b, 12)
    else:
        centre(r+8, SNARE)
        if b in HASBASS: bass(b, 0); bass(b, 10)
def silence(ch, b): song[ch][b*bar] = (0, 0, 0xC, 0)
for b in range(0, BARS, 4):
    h = TICKS if b < 8 else HATS1 if b < 12 else HATS1 if b < 16 else HATS2 if b < 80 else 0 if b < 96 else HATS3 if b < 128 else HATS1 if b < 144 else 0
    if h: put(3, b*bar, h)
put(3, 15*bar, HATS2, 9, 129)                   # from its second bar on
silence(3, 80); put(3, 95*bar, HATS2, 9, 129); silence(3, 144)
for at, src in [(4, 4), (8, 8), (48, 48), (56, 48), (64, 48), (72, 48), (80, 80), (88, 88), (96, 96), (104, 104), (112, 96), (120, 104), (128, 128), (132, 132), (136, 136), (140, 132), (143, 143)]: put(2, at*bar, PH[src])
put(2, 127*bar-2, END)
assert song[2][0] == (0, 0, 0, 0); song[2][0] = (0, 0, 0xF, 170)

pats, order = [], []
for p in range(BARS//4):
    d = b''.join(struct.pack('>HBB', (i & 0xF0) << 8 | a, (i & 15) << 4 | e, v) for r in range(p*64, p*64+64) for a, i, e, v in (song[ch][r] for ch in range(4)))
    if d not in pats: pats.append(d)
    order.append(pats.index(d))
o = bytearray(b'Intrinsic Gravity'.ljust(20, b'\0'))
# what a tracker shows first
CREDIT = ['', 'music: hoffman / Still', 'from the PC demo', 'Intrinsic Gravity 2014', 'CC-BY 2.5', '4 channels: Kloot 2026']
for i in range(31):
    if i < len(INS):
        name, b, v, ll, per = INS[i]
        o += name.encode()[:22].ljust(22, b'\0')+struct.pack('>HBBHH', len(b)//2, 15, v, 0, ll//2 if ll else 1)
    else: o += (CREDIT[i-len(INS)] if i-len(INS) < len(CREDIT) else '').encode().ljust(22, b'\0')+struct.pack('>HBBHH', 0, 0, 0, 0, 1)
o += bytes([len(order), 127])+bytes(order).ljust(128, b'\0')+b'M.K.'+b''.join(pats)
for _, b, *_ in INS: o += b.tobytes()
open('music/intrinsic.mod', 'wb').write(o)
for n, b, v, ll, per in INS: print(f'{n:22s} {len(b):7d} bytes, volume {v:2d}, period {per}')
print(len(o), 'bytes,', len(pats), 'patterns,', len(order), 'positions')
