# js8core (vendored)

The JS8 modem and protocol library behind the JS8 app (`src/js8`), from JS8Call-improved's Android port.

Source: https://github.com/JS8Call-improved/Android-port
Commit: `1f8d390a52bbcdda98316060c479eb1a8d5a584c` (2026-09-23)
License: GPLv3 (see `LICENSE`)

It came here through https://github.com/randal007/x6100-js8, where randal007 made the numbered patches below. This file is
a shortened version of the `UPSTREAM.md` there, which explains each patch in full.

For JS8 updates use the reviewed [OpenX6100/x6100_gui](https://github.com/OpenX6100/x6100_gui) tree.
Compared with commit `23bfdcf6733998e294f761cc8cc915a75fc39e6b` (2026-12-05).
Patches 12, 13 and 15 and the Eigen and CRC++ licence files come from that revision.

Copied from the Android port:

| here                         | upstream                                                                 |
|------------------------------|--------------------------------------------------------------------------|
| `include/`, `src/`           | `core/include/`, `core/src/` (without `placeholder.cpp`), patched as below |
| `commons.h`                  | `commons.h`, unchanged                                                   |
| `vendor/Eigen` (3.4.0)       | `vendor/Eigen`, unchanged                                                |
| `vendor/CRCpp/CRC.h`         | `vendor/CRCpp/CRC.h`, unchanged                                          |

`CMakeLists.txt` and this file are not from upstream.

## Local patches

The numbers are randal007's, because comments in the code use them. "Desktop" is desktop JS8Call.

1. `varicode.hpp`, `jsc.cpp`: the standard includes GCC needs (`<functional>`, `<cstring>`).
2. `EngineConfig::spectrum_enabled`: false leaves out the engine's spectrum thread, for a host that draws its own waterfall.
3. `Js8Engine::request_realign()`: lines the receive buffer up with the clock again at the next captured audio.
4. `legacy_decoder.cpp`: each speed's decoder is built when it is first used, not all five at once, to save memory.
5. `legacy_decoder.cpp`: the decoder's arrays start at zero. Patch 4 needs this: some are read before they are written.
6. `varicode.cpp`: a callsign is valid by desktop's rules, so an ordinary word ("HELLO") is not taken for one.
7. `varicode.cpp`: SNR is written as desktop does ("-08", "+05"), and left empty outside -60 to +60.
8. `engine.cpp`: a decode window that is ready while another decode runs waits for it, and is not dropped.
9. `Js8Engine::set_decode_range()` and `set_qso_offset()`: the audio range searched, and the offset tried first.
10. `events::Decoded::capture_drift_ms`: the time drift in use when the decoded audio was captured.
11. `varicode.cpp`: directed messages are packed as desktop does (a number only after SNR, and the shorter of the two
    text codings at Normal speed).
12. `Js8Engine::set_sync_stats()`: emit sync candidates and decodes for Show decode attempts, off by default.
13. Name the Linux decode thread `js8-decode` and log at Info when a busy decoder merges waiting windows.
14. Withdrawn. Ultra keeps its full start delay and guard, with one decode per slot.
15. `EngineConfig::ultra_own_thread`: optional separate Ultra queue and thread (`js8-decode-u`), thread start
    callback and submode mask in `DecodeFinished`. Off by default.
16. `varicode.cpp`: the command and SNR to and from compound calls (KG4UHM/6) are packed as desktop does.

One more change is not on randal007's list:

- `jsc.cpp`, `jsc_data.hpp`, `jsc_list.cpp.inc`, `jsc_map.cpp.inc`: the word tables hold offsets into one block of text
  instead of pointers, which saves about 6 MB of RAM (the comment in `jsc_data.hpp`). The words, sizes and indexes are
  the same as upstream's.

## Updating

Android-port has since taken some of these patches in (randal007's file lists 1, 5 to 8, 11 and 16), so check each one
before applying it again. In November 2026 it moved to a separate library, https://github.com/JS8Call-improved/JS8Core.
