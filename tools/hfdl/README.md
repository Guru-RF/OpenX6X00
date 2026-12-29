# HFDL on the host

Build once with the dependencies in [host/README.md](../../host/README.md).
The first configure with BUILD_HFDL on fetches the three SHA-256 pinned
release archives in [third-party/hfdl](../../third-party/hfdl/CMakeLists.txt).
Both radio builds include the decoder automatically.

```sh
host/build.sh build
cmake -S . -B build-host -DBUILD_HFDL=ON
cmake --build build-host --target x6100_gui
```

The test itself runs offline. It needs the built host LVGL and dumphfdl.
Set HOST, DEPS or DECODER to override their paths. It makes no radio,
audio device, GPS, tile server or network connection.

```sh
make -C tools/hfdl
```

The headless LVGL window runs with a stub VFO. The test checks the station
rows, a TX refusal, two USB selections across bands, the actual child process
and its audio and JSON paths, the log, both radar views and the world map.
It checks the marker at AVA244's decoded coordinates on the map canvas,
a polar report, track expiry and shutdown.

## Local capture

`riverhead.s16` contains 18 seconds of data bursts on 21931 kHz, beginning
22 seconds into [ZachMan's skip.land capture on Signal Identification Wiki](https://www.sigidwiki.com/wiki/File:Skip.land_2024-11-05T21_18_09Z_21931.00_iq.wav.zip)
from 2024-11-05 21:18:09 UTC. The original WAV has SHA-256
`c513b4882a1a0eaf5ab75de87fbb234f55dbd6849bda74ced9101bd5d3231421`.
The excerpt is the real channel filtered at 300 and 2700 Hz, resampled to
11025 Hz and scaled by three, signed 16-bit little endian. The test verifies
its checksum before replay. Expect three frames, including two ACARS
messages (IB0124 and AV4820) and one position (AVA244).

The GUI takes the existing decimated USB audio. It sends each sample as
the real part of a complex float pair with zero imaginary part. The
positive-frequency copy is at +1440 Hz. Passing the same dial frequency
as centre and channel lets dumphfdl select it and reject the mirror with
its own channel filter. No other demodulator runs in the app.
