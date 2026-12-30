# VerityRF for Winlink

On 30 December 2026 the [project downloads](https://verityrf.com/downloads.html)
linked to a source archive. The [versioned 0.1.28 source](https://modem.verityrf.com/0.1.28/verityrf-0.1.28-source.tar.gz)
matched that archive and the project's [published checksum](https://modem.verityrf.com/latest/SHA256SUMS).

    e8390d010ef9812feb0e29fcb36bb212b73aad8d3fbd53cd2dcbacd14fd812f1

The archive's top-level `LICENSE` contains GNU GPL version 3. The headless
program's `crates/verityrf/Cargo.toml` and the README specify GPL-3.0-or-later.
The firmware installs the standalone executable at `/usr/bin/verityrf` and
the licence and dependency notices in `/usr/share/x6100/licenses/verityrf`.
For a release, retain the pinned source archive with the firmware sources,
including the changes in this directory, and make the corresponding source
available alongside the download.

## Building and checking

The image build runs `build.sh` after XARA installs Rust 1.99.1 in the build
cache. It checks the source hash, applies `socket.patch` and adds `x6x00.rs`
to the modem's audio crate in a temporary directory. Cargo builds just the
headless program with the release's lockfile. Hamlib and the desktop audio
backends are disabled. The GUI has no VerityRF build dependency.

On an x86-64 Linux host, run the following from the repository root.

    tools/xara/build.sh --host
    make -C tools/winlink verityrf

The second command builds VerityRF and runs it against a disposable Unix
socket with only loopback networking. It checks the handshake, the idle
receiver, the ports and shutdown on loss of the GUI. No call is made.

## Radio interface

The supervisor starts one modem at a time. Pat uses its existing VARA HF
transport on 127.0.0.1 ports 8300 and 8301. The modem ignores user config
and environment overrides. Its KISS and HTTP servers are off.

The adapter speaks version 2 of the GUI's Winlink socket protocol documented
in `src/winlink.c`. VerityRF's resampler converts between the GUI's 12 kHz
PCM and the engine's 48 kHz samples. The GUI pauses capture while keyed,
so the adapter feeds silence during gaps. The same socket carries PTT and
playback. The GUI owns the power cap, SWR checks and key timeout. The
80 ms lead and 20 ms tail have not been measured on a radio.
