# Mercury Current: upstream's v1.9.27, beside Mercury Legacy (#432)

Mercury Current is upstream's release, built from its pinned tarball next to Mercury Legacy (`../mercury`, 1.9.25,
vendored), as `/usr/bin/x6x00-mercury-current`. The Winlink page's Mercury version chooses between them
(`mercury_version=` in `/mnt/winlink.conf`; `x6100-winlink mercury legacy|current`). Legacy stays the default and
stays on the radio until a later decision takes it away.

Source: https://github.com/Rhizomatica/mercury
Release: v1.9.27, tag commit `2433fa0d2141af4671b5b0d0391566667720c1c5` (2026-12-03)
Tarball: https://github.com/Rhizomatica/mercury/archive/refs/tags/v1.9.27.tar.gz,
SHA-256 `0b7984255afb736e14321b828a7196221b7a6fe9e2d3c35117aecbd62614332d`
(its `.git_archive_hash` holds the commit; source.py checks both)

## How it is built

- `source.py` fetches the tarball once into `$HOME/.cache/openx6x00/mercury-current` (or takes
  `MERCURY_CURRENT_TARBALL`), keeps it only with the SHA-256 above, unpacks regular files and directories only (no
  links, devices, absolute names or `..`), checks the commit, applies `patches/*.patch` in order with no fuzz, and
  prints the tree. A tree already made is used again offline while its files match its manifest.
- `buildroot/local-build.sh` runs it and passes the tree to the GUI's CMake as `-DMERCURY_CURRENT_SOURCE=`. Without
  that option the firmware has Mercury Legacy alone, as before.
- `CMakeLists.txt` builds upstream's daemon sources (`make libmercury_host.a MERCURY_HOST=daemon`), the same lists as
  Legacy's plus what 1.9.27 added, and links them into our bridge, `../mercury/x6x00/x6x00_mercury.c`, the same
  source as Legacy's. `GIT_HASH` is `2433fa0d`, so it says `Mercury 1.9.27 (git 2433fa0d)` as it starts, which
  the supervisor reads to tell which version runs.
- Built as upstream's `ARQ_CRYPTO=0`: no `ARQ_HAVE_CRYPTO`, no libsodium. Its `[crypto]` stays off, and nothing
  else upstream added is turned on: our `mercury.ini` is the one Legacy runs with (x6100-winlink), the same TX
  level (both raise their modulator 4 dB, `TX_BASE_GAIN`), bandwidths and ports.
- Licences: Mercury's GPL-3.0-or-later (`LICENSE`), FreeDV's LGPL-2.1 (`LICENSE-freedv`) and the iniparser's MIT,
  installed with this file and the patches in `/usr/share/x6100/licenses/mercury-current`.

## On-air compatibility

1.9.27 speaks ARQ protocol minor 3; 1.9.25 and 1.9.26 speak minor 2 (`ARQ_CONNECT_MINOR` in
`datalink_arq/arq_protocol.h`). Stations of the two refuse each other's calls, in both directions, as upstream's
release notes say and our host runs showed (#432). Nothing here changes that: no version is chosen per call, none
listens for both, and the radio never changes the choice by itself.

## Local patches (`patches/`, ours, applied in this order)

- `0001-tnc-ports-on-loopback-only.patch`: the TNC ports on 127.0.0.1 only, and the log line that says so.
- `0002-version-line-names-mercury.patch`: the VERSION reply says `VERSION Mercury 1.9.27`, which Pat logs.
- `0003-mail-listen-monitor.patch` routes Mercury's monitor reports to the GUI socket. Only Mail Listen can
  enable the monitor workers.

These are Legacy's changes (`../mercury/UPSTREAM.md`), made again on 1.9.27's `tcp_interfaces.c`.

## Moving Current to a later release

1. Set `VERSION`, `COMMIT`, `URL` and `SHA256` in `source.py` from the release's tag and its tarball, and the same
   pin above.
2. Run `python3 -I source.py` with the patches as they are; one that no longer applies is made again on the new
   source, still a separate file per change.
3. Compare upstream's daemon objects (its Makefile, `MERCURY_HOST=daemon`) with the lists in `CMakeLists.txt`, and
   check `MERCURY_VERSION` there and the version in x6100-winlink's `MERCURY_VERSIONS`, the web page's
   (`WINLINK_MERCURY_VERSIONS`, the Mercury version row) and docs/MANUAL.md.
4. Read the release notes for a change of the ARQ protocol minor, the TX level, a new default or a mode that
   would be on by itself, and say so in the manual.
5. Run `make -C tools/winlink modems` with the new binary (`MERCURY_CURRENT=`, `MERCURY_CURRENT_VERSION=`).
