# Data2G for OpenX6X00

`x6x00-data2g` is a separate executable. It uses Andrew Rodland's
[Data2G v1.0.1](https://github.com/arodland/Data2G/tree/e6f22a50d6c42ac737b74a7e761cab526595fc76)
at commit `e6f22a50d6c42ac737b74a7e761cab526595fc76`.
The build script verifies the GitHub source archive against SHA-256
`f7a41779e537eaf95e9eaaf75f0ba8fd1f45fb73c6b1b78974c4b84e96edd253`.
Obtain the source from that link and the matching firmware revision's
[tools/data2g](https://github.com/Guru-RF/OpenX6X00/tree/main/tools/data2g)
or run `tools/data2g/build.sh` from that checkout to fetch and build it.

## Distribution

The upstream sources are unchanged. This build links their HF core and
host protocol to our own small Linux host in `main.cpp`. The host and the
build files in this directory may be copied, modified and redistributed
under the Artistic License 2.0. This modified program has its own name
and can be installed alongside upstream Data2G. See sections 4, 6 and 7
of LICENSE. There is no licensing fee for this modem. The GUI and Pat
communicate with it over sockets and link no Data2G code.

The radio installs this note, LICENSE, the Data2G Interface Exception
(LICENSE_exception), the Apache 2.0 licence for Ion features by N0JLF
(LICENSE_ion), and the pocketfft copyright and BSD notices
(LICENSE_pocketfft) under `/usr/share/x6100/licenses/data2g`.

## Build and differences from upstream

Buildroot's C++20 compiler and zlib must be built first. For example,
after `make toolchain zlib` in the radio's Buildroot output directory,
run the following from the firmware checkout with BR set to the absolute
path of the Aether Buildroot tree.

    CXX="$BR/build/host/bin/arm-buildroot-linux-gnueabihf-g++" tools/data2g/build.sh

The script prints the executable's path. The image build passes it to
CMake as DATA2G_BINARY. Use `--host` for the PC test.

* No Qt host, sound card, TCI, Hamlib, KISS, broadcast or incoming calls.
  The only TCP listeners are Pat's command and data ports on loopback,
  8300 and 8301. Pat uses its VARA HF driver. The peer must speak Data2G.
* The supervisor passes the GUI socket and Pat's session lock. Only
  CONNECT during a shared session lock can initiate a call. The GUI
  handles PTT, audio, drive and power limits through the same protocol
  as XARA. Data2G uses 8 kHz mono PCM, a 500 ms keying lead, a 30 s
  key limit and two DSP pool threads including the caller.
* The engine runs synchronously while a TNC client is connected. RX
  follows the GUI's 20 ms blocks. TX uses the monotonic clock while
  capture stops. A capture backlog over 400 ms is drained and logged
  in `/run/winlink/data2g.log`. This loses samples. Receive does not
  work yet on the radio. A host test or an emulated ARM run cannot
  establish real-time decoding on the radio.
