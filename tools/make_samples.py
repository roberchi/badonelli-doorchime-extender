#!/usr/bin/env python3
"""Builds the test recordings in data/samples/ from the real intercom ringtone.

Every file is mono, 16-bit, 16 kHz (the sample rate of the device). The name tells what the
detector must do:
  ring_*    contains the ringtone: a ring must be detected
  noring_*  does not contain it: no ring may be detected

The random generator is seeded, so running the script again gives the same files.
Usage: python3 tools/make_samples.py
"""
import pathlib
import wave

import numpy as np
from scipy import signal

FS = 16000
ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "data" / "samples"
rng = np.random.default_rng(20261229)


# ---------------------------------------------------------------- helpers
def load_original():
    with wave.open(str(ROOT / "data" / "intercom_ringtone.wav")) as w:
        x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(float) / 32768
        rate = w.getframerate()
    return signal.resample_poly(x, FS, rate)      # 48 kHz -> 16 kHz


def rms(x):
    return float(np.sqrt(np.mean(np.square(x)))) + 1e-12


def white(n):
    return rng.normal(0, 1, n)


def pink(n):
    spectrum = np.fft.rfft(white(n))
    f = np.fft.rfftfreq(n, 1 / FS)
    f[0] = f[1]
    return np.fft.irfft(spectrum / np.sqrt(f), n)


def speech_like(n):
    """Babble-like sound: a buzzing voice shaped by moving vowel formants and syllables."""
    vowels = [(730, 1090, 2440), (270, 2290, 3010), (300, 870, 2240), (530, 1840, 2480), (660, 1720, 2410)]
    out = np.zeros(n)
    hop, win = 1600, 3200                         # 100 ms hop, 200 ms Hann window
    f0, phase = 140.0, 0.0
    for start in range(0, n - win, hop):
        f0 = float(np.clip(f0 + rng.normal(0, 8), 90, 220))
        t = np.arange(win)
        ph = phase + 2 * np.pi * f0 * t / FS
        phase = float(ph[hop - 1] % (2 * np.pi))
        source = (ph / (2 * np.pi)) % 1 * 2 - 1   # sawtooth: rich in harmonics
        seg = np.zeros(win)
        for fc in vowels[rng.integers(len(vowels))]:
            b, a = signal.iirpeak(fc, 8, FS)
            seg += signal.lfilter(b, a, source)
        out[start:start + win] += seg * np.hanning(win) * rng.uniform(0.3, 1.0)
    return out


def music(n):
    """Random notes with harmonics, 250-500 ms each."""
    out = np.zeros(n)
    pos = 0
    scale = [220, 247, 277, 330, 370, 440, 494, 554, 659, 740, 880]
    while pos < n:
        length = int(rng.uniform(0.25, 0.5) * FS)
        f = scale[rng.integers(len(scale))]
        t = np.arange(length) / FS
        note = sum(np.sin(2 * np.pi * f * k * t) / k for k in range(1, 5)) * np.exp(-4 * t)
        end = min(n, pos + length)
        out[pos:end] += note[:end - pos]
        pos += length
    return out


def tv(n):
    return 0.5 * speech_like(n) / rms(speech_like(n)) + 0.3 * music(n) / rms(music(n)) + 0.4 * pink(n) / rms(pink(n))


def tone(freq, seconds):
    t = np.arange(int(seconds * FS)) / FS
    return np.sin(2 * np.pi * freq * t)


def alternate(f1, f2, step_ms, seconds):
    n = int(step_ms * FS / 1000)
    parts, i = [], 0
    while sum(len(p) for p in parts) < seconds * FS:
        parts.append(tone(f1 if i % 2 == 0 else f2, n / FS))
        i += 1
    return np.concatenate(parts)[: int(seconds * FS)]


def silence(seconds):
    return np.zeros(int(seconds * FS))


def mix(ring, background, snr_db, before=1.0, after=1.0):
    """Ring placed after `before` seconds of the background, at the given signal-to-noise ratio."""
    n = int((before + after) * FS) + len(ring)
    bg = background(n)
    bg = bg / rms(bg) * rms(ring) * 10 ** (-snr_db / 20)
    start = int(before * FS)
    out = bg.copy()
    out[start:start + len(ring)] += ring
    return out


def save(name, x, normalise=True):
    peak = np.max(np.abs(x))
    if normalise and peak > 0.95:                 # keep the ratios, only avoid clipping
        x = x * 0.95 / peak
    path = OUT / (name + ".wav")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(FS)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
    print(f"{name:40s} {len(x) / FS:5.1f} s")


# ---------------------------------------------------------------- recordings
def main():
    OUT.mkdir(parents=True, exist_ok=True)
    ring = load_original()
    ring = ring[: int(2.2 * FS)]
    padded = np.concatenate([silence(1.0), ring, silence(1.0)])

    # --- must be recognised
    save("ring_original", padded)
    save("ring_quiet_40db", padded * 0.01, normalise=False)
    save("ring_white_noise_10db", mix(ring, white, 10))
    save("ring_white_noise_0db", mix(ring, white, 0))
    save("ring_pink_noise_0db", mix(ring, pink, 0))
    save("ring_hard_clipping", np.clip(padded * 10, -1, 1) * 0.9, normalise=False)
    save("ring_soft_distortion", np.tanh(padded * 5) * 0.9, normalise=False)
    b, a = signal.butter(2, [400, 4000], "bandpass", fs=FS)       # a small cheap speaker
    save("ring_small_speaker", np.clip(signal.lfilter(b, a, padded) * 3, -1, 1) * 0.9, normalise=False)
    t = np.arange(len(padded)) / FS
    hum = 0.08 * np.sin(2 * np.pi * 50 * t) + 0.05 * np.sin(2 * np.pi * 100 * t) + 0.05
    save("ring_hum_and_offset", padded + hum)
    save("ring_with_speech_5db", mix(ring, speech_like, 5))
    save("ring_with_music_5db", mix(ring, music, 5))
    save("ring_with_tv_5db", mix(ring, tv, 5))
    save("ring_with_appliance_beep", mix(ring, lambda n: tone(1000, n / FS) + 0.5 * tone(2000, n / FS), 5))
    # A room with an echo of 0.4 s (RT60). drr = direct sound compared with the echo, in dB.
    for name, drr in (("ring_in_reverberant_room", -6), ("ring_in_very_reverberant_room", -12)):
        n = int(0.4 * FS)
        tail = rng.normal(0, 1, n) * np.exp(-np.arange(n) / (0.4 / 6.9 * FS))
        tail /= np.sqrt(np.sum(tail ** 2))
        tail[0] += 10 ** (drr / 20)
        wet = signal.fftconvolve(padded, tail)[: len(padded)]
        save(name, wet / rms(wet) * rms(padded))
    save("ring_long_tv_background_3db", mix(ring, tv, 3, before=5, after=3))

    # --- must not be recognised
    level = rms(ring)
    save("noring_silence_with_noise_floor", white(8 * FS) * 0.0003)
    save("noring_white_noise_loud", white(8 * FS) / 1 * level * 1.5)
    save("noring_pink_noise_loud", pink(8 * FS) / rms(pink(8 * FS)) * level * 1.5)
    save("noring_speech", speech_like(8 * FS) / rms(speech_like(8 * FS)) * level * 1.5)
    save("noring_music", music(8 * FS) / rms(music(8 * FS)) * level * 1.5)
    save("noring_tv", tv(10 * FS) / rms(tv(10 * FS)) * level * 1.5)
    save("noring_steady_600hz", tone(600, 4) * 0.5 + tone(3000, 4) * 0.2)
    save("noring_steady_1200hz", tone(1200, 4) * 0.5 + tone(2400, 4) * 0.2)
    slow = alternate(600, 1200, 500, 4) * 0.5 + alternate(3000, 2400, 500, 4) * 0.2
    save("noring_same_tones_too_slow_500ms", slow)
    fast = alternate(600, 1200, 30, 4) * 0.5 + alternate(3000, 2400, 30, 4) * 0.2
    save("noring_same_tones_too_fast_30ms", fast)
    save("noring_ring_cut_after_0_3s", np.concatenate([silence(1.0), ring[: int(0.3 * FS)], silence(1.0)]))
    slam = white(FS) * np.exp(-np.arange(FS) / (0.03 * FS)) + 2 * tone(60, 1) * np.exp(-np.arange(FS) / (0.05 * FS))
    save("noring_door_slam", np.concatenate([silence(1.0), slam / np.max(np.abs(slam)) * 0.9, silence(1.0)]))
    chirp = signal.chirp(np.arange(3 * FS) / FS, 300, 3, 4000, method="logarithmic")
    save("noring_frequency_sweep", chirp * 0.5)
    save("noring_other_two_tone_doorbell", alternate(880, 660, 100, 4) * 0.5)
    save("noring_other_ding_dong", np.concatenate([tone(659, 0.6) * np.exp(-np.arange(int(0.6 * FS)) / (0.3 * FS)),
                                                  tone(523, 0.8) * np.exp(-np.arange(int(0.8 * FS)) / (0.4 * FS))]) * 0.6)


if __name__ == "__main__":
    main()
