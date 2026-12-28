# DeepCW on the radio

The neural reader of received CW, on the main screen and in the CW Console (docs/MANUAL.md, "CW decoder"), is e04's
[DeepCW](https://github.com/e04/deepcw-engine) (MIT, Copyright (c) 2026 e04), its narrow model: 199,331 weights,
three 12.5 Hz bins around the tone, a character's class every 30 ms.

- `rootfs/usr/share/x6100/deepcw/narrow.bin`: the weights of `model_narrow.onnx` (deepcw-engine a0ec8524,
  sha256 fc80c4baec72d756af1dbce9b70357a731b0b1a6b8306815bcfc61b6403c46e5; [web-deep-cw-decoder](https://github.com/e04/web-deep-cw-decoder) 90297025 ships the same
  file), written out by `export_weights.py` as plain 32-bit numbers in the graph's order: nothing trained or changed
  here. e04's licence is beside it.
- `src/deepcw/deepcw_model.c`: the network in plain C (two convolutions, three Conformer blocks), no ONNX runtime:
  the radios' image has none.
- `src/deepcw/deepcw_stream.c`: the receiver's 4 kHz audio into the model's frames, and the overlapping 8 s windows
  joined into one text, ported from deepcw-engine's `examples/python/decode_morse.py`. The model was trained at
  3200 Hz with a 256-point FFT; at 4000 Hz a 320-point FFT and a hop of 60 give the same 12.5 Hz bins and 15 ms
  frames. Which three bins the model gets is ours (`follow`): those around the tone the classic decoder is locked on,
  and where that is silent those of a station within 50 Hz of it.
- `src/cw_deep.c`: its thread in the GUI, one for both screens; `src/cw.cpp` starts and stops it (tested in
  `tools/cw_reader`).

`make` runs the tests (see the Makefile). `make_fixture.py` made `fixture.bin` with ONNX Runtime from the same
`model_narrow.onnx`; it and `export_weights.py` need the onnx, onnxruntime and numpy packages and e04's file, the
tests need neither.

Measured on the PC (one thread): 10 ms for a step over 8 s. For a Cortex-A7 under qemu-arm 390 ms, which says the
ARM build computes the same, not how long a radio takes: that is not measured yet. The reader limits itself to half
of one core.
