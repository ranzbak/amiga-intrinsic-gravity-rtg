#!/usr/bin/env python3
"""cmpplayer.py OWN.raw OPENMPT.raw: the own player must play the module as libopenmpt does: the same loudness, twice a row, both with
   a tick of 705 samples (libopenmpt rounds 705.88). Left and right summed: libopenmpt pans less."""
import sys
import numpy as np
a, b = (np.fromfile(f, '<i2').reshape(-1, 2).mean(1) for f in sys.argv[1:3])
k = np.ones(8)/8; a, b = np.convolve(a, k, 'same'), np.convolve(b, k, 'same'); h = 705*3; n = min(len(a), len(b))//h
u, v = (np.sqrt((x[:n*h].reshape(-1, h)**2).mean(1))+20 for x in (a, b)); worst = 1
for i in range(0, 148*32, 128):                 # a pattern
    x, y = np.log(u[i:i+128]), np.log(v[i:i+128]); q = np.corrcoef(x, y)[0, 1] if x.std() > .1 else 1; d = 8.686*(x-y).mean(); worst = min(worst, q)
    if q < .9: print(f'pattern {i//128}: match {q:.3f}, {d:+.1f} dB')
print(f'worst match {worst:.3f}'); sys.exit(int(worst < .9))
