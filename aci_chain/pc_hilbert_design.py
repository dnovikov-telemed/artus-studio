# pc_hilbert_design.py - design of the PC Hilbert FIR (TASK_artus_studio_pc_hilbert.md, 22.12.2026)
# Type III FIR, 63 taps (odd symmetry, even offsets from the centre are 0 -> 32 non-zero taps),
# band 0.05..0.45 of the sampling rate (2..18 MHz at 40 MHz), Parks-McClellan (scipy.signal.remez, type 'hilbert').
# Prints the 32 non-zero taps h[31 - (2k+1)] = -h[31 + 2k + 1] as the table for pc_hilbert.py and AciHilbert.cpp.
import numpy as np
from scipy.signal import remez, freqz

N = 63
h = remez(N, [0.05, 0.45], [1.0], type='hilbert', fs=1.0)
c = N // 2
assert np.allclose(h[c - np.arange(c + 1)], -h[c + np.arange(c + 1)], atol=1e-12)
print('max |even tap| before zeroing %.3e' % np.abs(h[c + np.arange(0, c + 1, 2)]).max())
h[c + np.arange(0, c + 1, 2)] = 0      # band symmetric about fs/4: even offsets are 0 in theory, remez leaves ~1e-6
h[c - np.arange(0, c + 1, 2)] = 0
w, H = freqz(h, worN=4096, fs=1.0)
band = (w >= 0.05) & (w <= 0.45)
mag = np.abs(H[band])
print('passband |H| min %.6f max %.6f ripple %.4f dB' % (mag.min(), mag.max(), 20 * np.log10(mag.max() / mag.min())))
# taps at offsets +1, +3, ..., +31 from the centre (h[c + m]); h[c - m] = -h[c + m]
tab = [h[c + m] for m in range(1, c + 1, 2)]
print('sum |h| = %.6f' % np.abs(h).sum())
print('HT_TAPS = [')
for i in range(0, len(tab), 4):
    print('    ' + ', '.join('%.9e' % v for v in tab[i:i + 4]) + ',')
print(']')
for m, v in zip(range(1, c + 1, 2), tab):
    pass
