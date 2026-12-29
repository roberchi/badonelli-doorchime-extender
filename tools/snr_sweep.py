#!/usr/bin/env python3
"""Measures how much background sound the detector tolerates.

For each kind of background (noise, speech, music, TV) the real ringtone is mixed in at several
signal-to-noise ratios, 10 random mixes each, and the firmware detector is run on them.
0 dB means the background is as loud as the ringtone; -6 dB means twice as loud.

Usage: python3 tools/snr_sweep.py        (needs g++, numpy and scipy)
"""
import pathlib
import re
import subprocess
import sys
import tempfile
import wave

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import make_samples as m  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
TRIALS = 10
SNRS = (5, 0, -3, -6, -9, -12)


def main():
    binary = pathlib.Path(tempfile.gettempdir()) / "intercom_detector_test"
    subprocess.run(["g++", "-O2", "-std=c++17", "-o", str(binary), str(ROOT / "test" / "detector_test.cpp")], check=True)
    ring = m.load_original()[: int(2.2 * m.FS)]
    backgrounds = (("white noise", m.white), ("pink noise", m.pink), ("speech", m.speech_like),
                   ("music", m.music), ("TV", m.tv))
    wav_path = pathlib.Path(tempfile.gettempdir()) / "ring_sweep.wav"
    print(f"{'background':12s}" + "".join(f"{snr:>+8d} dB" for snr in SNRS))
    for label, generator in backgrounds:
        cells = []
        for snr in SNRS:
            hits = 0
            for _ in range(TRIALS):
                x = m.mix(ring, generator, snr)
                peak = np.max(np.abs(x))
                x = x * 0.95 / peak if peak > 0.95 else x
                with wave.open(str(wav_path), "wb") as w:
                    w.setnchannels(1)
                    w.setsampwidth(2)
                    w.setframerate(m.FS)
                    w.writeframes((x * 32767).astype("<i2").tobytes())
                out = subprocess.run([str(binary), str(wav_path)], capture_output=True, text=True).stdout
                hits += bool(re.search(r"ring\s+\d+\.\d+ s", out))
            cells.append(f"{hits:>5d}/{TRIALS}  ")
        print(f"{label:12s}" + "".join(cells))


if __name__ == "__main__":
    main()
