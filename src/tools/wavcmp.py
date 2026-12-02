#!/usr/bin/env python3
"""Compare two 16-bit stereo WAVs of the same render (the voice model vs the float reference of ft2-clone):
one gain by least squares (the levels differ by design), then correlation and SNR per second and overall.
usage: wavcmp.py ref.wav test.wav [skip_seconds]"""
import sys, wave
import numpy as np

def load(p):
    w = wave.open(p)
    return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float64).reshape(-1, 2)

a, b = load(sys.argv[1]), load(sys.argv[2])
n = min(len(a), len(b)); a, b = a[:n], b[:n]
skip = int(float(sys.argv[3]) * 48000) if len(sys.argv) > 3 else 0
a, b = a[skip:], b[skip:]
g = (a * b).sum() / max((b * b).sum(), 1e-9)
e = a - g * b
snr = 10 * np.log10((a * a).sum() / max((e * e).sum(), 1e-9))
corr = np.corrcoef(a.ravel(), b.ravel())[0, 1]
print(f"{n / 48000:.2f} s  gain {g:.3f}  corr {corr:.5f}  SNR {snr:.1f} dB  (ref peak {np.abs(a).max():.0f})")
worst = []
for s in range(0, len(a) - 48000 + 1, 48000):
    x, y = a[s:s + 48000], g * b[s:s + 48000]
    p = (x * x).sum()
    if p < 1e3: continue
    worst.append((10 * np.log10(p / max(((x - y) ** 2).sum(), 1e-9)), (s + skip) / 48000))
worst.sort()
print("worst seconds (SNR dB @ s):", ", ".join(f"{v:.1f}@{t:.0f}" for v, t in worst[:5]))
