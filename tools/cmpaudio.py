#!/usr/bin/env python3
"""cmpaudio.py OWN.raw ORIGINAL.wav: the module against the soundtrack: for every 4 bars, the level in octaves, ours less theirs, in dB;
   and how alike the two are row by row (1 = the same rise and fall)."""
import sys, wave
import numpy as np
a = np.fromfile(sys.argv[1], '<i2').reshape(-1, 2).mean(1)/32768
w = wave.open(sys.argv[2]); b = np.frombuffer(w.readframes(w.getnframes()), '<i2').reshape(-1, 2).mean(1)/32768
E = [25, 60, 120, 250, 500, 1000, 2000, 4000, 9000]; ROW = 60/170/4
def rows(x, sr, off):
    n = 4096; out = []
    for r in range(151*16):
        i = int((r*ROW+off)*sr); s = x[i:i+int(ROW*sr)]; f = np.abs(np.fft.rfft(s*np.hanning(len(s)), n*2)/len(s))**2; fr = np.fft.rfftfreq(n*2, 1/sr)
        out.append([f[(fr >= lo) & (fr < hi)].sum() for lo, hi in zip(E, E[1:])])
    return np.array(out)
A, B = rows(a, 48000, 0), rows(b, 44100, .035)
A *= (B.sum()/A.sum())
print('bars     '+' '.join('%5d' % e for e in E[:-1])+'   alike')
for p in range(0, 144, 4):
    x, y = A[p*16:p*16+64]+1e-10, B[p*16:p*16+64]+1e-10
    d = 10*np.log10(x.sum(0)/y.sum(0)); part = 10*np.log10(y.sum(0)/y.sum())
    u, v = np.log(x+y.sum(0)*3e-4), np.log(y+y.sum(0)*3e-4); c = [np.corrcoef(u[:, k], v[:, k])[0, 1] for k in range(8)]
    print('%3d-%3d  ' % (p, p+3)+' '.join('%5.0f' % q if h > -45 else '    .' for q, h in zip(d, part))+'   '+' '.join('%4.2f' % q for q in c))
