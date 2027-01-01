# Building and developing

[Build](#build) · [Layout](#layout) · [Host tests](#host-tests) ·
[What changed from the fork](#what-changed-from-the-fork)

What the project takes on is in [SCOPE.md](../SCOPE.md).

## Build

Both radio images use `buildroot/local-build.sh` to select Linux WireGuard
(`CONFIG_WIREGUARD=y`) and `wg` (`BR2_PACKAGE_WIREGUARD_TOOLS=y`).
BusyBox supplies `ip`. The kernel and tools require a new card image.

The images are built by
[AetherX6100Buildroot](https://github.com/Guru-RF/AetherX6100Buildroot) and
[AetherX6200Buildroot](https://github.com/Guru-RF/AetherX6200Buildroot), our forks
of Aether Radio's trees ([OpenX6100](https://github.com/OpenX6100/AetherX6100Buildroot),
[gdyuldin](https://github.com/gdyuldin/AetherX6200Buildroot)), with this repository as
their GUI package. A change upstream reaches an image only once it is merged into the
fork: every build checks, and says at its start and end (on GitHub as a warning on the
run) when upstream has commits the fork has not, and names upstream's other branches
with newer work (pull requests on their way) as a note. The X6100's upstream is
gdyuldin's tree, moved to OpenX6100. `buildroot/local-build.sh` patches the
buildroot tree (local GUI and web server, `boost` and `fftw-single` for JS8,
RHVoice with four English voices for the speech, the boot logo), builds it and makes the update bundle. U-Boot's
release tarball is checked against its SHA-256; when ftp.denx.de doesn't answer,
the script makes it from U-Boot's tag on GitHub (the tar inside is the
release's, and bzip2 gives back the release tarball). The X6200's card image gets the
first stage of its boot loader from U-Boot 2017.11, built from source in the same run
(`buildroot/x6200/spl`, #47). The GitHub
Actions workflow (`.github/workflows/main.yml`, *Build image*, run by hand,
about two hours, both radios side by side) runs that script and uploads
`OpenX6X00-x6100-<ref>-sdcard.img.zip` and `OpenX6X00-x6200-<ref>-sdcard.img.zip`
with their bundles as workflow artifacts; run on a tag, it also attaches them
to that release (the releases since v0.2.2 were built locally and their files
attached by hand). Locally, the same build runs in a container: clone the
buildroot tree with its submodule (`git clone --recurse-submodules
https://github.com/Guru-RF/AetherX6100Buildroot`) next to this repository
(itself cloned with `--recurse-submodules`), then, from this repository's
folder,

```
docker build -t openx6x00-build buildroot
docker run --rm -u $(id -u):$(id -g) -e HOME=/work/.brhome -v $(dirname $PWD):/work \
    openx6x00-build bash /work/OpenX6X00/buildroot/local-build.sh
```

leaves `../AetherX6100Buildroot/build/images/OpenX6X00-x6100-local-sdcard.img` (about
an hour the first time, 20 cores; `buildroot/local-build.sh` has the patch
steps, `buildroot/Dockerfile` the Ubuntu 22.04 host with CMake 3.28 and
sqlite3). The X6200 is the same GUI on its own buildroot tree,
[AetherX6200Buildroot](https://github.com/Guru-RF/AetherX6200Buildroot)
cloned next to this repository: the same command with `-e MODEL=x6200` leaves
`../AetherX6200Buildroot/build/images/OpenX6X00-x6200-local-sdcard.img` and the
`OpenX6X00-x6200-v<version>-update.tar.gz` bundle (the updater on a radio takes
only its own model's bundle). The radio's backend is `src/hw/x6200/hw_x6200.c`
behind `src/hw/hw.h`, chosen with `cmake -DHW_BACKEND=x6200`.

With the X6100 buildroot tree already built, `buildroot/build.sh` rebuilds the
GUI alone with its toolchain (for the X6200, point `buildroot/conf.sh` at its
tree and add `-DHW_BACKEND=x6200` to the options in `buildroot/build.sh`)
([docs/UPSTREAM_README.md](UPSTREAM_README.md), [manual, Build](MANUAL.md#build)).
On a PC, `host/build.sh` builds the GUI in an SDL window on a stub radio
([host/README.md](../host/README.md)).

## Layout

```
src/                     the GUI (x6100_gui): main screen, apps, settings, decoders, TCI server
  hw/                    the radio behind hw.h: x6100, x6200 and a stub for the PC
  cfg/ params/           the settings (SQLite params.db) and their C/C++ API
  ft8/ js8/ wspr/ sstv/ wefax/ navtex/ cw_decoder/ cluster/ field/ qth/
  fonts/ widgets/        LVGL fonts and custom widgets
third-party/             js8core (JS8Call's modem, GPL-3), wsprd (WSJT-X, GPL-3), cty.dat, the Winlink
                         modems ardopcf (MIT) and Mercury (GPL-3, with our x6x00-mercury and -current)
lvgl/ lv_drivers/        LVGL 8.3 (gdyuldin's NEON fork, a submodule) and its drivers
webserver/               the web configurator (Python, bottle)
rootfs/                  init scripts, helper scripts (x6100-update, x6100-field, x6100-pota-spots,
                         x6100-broadcast-update, x6100-hostname, x6100-tailscale, x6100-wifilog,
                         btcat-ctl, btaudio-ctl), data files
btcat/ bootanim/         Bluetooth CAT bridge, boot animation
svxnode/                 the SvxLink repeater's node (x6100-svxnode), the program that talks to the reflector
boot/                    boot logo
sql/                     the default params.db
themes/                  the Holo, Material 3, Codec and Ops Room themes to copy by hand (make_codec.py and
                         make_ops_room.py draw their images); make_rs.py, a
                         look cut from a screenshot of another maker's software (personal use, not installed)
buildroot/               local-build.sh and Dockerfile (the image), br2_external/ and x6200/
                         (what it adds to and patches in the buildroot trees),
                         build.sh (the GUI alone with the buildroot toolchain)
host/                    the GUI on a PC (SDL, stub radio)
tools/                   screenshots/ (drive.py, grab.py, pull.py), update/ (the bundle), pat/ and
                         xara/ (the Winlink client and the VARA-compatible modem, built from Pat's
                         pinned release and XARA's pinned commit with our patches),
                         verityrf/ (the separate VerityRF modem and its Winlink socket adapter),
                         tci/ and winlink/ (the TCI server's and the Winlink modem socket's host
                         tests), itu_region/ (the band plan's Auto region, a host test),
                         data_partition/ (S00adata on fake cards, a host test), channels/ (the
                         web Memories page, a host test), battery/ (the low-battery power-off and
                         the battery %, a host test), icons/, logo/ and fonts/
assets/                  the logo's fonts and marks
docs/                    MANUAL.md, THEMES.md, MENUS.md, UPSTREAM_README.md, audit/,
                         screenshots/ (taken by script on an X6200)
```

## Host tests

- After the PC build, run `make -C tools/screen_keys test` for GPS / Clock,
  web SDRs and scroll-back in PSK, Olivia and JTTY. The test drives LVGL's
  encoder and the front buttons, plus a pointer for the waterfall shortcut.
  A second run builds the X6200 GPS / Clock page with a simulated FM band,
  S-meter and clock. It checks RDS station selection, agreement of two
  UTC minutes, cancellation and restoring the dial and mode.
  `make -C tools/digital_power test`
  checks the TX Cal warning with the encoder. Both use a private database
  under bubblewrap. `make -C tools/cw_console test` checks the console with
  the on-screen keyboard and a stand-in keyer.

- Run `make -C tools/cw_trainer test` with the PC build's liquid-dsp to check
  the trainer's key input and its sidetone decoder. `make -C tools/cw_score test`
  checks scoring and Copy.
- Run `make -C tools/radio_wr12 mic_shy` for [Mic Shy](MANUAL.md#mic-shy).
  Both board configurations use the stub base and the voice apps' PTT
  dispatcher. The test substitutes audio samples and a speech worker.
  `make -C tools/speech test` exercises the worker without voices, or with
  the paths in its Makefile for a host build of the card's synthesizer.

- Run `make -C tools/sstv test` with libpng to check the duration and tones
  of every line sent in Robot 8 and Robot 36.
- Run `make -C tools/radio_wr12 sdr` for the main screen's web receivers
  (#459). Both boards use the stub base and a stand-in listener. The real
  helper then connects to loopback servers for all five receiver kinds
  (Python 3 and libopus). The tunnels need not be reachable.

- Run `make -C tools/coast` to check the [optional coastlines and lakes](../tools/coast/README.md)
  and the built-in map offline.
- For [WireGuard](../tools/secrets/Makefile), run `make -C tools/secrets wireguard`
  with `BOTTLE` pointing to the directory containing `bottle.py`. The test uses
  synthetic keys, the web app in memory and stand-ins for every network command.
- [The wfview server's host test](../tools/wfview/README.md)
- [The SvxLink repeater's host test](../tools/svxnode/README.md)
- [The TCI server's host test](../tools/tci/README.md), [the Winlink modems'](../tools/winlink/README.md), the
  [ITU region's](../tools/itu_region/itu_region_test.c), the [DX cluster bands'](../tools/cluster/cluster_bands_test.c),
  the [DATA partition's](../tools/data_partition/Makefile), the [channel list's and the web Memories page's](../tools/channels/Makefile), the
  [web Backup page's WiFi restore](../tools/wifi_restore/Makefile) and [memory slots](../tools/backup_restore/Makefile), the
  [battery readings'](../tools/battery/bat_watch_test.c), the [power display](../tools/power_display/Makefile)
  (`make -C tools/power_display test` after the PC build), [QO-100's](../tools/radio_wr12/qo100_test.c)
  (`make -C tools/radio_wr12 qo100`), [FM's on the X6100](../tools/radio_wr12/fm_test.c)
  (`make -C tools/radio_wr12 fm`, the settings' part `make -C tools/cursor_tune`, the base's registers
  [`make -C tools/hw_x6100`](../tools/hw_x6100/Makefile)) and the [PC build](../host/README.md).

## Time zones

The list on the radio is made from the time zone database (tzdata), never by
hand. With tzdata up to date on your PC, before a release:

    python3 -I tools/clock_zones/zones.py            # makes src/clock_zones.inc again
    python3 -I tools/clock_zones/zones.py --check    # only says what would change

No change printed, nothing to commit. A radio keeps its zone by name, so a
changed rule reaches everyone who chose that zone with the next update.

## What changed from the fork

Removed, so that nothing on the radio talks to a server of its own:

- the X6100 Link phone app and its remote API: the `/link/v2` routes, the
  Link's Remote page, the GUI's remote socket with its spectrum, audio and
  event streams, and the phone voice PTT on UDP 50010;
- the x6100-link.it update channel: its update without the microSD, signed
  packages, update alert, remote updates and Settings Update tab;
- the diagnostics upload, the site ping and every other telemetry;
- the private tests and tools.

Added:

- the **X6200**, the same GUI behind a backend of its own
  (`src/hw/x6200/hw_x6200.c`);
- the **wfview LAN server** restored with TX audio. The UDP protocol
  comes from OpenX6X00's archived wfbridge (d6b43590). The GUI serves it
  directly, with CI-V in `src/cat.cpp` and the TCI audio path shared in
  `src/network_tx.c`. See [the manual](MANUAL.md#wfview-server).
- the **SvxLink repeater**: the radio as a transmit site, a receive site or
  a simplex link on an SvxLink reflector. `src/node.c` is a session of
  `src/voice_net.c`, so its audio and PTT go the way Zello's and SVXConnect's
  Simplex repeaters do. `svxnode/` is the program that speaks the reflector's
  protocol. See [the manual](MANUAL.md#svxlink-repeater).
- a **TCI v2.0 server** (Expert Electronics' protocol, as AetherSDR serves
  it) over a WebSocket on port 50001, on by default on whatever network the
  radio is on, WiFi or Ethernet: Settings > General > TCI SERVER on the radio,
  System > TCI on the web page. It carries `vfo`, `modulation`,
  `rx_filter_band`, `agc_mode`, RIT, `drive`, the RX waterfall
  (`spectrum_event:on;`, type 4), `trx` (PTT, with `,tci` for the
  client's audio as the microphone), the S-meter and the TX meters, the RX
  audio stream (in the format each client asks for: TCI's 48 kHz float32
  stereo by default, 24 kHz int16 mono for the VFO-Knob and the browser
  pages) and the TX audio frames. No login: set Clients to Listen only, or
  turn it off, on a network you don't trust (the browser pages' Sound and Mic
  go over it). Config in `/mnt/tci.conf` (`enabled=0|1`, `port=50001`,
  `trust=operate|view`);
- the **browser panel and remote**, local only, on the radio's own WebSocket
  (port 50002, no outside server), with pairing and one control holder, in
  place of the Link's;
- a **signed update from GitHub Releases**, with rollback and the card-image
  notice, in place of the x6100-link.it channel;
- the TOTA, WCA, MOTA, lighthouse, Tiles and LLOTA programmes in Field Ops, and the
  network name (mDNS);
- the RF.Guru default theme and the OpenX6X00 boot logo;
- a local configurator socket (`/tmp/x6100_cfg.sock`) for the web pages that
  set the display and the Ethernet port, in place of the remote socket;
- **SSH with keys only**: every radio had the same root password, so password
  logins are off. Add your computer's public key on the web configurator,
  System > SSH (`ssh-keygen -t ed25519` makes one; paste the line of
  `~/.ssh/id_ed25519.pub`), then `ssh root@x6100.local`
  ([manual](MANUAL.md#ssh)).
