#!/usr/bin/env python3
"""Genera sonidos placeholder (procedurales) para Nexus: pisadas, viento, lluvia, nieve.
No requiere assets externos; todo se sintetiza con ruido filtrado.
"""
import numpy as np
import wave
import struct
import os

SR = 44100
OUT = os.path.join(os.path.dirname(__file__), "..", "assets", "audio")
os.makedirs(OUT, exist_ok=True)


def write_wav(path, samples):
    samples = np.clip(samples, -1.0, 1.0)
    pcm = (samples * 32767).astype(np.int16)
    with wave.open(path, "w") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    print("wrote", path, len(samples) / SR, "s")


def lowpass(x, cutoff_hz):
    # one-pole IIR lowpass
    rc = 1.0 / (2 * np.pi * cutoff_hz)
    dt = 1.0 / SR
    alpha = dt / (rc + dt)
    y = np.zeros_like(x)
    acc = 0.0
    for i in range(len(x)):
        acc = acc + alpha * (x[i] - acc)
        y[i] = acc
    return y


def highpass(x, cutoff_hz):
    rc = 1.0 / (2 * np.pi * cutoff_hz)
    dt = 1.0 / SR
    alpha = rc / (rc + dt)
    y = np.zeros_like(x)
    prev_x = 0.0
    prev_y = 0.0
    for i in range(len(x)):
        y[i] = alpha * (prev_y + x[i] - prev_x)
        prev_x = x[i]
        prev_y = y[i]
    return y


def envelope(n, attack, release):
    env = np.ones(n)
    a = int(attack * SR)
    r = int(release * SR)
    if a > 0:
        env[:a] = np.linspace(0, 1, a)
    if r > 0:
        env[-r:] = np.linspace(1, 0, r)
    return env


def footstep_grass():
    dur = 0.18
    n = int(dur * SR)
    noise = np.random.uniform(-1, 1, n)
    body = lowpass(noise, 700)
    crackle = highpass(np.random.uniform(-1, 1, n), 2500) * 0.3
    sig = (body * 0.8 + crackle) * envelope(n, 0.005, 0.15)
    write_wav(os.path.join(OUT, "footstep_grass.wav"), sig * 0.6)


def footstep_sidewalk():
    dur = 0.12
    n = int(dur * SR)
    noise = np.random.uniform(-1, 1, n)
    click = highpass(noise, 1800)
    click = lowpass(click, 6000)
    sig = click * envelope(n, 0.002, 0.1)
    write_wav(os.path.join(OUT, "footstep_sidewalk.wav"), sig * 0.5)


def footstep_asphalt():
    dur = 0.14
    n = int(dur * SR)
    noise = np.random.uniform(-1, 1, n)
    scrape = highpass(noise, 900)
    scrape = lowpass(scrape, 3500)
    sig = scrape * envelope(n, 0.003, 0.12)
    write_wav(os.path.join(OUT, "footstep_asphalt.wav"), sig * 0.55)


def wind_loop():
    dur = 6.0
    n = int(dur * SR)
    noise = np.random.uniform(-1, 1, n)
    wind = lowpass(noise, 400)
    # slow amplitude modulation (gusts)
    t = np.linspace(0, dur, n)
    gust = 0.5 + 0.5 * np.sin(2 * np.pi * 0.15 * t) * np.sin(2 * np.pi * 0.07 * t + 1.0)
    sig = wind * (0.4 + 0.6 * gust)
    # fade endpoints so loop doesn't click
    fade = int(0.05 * SR)
    sig[:fade] *= np.linspace(0, 1, fade)
    sig[-fade:] *= np.linspace(1, 0, fade)
    write_wav(os.path.join(OUT, "wind_loop.wav"), sig * 0.5)


def rain_loop():
    dur = 6.0
    n = int(dur * SR)
    noise = np.random.uniform(-1, 1, n)
    hiss = highpass(noise, 2000)
    body = lowpass(np.random.uniform(-1, 1, n), 5000)
    sig = hiss * 0.6 + body * 0.4
    fade = int(0.05 * SR)
    sig[:fade] *= np.linspace(0, 1, fade)
    sig[-fade:] *= np.linspace(1, 0, fade)
    write_wav(os.path.join(OUT, "rain_loop.wav"), sig * 0.45)


def snow_loop():
    dur = 6.0
    n = int(dur * SR)
    noise = np.random.uniform(-1, 1, n)
    muffled = lowpass(noise, 250)
    t = np.linspace(0, dur, n)
    drift = 0.6 + 0.4 * np.sin(2 * np.pi * 0.08 * t)
    sig = muffled * drift
    fade = int(0.05 * SR)
    sig[:fade] *= np.linspace(0, 1, fade)
    sig[-fade:] *= np.linspace(1, 0, fade)
    write_wav(os.path.join(OUT, "snow_loop.wav"), sig * 0.25)


if __name__ == "__main__":
    np.random.seed(7)
    footstep_grass()
    footstep_sidewalk()
    footstep_asphalt()
    wind_loop()
    rain_loop()
    snow_loop()
