#!/usr/bin/env python3
"""Madero Express audio: every sound is synthesised here (numpy only, no samples, no copyrighted tune). Deterministic (fixed seeds).
Output: assets/audio/madero/*.wav, mono 22.05 kHz 16-bit PCM. Loops are built with circular (FFT) noise or whole-period modulation so they wrap seamlessly.
The theme is an ORIGINAL relaxed milonga-style piece in D minor (2/4, habanera bass, bandoneon-like lead, guitar-like plucks).
Usage: python3 tools/madero/audio/gen_audio.py [outdir]"""
import sys, os, wave
import numpy as np

SR = 22050
PEAK = 0.85

def rng(seed): return np.random.default_rng(seed)
def tt(sec): return np.arange(int(round(sec * SR))) / SR
def norm(x, peak=PEAK):
    m = float(np.max(np.abs(x))) if len(x) else 0.0
    return x * (peak / m) if m > 1e-9 else x
def fade(x, a=0.004, b=0.01):
    x = x.copy(); na = max(1, int(a * SR)); nb = max(1, int(b * SR))
    x[:na] *= np.linspace(0, 1, na); x[-nb:] *= np.linspace(1, 0, nb); return x
def write(path, x):
    x = np.clip(x, -1.0, 1.0); d = (x * 32767.0).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(d.tobytes())
def spectral_noise(n, shape, seed):
    """circular coloured noise: white noise multiplied by shape(freq_hz) in the frequency domain (seamless when looped)"""
    r = rng(seed); X = np.fft.rfft(r.standard_normal(n)); f = np.fft.rfftfreq(n, 1.0 / SR)
    y = np.fft.irfft(X * shape(f), n); return y / (np.std(y) + 1e-9)
def lp(f, fc, order=2): return 1.0 / (1.0 + (f / fc) ** (2 * order)) ** 0.5
def hp(f, fc, order=2): return ((f / fc) ** (2 * order) / (1.0 + (f / fc) ** (2 * order))) ** 0.5
def bp(f, lo, hi): return lp(f, hi) * hp(f, lo)
def lfo(n, periods, phase=0.0): return np.sin(2 * np.pi * (np.arange(n) / n * periods + phase))

# ---------------------------------------------------------------- ambience loops (whole-number periods => seamless)
def lapping(sec=8.0):
    n = int(sec * SR); base = spectral_noise(n, lambda f: bp(f, 120, 900), 11)
    swell = 0.55 + 0.3 * lfo(n, 2) + 0.15 * lfo(n, 5, .3)                   # slow wave sets
    slap = spectral_noise(n, lambda f: bp(f, 1200, 3800), 12) * np.clip(lfo(n, 11, .1), 0, 1) ** 6 * 0.35
    return norm(base * swell + slap, 0.6)
def wind(sec=10.0):
    n = int(sec * SR); body = spectral_noise(n, lambda f: bp(f, 90, 700), 21)
    gust = 0.45 + 0.35 * lfo(n, 2, .2) + 0.2 * lfo(n, 7, .6)
    whistle = spectral_noise(n, lambda f: bp(f, 700, 1100), 22) * (0.25 + 0.25 * lfo(n, 3, .4))
    return norm(body * gust + whistle * 0.5, 0.6)
def rain(sec=8.0):
    n = int(sec * SR); hiss = spectral_noise(n, lambda f: bp(f, 1500, 9000), 31)
    low = spectral_noise(n, lambda f: bp(f, 200, 900), 32) * 0.35
    r = rng(33); drops = np.zeros(n); idx = r.integers(0, n, size=int(sec * 140))
    drops[idx] = r.uniform(0.3, 1.0, size=len(idx)); d = np.exp(-np.arange(300) / 40.0) * np.sin(2 * np.pi * 3200 * np.arange(300) / SR)
    drops = np.fft.irfft(np.fft.rfft(drops) * np.fft.rfft(d, n), n) * 1.5          # circular convolution
    return norm(hiss * (0.8 + 0.1 * lfo(n, 4)) + low + drops * 0.5, 0.6)
def traffic(sec=12.0):
    n = int(sec * SR); rumble = spectral_noise(n, lambda f: lp(f, 220, 3), 41)
    mid = spectral_noise(n, lambda f: bp(f, 300, 1400), 42)
    swell = np.zeros(n); r = rng(43)
    for k in range(5):                                                             # passing vehicles: smooth bumps (circular)
        c = r.uniform(0, n); w = r.uniform(0.6, 1.4) * SR; x = (np.arange(n) - c + n / 2) % n - n / 2
        swell += np.exp(-(x / w) ** 2) * r.uniform(0.4, 1.0)
    return norm(rumble * (0.55 + 0.1 * lfo(n, 3)) + mid * swell * 0.4, 0.55)

# ---------------------------------------------------------------- one shots
def gull(seed, calls=3, f0=1900.0):
    r = rng(seed); out = np.zeros(int(1.9 * SR)); t0 = 0.0
    for c in range(calls):
        d = r.uniform(0.28, 0.42); t = tt(d); fm = f0 * r.uniform(0.9, 1.1)
        f = fm * (1.15 - 0.55 * (t / d) ** 0.8) + 40 * np.sin(2 * np.pi * 28 * t)        # falling cry with a rough wobble
        ph = 2 * np.pi * np.cumsum(f) / SR
        sig = sum(np.sin(h * ph) / h ** 1.2 for h in range(1, 7)) * (0.7 + 0.3 * np.sin(2 * np.pi * 55 * t))
        env = np.sin(np.pi * np.clip(t / d, 0, 1)) ** 0.6; sig = sig * env * (1.0 - 0.12 * c)
        i = int(t0 * SR); out[i:i + len(sig)] += sig[:len(out) - i]; t0 += d + r.uniform(0.12, 0.25)
    return fade(norm(out, 0.8), 0.01, 0.05)
def step(kind, seed):
    r = rng(seed); n = int(0.16 * SR); t = np.arange(n) / SR; nz = r.standard_normal(n)
    if kind == 'brick':
        F = np.fft.rfft(nz); f = np.fft.rfftfreq(n, 1 / SR); y = np.fft.irfft(F * bp(f, 500, 3500), n) * np.exp(-t / 0.018)
        y += 0.6 * np.sin(2 * np.pi * (140 + r.uniform(-15, 15)) * t) * np.exp(-t / 0.03)
    elif kind == 'wood':
        y = np.sin(2 * np.pi * (210 + r.uniform(-20, 20)) * t) * np.exp(-t / 0.04) + 0.5 * np.sin(2 * np.pi * 430 * t) * np.exp(-t / 0.025)
        F = np.fft.rfft(nz); f = np.fft.rfftfreq(n, 1 / SR); y += 0.35 * np.fft.irfft(F * bp(f, 800, 2500), n) * np.exp(-t / 0.01)
    else:
        F = np.fft.rfft(nz); f = np.fft.rfftfreq(n, 1 / SR); y = np.fft.irfft(F * bp(f, 1500, 6500), n) * (np.sin(np.pi * np.clip(t / 0.12, 0, 1)) ** 2) * np.exp(-t / 0.05)
    return fade(norm(y, 0.7), 0.002, 0.02)
def bell_strike(f0, sec, amp=1.0):
    t = tt(sec); y = np.zeros(len(t))
    for ratio, a, dec in [(1.0, 1.0, 2.6), (2.0, 0.6, 2.0), (2.4, 0.5, 1.7), (3.0, 0.35, 1.4), (4.2, 0.25, 1.1), (5.4, 0.15, 0.9)]:
        y += a * np.sin(2 * np.pi * f0 * ratio * t) * np.exp(-t * dec)
    return y * amp * (1 - np.exp(-t * 900))
def bridge_bell():
    out = np.zeros(int(5.0 * SR))
    for k in range(5):
        s = bell_strike(660.0, 1.6); i = int(k * 0.9 * SR); out[i:i + len(s)] += s[:len(out) - i]
    return fade(norm(out, 0.8), 0.002, 0.05)
def bridge_horn():
    sec = 2.4; t = tt(sec); y = np.zeros(len(t))
    for f0, a in [(98.0, 1.0), (123.5, 0.8)]:
        ph = 2 * np.pi * f0 * t * (1 + 0.002 * np.sin(2 * np.pi * 4 * t))
        y += a * sum(np.sin(h * ph) / h ** 0.9 for h in range(1, 10))
    env = np.clip(t / 0.25, 0, 1) * np.clip((sec - t) / 0.5, 0, 1); return fade(norm(y * env, 0.8), 0.01, 0.1)
def chime(freqs, step_t, note=0.5, amp=0.7):
    out = np.zeros(int((step_t * len(freqs) + note + 0.2) * SR))
    for k, f in enumerate(freqs):
        t = tt(note); s = (np.sin(2 * np.pi * f * t) + 0.35 * np.sin(2 * np.pi * 2 * f * t) + 0.12 * np.sin(2 * np.pi * 3 * f * t)) * np.exp(-t * 6.0) * (1 - np.exp(-t * 600))
        i = int(k * step_t * SR); out[i:i + len(s)] += s
    return fade(norm(out, amp), 0.002, 0.05)
def buzzer():
    sec = 0.7; t = tt(sec); f = 140 - 40 * t / sec; ph = 2 * np.pi * np.cumsum(f) / SR
    y = np.sign(np.sin(ph)) * 0.5 + 0.5 * np.sin(ph * 2) + 0.3 * np.sin(2 * np.pi * 3 * t) * np.sin(ph)
    env = np.clip(t / 0.01, 0, 1) * np.clip((sec - t) / 0.15, 0, 1); return fade(norm(y * env, 0.7), 0.002, 0.05)
def click():
    t = tt(0.05); y = np.sin(2 * np.pi * 1800 * t) * np.exp(-t / 0.006) + 0.4 * rng(5).standard_normal(len(t)) * np.exp(-t / 0.003)
    return fade(norm(y, 0.6), 0.0005, 0.01)

# ---------------------------------------------------------------- theme: original milonga-style loop (D minor, 2/4, 104 bpm, 32 bars)
BPM = 104.0; S16 = 60.0 / BPM / 4.0; BAR16 = 8
def mtof(m): return 440.0 * 2.0 ** ((m - 69) / 12.0)
def pluck(m, dur, amp=1.0, bright=1.0):
    f = mtof(m); t = tt(dur); y = np.zeros(len(t))
    for h in range(1, 12):
        if f * h > 8000: break
        y += np.sin(2 * np.pi * f * h * t + h) * np.exp(-t * (3.0 + 2.2 * h * bright)) / h ** 1.3
    return y * amp * (1 - np.exp(-t * 700))
def bando(m, dur, amp=1.0, seed=0):
    f = mtof(m); t = tt(dur + 0.12); n = len(t); y = np.zeros(n); r = rng(seed)
    vib = 1.0 + 0.004 * np.sin(2 * np.pi * 5.3 * t) * np.clip(t / 0.25, 0, 1)
    for det in (-0.0017, 0.0017):
        ph = 2 * np.pi * np.cumsum(f * (1 + det) * vib) / SR
        for h in range(1, 9): y += np.sin(h * ph) * (1.0 / h ** 1.05) * (1.0 if h % 2 else 0.8)
    y += 0.03 * np.fft.irfft(np.fft.rfft(r.standard_normal(n)) * bp(np.fft.rfftfreq(n, 1 / SR), 800, 3000), n)
    env = np.clip(t / 0.045, 0, 1) * np.clip((dur + 0.12 - t) / 0.1, 0, 1) * (0.85 + 0.15 * np.exp(-t * 6)); return y * env * amp * 0.35
def kick(amp=1.0):
    t = tt(0.22); return np.sin(2 * np.pi * np.cumsum(55 + 70 * np.exp(-t * 40)) / SR) * np.exp(-t * 14) * amp
def tick(seed, amp=1.0):
    t = tt(0.05); n = len(t); y = np.fft.irfft(np.fft.rfft(rng(seed).standard_normal(n)) * bp(np.fft.rfftfreq(n, 1 / SR), 3000, 8000), n)
    return y * np.exp(-t * 90) * amp
CH = {'Dm': (50, [57, 62, 65, 69]), 'Gm': (43, [55, 58, 62, 67]), 'A': (45, [57, 61, 64, 67]), 'F': (41, [53, 57, 60, 65]), 'C': (48, [55, 60, 64, 67])}  # (bass root, chord tones)
PROG = ['Dm', 'Dm', 'Gm', 'Dm', 'A', 'Dm', 'A', 'Dm', 'F', 'F', 'C', 'C', 'Gm', 'Gm', 'A', 'A']
MEL_A = [[(0, 3, 69), (3, 1, 67), (4, 2, 65), (6, 2, 64)], [(0, 4, 62), (4, 2, 65), (6, 2, 69)], [(0, 3, 70), (3, 1, 69), (4, 2, 67), (6, 2, 65)], [(0, 4, 62), (4, 2, 62), (6, 2, 64)],
         [(0, 3, 73), (3, 1, 74), (4, 2, 76), (6, 2, 74)], [(0, 4, 73), (4, 2, 69), (6, 2, 67)], [(0, 2, 65), (2, 2, 64), (4, 2, 62), (6, 2, 64)], [(0, 6, 62)]]
MEL_B = [[(0, 3, 72), (3, 1, 69), (4, 2, 65), (6, 2, 69)], [(0, 4, 72), (4, 2, 74), (6, 2, 72)], [(0, 3, 76), (3, 1, 74), (4, 2, 72), (6, 2, 67)], [(0, 4, 67), (4, 4, 72)],
         [(0, 3, 70), (3, 1, 74), (4, 2, 72), (6, 2, 70)], [(0, 4, 69), (4, 2, 67), (6, 2, 70)], [(0, 2, 69), (2, 2, 73), (4, 2, 76), (6, 2, 74)], [(0, 6, 73)]]
def theme():
    bars = 32; N = int(bars * BAR16 * S16 * SR); tail = int(2.5 * SR); buf = np.zeros(N + tail)
    def put(sig, t_start, gain=1.0):
        i = int(t_start * SR); j = min(len(buf), i + len(sig)); buf[i:j] += sig[:j - i] * gain
    mel = MEL_A + MEL_B + MEL_A + MEL_B
    for b in range(bars):
        t0 = b * BAR16 * S16; root, tones = CH[PROG[b % 16]]
        for pos, m, g in [(0, root, 1.0), (3, root + 7, 0.7), (4, root, 0.85), (6, root + 7, 0.75)]:        # habanera / milonga bass
            put(pluck(m, 0.55, 0.55, 0.5), t0 + pos * S16, g)
        for pos in (2, 6):                                                                                  # offbeat guitar strum
            for k, m in enumerate(tones[1:]): put(pluck(m + 12, 0.35, 0.16, 1.2), t0 + pos * S16 + k * 0.012, 1.0)
        put(kick(0.35), t0, 1.0); put(kick(0.25), t0 + 4 * S16, 1.0)
        for pos in range(8):
            if pos % 2 == 1 or pos == 2 or pos == 6: put(tick(b * 8 + pos, 0.07 if pos % 2 else 0.05), t0 + pos * S16)
        for k, (p, d, m) in enumerate(mel[b]):
            put(bando(m, d * S16 * 0.95, 0.9, seed=b * 10 + k), t0 + p * S16)
            if b >= 16 and d >= 2:                                                                          # second pass: the lead gets a harmony line a third below (kept inside D harmonic minor)
                h = m - 3 if (m - 3) % 12 in (1, 2, 4, 5, 7, 9, 10) else m - 4
                put(bando(h, d * S16 * 0.95, 0.35, seed=b * 10 + k + 5), t0 + p * S16)
    out = buf[:N].copy(); out[:tail] += buf[N:]                                                             # wrap the tail so the loop point is seamless
    for dly, g in [(0.11, 0.22), (0.19, 0.14), (0.31, 0.08)]: out = out + g * np.roll(out, int(dly * SR))     # small room, circular
    return norm(out, 0.8)

def main(outdir):
    os.makedirs(outdir, exist_ok=True)
    files = {'amb_lapping': lapping(), 'amb_wind': wind(), 'amb_rain': rain(), 'amb_traffic': traffic(),
             'gull_a': gull(1, 3, 1900.0), 'gull_b': gull(2, 2, 2200.0), 'gull_c': gull(3, 4, 1700.0),
             'bridge_bell': bridge_bell(), 'bridge_horn': bridge_horn(),
             'pickup': chime([880.0, 1318.5], 0.09, 0.45, 0.7), 'success': chime([523.25, 659.25, 783.99, 1046.5], 0.11, 0.7, 0.75), 'fail': buzzer(), 'ui_click': click(),
             'theme_milonga': theme()}
    for kind in ('brick', 'wood', 'grass'):
        for v in (1, 2, 3): files['step_%s_%d' % (kind, v)] = step(kind, {'brick': 0, 'wood': 1, 'grass': 2}[kind] * 10 + v)
    total = 0
    for name, x in sorted(files.items()):
        p = os.path.join(outdir, name + '.wav'); write(p, x); total += os.path.getsize(p)
        print('%-16s %6.2f s  %8d bytes  peak %.3f' % (name, len(x) / SR, os.path.getsize(p), float(np.max(np.abs(x)))))
    print('total %.2f MB' % (total / 1e6))
if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'assets', 'audio', 'madero'))
