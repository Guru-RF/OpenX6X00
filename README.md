# OpenX6X00 by RF.Guru

**Website: [openx6x00.org](https://openx6x00.org/)**

[![Buy me a coffee](https://img.shields.io/badge/Buy%20me%20a%20coffee-on6ure-FFDD00?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/on6ure)

Open firmware for the **Xiegu X6100** and **X6200**: a complete microSD image
with every digital mode decoded on the radio itself, and sent where the mode
transmits; the DX cluster on the waterfall; portable activations (SOTA, POTA,
WWBOTA, HOTA, WWFF, TOTA, WCA, MOTA, lighthouses, Tiles, LLOTA, GMA) with big outdoor tiles;
themes; Bluetooth headphones and CAT; the radio worked from a browser, as a
panel of its own or with its own screen live; a web configurator; an update
from inside the radio; and a **TCI server** so the
[VFO-Knob](https://github.com/Guru-RF/VFO-Knob) and other TCI clients tune,
hear and key the radio over the network. In the RF.Guru identity: near-black
surfaces, gold for what is on, electric blue as the second accent.

![The main screen of an X6200 on 20 m](docs/screenshots/main.png)

*An X6200 on 20 m during the CQ WW SSB weekend: the spectrum, the band plan
strip and the cluster's calls at the top of the waterfall, FT8 at the marker,
the needle S-meter.*

**A release every Friday.** Mostly bug fixes, with one or two new features. The
radio fetches it itself when you ask (Settings > Info > Update). What each one
brings: the [release notes](https://github.com/Guru-RF/OpenX6X00/releases).

## Contents

- [Install](#install) and [updating](#updating)
- [What it does](#what-it-does)
- [Documentation](#documentation)
- [The baseband](#the-baseband)
- [Reporting a problem](#reporting-a-problem) and [requesting a feature](#requesting-a-feature)
- [Where it comes from](#where-it-comes-from)
- [Licence and credits](#licence-and-credits)
- [Support](#support)

## Install

1. Download the image for your radio from the
   [latest release](https://github.com/Guru-RF/OpenX6X00/releases/latest):
   `OpenX6X00-x6100-v<version>-sdcard.img.zip` for the X6100,
   `OpenX6X00-x6200-v<version>-sdcard.img.zip` for the X6200.
2. Write the image to a microSD card (a branded one, 8-32 GB) with
   [balenaEtcher](https://etcher.balena.io/): select the `.img.zip` as it is and
   let it verify what it wrote. Rufus works too, but does not verify. If
   Windows then offers to format the card, choose Cancel.
3. Put the card in the radio and switch on, the first time on external power:
   press POWER briefly and give it a minute (the screen stays dark for the
   first seconds). Settings and logs live on the card's DATA partition (`/mnt`).

**The card has to be FAT32.** exFAT and NTFS are the wrong format. A card
left that way can leave the radio dark: the Xiegu LED and the mic LEDs come
on, the screen stays black, then the radio switches itself off. With the card
out it boots. Format the card as FAT32, then write the image again with the
steps above and let the writer verify. Windows formats FAT32 only up to 32 GB;
a larger card needs a FAT32 tool. If Windows offers to format the card after
the write, choose Cancel.

The manual's [first-start guide](docs/MANUAL.md#first-start-guide) takes it from there.

## Updating

Settings > Info > Update, or System > Update on the web page: **Check** looks for
the latest release, **Install** fetches it, checks its signature and restarts the
radio software. The previous version comes back by itself if the new one does not
start.

Now and then a release also needs a new card image; Check says so. Writing one
normally keeps your settings and logs, but a smaller card or a card-wiping tool
would lose them: download the Backup from the web configurator first. More in the
[manual](docs/MANUAL.md#updating-the-firmware).

## What it does

| | |
|---|---|
| **[Digital modes](docs/MANUAL.md#digital-modes)** | FT8, FT4, FT2, JS8, WSPR, PSK, Olivia, Contestia, JTTY, RTTY, SSTV, RADE, WeFax and NavTex, with no PC |
| **[CW](docs/MANUAL.md#cw)** | A decoder, sending from a keyboard, messages, paddles and a trainer |
| **[DX Cluster](docs/MANUAL.md#dx-cluster)** | Spots on the waterfall, with filters and alerts |
| **[Field Ops](docs/MANUAL.md#field-ops-sota--pota)** | Portable activations with big tiles: references offline, logging, self-spotting |
| **Logging** | Uploads to [Wavelog](docs/MANUAL.md#wavelog), QRZ Logbook and [World Radio League](docs/MANUAL.md#world-radio-league) |
| **[Winlink](docs/MANUAL.md#winlink)** | Email over HF from the radio alone |
| **Bands and signals** | [Bands](docs/MANUAL.md#bands), [Propagation](docs/MANUAL.md#propagation) and a [Scanner](docs/MANUAL.md#scanner) |
| **Over the internet** | [Zello](docs/MANUAL.md#zello), [SVXConnect](docs/MANUAL.md#svxconnect), an [SvxLink repeater](docs/MANUAL.md#svxlink-repeater), [DMR](docs/MANUAL.md#dmr) (listening only), [radio stations](docs/MANUAL.md#internet-radio), [Weather](docs/MANUAL.md#weather) and [Flights](docs/MANUAL.md#flights) |
| **Remote** | The radio in a [browser](docs/MANUAL.md#browser-panel), a [web configurator](docs/MANUAL.md#web-configurator), a [TCI server](docs/MANUAL.md#tci-server), [Tailscale](docs/MANUAL.md#tailscale) and [WireGuard](docs/MANUAL.md#wireguard) |
| **[Bluetooth](docs/MANUAL.md#bluetooth)** | Headphones, keyboards and CAT |
| **[Speech](docs/MANUAL.md#speech)** | The screen, keys and decoded text spoken, for blind and low-vision operators |
| **[Themes](docs/MANUAL.md#themes)** | Nine in the image, more to copy to the card, or [your own](docs/THEMES.md) |

**[All the features in detail, and more screenshots](docs/FEATURES.md)**

| | |
|---|---|
| ![The APP menu](docs/screenshots/apps_grid.png) **APP**: the apps and tools, each with a line on what it does | ![FT8](docs/screenshots/ft8.png) **FT8** on 20 m: decodes with country, flag and SNR, CQ calls marked |
| ![Field Ops home](docs/screenshots/field_home.png) **[Field Ops](docs/MANUAL.md#field-ops-sota--pota)**: one big tile per programme | ![DX Cluster app](docs/screenshots/cluster.png) **[DX Cluster](docs/MANUAL.md#dx-cluster)** on 20 m: 85 spots, the list following the VFO |

## Documentation

- [Manual](docs/MANUAL.md): every app and setting, the web pages, the TCI
  server, CAT commands and files. Each release has it as a PDF too.
- [Troubleshooting and FAQ](docs/MANUAL.md#troubleshooting-and-faq)
- [Features and screenshots](docs/FEATURES.md)
- [The baseband](docs/BASEBAND.md): the versions, and how to update it.
- [Themes](docs/THEMES.md): make your own.
- [Menus](docs/MENUS.md): the icon grids, and how to get the text menus back.
- [Building and developing](docs/DEVELOPING.md): the image, the PC build, the
  source's layout and the tests.
- [Scope](SCOPE.md): what the project is, and what it is not.

## The baseband

Each radio runs two firmwares. OpenX6X00 is the Linux side, on the card. The
**baseband** is the firmware of the radio board (DSP, RF, power, keyer).
Settings > Info > Baseband shows its version.

- **X6100**: Xiegu's V1.1.8 works. V1.1.9 should, but has not been run on our bench.
- **X6200**: Xiegu's 1.0.8 works. So does 1.0.7, with an S-meter fault
  of its own. Anything older is not supported: update it first.
  OpenX6X00 also has [its own base](docs/MANUAL.md#openx6x00s-own-x6200-base).

Every version, the patched and test bases, and how to update:
[docs/BASEBAND.md](docs/BASEBAND.md).

## Reporting a problem

Look at the [open issues](https://github.com/Guru-RF/OpenX6X00/issues), then open a
[bug report](https://github.com/Guru-RF/OpenX6X00/issues/new?template=bug.yml),
one problem per issue. Its form asks for what is needed. These help most:

- **The versions** of OpenX6X00 and of the [baseband](#the-baseband), from
  Settings > Info.
- **What you did, what you expected and what you got**, with the mode, the
  frequency and the power. A photo of the screen helps.
- **The logs**: the newest files of the `app_logs` folder, from the web
  configurator's Files page or the card's DATA partition in a PC. Switch off with
  the POWER key right after the problem, so that the running log is saved too.
- **A radio that does not start**: `app_logs/start_trace.txt`, from the card in a PC.
- **A WiFi problem**: `app_logs/wifi.txt` (it has no password in it).

## Requesting a feature

Look at the open requests first: if yours is there, add what you would use it for.
If not, open a
[feature request](https://github.com/Guru-RF/OpenX6X00/issues/new?template=feature.yml),
one feature per issue, with a title that starts with **Feature:**. Say what you want
to do on the air, not only the feature: "log a Tiles activation from the GPS" says
more than "add Tiles".

New features go into the Friday releases one or two at a time, after the bug
fixes, so a request may wait a few weeks even when it's a clear yes.
[SCOPE.md](SCOPE.md) says what the project is, and what it is not.

## Where it comes from

OpenX6X00 is a fork of the last fully open-source release of the X6100
firmware by Giovanni Ricciardi IU1WXY, v0.127 of 17 October 2026, which was
published under the LGPL-2.1-or-later. That firmware stands on the R1CBU GUI by
Oleg Belousov R1CBU and Georgy Dyuldin R2RFE
([gdyuldin/x6100_gui](https://github.com/gdyuldin/x6100_gui)) and on the
decoders of 1KO125 by Hany El Imam. From v0.128 the IU1WXY firmware went closed;
this project continues the open line. The X6200 runs the same GUI on Aether
Radio's X6200 control library by gdyuldin. The GUI stays LGPL-2.1-or-later,
the JS8, WSPR, JTTY and PSK Reporter parts are GPL-3, so the image as a whole is GPLv3,
exactly as before. The copyright notices of every author stay in the files.

[What changed from the fork](docs/DEVELOPING.md#what-changed-from-the-fork).

## Licence and credits

The GUI is LGPL-2.1-or-later ([LICENSE](LICENSE)); with its GPL-3 parts the
firmware image is GPLv3. Every part's licence, and everyone whose work is in here:
[CREDITS.md](CREDITS.md).

The default interface font is Hack Regular by Source Foundry
([licence and notices](src/fonts/LICENSE-Hack.txt)).

Chris 2E0FRU proposed [Mic Shy](docs/MANUAL.md#mic-shy) for practising a
first voice contact. Urminme seconded the idea in [#723](https://github.com/Guru-RF/OpenX6X00/issues/723).

## Support

OpenX6X00 is free and stays free. If it is useful to you and you would like to
support the work: [buy me a coffee](https://buymeacoffee.com/on6ure).

[![Buy me a coffee](https://img.shields.io/badge/Buy%20me%20a%20coffee-on6ure-FFDD00?logo=buymeacoffee&logoColor=black)](https://buymeacoffee.com/on6ure)
