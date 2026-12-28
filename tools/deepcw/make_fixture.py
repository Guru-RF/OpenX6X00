#!/usr/bin/env python3
"""What ONNX Runtime makes of DeepCW's narrow model, for tools/deepcw's test of src/deepcw/deepcw_model.c.

  python3 tools/deepcw/make_fixture.py <deepcw-engine>/model_narrow.onnx tools/deepcw/fixture.bin

Three runs: keyed CW in noise as the model is given it (the three bins of an 800 Hz tone at 3200 Hz, 256 samples a
frame every 48, each value log(1 + magnitude / noise level)), 4 s and 12 s of it, and 3 s of random values. The file:
the number of runs, then for each the frames, their 3 values each, and ONNX Runtime's log probabilities (42 for each
second frame), float32. Needs the numpy and onnxruntime Python packages; the test itself needs neither.

SPDX-License-Identifier: LGPL-2.1-or-later
Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
"""
import math
import struct
import sys

import numpy as np
import onnxruntime as ort

RATE, FFT, HOP, BIN = 3200, 256, 48, 64         # bin 64 is 800 Hz
MORSE = {"C": "-.-.", "Q": "--.-", "D": "-..", "E": ".", "O": "---", "N": "-.", "6": "-....", "U": "..-", "R": ".-.",
         "K": "-.-", "5": ".....", "T": "-"}


def keyed(text, wpm, seconds, snr, rng):
    dit, key = int(1.2 / wpm * RATE), []
    for word in text.split():
        for ch in word:
            for el in MORSE[ch]:
                key += [1.0] * (dit if el == "." else 3 * dit) + [0.0] * dit
            key += [0.0] * 2 * dit
        key += [0.0] * 4 * dit
    key = np.resize(np.array(key, dtype=np.float32), int(seconds * RATE))
    t = np.arange(len(key)) / RATE
    return key * np.sin(2 * math.pi * 800 * t) * snr + rng.normal(0, 1, len(key))


def spectrogram(audio):
    audio = np.pad(audio, (FFT // 2, FFT // 2), mode="reflect")
    window = np.hanning(FFT + 1)[:-1]
    frames = 1 + (len(audio) - FFT) // HOP
    spec = np.empty((frames, 3), dtype=np.float32)
    for i in range(frames):
        spec[i] = np.abs(np.fft.rfft(audio[i * HOP:i * HOP + FFT] * window)[BIN - 1:BIN + 2])
    flat = np.sort(spec.reshape(-1))
    noise = max(flat[math.floor(0.9 * (len(flat) - 1))] / math.sqrt(-2 * math.log(0.1)), flat[-1] * 1e-3, 1e-5)
    return np.log1p(spec / np.float32(noise)).astype(np.float32)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__.split("\n\n")[1])
    rng = np.random.default_rng(1)
    session = ort.InferenceSession(sys.argv[1], providers=["CPUExecutionProvider"])
    runs = [spectrogram(keyed("CQ DE ON6URE K", 22, 4.0, 0.5, rng)),
            spectrogram(keyed("CQ CQ DE ON6URE ON6URE K 5NN TU", 28, 12.0, 0.25, rng))[:800],
            (rng.random((200, 3)) * 4).astype(np.float32)]
    with open(sys.argv[2], "wb") as f:
        f.write(struct.pack("<I", len(runs)))
        for spec in runs:
            out = session.run(None, {"spectrogram": spec[None, None]})[0][0]
            f.write(struct.pack("<I", len(spec)) + spec.astype("<f4").tobytes() + out.astype("<f4").tobytes())
            print(len(spec), "frames ->", out.shape)


if __name__ == "__main__":
    main()
