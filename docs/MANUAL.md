# OpenX6X00: manual

How to use every part of the firmware, and the reference tables. The short
overview is the [README](../README.md). Each release on GitHub has this
manual as a PDF too, `OpenX6X00-manual-v<version>.pdf`, to read offline or
print (A4); `tools/manual_pdf/build.sh` makes it. The manual on GitHub
follows the code being worked on, so it can describe apps and settings the
latest release does not have yet; the PDF with a release is the manual for
that version (#303).

Each option has a "Where:" line with its place on the radio, for example
"Where: Settings > Display > MAIN SCREEN". Settings opens from APP (page 2) >
Settings. Button and option names are written as the radio shows them.

## Contents

- [Getting started](#getting-started): [first-start guide](#first-start-guide), [first steps](#first-steps), [setting up the transmitter](#setting-up-the-transmitter), [buttons and knobs](#buttons-and-knobs), [hand mic](#hand-mic), [keyboard](#keyboard) ([quick QSO log](#quick-qso-log))
- [Updating the firmware](#updating-the-firmware): [the X6200's base firmware](#the-x6200s-base-firmware) ([dark after a base write](#the-radio-stays-dark-after-a-base-write)), [the X6100's base firmware](#the-x6100s-base-firmware)
- [Main screen](#main-screen): [web SDRs](#web-sdrs), [band keys](#band-keys), [receiving outside the ham bands](#receiving-outside-the-ham-bands), [WR12 receiver](#wr12-receiver-x6200), [low battery](#low-battery), [battery time](#battery-time), [status bar](#status-bar), [S-meter](#s-meter), [FM on the X6100](#fm-on-the-x6100), [waterfall](#waterfall), [band plan](#band-plan), [screen recording](#screen-recording), [Walkie Talkie](#walkie-talkie-mode)
- [Settings](#settings): [General](#general-tab), [Display](#display-tab) ([screensaver](#screensaver), [panel stripes fix](#panel-stripes-fix)), [Audio](#audio-tab), [Wireless](#wireless-tab), [Bluetooth](#bluetooth-tab), [Keys](#keys-tab), [Cluster](#cluster-tab), [TX Cal](#tx-cal-tab), [Info](#info-tab), [Walkie](#walkie-tab), [Voice](#voice-tab)
- [Transmitting](#transmitting): [amateur bands only](#amateur-bands-only), [no TX without data from the base](#no-tx-without-data-from-the-base), [TX shift](#tx-shift), [QO-100](#qo-100), [transverter TX power limit](#transverter-tx-power-limit), [SWR scan and the tuner](#swr-scan-and-the-tuner), [TUNE for an external tuner](#tune-for-an-external-tuner), [digital-mode TX level](#digital-mode-tx-level), [recording voice messages](#recording-voice-messages), [ALC in CW](#alc-in-cw), [PA bias](#pa-bias-x6200), [register 32](#register-32-x6200)
- [Digital modes](#digital-modes): [opening a mode](#opening-a-mode), [FT8 and FT4](#ft8-and-ft4), [JS8](#js8) ([GhostNet](#ghostnet)), [WSPR](#wspr) ([band hopping](#band-hopping)), [SSTV, WeFax and NavTex](#sstv-wefax-and-navtex), [RADE (FreeDV)](#rade-freedv), [PSK31, PSK63 and Olivia](#psk31-psk63-and-olivia), [Feld Hell](#feld-hell), [JTTY](#jtty), [ALE](#ale), [frequencies of PSK, Olivia and JTTY](#frequencies-of-psk-olivia-and-jtty), [text log of the keyboard modes](#text-log-of-the-keyboard-modes), [RTTY](#rtty), [WeFax TX](#wefax-tx)
- [CW](#cw): [CW decoder](#cw-decoder), [CW from the keyboard](#cw-from-the-keyboard), [CW Keyboard](#cw-keyboard), [CW Console](#cw-console), [USB paddle](#usb-paddle), [SmartCW](#smartcw), [CW messages](#cw-messages) ([beacon](#cw-beacon), [QRSS](#qrss), [Opera](#opera)), [CW Trainer](#cw-trainer)
- [Apps](#apps): [Mic Shy](#mic-shy), [DX Cluster](#dx-cluster), [xOTA Hunter](#xota-hunter), [Field Ops (SOTA / POTA)](#field-ops-sota--pota), [Bands](#bands), [Propagation](#propagation), [GPS / Clock](#gps--clock), [Channels](#channels), [SWL list](#swl-list), [Scanner](#scanner), [HF Air Band](#hf-air-band), [HFDL](#hfdl), [CB](#cb), [Flights](#flights), [Internet radio](#internet-radio), [Zello](#zello), [SVXConnect](#svxconnect), [AllStarLink](#allstarlink), [EchoLink](#echolink), [D-Star/Fusion](#d-starfusion), [DMR](#dmr), [Weather](#weather)
- [Bluetooth](#bluetooth): [headphones](#bluetooth-headphones), [CAT](#bluetooth-cat), [TCI over Bluetooth](#tci-over-bluetooth), [a PC on Bluetooth](#a-pc-on-bluetooth)
- [Speech](#speech)
- [Themes](#themes)
- [Web configurator](#web-configurator)
- [eQSL](#eqsl)
- [GMA live logging](#gma-live-logging)
- [Wavelog](#wavelog): [live link](#live-link)
- [Winlink](#winlink): [Mail on the radio](#mail-on-the-radio), [Listening for P2P calls](#listening-for-p2p-calls), [HF APRS](#hf-aprs), [Mercury](#mercury-experimental), [XARA](#xara-experimental), [VerityRF](#verityrf-experimental), [Data2G](#data2g-experimental)
- [Browser panel](#browser-panel)
- [Browser remote](#browser-remote)
- [Browser apps](#browser-apps): [FT8](#ft8-in-the-browser), [JS8](#js8-in-the-browser), [WeFax](#wefax-in-the-browser)
- [Hamlib NET rigctl](#hamlib-net-rigctl)
- [wfview server](#wfview-server)
- [SvxLink repeater](#svxlink-repeater)
- [TCI server](#tci-server)
- [Network name](#network-name): [the radio's own names](#the-radios-own-names)
- [SSH](#ssh): [a key on Windows](#a-key-on-windows), [on a Mac or on Linux](#a-key-on-a-mac-or-on-linux), [in PuTTY](#a-key-in-putty), [on a security key](#a-key-on-a-security-key), [adding the key on the radio](#adding-the-key-on-the-radio), [the first login](#the-first-login), [after a new card image](#after-a-new-card-image), [when SSH does not let you in](#when-ssh-does-not-let-you-in)
- [Tailscale](#tailscale): [Tailscale Funnel](#tailscale-funnel)
- [WireGuard](#wireguard)
- [Ethernet](#ethernet): [USB tethering](#usb-tethering)
- [Troubleshooting and FAQ](#troubleshooting-and-faq)
- [Reference](#reference): [Bluetooth CAT connection](#bluetooth-cat-connection), [CI-V commands](#supported-ci-v-commands), [btcat-ctl](#btcat-ctl), [btaudio-ctl](#btaudio-ctl), [files on /mnt](#files-on-mnt), [processor speed](#processor-speed), [processor temperature](#processor-temperature-x6200)
- [Build](#build)

## Getting started

### First-start guide

A radio with no callsign, at its first start on a new card or after a factory
reset (Settings > Info), opens the first-start guide a few seconds after the
start: six steps, then a summary. The radio receives underneath all the
while. A radio that has a callsign, for example one updated from an earlier
version, never opens it by itself. The X6100 and the X6200 show the same guide
(both screens are 800 by 480).
Where: Settings > General > STATION > First-start guide (Start runs it again).

1. Language. The same list as Settings > Display > Language, each language
   by its own name ("(draft)" after one a speaker has not checked yet; a
   name our fonts cannot draw before it is chosen, such as 中文, has its code
   beside it: zh_CN). The choice is taken at once: the screen is built again
   in it, and the guide comes back on this step in that language.
2. Keyboard. Pairs a Bluetooth keyboard, so the WiFi password, the callsign
   and the locator in the next steps can be typed on it; a USB keyboard
   needs nothing here. Put the keyboard in pairing mode, then Scan (16 s):
   the keyboards found are listed, *new* or *paired*. Press yours: the guide
   pairs it, trusts it (it connects by itself at the next starts) and
   connects it, as Settings > Bluetooth > DEVICES does. Many keyboards want
   their pairing key pressed once more at that moment: the line says so.
   One that asks for a code shows it in large digits: type them on the
   keyboard, then its Enter key. Once its keys come, the line says "works:
   type something to try it", and what you type shows under it. Not
   found, or the pairing failed: the line says what to do, and Scan looks
   again. With Bluetooth off, Turn on switches it on (with WiFi off, the
   chip is off: Turn on switches WiFi and Bluetooth on, as the next step
   would). With no Bluetooth on the radio the line says so; Skip goes on
   without a keyboard. Settings > Bluetooth > DEVICES pairs one later.
3. WiFi. Networks opens the WiFi window and turns WiFi on: choose a network
   there, then ESC or GEN brings you back to the guide. The line above
   Networks says whether the radio is connected, to which network and with
   which address. With Ethernet connected, WiFi is not needed.
4. Callsign and locator. Callsign and Locator open the keyboard (on the
   screen, or a USB or Bluetooth keyboard when one is there); Enter or the
   tick key saves. With a GPS that has a fix, a GPS fix line offers its
   locator: Use <locator> sets it.
5. Country. The country you operate from, as Settings > General > STATION >
   Country has it: Country opens the list (the names in the screen's
   language, "-" for none; the MFK goes down it to the last one, Zimbabwe;
   up to v0.3.13 the list stopped scrolling at Tuvalu, issue #310). With a
   callsign, the line From the callsign
   offers its country (from cty.dat): Use <country> sets it. The line under
   it says what the band plan takes now: "Auto, Region 1 from the country",
   from the GPS, the locator or the callsign (see [Band plan](#band-plan)).
   A country chosen here also sets the clock's time zone to the country's
   (the capital's or the largest city's, as the time zone database has it;
   the nearest one of the same time when the list has not that one), but only while no
   time zone was ever chosen (a new card, a factory reset), or the guide set
   it from a country before.
6. Clock and time zone. The clock with the date and UTC, and what set it:
   NTP (over WiFi) or the GPS. Set by either, there is nothing to do. If
   neither did, set the date and time in the fields under it, as in
   Settings > General > DATE / TIME. Time zone sets the zone the clock at the
   top right shows ("From the country" under it when step 5 set it); the
   logs and the digital modes stay on UTC.
7. Done. What is set and what is not (the keyboard by its Bluetooth name),
   the web configurator's address (`http://x6100.local` or
   `http://x6200.local`, or the [network name](#network-name) you gave the
   radio, and its IP address), and where this manual is.

Moving through it:

- The buttons at the bottom: Back, the step's own (Language, Scan or Turn
  on, Networks, Callsign, Locator, Country, Time zone), Skip and Next (Done
  on the last screen). The MFK moves between the controls of a step and its
  press opens one; touch works too.
- Skip goes on without the step: the summary then says "Skipped" for the
  keyboard, WiFi, the callsign or the country while they are not set. One set elsewhere
  (the callsign in Settings, WiFi in the WiFi window) shows as set.
- ESC asks "Skip the guide?" first; a second ESC within 4 seconds skips the
  rest. GEN, or another app, leaves the guide as well.
- Finished, skipped or left, the guide does not come back by itself; a
  message says where to start it again.
- A start that runs on the defaults without saving them ("defaults, not
  saved", see
  [Settings file unusable](#settings-file-unusable-put-aside-defaults-loaded))
  opens no guide: the radio's own settings are still on the card.

### First steps

On a new card the [first-start guide](#first-start-guide) takes you through
steps 1 to 3 (and the language, a Bluetooth keyboard and the country) and
names the web configurator's address.

1. Set your callsign and QTH locator.
   Where: Settings > General > STATION.
   JS8, FT8, WSPR (TX and upload) and the DX Cluster need the callsign.
2. Connect to a WiFi network, for example your phone's hotspot.
   Where: Settings > Wireless > WIFI.
   WiFi sets the clock, and the DX Cluster, the uploads, the web configurator
   and the TCI server need it.
3. Check the clock. FT8, JS8 and WSPR need it right to a second or two.
   Where: Settings > General > DATE / TIME.
4. Open the web configurator from a browser on the same network:
   `http://x6100.local/`, or `http://<radio IP>/` where mDNS names do not
   resolve (see [Web configurator](#web-configurator)).
5. Before your first voice transmission, set the TX level and the
   microphone: see [Setting up the transmitter](#setting-up-the-transmitter).

### Setting up the transmitter

What to set before you go on the air with your voice, and in which order:
the TX level first, because the ALC figures further down assume it is set.
Use a dummy load and a power meter, on a band where you may transmit.

Which settings you have depends on the base, the radio board's own firmware
(see [The baseband](BASEBAND.md)). OpenX6X00
hides a setting the base can't do. The patched base is gdyuldin's
x6100_base_patch, which you install apart from OpenX6X00; Settings > Info >
Baseband shows which base the radio runs.

| Setting | Where | X6100, Xiegu's base | X6100, patched base | X6100, test base | X6200 |
|---|---|---|---|---|---|
| Codec gain | Settings > TX Cal > TX CALIBRATION | - | r3 and later | - | - |
| Band output gain | Settings > TX Cal > TX CALIBRATION | - | r8 and later | - | - |
| IQ offsets | Settings > TX Cal > TX CALIBRATION | yes | yes | yes | - |
| Mic gain | Settings > Audio > MICROPHONE | yes | yes | yes | yes |
| Comp (the ratio) | the MFK 2:4 page | the button (see 4) | yes | yes | three levels |
| Compressor, makeup | Settings > Audio > TX AUDIO | - | r3 and later | yes | - |
| TX filter | Settings > Audio > TX AUDIO | - | r9 and later | yes | OpenX6X00's own base |
| FM pre/de-emphasis | Settings > Audio > TX AUDIO | - | r8 and later | - | - |
| CESSB | Settings > TX Cal > CESSB | - | r12 and later | yes | OpenX6X00's own base |

#### OpenX6X00's own X6200 base

OpenX6X00's current X6200 base is **1.2.4-rfg10**. The previous release,
1.2.4-rfg9, is still available. See
[The X6200's base firmware](#the-x6200s-base-firmware) for how to get and
write either release. A radio on Xiegu's 1.0.7 or older takes Xiegu's 1.0.8
first.

OpenX6X00's own base adds three settings. With Xiegu's base, the radio hides
these settings and sends nothing to the base for them.

- **TX filter** (Settings > Audio > TX AUDIO): the transmitted audio's
  passband, low edge 50-400 Hz, high edge 2000-4000 Hz. 180 and 2900 Hz by
  default, what the base starts with.
- **CW peak** filters received CW at the key tone. Set it in Settings >
  Audio > CW PEAK or hold CW peak on CW 1:2 to adjust Q. On, Q 2.0 by
  default, what the base starts with. The Q goes from 1.0 to 10.0 in steps of
  0.1: higher is narrower.
- **CESSB** (Settings > TX Cal > CESSB): on, 5.0 dB by default, 0.0 to 6.0 dB.
  The base by itself starts with it on at 2.0 dB.

OpenX6X00 sends them to the base each time the base starts; until you change
the first two, that changes nothing. They are the X6200's own settings: a
settings file that comes from an X6100 leaves them as they are.

#### The X6100 test base

The test base is RF.Guru's own
[X6100-Baseband test release](https://github.com/Guru-RF/X6100-Baseband/releases/tag/v0.1.0-alpha.2)
(v0.1.0-alpha.2): Xiegu's V1.1.9 with a compressor/gate, CESSB and an
adjustable TX filter added. It is **TEST ONLY**. On 15 November 2026 it was
written to one X6100, tried into a dummy load with the radio's own power
meter, and Xiegu's V1.1.8 written back, its calibration kept; its spectrum,
its peaks at the start of a transmission and its timing are still to be
measured. Try it into a dummy load first. Its
[TESTING.md](https://github.com/Guru-RF/X6100-Baseband/blob/v0.1.0-alpha.2/TESTING.md)
says how to install it with Xiegu's own system and how to go back; from a
computer, OpenX6X00's writer does both (see
[The X6100's base firmware](#the-x6100s-base-firmware)).

- OpenX6X00 knows it only by its whole version string,
  `V1.1.9 Nov 27 2025,tx1a2-test`, as Settings > Info > Baseband shows it.
  "TEST ONLY, not validated on a radio" stands under it there, and at the top
  of TX AUDIO and CESSB. A short message says so at each start too.
- At each start on it, OpenX6X00 sets the compressor and CESSB off and the TX
  filter to 300-3000 Hz, as the test base starts. Turn on what you test.
- Change these settings while the radio receives. A change goes to the base
  whole, its added processing off for a moment and back on with the new
  settings. One made while the radio transmits waits until it receives
  again. One made just as a transmission starts can still reach the base at
  its start: the test base does not yet take a change all at once.
- After a failed write to the base, a reset of the base or a gap in its data,
  OpenX6X00 sends these settings to it again, in the same order, once the
  radio receives.
- The added processing works in LSB and USB voice only. The TX filter is the
  base's own and works in the other modes too.
- It has none of the patched base's codec gain, band output gain, FM
  emphasis or auto notch: those stay hidden, as on Xiegu's own V1.1.9.
- An older OpenX6X00 runs it as Xiegu's V1.1.9, with the added processing off.

1. **Codec gain** (-25 to +25 dB, 0 by default) is the patched base's
   overall TX level. You set it once, not while you operate. The base's notes
   say to set it so the radio gives 10 W at a 10 W setting. On our X6100,
   which shipped with Xiegu's V1.1.8, r13 gave about 10 % too much at 5 W and
   20 % at 10 W before this. Measure on the second transmission after a band
   change: on ours the first one sometimes had next to no power.
2. **Band output gain** (-6 to +6 dB, 0 by default) is kept for each band,
   the band the radio is on. It evens the bands out where the power is low or
   the ALC high: the codec gain alone left ours apart. With a codec gain of
   -3 dB, the five bands we did (160, 40, 20, 15 and 10 m) came right
   between about -1.3 and +1.2 dB.
3. **Mic gain**, for the microphone you use: Hand mic (20 by default) or
   Built-in (30), 0 to 50; Input chooses between them (Auto by default).
   Speak at your normal voice, with Comp off and CESSB off. If the ALC sits
   high, turn it down. On the X6200 the ALC reading does not follow the audio
   (see [Digital-mode TX level](#digital-mode-tx-level)), so judge it by the
   power reading and by ear: a second receiver, or a recording.
4. **Compressor**, for voice. It brings loud and soft syllables closer
   together, which raises the average power. The X6100's base leaves the
   data modes and CW out of it, and the digital apps transmit in a data mode.
   - **Comp** on the MFK 2:4 page is the ratio: 1:1 is off, the default on
     both radios. From 2:1 to 8:1 it compresses more and more: at 4:1, 4 dB
     more voice above the threshold gives 1 dB more out. On the X6200 the base
     has three levels: 2:1 and 3:1 go as 2:1, 4:1 to 7:1 as 4:1, 8:1 as 8:1.
     On the X6100 the compressor came with the patched base (r3); what Comp
     does with Xiegu's own X6100 base we haven't measured.
   - **Compressor, makeup** (patched base) are two sliders, -15 to +15 dB in
     0.5 dB steps, both 0 by default. They shift the base's own values. The
     first moves the threshold, the level where the compressor starts to act.
     The second, the makeup, is the gain added after it to bring the voice
     back up: with the makeup at 0 a compressor turns the power down, more at
     a higher ratio.

   A careful start is 2:1, the ratio the patched base starts with, and both
   sliders at 0. More makeup means more drive into what follows, so watch the
   ALC as you raise it.
5. **CESSB** (patched base r12 and later; the X6200's:
   [above](#openx6x00s-own-x6200-base)) is for SSB: it clips
   and filters the voice so the average power goes up without splatter. On
   or off (off by default), and a level from 0.0 to 5.0 dB (3.7 by default),
   how far the signal is raised before the clipping. The base's notes give
   2.4 dB as barely audible, 3.7 dB as clean and 4.3 dB as a slightly
   "processed" sound. With the TX level set as in 1 and 2, the ALC should
   mostly read 0.1 to 0.3 or below with CESSB on, and not stay over 1 for
   long. Even at 0 it keeps the peaks from overdriving the final stage, and
   an amplifier after it. Starting at 0 and going up in small steps while
   you listen on a second receiver is the careful way.

The compressor and CESSB both raise the average power, in different ways:
the compressor evens out the syllables, CESSB keeps the SSB signal's peaks
in check. Their effects add up, so turn up one at a time and listen. A
spectrum display on a second receiver or an SDR shows splatter better than
the ear.

The rest, left as it is unless you have a reason:

- **IQ offsets** (X6100, per band, 0 by default) shift the I and Q signals
  of the transmitter, which sets how well the carrier is suppressed. Change
  them only while you watch the carrier on a spectrum analyser or a second
  receiver.
- **TX filter** (patched base r9 and later): the transmitted audio's
  passband, low edge 50-400 Hz (160 by default), high edge 2000-4000 Hz
  (3000). On an X6200 with OpenX6X00's own base 180 and 2900 Hz by default.
- **FM pre/de-emphasis** (patched base r8 and later), for FM.
- **Moni level** (Settings > Audio > MICROPHONE) plays your own transmission
  on the speaker. It is 0 by default: higher, the microphone can pick it up
  again (see [Audio tab](#audio-tab)).
- The digital apps set their own audio level: see
  [Digital-mode TX level](#digital-mode-tx-level).

We haven't tried CESSB or the compressor on the air or into a dummy load
ourselves: the figures in 1, 2 and 5 are from the patched base's notes and
from what we measured with r13 on our X6100 on 24 October 2026. Reports are
welcome (issue #157).

### Buttons and knobs

With all apps visible, the APP button opens eight pages of apps and tools.

| Page | Buttons |
|---|---|
| APP 1:8 | Modes, Cluster, Frequency, RX Recorder |
| APP 2:8 | SWR Scan, Settings, CW Trainer, Mic Shy |
| APP 3:8 | Channels, Bands, GPS / Clock, Screen rec |
| APP 4:8 | CW Keyboard, Propagation, Scanner, Internet radio |
| APP 5:8 | Zello, SVXConnect, AllStarLink, EchoLink |
| APP 6:8 | CB, Weather, D-Star/Fusion, DMR |
| APP 7:8 | HFDL, xOTA Hunter, CW Console, SWL list |
| APP 8:8 | Flights, HF Air Band, Mail, Field Ops |

**Frequency** (F4 on APP 1:8) opens the same MHz entry box as F-INP on the
hand mic or `f` on a keyboard when the frequency is unlocked. Hold
**Frequency** to open [RX / SDR](#web-sdrs). The button works even with
the APP grid open.

With Icon menus on (Settings > Display > INTERFACE, on by default) APP also
opens the same apps as a grid of tiles over these pages, with Walkie and
Birdie Cal besides: the MFK chooses a tile, a press opens it, APP or ESC
closes the grid. Four rows are in sight; the grid scrolls to the rows below
as the MFK goes there (or by a swipe on the touch screen). "APP > CW Keyboard" in this manual is the tile, or the
button on APP 4:8.

Apps you do not use can be taken out of both (issue #351): Settings > Apps
has a switch for each (see [Apps tab](#apps-tab)). The others close up: the
grid has fewer tiles, the pages fewer apps and, with enough hidden, fewer
pages, named for what is left (`APP 1:4`). The page numbers in this manual
are the ones with every app shown.

- Each app has its own button pages, named like `(JS8 1:4)`, as the main
  screen's buttons have theirs (`APP 3:8`, `KEY 1:2`). The first button, the
  page button, goes to the next page; held (1 s, half a second in JS8), it
  goes one page back, from the first page round to the last. The same on
  every bar of more than one page, in every app, and on the touch screen.
  Up to v0.3.13 only the main screen and some apps (JS8, WSPR, PSK, Olivia,
  RTTY, JTTY, RADE, the CW Trainer, Walkie and a few more) went back: held,
  the page button did nothing in FT8, the cluster, SSTV, WeFax, Field Ops,
  NAVTEX/DSC, Settings, the CW and voice messages and the CW Keyboard
  (issue #317).
- The MFK walks the items of an app or a list; a press chooses.
- ESC closes popups and apps.
- A press of VOL does not close menus or apps, and in a text field it types
  nothing. On the main screen a short press works like ESC. With
  [Hold VOL to mark](#waterfall) enabled, a long press while receiving
  opens the marker prompt. See [Controls](#controls).
- A text box (a call, a message, a password) takes Enter as OK. Without a
  keyboard the on-screen keyboard is under it: its Enter, its tick and the
  hand mic's F-INP are OK, its keyboard key (bottom left) closes the box and
  nothing is taken or sent. Up to v0.3.15 the on-screen Enter and F-INP did
  nothing (issue #498). With a keyboard a line under the text says it: Enter
  OK, Esc or the MFK held closes the box, nothing taken or sent. Up to
  v0.3.12 the MFK's hold did nothing there, and a keyboard without an Esc
  key had no way out but OK (issue #280).

#### Controls

On the main screen the main knob tunes, and VOL and the MFK each turn
one control of their own list. The two lines over the buttons say which
control and its value (Settings > Display > INTERFACE > Knob info; with it
off, or while Hide buttons has hidden them, the value shows on the message
line, unless Keep knob lines is on). A filled highlight behind the control name means a turn
chooses another control. Behind the value, it means a turn adjusts that value.

At the next start each knob returns to the control you last chose for it
on the main screen if it is still available and bound to that knob.
Otherwise VOL starts its list at Volume and the MFK at Spectrum Zoom.
Apps and the cluster column can take a knob temporarily.
- A press of the knob switches it between changing the value and choosing
  the control: while it chooses, a turn goes to the next control on its list
  (the name lit), and the next press changes that one again.
- Knob press: next control (Settings > Display > INTERFACE, off by default;
  also on the web configurator's Display page): as on the stock firmware, a
  short press of VOL or the MFK takes the next control on its list, round to
  the first after the last, ready to turn: its value lit on the knob line
  and the mark lit on its button. A long press (from 0.4 s) switches between
  choosing a control and adjusting it. Holding the MFK on the cluster column
  tunes to the spot. With [Hold VOL to mark](#waterfall) enabled, holding
  VOL on the receiving main screen opens the marker prompt instead.
  Volume keeps VOL in walkie mode. A keyboard's Enter and ESC count as
  short presses, as does the MFK press in
  Field Ops while it tunes (that one comes at the release). Up to v0.3.12 a
  press only switched between choosing and changing (issue #282).
- X6200: the MFK has an inner ring. The inner ring chooses the MFK's control,
  the next one or the one before on its list, and the outer ring changes its
  value, with no press. The X6100's MFK has no inner ring: it uses the press.
- X6200, MFK rings (Settings > Display > INTERFACE, Stock by default; also on
  the web configurator's Display page): which of the lower knob's two rings
  is which. Stock, as the maker's firmware: the outer ring is the MFK, it
  changes the value while the value is lit and chooses the control while the
  name is lit, and it walks the items of apps, lists, menus and Settings; the
  inner ring steps the MFK's control on the main screen and sets TX power
  in FT8, JS8, RTTY, SSTV and WeFax. With Swapped the inner ring is the MFK
  and the outer ring steps the control or sets TX power in those apps.
  It changes at once, without a restart, and the MFK of the Remote
  and Panel pages stays the MFK in both. The X6100 has no such row
  (issue #354).
- A keyboard (USB or Bluetooth) on the main screen: the left and right
  arrows turn the MFK and Enter is its press (while the CW line is open,
  Enter sends it); { and } choose VOL's control, [ and ] turn it (in CW
  they are the paddle).
- What is on each list is yours to choose. Hold a value button (RF gain,
  Squelch, the filter edges, RIT, XIT, Spectrum Zoom, WF ref, AGC,
  Comp, IF shift, VOX, PRE, ATT, ATU, Step, Brightness, NB, NR, DNF, the KEY
  and CW values...): each hold steps it from no knob to VOL ("Added to VOL
  encoder"), then to the MFK ("Moved to MFK encoder"), then off again
  ("Removed from MFK encoder"). A mark on the button (a bar on its left edge;
  a line along its top in Black Metal and Total Black) shows which knob it is
  on. A value button that is on no knob has the mark too: it shows the knob a
  press of the button would put it on (next item). In Black Metal and Total
  Black, VOL is amber and MFK is cyan. The line is dim for an unlisted
  control, brighter on the knob's list and brightest on the control the knob
  turns now. Most other themes mark the current control in red. In 1bit it
  has a solid bar twice as wide (see [Themes](#themes)).
- Holding **TX power** sets or clears the [power to log for an amplifier](#logged-power-with-an-amplifier).
- A press of a value button puts it on a knob at once: VOL for Volume,
  Squelch, RF gain, TX power, Brightness and the filter, the MFK for the
  others. A press of an on/off button (NB, NR, DNF, VOX, PRE, ATT, ATU)
  switches it; a press of AGC takes it to the next of Off, Slow, Fast, Auto.
- AGC is on the MFK 2:4 page, PRE, ATT and ATU on VOL 2:2, Step (the tuning
  step, as FST) on the DFL page. On the X6200, if the band has a
  [TX shift](#tx-shift) stored, holding AGC pauses or resumes the shift.
  To change its knob assignment, hold AGC on a band with zero shift.
  On a knob, a turn steps AGC and Step forward
  or back, stopping at Off and Auto, and at the ends of
  [Tuning steps from, to](#waterfall), 10 Hz and 100 kHz by default (the AGC
  and FST keys go round), and switches PRE, ATT and ATU. Up to v0.3.7 AGC,
  PRE and ATT could not go on a knob, and there was no ATU or Step button.
- On DFL in USB, LSB and their digital modes, Filter low and Filter high
  each move one edge by default. Hold F5 (Reset) to toggle BW lock.
  When F5 shows **BW lock ON**, either control slides the whole passband
  at a constant width until one edge reaches 0 or 6000 Hz. The radio
  remembers one setting for all four modes. Filter BW still widens or
  narrows the passband around its centre. In CW and CW-R the filter stays
  centred on the key tone.
- A short press of F5 (Filter reset) on DFL restores the current mode's
  filter to the edges shown on the button, 50-2950 Hz in SSB and the
  digital modes, 0-4000 Hz in AM and NFM, 0-8000 Hz in WFM, 500 Hz around the
  key tone in CW. "Filter reset: ..." says it is done. The other modes keep
  their own filters.
- At first VOL has Volume, RF gain, the filter edges and TX power, and the MFK
  Spectrum Zoom and DNF. Volume never leaves VOL.
- If you assigned any [main screen softkeys](#keys-tab), GEN shows your
  buttons first. GEN then steps through VOL and MFK, as it does by default.
  The standard pages are VOL 1:2 (Volume, Squelch, RF
  gain, TX power), VOL 2:2 (Brightness, PRE, ATT, ATU), MFK 1:4 to 4:4.
- Brightness (VOL 2:2, F2) is the screen's, the one of Settings > Display >
  BACKLIGHT: a press puts it on VOL, and a turn sets it from 0 to 9 and
  keeps it, as Settings does. Turned below the level the screen dims to,
  it takes that level down with it, so the screen never brightens when it
  dims. A turn never puts the light out: the light off (-1) is only in
  Settings. It took the place of Moni level, which up to v0.3.12 was on VOL
  2:2 and is now in Settings > Audio > MICROPHONE; a knob you had put Moni
  level on keeps it (issue #271).

Hide buttons. With Settings > Display > INTERFACE > Hide buttons at After
3 s, After 5 s or After 10 s (Off by default), the five buttons and the two
knob lines over them hide on the main screen once that long has gone by
without a key, and the waterfall shows down to the bottom of the screen.
- Any key brings them back: a front key, a hand mic key, a keyboard key
  (not the hand mic's UP and DOWN set to Tune: they are the main knob). It
  also does its usual job (ATU switches the tuner), except F1-F5: their
  press only brings the buttons back, so a button you can't see is never
  pressed. Press it again to use it. F1-F5 from a browser (the Panel's Keys
  tab, the Screen page) are the same: the first press only brings the
  radio's buttons back.
- A page key (GEN, APP, KEY, DFN, DFL, and V/M on the X6100) brings back
  the page that was hidden when it is a page of its own: with KEY 1:2
  hidden, KEY shows KEY 1:2, and the next KEY goes on to KEY 2:2. Over
  another key's page it shows its own first page, as before (with KEY 1:2
  hidden, GEN shows its first page). Held, it does its long-press action as
  always, and with Icon menus on APP still opens the APP grid. The same
  on the X6100 and the X6200, from the radio or from a browser. Up to
  v0.3.12 the page key also went to its next page at once (KEY on a hidden
  KEY 1:2 showed KEY 2:2; issue #128).
- When the buttons hide automatically, VOL goes back to adjusting volume
  unless you are still pressing it. You can choose another control with
  VOL while the buttons stay hidden.
- The main knob tunes and the buttons stay hidden. VOL and the MFK, turned
  or pressed, leave them hidden too: their control and value show on the
  message line, as with Knob info off.
- Keep knob lines (Settings > Display > INTERFACE, off by default): the two
  knob lines stay on the screen, where they are, while the buttons hide, and
  VOL and the MFK show their control and value there instead of on the
  message line. The waterfall still shows down to the bottom, under them.
  It needs Knob info on. Up to v0.3.12 the knob lines always hid with the
  buttons (issue #128). While the buttons show, a turn or a
  press of VOL or the MFK keeps them a while longer, the main knob does not.
  A keyboard's keys for the knobs (- and =, [ ] { }, the left and right
  arrows, Enter, ESC) count as the knobs.
- Only on the main screen: an app (FT8, RTTY, CW Trainer...), Settings and
  the APP grid keep their buttons, and the walkie screen always shows them.
  After an app closes they hide again once the time has gone by.

**Short presses.** On either radio, open [Settings > Keys](#keys-tab) or
**System > Keys** in the browser. Choose an action for FST, ATU, A/B,
BAND UP, BAND DOWN, AM, CW or SSB. POWER and PTT stay fixed. A change to a
short press leaves the hold alone. A BAND key on Default steps immediately
and repeats while held. An assigned BAND key runs once per press. An app
that uses BAND for its own list keeps it.

**Main screen softkeys.** Give F1 through F5 any of the front key actions
below. For example, put Frequency lock on/off on F1 and APP FT8 on F2.
The buttons show Dial lock and FT8. The labels apply to the physical keys
and their touch buttons. Your row appears at startup and when you leave an
app with GEN. Press GEN again for the normal VOL and MFK pages, even if you
assigned F1. Apps, Settings and Walkie Talkie keep their own buttons.

Choose **Default** for the usual function of a single short press or
softkey. **None** makes that press do nothing. To restore all assignments
in one step, use **Reset defaults** under KEY ASSIGNMENTS or **Reset all
key assignments** in the browser. This includes long presses and hand mic
keys, including UP/DOWN. It leaves the paddle, keyboard and saved dial
locks alone.

**Long presses.** Each button group (GEN, APP, KEY, MSG, DFN, DFL) has a
long-press action, and so has FST, the tuning step key. By default, tapping
FST steps up and holding it steps down. The steps are 10 Hz, 100 Hz, 500 Hz, 1 kHz,
5 kHz, 10 kHz, 25 kHz and 100 kHz; up to v0.3.9 they stopped at 5 kHz (#234).
[Tuning steps from, to](#waterfall) (Settings > Display) narrows them to a
range of them.
To go further at once, type the frequency (F-INP, or `f` on a keyboard).
Where: Settings > Keys > FRONT KEYS, LONG PRESS.

Out of the box:

| Key | Long press |
|---|---|
| GEN | screenshot |
| APP | the RX recorder (the app) |
| KEY | none |
| MSG | RX recorder on/off |
| DFN | speech mode |
| DFL | WF full screen on/off: the waterfall over the whole screen, and back; with the CW decoder's or RTTY's text on the screen, that text over the whole screen too (see [Waterfall](#waterfall)). Up to v0.3.13 DFL had none; a radio whose DFL long press was set in Settings > Keys, to None too, keeps what it was set to. The X6100 hand mic's FIL held does DFL's long press |
| FST | step down |

A key let go while the radio is busy (a band change, an app closing) is a
tap however late the radio reads it. Up to v0.3.12 one read after the long
press time counted as held: a tap of F1 did its long action (#233).

| Kind | Actions |
|---|---|
| Quick | none, screenshot, RX recorder on/off, [RX / SDR](#web-sdrs), screen rec on/off, mute, speech mode, Charger Off/On/Shadow (the [Charger](#general-tab) setting to its next state, shown on the screen, #276), frequency lock on/off, step up, step down, WF mode, WF 3D on/off, WF full screen on/off (the waterfall over the whole screen, and back: see [Waterfall](#waterfall)), CW decoder on/off, CW ZAP (in CW and CW-R, the dial onto the signal the CW Tuner hears, as the CW 1:2 ZAP button; up to v0.3.9 neither was a key action, #196), SWL panel (as the X6100 hand mic's GENE: the broadcast stations on the air within 2 kHz, again the next one), SWL: save channel (as its NW: the station shown saved as a channel; up to v0.3.11 neither was a key action, so an X6200 could not open the panel, #155), ATT on/off, PRE on/off, tuner on/off, tuner tune (transmits a carrier), TUNE ext. tuner on/off (a carrier for a tuner at the antenna, see [TUNE for an external tuner](#tune-for-an-external-tuner)) |
| Digital modes | RTTY, FT8, WSPR, JS8, SSTV, WeFax, NavTex, RADE |
| Tools | Cluster, xOTA Hunter, CW Trainer, Mic Shy, CW Keyboard, CW Console, Mail, Field Ops, Bands, Propagation, Channels, SWL list, Scanner, Internet radio, Zello, SVXConnect, AllStarLink, EchoLink, DMR, D-Star/Fusion, HFDL, Flights, HF Air Band, CB, Weather, RX recorder, SWR Scan, GPS / Clock, QTH grid, Settings |

The hand mic F1 and F2 keys (and the H-22's F3 on the X6200), short and long
press, are set in the same tab, from the quick actions (all but the
screenshot), NR and NB.
Where: Settings > Keys > HAND MIC KEYS.
The other hand mic keys: see [Hand mic](#hand-mic).

Two keys at once. Each key counts on its own: a key pressed while PTT is
held does what it always does, its long press too, and the radio goes back
to receive the moment PTT is let go. Up to v0.3.8 a key let go while PTT
was held (the PTT key on the side or the browser's PTT), a tap say, kept
the radio on the air after PTT was let go, until PTT was pressed again,
and a key held while another one was pressed lost its long press.

Frequency lock. The LOCK key (X6100), the X6100 mic's SPCH key, a
keyboard's Scroll Lock or CapsLock+K, the browser panel's LOCK and any key
given "Frequency lock on/off" in Settings > Keys turn it on and off.
The X6200 has no LOCK key. You can give the action to FST's long press,
as on the stock firmware. Each change says "Dial locked" or "Dial unlocked"
on the screen.

The radio remembers LOCK for each band and mode, including across restarts.
For example, lock the dial on 20 m USB, then select CW on 20 m. CW stays
unlocked until you lock it. Select USB again and LOCK comes back. USB and
USB-D have separate locks, as do CW and CW-R. Both VFOs share the same lock
on the same band and mode. On upgrading, an existing lock goes with the
band and mode the radio starts on. An app's hold is never saved.

Held, the X6100's LOCK key restarts the radio's base board instead, a way
out when the base stops answering: after the long press the screen counts
down "Keep holding LOCK to restart: 4 s", and the restart comes 5 s after
the press; let go before and nothing happens ("LOCK let go: no restart"). On battery
the restart switches the radio off (switch it on again).
While it is on, LOCK shows in the frequency strip, the main knob and F-INP
do not tune, the step mark under the frequency goes and the frequency scale
greys out, and the browser panel, TCI programs, Pat's QSY (Winlink) and Field
Ops' band tune are refused. The band keys, memories, channels (the
CHANNELS window and the hand mic's UP/DOWN on Channels), cluster spots and CAT
still tune: they are chosen, and LOCK is there against a knob turned by
accident. The hand mic's UP/DOWN on Tune are the knob: LOCK stops them.
A channel recalled with LOCK on keeps the dial locked, even if the
channel takes you to another band or mode. Other band or mode changes
bring back the lock saved there.
- LOCK is left of the frequency; in VISION in front of the locator; in Black
  Metal and Total Black on the right, between the other VFO and the A/B
  badge, and left of the frequency while an app window is open. On the
  Walkie Talkie screen it follows the mode ("USB - LOCK").
- FT8, FT4, JS8, PSK, Olivia, JTTY and WSPR hold the frequency the same way
  while they are open. Their own knobs and buttons keep working (in FT8 the
  MFK still picks a station and the main knob moves the TX offset).
- SSTV holds the frequency, the band and the mode while it transmits a
  picture, from "Preparing ... TX" to the end or Halt TX.
- Your lock is apart from the apps' hold: set before an app opened, it is
  still on after the app closes, and an app never turns it on. Up to v0.3.7
  closing the app turned it off.

### Hand mic

The X6100's hand mic and the X6200's H-22 have keys of their own. They work
on the main screen and with an app open, not in walkie mode. A long press is
one second.

| Key | Mic | Press | Long press |
|---|---|---|---|
| 1-9 | X6100 | 1 = 160 m, 2 = 80 m, 3 = 40 m, 4 = 30 m, 5 = 20 m, 6 = 17 m, 7 = 15 m, 8 = 12 m, 9 = 10 m | memory 1-9 |
| 1-9 | H-22 | 1 = 160 m, 2 = 80 m, 3 = 60 m, 4 = 40 m, 5 = 30 m, 6 = 20 m, 7 = 17 m, 8 = 15 m, 9 = 12 m | memory 1-9 |
| the dot | X6100 | 6 m (50 MHz) | |
| 0 | X6100 | 2 m (144 MHz) when available | |
| the dot | H-22 | 10 m (28 MHz) | |
| 0 | H-22 | 6 m (50 MHz) | |
| F-INP (H-22: the red F-INP/ENT) | both | the frequency box, see below | |
| F1, F2 | both | the action set in Settings > Keys > HAND MIC KEYS: F1 steps up, F2 does nothing until it has one | F1 steps down, F2 as set |
| F3 | H-22 | as F2, with its own action (X6200: Settings > Keys > HAND MIC KEYS) | as set |
| UP, DOWN (H-22: the arrow keys) | both | as Settings > Keys > HAND MIC KEYS > Hand mic UP/DOWN has it. Channels (the default): the [channel](#channels) before or after the last one tuned, its name shown (not while an app holds the frequency or the mode; LOCK lets it through). Tune: the frequency one step up or down, as one click of the main knob (see below) | band up or down, with either |
| MODE | both | the next mode: LSB, USB, CW, CW-R, AM, NFM (and SAM, WFM on the X6200) | DIG on or off in SSB, like a long press of the front SSB key |
| V/M | both | the [CHANNELS](#channels) window (not over an app that has the screen) | |
| VOL+, VOL- | H-22 | the RX volume one step up or down, shown like the VOL knob's | held: on by itself from 0.4 s, before the long press, about ten steps a second until let go |
| A/B | H-22 | VFO A/B, like the front A/B key (not while an app holds the VFOs) | this VFO copied to the other one |
| FIL | X6100 | the filter pages, like the front DFL key | the DFL long press action |
| XFC | X6100 | VFO A/B (not while an app holds the VFOs) | |
| SPCH | X6100 | frequency lock on or off | |
| TUNER | X6100 | the tuner on or off | a tuning cycle (it transmits) |
| GENE | X6100 | the SWL panel; again: the next station (on an X6200, give "SWL panel" to a key in Settings > Keys) | |
| NW | X6100 | the station shown in the SWL panel saved as a channel (any radio: "SWL: save channel" on a key) | |

- The frequency box: F-INP (the H-22's red F-INP/ENT) opens it, not while the frequency
  is locked. Type the frequency in MHz with the digits and the dot (the
  H-22's dot key), 7.074 for 7074 kHz; CE (the H-22's HOME) deletes the last
  character. F-INP again tunes to it and closes the box; with nothing typed
  it only closes it. It takes [QO-100](#qo-100)'s frequencies too, 10489.7 or
  2400.2.
- In a list or a text box (the WiFi password) the digits, the dot and CE type
  instead.
- Hand mic UP/DOWN on Tune: each press of UP or DOWN moves the frequency one
  tuning step, as one click of the main knob, as on the stock firmware. Tune
  along a band without looking, counting the presses: with a 500 Hz step,
  three presses of UP are 1.5 kHz up. The key goes the knob's way in all:
  the step of the mode and zoom (FST changes it), no speed-up, the VFO you
  are on, Mode from band plan, LOCK and an app holding the frequency stop
  it, the cluster spot snap holds it on a spot as a slowly turned knob
  (Spot snap hold), and in an app that uses the main knob for itself (FT8's
  TX offset) a press moves that. A press acts as the key is let go; held a
  second it is band up or down instead, and held longer it does not repeat.
  Hidden buttons stay hidden, as with the knob. Up to v0.3.12 UP and DOWN
  always recalled channels (issue #300).
- The H-22's UP and DOWN keys on its side change band like the BAND keys.
- The X6100's hand mic works the same way on either radio. The X6200
  tells it from the H-22 by the codes the keys send.
- A band key selects the printed band unless an app holds the band or
  the radio cannot tune it. For 2 m the X6100 needs a transverter. The
  X6200 can also receive 2 m with the WR12 (see [Band keys](#band-keys)).
- Each key pressed goes into the log as `hand mic: key 0x18 (3)`: its code
  and the key the radio took it for, or "unknown". Not while a text box is
  open, where the digits can be a WiFi password. A key of another mic that
  does nothing: send the log lines of its keys in an issue.

### Keyboard

A USB keyboard, or a Bluetooth one paired in Settings > Bluetooth > DEVICES
(or in the [first-start guide](#first-start-guide)'s Keyboard step), types
in the text boxes and the apps. On the main screen it has the keys for
the knobs (see [Buttons and knobs](#buttons-and-knobs)), `f` for the
frequency box and, in CW, the [CW line](#cw-from-the-keyboard). Scroll Lock
turns the [frequency lock](#buttons-and-knobs) on and off and Print Screen
takes a screenshot, both on the main screen only.

The volume keys (Volume Up and Down: a keyboard's media keys, a Bluetooth
volume knob) step the RX volume as the H-22's [VOL+ and VOL-](#hand-mic), in
every window and in CW too: they are not the VOL knob's `[` and `]`, which
are the paddle in CW. They never type. A keyboard whose media keys are an
input device of their own (most of them) has them read beside its letters.

What `[` and `]` are is set for each device in Settings > Keys > KEYBOARD,
which has a row for every USB or Bluetooth keyboard, knob or macro pad
connected as the page opens (connect one, then open the page): **Paddle in
CW** (the default, as on every keyboard: the VOL knob's keys, and in CW the
paddle) or **Volume**. A device set to Volume never keys the radio: its `[`
and `]` step the RX volume as its volume keys do, in every window and in CW
too, and never type. That suits a Bluetooth volume knob or a macro pad set up
to turn the volume with `[` and `]`. Beside a keyboard, a device set to Volume
is read for the volume only and the keyboard types; alone, it is the keyboard
for its other keys (a knob's `-` and `=` still tune). The choice is kept for
the device (its bus, vendor and product) when it comes back.

The keyboard's layout is set in Settings > Keys > KEYBOARD > Layout: US (the
default, and the only one up to v0.3.9), UK, German (QWERTZ), Swiss German,
French (AZERTY), Belgian (AZERTY), Spanish, Italian, Portuguese, Swedish,
Finnish, Danish, Norwegian, Polish or Czech (QWERTZ). It applies at once, to
the keyboard plugged in and the next ones. With German, Y and Z type as they
are marked, `/` is Shift+7 and `@` AltGr+Q (issue #236). With French or
Belgian, Caps Lock on makes the number row type its digits, as these
keyboards do on Windows: F4ABC types without Shift. Shift with Caps Lock types
the row's own characters (`&`, `é`, `"` and the others) and AltGr's are as
always; up to v0.3.10 Caps Lock only made the letters capitals there, so the
row typed `&`, `É`, `"` (issue #254). Letters with
accents type in the text boxes. Å Ä Ö Ü É Ñ and å ä ö ü é ñ show in every
font (up to v0.3.12 they could be missing; issues #265 and #269); other
accented letters may not show, and CW has codes only for those six.

CapsLock is the keyboard's shortcut key: held, the key pressed with it does
something on the radio instead of typing. Every keyboard has it, small and
Bluetooth ones too, which often have no F keys, or only with Fn.

| CapsLock + | Does | Where |
|---|---|---|
| L | Log a QSO: in CW the line typed in the [CW line](#cw-from-the-keyboard), not sent; else the [quick QSO log](#quick-qso-log)'s box opens | main screen |
| K | The [frequency lock](#buttons-and-knobs) on or off, as Scroll Lock | main screen |
| P | A screenshot, as Print Screen | everywhere |
| S | Settings | main screen |
| F | The frequency box, as `f`, also in CW, where `f` goes into the CW line | main screen |
| 1 to 5 | In CW, the MSG > CW messages 1 to 5, keyed from the [CW line](#cw-from-the-keyboard) | main screen |
| 1 to 8 | The first eight MSG > CW messages, in list order | [CW Console](#cw-console) |
| 1 to 8 | [JTTY](#jtty)'s macros F1 to F8, as their buttons | JTTY |
| 1 to 6 | [RTTY](#rtty)'s macros, as their buttons | main screen in RTTY |
| Up, Down | The next band up or down, as the [BAND keys](#band-keys) | main screen |
| Space | PTT on, and at the next press off (below) | on: main screen; off: everywhere |

- Main screen: no app, Settings, list or text box open, not in [Walkie
  Talkie mode](#walkie-talkie-mode). Elsewhere these chords do nothing, and
  type nothing: in walkie mode CapsLock+Space keys nothing (it still lets go).
  RTTY receives on the main screen, with no window of its own: there the
  chords work, and CapsLock+L logs the QSO as RTTY. There a letter or digit
  typed opens RTTY's line to send, with it in (see [RTTY](#rtty)).
- The keys count by their place on a US keyboard, whatever the Layout. The
  letters are in the same place on AZERTY and QWERTZ keyboards; on an AZERTY
  one CapsLock+1 is the key marked & and 1. The CW paddle keys (`[` and `]`
  on a US keyboard) stay in their place too.
- A chord's key is never typed, in the CW line, the quick log's box or a
  text box neither, and Caps Lock stays as it was, on or off. The
  keyboard's Caps Lock light can come on while CapsLock is held, and goes
  back when the other key goes down.
- A chord acts once a press: held, it does not repeat (one band a press).
- CapsLock tapped alone, nothing pressed with it, is Caps Lock as before:
  it turns when you let it go. Shift, Ctrl and Alt work with it as usual.
- A key with no chord (A, Q, 9, Enter) pressed while CapsLock is still
  down, as the first key, is fast typing: Caps Lock turns and the key
  types. A chord's key typed that fast is the chord: let CapsLock go first.
- The keyboard's keys keep the screen lit, as the radio's own do. On a
  dark screen (Settings > Display > BACKLIGHT > Screen off) or the
  [screensaver](#screensaver) the first chord only brings the screen back,
  press it again; a key typed on a dark screen types as usual, on the
  screensaver it only brings the screen back (held, it does not repeat).

PTT from the keyboard. CapsLock+Space keys the radio as its PTT key does,
with the same refusals where the radio may not transmit, the 0 W hold, the
SWR protection and the stuck TX watch; in CW it keys the carrier, as the
PTT key does. The screen says `PTT on: CapsLock+Space for off` and shows TX
as for any transmission (the TX panel, or the power and SWR in the S-meter
box). CapsLock+Space again lets go, from any screen: a window opened while
on the air does not keep the radio there. While it is on the screen stays
lit.

- It follows the radio. Let go another way (the PTT key, the SWR
  protection, CAT), the next CapsLock+Space keys again: the screen says
  `PTT off: CapsLock+Space for on`, after the SWR protection's or the band
  stop's own message.
- A press where the radio may not transmit keys nothing ("No TX on ...").
  A key that has not got the radio on the air after 2 s, or a radio back on
  receive by itself, is let go: `PTT off: not on the air`.
- The keyboard unplugged, or its Bluetooth link lost, lets go: `PTT off:
  keyboard gone`. A Bluetooth link can take some seconds to count as
  lost. A wireless keyboard whose USB receiver stays plugged in is not
  seen as gone when the keyboard itself goes quiet (a flat battery, out of
  range): the three minutes below end it then.
- No data from the base for 3 s while it is on lets go: `PTT off: no data
  from the base`. Without it the radio has no SWR protection and no power
  reading.
- As the PTT key does, it gives control to the radio's operator: a browser
  or a TCI client neither keys nor takes control while it is on.
- It lets go three minutes after it keyed, as the browser's PTT does:
  `PTT off: three minutes on the air`. CapsLock+Space keys again for three
  more.

Up to v0.3.8 the keyboard's F keys did some of this: F1-F5 keyed the CW
messages in CW, F10 logged the CW line, F9 opened Settings, F1-F8 sent
JTTY's macros, and F4 was Start in the CW Trainer and Edit in MSG > CW
(Enter still does both). They do nothing now, and neither do PgUp and PgDn.
Up to v0.3.8 this Manual had PgUp and PgDn for the band and Scroll Lock for
the lock, and the code Print Screen for a screenshot, but none of the four
did anything on the radio.

On the bench X6200 (5 Nov) the CapsLock chords and the PTT toggle worked,
with a USB keyboard; checked in the host tests (`tools/keyboard`) and on
the PC build too. Not tried on an X6100 yet, nor the Caps Lock light and a
Bluetooth keyboard's link lost.

#### Quick QSO log

A QSO logged from the main screen in any mode, the waterfall and the spots
on it still in view: CapsLock+L, or the Log QSO button (KEY until the page
reads CW 1:2, then F5), opens a one-line box near the top,
`Call [sent [rcvd]]:`.

- Type the call, then the report you sent and the one you received, and
  press Enter: `F4ABC 59 57`. A report left out is 59, 599 in CW. Esc
  closes the box without logging. Field Ops' Log QSO takes the same order.
- A key of the buttons under the box (F1 to F5, GEN, APP, KEY, MSG, DFN, DFL
  and VM) closes it as Esc does and does nothing else; PTT and the band and
  mode keys work with the box up. Up to v0.3.13 such a key acted under the
  box, and on a radio without a keyboard the box could stay until the radio
  was turned off (issue #381).
- More can follow, each after a comma: the name, the QTH with its locator,
  and a comment: `F4ABC 59 57, Jean, Paris JN18du, Nice signal`. Each may be
  empty or left out (`F4ABC 59 57, , JN18`). The QTH's last word is the
  locator when it has a locator's shape (4 or 6 characters); the comment is
  the rest of the line, commas and all. They go into the log as ADIF `NAME`,
  `QTH`, `GRIDSQUARE` and `COMMENT`, and so to [Wavelog](#wavelog). The box
  takes 64 characters. Field Ops' Log QSO takes them too, after the call,
  the reports and their reference (issue #195).
- In CW and CW-R the box starts with the [DX call](#cw-decoder) shown on
  F4, including any correction you made. It takes priority over a cluster
  spot. In RTTY the decoder offers only a received call. Switching to SSB
  leaves the CW call behind.
- With the dial on a [DX Cluster](#dx-cluster) spot, the box opens with the
  spot's call in it, however you tuned there, the main knob too: within
  1 kHz of a spot the waterfall marks in SSB, AM and FM, within 200 Hz in CW
  and the data modes. With two calls or more that close it offers none, as on
  a busy band the call might not be the one you hear, unless one of them is
  a spot you tuned to with the MFK (in the Cluster app, on the cluster column
  or on an alert). A spot tuned with the MFK is also offered while the radio
  is within 3 kHz of it and no other spot is on the dial. In CW this applies
  when DX call is empty. Up to v0.3.11 only a spot tuned with the MFK was
  offered. When the spot's comment has an activity
  reference (a POTA park US-1234, a SOTA summit G/LD-001, a WWBOTA bunker
  B/G-0070, a HOTA one RO-H0390, a WWFF one ONFF-0123) and you log that call
  there, the reference goes into the QSO: ADIF `SIG` and `SIG_INFO` (and
  `POTA_REF` for a park), `SOTA_REF` for a summit, so Wavelog has it for
  your side as a hunter. The radio says it too:
  `QSO logged: EA2ABC 59 57 SSB US-1234`. Up to v0.3.9 the box opened empty
  after a spot (issue #245).
- The radio says `QSO logged: F4ABC 59 57 SSB`. The QSO goes into the day's
  log, `/mnt/field/logs/YYYYMMDD.adi` (a file a UTC day), with the time, the
  radio's frequency and its mode (SSB in USB and LSB), never into a Field
  Ops activation's log. The web configurator's Logs page lists it, and
  [Wavelog](#wavelog) gets it when it is set up.
- With a keyboard no on-screen keyboard opens. Without one the on-screen
  keyboard does (the Log QSO button).
- In CW, with a line typed in the [CW line](#cw-from-the-keyboard),
  CapsLock+L logs that line the same way instead of sending it, and the box
  does not open. With nothing typed it opens the box. Up to v0.3.8 F10 logged
  the line.

## Updating the firmware

The radio updates itself: Settings > Info > Update, or the Update page of the
web configurator (System > Update).

- Check asks GitHub for the latest release. Its files are attached after it
  is published; until this radio's update is there, Check says "vX is out,
  its update for this radio is not there yet. Check again later." rather
  than "Up to date", and after a day without it "vX has no update for this
  radio" (a release for the other radio only) (#760). Install downloads its update
  bundle (the GUI and its FT8 library, the web pages, the helpers and their
  data, about 14 MB),
  checks every file against the project's signature, puts the files in place
  with the previous ones kept, and restarts the radio software: the screen
  goes dark for a few seconds. Settings, logs and everything on the DATA
  partition stay as they are, your own [boot picture](#boot-picture) too.
- The new version is "pending" until it has run a minute; then it is
  confirmed. If it does not stay up for a minute three times in a row, the
  start loop puts the previous version back by itself. A power cut during the
  install is undone the same way at the next start.
- A version taken back is said once on the screen at the next start, on two
  lines: which version went back to which, and why. Up to v0.3.10 nothing on
  the screen said so.
  - "v0.3.12 taken back to v0.3.11", "it did not stay up (3 starts)": the
    start loop's step back above.
  - "it could not use the settings": the new version came up on the default
    settings (see
    ["Settings not usable by this version"](#settings-file-unusable-put-aside-defaults-loaded))
    and was not confirmed.
  - "its install was cut short": the power went during the install.
  - "by hand": the web page's button below.
  - The web Update page shows it as one sentence in red ("Update v0.3.12
    taken back to v0.3.11: it did not stay up a minute in 3 starts") under
    Previous version, Last update, with its date, until the next install. So does
    `x6100-update status` over SSH, in "last" ("text", and "reason": starts,
    settings, interrupted or hand).
  - A step back to v0.3.10 or earlier shows nothing on the screen: those
    versions know nothing of it. Their web page shows the reason as before.
- The web page can also take a bundle file (`OpenX6X00-x6100-vX.Y.Z-update.tar.gz` or `OpenX6X00-x6200-vX.Y.Z-update.tar.gz`
  from the releases page) for a radio without internet, and has a button to go
  back to the previous version by hand.
- Going back from v0.3.7 to v0.3.6 (that button, or v0.3.6's bundle): the
  radio first turns [Tailscale Funnel](#tailscale-funnel) off and takes its
  funnel, and any set up by hand, out of tailscaled. v0.3.6 knows nothing of
  Funnel: tailscaled would keep the funnel, and v0.3.6's TCI and browser
  remote would take connections from the internet without a key.
  - When it cannot make sure of that within half a minute (tailscaled not
    answering, or not connected: no internet, or waiting for a login, when
    it keeps the funnel for when it connects), it does not go back, and the
    page says why: turn Funnel off, or Tailscale itself, wait until it says
    Off, and try again.
  - Funnel is then off when you come back to v0.3.7: turn it on again there.
  - The step back the radio takes by itself after three failed starts tries
    the same for a few seconds, and goes back whatever came of it.
  - This was checked against a stand-in of tailscaled, not on a real
    tailnet.
- The FT8 library (`/usr/lib/libft8.so`) comes with the update since v0.3.9.
  Before, an X6200 kept the one of its card image (ft8_lib 117022b on the
  images up to v0.3.8), with which a CQ with a compound or long call (see
  [FT8 and FT4](#ft8-and-ft4)) went out as free text or as a hash
  (`CQ <...>`), or not at all. Going back to v0.3.8 with the button puts the
  card's library back; v0.3.8's bundle leaves the new one, which v0.3.8 runs
  with as the X6100 always has (the two have the same interface).
- Every paired browser pairs again on v0.3.6, since v0.3.7 keeps only a hash
  of each browser's key: Forget all (Settings > General > BROWSER REMOTE), on
  either version, before pairing, so that the first browser paired is the
  admin again.
- The bundle is signed; a bundle not made by the project is refused. (For
  building your own: `tools/update/mkbundle.py`, the key in
  `rootfs/usr/share/x6100/update.pub`; a radio with `/mnt/update/allow-unsigned`
  takes unsigned bundles.)
- What the updater cannot change comes with a card image: the kernel, its
  modules (the WiFi driver), U-Boot, the partition layout. The radio says when
  a release has a new card image for it:
  - Check: "vX is available, with a new card image", and a message saying what
    the image brings. Install still updates the radio software; the image is
    written when convenient.
  - After the update, Settings > Info > Update and the web Update page say
    "New card image for this version: ..." until the new image is on the card,
    and the radio says it once at the first start of each version.
  - Writing a new image keeps the settings and logs on the DATA partition (see
    [Install](#getting-started)), and leaves alone one that went bad when it
    finds what is left of it (see
    [no DATA drive](#on-a-pc-the-card-has-no-data-drive-only-an-unknown-partition));
    download the Backup first all the same.
  - How it knows: every card image carries its level for its radio in
    `/etc/openx6x00-image`, which no update touches, and each version lists the
    level it wants in `/usr/share/x6100/image-required`. Images up to v0.3.3
    have no stamp and count as level 1.
- On a multiboot card (several systems behind a boot menu, made with SQ6RT's
  [Xiegu Multi-Boot](https://github.com/TomekR1/Xiegu6x00-Multi-Boot) app):
  - The update above works as on a card of its own: it replaces files of
    this system only, never a partition, the menu or the other systems.
  - A new card image does not go onto the card: written there, it erases the
    boot menu and the other systems. Rebuild the card in the app instead,
    with the new version and "Carry the settings over from the old card"
    ticked.
  - The radio says so itself: the message at the start ("New card image: use
    Multi-Boot"), Settings > Info > Update ("New card image for this
    version, rebuild the card with Multi-Boot: ...", after Check "vX is out;
    for its card image rebuild the card with Multi-Boot: ..."), and the web
    Update page, in a Multiboot card line with the app's link.
  - How it knows, at each start (`/etc/init.d/S01multiboot`, into
    `/tmp/x6100-multiboot`): `x6100mb=` on the kernel's command line (the
    menu of the CX8ANM edition's fork of the app), the system on another
    partition of the card than its second, or `bootmenu.env` on the card's
    first partition. Our own card has none of these. `x6100-update status`
    over SSH shows it in "image" ("multiboot", "multiboot_how").
  - From the CX8ANM edition of OpenX6X00 (condoruy). Checked on a PC only
    (`make -C tools/multiboot test`), not yet on a radio with such a card.

### The X6200's base firmware

The X6200's window and checks (the X6100's base:
[below](#the-x6100s-base-firmware)). The update above brings OpenX6X00; the
base, the radio board's own firmware from Xiegu, is updated apart from it,
and Xiegu's way takes its own system (two card swaps and its UPGRADE menu,
see [The baseband](BASEBAND.md)). Here it is
done while OpenX6X00 runs, with Xiegu's own steps: the writer does on the
radio what Xiegu's app 1.0.8 does from MENU > SYSTEM > UPGRADE. More, and how
it was worked out and tested: [tools/base_update](../tools/base_update/README.md).

Where: Settings > Info > Base firmware > Open.

- The top line: the base the radio runs, and its supply now. The next: what
  the last check found on xiegu.eu and on GitHub, NEWER when there is
  something to go to.
- The list: every release, HERE when its file is on the card
  (`/mnt/base_update`), ON XIEGU.EU or ON GITHUB when it can be fetched,
  `<- NOW` on the one the base runs. Files are told apart by their SHA-256, not
  their name or date. The base files of Xiegu's own system on the internal
  memory are copied there the first time (1.0.7 of January 2026 is Xiegu's
  factory build, not on xiegu.eu). A `.xgf` of your own put there is listed as
  UNKNOWN, and a release a check found that the list does not have as new. The
  MFK chooses.
- `OpenX6X00` in the list is OpenX6X00's own base, from its
  [releases on GitHub](https://github.com/Guru-RF/X6200-Baseband/releases). The
  X6200's card image already has the file of the latest one in the list: opening
  this window copies it to `/mnt/base_update`, so it is HERE without a download.
  On a radio updated in place (Settings > Info > Update), Get fetches it. To go
  back to Xiegu's base, choose 1.0.8 in this list and Flash. Get fetches it from
  xiegu.eu when the file is not on the card.
- A file named as OpenX6X00's own (`x6200_bb_fw...`) that is not one of its
  releases shows REFUSED and can't be written: another build, or a damaged
  copy. OpenX6X00's base comes from gdyuldin's x6200_bb_fw; gdyuldin's own
  builds of it are not offered, and are refused under that name.
- **Get** (F2): the chosen release. One of Xiegu's from xiegu.eu: its update
  zip is streamed and only the base file kept, so the card needs no room for
  the 370 MB; about two thirds of it come down, some minutes on WiFi. One of
  OpenX6X00's own from GitHub: its `.xgf`, 0.7 MB. It is kept only when its
  SHA-256 is the list's, or, for a release newer than the list, the one in the
  `SHA256SUMS` of that release. Anything else is not kept, and the window says
  so.
- **Check** (F3): xiegu.eu's downloads page and OpenX6X00's own releases on
  GitHub read now, whether the daily check below is on or off. When one of the
  two does not answer, the window says so and the other is read all the same.
- **Flash** (F4): what it is about to do, Xiegu's power conditions and the
  supply now; then **FLASH NOW** writes it (an unknown file asks once more,
  UNKNOWN: OK?). About half a minute: the window shows the writer's steps,
  every kernel message and the base's serial port once a second.
- **Xiegu's 1.0.8 comes first.** A base older than 1.0.8 is offered Xiegu's
  1.0.8 and nothing else, in this window and in the notice at the radio's
  start, and takes no other file. Get it, Flash it and switch the radio on
  again. Once the base runs 1.0.8 or newer, the whole list is there, with
  OpenX6X00's own base. A base whose version could not be read counts as an
  older one.
- **Nothing is written under 13.0 V.** `ext` in the top line is the supply at
  the DC input. Under 13.0 V, and on the battery alone (`ext 0.0 V`), Flash
  says so and writes nothing, 1.0.8 included. Connect a 13.8 V supply of 3 A
  or more, then Flash again. Only Recover, below, goes on without a reading:
  a base without its firmware sends none, so leave the supply connected.
- These two also hold for a write from a computer over SSH.
- Then wait: "the base's firmware is running" ten seconds after the write,
  and about three minutes later "the base stopped its stream: it is switching
  the radio off". The radio switches itself off. **Switch it on again**: it
  runs the new base. The window keeps the log (`/mnt/base_update.log`) and
  shows its end when opened again.

**Daily base check** (Settings > Info, under Base firmware): **off by
default**, so the radio asks xiegu.eu and GitHub nothing about a base until you
do (Get or Check). Turn the switch on and, once online, the radio reads
xiegu.eu's X6200 downloads and OpenX6X00's own base releases on GitHub once a
day (the first look within ten minutes), says on the screen, once, when a newer
base is out, and Settings > Info shows it next to Base firmware. It never
downloads or writes one by itself. Turn the switch off and it stops; the
setting is kept with the others.

- As Xiegu asks for its own update: a 13.8 V supply of 3 A or more and the
  battery out, and the radio not switched off while it writes. The window
  shows the supply. Without one, or under 13.0 V, Flash writes nothing, as
  above: `ext 0.0 V` is a radio on its battery alone.
- **From Xiegu's 1.0.7 or older, write 1.0.8 first**, switch the radio on
  again, and write OpenX6X00's own base from there. OpenX6X00's own files are
  longer than any of Xiegu's. Two radios that went to one straight from 1.0.7
  went dark during the write and stayed dark (issues
  [#775](https://github.com/Guru-RF/OpenX6X00/issues/775) and
  [X6200-Baseband #11](https://github.com/Guru-RF/X6200-Baseband/issues/11)).
  No radio known to have started from 1.0.8 stayed dark. The cause is not
  known yet.
- Any release can be written, older ones too: 1.0.8 to 1.0.7 and back has
  been done.
- A write that fails after the erase leaves the base without its application:
  **Recover** writes it again (the base's bootloader is not erased). Do not
  switch the radio off before. When the radio itself went dark, Recover is out
  of reach: see
  [The radio stays dark after a base write](#the-radio-stays-dark-after-a-base-write).
- Each radio its own files: the writer knows the radio by its device tree,
  writes only that radio's files, and refuses a file named for another radio
  even when asked to take an unknown one.

From a computer over SSH, the same steps: `tools/base_update/fetch.sh`
(`fetch.sh ours` for OpenX6X00's own), then `tools/base_update/build.sh` and
`tools/base_update/flash.sh root@<radio> --check` or `--flash` (`--to 1.0.7`,
`--to 1.2.4-rfg3`, `--file FILE.xgf`, `--recover`).

#### The radio stays dark after a base write

For an X6200 that went dark while its base was written and no longer starts:
the logo turns green, for a second or for half a minute, and flashes red
again, with the card in or out (issue
[#775](https://github.com/Guru-RF/OpenX6X00/issues/775)). The base's firmware
is what starts Linux. While it is incomplete no card is read, and Recover,
which needs the screen or SSH, is out of reach. The base's own bootloader is
still there, as a base write does not erase it, and it answers on the radio's
DEV port.

This is only for such a radio. On one that starts, leave the bootloader's menu
alone.

gdyuldin, whose firmware OpenX6X00's own base comes from, has brought back a
base with broken firmware this way several times, on an X6200 of hardware
version 1.0.0. After a write that was cut off, one owner has reported it, for
one radio (issue [#787](https://github.com/Guru-RF/OpenX6X00/issues/787)): see
**In the updater**, below.

1. Connect the DEV port to a computer with a USB cable. Two serial ports
   appear on the computer. For both owners in #775 the base is on Serial B.
   Serial A is Linux, and silent on such a radio.
2. Open the base's port in a terminal program at 115200 (PuTTY: Serial, Speed
   115200). The bootloader's text there begins with
   `XIEGU/VS bootloader started` and a date, and it waits at
   `Wait Power KEY...`.
3. Hold POWER until the radio tries to come on. Press Enter in that window
   within about two seconds, while it prints
   `Boot in 2 s, Press ENTER to break`. After `Normal booting...` it is too
   late: try again.
4. Go by the words that come up, not by the numbers in front of them. Another
   bootloader may have another line at 2.

| The base's port shows | Seen on | What to do |
|---|---|---|
| A menu with `Start IAP` (`2. Start IAP` there) | gdyuldin's X6200 | Choose `Start IAP`: that is the bootloader's updater |
| A menu with only `Erase app flash`, `Reboot` and `Exit` | One radio in #775 | No way from this menu into the updater is known: see below |
| No menu, but `Invalid msp address(F0000000), goto IAP mode`, `IAP started` and `IAP wait connection` | The same radio, later | Choose nothing: the bootloader found no firmware it can start, and its updater is already running |

Which bootloader has which menu is not known. One radio in #787 printed
`XIEGU/VS bootmenu Jan 11 2025 12:46:45`, then `1. Erase app flash`,
`2. Start IAP`, `3. Reboot` and `4. Exit`. Another report of that date says
`XIEGU/VS bootloader started`, and two working X6200s showed no menu.

**With only Erase, Reboot and Exit:** do not choose `Erase app flash`. It takes
firmware away and puts none back. `Reboot`, `Exit` and switching the radio off
are safe: the firmware is incomplete already, and the bootloader is not part of
what a base write erases. They do not repair the base either.

**In the updater** the bootloader waits for the file. One owner got a radio
back from here (#787). This is what they did on that one radio, not a method
known to work on others:

- The battery was connected, and the SD card with OpenX6X00 was in the radio.
- In the bootloader's menu they chose `Start IAP`. The radio's screen came up.
- There they opened System, then Firmware update. The `.xgf` file was already
  listed.
- They chose Update, and the radio came back.

These are menus of Xiegu's own system, not of OpenX6X00.
[Their photo](https://github.com/Guru-RF/OpenX6X00/issues/775#issuecomment-8286072933)
after `Start IAP` shows that screen, with `BASEBAND DISCONNECTED` and 13.6 V
on it. The Firmware update they used is not in that photo.

When the radio's screen stays dark instead, this is where the written
steps end. How gdyuldin sends the file from the computer is not written down
anywhere we know of, so it is not here either. The updater does not start an
XMODEM transfer by itself (#775). Type nothing there: it takes single letters
as commands, and one of them erases. The radio can be switched off.

Please add to #775 the first line your bootloader prints and its menu exactly
as it shows it, numbers included. The missing steps come here once they are
known. When the computer finds no serial port and the radio never shows a
light, USB cannot recover it: it needs repair by Xiegu or your dealer.

### The X6100's base firmware

From a computer over SSH only: the X6100 has no Base firmware window and no
daily check, and Xiegu's X6100 base files come with Xiegu's X6100 updates (keep
the one your radio runs; none is fetched here). The same writer as the
X6200's, the X6100's way into its base's bootloader: the Morse key line held
low while the base is reset, as Xiegu's own X6100 updater does. More in
[tools/base_update](../tools/base_update/README.md#the-x6100).

- `tools/base_update/build.sh`, then
  `tools/base_update/flash.sh root@<radio> --check --file FILE.xgf`: reads
  only, the file and the base's version.
- `--dry-run --file FILE.xgf`: into the base's bootloader and out again,
  nothing erased or written. Try this first.
- `--flash --file FILE.xgf`: asks for FLASH to be typed, stops the GUI,
  writes (about 15 seconds), starts the GUI again. The base starts its new
  firmware by itself; the radio does not switch itself off.
- Files known by their SHA-256: Xiegu's V1.1.8 and V1.1.9, and RF.Guru's
  [test base](#the-x6100-test-base) with `--test-ok` (TEST to be typed).
  An X6200 file is refused.
- As Xiegu asks: a 13.8 V supply of 3 A or more, the battery out, and the
  radio not switched off while it writes.
- See to the supply yourself: on an X6100 the writer does not check it, nor
  which version the base runs. Those two rules are the X6200's. gdyuldin's
  patched base r13 reports its supply as 0 V, and is written over like any
  other.
- Checked on one X6100 on 15 November 2026: the test base written and
  Xiegu's V1.1.8 back, the base's calibration the same after each.

## Main screen

### Web SDRs

Press and release **APP**, then hold the button labelled **Frequency** for
one second. With all apps visible, that's F4 on the first APP page. Look
on the bottom bar, even when the icon grid is open. You can also assign
**RX / SDR** to a front key in **Settings > Keys**.

The **RX / SDR** shortcut appears on the right of the waterfall when
you have added a receiver or a web receiver is currently selected.
With a pointer, tap or click it to open the list.

Turn the MFK to move between buttons and press it to choose. The list
scrolls as you turn. **Radio** is first and is selected every time the
radio starts. Connect to WiFi or Ethernet to listen to a web receiver.
Two UberSDRs are already in the list.

| Name | Receiver URL |
|---|---|
| TEL | https://on6ure-tel.tunnel.ubersdr.org/ |
| BTL | https://on6ure-btl.tunnel.ubersdr.org/ |

Choose a name to listen on the speaker. The remote dial starts at the local
frequency. Turn the main knob to tune, or select the frequency to enter Hz.
Choose **Step** to change the step and the mode button to cycle through USB,
LSB, AM and FM. VOL sets the volume. Choose **Receiver** to compare another
receiver at the same frequency. The local VFO stays where you left it.

**PTT is disabled while a web receiver is selected**, including while
connecting or disconnected. Choose **Reconnect** to try again, or **Radio**
to stop listening and return to local audio and the local VFO. On OpenWebRX
the frequency must be within the current receiver profile. On WebSDR it
must be in one of the bands the site offers. If the screen says **Outside
receiver band**, change the frequency and choose **Reconnect**.

To program a receiver, choose **Add SDR**. Press **Kind** to cycle through
KiwiSDR, Web-888, UberSDR, OpenWebRX and WebSDR. Enter a **Name** and the
receiver's base **URL** including `http://` or `https://` and any port or
path. Choose **Save**. The list holds up to 32 receivers. **Delete** followed
by **Confirm?** removes an entry, including TEL or BTL.

**Callsign** and **Password** are optional. For a private KiwiSDR or
Web-888 channel enter the listener password and, if required, your callsign.
UberSDR accepts a bypass password. WebSDR uses the callsign as the listener
name. Use HTTPS where available. HTTP sends credentials in clear text.
The list is a private file on the card, excluded from the web Files page.
Anyone with the card can read it.

### Band keys

The BAND keys (and the hand mic's long UP/DOWN, a keyboard's CapsLock+Up and
Down, the Walkie Talkie's Band buttons, the browser panel) step through the
active bands of the band list, from the frequency up or down.

Under **Settings > General > Station**, **Band keys follow current mode**
and **Main dial follows mode** are separate options. Both start off.
Enter group names in the web configurator under **Frequencies > Bands**.
Under **Settings > General > Station > Band group** on the radio,
choose a name, **None** for ticked bands with a blank Group, **All** for
ticked bands with any group name, or **Default (no filter)** for every
ticked band.
If the group is renamed or emptied, the keys report that no bands are
available. Select the new group or **Default (no filter)** to resume.

With mode following on, the BAND keys remember separate SSB and CW
frequencies per band and VFO. They skip a destination saved with split on
and no TX shift, keeping its two VFOs together. The main dial skips split
destinations and follows matching segments of the built-in plan. Outside
that plan the dial tunes normally, including on CB and through a transverter.

At a crossing the dial leaves room for the TX filter on the occupied side
of an SSB signal and a key tone on both sides of a CW carrier. A segment
too narrow for that margin is skipped. These are tuning aids. Check the
occupied bandwidth and local operating limits before transmitting.

- A BAND key steps on the press, as on the stock firmware, and held it goes
  on: the next band half a second later, then one every 0.3 s, until it is
  let go. Up to v0.3.12 the step came on the release, so it felt late, and a
  press held past one second (the long press time) did nothing, nor did a
  tap the radio read late while busy (just after a band change, a quick turn
  of the knob, an app closing) (#233). An app with its own band list (FT8,
  WSPR, PSK, Olivia, JTTY) steps through it the same way. The browser's
  screen keys work like the radio's.
  A press that still seems to do nothing now and then: Settings > Info >
  SYSTEM > [Load meter](#info-tab) shows whether the radio was busy at that
  moment.

- They skip a band the radio cannot tune: 4 m (70 MHz), 2 m and 70 cm,
  unless a transverter that is on (Settings > General > TRANSVERTERS) or, on
  the X6200, the WR12 covers it (see [WR12 receiver](#wr12-receiver-x6200)).
  The band plan strip, Birdie Cal and the browser panel's band list leave them
  out the same way.
- Both transverters are off by default, on the X6100 too: up to v0.3.8 the
  X6100's two were on, and 2 m and 70 cm were on its band keys (see
  [Amateur bands only](#amateur-bands-only)). An X6100 left on 2 m or 70 cm
  whose transverter is now off starts on the band below that it can tune (6 m
  with the default band list).
- 60 m (5351.5-5366.5 kHz, WRC-15) is on the band keys, between 80 m and
  40 m. It opens at 5.360 MHz in USB, the sideband used there. A radio
  updated from an older version gets it too, unless a band of its own already
  covers part of it (a "60m CW" added on the web page). Whether the base lets
  you transmit there is the base's own band plan: both bases list a 60 m band
  around it. Not tried on the air yet.
- A band with no mode saved opens in LSB under 10 MHz and USB above, USB on
  60 m; on the X6200 wide FM on FM broadcast, AM on the airband and NFM in
  what only the WR12 receives.
- A band opens on the frequency last used there. One saved there that lies
  outside the band (VFO A tuned by CAT while VFO B was in use, or the band's
  edges moved by another band plan region) opens at the band's start. Up to
  v0.3.8 the radio went to that frequency: 40m chosen put the dial on 20m,
  and the next key went on from there, so the BAND keys and the browser's
  BAND buttons could step between 20m and 30m only, until the other bands
  were tuned by hand (#168). With Independent VFOs, VFO B on a band it had
  not been on yet did the same (see below).
- Tuned into another band (the knob from 7.040 in 40m SSB to 7.039 in 40m
  CW, or a frequency from CAT, TCI, a spot or an app), the radio is on that
  band: the VFO you tune keeps its frequency and takes the mode, ATT, PRE and
  AGC last used there; the other VFO stays as it was. Where that band has
  split on, the other VFO, the one the radio transmits on, comes from the
  band, as with the band keys. Up to v0.3.6 the other VFO always came from
  the new band: tuning A across 7.040 moved B.
- With Independent VFOs on (Settings > General > STATION) a band key moves
  the VFO you are on only: the other one stays on its own band, frequency
  and mode, where the VFO key takes it back, after a restart too. Into a
  band left in split the other VFO, the one the radio transmits on, comes
  from that band. Split turned on while the other VFO is on another band
  transmits on that band; the strip shows where. Up to v0.3.7 a band key
  brought both VFOs of the new band (B on 40m showed 15m's B after A went
  to 15m), and the VFO key back to B then lost A's frequency.
  VFO B on a band it has no frequency of its own on yet (a band key, the VFO
  key or a restart) starts where VFO A has that band, or at the band's start,
  in A's mode there, and keeps that as its own. Up to v0.3.8 it kept A's
  frequency from another band: B on 30m for the first time stayed on 14.326
  with "20m" on the screen, and the VFO key from A on 6m brought it up on
  50.000.

### Receiving outside the ham bands

- The broadcast bands of the band list (Broadcast 75m to 11m) open in AM and
  keep their own mode and settings, as a ham band does; the band keys still
  skip them. (They opened in LSB under 10 MHz and USB above, which made AM
  stations sound garbled.)
- The X6200 also receives FM broadcast (87.5-108 MHz, wide FM) and the airband
  (118-137 MHz, AM), as its specification has it: two bands, FM broadcast and
  Airband, after 6 m on the band keys. They are receive only: PTT, the digital
  apps, CW from the keyboard, the tuner and the SWR scan are refused there:
  "No TX on 100.000 MHz", then "Receive only there".
- Wide FM's filter (X6200): 16 kHz by default, the widest the X6200's base
  takes and the stock firmware's own WFM filter. Filter BW (the knob, the
  button, the info bar) shows the whole width, both sides of the dial, as the
  stock firmware does, from 16 kHz down in 100 Hz detents; Filter high is the
  edge on one side, 8 kHz at the widest. Up to v0.3.12 Filter BW showed that
  edge, 8000 Hz at the default and 10000 Hz at most: the base took 8 to 10 kHz
  all as 16 kHz, so the sound was the same, only the number was half (issue
  #283). A filter set to 10000 then is 16 kHz now. AM, NFM and SAM still show
  the edge as Filter BW. CAT reports WFM's filter by its edge, as before.
- The same refusal holds anywhere the radio does not transmit: above 55 MHz
  without a transverter, and what the WR12 receives unless a transverter with
  a shift covers it (the transverter wins, see
  [WR12 receiver](#wr12-receiver-x6200)). In split it is the other VFO's
  frequency, the one the radio would transmit on, that counts. While the
  X6200 receives through its WR12, nothing transmits at all, in split on HF
  neither.
- On HF outside the amateur bands (CB, the broadcast bands, marine) the radio
  does not transmit either, by default: "No TX on 27.185 MHz", then "Out of
  band: Settings > TX Cal". See [Amateur bands only](#amateur-bands-only).
- PRE and ATT are on the VOL 2:2 button page (F1 from the main screen), per
  band, and can go on a knob (see [Buttons and knobs](#buttons-and-knobs)).
  The X6200 has no PRE key, and its receiver is specified with the
  preamplifier on: turn PRE on when the band sounds quiet.

### WR12 receiver (X6200)

Xiegu's WR12 is a receiver for the X6200's HOST port: 54 MHz to 1 GHz,
receive only. It sits between the antenna and the radio. In its bypass the
antenna goes straight through to the radio; out of it the WR12 receives, and
the radio listens to it on the WR12's IF. A switch says that a WR12 is
there: Settings > General > WR12 RECEIVER > WR12 on HOST (also on the web
Display page, Receiver card). Off by default. New to the WR12? [The WR12,
step by step](WR12.md) explains connecting it, listening and what the screen
says, in plain words.

- On: the bands of the band list between 54 MHz and 1 GHz come onto the band
  keys and the band plan (4 m, 2 m, 70 cm with the default list), and the
  knob and the keypad go up to 1 GHz. They open in NFM. Everything there is
  receive only (PTT, the apps, CW, the tuner and the SWR scan are refused with
  a message), unless a transverter with a shift covers it: the transverter
  wins and transmits on its IF, and the WR12 stays in its bypass there. Set
  its shift to 0 to leave that range to the WR12.
- Off again while on one of those bands: the radio goes to the band below
  (the airband from 2 m).
- On, the radio looks for the WR12 on USB by its id (0483:5740), sets it up
  (AT+INIT, its gains and AGCs) and puts it in its bypass, as the WR12
  starts up. The screen says "WR12 found on HOST", and "WR12 unplugged",
  "WR12 not answering" or "WR12: ERROR to AT+..." when that happens, each
  once, not at every try. A WR12 that takes the set-up but stops answering,
  again and again, is said once until it is unplugged or the switch turned,
  and set up again 2 s after, then twice as long each time, up to 30 s;
  after 10 minutes of working, a new trouble is said again. Off, the radio
  puts it back in its bypass and lets it go.
- Receiving through it: with the dial from 54 MHz up, the radio tunes the
  WR12 to the dial (AT+FREQ), takes it out of its bypass (AT+BYPASS=0) and
  puts its own receiver on the WR12's IF, 5.06 MHz, with I and Q swapped.
  FM broadcast and the airband go through the WR12 too, as does 54-55 MHz,
  which the radio otherwise receives itself. The screen, the S-meter's band
  settings, CAT and TCI keep the dial's frequency; only the radio's receiver
  is on the IF. RIT works as on HF: up to v0.3.9 it came out mirrored through
  the WR12 (ea4iln measured it, #134: at 145 MHz +500 took a carrier's tone
  500 Hz up, where on 7 MHz it goes 500 Hz down), as the swapped I and Q
  mirror the base's offset, so the radio now sends it the other way round
  there (ea4iln-debug checked it on their X6200 with a test build: RIT +500
  gave 535 Hz; not yet on our bench radio). CW and CW-R sound as they do
  on HF. Below 54 MHz or with the switch off, the WR12 goes back to its bypass
  and the radio back to the dial; with the WR12 unplugged or not
  answering, the radio goes back to the dial at once. The VFO not in use
  keeps its own frequency: the WR12 follows the VFO in use. Birdie Cal runs
  on the radio's own receiver, the WR12 in its bypass meanwhile.
- While the WR12 is out of its bypass, or may be, nothing transmits, on any
  frequency, in split on HF too: PTT, the apps, CW (the CW Trainer's key
  too), TUNE, the tuner and the SWR scan are refused ("No TX on 98.000 MHz",
  then "WR12 receiving: no TX", or after a move below 54 MHz "WR12 not in
  bypass: no TX"). What the base keys by itself (the hand mic's PTT, VOX,
  the KEY jack) is held at 0 W with VOX off and KEY Train on, as outside the
  amateur bands, and the WR12 does not leave its bypass while the radio is
  in TX. That holds until the WR12 answers that it is back in its bypass
  (and 50 ms more, for its relay), or has been unplugged for 3 s (back
  sooner, after a reset on USB, it is set up again first); a WR12 that stops
  answering keeps it held. One exception: with [QO-100](#qo-100) received
  through it and a TX IF of its own, the WR12 goes into its bypass for each
  transmission the radio's software keys, and out of it again after. For just as long the base itself is told to key
  nothing outside its own band table (160 to 6 m, as Xiegu's firmware always
  has it), before the radio's receiver goes onto the IF, so the hand mic's
  PTT does not even close its TX relay. It is told the way back once TX goes
  free where the radio transmits, half a second after the dial stops, or
  before the radio keys if that comes sooner: WR12 on HOST switched off or
  the WR12 unplugged on 2 m leaves it as it is, as the radio is receive only
  there. Kept in the base's memory only, back as before at every start; see
  [Amateur bands only](#amateur-bands-only) for the rest, and for what the
  screen says should the base not take it. A GUI that is stopped (a restart,
  an update or its Rollback, a shutdown) puts the WR12 back in its bypass on
  its way out, without waiting for the answer; after a GUI that ended another
  way (a crash), the radio's start loop does, and says so at the end of that
  run's log ("x6100-wr12-bypass: ttyACM0: AT+BYPASS=1 sent"). A GUI started
  while a WR12 is out of its bypass, or may be (after an update, or a crash),
  holds the same way until it has set the WR12 up again. Versions before this
  one know nothing of the WR12: to go back to one (Rollback, or an older
  bundle), first turn the dial below 54 MHz or WR12 on HOST off.
- A WR12 tag in the frequency strip, left of NR NB DNF, in the theme's info
  colour, says the WR12 is in use: WR12 on HOST on and the WR12 found and
  set up. In Black Metal and Total Black it stands under the other VFO;
  Amber Trey's display covers the strip, so it does not show there.
- Unplug the WR12 with the dial below 54 MHz or the switch off: unplugged
  while it receives, the radio cannot put it back in its bypass. Pulled while
  in its bypass, ea4iln's still passed the antenna through, an HF carrier at
  -72 dBm either way (#134); pulled while it receives is not known yet.
- The S-meter reads what the radio gets from the WR12, its gain included;
  Per band S-meter cal (Settings > General > CONTROLS) sets it for each band.
- Tried on two X6200s with a WR12 (base 1.0.8). ea4iln received 2 m and FM
  broadcast through it (-98 dBm on 95.9 MHz). On our bench USB and LSB come
  out the right way round, the image about 34 dB down. RIT up to v0.3.9: on
  our bench -500 acted as +500 and +500 did about nothing, ea4iln measured a
  clean mirror of 500 Hz each way. CW and CW-R give the same tone, as they do
  on HF (#89). On our bench, with an external wattmeter on a dummy load
  (6 Nov): the hand mic's PTT keyed nothing on 2 m, with the WR12
  receiving, switched off on HOST or unplugged, nor on 5.060 MHz; 40 m,
  5.300 MHz, 8 m and 2200 m went out from the front PTT and the hand mic,
  and from a key 0.1 s after leaving a frequency where TX is refused; the
  knob ran smoothly over 14.350 MHz, one write of the base's table each way;
  Birdie Cal set the table and opened it again after; a GUI killed with the
  WR12 out of its bypass started again with the table set and the PA bias
  line in the base log; and the calibration block was the same afterwards
  but byte 280. Reports are welcome, with the log of the run
  (`/mnt/app_logs/`): at every start the radio writes there what is on the
  HOST port ("USB on HOST: ..."), and each answer of the WR12 when it
  changes ("wr12: AT+BYPASS=0: OK").
- gpsd leaves the WR12 alone. The WR12 is a USB serial port (USB id
  0483:5740, `/dev/ttyACM0` when it is the only one), and plugged in at boot
  it was handed to gpsd as a GPS, which then read what it said. A USB GPS
  works as before, at boot and plugged in later, but for one with STM's
  stock USB id 0483:5740, the WR12's: an X6200 leaves that one alone at
  boot too, whatever WR12 on HOST says (plugged in later, gpsd never took
  that id).
- The X6200's two transverters (2 m and 70 cm, 28 MHz IF) are off by default,
  as the X6100's, so that 2 m and 70 cm are the WR12's. Older versions had
  them always on: "145.500" was tuned and transmitted on 29.500 MHz, on 10 m.
  A transverter set up in Settings before the update keeps its shift. The
  three that gdyuldin's X6200 firmware saves (4 m, 2 m and 70 cm through a
  28 MHz IF) are not taken for yours when they are exactly its values and
  nothing else is set: they are removed, and the transverters are off. To
  use one, set its shift in Settings > General > TRANSVERTERS (0 is off).

### Low battery

On battery, at 10% or less the radio shows a message every minute: "Battery
8%: about 15 min left" (the minutes when it knows them), and from 5% "Battery
5%: connect power". At 6.0 V (the X6200: 7.0 V) it shows "Low battery! Turning
off in 30s", and 30 seconds later it sets the charger back On (see
[Charger](#general-tab)), saves and switches itself off to protect the
battery. As a guide, on my radio receiving with WiFi and Bluetooth on, 10%
left about 22 minutes and 5% about 12.

The X6200's base (1.0.8) cuts the power by itself at about 6.4 to 6.6 V, at
once and without a word: nothing is saved, this run's log does not reach
app_logs, and with Charger Off or Shadow the charger is not set back On, so
the flat radio does not charge on the supply while it is off. Up to v0.3.8 the
radio's own power-off came at 6.0 V on the X6200 too, so the base always came
first (issue #160). In that issue, on receive with WiFi and Bluetooth on, the
first 6.8 V came 4 to 5 minutes before the base's cut and 6.7 V about 2.5
minutes before. v0.3.9's power-off at 6.8 V did all of it on a radio: in that
issue's run (base 1.0.8, receive on 40 m, WiFi and Bluetooth on, Charger on
Shadow) the battery went from 8.4 V (99 %) to 7.2 V in 3 h 45 min, to 7.0 V
27 minutes later and to 6.8 V 3 minutes after that. The radio then closed its
log, set the charger back On (it charged afterwards with the radio off) and
switched off, 4 h 15 min after the start, and at the next start DATA was
clean with the settings kept. Our bench X6200 also switched itself off in
order at 6.8 V, twice. Since then the X6200 starts at 7.0 V, about 3 minutes
sooner on receive, because our bench X6200 behaves erratically near the end of
its battery. So the warning, the 30 s, the charger and the save are done
minutes before the cut, also when a transmission at the end brings it nearer.
The X6100 keeps 6.0 V.

The battery sags under the TX current, and the readings on TX count too, so a
transmission that pulls it to 7.0 V (the X6100: 6.0 V) starts the 30 s. Back
at 7.2 V (the X6100: 6.2 V) before they are over, or on a supply (on the X6200
one the radio reads at 12.0 V or more, see below), the power-off is called
off. The warning waits for the end of the transmission: with the battery back
up within 5 seconds after it, no warning is shown. If the battery stays down,
the warning comes then, with the seconds that are left. It never waits longer
than 15 of the 30 s, so in a long transmission it comes during it. Up to
v0.3.16 it came at once: on an X6200 at 82 %, each FT8 transmission at 4.9 W
showed "Low battery! Turning off in 30s." (issue #500).

So on the X6200 a short transmission that pulls the battery to 7.0 V ends the
run once it rests at 7.1 V, and one that keeps it at 7.0 V or under for the
30 s (WSPR, SSTV, a long over) ends it in the middle of the transmission,
however high the battery rests. How far a transmission pulls it down on
battery has not been measured; in the run above, 7.2 V came half an hour
before the power-off.

On the X6200 a supply the radio reads under 12.0 V does not stop the
power-off: External in the POWER box of the [Info tab](#info-tab), or the
supply's voltage at the top right with Power display at Volts (see [battery
time](#battery-time)). Xiegu's 12 V 1 A charger reads 11.7 to 11.8 V there, so
it counts as under. In issue #160 a charger at 11.6 to 11.8 V did not
hold a flat battery up: with the radio on it fell from 6.9 to 6.4 V in 2
minutes and the base cut the power again, while the radio took the charger for
external power. With the battery at 7.7 to 7.8 V the stock charger did run the
radio (issue #33, see [Charger](#general-tab)); it is a flat battery it does
not hold. Without a battery that charger did not start the radio at all, and
with one a restart over SSH ended with the base switching off (0 of 3), where
a 13.5 V supply did both every time. So there the radio says "Low battery, DC IN under 12 V! Turning off
in 30s." and switches off as on battery. With a flat battery, charge it with
the radio off for a while first, or use a supply that reads 12.0 V or more on
the radio (the X6200's manual asks for 12 to 13.8 V on DC IN for charging).
When the base reports no battery (the red cross at the top right) there is
none to protect, and the power-off never starts, on any supply. On the X6100
any supply stops it, as before.

The supply's voltage comes in 0.1 V steps, so on the X6200 one close to 12.0 V
reads on both sides of it. The radio takes it for 12.0 V or more once it has
read so for 5 seconds in a row (at once from 12.2 V), and for under once it
reads under 12.0 V three times in a row on receive (about a second), or at once
when it is gone. So such a supply starts the power-off once and the radio
switches off, or it does not start it. A supply that dips under 12.0 V only
while transmitting (as with "DCIN TOO LOW!", below) still counts as 12.0 V or
more.

Right after power-on the base may not have measured the battery yet: one
X6100 reported nothing for about 3 seconds, then a charge that climbed to the
real one over about 7 more. The radio does not take those first readings: the
box at the top right stays empty, and the battery's readings count from about
15 seconds after the base's first reading with a voltage, some 15 to 20 seconds
after the screen comes up. The warnings and the power-off work from then on.
The GUI log (app_logs) lists what the base sent until then, as
"battery: start-up reading" lines.

The X6200's base also warns of a battery too hot or too cold, a PA too hot
and a DC input too low. The radio shows these in the words of Xiegu's own
firmware: "BATTERY HIGH TEMP!", "BATTERY LOW TEMP!", "PA HIGH TEMP!", "DCIN
TOO LOW!", several in one message, when one comes on and again every 30
seconds while any lasts. One that comes and goes (the DC input dipping under
the TX current) is shown again only after those 30 seconds. Like the battery
warnings they work once the readings count. The X6100's base does not report
them.


### Battery time

> **Experimental.** The time left is an estimate, not a measurement. The radio
> learns it by itself from how you use it, and it gets more precise over time.
> A "~" in front of the time means it is still learning.

At the top right the radio shows the charge and the time left (with Power
display at % + time, the default; the other choices are below):
- On battery: "45%  2h07", that is 45% of charge and about 2 hours and 7
  minutes before the battery is empty, if you keep using the radio the way you
  are using it now. While the radio is still learning, the time has a "~" in
  front: "~4h28".
- Charging: the lightning sign with "66%  ~3h05", the time still needed to
  reach a full charge.
- On the external supply and not charging: the plug sign with the charge,
  "100%" once charged, or with [Charger](#general-tab) set to Off or Shadow on
  the X6200. (Up to v0.3.6 a charged battery showed the power sign after the
  %, and the X6200 showed the lightning sign and a time to full whatever the
  Charger setting, issue #33. Up to v0.3.7 an X6100 with Charger Off showed
  them for its first minute on the supply, issue #108.)
- External supply only, no battery fitted: the plug sign and the external
  voltage, "12.1v". When the X6200's base reports no battery, a red cross in
  place of the battery.
- Just after power-on: nothing, for 15 to 20 seconds, while the base's first
  readings settle (see [low battery](#low-battery)).

Power display. Where: Settings > Display > MAIN SCREEN (also on the web
configurator's Display page). What the box shows (issues #108 and #119):
- % + time (the default): the charge and the time, as above.
- Volts: the battery's level sign and its voltage, "7.9v"; on the external
  supply also the lightning sign (charging) or the plug, and the supply's
  voltage: "7.9v  13.8v".
- Alternate: the two in turn, 5 seconds each.
- % + V: on the external supply the battery's level sign and the charge,
  then the lightning sign (charging) or the plug and the supply's voltage:
  "85%  13.6v". The time to full is not shown in this choice. On battery
  alone the same as % + time: "45%  2h07".

On battery when low the voltage turns red, as the % does. With no battery
fitted the box shows the supply's voltage whatever the choice.

**Low external voltage** is next to Power display in Settings > Display >
MAIN SCREEN. It starts at **Off**. Set a threshold in 0.1 V steps, or move
the slider back to zero to switch it off. With a threshold of 12.0 V, for
example, only the external voltage figure changes colour at 11.9 V or below.
It returns to its usual colour at 12.0 V or above.

Choose **Volts** or **% + V** to keep the warning in view. With **Alternate**
it appears only while the voltage is on screen. The warning uses the
voltage the radio reads at DC IN and leaves the internal battery warning,
charging and transmit power unchanged.

The "~" stays until the radio has seen at least 2 hours of discharge or 2 full
charges. Until then take the time as a rough guess.

The % is the base's own count, and a base can lose it: one that never saw the
charge (a pack charged with the radio off) said 3 % at 8.2 V, in Xiegu's own
firmware too (issue #49). So on battery, while receiving, the radio checks it
against what the voltage says (measured on an X6100: 8.2 V 98 %, 7.8 V 80 %,
7.5 V 56 %, 7.4 V 42 %, 7.3 V 24 %, 7.2 V 9 %, 7.1 V 3 %, 6.9 V 1 %, 6.8 V
0 %). When the voltage's is
more than 25 points over the base's it shows the voltage's, until they agree within 10
again, but not from 7.3 V down: on its way to 0 there the voltage's agrees with
a base stuck at 0 % too. A base at 0 % with the pack at 7.2 V or more has lost
count as well: the radio shows the voltage's then too, also when it is switched
on that low. (In v0.3.7 the radio went back to such a base's 0 % at 7.2 V, or
showed it from the start when switched on at 7.3 or 7.2 V, and said "connect
power" every minute while the pack still had half an hour or more.) The
other way round the radio shows the base's: a worn pack sags under the radio's
own load, and on one the voltage's % said 0 % for the last 39 minutes of a
66 minute run while the base's said 70 % (CX8ANM's finding; up to v0.3.13 the
radio showed the voltage's there too). Near the end it shows no more than 10 %
from 6.5 V down and 3 % from 6.3 V down (the X6200: 7.2 and 7.1 V, as its
power-off comes at 7.0 V), whatever the base says. The
voltage comes in 0.1 V steps and goes back and forth on a step, so the % from
the voltage goes down at once and back up a step only after about a minute
there, or at once for 0.2 V more (up to v0.3.8 it went 24 % and 9 % in turn at
7.3 and 7.2 V, issue #160). The time left and the 10 % warning follow the %
shown; the battery log keeps the base's.

On the external supply the voltage says little while the pack charges: it
reads higher than on battery (on our bench X6100 7.6 V with the base at 21 to
46 %, where 7.6 V on battery is 65 %). So there the radio shows the base's %,
with two exceptions for a base that has lost count. From 8.2 V up the pack is
full or close, and the radio shows the voltage's % when the base's is more than
25 points under it. And plugged in while it showed the voltage's %, it keeps
that one on the supply, as a charge only adds to it, until the pack gets to
8.2 V or the base's comes within 10 of it. On a supply that does not hold the
battery up the voltage's % can be lower: then it shows that one, down at once
and back up as on battery, never above the % it had. The % shown stays as it
was while you transmit and for 30 s after, on the supply as on battery. While
it shows the voltage's % on the supply there is no time to full next to it:
that is worked out from the base's count, which is off then. (Up to v0.3.9 a
pack charged with the radio off showed the base's 2 % on the supply, issue
#223.)

<!-- IMG battery_estimate_main.png: top right, "45%  2h07" -->

How the radio works it out: there is no fixed table, it learns from how you
really use it. It weighs what draws current:
- receiving;
- transmitting, by watts and by seconds on the air;
- WiFi and Bluetooth;
- headphones;
- screen brightness.

The time shown follows what you did in the last 20 minutes. It counts down
minute by minute and rises slowly, but it never shows more than the model gives
for the % now: near empty the % can fall 30 points in a few minutes, and the
time falls with it. At 0% on receive it shows 0h00. While you transmit the %
sags under the TX current, so a single 0% reading is not taken as empty: the
time reaches 0h00 after a few minutes at 0%. (Up to v0.3.5 it also followed
slowly on the way down, and could still show hours at 0%, issue #31.) Every 20
minutes the radio works its model out again and saves it on the microSD, so it
is not lost when you switch off. The more you use the radio, the closer the time
gets to the real one.

Limits:
- If you start transmitting much more than usual, the time drops fast. That is
  correct: the battery really is going down faster.
- While charging the time is less precise, because the base reports the charge
  in uneven steps while it charges.
- A battery that is getting old loses capacity. The radio follows the change
  after a few discharges, not at once.

The voltages are also in the POWER box of the [Info tab](#info-tab). The
battery log stays on the radio's microSD and is not sent anywhere.

### Status bar

The box at the top left of the main screen: the radio state on the first row,
the connections on the second.

| Item | Meaning |
|---|---|
| VFO-A / VFO-B | the VFO in use; SPL-A / SPL-B when split is on; with a [TX shift](#tx-shift) the shift ("-600k") or REV; red in split when the radio cannot or may not transmit on the other VFO (receive only, or outside the [amateur bands](#amateur-bands-only) or the TX ranges; not for the X6200's dial) |
| USB-D, LSB, CW... | the mode |
| AUTO, FAST, SLOW, OFF | the AGC |
| PRE, ATT, ATU | highlighted when the preamp, the attenuator or the tuner is on |

Each icon of the second row is dark when off, grey when on but not connected
yet, in colour when working:

| Icon | Colour means |
|---|---|
| WiFi | green connected; grey on, no network; dark off |
| Bluetooth | blue a device connected; grey on, nothing connected; dark off |
| Note | blue Bluetooth headphones connected (A2DP, or hands-free on a [USB dongle](#a-headsets-mic-on-the-air)) |
| Keyboard | amber a Bluetooth CAT client connected; grey CAT bridge ready |
| Arrow | green GPS position (fix in the last 10 s); grey GPS on, no fix |
| DX | green DX cluster connected; grey connecting or retrying; dark stopped |

In the middle is the [S-meter](#s-meter). On the right: the local time and the
charge with the time left, the voltages, or the charge with the supply's
voltage (see [battery time](#battery-time)).

### S-meter

The S-meter shows the signal and its level in dB. Three options set its look.

Where: Settings > Display > MAIN SCREEN (also on the web configurator's
Display page).

| Option | Values | What it does |
|---|---|---|
| S-meter type | Bars, Needle | Needle (the default): a wide, low dial with a needle, in the theme's colours; the dB value is under the dial. Bars: thin bars along the scale. |
| S-meter colours | Theme, Scale, Level | Theme: as the theme draws it. Scale: green, yellow and red along the scale. Level: the lit bars (on the needle, the arc up to the signal) in the colour of the signal level. |
| Needle lamp | on, off | An amber dial lit from behind, with dark marks and a red zone over S9 (the default). Needle only; it replaces the colours. |

The VISION theme always uses bars.

While transmitting. The receiver gives no reading while the radio transmits,
on both radios, and the S-meter box is framed red. With the TX panel on
(Settings > Display > INTERFACE > Popups Freq/Info/TX, the TX switch, on by
default; see the [Display tab](#display-tab)) the panel shows the power, SWR
and ALC big, and the S-meter stays at rest with "TX" in red in place of its
value (Black Metal and Total Black: their scales at rest). It does the same
under a digital app's TX strip, which shows the power and the SWR, and during
a [TUNE for an external tuner](#tune-for-an-external-tuner), which always
brings up the panel. With the TX panel off, the S-meter box shows the
transmitter instead: PWR (0-10 W), SWR (1-5, yellow from 2, red from 3) and
ALC (0-10, grey in CW, see [ALC in CW](#alc-in-cw)), each with its bar and
its value. VISION shows the three values side by side, big, without bars.
Black Metal and Total Black light their own scales: the S row becomes PO, 0
to 10 W, and the SWR and ALC rows get their bars. Back on receive the
S-meter starts again from the next reading. Up to v0.3.8 the TX panel came
up whatever that switch, and the box never showed the readings (issue
#166).

Each transmission's power, SWR and ALC start from 0, on the radio, on the
browser panel, over TCI and over CAT, until the radio's first reading of it.
TCI sends that SWR as 1.0, the least an SWR can be. Up to v0.3.8 a
transmission could start with the last one's readings: a
1 W transmission right after an 8 W one read 7.9 W over TCI as it keyed,
before any of its audio went out (issue #53).

Per band S-meter calibration. Each band has its own correction, -40 to
+40 dB in 1 dB steps (the CW and SSB parts of 40 m and 20 m share one,
below); the value shown is the one of the band the radio is on.
Where: Settings > General > CONTROLS > Per band S-meter cal.

- When you start editing it, a panel "S-METER CALIBRATION" says for 5 s:
  "For this band only. Feed -73 dBm and set the reading to S9 on each band you
  use." On 40 m and 20 m it names both parts (below): "For 40m CW and 40m SSB
  only. ..."
- Change it only while reading a known signal: -73 dBm (S9) from a generator,
  or the same signal on a calibrated radio.
- A band never calibrated starts at -22 dB on both radios, or at the single
  S-meter cal value set before. On the X6100, -22 dB matched another
  calibrated transceiver on our bench. A band you calibrated keeps its own
  value.
- The X6200 starts at -22 dB like the X6100. At -22 dB it reads an S9
  carrier about 30 to 35 dB low, S3: two X6200s calibrated band by band with
  a generator wanted +7 to +14 dB at S9 on ten bands from 160 m to 10 m. But
  calibrating at S9 lifts the whole scale, the floor too: at +11 dB an X6200
  with no antenna, or into a dummy load, reads about -85 dBm (S7) on every
  band, where at -22 dB it reads about -120. The X6200's meter isn't linear
  enough for one value to make both S9 and the floor right. Calibrate at S9
  on the bands where you read signals, and lower the value there if the
  floor reads too high for you.
- On the X6200, calibrate a band before you press Measure on it (Settings >
  TX Cal > S-METER): Measure wants the meter to read about S9 to S9+20.
- 40m CW and 40m SSB are two bands of the band list, and so are 20m CW and
  20m SSB, but each pair shares one calibration, and on the X6200 its two
  attenuator figures too (Settings > TX Cal > S-METER): the receiver is the
  same in both parts. Set on one part, the calibration with its slider or
  an attenuator figure with its slider or Measure, it is set on the other
  part too, and a part never set takes the other part's value before the start
  above. Nothing else is shared: each part
  keeps its own VFOs, mode, PRE and ATT, and the frequency picks the part,
  not the mode (CW on 7.100 MHz is 40m SSB).
- Which bands share goes by frequency, not by name: the bands whose middle
  lies from 7.000 to 7.300 MHz share one value, and those from 14.000 to
  14.350 MHz another. A part renamed, or moved on the web page within those
  ranges, still shares (40m SSB to 7.300 MHz in Region 2 does), one moved
  out of them keeps its own, and a band you add within them shares too.
  Broadcast 41m (7.200 to 7.500 MHz) keeps its own.
- Where the two parts already hold different values, set on an earlier
  version, each keeps its own until you set one of them: then both take
  that one.

### FM on the X6100

Two things about NFM depend on the X6100's [base](BASEBAND.md#x6100). Both
were tested on a PC, not yet on a radio.

**The line beside the middle of the waterfall** (Xiegu's base 1.1.9 or
later). Up to v0.3.17 NFM had a loud, fast rattle there on any frequency,
with or without an antenna, and the S-meter jumped with it (#734, #727). A
receiver like this one hears itself where its oscillator is, that base leaves
it in, and the oscillator was on the dial: in the middle of the FM channel.
Now it is 12.5 kHz below the dial in NFM, outside the widest filter, by the
base's IF shift. Xiegu's own system for that base (1.2.0) does the same with
its Center mode off, which is how it comes. In the other modes nothing
changes.

- The VFO line and the filter are 12.5 kHz to the right of the middle. The
  frequency shown is the one you listen on, and you transmit there.
- NFM has zoom 1 and 2: closer in, the line would be off the picture. With
  Zoom and step per mode off, the zoom stays at 2 after NFM.
- An IF shift you had set for the band (the MFK 2:4 page) is kept, and back
  when you leave NFM. One of 12 kHz or more is used in NFM as it is, a smaller
  one to the left puts the line on the left. Turned in NFM, it holds until the
  mode or the band changes and is not saved; near 0 the rattle is back.
- In split, with a [TX shift](#tx-shift) (a repeater) and on
  [QO-100](#qo-100) with two IFs, the oscillator stays on the dial and the
  rattle can still be there: where that base transmits in split with an IF
  shift has not been measured.
- Older bases of Xiegu's have no IF shift for this. The patched base (r8 on)
  takes the oscillator's own signal out itself.

**The squelch** (every base of Xiegu's for the X6100). SQL goes to the base,
which mutes the other modes with it but not FM, so in NFM it did nothing
(#727). There OpenX6X00 now does it, from the S-meter: NFM is heard from S1
plus 1 dB for each step of SQL.

| SQL | 0 | 12 | 24 | 36 | 48 | 88 |
|---|---|---|---|---|---|---|
| Opens at | always open | S3 | S5 | S7 | S9 | S9+40 |

It opens at once, and closes when the signal has been 2 dB under that for
0.2 s. It mutes the speaker and wired headphones. What the radio gives
elsewhere goes on: Bluetooth headphones, the browser Panel, TCI, recordings,
the decoders and the voice links. The X6200 and the patched base (from r2 on)
mute FM in the base, as before.

### Waterfall

On the X6200, press **Span +** at zoom 1 (100 kHz) for 192 kHz and
again for 384 kHz. **Span -** goes back. The MFK's Spectrum Zoom and the
browser Panel's ZOOM, pinch and Ctrl + wheel use the same steps. At 384 kHz
the 512 points are 750 Hz apart. Use that view to find a busy part of the
band, then zoom in to separate nearby signals. The X6100 stops at 100 kHz.

Where: Settings > Display > WATERFALL.

| Option | What it does |
|---|---|
| Waterfall | On by default. Turn it off to hide the main waterfall and skip it when you hold DFL. The spectrum keeps its own setting. The radio remembers your choice. Walkie’s mini waterfall has a separate switch. |
| Mode | Centered keeps the VFO in the middle; Fixed keeps the span (below) |
| Jump at, Jump to | shown with Fixed: when the view moves on, and where the VFO line goes then (below) |
| Cursor | off by default; the dial moves the VFO line and where you listen, and the radio's oscillator stays where it is (below). Shown only on an X6100 whose base has an IF shift: 1.1.9 or later, or the patched base from r8 on |
| Auto level, offset | the levels follow the noise floor; the offset makes it darker or brighter |
| Min / max | the manual levels, used when auto level is off |
| Line, zoom | The line marks the VFO. With zoom off, the waterfall stays at 100 kHz for narrower spectrum views. It follows 192 and 384 kHz on the X6200. |
| Smooth scroll | scrolls by pixels instead of lines |
| Speed | 3 = 15 lines/s (default), 4 = 20, 5 = 30; 2 = 7.5 and 1 = 5 average the frames into a line: less noise and less CPU |
| 3D | the last 6 seconds as traces one behind the other, the newest in front (below); on by default, off for the flat waterfall; off and greyed under Amber Trey, which draws no 3D |
| 3D colours | shown with 3D: Strength (blue, green, yellow, red as the signal grows), Waterfall (the waterfall's colours), Blue |
| 3D depth, tilt, floor | shown with 3D: the traces (8-64, every third line), the view from the front (0) to from above (10), how high the noise sits as a low base (0: none, the noise cut away) |
| 3D range | shown with 3D: the dB above the noise floor at a trace's full height (20-60, 40 by default); less makes weak signals taller |
| 3D peaks | shown with 3D: the newest trace's peaks held a moment |
| 3D glide | shown with 3D: the traces move back smoothly, 30, 20 (default) or 15 pictures a second, fewer for less CPU; Off, a step at each new line: the least CPU. With 10 or more new lines a second (the default waterfall speed) the lines are smooth as they are and no pictures are drawn between them |
| Close-up | shown with 3D, X6100 only: Off, or a fine waterfall 2, 5 or 10 kHz across around the VFO above the 3D (5 kHz by default) |

With 3D on, the waterfall area shows the spectrum in perspective, as on
some other makers' radios: the newest trace at the bottom, every third line
before it a little higher up and narrower, the oldest (about 6 seconds back
at 32 traces, 3D depth) at the top. They narrow towards the VFO line, which
stays straight through them all, and move back smoothly, a little at every
picture (3D glide: 30, 20 or 15 a second), not a step at each new line (3D
glide Off: a step at each line, for the least CPU). A picture that would not
change is not drawn.
The noise stays as a low, smooth base across the band, drawn as a mesh of thin
lines on every other trace (3D floor sets how high; 0 cuts it away), so a busy
band looks busy; the signals stand up out of it,
smoothed into rounded ridges while a narrow CW signal keeps its height, and a
trace shows only where it rises above those in front of it. Each point has the colour of its height on the 3D colours scale
(Strength: from blue at the floor through green and yellow to red for the
strongest), the ridges lighter, the older traces darker. The newest trace is
drawn over it all as a line of its own (red; white with Waterfall or Blue)
with a soft glow, along the front edge where there is no signal, its peaks held
a moment above it (3D peaks). The signals' bodies are a little see-through.
The floor has a grid fading into the distance, the back and side walls a line at each
quarter of the level scale, and the reference frequencies of the scale above
run back to the VFO line, labelled at the front edge. 3D tilt goes from the
front (0: tall traces, little depth) to from above (10). A trace's height is
its dB above the noise floor, the full height 3D range dB: on a quiet wire
antenna, where signals stand 10 or 15 dB out of the noise, 20 dB shows them
tall; with S9 signals 40 dB keeps them on the screen. In the 1bit theme it
is a line drawing; Amber Trey's display covers the waterfall, so there it is
not drawn, and Settings and the web configurator's Display page show 3D off
and greyed (the radio keeps the setting for the other themes). Each trace
stays at the frequency it was received on, so a retune or a new zoom moves
them as it moves the waterfall, and a drifting signal leaves a slanted
trail. Speed sets how far back the stack goes.
Switched on and off live, also from the web configurator's Display page, the
MFK 4:4 page (3D on/off, and Depth, Tilt and Floor on the knob), or a front
key's long press or a hand mic F key set to "WF 3D on/off" (Settings > Keys).
3D is on by default: a radio updated from v0.3.8, which had no 3D, starts
with it. Once switched off it stays off, over later updates too.

Close-up (X6100) splits the area: a quarter at the top shows a fine 2D
waterfall of 2, 5 or 10 kHz around the VFO, the 3D below it. It shows how
well you are centred on a signal: the centre line and the passband are marked
on it, and a small label says how far the strongest signal in the passband is
from where it should be, "off -150 Hz", or "centred" in green within 20 Hz. In
CW, AM and on a carrier it is the signal's middle against the passband's (in CW
the signal's own frequency); in USB and LSB it is the voice's edge against
300 Hz from the dial, where a voice tuned right begins (its energy lies low in
the passband: its middle would read hundreds of Hz off): there it is a guide,
as a voice has no sharp edge. Where a voice begins depends on the station's
own transmit filter and voice, so a voice tuned right can read 100 or 150 Hz
off: tune by ear, then watch the label follow the dial. In SSB the label reads
the voice's spectrum over the last seconds, again from the start after a
retune or a second's pause, and only on 5 or 10 kHz: the 2 kHz strip does not
reach where the voice begins, so there it shows none. It reads to a bin of the
close-up: 12 Hz at 2 kHz, 49 Hz at 5 kHz, 98 Hz at 10 kHz, so 2 kHz is the one
to tune a CW signal or a carrier with. Close-up Off gives the
whole area to the 3D. The X6200 sends no IQ, only its own spectrum, too coarse
for it: there the setting is not shown.

In Fixed mode the span stays still and the VFO line moves across it. The
spectrum comes in only for the span around where the radio listens (the
screen's span, on both radios), so the side you tune away from gets nothing
new: there the waterfall goes on with the last picture received at those
frequencies, and the spectrum shows its last line there, dimmed: the last one
received after the dial had been still for half a second. With the line at an
edge, about half the screen is that last picture.

Jump at: when the view moves on.

- 40% (the default): when the VFO, or what is received, is 40% of the
  spectrum's span from the centre (40 kHz at zoom 1, 20 kHz at zoom 2). The
  line goes most of the way to the edge first; v0.3.7 jumped at a quarter.
- Passband: when the edge of the receive filter's passband (or the line
  itself, beside a USB or LSB passband) comes within 100 Hz of the screen's
  edge: the whole passband stays on the screen. A passband wider than the
  screen counts as Line.
- Line: when the VFO line comes within 100 Hz of the screen's edge.

Jump to: where the line goes then.

- Center (the default): the view centres on what is received, the VFO less
  any IF shift.
- Other edge: the line goes to the edge it came from (tuning up, the left
  one), as far in as Jump at allows, and you tune on across the whole screen.
  Right after the jump the part more than half a span ahead of the line has
  nothing received yet: noise in the waterfall, no line in the spectrum, until
  the line comes nearer.
- Scroll: no jump. The line stays at the edge it reached and the view scrolls
  along with each step, as in Centered mode; tuned back, the line moves across
  the screen again.

A move of more than a screen past the edge (a frequency typed in, another
band), or a new zoom or filter that leaves the line out, centres the view,
whatever Jump to is. With Smooth scroll on, the
picture slides to its new place; the line still moves a step at a time (#10).

Cursor (X6100 with base 1.1.9 or later, or the patched base from r8 on; off
by default) is what Center mode off is in Xiegu's 1.2.0 (#243). In Centered
and in Fixed mode the radio's oscillator follows the dial at every step, and
the radio's own carriers (birdies) go along with it. With Cursor on the
oscillator stays where it is: the dial moves the VFO line and the frequency
you listen on inside the span already received, and the picture stands still,
birdies included.

- The frequency shown is the one you listen on, and you transmit there.
- The line goes up to 40% of the span from the centre: just under 40 kHz at
  zoom 1, 10 kHz at zoom 4, 5 kHz at zoom 8. The base can listen no further
  from its oscillator than 40 kHz. The step that would take the line further
  moves the oscillator, once: the line is in the centre again, and you tune on
  from there. A zoom in that would leave the line outside does the same.
- The main knob tunes like this, and so do the hand mic's UP/DOWN on Tune and
  a keyboard's - and =. Every other way to a frequency (a spot, a channel,
  CAT, the browser Panel, a frequency typed in) moves the oscillator with it,
  as without Cursor, and so does the dial while you transmit: the line stays
  where it is on the picture. The BAND keys start with the line in the centre.
- With steps under 100 Hz the oscillator moves by up to 50 Hz around its
  place. The IF shift goes in steps of 100 Hz, and the oscillator makes up the
  rest, so you listen on the frequency shown.
- It works with the base's IF shift: the MFK 2:4 page shows how far the line
  is from the oscillator. Turned there while Cursor is on, the oscillator moves
  and the dial stays, and the value is not saved. An IF shift you had set for a
  band is kept: the line then starts that far from the centre, and it is back
  when you turn Cursor off.
- In NFM with Xiegu's base the line stays 12 kHz or more from the oscillator
  ([why](#fm-on-the-x6100)): the step that would bring it nearer moves the
  oscillator, and so does a BAND key.
- Mode, Jump at and Jump to do nothing while Cursor is on.
- At zoom 5 to 8, with the line near the end of its room, part of an SSB
  passband lies outside the span the base sends. The S-meter is measured from
  that span, so it reads a little low there.

The X6200's base cannot listen away from its oscillator, nor can an X6100's
base before 1.1.9: there the setting is not shown. It is set on the radio; the
web Display page does not have it. Not yet run on a radio.

Over the waterfall. Where: Settings > Display > MAIN SCREEN.

| Option | What it does |
|---|---|
| Band plan | the band plan's segments in a strip at the top (which plan: see [Band plan](#band-plan)) |
| Calling marks | regional calling frequencies in place of DX tags |
| Custom markers | show your saved labels. **Edit markers** opens the list |
| Hold VOL to mark | hold the volume knob to open the marker prompt at the dial frequency (off by default) |
| Memory channels | mark saved [channels](#channels) by name on the waterfall and spectrum (off by default) |
| Cluster spots | the DX cluster calls at their frequencies (see [DX Cluster](#dx-cluster)) |
| Cluster column | the spot list in a box on the right |

**Custom markers**

Personal labels are visible by default. The list starts empty.
The VOL shortcut is off by default.

Turn on **Hold VOL to mark** under Settings > Display > MAIN SCREEN. On
the main screen while receiving, hold VOL for about 0.4 seconds. The
prompt takes the dial frequency once when it opens. Opening it saves nothing.

- At a frequency without a personal marker, enter a name below the
  frequency. The on-screen keyboard switches to lowercase after the first
  letter. Tap **ABC** for more capitals or **abc** to start in lowercase.
  Tap the **check mark** at bottom right to save a yellow marker for the
  current region. Tap the **keyboard icon** at bottom left to cancel
  without saving. On a USB keyboard, use **Enter** to save
  or **Esc** to cancel. A built-in calling mark at that frequency stays intact.
- At the exact frequency of a personal marker for this region or all
  regions, a popup over the dial shows its name, frequency and region.
  Choose **Edit** or **Delete**. **Cancel** returns to the dial unchanged.
  - **Edit** opens the saved name and frequency. Tap either value to change
    it. Type a frequency in whole Hz or turn the **main dial** with the
    numeric keypad open. Each click adds or subtracts the step shown above
    the field. The step comes from the radio when you open the keypad.
    The dial changes only the number on screen, without acceleration,
    snapping or band changes. The **check mark** or **Enter** accepts
    that field. The **keyboard icon** or **Esc** cancels just that
    field. On the numeric keypad the keyboard icon is at the top right.
    Choose **Save** to apply both values or **Cancel** to discard all edits.
    Moving a marker keeps its region and colour and leaves the radio tuned
    to the same frequency.
  - **Delete** opens a confirmation with **Cancel** selected. Check the
    marker, then choose **Delete** to remove it or **Cancel** to keep it.

A short VOL press keeps its usual action. The shortcut takes priority over
the usual long press on the receiving main screen. The MFK is unchanged.

With the shortcut off, use **Edit markers** in the same settings card.
The picker lists markers saved for the active region or all regions.
Choose **New at dial** or a saved marker. Enter the frequency in whole Hz,
or choose **Use dial** to copy it. Choose a colour and one region or all
regions. The US presets use Region 2. Choose **Add** or **Save** to apply.

In the web configurator, **Frequencies > Markers** shows the built-in
calling marks for the current plan. Search by label, MHz or whole Hz.
The list is read-only and follows Auto and US licence presets even when
calling marks are hidden on the waterfall.

The editor shows personal markers for the current region and those shared
with **All regions**. New markers default to the current region. A personal
label takes priority at the same frequency. Removing it leaves the built-in
reference intact. Neither kind of marker tunes the radio.

There are 32 personal slots across all regions. Names can use up to 24 UTF-8
bytes. CSV export includes all saved personal markers. Import previews the
current region and shared rows. **Replace shown rows** preserves markers
specific to other regions. If the region changes during an edit, switch
back to finish or choose **Reload** to discard the draft. Reload after a
conflict with the other editor.

Zoom and step per mode. Where: Settings > Display > MAIN SCREEN (also on the
web configurator's Display page).

- On (the default): each mode keeps its own waterfall zoom and tuning step
  (FST), and a mode change brings that mode's back. SSB (LSB, USB), DIG
  (LSB-D, USB-D), CW (CW, CW-R), AM (AM, SAM), NFM and wide FM each have
  their own.
- Off: one zoom and one step for every mode. A change in any mode (FST, the
  span buttons, the MFK, the browser panel, CAT) changes them in all, and a
  mode change keeps them, whatever makes it: the mode keys, Mode from band
  plan, or the knob turned into the next band of the band list, which brings
  the mode last used in that band (14.069 in 20m CW to 14.0701 in 20m SSB).
- Turned off, the zoom and step of the mode the radio is in become every
  mode's. They stay over a restart.
- Turned on again, each mode has its own zoom and step back, as they were
  when the option went off.

Step per zoom. Where: Settings > Display > MAIN SCREEN, under Zoom and step
per mode (also on the web configurator's Display page; off by default;
issue #132).

- On: each span (100, 50, 25 and 12.5 kHz, plus 192 and 384 kHz on the
  X6200) keeps the last tuning step you chose at it with FST. A zoom change
  brings that step back, for example 1 kHz at 100 kHz and 10 Hz at 12.5 kHz,
  set once each.
- A zoom where no step was chosen yet keeps the step in use, and takes it
  as its own. Turned on, the option takes the step in use for the zoom in
  use.
- It follows Zoom and step per mode: on, each mode has its own steps per
  zoom (CW finer than SSB at the same zoom); off, one set for every mode.
- A mode change, by hand or from the band plan, brings back the step the
  mode was left with, and the zoom the mode is at takes that step. Up to
  v0.3.13 a mode whose step was chosen while Step per zoom was off could
  come back with an older step of its zoom, when the mode before it was on
  the same step at another zoom: CW left on 1 kHz came back with 100 kHz
  from SSB on 1 kHz, and the main knob went from 14.069.000 to 13.900.000
  (issue #348).
- Intermediate zoom factors (3, 5, 6 or 7) set through the Panel API keep
  the step in use.

Tuning steps from, to. Where: Settings > Display > MAIN SCREEN, under Step
per zoom (also on the web configurator's Display page, as Tuning steps from
and Tuning steps to; 10 Hz to 100 kHz by default).

- The steps FST, a keyboard's `+` and `_`, the step up and step down key
  actions and a knob's Step go through: from the first to the second, of
  10 Hz, 100 Hz, 500 Hz, 1 kHz, 5 kHz, 10 kHz, 25 kHz and 100 kHz. 10 Hz to
  500 Hz, for example, and FST goes 10 Hz, 100 Hz, 500 Hz and round to 10 Hz
  again; held, it goes down and round from 10 Hz to 500 Hz. A knob stops at
  the two ends.
- A step outside the range (chosen before it was narrowed, a mode's own
  with Zoom and step per mode on, set by CAT or the browser panel, or
  brought back by Step per zoom) stays until FST is pressed: then it goes to
  the step of the range above or below it, round past the end, as FST goes.
  The main knob tunes with it meanwhile.
- The two in either order: 500 Hz to 10 Hz is 10 Hz to 500 Hz. Both the
  same: that one step only.

Spectrum. Where: Settings > Display > SPECTRUM (off by default; the screen
restarts to lay it out). The band plan and the cluster spots stay at the top
of the waterfall. With Spectrum on, the card has:

| Option | What it does |
|---|---|
| Fill | the area under the trace filled |
| Peaks | the peaks held for a moment |
| Fill gradient | the fill fades from its colour at the trace to the background at the bottom |
| Fill by level | off by default (the fill as before): each height of the fill in the waterfall's colour for the level it stands for, weak at the foot and strong up high, so a signal's column reaches the colour it has in the waterfall (the Waterfall colours and the waterfall's reference level count); the trace is drawn over it. On, it takes the place of the fill colour and the gradient; the 1bit theme keeps its bars |
| Filter colour | the filter passband on the spectrum and the waterfall: Theme (default), Blue, Cyan, Green, Yellow, Orange, Red, Violet, White |
| Filter shade | how strongly the passband is shaded: Full (the default, as up to v0.3.9), 75 %, 50 %, 25 %, or Edges: only its two edges, in the filter colour, the signals inside it clear (#167). With Shaded part Outside the strength is that of the shade outside the passband. The 1bit theme always draws the edges |
| Shaded part | where the filter shade goes, on the spectrum and the waterfall (2D and 3D): Passband (the default, as up to v0.3.11), or Outside: the same shade over everything left and right of the passband, the passband itself clear, so the signals in it are not dimmed and you still see at a glance where it is (#250). Edges draws the two edges with either. A passband partly off the screen (a high zoom) leaves the part on the screen clear. The 1bit theme always draws the edges |
| Height | the height of the spectrum, 60-160 px |


Colours, on the web configurator's Display page:

| Option | Values |
|---|---|
| Waterfall colours | Theme (default), Classic, Gauss, Grey, Fire, Ice, Rainbow |
| Trace colour | Theme, or your own |
| Fill colour | As trace, or your own (the trace is then drawn over it) |
| Filter colour, Filter shade, Shaded part | as on the radio (above); up to v0.3.9 not on the web page, Shaded part from v0.3.12 |

Full screen (#302). The waterfall over the whole screen, 2D or 3D, with its
band plan strip, the scale's lines, the cluster spots and the cluster column;
the top bars, the frequency strip, the S-meter, the spectrum and the buttons
are out of sight. Off by default, and not kept over a restart.

- Give a key "WF full screen on/off" in [Settings > Keys](#keys-tab). The same
  key goes back. Out of the box it is DFL's long press (and so the X6100
  hand mic's FIL held), see [Buttons and knobs](#buttons-and-knobs).
- A tag in the bottom left corner keeps the frequency and the mode in sight.
- The main knob tunes, PTT keys the radio, and the band, mode, PRE, AGC, ATU,
  A/B, FST and LOCK keys do what they always do; their notes show over the
  waterfall. VOL and the MFK say their control and value on the message line,
  as with the buttons hidden.
- F1-F5 bring the normal screen back, and that press does nothing more: a
  button not seen is never pressed. A tap of GEN, APP, KEY, MSG, DFN, DFL or
  VM brings it back too, with the key's buttons.
- An app, Settings, the frequency box or any other window opens on the
  normal screen: full screen ends first. With an app open the key
  says "Full screen: not over an app"; in RTTY it puts RTTY's text over the
  whole screen (below). Not in walkie mode, which has its own
  [mini waterfall](#walkie-talkie-mode).
- On the air the tag turns red and reads TX before the frequency, a red frame
  goes around the screen, and the TX panel (power, SWR, ALC) shows as on the
  normal screen.
- The waterfall keeps its lines both ways: going to full screen they are at
  the top and it fills up below them, going back the newest that fit stay.
  The same now when the spectrum's height changes or the spectrum is switched
  on or off, and over a new theme; up to v0.3.13 those started an empty
  waterfall.

Full-screen text (from v0.3.14; issue #352). The decoder's text over the
whole screen, as the WeFax app shows a chart: the panel that otherwise has
the lower part of the screen, from under a top line down to the bottom, with
many more lines of text. For the CW decoder and for RTTY, which share that
panel.

- On and off: the same key, "WF full screen on/off" (DFL's long press out of
  the box). With the decoder's text on the screen the key goes on: in CW with
  the decoder on, first the waterfall, then the text, then the normal screen;
  in RTTY, where the waterfall is never full screen, the text and back.
  Without the text on the screen the key is the waterfall's alone, as before.
- The top line keeps the essentials: at its right the tag with the frequency
  and the mode, at its left the CW decoder's speed (WPM), also where the
  frequency strip has it otherwise. RTTY's tuning scope keeps its corner of
  the panel. The words keep their colours (callsigns, Parse, what RTTY sent).
- On the air the tag turns red and reads TX before the frequency, and a red
  frame goes around the screen, as over the full-screen waterfall: the paddle
  or key in CW, RTTY's macros from a keyboard (CapsLock+1 to 6). The TX panel
  shows as on the normal screen.
- The knob tunes, the tag following it, and the
  keys do what they do under the full-screen waterfall. F1-F5 bring the normal
  screen back, and that press does nothing more; a tap of GEN, APP, KEY, MSG,
  DFN, DFL or VM brings it back too, with the key's buttons (GEN in RTTY
  closes RTTY, as it does on the normal screen). So RTTY's Send...
  and its macros' buttons are two presses away; a letter typed on a keyboard
  opens the line to send on the normal screen at once.
- It ends by itself when the text goes: the decoder switched off, another
  mode, RTTY closed, an app or a window opening.
- Text decoded while it is on fills the screen from then on; going back, the
  newest lines that fit the panel stay.
- The other text apps (PSK, Olivia, JTTY, NavTex, JS8, FT8) have windows of
  their own and are as they were.

### Band plan

The strip at the top of the waterfall (Settings > Display > MAIN SCREEN >
Band plan shows or hides it) has the segments of one plan, 160 m to 10 m,
60 m and 6 m: CW, DIG (narrow band and digital modes, no phone), ALL MODES /
SSB (phone allowed) and BCN (beacons). Which plan: Settings > General >
STATION > Band plan (also on the web configurator's Display page, Plan).

| Band plan | What the strip shows |
|---|---|
| Auto (the default) | IARU Region 1, 2 or 3, from where the radio is (below) |
| Region 1 | the IARU Region 1 HF plan (effective 16 October 2020, 60 m as WRC-15), 6 m from its VHF plan |
| Region 2 | the IARU Region 2 plan (September 2020): 75 m phone up to 4.0 MHz, 40 m up to 7.3 MHz |
| Region 3 | the IARU Region 3 plan (R3-004 Rev. 2, November 2024): 80 m up to 3.9 MHz, 40 m up to 7.2 MHz, 500 Hz either side of the beacons |
| US Extra, US Advanced, US General, US Technician | the US sub-bands of 47 CFR Part 97 for that licence class (Technician stands for Novice too), as of October 2026 |

Auto takes the region from the first of these that it has: a GPS fix less
than 10 s old, the QTH locator, the country set in Settings > General >
STATION > Country (or in the first-start guide), the country of the callsign
(from cty.dat, looked up once, a moment after the start). The country set
goes before the callsign, which may be a foreign one; a GPS fix or a
locator goes before both. With none of them (the GPS fix
lost, or not there yet after a start) it keeps the region the radio had
last, from one of them or from a plan chosen by hand: the one the band list
is on (below), so the strip and the band list agree. Region 1 only when it
never had another. The dropdown's first entry says what Auto takes, "Auto
(Region 2)", and the web page from what: "Auto: Region 2 from the locator
FN31", "from the country UY", or "Region 2, the last one it had". Auto looks
again when the locator, the country or the callsign is saved, at each band
change, and every 10 s for the GPS.
The regions are the ITU's (Radio Regulations, Article 5), with the countries
it puts whole in one region (Russia, Kazakhstan, Mongolia, Turkey, the
Caucasus and Central Asia in Region 1, all of Iran in Region 3). A
4-character locator is a square of 2 by 1 degrees: where a border runs
through one (the Bering Strait, the Amur, around Iran, Turkmenistan and
Oman's Musandam) its centre can be on the other side. A 6-character locator,
the GPS or a plan chosen by hand settles it. Auto never takes a US plan: it
cannot know your licence class.

The US plans: what your class may use shows as in the IARU plans, the parts
without phone split into CW, DIG and BCN as the ARRL band plan uses them;
what it may not use is a grey NOT YOUR CLASS (OUT where that does not fit).
A Technician's segments on 80, 40 and 15 m are CW, as the rules have it.
60 m is the 5351.5-5366.5 kHz band and the four channels around 5332, 5348,
5373 and 5405 kHz (since January 2026). 40 m phone at 7.075-7.100 MHz shows
only where it is allowed: west of 130 W or south of 20 N (Alaska, Hawaii, Puerto
Rico, the Virgin Islands), known from the GPS, the locator or the callsign
(KH6, KL7, KP4). In the US choose US and your class, not Region 2: the IARU
Region 2 plan shows phone where the FCC allows none (7.050-7.125 MHz on the
mainland, 14.112-14.150 and 21.151-21.200 MHz), and 75 m phone from 3.6 MHz,
which is Extra and Advanced only.

The plan is guidance only: the key, the paddle and the microphone work
wherever the radio transmits, and your licence and your country's rules are
what count. What follows it:

- the strip, and the browser panel's strip (sent again when the plan
  changes);
- Mode from band plan (Settings > General > STATION): CW in a CW segment,
  the band's sideband in an ALL MODES segment; DIG, BCN and NOT YOUR CLASS
  change nothing. Region 3 has few CW-only parts (80 m 3500-3535 and 40 m
  7000-7030 kHz): tuning up past them in CW turns the radio to LSB, though
  the plan allows CW there too. Turn Mode from band plan off if that is in
  the way;
- the main screen's [CW line](#cw-from-the-keyboard), which keys only in a
  CW segment: not in NOT YOUR CLASS, and in Region 3 not above 3535 and
  7030 kHz on 80 and 40 m (the [CW Keyboard](#cw-keyboard) app keys in
  any segment);
- the band list: its 160m, 80m, 40m SSB and 6m take the region's edges (80m
  to 4.0 MHz and 40m SSB to 7.3 MHz in Region 2 and the US, 80m to 3.9 MHz
  in Region 3, 160m from 1.8 MHz and 6m to 54 MHz outside Region 1), unless
  they were changed on the web configurator's Bands page or a band of your
  own lies where they would go (75m at 3.8-3.9 MHz keeps 80m at 3.8);
  another region later moves them on. Before, a radio in Region 2 tuned to
  7.2-7.3 or 3.9-4.0 MHz was on "Broadcast 41m" or "Broadcast 75m", in AM.
  A radio updated from an older version is on Auto: in Region 2 or 3 its
  list moves by itself at the first start, as soon as Auto knows the
  region. Auto with nothing to go by takes the band list's region, so it
  leaves the list as it is;
- the typical frequencies of Field Ops and the Bands app: in Region 2 and
  the US phone on 80 m at 3.860 and on 40 m at 7.200 MHz, and outside
  Region 1 CW on 6 m at 50.090 MHz (50.060 is among the beacons there);
- the frequencies of PSK31/PSK63 and Olivia: PSK on 40 m at 7.040 MHz in
  Region 1, 7.070 in Region 2 and the US, 7.035 in Region 3; Olivia on 160 m
  and 40 m at 1.8255 and 7.0385 in Region 2 and the US (see
  [Frequencies of PSK, Olivia and JTTY](#frequencies-of-psk-olivia-and-jtty)).

A band of the band list the plan does not cover (one added on the web
configurator's Bands page, the top of 6 m in Region 1, 4 m, 2 m) gets a strip
too, typed from its name: CW in the name makes a CW segment, DIG, FT8, FT4 or
DATA a digital one, BCN a beacon one, anything else all modes. "60m CW" at
5.2585 MHz is a CW segment, so the main screen's
[CW line](#cw-from-the-keyboard) works there. Broadcast and CB get none. A
band changed on the web page shows at the next band change.

The plans are our own reduction of the documents to the segment edges and a
type each: the IARU Region 1, 2 and 3 band plans (iaru-r1.org, iaru-r2.org,
iaru-r3.org), 47 CFR Part 97 of the FCC (ecfr.gov) and the ARRL band plan
(arrl.org/band-plan). Thanks to the IARU and the ARRL for them.

### Screen recording

Records the screen and the audio to an AVI file (MJPEG video, 800x480,
8 frames/s, mono audio).

- Start and stop: APP 3:8 > Screen rec (the button reads Stop rec while
  recording), or a long-press action (screen rec on/off).
- Files: `/mnt/screenrec/screen-YYYYMMDD-HHMMSS.avi`. The web configurator's
  Gallery lists them and can convert them to MP4.
- While recording, the monitor level is raised (to at least 30) so your
  transmitted voice is recorded too. Your monitor setting comes back when the
  recording stops. Not on the X6200: there the recording takes your
  transmission at your own Moni level (0 by default, so it is not recorded).
  The X6200's speaker shares the case with the built-in microphone, and a
  monitor at 30 went round through the microphone into the transmission, a
  loud ringing on the air (issue #15). On the X6100 the raised monitor can do
  the same while you transmit in SSB with the built-in microphone (issue #72):
  use a headset or the hand mic away from the speaker while recording.
- File length: Settings > Audio > SCREEN REC > File length, 1 hour (default),
  45, 30, 15 or 5 minutes. When a file reaches that length it is closed and
  the recording goes on in a new file, named with the time it starts. Stop
  says how many files were saved. An hour takes about 2.5 GB.
- It needs the SD card and 50 MB free ("Screen rec: no SD card", "SD card
  full"). With less than 10 minutes of space left the radio shows "SD card:
  about N min left", again every minute; at 50 MB it stops by itself and closes the
  file properly ("SD card full, recording saved").
- While recording, the [screensaver](#screensaver) does not come, and with
  the panel dark (Screen off, POWER) the screen is still drawn into the
  file.


### Walkie Talkie mode

The radio held upright, the knobs on top, with a plain screen: VFO or memory,
RX/TX, frequency, mode, a bandscope, the S-meter, and the VOL, SQL and PWR
bars. It follows the theme.

- Bandscope: the band around the frequency, the same trace as the main
  spectrum (fill, peaks, colours, filter and VFO line), with the band edges
  in MHz and the span under it. The zoom is the main screen's. It runs also
  when the main spectrum is turned off.
- Mini waterfall (Settings > Walkie > Mini waterfall, off by default, #302):
  a small waterfall in the bandscope's frame in place of the trace, the
  newest line at the top, in the waterfall's colours, with a line where the
  VFO is. The band edges and the span under it stay, and the zoom is still
  the main screen's. Switched live, the screen up or not, also on the web
  configurator's Display page (Spectrum and waterfall > Walkie mini
  waterfall).

Where: Settings > Walkie > WALKIE TALKIE > Walkie Talkie (or Settings >
General > CONTROLS > Walkie Talkie). The screen turns to portrait at once, no
restart.

> **How to leave Walkie Talkie mode**
> **Hold APP** for a second. The radio goes back to the normal landscape screen. The radio says so each time
> it enters walkie mode ("Hold APP to leave walkie mode"), also when it starts in it: the mode is kept over a
> restart. From v0.3.14; issue #334.
>
> Up to v0.3.13, and still there: press **APP** (the walkie buttons appear on the left edge, the first one
> reads "(WLK 1:4)"), **hold** that first button (or press it three times) until it reads "(WLK 4:4)", then
> **hold** the button **"Exit hold"** for a second.

- PTT: the PTT key on the side of the radio. It transmits with the built-in
  microphone (Settings > Walkie > Microphone); the border turns red and the
  S-meter shows the power and SWR. The microphone of Settings > Audio is back
  when you leave walkie mode.
- VOL knob: always the volume. The buttons that set a value use the MFK. When
  you leave walkie mode the VOL knob goes back to what it was on before.
- F1-F5 run down the left edge, with the buttons next to them. APP opens the
  walkie pages:

| Page | Buttons |
|---|---|
| WLK 1 | MEM/VFO, Band +, Band -, TX power |
| WLK 2 | AM/FM, SSB (held: DIG), ATU (held: tune, it transmits), PRE (held: ATT) |
| WLK 3 | AGC (held: split), A/B (held: copy), Step (held: as FST held, the step back down unless Settings > Keys gives it another action), Lock (the [frequency lock](#buttons-and-knobs)) |
| WLK 4 | Store, Clear (held), Vol Sql RF Pwr (the levels page), Exit (held) |

- GEN, KEY, DFN, DFL and VM open their pages as on the main screen.
- Walkie channels: 32 channels of their own, apart from Channel Memory. Each
  keeps frequency, mode, AGC, PRE and ATT, like a memory.
  - MEM: the main knob steps through channels 1-32, the empty ones too. The
    panel shows "CH 05 - name", "CH 05" or "CH 05 - empty". A stored channel
    tunes the radio; an empty one leaves it where it is.
  - Store (WLK 4): the current frequency and mode go into the channel shown,
    and the knob switches to MEM.
  - Clear (WLK 4, held): empties the channel shown.
  - They are kept in /mnt/walkie_channels.json, the same format as
    channels.json with the channel number in "ch". A name can be written
    there; the radio shows it.
- Exit: hold APP, or APP, then WLK 4, hold "Exit hold" (the box above). The screen
  goes back to landscape, no restart.
- Not in walkie mode: the apps, Settings and the hand mic keys. Leave walkie
  mode to use them.

## Settings

APP (page 2) > Settings. The tabs are on three button pages: General, Display,
Audio, Wireless (page 1); Bluetooth, Keys, Cluster, TX Cal (page 2); Info,
Walkie, Voice, Apps (page 3). The page button, or the APP key pressed again, turns the
page and opens its first tab. The page button held goes one page back and
opens that page's first tab.

The MFK walks the controls and stops at the first and last one. There the
page shows its top or its end, so status rows below the last control are
always in view. Some cards depend on the base firmware (TX AUDIO, band output
gain, TX filter, CESSB, FM emphasis, the X6200's CW PEAK): they are hidden when
the base is too old, or on the X6200 when it is Xiegu's.

Settings opens again on the tab and the row it was closed on, the page
scrolled as it was and the MFK on that row: going back and forth between a
setting and the screen it changes, the row is there each time (issue #362).
However Settings is opened (APP, a key, the touch screen), until the radio is
switched off; after a power-on it opens on General. A tab's button, its line
on the left or the page button opens a tab at its top as before, and so does
the next opening when the row is gone: hidden by another setting, the TX
shift row after a band change, the labels in another language.

### General tab

| Card | Options |
|---|---|
| STATION | First-start guide (Start runs the [first-start guide](#first-start-guide) again), callsign (an empty field clears it), QTH locator, Country (the country you operate from, "-" for none, the default; the names in the screen's language, from the Unicode CLDR; the MFK goes down the list to the last one, its lines a little closer together than in a short list, where up to v0.3.13 it stopped scrolling at Suriname, issue #310; the band plan's Auto takes its region when the GPS and the locator do not tell, see [Band plan](#band-plan); the [CB](#cb) app takes its plan until one is chosen there), Band plan (Auto, Region 1, 2 or 3, US Extra, Advanced, General or Technician: see [Band plan](#band-plan)), Weather from (where APP > Weather, its notices and the web Weather page ask the weather for: Auto, the default, where the radio is; Locator, the QTH locator whatever the GPS says; Typed, the Weather place below), Weather place (degrees, "50.85, 4.35" or "34.9S 56.16W", or a locator, typed with the keyboard; typing one sets Weather from to Typed, an empty field clears it and Weather from goes back to Auto; see [Weather](#weather)), Units (Per app, the default, Metric or US: the whole radio's distances, speeds and heights, see [Units](#units)), Weather units (Metric, the default, or US: °F, mph, inHg, inches and miles in APP > Weather, its notices and the web Weather page, which sets it too, while Units is Per app; see [Weather](#weather)), Mode from band plan (the knob turned into another band plan segment sets its mode: CW in a CW segment, the band's sideband in a phone segment; SSB and CW only), Independent VFOs (VFO A and VFO B each keep their own band, frequency and mode: a band key moves the VFO you are on only, the VFO key brings the other one's band back, A=B copies everything to the other VFO; off, a band key brings both VFOs of that band, and a VFO tuned into another band leaves the other as it was, see [Band keys](#band-keys)), RTTY, WeFax, NavTex on current dial (see [Opening a mode](#opening-a-mode)) |
| DATE / TIME | date, time, time zone, 12-hour clock (the clock at the top right as `1:05:30 PM`, off as `13:05:30`, the default; VISION shows `1:05 PM`, Ops Room's digits the hours 1 to 12 without AM or PM; Field Ops' clock and its QSO times and Walkie Talkie's clock follow it, `1:05 PM`; the logs, FT8 and the other digital modes stay on UTC; #54) |
| NETWORK GPS | GPS from network and NMEA TCP port (50000 by default). Takes the phone's position for this session. See [GPS / Clock](#gps--clock). |
| CONTROLS | Freq acceleration, Accel. onset, Charger (Off, On, Shadow), Per band S-meter cal, TX shift of the band the radio is on (see [TX shift](#tx-shift)), Walkie Talkie (see [Walkie Talkie mode](#walkie-talkie-mode)) |
| TRANSVERTERS | two transverters: from, to, shift in MHz; a shift of 0 is off, the default on both radios (see [Amateur bands only](#amateur-bands-only) and [WR12 receiver](#wr12-receiver-x6200)); TX power limit, W: Off, or 0.1 W up to the radio's top (see [Transverter TX power limit](#transverter-tx-power-limit)) |
| QO-100 | Satellite frequencies (off by default), RX IF of 10489.500 and TX IF of 2400.000, MHz: the satellite's frequencies on the screen and in the log, the radio on the converters' IF (see [QO-100](#qo-100)) |
| WR12 RECEIVER | the X6200 only: WR12 on HOST (see [WR12 receiver](#wr12-receiver-x6200)) |
| TCI SERVER | on/off, Port / Status (the port, "connected" while a client is), Connected from (the address of each client connected), Clients (Operate or Listen only), Ask before TX (on by default) and Allowed with Forget all (see [TCI server](#tci-server)) |
| WFVIEW SERVER | [wfview](#wfview-server) switch, user name and password. Off by default |
| HAMLIB NET RIGCTL | Dial and mode enables [Hamlib NET rigctl](#hamlib-net-rigctl) on TCP port 4533. Off by default |
| SVXLINK REPEATER | Repeater (Off, the default, Transmit, Receive or Simplex), Status, Reflector, Reflector's CA, Node callsign, Talkgroup, Password, TX time limit, CW ID and CTCSS tone: the radio as a node on an SvxLink reflector (see [SvxLink repeater](#svxlink-repeater)) |
| TEXT LOG | Keyboard modes (on by default), Size limit (1-100 MB, 10 MB by default): what PSK, Olivia, Contestia, JTTY and RTTY receive and send, on the card (see [Text log of the keyboard modes](#text-log-of-the-keyboard-modes)) |

#### Units

Settings > General > STATION > Units (issues #442, #397) puts the whole radio in metric or in US units, on the X6100
and the X6200 alike:

- *Per app*, the default: each app as before. APP > Weather follows Weather units, FT8/FT4 its own km or mi (Settings
  > Display > INTERFACE > FT8/FT4 info), the other apps show kilometres. A radio updated from an earlier version
  starts on Per app, so nothing it shows changes until Units is set.
- *Metric* or *US*: every app below in those units, whatever Weather units and FT8/FT4 info say. Those two keep their
  own choice, which counts again once Units is back on Per app; the web Weather page's Units choice is greyed out
  meanwhile. The web pages can set Units too (`/api/display`, `units`: 0, 1 or 2).

| What | Metric | US |
|---|---|---|
| APP > Weather, its notices, the web Weather page | °C, km/h, hPa, mm, km | °F, mph, inHg, in, mi |
| FT8/FT4: the list, the "Saved QSO" message, the web FT8 page and the Panel; the speech (km while Units is Per app, as before) | km | mi |
| JS8: the list, the station's card and line, the conversation, the map, the speech | km | mi |
| Field Ops: the distance to a reference, the KM or MI column, the map's distance and scale | km, m | mi, ft |
| Flights: distance, range and its rings, speed, height, climb | km, km/h, m, m/min | mi, mph, ft, ft/min |
| WSPR's distance column, Propagation's beacons, Winlink's gateways | km | mi |

Units set from the web while an app is open reaches that app within a second or so: WSPR's column (title and
numbers), Field Ops' list and map and all of Flights change together and in place, the selected row and the map's
view as they were. Weather redraws itself; the other screens write each distance with its unit and take the new
choice at their next redraw.

Only what is shown changes. The radio keeps, sends and works with metric values (a distance in km, the range Flights
asks for, the weather as the services give it, the warnings' limits), each converted once, where it is shown. Bearings,
tracks, squawks, SNRs and locators stay as they are. A distance under 10 keeps its decimals in either unit; a Flights
height or climb in feet is on ADS-B's own steps (25 ft, 64 ft/min), so FL370 reads 37000 ft. Not yet in US units: the
web JS8, Flights and Field Ops pages, and the web FT8 page's line about the station in QSO.

Main knob acceleration. Where: Settings > General > CONTROLS > Freq
acceleration.

- The radio times every detent of the main knob, and the step grows smoothly
  with the speed.
- Turning slowly the step is the tuning step. Turning faster it grows up to
  6 times (Lite) or 15 times (Strong, which also starts sooner). None keeps
  the step. Steps of 10 kHz and up never grow: a detent is one step.
- Accel. onset (1-5, default 3) sets how soon it starts: 1 only when turned
  fast, 5 already when turned gently.

Charger. Where: Settings > General > CONTROLS > Charger (default On). What the
radio asks the base for with an external supply connected:

- Off: no charging, with the radio on or switched off.
- On: charging, with the radio on or switched off.
- Shadow: no charging while the radio is on; at Power off the base is asked to
  charge, so the battery charges while the radio is off.

The radio sends it at the start, with each change, and again with the rest of
the base's settings (every 3 s in receive on the X6100, every second on the
X6200). A power-off for a low battery asks for charging whatever the setting.
Whether the base charges: External on the [Info tab](#info-tab), for example
"12.1 V  charging".

From a key, without opening Settings: give a key "Charger Off/On/Shadow" in
[Settings > Keys](#keys-tab). Each use takes the setting to its next state, Off, On,
Shadow and round to Off, tells the base at once as the row in Settings does,
and says the new state on the screen, "Charger: Shadow" (issue #276).

The X6200 with base 1.0.8 goes on reporting "charging" while the radio is on
and a supply is connected, whatever the setting (#33). The setting works all
the same: measured by a user with the stock charger and the radio on, with Off
the battery stayed at 7.8 V and 65 % for 42 minutes, with On it went from 57 to
64 % in 45 minutes. So on the X6200 the radio takes the base's "charging" only
with Charger On, as Xiegu's own firmware does: with Off or Shadow, External
says "12.1 V" and the top right shows the plug sign with no time to full (up
to v0.3.6 they said "charging" and showed the lightning sign). The X6100 shows
what its base reports: with Charger Off the plug sign from the moment the
supply is in. (Up to v0.3.7 an X6100 with Charger Off showed the lightning
sign and a time to full for its first minute on the supply, then the plug,
issue #108.)

Zone. Where: Settings > General > DATE / TIME > Zone. The change applies at
once; summer time follows by itself where the zone has it. The list has a zone
for every clock in use, UTC then west to east, each by a city and its letters,
or its hours from UTC where it has none: America/Denver (MST/MDT),
America/Phoenix (MST, Arizona: no summer time), Asia/Dubai (UTC+4). Not your
city in it? Take one that keeps the same time. The list comes from the time
zone database; when a country changes its rules, the zone you chose follows
with the update that has them.

Per band S-meter cal: see [S-meter](#s-meter). TCI SERVER: see
[TCI server](#tci-server).

### Display tab

| Card | Options |
|---|---|
| BACKLIGHT | Timeout (0 off), Brightness (see below), buttons brightness (Always Off, Always On, Temporarily On), Screensaver (None, Matrix rain), Screensaver (min) (with a screensaver: 1-120 minutes without use), Rain speed (Normal, Slow, Very slow), Screen off (min) (minutes without use, 0 never; the key that wakes it does nothing else), Screen always off (the screen stays dark for a radio run from the VFO-Knob or a browser, no screensaver; POWER shows it for the blank time, a minute at least); see [Screensaver](#screensaver); Panel stripes fix (off by default; see [Panel stripes fix](#panel-stripes-fix)) |
| SPECTRUM | Spectrum; with it on Fill, Peaks, Fill gradient, Fill by level, Filter colour, Filter shade, Shaded part, Height (see [Waterfall](#waterfall)) |
| WATERFALL | see [Waterfall](#waterfall) |
| MAIN SCREEN | Band plan, Calling marks, Custom markers, Edit markers, Hold VOL to mark, Memory channels, Cluster spots, Cluster column, Broadcast names, Band name from list, S-meter type, S-meter colours, Needle lamp, Birdies (see [Birdie Cal](#birdie-cal)), Zoom and step per mode, Step per zoom, Tuning steps from, to (see [Waterfall](#waterfall)), Power display (% + time, Volts, Alternate, % + V; see [battery time](#battery-time)), Low external voltage (Off by default), Callsign (see below), CW tune and WPM (Spectrum, Frequency strip), [CW bar position](#cw-decoder) (Top, Middle, Bottom) |
| INTERFACE | Popups Freq/Info/TX, Icon menus, Knob info, Hide buttons (Off, After 3 s, After 5 s, After 10 s), Keep knob lines, Knob press: next control, Theme, Font, Language, Decoder text, FT8/FT4 info |

- Timeout (0 off), Brightness: the seconds without a key or a knob before
  the screen dims, 5 to 120 (30 by default), and the slider of the
  brightness, from -1 (the light off) to 9, with the level it dims to on
  its left knob. After the timeout the screen dims to that level, and the
  next key or knob brings it back. At 0 (Off) the screen never dims: it
  stays at its brightness, under the screensaver too, until Screen off or
  POWER darkens it. With Off the slider has one knob, the brightness, and
  the dim level no longer stands in its way. Buttons brightness Temporarily
  On lights the keys as long as the screen is at its brightness: with Off,
  until the screen goes dark. Up to v0.3.12 the timeout went from 5 s, so
  the screen always dimmed (issue #271). The brightness is also on the VOL
  2:2 button page (see [Buttons and knobs](#buttons-and-knobs)).
- Popups Freq/Info/TX (Popups Freq/Info/ALC up to v0.3.8), three switches:
  - Freq (off by default): the new frequency, big in the middle of the
    screen, while tuning.
  - Info (off by default): a short note in the middle of the screen when a
    key switches the VFO, split, the AGC, PRE, ATT or the ATU.
  - TX (on by default): the TX panel while transmitting, under the
    frequency strip: the power, SWR and ALC big with their bars, the mode,
    the TX frequency and the time on the air; the S-meter rests with "TX"
    (Black Metal and Total Black: their scales at rest). Off, the panel
    does not come up and the S-meter box shows the power, SWR and ALC
    instead (see [S-meter](#s-meter)), except for a
    [TUNE for an external tuner](#tune-for-an-external-tuner): it always
    brings up the panel, for its seconds against the limit. The digital apps
    keep their TX strip (power and SWR) either way, the S-meter at rest.
- Icon menus (on by default): the APP grid (see
  [Buttons and knobs](#buttons-and-knobs)), APP > Modes as tiles and icons on
  the Settings tabs; off, APP shows its button pages only, Modes a list and
  the tabs their numbers. It shows the next time they open.
- Knob info: the value shown while a knob turns.
- Hide buttons (Off by default): on the main screen the buttons and the knob
  lines hide after 3, 5 or 10 s without a key, and the next key brings them
  back (see [Buttons and knobs](#buttons-and-knobs)).
- Keep knob lines (Off by default): with Hide buttons on, the knob lines
  stay on the screen when the buttons hide.
- Knob press: next control (Off by default): a short press of VOL or the
  MFK takes the next control on its list, a long one chooses or changes
  (see [Controls](#controls)). When [Hold VOL to mark](#waterfall) is
  enabled, holding VOL on the receiving main screen opens the marker
  prompt instead. The short press keeps its usual action.
- Theme: see [Themes](#themes). A new theme applies at once, without a restart.
- **Font** offers Hack (default), Roboto or DejaVu. A new font applies at once.
  Themes with their own font (Classic, Black Metal, Total Black, 1bit,
  Amber Trey, a theme file that sets one) keep it.
- Language: English (default), Español, Français, Nederlands, 简体中文; see
  [Languages](#languages). A new language applies at once, without a restart.
- Broadcast names (from v0.127): tuned to a broadcast station on the air,
  the frequency strip shows "BC <station name>" in a light blue box instead
  of the band name. The names come from the broadcast list (see the
  [Info tab](#info-tab)).
- **Band name from list** (off by default) shows the first matching name
  from the web Bands page in the upper left, even for an unticked band,
  and keeps the usual label when no band covers the tuned frequency.
- Callsign (off by default, from v0.3.13; issue #292): your callsign
  (Settings > General > STATION, a CB call too) small on the main screen,
  in the theme's dim text colour: a reminder of the call you use, portable
  or in a park, and for anyone looking at the radio or a photo of the
  screen. It comes at once, and follows a new callsign within 2 seconds.
  Where it sits:
  - Most themes: in the frequency strip, on the right in front of the
    locator. When the strip needs the room (a split, with its second
    frequency) it hides until the room is back. VISION moves its big digits
    a little left for it, as far as the band name keeps its room.
  - Black Metal and Total Black: in the second row at the top, after
    BW IF STEP behind a thin bar, with the locator beside it (from v0.3.14;
    issue #343): the frequency strip of these two themes has no locator.
    It is the locator the radio uses: the GPS's, with a green dot in front,
    while the GPS has a fix, else the QTH locator of Settings > General >
    STATION, as in the other themes' strip. While they are shown the battery
    sits further right, against SCOPE (up to v0.3.13 the callsign stood
    against the battery). Where the row still has no room for both (a wide
    filter, a big step, a long callsign) the locator stays alone, and with
    no room for that neither is shown.
  - Amber Trey: under the display, in the middle of the bottom line.
  - With it on, the built-in boot logo also shows the callsign over its
    ring, the last thing to come in, from the next start (after the CX8ANM
    edition, condoruy). A picture of your own (see
    [Boot picture](#boot-picture)) is shown as it is.

  No callsign set: nothing is shown (Black Metal and Total Black: the
  locator alone).
- Frequency (14.074.000 by default, from v0.3.14; issue #344): how the
  main screen writes a frequency. 14.074.000 has a point after the MHz and
  after the kHz, as before; 14.074000 is one decimal number in MHz, as
  logging programs, spotting sites and band plans write it. It changes at
  once:
  - the frequency in the frequency strip, both frequencies of a split, and
    in Black Metal and Total Black the big frequency with its smaller 10 Hz
    digits (14.074 with 00 after it) and the other VFO at the top right;
  - the line under the digit the tuning step changes stays under that same
    digit;
  - the tag over the full-screen waterfall, the big frequency in the middle
    of the screen (the Freq popup of Popups Freq/Info/TX), the line over the
    TX meters, the walkie screen, and Amber Trey's two displays (one point,
    after the MHz);
  - the VFO's own line in the cluster column, the DX Cluster window and the
    frequency lists.

  Not changed: the frequencies an app or a list writes for something other
  than the VFO (channels, spots, the Field Ops and SWR scan lines, Winlink),
  the frequency scale under the spectrum (kHz only), and the spoken
  frequency.
- CW tune and WPM (Spectrum by default, from v0.3.14; issue #308): where
  the CW Tuner's bars and the decoder's speed are in CW and CW-R. Spectrum
  keeps them over the spectrum or the waterfall, as before. Frequency strip
  puts them in the strip between the band and the frequency; see
  [CW decoder](#cw-decoder).
- If the trace covers the tuning bars, use CW bar position to move them.
  With the spectrum on and CW tune and WPM set to Spectrum, choose Top
  (the default), Middle or Bottom. The radio remembers your choice when
  you switch to Frequency strip and back. The WPM reading stays in place.

All these options are also on the web configurator's Display page.

#### Languages

Where: Settings > Display > INTERFACE > Language (from v0.3.13).

The screen's texts in another language than English: Español, Français,
Nederlands and 简体中文 (Simplified Chinese). A language marked "(draft)" is
not done: what it lacks shows in English. Names stay as they are: the keys
(MFK, VOL, APP), the modes (USB, CW, FT8), the themes, Winlink, POTA. The
browser pages and this manual stay in English for now.

Chinese is drawn from its own font (Noto Sans CJK SC, the 7445 characters of
GB2312), behind the GUI's: it works with every theme and font choice.

Translating: each language is one file, `po/<code>.po` in the repository,
which any gettext editor (Poedit, Lokalize) or a text editor opens. A file
copied to the DATA partition as `/mnt/i18n/<code>.po` is used before the
image's, so a translator sees the work on the radio without building
anything: choose the language again in Settings to read the file again. A
new language, or a language whose letters our fonts lack (they have
Latin-1): see `po/README.md`, and open an issue "Translation: <language>".
The Spanish, French, German and Italian started from the CX8ANM edition's
lists (condoruy).

#### Screensaver

Where: Settings > Display > BACKLIGHT (also on the web configurator's
Display page).

Left alone, the radio shows a screensaver, so that the screen does not
stand still for hours: Matrix rain, columns of characters falling, each at
its own speed, a pale head and a trail that fades at its end, the
characters mirrored as in the film (the rain of the VFO-Knob's screensaver).
It comes after Screensaver (min) minutes without use and stays until the
radio is used. With Screen off (min) set, the screen goes dark at that time,
counted from the last key or knob as before, with the screensaver before it.

| Setting | |
|---|---|
| Screensaver | None, or Matrix rain (the default) |
| Screensaver (min) | minutes without use before it comes, 1 to 120, 5 by default; shown with a screensaver |
| Rain speed | how fast the Matrix rain falls: Normal (the default, as up to v0.3.9), Slow (each column takes twice as long a step), Very slow (three times); taken the next time the rain starts; shown with Matrix rain |
| Screen off (min) | minutes without use before the screen goes dark, 0 never (the default); a screensaver shows until then. One that is not later than the screensaver's comes first, with no screensaver |
| Screen always off | the screen stays dark: no screensaver, as before (above); POWER shows it for Screen off minutes, one when that is 0 |

So the choice is the screensaver alone (Screen off 0), or the screensaver
and then dark (Screensaver 5, Screen off 30: the screensaver after 5
minutes, the screen dark after 30).

- What counts as use: a key or a knob of the radio, a hand mic key, a
  keyboard, tuning from the browser panel, the remote screen's keys and
  knobs, a new frequency from a TCI client or from Pat (Winlink), and in the
  [CW Trainer](#cw-trainer) each group or call it plays and each character
  of your keying it hears. Each starts the minutes again, the screensaver's
  and Screen off's.
- A key or paddle in the KEY jack is the base's own: it counts only through
  the TX it keys (next point). With KEY Train on the X6100's base sounds
  the sidetone and, as reported in issue #263, no TX, so outside the CW
  Trainer keying with Train on does not keep the screensaver away; on the
  X6200 Train goes into TX at 0 W, which does. Up to v0.3.12 the CW
  Trainer did not count either: the screensaver came over it while you
  practised (issue #263).
- Any TX ends the screensaver at once, whatever keyed it: the PTT key, the
  hand mic, an app, CAT, TCI, the browser, the tuner, the SWR scan (seen
  within a second). No screensaver comes while the radio is on the air;
  its minutes start again when it is back on receive. The radio never
  transmits behind the screensaver. Screen off keeps its time all the
  same, as before: FT8 on auto or a beacon do not keep the screen lit, it
  goes dark Screen off minutes after the last key or knob, on the air or
  not.
- The low battery's warning ("Turning off in 30s") ends the screensaver
  too, so it is read; a dark screen stays dark, as before.
- The first key, knob turn or hand mic key on the screensaver only brings
  the screen back: it does not tune, key or change anything, and the rest
  of that turn of a knob, for half a second, only brings it back too. The
  next one does. A keyboard key held to wake it does not repeat into the
  radio either. In CW a keyboard's paddle keys (`[`, `]`) key as always:
  the TX then ends the screensaver. On a screen dark by Screen off the
  first key only lights it, as before; a knob turned lights it and turns.
- A tap on POWER brings the screen back from the screensaver. On a lit
  screen it turns the screen off and the radio keeps running. Hold POWER
  to switch the radio off. On the X6200 the GUI turns the backlight off
  before it asks the base to shut down.
- APP > Mail's Listen (Winlink P2P calls answered) goes on under the
  screensaver, and ends when the screen goes dark (see
  [Listening for P2P calls](#listening-for-p2p-calls)).
- Under the screensaver the radio works as it does with the screen lit: it
  receives, the apps decode, the cluster comes in, the browser panel and TCI
  get the spectrum and the waterfall. Only the drawing stops: the waterfall,
  the 3D band scope and the spectrum are not drawn while covered. On the
  bench X6200 the GUI took about a quarter of one core with the rain up,
  half of what it takes lit in 3D (an eighth dark); on the X6100 with FT8
  open, 55 % of a core with the rain against 68 % lit in 3D.
- Someone watching the screen from a browser (Remote > Screen) sees the
  radio's screen, not the screensaver: it waits while they watch, and comes
  when they close the page. Screen off still darkens the panel at its time.
  A screen recording (APP > Screen rec) is watched in the same way: no
  screensaver in the file, and while the panel is dark the GUI, the
  waterfall and the spectrum still go into it.
- The screen that comes back shows the radio at once: the GUI is drawn as
  the screensaver goes dark, and the waterfall and the spectrum draw again
  as soon as they are seen, not at their next line.
- The colours come from the theme: green on black in most themes, amber in
  Amber Trey, the paper on the ink in 1bit (the end of the trail dotted).
  A theme file can set them (`saver_bg`, `saver`, `saver_head`, see
  [docs/THEMES.md](THEMES.md)).
- With None the screen off is as before: dark after Screen off minutes
  without a key or a knob, 0 never, and TX does not keep it lit.

Updating from an earlier version. Screen off was 5 minutes by default; now
the screensaver comes after 5 minutes and the screen never goes dark, until
set. A radio where Screen off was never changed takes these defaults. A
radio where it was changed keeps going dark at its time, with the
screensaver before it: at 5 minutes, or a minute before the dark when that
comes at 5 minutes or sooner (Screen off 3: the screensaver at 2, dark at
3). Screen off 1 leaves no room for it: the screensaver is None there, the
screen as before. Screen off 0 (never dark): the screensaver after 5
minutes, never dark; set Screensaver to None for the screen always in view.
A radio with Screen always off on and Screen off never changed keeps Screen
off 5: POWER shows the screen 5 minutes, as before (0 would be one), and
with Screen always off cleared later it goes dark at 5 with the screensaver
at 4, as it would have.

#### Panel stripes fix

Where: Settings > Display > BACKLIGHT (also on the web configurator's
Display page). Off by default.

For a screen that shows thin vertical coloured stripes in its darkest
shades: in the dark bars and buttons, the frequency strip, the see-through
panels over a dark waterfall. Some newer X6100s do this (issue #239). The
picture the radio makes is clean; the stripes come where the panel is sent
a colour of 8 to 31 out of 255. With the fix on, the radio's display engine
sends each of those shades out as 32, in each of red, green and blue, on
its way to the panel: the stripes go, and the darkest shades look a little
lighter and greyer. Black (0 to 7) and everything from 32 up stay as they
are. Leave it off on a screen without stripes.

- It costs nothing: the panel controller in the processor does it for every
  pixel, nothing is drawn differently.
- It is set again when the screen comes back from dark and when the radio's
  screen starts, and looked at every few seconds while on. Off takes it away
  at once.
- The X6200 has the same processor, so the setting is there too; no X6200
  with stripes is known.

### Audio tab

| Card | Options |
|---|---|
| RX AUDIO | Speaker mode, Line-in / Line-out, Play / Rec gain, Boot sound (Off, CQ CQ, Callsign, Own text: CW with the boot logo; see below; off by default), Speaker always off |
| TX AUDIO | compressor (threshold, makeup), TX filter, FM pre/de-emphasis |
| CW PEAK | the X6200 with [OpenX6X00's own base](#openx6x00s-own-x6200-base): on, Q |
| MICROPHONE | Input (Built-in, Hand, Auto), Hand mic gain, Built-in gain, Moni level (0-100, 0 by default) |
| VOX | On, Gain, Anti-VOX, Delay |
| AGC | Hang, Knee, Slope |

Speaker always off, for a radio run from a browser or a TCI client: the
speaker and the TX monitor stay silent whatever the volume, and there is no
boot sound. The sound to the browser, TCI and Bluetooth headphones goes on as
before. Turning VOL says so on the screen. The CW sidetone keeps its own level
(Key volume). Also on the web configurator's Display page, Remote station card.

Boot sound: CW on the speaker while the boot logo comes in, its last
character as the logo is whole; quiet, at volume 28 when your VOL is lower.
Off by default. What it plays (issue #289, from v0.3.13; up to v0.3.12 it
was a switch, and on it played CQ CQ, which it still does after the update):
- CQ CQ, at 20 WPM.
- Callsign: your callsign (Settings > General > STATION). With none set,
  CQ CQ.
- Own text: Boot text below it opens the keyboard: up to 16 letters,
  figures, spaces and . , ? / = - and a prosign such as `<SK>`; small
  letters become capitals, what CW has no code for is left out. With no
  text, CQ CQ.

The note beside the choice says what it plays and how fast. The CW lasts
3.9 s at most, a little longer than CQ CQ: a longer text is sent faster to
fit, up to 40 WPM; one still too long then is cut after the last character
that fits (not on a stroke: EA8/ON6URE/P plays EA8/ON6URE), and Settings
says so when you enter it. The boot is never longer for it. Not on the web
configurator.

Line-in and Play / Rec gain are separate settings:

- Line-in / Line-out (0-36, default 10) are the base's own levels. Line-in is
  the input level for the audio the digital apps transmit.
- Play / Rec gain (dB) are the radio's own playback and recording volumes.
- Up to v0.3.5, moving Play or Rec gain also set Line-in to that dB value,
  as a whole number: 0 at 0 dB and below. With Line-in at 0 the digital apps
  on the X6200 could transmit at 0 W (issue #16). Play and Rec gain no longer
  change Line-in. After the update, a Line-in left that way goes back to 10.
  A Line-in you set on its own slider afterwards stays as it is.

Compressor (Comp on the MFK 2:4 page): off (1:1) by default on both radios.

- It is for your voice: the X6100's base leaves the data modes and CW out of
  it, and the digital apps transmit in a data mode (see
  [Digital-mode TX level](#digital-mode-tx-level)).
- A compressor turns the loud parts down. The makeup (TX AUDIO card above)
  brings the level back up after it; at 0 dB nothing does, and the power
  drops, more at a higher ratio.
- Up to v0.3.9 the X6100's default was 4:1, from the GUI this firmware
  started from. With the makeup at 0 it took the SSB power well down (issue
  #224). A radio where Comp was never changed is now off; a ratio you chose
  stays.
- On the X6200 its base has three levels, so the ratio chosen goes to the
  nearest of them: 2:1 and 3:1 as 2:1, 4:1 to 7:1 as 4:1, 8:1 as 8:1; 1:1
  (Off) is off.

TX monitor: Moni level (MICROPHONE card) plays your own transmission on the
speaker, and is silent whenever the speaker is (muted, volume 0, Speaker
always off, Bluetooth headphones on). Up to v0.3.12 it was on the VOL 2:2
button page, where Brightness is now (issue #271); a knob you had put it on
keeps it. It is 0 by default on both radios. At 30, the default in earlier
releases, the microphone picked the monitor up and fed it back into the
transmission: on the X6200, whose speaker and built-in microphone share the
case, a loud ringing from the moment PTT was pressed in SSB (issue #15); on
the X6100 a feedback loop on PTT and while an app sent its tones (issue #72).
A radio whose Moni level was never changed gets the new default with the
update; a level you set stays. To hear yourself again, turn it up there. On
the X6200 a screen recording does not raise it (see
[Screen recording](#screen-recording)).

### Wireless tab

| Card | Options |
|---|---|
| WIFI | power, [hotspot](#wifi-hotspot), status, IP, networks |
| WIFI IP SETTINGS | DHCP or a static address for each saved WiFi network |
| NETWORK NAME | the radio's name on the LAN, `x6100` by default (`x6200` on an X6200): reachable as `<name>.local` (see [Network name](#network-name)) |
| TAILSCALE | on/off, status, the radio's name and address on your tailnet, Funnel on/off with Public (the Panel's address on the internet, or what Funnel waits for), the login or the link that allows Funnel as a code to scan, Log out (see [Tailscale](#tailscale) and [Tailscale Funnel](#tailscale-funnel)) |
| ETHERNET | a USB Ethernet adapter: DHCP or a static address (see [Ethernet](#ethernet)) |

WiFi/BT power switches the WiFi and Bluetooth chip (one chip for both): with
it off, Bluetooth is off too. Bluetooth has its own tab. The switch flipped
twice in a moment ends as it stands: off stays Off, on comes back by itself.
If the chip drops off under the radio (its USB link reset), the status says
Starting until it is back, then the radio joins again; up to v0.3.13 it kept
saying Connected.

#### WiFi hotspot

On the X6100 and X6200 you can connect a phone or computer directly to the
radio, even without cell service or a router.

1. In **Settings > Wireless > WIFI**, turn on **WiFi/BT power**, then
   **Hotspot**. The radio leaves its current WiFi network. An Ethernet
   connection with a gateway holds WiFi off until you unplug it.
2. Wait for **hotspot** and the network name to appear. On your phone or
   computer, join the displayed `OpenX6X00-xxxx` network using the password
   on the radio. Keep the connection if the device warns about no internet.
3. Open **http://10.42.0.1** for the radio's web pages. The radio assigns
   your device an address automatically. Use this network for local access
   to the radio, including the Panel and Winlink mailbox.
4. Switch **Hotspot** off to resume scanning and joining saved networks.
   The radio keeps their passwords and IP settings.

Hotspot starts off. Each activation gets a fresh name and WPA2 password.
Turning WiFi power off or restarting the radio ends the session.

You can also start or stop the hotspot from **System > Network > WiFi**
in the web configurator. Changing modes can disconnect the browser. Read
the new network name and password on the radio under **Settings > Wireless**.

#### Joining an existing network

To set a fixed address, press a saved network and choose IP settings, or
select it under WIFI IP SETTINGS even when out of range. On the web, use
System > Network > WiFi. Choose Static, enter the IP address and netmask
(for example, `255.255.255.0` or `/24`) and press Apply. Gateway and DNS are
optional. Applying a change to the current network reconnects the radio.
To use the network's automatic settings again, choose DHCP and press Apply.

- Press a network, then Connect. A network with a lock asks for its password
  (8 to 63 characters); an open one joins at once. The digits, the dot and CE
  of the hand mic type into the password box.
- The radio joins open and WPA2 networks, and WPA2/WPA3 ones in WPA2. It says
  so instead of asking for a password on a WEP, WPA Enterprise, Enhanced Open
  (OWE), WPA3-only or hidden network.
- A join that does not complete is tried four times. Then the screen says why:
  "handshake failed: password, signal or router security", "no answer: signal,
  channel or router security", "not in range", "joined, but no address from
  DHCP", and so on. A wrong password and a weak signal look the same to the
  radio, so the first message names both.
- A network the radio has saved, but whose profile no longer fits it (the
  router went from open to WPA2, or the profile came from a backup made with
  another access point), asks for its password again on Connect. Its profile
  then takes the new password and the security the network has now, and keeps
  its name: the radio has one profile per network. Up to v0.3.10 a second
  profile of the same name was added, and the old one was tried as well.
- After a failed join the radio writes what its WiFi module, NetworkManager and
  the supplicant said to `app_logs/wifi.txt` on the card's DATA partition (no
  password is in it). Attach that file to a report.
- The saved networks, the SSH host keys and root's SSH keys are copied to
  `backups/backup.tgz` on the DATA partition at every clean shutdown, and when
  a key is added or removed on the web configurator ([SSH](#ssh)). At the first
  start of a rewritten card they are taken back from it, so the card keeps its
  WiFi (a network named `Cafe [5G]` too); files already there are left alone.
  Only regular files of those three folders come back, each written by the
  radio itself: a link, a device, or a name the archive holds twice is left
  out.

Once joined:

- The WiFi stays awake, on both radios: its power saving is off, so the
  Panel, the Screen page, TCI and the browser remote come without pauses.
- The radio does not scan for other networks while it is connected: each
  scan took the chip off the network's channel for a second or more, every
  30 s on a weak signal. A scan runs when the WiFi window or this tab opens,
  and on Scan. When the access point is lost the radio still looks for it,
  and joins it again.
- The clock is set from the internet (NTP), with three tries 10 s apart, and
  written into the clock chip. ntpd, which keeps the clock from then on, is
  started again if it has found no time server yet: it starts with the
  radio, mostly before there is a network, and asked for its servers again
  only minutes later. What happened is in `/var/log/ntpdate.log`.

An access point that does not answer the X6100 (#29, #32):

- Some access points never let the X6100 join, with the right password and a
  good signal: MediaTek ones (GL.iNet GL-MT3000, GL-MT3600BE) and the UniFi
  U6+ among them. The radio authenticates, then the access point never
  answers its association request. Connect makes its four tries and then
  says, on a network with a password, "handshake failed: password, signal or
  router security", as a wrong password does. In `app_logs/wifi.txt` the
  supplicant's `AssocStatusCode` is 1; `dmesg` shows
  `RTL871X: auth success, start assoc` with no association after it. (The
  "join refused, assoc status 1" quoted in #29 is another firmware's log.)
- The X6100's WiFi driver, 8723bu, sent its HT capabilities one octet short,
  and these access points do not answer that. The fixed driver comes with the
  card image of the release that carries it: write that image (see
  [Install](#getting-started)). An update alone does not change the driver;
  the radio says when a release has a new card image for it (see
  [Updating the firmware](#updating-the-firmware)).
- Until then the kernel's own driver for the chip, rtl8xxxu, joins them. The
  X6200 has another chip and driver, and none of this applies to it.

rtl8xxxu over [SSH](#ssh) (through a phone hotspot, which the radio joins, or
[Ethernet](#ethernet)), until the next start:

```
/etc/init.d/S45network-manager stop
rmmod 8723bu
modprobe rtl8xxxu
/etc/init.d/S45network-manager start
```

rtl8xxxu at every start (the radio restarts):

```
mv /etc/modprobe.d/x6100-wifi.conf /etc/modprobe.d/x6100-wifi.conf.disabled
echo 'blacklist 8723bu' > /etc/modprobe.d/disable-8723bu.conf
reboot
```

Back to 8723bu without a new card image:

```
rm /etc/modprobe.d/disable-8723bu.conf
mv /etc/modprobe.d/x6100-wifi.conf.disabled /etc/modprobe.d/x6100-wifi.conf
reboot
```

Writing a new card image, such as the one with the fix, goes back to 8723bu
by itself. The 20 MHz and channel 12 and 13 settings in `x6100-wifi.conf` are
8723bu's and do not apply to rtl8xxxu.

### Bluetooth tab

| Card | Options |
|---|---|
| ADAPTER | Bluetooth (power), Status, Address, USB dongle, Pairing (3 min) |
| DEVICES | Scan (headphones, keyboards and serial receivers, 16 s), Activity, the device list |
| HEADPHONES | RX to headphones, Volume, Mute speaker, Mic, Mic gain, Auto gain |
| BUTTON PTT | Call or PTT button, PTT on play/pause, PTT on fast-forward / rewind, Safety stop, Last press |
| BLUETOOTH CAT | Clients connected, Port |

- Status: *on* and hidden (paired devices connect, nobody else can pair),
  *pairing* while the pairing window is open, *off*. With the WiFi/BT chip
  switched off in Wireless it says so; if the Bluetooth service on the radio
  stops it says that too, and the page picks it up again when it is back.
- Pairing (3 min): the radio is visible and pairable for 3 minutes, the label
  counts down. Outside the window every pairing request is refused.
- USB dongle (off by default), Mic, Mic gain and BUTTON PTT: a USB Bluetooth
  dongle in place of the radio's own, for a headset's or a
  speaker-microphone's mic and button on the air; see
  [A headset's mic on the air](#a-headsets-mic-on-the-air).
- The list: paired devices first, then what Scan found. Tags: *headphones*,
  *TX mic* (a headset or speaker-microphone in use hands-free: its mic is the
  one that goes on the air), *keyboard*, *phone*, *Serial* (such as a GPS),
  *CAT* (a PC or other CAT client), *new* (not paired yet), *connected*. When a scan moves the devices
  around, the MFK stays on the device it was on.
- MFK press on a *new* device: pair and connect (headphones in pairing mode;
  for a keyboard press its pairing key). A keyboard that never sends its
  name shows as *Keyboard* and its address. Activity says what is going on:
  the code to type on a keyboard (then Enter), or "not found - is it in
  pairing mode?".
- Pair a serial GPS here, then select and connect it in [GPS / Clock](#gps--clock).
- MFK press on a paired device: a menu with Connect or Disconnect, Connect at
  startup (headphones) and Forget. Forget asks again (Cancel is first); after
  it the device has to be paired again.
- One pair of headphones at a time: connecting one disconnects the others. A
  keyboard and a CAT phone stay connected.
- Details: [Bluetooth headphones](#bluetooth-headphones), [Bluetooth CAT](#bluetooth-cat), [a PC on Bluetooth](#a-pc-on-bluetooth).

### Keys tab

**Settings > Keys** on the X6100 and X6200 and **System > Keys** in the
browser share the same assignments. Changes take effect immediately.
See [Buttons and knobs](#buttons-and-knobs) for the action list and defaults.

| Card | Options |
|---|---|
| TOP/SIDE KEYS, SHORT PRESS | FST, ATU, A/B, BAND UP, BAND DOWN, AM, CW and SSB. POWER and PTT stay fixed |
| MAIN SCREEN SOFTKEYS | F1 through F5 on the first GEN page. Each label follows its action |
| FRONT KEYS, LONG PRESS | the long-press action of GEN, APP, KEY, MSG, DFN, DFL and FST (see [Buttons and knobs](#buttons-and-knobs)) |
| HAND MIC KEYS | Hand mic UP/DOWN (Channels, the default: UP and DOWN recall the channels; Tune: they move the frequency a step, as the main knob), F1, F2, F1 long, F2 long; on the X6200 F3 and F3 long too, for the H-22's F3 (see [Hand mic](#hand-mic)) |
| KEY ASSIGNMENTS | Reset defaults restores the four groups above in one step |
| PADDLE | USB paddles: Connected, the dit/dah of each kind, Learn dit and dah, Swap dit and dah, Serial port (see [USB paddle](#usb-paddle)) |
| KEYBOARD | Layout of a USB or Bluetooth keyboard: US by default, UK, German, French and others (see [Keyboard](#keyboard)) |

### Cluster tab

| Card | Options |
|---|---|
| CLUSTER FILTERS | Modes (CW, SSB, DIG, AM/FM), Bands (160 m to 6 m, 4 m, 2 m, 70 cm), Activity (POTA, SOTA, WWBOTA, HOTA, WWFF; none lit = all spots) |
| CLUSTER VIEW | Newest first, All bands, Spot snap hold, Spot snap speed |
| PSK REPORTER | Report decodes (on by default) |

What they do: see [DX Cluster](#dx-cluster).

### TX Cal tab

| Card | Options |
|---|---|
| TX CALIBRATION | IQ offsets, band output gain, codec gain |
| CESSB | on, level |
| TX PROTECTION | SWR protection, [Digital power cap](#digital-mode-tx-level), TX ranges (Ham bands, South Korea, Own list), Own list file (Read again), TX outside ham bands (see [Amateur bands only](#amateur-bands-only)) |
| EXTERNAL TUNER | TUNE power, W; TUNE time limit, s (see [TUNE for an external tuner](#tune-for-an-external-tuner)) |
| S-METER | Preamp, Attenuator (X6200: on supply, on battery), RF gain a step, Measure |

S-meter front end. Where: Settings > TX Cal > S-METER.

The S-meter reading stays put when PRE, ATT or the RF gain change: the
preamp's gain is taken off the reading, the attenuator's depth added, and
for every RF gain step under 100 a fraction of a dB added. The three values
are settings, with the figures measured on one radio as defaults.

| Setting | Range | Default |
|---|---|---|
| Preamp | 0 to 40 dB | 19 dB (X6200: 16 dB) |
| Attenuator | 0 to 40 dB (X6200: 0 to 70 dB, two for each band) | 15 dB (X6200: by band and power, below) |
| RF gain, a step | 0.00 to 2.00 dB | 0.60 dB |

On the X6200 the attenuator takes more off, and how much depends on the
band, on the radio and on what powers it. One radio, with a 13.5 V supply
plugged in, showed 16 dB on 80 m and 40 m, 16 dB on 20 m and 15 dB on
10 m. On its battery alone it showed 31 to 35 dB on 80 m and 27 dB on 40 m,
and earlier 59 dB on 160 m and 24 to 30 dB from 60 m to 10 m. It changed the
moment the supply went in or out, both ways, on Xiegu's firmware too, so it
is the radio, and without ATT the reading stayed the same. Another radio
showed 40 to about 62 dB on 80 m and about 40 dB on 40, 20 and 10 m, on a
power we don't know.

So on the X6200 each band keeps two attenuator figures: "Attenuator on
supply", which the meter uses while the radio runs on an external supply,
and "Attenuator on battery", which it uses on the battery alone. The meter
changes from one to the other when the supply goes in or out, once it has
been steady for 5 seconds, as the TX power top does (see
[Transmitting](#transmitting)), so a plug that flickers doesn't flip it.
After power-on it uses the figure on supply until the battery readings
count (see [low battery](#low-battery)).

The two sliders and Measure set the band the radio is on. Measure sets the
figure for the power the radio is on while it measures, and says which; it
names the band it set, or both parts, and leaves the RF gain to its slider
for the line to fit: "Done on 40m CW and 40m SSB, on battery: PRE 16 dB,
ATT 28 dB." If the supply goes in or out while it measures, it stops and
changes nothing ("Stopped: the supply came or went"). So press Measure once
on the supply and once on battery, on each band you use. Those are the
bands of the band list, but for the CW and SSB parts of 40 m and 20 m,
which share both figures as they share their calibration (see
[S-meter](#s-meter)). A broadcast band is one of its own, so Measure on a
broadcast carrier at 7.3 MHz sets Broadcast 41m, not 40 m. A band never set
starts from these figures, all from the first radio: on a supply what it
took off on every band it was read on, on battery its only figure on
160 m, the mean of four readings on 80 m, and from 5 MHz up the mean of
fifteen from 60 m to 10 m:

| X6200 bands | On the supply | On battery |
|---|---|---|
| 160 m (under 2.5 MHz) | 16 dB | 59 dB |
| 80 m, the 75 m and 60 m broadcast bands (2.5 to 5 MHz) | 16 dB | 34 dB |
| 60 m and up, the 49 m broadcast band and up (over 5 MHz) | 16 dB | 28 dB |

Outside the bands (medium wave, the 120 m and 90 m broadcast bands, the gaps
between the bands) all frequencies share one value of each, which starts at
16 dB on the supply and 28 dB on battery, as on 40 m.

On v0.3.9 and v0.3.10 each band of the X6200 had one attenuator figure. A
band you set or measured there keeps that value, as its figure on the
supply: the one owner who told us they set every band did that with a
supply in. If you set yours on battery, press Measure on that band again,
once on the supply and once on battery. Its figure on battery starts from
the table above.

On the X6200 the one attenuator value of v0.3.8 and before (15 dB, or what
the slider or Measure set) is not used any more: it fit one band at most.
Every band starts from the table above until you set it or press Measure on
it. From then on each of its two figures keeps its own value, also when a
later version changes the table, and also when Measure came out at the
table's figure. That old
value stays stored as it was, so an older version finds it again if you go
back. The X6100 keeps its one value. The preamp is one value for every band,
on both radios, and a preamp value set before stays.

The meter on the screen, the browser Panel and TCI's `rx_smeter` show the
same reading, with these corrections in.

With ATT on, a weak signal, or none, sinks into the radio's own noise, and
the meter shows that noise as it would be at the antenna: on the X6200,
with 16 to 60 dB of attenuator, that can be higher than with ATT off. Those
bars stay grey, as noise.

Measure sets them for your radio, since preamps differ a little. Feed a
steady carrier, from a signal generator (around -73 dBm, S9) or a strong
broadcast station, so the meter reads between S5 and S9+20 (on the X6200
from about S9 to S9+20: feed about -55 dBm, S9+18, from a generator. With
its 16 to 60 dB of attenuator on, a weaker carrier comes close to the
radio's own noise and the reading can wander: "Not steady"), and press
Measure.
For about 12 s the radio reads its meter with everything off, then with PRE
on, with ATT on, and with the RF gain at 40, a second and a half each, and
moves the three settings by what was left over. PRE, ATT and the RF gain go
back as they were, also when you press Stop, leave the tab, transmit or
switch the radio off. A
reading that wanders more than 3 dB during a step, a carrier outside that
range, or ATT taking the reading down to S1 (the attenuator value far too
low: raise it, or feed a stronger carrier) stops the measurement and
changes nothing. A band change stops it too ("Stopped: band changed"): PRE
and ATT belong to the band, so check them on the band you left.

The attenuator value stops at its top, 70 dB on the X6200 and 40 dB on the
X6100. When Measure comes out there it says so, and on the X6200 leaves PRE
and the RF gain to their sliders for the line to fit:
"Done on 80m, on battery: ATT 70, the top, so 70 or more." The attenuator
then takes that much off or more, and with ATT on the meter reads low by
whatever it takes off over the top.

The per band S-meter calibration (Settings > General > CONTROLS) is a
separate correction, for the band's level with everything off.

SWR protection. Where: Settings > TX Cal > TX PROTECTION > SWR protection.

- Off, or the highest SWR allowed, 1.5 to 5.0 in steps of 0.5. Default 2.0.
- When the SWR stays over it for 0.3 s, the transmission stops and the radio
  says "TX stopped: SWR 3.4". Short spikes at key-up don't count.
- Not while the ATU tunes: the tune carrier sees a high SWR on purpose.
- Nor during a [TUNE for an external tuner](#tune-for-an-external-tuner),
  for the readings of the tune's own power and within its time limit: its
  tuner shows a high SWR on purpose too while it matches. Up to v0.3.7 such a
  tuner was stopped by it ("TX stopped: SWR 3.4", #84).
- Nothing stays locked: the next PTT or transmission goes out again. Only
  Winlink waits, 5 minutes on that band (see [Winlink](#winlink)).
- It stops what the radio keys itself: CAT PTT, the PTT button, CW messages
  and the CW keyboard, voice messages, the digital apps and the keyboard
  paddle (it keys again after both paddles are let go). A PTT held on the
  hand mic, VOX and the radio's own CW keyer may key again at once: let go
  and check the antenna.

Stuck TX. Now and then a command from the radio to its base (the board that
transmits) does not get through, and a lost PTT off could leave the radio
keyed. The radio watches for it; there is nothing to set.

- If the base is still in TX 2 s after PTT off, and a command to it failed in
  the 10 s before, the radio sets the TX power to 0. Your power comes back as
  soon as the base is back in RX.
- A PTT held on the hand mic and VOX are never cut: the base keys them itself.
- Each case goes into the base log:
  - "write to register N failed: N resent OK, N lost; resending all
    registers"
  - "base still in TX 1000 ms after an un-key or write error, nothing keying it
    from the GUI: PTT off resent"
  - "base still in TX 2000 ms after PTT off and a write error: TX power set to
    0 (vext 13.8 V, vbat 8.2 V)"
  - "base back in RX: TX power 5.0 W restored (vext 13.8 V, vbat 8.2 V)"
  - "base silent for N ms, battery 8.2 V, external 13.8 V": the base sent
    nothing for more than 0.3 s. Not in the first 10 s after start, at most
    one line every 10 s.
  - "no data from the base for N ms: said on the screen", or "no data from
    the base for N ms, none since the start: said on the screen" when none
    came at all, then "data from the base again after N ms" once it comes
    back: see
    [The waterfall stays black](#the-waterfall-stays-black-and-the-s-meter-does-not-move).
  - "TX: no data from the base for N ms, back to RX": the data stopped during
    a transmission, PTT, the apps and the CW key have let go, and the
    register block gets through (its last try wrote no "register block not
    sent"). N is 3000 or more for one the radio keyed, 30000 or more for one
    the hand mic's PTT, VOX or the KEY jack keyed.
  - "SWR scan: no data from the base for N ms, stopped".

### Info tab

The FIRMWARE card: the project, where its source is, the firmware version and
the baseband version, on the X6200 the PA bias in use and where it came from
("3326 / 3843, the radio's own", see [PA bias](#pa-bias-x6200)), on the X6200
Base firmware and Daily base check (off by default, see [the X6200's base
firmware](#the-x6200s-base-firmware)), then the broadcast list and the factory
reset (below).

Broadcast list, Update: the timetable of the broadcast stations (EiBi,
eibispace.de) for the current season: A from the end of March to the end of
October, B for the rest of the year; if the new season is not out yet the
previous one is used. The note below shows the list in use ("In use: season
A26, updated 2026-10-17, 9,593 stations."). Update downloads it over WiFi or
Ethernet ("Downloading 0.3 of 0.5 MB") and says "Broadcast list updated:
9,593 stations, season A26."; with no connection, "No internet connection.
Connect the radio to WiFi or Ethernet."; if the download fails, "The
download failed, the old list is still in use." The old list stays as a
spare copy. The SWL panel (GENE key of the hand mic, or the "SWL panel" key action) and the station name on
the frequency strip use the new list at once, without a restart.

Factory reset (from v0.127). Where: Settings > Info > FIRMWARE > Factory
reset, Reset.... A panel lists what goes and what stays; hold the MFK down for
3 seconds to confirm, ESC cancels ("Released: reset cancelled"). A press of
the knob does nothing. Then the radio software restarts (a few seconds of dark
screen); the radio does not reboot.

The panel's WiFi line says what happens to the saved WiFi networks: "kept"
when it opens. Turn the MFK right to delete them too ("deleted too"), left to
keep them. Not while the MFK is held down: the hold confirms what the panel
showed. Deleted, they are gone from the copy on the DATA partition as well,
so a card image written afterwards brings none of them back; other network
profiles (Ethernet, USB tethering) and the SSH keys stay.

> **There is no undo.** Download the Backup from the web configurator first,
> so you can put your settings back.

- Reset: all the settings in params.db (band memory and CW messages
  included) and their [last good copy](#settings-file-damaged-restored-from-2026-11-13-1402),
  app frequencies, DX cluster, FT8 UDP, PSK squelch, TCI server and the
  clients allowed to transmit through it (each asks again), the browser
  remote (on again, at its port 50002), time zone, headphone volume,
  Bluetooth CAT.
- Kept: logs (ADIF, QSO, field), memory channels, PSK/Olivia/JTTY macros,
  JS8 texts, voice messages, pictures, recordings, themes, CW trainer
  progress, Bluetooth pairings and autoconnect list, the paired browsers,
  your own TX ranges list (the choice of list goes back to Ham bands), the
  WiFi networks (unless the WiFi line says "deleted too") and SSH keys, the
  radio's network name, Tailscale, and the accounts (Winlink, Wavelog, QRZ,
  HOTA, WWFF). Settings > Wireless > WIFI deletes one saved network: select it
  while it is in range, then Delete.

A card image written over the card does not reset anything either: the image
holds only the system's two partitions, and the radio keeps the DATA partition
it finds after them, with the settings, logs and files (see [Updating the
firmware](#updating-the-firmware)). Its first start also takes back the WiFi
networks and SSH keys from the copy on DATA (`backups/backup.tgz`), unless a
factory reset deleted the WiFi networks. To start clean:

- Settings to the defaults, logs and files kept: Factory reset as above, with
  the WiFi line turned to "deleted too" when the WiFi networks should go as
  well.
- A card with nothing of before: deleting the partitions or a quick format on
  a PC is most likely not enough, as both write only the start of the card;
  the old DATA lies past the end of the image, and the new image's first
  start finds it there. A full overwrite does clear it (SD Card Formatter's
  "Overwrite format", which takes a while); then write the image. Download
  the Backup from the web configurator first, or copy `qso_log.db` and the
  `.adi` logs off the card.

POWER, below Factory reset, has three lines:
- Battery: voltage and charge, for example "7.9 V  66%", or "not fitted".
- External: the external supply and whether it is charging, for example
  "12.1 V  charging", or "none".
- Time left: what the [battery time](#battery-time) is based on, "learned from
  N h on battery, M charges", or "starting values, learning" while it has
  nothing of its own yet.

<!-- IMG settings_power.png: Settings > Info, POWER box -->

STORAGE, below POWER (issue #341):
- DATA partition: the room left on the part of the card where the recordings,
  screen recordings, screenshots, SSTV and WeFax pictures, logs and backups
  go, and its size, for example "11 GB free of 29 GB" ("not known" when it
  cannot be read).
- System: the same for the partition the radio software is on. Updates need
  room there; your files do not go there.
- Low space warning (Off, Under 100 MB, Under 250 MB, Under 500 MB, Under
  1 GB; default Under 100 MB): when a start finds less room than that on the
  DATA partition, a message says so once, some 15 seconds after the start:
  "Card almost full: 85 MB free / Delete recordings or pictures / on the web
  Gallery page". It goes by itself after 8 seconds, needs no key and holds
  nothing up; the next start says it again while the room is still short.
  The web configurator's Gallery deletes recordings and pictures, or
  downloads them as a ZIP first (see [Web configurator](#web-configurator));
  the Files page downloads anything else on the partition.

The warning counts megabytes free, not a part of the card, so a small card
that is simply small does not warn while it still has room. On a DATA
partition smaller than four times the choice it warns under a quarter of the
partition instead (a 200 MB partition at Under 100 MB: under 50 MB). The
default is twice the room under which a screen recording stops (50 MB).

SYSTEM, below STORAGE (issue #233):
- Memory: how much of the radio's memory is in use, for example "182 of
  494 MB in use" ("not known" when it cannot be read).
- Swap: none on the radios' card images.
- Load meter (off by default): thin bars at the left edge of the screen, over
  the main screen, every app and Settings, to see whether a key that did
  nothing came at a busy moment. C is the processor, all its cores together;
  G the GUI's own thread, as a part of one core (the keys, the knobs and the
  screen are all handled by it, one after the other); M the memory in use (S
  the swap, where there is any). A bar is in the theme's normal colour up to
  70 %, orange up to 90 %, red above; the tick on C and G is their
  highest of the last 10 seconds. The dot under the bars lights when the GUI
  could not read the keys for a while in the last 10 seconds: orange from
  0.1 s, red from 0.5 s. A red one is also written in the GUI log (app_logs):
  "load: GUI loop late 640 ms (processor 97 %, GUI thread 88 % of a core,
  memory 41 %)". A press that did nothing while the dot stayed dark was not
  lost to a busy GUI: the keys wait until the GUI reads them, in order. Say
  what the bars and the dot showed when you report it. With the meter on, the
  radio reads three small system files once a second and draws the bars again
  only when one moves; with it off, nothing.

### Walkie tab

| Card | Options |
|---|---|
| WALKIE TALKIE | Walkie Talkie, Main knob steps channels, Microphone, Mini waterfall |

- Walkie Talkie: turns the portrait screen on. Settings closes and the walkie
  screen comes up (see [Walkie Talkie mode](#walkie-talkie-mode)).
- Main knob steps channels: the main knob goes through the walkie channels
  instead of tuning. The same as the MEM/VFO button on WLK 1.
- Microphone: the input used while the walkie screen is up (Built-in, Hand,
  Auto; default Built-in). The Audio tab's input is not changed.
- Mini waterfall: a small waterfall where the walkie screen has its
  bandscope (off by default: the bandscope, as before).

### Voice tab

| Card | Options |
|---|---|
| VOICE | Voice mode, Voice, Rate, Pitch, Volume |
| VOICE BEHAVIOUR | New speech interrupts, Read decoded text, Interrupt delay, Tuning delay, Name repeats |

The settings of the spoken feedback: see [Speech](#speech). On a card image
from before speech the first row reads "Speech: Needs a newer card image";
the settings are kept, nothing is spoken.

### Apps tab

| Card | Options |
|---|---|
| APP MENU | Hidden apps: Show all; a switch for each app of the APP menu |

Which apps the APP key shows (issue #351). Every app of the APP grid and of
the APP button pages has a switch, in the grid's order: Modes, Cluster, xOTA Hunter,
Field Ops, Bands, Propagation, Channels, Scanner, SWR Scan, Recorder, CW Trainer,
Mic Shy, CW Console, CW Keyboard, Mail, GPS / Clock, Screen Rec, Walkie, Birdie Cal, Web radio
(the Internet radio), Zello, SVXConnect, AllStarLink, EchoLink, DMR, D-Star/Fusion, Flights, HF Air Band, HFDL, CB,
Weather and SWL list. All are on by default.

- A switch off takes its app out of the APP grid and off the APP button
  pages, at once. The others close up, in the order they had: no empty tile
  and no empty button in between, and a page fewer when a page's worth is
  hidden (32 buttons on eight pages, 28 on seven, 24 on six, 20 on five, `APP 1:5` to `APP 5:5`).
- Only the menus change. A key you gave to the app in Settings > Keys
  still opens it, and so does anything else that opens it directly. An app that is running goes on, and
  so does what it has under way: a recording, a screen recording, Winlink
  switched on. Screen rec also stays on MFK 3:4, and Walkie Talkie in
  Settings > General and Settings > Walkie.
- Modes is one app: off takes the whole Modes menu out of APP (a key set to
  it still opens it). The modes inside it are not hidden one by one.
- Settings has no switch and is always shown ("Settings: always shown"), so
  there is always a way back to this page.
- Show all turns every switch on again ("All apps shown").
- What is kept is the list of hidden apps, not of shown ones: an app that a
  later version adds is shown until you hide it.

The web configurator's Display page has the same switches and Show all in
its Apps card; a change there shows on the radio at once.

## Transmitting

On an external supply, TX power (PWR) goes from 0.1 W to 10 W on the X6100
and to 8 W on the X6200. The Power knob control, TX power on WLK 1,
the browser panel's PWR, TCI's `drive` (100 % is the radio's top: 10 W, or 8 W on the X6200) and CAT stop there.
Up to v0.3.6 the X6200 also went up to 10 W and asked its base for that
(issue #53). A setting saved above 8 W comes back as 8 W. The TX meter keeps
its 0-10 W scale on both radios, so it shows what the radio measures.

By default both radios stop at 5 W on battery. This matches Xiegu's firmware
(1.0.8) on the X6200 and the X6100's battery rating. Up to v0.3.12 the X6100
had no battery limit and went up to 10 W on its pack (#258). The radio follows
the supply once it has been steady for 5 seconds (and once the battery
readings count after power-on, see [low battery](#low-battery)). With
PWR above 5 W when the supply goes, PWR comes down to 5 W and the radio says
"TX power 5 W on battery". When the supply comes back PWR stays at 5 W: the
top goes back to 10 W on the X6100 and 8 W on the X6200, turn it up yourself.
The 5 W battery limit applies to every control. TCI's `drive` gives 5 W from
50 % up on the X6100 and from 62 % up on the X6200, and the browser panel's PWR
goes back to 5 W.

**Only use this setting with a modified battery pack.** In Settings >
General > CONTROLS, **10 W - modified pack only** lets you set PWR up to
10 W on battery on either radio. The switch is off by default. Choose
**Enable 10 W** at the warning to save the setting, or **Cancel** to leave
it off. Turning it off on battery brings PWR above 5 W back to 5 W with
the same message. External limits stay the same. If PWR is above 8 W
when you plug in the X6200, it comes down to 8 W.

### Logged power with an amplifier

The radio cannot read the amplifier's output. Hold **TX power** on VOL 1:2
or **Power** in a digital app, enter the amplifier's output in watts and
press the tick or Enter. For example, with 2.5 W driving the amplifier and
100 W out, enter **100**. The button shows **LOG 100 W** above **2.5 W**.
**LOG 100 W** stays beside the frequency even on pages without the button.

Every new contact uses that power in the log and in ADIF `TX_PWR`. The
radio's output, power limits, ALC and amplifier controls stay as they were.
Hold the button again to clear it. An empty entry also clears it. Changing
band or mode or restarting the radio clears it automatically.

### Amateur bands only

By default the radio transmits only inside the amateur bands and on the range
of a transverter you turned on, and never on the X6200's receive-only ranges
(#121). Up to v0.3.8 it transmitted anywhere from 0.1 to 55 MHz. TX ranges
(below) narrows that to South Korea's ranges or to a list of your own (#247).

| Band | From | To |
|---|---|---|
| 2200 m | 135.7 kHz | 137.8 kHz |
| 630 m | 472 kHz | 479 kHz |
| 160 m | 1.800 MHz | 2.000 MHz |
| 80 m | 3.500 MHz | 4.000 MHz |
| Alaska emergency channel | 5.167 MHz | 5.168 MHz (its carrier, 5167.5 kHz USB) |
| 60 m | 5.250 MHz | 5.450 MHz |
| 40 m | 7.000 MHz | 7.300 MHz |
| 30 m | 10.100 MHz | 10.150 MHz |
| 20 m | 14.000 MHz | 14.350 MHz |
| 17 m | 18.068 MHz | 18.168 MHz |
| 15 m | 21.000 MHz | 21.450 MHz |
| 12 m | 24.890 MHz | 24.990 MHz |
| 10 m | 28.000 MHz | 29.700 MHz |
| 8 m | 40.000 MHz | 45.000 MHz |
| 6 m | 50.000 MHz | 54.000 MHz |

- One table for every country: the amateur bands of ITU Regions 1, 2 and 3
  together, and the national bands wider than those (60 m as some countries
  have it, 8 m as Ireland's band plan; the other countries' 8 m slots,
  40.66-40.70 MHz, are inside). Your licence decides inside it: 1.85-2.0,
  3.8-4.0 and 7.2-7.3 MHz, 52-54 MHz and 60 m outside your country's
  channels are amateur bands somewhere, maybe not where you are. The radio
  stops only clear out-of-band TX: CB, marine, broadcast, MARS and other
  channels outside the bands, cordless phones.
- Not in the table, the switch below covers them: Ireland's blocks at 30-40,
  45-49 and 54-55 MHz (Irish operators turn it on for those), Somalia's
  5.060-5.250 MHz, Japan's 4.630 MHz emergency channel.
- The Simplex repeaters of [Zello](#zello-simplex-repeater) and
  [SVXConnect](#svxconnect-simplex-repeater) key only inside this table or a
  transverter's range you turned on, whatever TX outside ham bands and the TX
  ranges below say: they can run unattended, and the radio tunes CB and the
  aeronautical bands too (the Scanner's lists, for one), which are outside
  the amateur bands. What they send to the internet follows TX outside ham
  bands: what the radio receives inside this table or a transverter's range
  goes to a Zello channel or a talkgroup; CB, aeronautical or broadcast audio
  only with TX outside ham bands on (MARS, CAP), and then with a warning. The
  [SvxLink repeater](#svxlink-repeater) works on 10 m, 8 m, 6 m and 4 m only,
  both ways, whatever the switch says.

TX outside ham bands. Where: Settings > TX Cal > TX PROTECTION > TX outside
ham bands (also on the web Display page, Transmitter card). Off by default,
and off on every radio after the update to this version, whatever it was
before; a backup restored afterwards brings its own. Turn it on only if you
are licensed to transmit outside the amateur bands (MARS, CAP and the like):
the radio then transmits wherever it can, 0.1 to 55 MHz. The receive-only
ranges stay receive only.

TX ranges. Where: Settings > TX Cal > TX PROTECTION > TX ranges (also on the
web Display page, Transmitter card). Three choices:

- Ham bands: the amateur bands of the table above, and TX outside ham bands
  as just said. The default, and how every radio was before.
- South Korea: only the Korean amateur ranges below, for a radio that has to
  transmit only there to be approved (#247).
- Own list: only the ranges in `/mnt/tx_ranges.conf`, for another country's
  rules (below).

| Band | From | To |
|---|---|---|
| 160 m | 1.800 MHz | 1.825 MHz |
| 80 m | 3.500 MHz | 3.550 MHz |
| 80 m | 3.790 MHz | 3.800 MHz |
| 40 m | 7.000 MHz | 7.200 MHz |
| 30 m | 10.100 MHz | 10.150 MHz |
| 20 m | 14.000 MHz | 14.350 MHz |
| 17 m | 18.068 MHz | 18.168 MHz |
| 15 m | 21.000 MHz | 21.450 MHz |
| 12 m | 24.890 MHz | 24.990 MHz |
| 10 m | 28.000 MHz | 29.700 MHz |
| 6 m | 50.000 MHz | 54.000 MHz |

With South Korea or Own list chosen:

- TX outside ham bands does not take the radio outside them. With Own list,
  a range outside the amateur bands transmits only with that switch on too:
  the narrower of the two always wins.
- Everything below keeps to them as it keeps to the amateur bands: PTT, CAT,
  TCI, the browser Panel, the apps, CW, the tuners, the SWR scan (its sweep
  stays inside the range) and the hold at 0 W for the hand mic, VOX and the
  KEY jack. The CW Trainer's key is refused outside them too, where it
  otherwise goes through at 0 W.
- A transverter's range transmits only where the radio's own output, its IF
  (the frequency less the transverter's shift), is inside them. With South
  Korea a 2 m transverter on a 28 MHz IF transmits from 144.000 to 145.700
  MHz. A shift cannot move the radio's own output outside the ranges.
- Receive does not change.
- The choice is saved at once and kept over a restart and an update. A
  settings reset, a backup from before it, or a settings file the radio
  cannot use brings Ham bands back: look at it after one of those.
- The screen says "No TX on 7.250 MHz", then "TX ranges: Settings > TX
  Cal". The browser Panel and Winlink's page say "7.250 MHz: outside the TX
  ranges (Settings > TX Cal)".

The own list: one range a line, in MHz, from-to, both edges in. A # starts a
comment.

```
# My licence: 40 m and 20 m only
7.000-7.200
14.000-14.350   # all of 20 m
```

- Up to 6 decimals (1 Hz); spaces are fine. A comma for the point, kHz, a
  range from above to, or one outside 0.1 to 55 MHz (what the radio itself
  transmits on) is not read. A line not read is left out, so it only ever
  narrows the list.
- Up to 64 ranges. Ranges that overlap or touch count as one.
- No file, or no line that can be read: the list is empty, and with Own list
  chosen the radio transmits nowhere. The screen says "No TX ranges: Settings
  > TX Cal", Settings "No TX anywhere: no /mnt/tx_ranges.conf".
- The radio reads the file at its start, when Own list is chosen, on Read
  again (Settings > TX Cal, the Own list file row) and on Save in the web
  configurator (the Transmitter card has the list as a text field). After an
  edit over SSH, press Read again. Settings shows the ranges as read and the
  first line it could not read; the GUI's log has each read.

What is checked: the frequency the radio transmits on, the dial, in split
the other VFO, with a [TX shift](#tx-shift) the shifted one. On the X6200
in split the dial too, for the GUI's CW key (the messages, the CW keyboard, a
USB paddle) and what the base keys by itself: its base keys the VFO you listen
on whatever split says. PTT (the PTT key, in CW too, the walkie screen, CAT,
TCI, the browser Panel), the apps, TUNE and the SWR scan move that VFO to the
TX frequency first and are checked there. On either radio the dial turned
while the apps, TUNE or the SWR scan transmit in split is checked too: that
VFO then sends them there; PTT stays on the TX frequency. Not the signal's
width, nor XIT, nor
where an app's tone lands: LSB keyed at 7.000 MHz, a dial at 14.3495 MHz
with +1.5 kHz of XIT, or an FT8 tone near the edge go outside the band.
Keep the signal inside the band yourself.

Refused there. The screen says "No TX on 27.185 MHz" and then, in a line
of its own, "Out of band: Settings > TX Cal" ("Receive only there" where
the radio cannot transmit at all). The browser Panel and Winlink's page
give the frequency and the reason in one line, "... outside the amateur
bands (Settings > TX Cal)". What is refused:

- PTT: the PTT key, the walkie screen, CAT (it answers NG, see
  [CI-V commands](#supported-ci-v-commands)), TCI, the browser Panel and
  remote sessions (the page shows the reason, see
  [Transmitting from the browser](#transmitting-from-the-browser)).
- The digital apps (FT8, FT4, FT2, JS8, WSPR, PSK, Olivia, JTTY, RTTY, SSTV,
  WeFax), the voice messages, Winlink with ARDOP, Mercury, XARA or VerityRF (its page
  says why, see [Winlink](#winlink)).
- CW: the CW messages and beacons (not started there; one moved out stops),
  QRSS, Opera, the CW keyboard, the USB paddle, the PTT key in CW, Field
  Ops' test beacon.
- The radio's tuner (in split checked on both VFOs, at its start and while
  it tunes. On the X6200, base 1.0.8, its carrier goes out on the VFO in
  use, A or B, measured by ea4iln, #201; on the X6100 not known), TUNE for an external tuner, the SWR scan (its sweep
  stays inside the band, see [SWR scan](#swr-scan-and-the-tuner)).
- In split the VFO on the status bar turns red when the other VFO is
  outside the bands. The X6200's dial outside them does not turn it red:
  only the words name it.
- A transmission under way that comes onto such a frequency (a band key, a
  QSY from CAT, TCI or the Panel while PTT is held, an app's slot, a CW
  message, the switch turned off) is stopped: "TX stopped on 27.185 MHz",
  then why. The power is at 0 W until it stops; the tuner gives up
  ("Tuner stopped"), the SWR scan stops as its Stop does.
- The [CW Trainer](#cw-trainer) keeps working on any frequency the radio can
  transmit on: its key sounds the sidetone at 0 W, its PTT does nothing
  there. Not outside South Korea's ranges or the own list (TX ranges above):
  there its key is refused too. KEY Train outside the trainer (the key, the paddle, a message) is
  refused as any CW is. On the X6200 the base's own band table stays open
  for the trainer there (below).

What the radio's base keys by itself, the hand mic's PTT, VOX and the KEY
jack, the radio cannot refuse. Outside the amateur bands it holds the base
instead:

- The TX power at 0 W, whatever asks for more.
- VOX off. Your VOX setting stays as it is and comes back in the bands;
  nothing on the screen says it is off meanwhile.
- KEY Train on. On the X6100 a paddle in the KEY jack in Auto-L or Auto-R
  should then only sound the sidetone (not checked on the bench yet); the
  X6200's base goes into TX at 0 W with Train (#127).
- On the X6200 the base's own band table too (#176): the base itself then
  keys nothing outside it (160 to 6 m, 60 m only from 5.332 to 5.405 MHz),
  as Xiegu's firmware always has it. ea4iln found where: byte 280 of the
  base's calibration block, which the radio software sets open at every
  start. The radio sets it wherever it refuses TX for what the base keys by
  itself, receive only and the WR12 included, and while Birdie Cal runs;
  open everywhere else. The base's table is narrower than the radio's (no
  2200 m, 630 m, Alaska channel or 8 m), and set there the base would send
  nothing, PTT and the apps neither: so it stays open with TX outside ham
  bands on, and on a transverter's IF past 29.7 MHz (145.7 to 146 MHz
  through a 28 MHz IF). Kept in the base's memory only; the radio looks at
  it at every start.
- When: before the radio's receiver goes onto the WR12's IF, at once.
  Anywhere else half a second after the dial stops: each change takes the
  radio about 0.2 s, and one at every step of the knob over a band's edge
  stalled the knob. The hold at 0 W covers that half second. Should the
  radio key within it (PTT, an app, CW, the tuner, the SWR scan), the way
  back goes first and the key about 0.2 s later: a band the base's table
  lacks would otherwise go out at nothing, in split an app's TX frequency
  there too. Never while the base is in TX, by itself too (the hand mic's
  PTT held at 0 W), nor while the radio keys it or within 3 s of its CW
  key: what the base does with its calibration written in the middle of a
  TX is not known. It goes once the base is back in receive, and a CW key
  pressed while one is on its way waits for it.
- While the CW Trainer is open, outside the bands where the radio can
  transmit, the base's table stays open: the X6200's base sounds KEY
  Train's sidetone by going into TX at 0 W (#127), which with its table set
  it might not do there. On our bench (6 Nov, a wattmeter on a dummy
  load) the trainer's sidetone sounded on 9.500 MHz with the table open,
  and nothing went out. Receive only (FM broadcast, the airband, the WR12)
  it is set all the same, and there the trainer's key is refused anyway
  ("No TX").
- Each change is a line in the base log (`/mnt/base_i2c.log`): "open TX 0:
  shut", "open TX 1: opened", at the start "open TX 1: open already". The
  radio writes the base's calibration block back only when two reads of it
  are the same, it holds a PA bias the radio knows (the one sent, or the
  one at the start, see [PA bias](#pa-bias-x6200)), and the rest of it, the
  factory calibration, is as at the start (but byte 0, which a base changed
  by itself). It reads it back after, and writes it once more if it did not
  come back so. A factory calibration not as at the start is left alone,
  and the bytes go into the log; found the same way again at the next try,
  and no write of the radio's in doubt, it is taken as the base's own. After
  a write of the radio's that failed or did not come back as sent, it is the
  radio's to put right: the next try writes it back as at the start ("open
  TX 0: shut: the calibration put back as at the start, ..."), twice at
  most, and then leaves the block alone ("not shut: the calibration not as
  at the start ..., after a write in doubt, put back 2 times").
  Anything else that goes wrong is in that log too ("open TX 0: not shut:
  two reads differ at byte 100 (1 in all)"); the radio tries again 5 s
  later, then twice as long each time up to a minute, never while the base
  is in TX, and the screen says it once, until one goes through: "Base's
  band table not set: TX held at 0 W only", or "Base still keys only inside
  its own band table" when the way back did not go (nothing transmits
  outside the base's table then). Switching the radio off and on brings the
  base's own calibration back, battery in and supply connected too: ea4iln
  read the whole block back as at a cold start (#173, base 1.0.8; see the
  [PA bias](#pa-bias-x6200)).
- The first time the base keys while held the radio says "0 W on 27.185
  MHz", then "Out of band: Settings > TX Cal". On the X6200, once the base's
  table is set, the hand mic's PTT, VOX and the KEY jack key nothing there
  and nothing is said: the radio learns of them only when the base goes
  into TX.
- The hold comes before the base moves: a band key or a QSY from CAT with the
  hand mic's PTT held does not send PWR outside the bands meanwhile. It goes
  once the radio is back in a band.
- Birdie Cal holds the base the same way for its whole run (it tunes the CB
  bands of the band list too), until both VFOs are back where you tuned
  them.

Left uncovered:

- The hand mic's PTT and a straight key in the KEY jack in Manual still put
  the base into TX, at 0 W; on the X6200 only inside its own band table,
  and in the half second before it is set. The hold alone let a little RF
  out on the X6200 (base 1.0.8, an external meter on a dummy load): 0.3 W
  from the hand mic on 2 m with the WR12 receiving, NFM and USB, where the
  radio's own meter read 0.0 or 0.1 W, and under 0.1 W but not nothing on
  5.060 MHz without the WR12. What the X6100 puts out at 0 W has not been
  measured yet.
- On the X6200 the hand mic's PTT, VOX or the KEY jack within half a second
  of tuning from where TX is refused to a band of the radio's that the
  base's table lacks (2200 m, 630 m, the Alaska channel, 60 m outside 5.332
  to 5.405 MHz, 8 m): the base sends nothing until it is let go, as the way
  back waits for receive. After a way back that failed, any TX there until
  the radio has tried again, after the TX ("Base still keys only inside its
  own band table" on the screen).
- The radio's tuner carrier is the base's own, at a power the radio does not
  set: a tune is refused at its start, and one whose dial is moved out is
  given up, but what goes out in between is the base's.
- What the X6100's base itself permits or refuses there is not known.
- With TX ranges on South Korea or Own list the same holds outside them. The
  X6200's own band table covers whole bands (160 to 6 m), so inside it, on
  7.250 MHz for one, the hand mic's PTT still puts the base into TX at 0 W.

Transverters: a transverter's range transmits as you set it up (with TX
ranges on South Korea or Own list, only where its IF is inside them). Both are off
by default (a shift of 0), on the X6100 too. Up to v0.3.8 the X6100's two
were on from the start (2 m and 70 cm through a 28 MHz IF): with nothing
connected, transmitting on 2 m or 70 cm (PTT, an app, CW) sent that IF, 28
to 34 MHz, into the antenna, 29.7 to 34 MHz of it outside 10 m. An X6100
updated from then keeps a transverter you set up (from, to, shift or TX
power limit changed) with its shift; one never changed is off. The two that
gdyuldin's X6100 firmware saves (144-150 MHz with a shift of 116 MHz,
432-438 MHz with 404 MHz) are not taken for yours when they are exactly its
values and nothing else is set: both are off. If you used one as it came,
set its shift again in Settings > General > TRANSVERTERS: 116 MHz for 2 m,
404 MHz for 70 cm (a 28 MHz IF).

The waterfall on a transverter's band shows the band you tuned (144.300),
also on the X6100. Up to v0.3.9 the X6100's waterfall stayed empty there,
the spectrum alone working (#242): its base says with each frame where it is
tuned, the transverter's IF (28.300), and the rows went there, out of the
picture.

Tried on the bench X6200 into a dummy load with an external wattmeter (4 to
6 Nov): the refusals, the 0 W hold and the base's own band table. Not on the
air, and not on an X6100 yet.

### No TX without data from the base

The radio does not transmit what it keys itself while its base, the board
that receives and transmits, sends it no data: none for 3 s, or none yet
since the start (issue #152). The SWR protection, the power and SWR
readings and TX on the screen all come from that data; without it a
transmission would go out unwatched. While the data comes nothing changes:
it comes many times a second (on the X6200 every 35 ms), and the 3 s count
from the last of it.

When it refuses, the screen says "No TX: no data from the base" and then,
in a line of its own, "Baseband: Settings > Info". What is refused is what
the [amateur bands](#amateur-bands-only) refuse outside them:

- PTT: the PTT key, the walkie screen, CAT (it answers NG, see
  [CI-V commands](#supported-ci-v-commands)), TCI, the browser Panel and
  remote sessions (the page shows the reason, "no data from the base", see
  [Transmitting from the browser](#transmitting-from-the-browser)).
- The digital apps (FT8, FT4, FT2, JS8, WSPR, PSK, Olivia, JTTY, RTTY, SSTV,
  WeFax), the voice messages, Winlink with ARDOP, Mercury, XARA or VerityRF.
- CW: the CW messages and beacons, QRSS, Opera, the CW keyboard, the USB
  paddle, the PTT key in CW, Field Ops' test beacon. A message, a beacon,
  QRSS and Opera are not started. The test beacon says "Test beacon on 20m:
  no data from the base" at the first press, and "Test beacon stopped: no
  data from the base" if the data stops before the second press sends. Each
  element is a key of its own: one under way stops at its next element once
  the data has been gone for 3 s.
- The radio's tuner, the SWR scan, TUNE for an external tuner ("No tune: no
  data from the base"; the Panel's TUNE gives the same reason).
- The [CW Trainer](#cw-trainer) keeps sounding its sidetone at 0 W; its PTT
  does nothing, as outside the bands.

At a start the first data can take a while: an X6200 on base 1.0.8 sent its
first 16 s after the start (issue #47). A transmission asked before it is
refused with the same words; once the waterfall moves, ask again.

Not cut by this: a transmission on the air when the data stops (PTT held, an
app's slot, a voice message). The radio goes back to receive once it is let
go and the data has been gone for 3 s, and a tune or an SWR scan is given up
3 s after the last data (see
[The waterfall stays black](#the-waterfall-stays-black-and-the-s-meter-does-not-move)).

What the base keys by itself, the hand mic's PTT, VOX and the KEY jack, the
radio cannot refuse: those still go out without data, with no SWR
protection and no power reading. Don't transmit that way into an antenna
you don't know.

Not tried on the radio yet: checked on the PC build and in the host test
(`tools/base_guard`).

### TX shift

A band can transmit at a fixed distance from where it listens: an FM
repeater's input, or a QO-100 station whose receive and transmit converters
put the satellite at two different frequencies. Where: Settings > General >
CONTROLS > TX shift <band>, kHz (the band the radio is on; not shown on a band
the radio cannot transmit on), or the web configurator's Bands page, TX shift
column. The offset can be up to 10 MHz up or down (9999 kHz in Settings).

- With a shift, split comes on and VFO B stays at VFO A + the shift, in A's
  mode: tune A anywhere (the knob, a memory, the band keys, CAT, TCI, the
  apps) or change its mode, and B follows. The radio listens on A and
  transmits on B.
- The status bar shows the shift in place of SPL-A ("-600k", "+1.6M"); the
  Black Metal and Total Black themes show it after the other VFO.
- The VFO key gives the reverse: on VFO B the radio listens on the
  repeater's input (A = B - the shift) and transmits on its output; the
  status bar reads REV. The VFO key again goes back.
- In Settings, turn off the switch next to the offset to transmit on the
  receive frequency. Turn it back on to use the saved offset again. The
  switch controls split. Entering a new nonzero offset turns it on.
  Setting the offset to 0 clears it and turns split off. At 0 the switch
  is disabled so it leaves ordinary split alone.
- To pause or resume a stored shift on the X6200, hold **AGC** (F2 on the
  MFK 2:4 page). A tap still changes AGC. On the X6100, hold the physical
  AGC key. In Walkie Talkie mode, hold AGC on WLK 3.
- The shift belongs to the band: another band has its own, or none. For
  repeaters in part of a band only, give them a band of their own on the web
  Bands page (for example 10m ending at 29.520 MHz and a "10m FM" from 29.520
  to 29.700 MHz) and the shift to that one: tuning into it brings the shift,
  tuning out of it takes it away.
- While the shift is on, VFO B is the shift's: a frequency or a mode written
  to B (CAT, A=B) goes back to A + the shift in A's mode (on REV the other
  way round).
- The radio transmits only where it can and may (the
  [amateur bands](#amateur-bands-only), a transverter that is on). Where
  the shift takes B off them (below 0 Hz too, where B itself stops at 100
  kHz), the VFO on the status bar turns red (in Black Metal and Total Black
  the other VFO's frequency), and PTT, the apps, CW, the tuner and the SWR
  scan are refused with "No TX on ... MHz" and the reason. The web Bands
  page checks a shift against what the hardware can do, not the amateur
  bands: it saves one only where the whole band, shifted, can transmit (6 m
  with +5000 kHz, 55-58.9 MHz, is refused), so a shift it saves can still
  take B outside the amateur bands, red and refused there as above. The
  Settings row takes any shift.
- The digital apps (FT8, FT4, JS8, WSPR, RTTY, SSTV...), the SWR scan, the
  voice messages and TCI's audio go out on the TX frequency, so they work in
  split and with a shift: for each transmission the VFO you listen on moves
  there with the radio's split off, and both come back after. v0.3.5 moved
  the VFO you listen on and left split on: an X6100 sent FT8 1325 Hz above B
  whatever its offset, and the X6200's base sends these from VFO A in split
  (an FT8 CQ at 1200 Hz with a +700 Hz shift was heard at VFO A + 1325 Hz,
  575 Hz below where it belonged).
- On the X6200 PTT does the same: the PTT key, the walkie screen, CAT, TCI
  and the browser Panel go out on the TX frequency, in the mode of the VFO you
  listen on, and that VFO comes back after. Its base keys the VFO you listen
  on whatever split says, on Xiegu's firmware too: ea4iln measured it (#201,
  VFO A on 7.100, B on 7.150, base 1.0.8). Up to v0.3.9 PTT over CAT in split
  went out on 7.100 with the TX panel showing 7.150. Under PTT the knob moves
  the dial, not the transmission (with a TX shift it does, as the shift
  says); a new frequency on the other VFO, or the VFOs swapped, moves it to
  where the radio then transmits; onto a frequency where it may not, it stays
  where it is at 0 W and stops. A voice message or an app's slot ending under
  it leaves it on the TX frequency, and KEY Train holds as it does at rest.
  PTT pressed while an app's slot or the SWR scan transmits goes out where
  they have the VFO (the slot's frequency, the scan's sweep point as it moves)
  and comes to the TX frequency when they end. A PTT keyed before split comes
  on stays on the dial. What the base keys by
  itself (the hand mic's PTT, VOX, the KEY jack) stays on the VFO you listen
  on, and so does the GUI's CW key (messages, the CW keyboard, a USB paddle);
  the TX panel shows that frequency, and the VFO you listen on for the radio's
  tuner too, measured with either VFO in use (see
  [amateur bands only](#amateur-bands-only)). The X6100's base honours split,
  nothing changes there. ea4iln-debug checked it on their X6200 with a test
  build and a spectrum analyzer (#201): the PTT key, CAT, the hand mic and
  TUNE went out where the TX panel said, and nothing was left on the dial
  after. Not yet on our bench radio.
- Winlink is simplex: it keys only on the frequency the radio listens on.
  With a shift on it does not key and says "Winlink: no TX, a TX shift is set
  on this band"; in plain split with VFO B on another frequency it says
  "Winlink: no TX, split would send on 14.200.000, not 14.105.000". Up to
  v0.3.6 plain split was let through, and Winlink called the gateway from B.
  XIT and RIT are refused the same way ([Winlink](#winlink)).

Two examples:

- A 10 m FM repeater that sends on 29.620 MHz and listens on 29.520 MHz: a
  shift of -100 kHz on the band it is in. Tune to 29.620; the radio transmits
  on 29.520.
- QO-100 through converters to and from 28 MHz, the receive one putting the
  narrowband transponder's lower beacon (10489.500 MHz) at 28.500 MHz, the
  transmit one taking 2400.000 MHz (which comes down at 10489.500) from
  28.000 MHz: a shift of -500 kHz on 10 m. Tune the downlink and the uplink
  follows. The screen and the log then have the 28 MHz frequencies: with
  [QO-100](#qo-100) set up they have the satellite's, and need no shift.

Not tried on the air yet. The hand mic's PTT and the paddle go to the base
directly, without the GUI's check: what the base does with a VFO B it cannot
transmit on is its own TX permit. Outside the amateur bands the radio holds
the base at 0 W for them (see [Amateur bands only](#amateur-bands-only)).

### QO-100

For the narrowband transponder of the QO-100 satellite through converters:
the screen and the log have the satellite's frequencies, the radio itself
stays on the converters' IF (#394). Where: Settings > General > QO-100, or
type a satellite frequency in the frequency box, which turns it on. Off by
default, and then the dial, the log and a [TX shift](#tx-shift) are as
without it.

The transponder is 500 kHz wide and does not invert: what goes up on 2400.000
to 2400.500 MHz comes down on 10489.500 to 10490.000 MHz.

| Row | What to set |
|---|---|
| Satellite frequencies | on: the satellite's frequencies on the screen and in the log while the dial is on it. Beside the switch stands where the dial then has the transponder ("Dial 50.500 to 51.000 MHz"), or why this radio cannot do the IFs you set |
| RX IF of 10489.500, MHz | where your receive converter or LNB puts 10489.500 MHz, in steps of 10 Hz; 50.500 by default |
| TX IF of 2400.000, MHz | what your transmit converter sends up on 2400.000 MHz, in steps of 10 Hz; 50.500 by default |

Two examples, both 245 kHz up the transponder:

| | One IF both ways | Two IFs |
|---|---|---|
| Station | a DX Patrol Groundstation 2, 50.500 MHz both ways | an LNB with a 9750 MHz oscillator, received with the [WR12](#wr12-receiver-x6200), and a transmit converter that takes 51.000 MHz for 2400.000 |
| Radio | X6100 or X6200 | X6200 |
| RX IF | 050.50000 | 739.50000 |
| TX IF | 050.50000 | 051.00000 |
| The dial (the VFO, CAT) | 50.745 MHz | 739.745 MHz |
| The screen, downlink | 10489.745.000 | 10489.745.000 |
| The screen, uplink | TX A 2400.245.000 | TX A 2400.245.000 |
| The radio transmits on | 50.745 MHz | 51.245 MHz |

A QSO in SSB there is in the log, with either setup, as

```
<BAND:4>13cm <FREQ:11>2400.245000 <BAND_RX:3>3cm <FREQ_RX:12>10489.745000 <PROP_MODE:3>SAT <SAT_NAME:6>QO-100 <MODE:3>SSB
```

(An example for the numbers only: from 10489.745 to 10489.755 MHz is the
satellite's middle beacon with its guard bands. Do not call there.)

Setting it up:

1. Set PWR to what the transmit converter takes, before you connect it. PWR
   is one setting for all bands, and the
   [limit of a transverter](#transverter-tx-power-limit) is not for QO-100:
   the power you use on HF goes into the converter. TUNE for an external
   tuner, WSPR and RADE have a power of their own, whatever PWR is.
2. Set the two IFs and turn Satellite frequencies on. For an RX IF above
   54 MHz turn on WR12 on HOST too. A TX shift you gave the band for QO-100
   goes back to 0: it would move the uplink besides.
3. Go there: type the downlink or the uplink in the frequency box (F-INP),
   10489.6 and 2400.1 are the same place on the dial. A channel you save there
   brings you back. With Satellite frequencies still off, typing one turns it
   on with the two IFs as they are set, 50.500 MHz both ways until you change
   them, and the radio says "QO-100 on, dial 50.600 MHz" and "Settings >
   General > QO-100". So a Groundstation 2 on 50.500 MHz needs steps 1 and 3
   only. Up to v0.3.19 the box said "Incorrect freq" until it was on.
4. Listen to the lower beacon, CW on 10489.500 MHz. If it comes in on
   10489.503 your LNB is 3 kHz off: raise the RX IF by 3 kHz. On an X6200
   with one IF both ways keep the two IFs the same and take the error with
   RIT, up to 1.5 kHz: two IFs that differ, by however little, cost it what
   the table below says.

On the satellite:

- The dial counts as on the satellite from 1 MHz below the transponder to
  1 MHz above it; the strip then has QO-100 where the band stands. Everywhere
  else the radio is as without it. With an IF on 6 m, turn Satellite
  frequencies off to use that part of 6 m itself.
- The frequency is the downlink. Beside it stand the VFO that transmits, TX A
  or TX B, and the uplink: under the frequency in VISION, at the top right in
  Black Metal and Total Black, on the small display in Amber Trey. A red "No
  TX" in place of TX A means that the radio does not or may not transmit
  there. The waterfall's scale has the downlink, the TX panel the uplink, and
  the [speech](#speech) says both. The IF's band plan, DX spots and calling
  marks are not shown there.
- Split works as on any band. Both VFOs are on the RX IF, and TX B has the
  uplink of VFO B's dial: with A on 10489.700 and B on 10489.705 you
  transmit on 2400.205.
- The radio transmits on the transponder only. Off it PTT, the apps, CW and
  TUNE are refused: "No TX on 2400.620 MHz", then "QO-100: 2400.000-2400.500
  MHz". The IF it transmits on goes by the rules of any frequency besides
  (see [Amateur bands only](#amateur-bands-only)).
- The radio's tuner and the SWR scan are refused ("No tuner on QO-100", "No
  SWR scan on QO-100"): their carrier would go into the converter, and up.
- A digital mode opened on the satellite stays where the dial is, and so does
  a change of mode in it: FT8, FT4, FT2, JS8, WSPR, PSK, Olivia, JTTY and Feld
  Hell go to USB-D, RTTY, SSTV and RADE keep the mode the radio is in (USB
  there). The band keys in it leave the satellite for the presets of the other
  bands. Opened on another band it goes to the frequency it had, as always.
  Freq in FT8 and JS8 takes a downlink or an uplink too. ALE goes to its own
  channels.
- The log has the uplink as FREQ, the downlink as FREQ_RX, and SAT_NAME
  QO-100, for the QSO log, Field Ops and every digital mode; the CSV of the
  web Logs page has the uplink alone. Your spots (Field Ops, JS8, FreeDV
  Reporter) carry the downlink. Nothing goes to PSK Reporter or WSPRnet from
  there: what the radio has is the IF, a false spot on another band.
- CAT, TCI, Hamlib, Wavelog's live link, the browser Panel, and the text log
  of the keyboard modes keep the IF, 50.745 MHz: set the converters' offset in
  the program there.

What each radio can do. An IF it cannot tune or transmit on is refused, by
name, beside the switch and when you press PTT:

| | X6100 | X6200 |
|---|---|---|
| One IF both ways, up to 55 MHz | every key and app | every key and app |
| Two IFs up to 55 MHz (RX 50.500, TX 28.500) | every key and app | what the radio's software keys: the PTT key on its side, CAT, TCI, the browser Panel, the voice messages, the digital modes |
| An RX IF above 55 MHz (an LNB on 739.500) | no: "X6100 receives only to 55 MHz" | with the WR12, up to 1 GHz; TX as the line above |
| A TX IF above 55 MHz (144 or 432 MHz) that no transverter covers | no: "X6100 transmits only to 55 MHz" | no: "X6200 transmits only to 55 MHz" |

- With one IF and split on the X6200, the hand mic PTT, VOX, KEY jack and
  the radio's CW key use the receive dial. If that dial is outside the
  transponder, the radio holds those inputs at 0 W and refuses CW. The
  side PTT key and apps can still use a valid transmit VFO.
- With two IFs on the X6100, a change to IF shift during an app's
  transmission takes effect when the radio returns to the dial.
- With two IFs the X6200's **hand mic PTT, VOX, KEY jack** and the CW the
  radio keys itself (messages, the CW keyboard, a USB paddle) do not work: its
  base keys those on the frequency it listens on, whatever split says (#201),
  and that is your receive converter. The radio holds them at 0 W, or refuses
  them, and says "QO-100 with two IFs", "Use the radio's PTT key". Only a
  change of the base firmware could do more. The X6100's base honours split:
  everything works there.
- With the WR12 the antenna connector is one for both. The radio puts the
  WR12 in its bypass before it transmits, and the TX IF (51.245 MHz) then
  leaves by the WR12's ANT, where the LNB's 739 MHz comes in: put a diplexer
  there, so that your power does not go into the LNB and its supply. PTT and
  the apps start a few tenths of a second later than on HF, the time the WR12
  takes to change over.

What the radio does not do for you. It does not receive while it transmits,
and AMSAT-DL asks every station on QO-100 to listen to its own downlink while
it transmits: use a second receiver. Nor does it keep you off the beacons and
their guard bands, or tell you how strong you come down: no louder than the
beacons, and no FM. See
[AMSAT-DL's band plan and guidelines](https://amsat-dl.org/en/p4-a-nb-transponder-bandplan-and-operating-guidelines/).

Not tried on a radio with converters, nor through the satellite: checked on
the PC build and in the host test (`make -C tools/radio_wr12 qo100`).

### Transverter TX power limit

A transverter that takes 0.1 to 1 W of drive can have a TX power limit of its
own, so that it never gets the radio's full PWR by mistake (#104). Where:
Settings > General > TRANSVERTERS > 1: TX power limit, W (and 2: for the
second), under the transverter's from, to and shift: Off, the default, or
0.1 W up to the radio's top (10 W on the X6100, 8 W on the X6200) in steps of
0.1 W. Transverters set up before this version have no limit.

- While the radio is tuned through that transverter (the dial in its range,
  or the frequency it transmits on: split's other VFO, a TX shift), nothing
  goes out above the limit. PWR stops there whichever way it is set (the
  Power knob control, TX power on WLK 1, the digital apps' power control, the
  browser panel's PWR, TCI's `drive`, CAT), and the base is held to it
  whatever asks for more: the digital apps, WSPR's own power, TUNE for an
  external tuner, TCI's audio, Winlink, CW, the voice messages, the SWR scan.
  The hand mic's PTT and the paddle key the base directly, at the power the
  radio has set it to: the limit. A band key, a memory or a frequency from
  CAT while the radio transmits: the limit reaches the base before the
  transverter's frequency does, and PWR goes back up only once the base is
  off it.
- With PWR above the limit as the radio comes onto that band, PWR comes down
  to it and the radio says "TX power 0.5 W: transverter 2m" (the band list's
  name for the band, or the transverter's number). Off it again (a band key,
  the knob, a memory, CAT, the transverter's shift to 0), PWR goes back to
  what it was and the radio says "TX power back to 10.0 W", also after a
  restart on the transverter. A PWR already under the limit is left as it
  is, and so is one turned down on the transverter: the PWR from before
  comes back all the same when you leave it.
- The limit set to Off while the radio is on its band (Off is the step
  below 0.1 W), or a move onto a transverter without a limit, leaves PWR
  where it is: the PWR from before comes back once the radio is off the
  transverters.
- PWR held at the limit follows a new one: another transverter's (2 m at
  0.5 W, then 70 cm at 1 W: PWR 1.0 W there), or the limit stepped up in
  Settings while on its band, up to the PWR from before.
- With both VFOs on transverters with a limit (split from 2 m to 70 cm), the
  lower limit holds.
- WSPR's beacon goes out at the limit when its own Power is higher, and
  reports its own Power all the same. Through a transverter the power to
  report is what the transverter puts out: set WSPR's Power to that (its
  steps go up to 5 W), and the radio still drives the transverter at the
  limit at most.
- The radio's own tuner does not tune there (the ATU key held, the "tuner
  tune" action): its carrier is the base's own, at a power the radio does
  not set. It says "No tuner: 0.5 W transverter". TUNE for an external
  tuner tunes, at its TUNE power or the limit, whichever is lower.
- When you leave a transverter band, the [supply limit](#transmitting)
  still applies to the restored PWR (5 W by default on battery).
- The Winlink page's Power row says when the limit is what holds Winlink.

Not tried on a radio with a transverter yet: checked on the PC build.

### SWR scan and the tuner

SWR scan: APP 2:8 > SWR Scan. It transmits a carrier (AM on the X6100, FM on
the X6200) and sweeps it across the span around the frequency the radio
transmits on (the other VFO in split), drawing the SWR as it goes. The scan
opens at 1 W on both radios. A lower PWR setting still limits the carrier.
At very low power the bridge can read low even with RF present.

- The SWR it shows is a guide, not a measurement: the base's SWR bridge has
  diode detectors, which read low at 1 W. On an X6200, an antenna with SWR 4
  on a NanoVNA read 2.2-2.5, one of 2.1 read 1.3, and below about 1.5 the
  radio reads 1.0. The scan shows where the dip is and how wide; for the true
  figure, use an antenna analyzer. Xiegu's manual says the same of its own
  scan.

- Run starts the sweep and the button turns into Stop. Stop, or closing the
  window, ends it and puts the VFO and the mode back. The band beside
  SWR Scan follows the sweep. The large frequency digits stay on the VFO.
- The scan ignores packets without TX or measured output power, even if the
  base reports SWR 1.0. If those packets keep coming for 3 seconds at one
  point, All bands and Calibrate leave that reading blank and continue.
  Only measured points count toward calibration. A band with no readings
  keeps its previous calibration. VFO, Band and Segment stop if there is
  no measured power for 3 seconds.
- Stop saves the last complete VFO, Band or Segment
  sweep. All bands and Calibrate save at the end of the pass. CSV files in
  `/mnt/swr` include frequency in Hz, band, SWR and measured power in watts.
- On the X6200 each reading waits until the power is up. On some radios the
  base (1.0.8) reads no SWR in its own sweep mode (a flat 1.0 in FM and AM,
  jumps far under the true SWR in USB, with the stock firmware too), so the
  radio keys a plain FM carrier, the way the digital apps key (the
  microphones stay out), and after each step the base brings the power up
  from 0 in about a second. The scan averages three readings at each
  point and uses the first settled average at the start of each band.
  A thin line marks the point being read. On the X6100 a sweep takes a
  few seconds. Up to v0.3.8 the X6200 used the base's sweep, and on some
  radios the curve stayed at 1.0 whatever the antenna.
- Sweep (X6200 only, not while scanning): Carrier, the plain FM carrier
  above (the default), or Quick, the base's own sweep as up to v0.3.8: in
  AM, a reading at each step, 50 points from the low edge up, a sweep in a
  few seconds. Quick reads on some radios and stays flat at 1.0 on others
  (with the stock firmware too): on a new antenna, compare it once with a
  Carrier sweep. The choice is kept.
- Range (not while scanning) picks what is swept:
  - VFO: the span around the TX frequency. Span: +/-10, 25, 50, 100, 250,
    500, 750, 1000 or 1250 kHz (20 kHz to trim an antenna by eye, up to
    2500 kHz), and +/-2500 and 5000 kHz with TX outside ham bands on (below).
    The sweep stays inside the band as the band list has it, which follows
    the IARU region (below): in Region 1 2500 kHz on 40 m sweeps 7.000 to
    7.200 MHz, 30 m 50 kHz at most; the frequencies on the plot show the
    sweep, the Span button the span asked. Up to v0.3.8 a wide span sent the
    carrier outside the band, as the stock firmware's sweep does.
  - All bands: one pass over every amateur band the radio may transmit
    on, 160 to 6 m, 32 readings each, drawn side by side with each band's
    best SWR and where. MFK moves the cursor over the bands; a press (or the
    Zoom button) opens the band chosen in the Band range, a second press goes
    back to the overview, the pass kept.
  - Band: one band whole, 160 readings, over and over.
  - Segment: a part of a band, over and over. The segments are read from
    `/mnt/swr_segments.tsv`, one per line, "name<TAB>low kHz<TAB>high kHz"
    (`#` a comment); a line outside a band, or wider than it, is left out.
    Without the file: 40 m CW, 40 m SSB, 20 m CW, 20 m SSB, 15 m SSB, 10 m SSB
    (no FT8 window: the carrier would come back on it every pass).
  - Calibrate: the All bands pass with a 50 ohm dummy load on the antenna
    socket. What the bridge reads there is kept per band and power in
    `/mnt/swr_cal.tsv` and taken off the readings after (the reflection
    coefficient's), "cal" on the plot; a band that reads over 1.5 has no load
    on it (an antenna, an open socket) and keeps what it had.
- With TX outside ham bands off, Band, All bands and Calibrate follow the
  same band list edges as VFO. For example, the default 80 m sweep ends at
  3.800 MHz in Region 1 and 4.000 MHz in Region 2. With the switch on,
  these ranges use the full amateur bands. TX range limits still apply.
- Between two bands the carrier stops, and comes back 0.4 s later on the next:
  the filter relays never switch under power.
- The carrier steps over the NCDXF beacons, the WSPR windows and the 10 m and
  6 m beacon segments.
- VFO, Band and Segment sweep over and over, the sweep before drawn faintly
  under the new one: an antenna trimmed shows at once. The plot gives the best
  SWR and its frequency (the middle of a flat bottom: the base reads in
  tenths) and how wide the antenna is under 2:1.
- Power selects a ceiling of 1, 2, 3, 4 or 5 W for any range. The radio's
  power limits still apply throughout the scan. Above 1 W, three consecutive
  SWR readings over 3 reduce the ceiling to 1 W. During calibration they
  stop the pass instead, leaving the previous calibration in place.
- Scale: Log or Linear.
- With Settings > TX Cal > TX outside ham bands on, the VFO range goes on
  across the bands, up to +/-5000 kHz. The plot says OUT OF BAND TX; outside
  the bands the carrier stops between every two readings (the filters may
  change anywhere there), so a 10 MHz sweep takes about a minute on the
  X6100; and it never sits on the maritime distress and safety frequencies
  (RR Appendix 15, the 2182 kHz guard band whole), the HF search and rescue
  ones (3023, 5680 kHz), the time signal bands or the radio astronomy ones
  (13.36-13.41, 25.55-25.67 MHz). One reading every 62.5 kHz: where the
  resonances are, not how deep.
- Not tried on a radio yet: the All bands pass, the powers over 1 W and the
  calibration were checked on the PC build (`HOST_STUB_ANTENNA=efhw40` gives
  its stub an end-fed half wave's SWR, `HOST_STUB_TXLOG=1` logs every change
  of what it transmits); on the X6200, where each reading waits about a
  second, an All bands pass would take several minutes.
- The sweep stays where the radio transmits. Near the edge of HF (0.1 and
  55 MHz), of a transverter's range, of the amateur band or of the TX range
  (South Korea's or the own list's) the span moves
  inside it, with the VFO's line off the middle, and a range narrower than
  the span is swept whole. Up to v0.3.7 the radio refused the points
  outside, and the curve showed there the SWR of the last frequency it could
  take.
- The dial moved outside the bands during a scan (a band key, the knob, CAT)
  stops it as Stop does, the VFO and the mode back as before the scan: "Scan
  stopped on 26.055 MHz", then "Out of band: Settings > TX Cal".
- It starts only from receive. While the radio transmits or the tuner is
  tuning, Run says "SWR scan: not while transmitting or tuning" and nothing
  moves. On a frequency the radio may not transmit on, it says "No TX on ...
  MHz" and why; while the base sends no data, "No TX: no data from the base"
  (see [No TX without data from the base](#no-tx-without-data-from-the-base)).
- The sweep steps on the base's readings. If the data stops during a scan,
  the scan stops as Stop does 3 s after the last data and the radio says
  "SWR scan: no data from the base" (see
  [The waterfall stays black](#the-waterfall-stays-black-and-the-s-meter-does-not-move)).
  Up to v0.3.8 its carrier stayed on until Stop, the sweep standing still.

The tuner (the ATU key held, or the "tuner tune" action) transmits a carrier
until it has found a match. The radio now gives up a tune that does not end
normally:

- The base has 3 s to start transmitting for the tuner. If it doesn't, the
  radio says "Tuner did not start".
- If the base goes back to receive without reporting a match, the radio
  waits 1 s and then says "Tuner: no match".
- A tune asked while the base sends no data (none for 3 s, or none yet
  since the start) is refused: "No TX: no data from the base" (see
  [No TX without data from the base](#no-tx-without-data-from-the-base)).
  If the data stops during a tune, or less than 3 s before it was asked,
  the radio switches it off 3 s after the last data and says "Tuner: no
  data from the base" (the waterfall and the S-meter stand still, see
  [The waterfall stays black](#the-waterfall-stays-black-and-the-s-meter-does-not-move)).
  On the X6100 the short key at 0.1 W (50 ms) that ends every tune, which
  brings back the base's sound inputs from the GUI and the USB sound card,
  then waits for the data to come back; none if the base is transmitting
  by itself then.
  Up to v0.3.8 the radio stayed in its tuning state, without a word, and
  refused every transmission of the digital apps until a restart (found
  while looking into issue #152).
- In all these cases the tune is switched off and the radio is back in
  receive. Before, it stayed in its tuning state: a new tune and the SWR scan
  did nothing, and CAT and TCI reported TX until a restart. That is the likely
  cause of issue #25, no SWR scan after a tune on 10 m and 15 m.
- Each case goes into the base log (`/mnt/base_i2c.log`) with what the base
  reported, for example "ATU: Tuner: no match (tx 0, atu_status 0,
  atu_params 00000000)". Without data it says for how long instead: "ATU:
  Tuner: no data from the base for 3120 ms".

Not tried on the radio yet: what the X6200's base reports at the end of a
tune with no match.

### TUNE for an external tuner

TUNE sends a steady low-power carrier for a tuner of its own at the antenna
(an LDG, an SGC, a MAT) to match on, from any mode and from inside the
digital apps, without leaving the app or changing the frequency or the mode
(#85). It is not the radio's own ATU, which tunes itself (the ATU key held,
see [SWR scan and the tuner](#swr-scan-and-the-tuner)): TUNE works with the
ATU off, and above 1 W switches it off itself (below).

Starting and stopping it:

- A key: give "TUNE ext. tuner on/off" to a front key's long press or to a
  hand mic F key (Settings > Keys). It works with an app open.
- The Ext tune button of the digital apps: FT8/FT4/FT2 page 4, JS8 page 3,
  WSPR page 2, SSTV page 3, PSK31/PSK63 and Olivia page 6, JTTY page 5. It
  shows the TUNE power, and Stop while it tunes.
- The browser Panel's TUNE button (see
  [Transmitting from the browser](#transmitting-from-the-browser)).
- The same key or button again stops it at once, faded out ("TUNE
  stopped"). So does a change of frequency, band or TX shift ("TUNE stopped:
  tuned away"), of mode ("TUNE stopped: mode changed"), of VFO or split
  ("TUNE stopped: VFO changed"), the ATU switched on during a tune above
  1 W ("TUNE stopped: ATU on", below), and the time limit ("TUNE over: 15 s
  limit").

What goes on the air:

- Outside the apps a carrier on the frequency the radio transmits on: the
  dial, in split the other VFO, with a [TX shift](#tx-shift) the shifted one;
  in SSB, CW, AM and FM alike. The base sends it in USB-D for the tune and
  goes back to the mode after.
- In a digital app a single tone at the app's TX offset, so it lands where
  the app transmits: FT8 on 14.074 MHz with its TX at 1500 Hz tunes on
  14.075.500. JS8, WSPR, PSK, Olivia and JTTY at their TX frequency, SSTV at
  1900 Hz, the middle of its picture. An app used in LSB (SSTV on 40 m)
  sends below the dial, and so does the tune: 7.169.100 for SSTV on 7.171
  LSB.
- At the TUNE power, 1.0 W by default, whatever PWR is set to, higher or
  lower; while it tunes the power never goes above it, PWR turned up
  meanwhile included. Where: Settings > TX Cal > EXTERNAL TUNER > TUNE power,
  W, from 0.1 W up to the radio's PWR top, for a tuner that needs about
  9 W to match (#87). The digital power cap leaves TUNE power unchanged.
  A tune already under way follows the [supply limit](#transmitting)
  once the supply has been steady for 5 seconds. On a transverter's band its
  [TX power limit](#transverter-tx-power-limit) also applies.
- Above 1 W the radio's own ATU goes off first, on both radios, so the tuner
  at the antenna matches alone. The screen says so ("TUNE 5.0 W, 15 s, ATU
  off"), and the ATU stays off after the tune: a press of the ATU key (or the
  "tuner on/off" action) puts it back on. Pressed during the tune, it stops
  the tune: one above 1 W does not go on through the ATU. At 1 W and less, or
  held to 1 W or less by a transverter's limit, the ATU is left as it is, and
  may be switched on while it tunes.
- For at most the TUNE time limit, 15 s by default. Where: Settings > TX Cal >
  EXTERNAL TUNER > TUNE time limit, s: 5 to 30 s.
- The TX panel (in an app the TX strip) shows TUNE, EXTERNAL TUNE and the
  frequency, the power, the SWR and the seconds against the limit ("4 / 15
  s"), also with the TX panel switched off (Popups Freq/Info/TX, see the
  [Display tab](#display-tab)). Stop it when the tuner's lights say it has
  matched: nothing tells the radio that it has, so a low SWR does not stop
  it.

After it everything is as it was: the frequency, the mode, the VFOs and
split, PWR, the app and its TX offset, the band memories. It writes no
setting but the ATU's off above 1 W, and the TX level the digital apps share
is left alone.

The SWR protection stands aside during the tune, as it does while the ATU
tunes, but only within the tune's own limits:

- For the readings of the tune's power: up to twice it and 0.2 W (the base
  overshoots for a moment as it keys, the reading is in 0.1 W steps). A
  reading over that is protected as any transmission ("TX stopped: SWR 3.4").
  From a TUNE power of about 5 W that is more than the radio gives, so the
  protection then stands aside for the whole tune, up to its time limit.
- Until its time limit, and a second after while it unkeys.
- Everything else keeps the protection as set: PTT, the apps, CW, TCI.
- The base keeps its own protection: the X6100's base cuts its power back
  from about SWR 2.5 whatever the radio's setting (#87), so a tuner that
  needs several watts to match may not get them there.

Not where the radio may not transmit; the screen (and the Panel) says why:

- "No tune on 27.185 MHz", then "Out of band: Settings > TX Cal" or
  "Receive only there" (the Panel: "no TX on 27.185 MHz: outside the
  amateur bands (Settings > TX Cal)", or "...: receive only"): a frequency
  the radio may not transmit on (outside the
  [amateur bands](#amateur-bands-only), a band it only receives, split's
  other VFO or a TX shift there).
- "No tune: no data from the base", then "Baseband: Settings > Info" (the
  Panel: "no data from the base"): the base sends no data (see
  [No TX without data from the base](#no-tx-without-data-from-the-base)).
  The radio's ATU is left as it is.
- "No tune: on the air": something else transmits (PTT, an app's slot, TCI,
  Winlink, the ATU, the SWR scan). An app's slot that comes during a tune is
  not sent.
- "No tune: Winlink in session": a Winlink connection is under way (Pat's
  last QSY or the modem's last key less than a minute ago).
- From the Panel also: a browser that only watches, a session without TX,
  control held elsewhere.
- LOCK does not refuse it: TUNE does not change the frequency that LOCK
  holds (the digital apps that hold the frequency while open have the button
  too).

With an amplifier after the radio, put it in bypass (standby) while the
tuner matches, and set the TUNE power for the tuner, not for the
amplifier's drive.

On the bench X6100 into a dummy load: about 0.9 W at the default 1 W from USB, FT8 and CW, and about 10.9 W at
10 W with the radio's ATU switched off first. Not tried yet on the X6200, or with a real tuner on an antenna.

### Digital-mode TX level

The apps that transmit from the radio (FT8/FT4, JS8, WSPR, SSTV, RTTY,
WeFax) set their audio level by themselves.

- The level settles with the ALC working a little (about 1), with the power
  at the setting.
- In the first second or so of a transmission nothing changes. Then, while
  the ALC reads under 1, the level goes up slowly and stops there; when the
  ALC goes over 3 or the power is well over the setting, it comes down.
- Silence in a transmission changes nothing either: no power then is not a
  level too low. [XARA](#xara-experimental) keeps the radio keyed and silent
  for about 3 s while it waits out the other station's CW ID. The readings
  count again about 0.75 s after the audio is back.
- The level found is kept for the next transmission. Not from a WSPR beacon,
  which has its own power (0.2 W by default): its level would pull the one
  FT8 starts from down.
- On the X6200, with Xiegu's base and gdyuldin's up to 1.2.4-rfg7, the ALC
  reading does not follow the audio level, so the level
  goes up until the power reaches the setting and stays there. The ALC it
  reads changes nothing. After the key the X6200's power comes up from 0 by
  itself; while it is still coming up the level waits. Steps up that bring
  no more power go back, judged a few together: the power reading moves in
  0.1 W steps and wobbles, and taken one by one it let the level creep up a
  little each transmission where the power reads around or under the
  setting.
- On the X6200 the modes that send at one constant level (FT8, FT4, FT2,
  JS8, JTTY, RTTY, SSTV, WeFax) do not climb (issue #591). The radio reads
  the power until it is steady, about 2.5 s into the transmission, makes up
  what is missing in one step of at most 6 dB and reads it again. A step that
  brought no more power goes back about 2 s later. FT8 finds its level in one
  transmission, FT4 in two, and the next ones start with it. PSK, Olivia and
  the Winlink modems, whose level varies, still go up slowly.
- From 1.2.4-rfg8 on, gdyuldin's base takes the apps' audio 8 dB louder, and
  its ALC reading does follow the level. The default level (0 dB) usually
  gives the setting there. With the power at the setting nothing goes up, and
  an ALC of 1 or more that stays for about a second takes the level down a
  little, and again until the ALC reads under 1. The level kept is then
  usually a little under 0 dB. The power can read a little under the setting
  (0.9 W of 1 W, 6.8 W of 7 W): within 3 % of it the base leaves it alone.
- On the X6200 the level belongs to the version of the base's firmware.
  gdyuldin's base up to 1.2.4-rfg7 needs about 7 dB more than Xiegu's for the
  same power (measured on one radio at 2 W). After a change of the base's
  firmware, and once after an update from a version that did not keep this, a
  level over the default (0 dB) is not used: it is found again.
- The level never goes so high that the audio would be clipped. Up to
  v0.3.8 the X6200's could climb there over many transmissions (seen:
  33.4 dB, the audio a square wave 14 dB over the default); since then every
  X6200 starts once from the default level (0 dB) and learns it again.
- A transmission that reads 0 W from its first second to its end says so:
  "TX 0 W: level -38 dB, Line-in 10". Not at a 0.1 W setting, where the
  power reading (in whole tenths of a watt) can show 0.0 all along. The log
  gets a line with the level, the Line-in, the ALC and the power set; send it
  with a report. On the X6200 the level then goes back to its default (0 dB)
  for the next transmission, instead of climbing back 8 dB a transmission. A
  Line-in of 0 is the other known cause: see [Audio tab](#audio-tab).
- At start the log has a line with the base's version, Line-in, Line-out,
  Play and Rec gain and the level kept.
- Each transmission that moved the level kept adds a line to the log: the
  level before and after, the windows (half a second each) that decided it,
  and the blocks of silence in it ("tx_player: level -6.50 -> -5.75 dB,
  3 windows decided in 122 blocks, 64 of them silent").

The apps transmit in a data mode, where the base's voice processing (the
compressor) leaves their tones alone: in LSB or USB a transmission goes out
in LSB-D or USB-D, and the radio is back in LSB or USB after it. The sideband
stays the one chosen: SSTV in LSB below 10 MHz and USB above, WeFax in USB,
RTTY in LSB as usual or in USB (the app puts the mark on the higher frequency
in either). FT8, JS8, WSPR, PSK, Olivia and JTTY were in USB-D already. Up to
v0.3.9 SSTV, RTTY and WeFax went out in LSB or USB: with the X6100's
compressor at 4:1, SSTV read 0.1-0.5 W at a 10 W setting (issue #224).

While the AF volume is 0, or the speaker is muted (the mute action, Bluetooth
headphones with Mute speaker, a TCI client transmitting), the TX monitor is
quiet too: the speaker does not play the tones of a digital transmission. On
the X6100 a screen recording still takes them.

TX power while a digital app is open:

- In **Settings > TX Cal > TX PROTECTION > Digital power cap**, choose
  **5 W**, **7 W** (the default on both radios) or **10 W**. This ceiling
  applies to Winlink too. Choosing 5 W or 7 W takes effect immediately.
- **10 W exceeds the usual digital cap and the radio can overheat.** The
  first time you select it, choose **Enable 10 W** to accept the warning.
  **Cancel** keeps your previous choice. The radio remembers both your
  choice and your confirmation across restarts.
- Raising the ceiling leaves PWR unchanged. The radio still uses the
  lowest of PWR, the digital cap and the supply and transverter limits.
  For example, the X6200 on external power still stops at 8 W.
  When you leave the app, the digital cap no longer applies.
- A TUNE in the app uses its own TUNE power, up to the radio's PWR top (see
  [TUNE for an external tuner](#tune-for-an-external-tuner)).
- On the X6200 in FT8 (including FT4 and FT2), JS8, RTTY, SSTV and WeFax,
  turn the inner MFK ring (outer with MFK rings set to Swapped) on any page.
  Each click changes TX power by 0.1 W, from 0.1 W up to the digital cap
  or the lower supply or transverter limit. The knob line at lower left shows the power
  as you turn, or the message line with Knob info off. A tap on Power leaves
  the value alone. A change stays when you leave the app.
- On the X6100 the Power button in those apps still steps through 0.1, 0.2,
  0.5, 1, 2, 3, 5, 7 and 10 W up to the applicable limit, then back to 0.1 W.
- On either radio, hold Power in those apps to [log an amplifier's output](#logged-power-with-an-amplifier).
- [WSPR](#wspr) has its own Power button and leaves the radio's power alone.
- Digital apps normally reopen on their last frequency and mode (see [Opening a mode](#opening-a-mode)).

### ALC in CW

In CW and CW-R the ALC bar of the TX panel and of the S-meter box is grey.
In CW the base makes the carrier itself and its own ALC brings it down to
the power set, so the bar only shows how much it turned it down. Readings
around 5 on a dummy load are normal; there is nothing to adjust.


### Recording voice messages

**Voice messages can be recorded only from the hand mic.** The built-in
microphone cannot record them. This is a limit of the radio's baseband, not
of this firmware: the baseband keeps the built-in microphone off while
receiving and turns it on only when transmitting.

- It applies to MSG > Voice (Rec) and to the Field Ops voice CQ (Rec CQ).
- With no hand mic, after 3 seconds the radio says "No audio: recording uses
  the hand mic".
- Transmitting with the built-in microphone works as usual (Settings > Audio
  > MICROPHONE), also in Walkie Talkie mode.
- The recording keeps 250-3000 Hz, what SSB sends, without the radio's own
  hum and whistles.

### PA bias (X6200)

Each X6200's base has its own PA bias from the factory, one value for the
driver and one for the final, in its calibration block. Xiegu's firmware
reads them at the start and sends them to the base. The X6200 now does the
same: at each start it reads the block before it sends anything to the base,
and sends those values. Versions 0.3.4 to 0.3.8 sent 3360 / 3820 to every
X6200, the values of another radio (issue #173). The X6100 sends its 450 /
650 as before. There is no setting for it.

Where to see it: Settings > Info > FIRMWARE > PA bias, and one line in the
base log (`/mnt/base_i2c.log`) at each start:

- "3326 / 3843, the radio's own" (log: "PA bias 3326/3843 (drive/final):
  this radio's own, from the base's calibration block"). The numbers are
  your radio's.
- "3360 / 3820, own or an old version's" (log: "PA bias 3360/3820: either
  this radio's own or left by an older version until the base loses
  power"). The base keeps in the block the bias last sent to it, until it
  loses power. After an older version ran, or Aether Radio's X6200 GUI, or
  a start of this one on the fixed 3360 / 3820 (the two "fixed" lines
  below), the block shows 3360 / 3820 until then, and a radio whose own
  values are those reads the same. Switching the radio off and on once is
  enough: a normal power-off, battery in and supply connected, gives the
  base its whole block back as at a cold start (ea4iln, #173, base 1.0.8),
  and at the next start the radio reads its own.
- "3360 / 3820, fixed (base: N / M)" (log: "PA bias N/M in the base's
  calibration block is out of range (drive 3024-3696, final 3438-4095): the
  fixed 3360/3820 instead"). A value is taken from the block only within
  10 % of 3360 (driver) and 3820 (final), and under 4096; the two X6200s
  known are 1 % apart. If either is out, both go back to 3360 / 3820. The
  X6100's 450 / 650, which versions before 0.3.4 sent to the X6200, land
  here at the first start after such a version.
- "3360 / 3820, fixed (not read)" (log: "PA bias: the base's calibration
  block could not be read: the fixed 3360/3820 instead"). The radio tries
  the read three times before it gives up.

After a start on either "fixed" line the base keeps the 3360 / 3820 it was
sent, so every later start shows "own or an old version's" until the base
loses power.

The bias goes to the base once at the start. The radio sends its whole
register block to the base every second and after a write error, the bias
in it, so it stays until the radio software stops.

### Register 32 (X6200)

At each start the X6200 sets its base's register 32 to 0x0a, as Xiegu's
firmware does; up to v0.3.8 it stayed at 0, the control library's value.
What the register does is not known, a TX timing value maybe. It is set for
the short RF pulse the X6200 sends at the start of each transmission, well
above the steady level at low power (issue #53); whether it changes that
pulse is not known yet. It goes to the base once, after the base's register
block at the start, and the block the radio sends every second carries it
from then on. The GUI log (app_logs) has one line for it at each start:
"base: register 32 = 0x0a, as Xiegu's firmware". There is no setting for
it, and the X6100 is not changed.

## Digital modes

### Opening a mode

**APP > Modes** (page 1) lists the radio's HF modes. Choose RTTY, JTTY,
PSK31, PSK63, Feld Hell, FT8, FT4, FT2, WSPR, Olivia, JS8, SSTV, WeFax,
NavTex, RADE or ALE. Olivia's Mode button also offers Contestia. Turn the
MFK to choose and press to open. The menu marks the last mode used.
Press Modes again to leave the menu.

- Callsign and QTH: Settings > General > STATION.
- The apps normally reopen on their last frequency and mode. To open RTTY,
  WeFax and NavTex where you are listening, enable **RTTY, WeFax, NavTex on
  current dial** under Settings > General > STATION. This keeps the dial and
  mode when you open one of the three. A channel recall and the GhostNet
  RTTY shortcut still tune their chosen frequency. WeFax Auto Plan can
  subsequently tune a scheduled station.
- The digital power cap applies while an app is open (see
  [Digital-mode TX level](#digital-mode-tx-level)).

### FT8 and FT4

APP > Modes > FT8 (or FT4, FT2). The radio tunes an FT8/FT4/FT2 frequency; the band
keys step through the others. On top the lane, the calls heard over their
offset, then 40 px of waterfall (about a slot) above the traffic (the list)
or the tiles. The main knob moves your TX audio offset; the list or the tiles
fade out while it turns, to show the waterfall under them. The lane, the
tiles, the slot lines and the CQs' look in the list are F4OLI's redesign
(OlivLoze's fork).

**F1** is Page on all five pages. Tap it to go forward or hold it to go
back. Hold **F1** on page 1 to go straight to page 5.

| Page | F1 | F2 | F3 | F4 | F5 |
|---|---|---|---|---|---|
| 1 operate | Page | AA CQ (tap to answer the strongest CQ once, hold for auto, tap to stop) | TX CQ (tap to call once, hold for auto, tap to stop) | Show: All / CQ (hold for the For you strip) | TX Call (hold to type a callsign) |
| 2 the QSO | Page | Auto (hold for Gatherer) | Hold Freq | Retries | Force QSO save |
| 3 the band | Page | Mode: FT8 / FT4 / FT2 | Freq: Preset / 14.091 | Hound: Off / On | Power |
| 4 tools | Page | CQ Modifier | Time Sync | Live Map (hold for Log Map) | [Ext tune](#tune-for-an-external-tuner) |
| 5 | Page | View: Traffic / Tiles | For you | CQ rows: Edge / Filled | CQ limit |

- Show: CQ shows the CQs and the messages to you; All shows all traffic. It
  filters the tiles and the lane as it does the list: a station seen in
  another QSO under All goes from them at once.
- View: the traffic (the list) or the tiles, below. The radio keeps your
  choice until it restarts; it starts on the traffic.
- **F2 — AA CQ (Auto Answer)**. With **TX Call** enabled and no CQ, QSO, Hound or
  Gatherer active, **tap once** to answer one remote CQ. The radio waits for
  the next receive slot with an eligible CQ and answers the strongest by
  SNR in the opposite slot, just like pressing the row. It skips your own
  call and takes the first decode on a tie. A tap uses **Retries** on page 2
  and stops when the contact ends. **Hold F2** to keep answering one station
  at a time with the same retries. Tap F2 to stop. AA CQ never calls CQ itself.
  If a station doesn't reply through the retries or the exchange times out,
  AA CQ skips that call for 30 minutes from the failed attempt. The screen
  briefly shows “AA skipped G4ABC”, for example. You can still press the
  station's row to answer it. Completed contacts stay eligible. Changing
  band or leaving the app clears the list.
- **F3 — TX CQ**. **Tap once** to send one CQ, regardless of Retries.
  **Hold F3** to keep calling CQ and resume after each contact or timeout.
  Tap F3 once to stop. TX CQ ignores other stations' CQs. With **Auto**
  on page 2 enabled, the radio works a caller automatically. With Auto off,
  press the caller's rows to reply.
- Both buttons start with auto off each time you open the app. Only
  continuous operation highlights the button. On RF.Guru, **AA CQ is amber**
  and **TX CQ is green**. Traffic shows a line before and after each exchange,
  for example "Start QSO with G4ABC" and "End QSO with G4ABC". Tiles shows
  these as popups. Hold Freq and Retries apply to each contact. These controls
  are for FT8 and FT4. FT2 keeps its usual finite CQ retries.
- **F5 — TX Call** on page 1 enables or stops transmission. Turning it off
  interrupts a transmission and ends either run. Changing band, dial
  frequency or mode, entering Hound, leaving the app or a high-SWR stop
  also ends the run. Typing a callsign or choosing another station's CQ
  takes over. Your saved Auto setting stays as it was.
- If high SWR stops an FT8 or FT4 transmission, TX Call and TX CQ both switch
  off and the interrupted message is cleared. Even with Auto on, the radio waits
  for you to press TX Call, press TX CQ or select a call before sending again.
- An FT8 or FT4 transmission starts 0.5 s into its slot, as WSJT-X sends.
  One that can only start later (a press up to 1.5 s into the slot, 1.0 s
  in FT4; an answer after a long last decode; a message waiting for the
  slot while the decoder was still busy with the slot before) leaves out the
  part already past, so the rest of the message is where it belongs. A press
  later than that goes in your next slot. One so late that
  more than a fifth of it would be left out (2.5 s of FT8, 1.0 s of FT4; the
  clock set while FT8 is open) is not sent: the radio says "TX not sent: too
  late into the slot", and the message goes in your next slot, its retry not
  used up. FT2 starts as soon as it can (see FT2 below).
- Your grid in a CQ, an answer or a Hound call is the QTH's square in
  capitals: jo21cv goes as JO21. A QTH of 2 characters (JO) sends none.
- Hold Freq: your TX offset does not move to the station you answer.
- Auto: the next message of the QSO is sent by itself, and a station that
  calls you gets an answer, also while you call CQ (what other programs call
  "Res"). Auto alone never answers a CQ. If several stations call you in the
  same slot and one is a POTA activator, that one is answered first. Once
  your RR73 or 73 has gone out, the next station that calls you is answered
  at once; if the other station sends again in that slot (it missed your
  RR73 or 73), it gets that message again first. With Auto: Disabled
  nothing moves on by itself: press the station's row for each next message
  (its report, its RR73). Until then the message queued goes out again, up
  to its Retries, and the other station may give up.
- **Gatherer** (FT8 and FT4 only). Hold **Auto** on page 2 to select it,
  then press **TX CQ** on page 1 once to start. Gatherer keeps calling CQ
  until someone answers. It takes the first caller in decode order, carries
  the QSO through and logs it as usual. After your RR73 or 73 it listens
  for another message. If nobody calls, it sends your CQ again in your
  next slot. If a caller goes quiet, the usual Retries apply to your
  report before CQ resumes. Gatherer never answers other stations' CQs.
- Set **CQ limit** on page 5 before starting. The choices are 5, 10, 15
  (default), 30 or 60 minutes and **Off** for unlimited operation. The
  clock starts at TX CQ and runs across contacts. At the limit the radio
  stops transmitting and disarms TX. Press **Stop** in place of TX CQ,
  turn TX Call off or press Auto to end the run early. Choosing a station
  by hand takes over from Gatherer. Changing band, dial frequency or mode,
  switching to Hound or leaving the app ends the run too. The radio keeps
  your limit and ordinary Auto setting. Gatherer starts off each time.
- Retries: how many times a message goes out with no answer before the QSO is
  dropped (its late RR73 still logs it, see Log). Each press steps 3, 4, 5, 6,
  8, 10, 12, 15 and back to 3; 6 by default.
- Time Sync: for a clock off by a few seconds with no WiFi or GPS to set
  it. Press it as a slot starts (the signals start, or a clock you trust
  shows :00, :15, :30, :45): the clock moves to the nearest slot start (15 s
  FT8, 7.5 s FT4, 3.75 s FT2) and is kept in the clock chip. A clock that
  NTP (WiFi) or the GPS keeps is left alone ("Clock in sync", "The GPS keeps
  the clock"): moved to a press it could only get worse.
- Auto Sync, switched on the [GPS / Clock](#gps--clock) page: Time Sync by
  itself, from the decodes, for a radio with no WiFi or GPS. Off by
  default. In FT8 and
  FT4 (not FT2) it reads the time offset (DT) of each station it decodes,
  one vote a station however often it is heard (a Fox counts once). Once 5
  stations or more were heard in 3 slots or more within the last 4 minutes,
  and they agree, their median says how far the clock is off. At 0.2 s or
  more the clock moves by that, just past the middle of a
  slot the radio does not transmit in, and goes into the clock chip: "Auto
  Sync: clock moved -0.42 s by the decodes of 7 stations". Then it starts
  over with the decodes that follow. It aims at the DT a right clock shows
  on this radio, a little over 0 (the signals reach the decoder a moment
  late), not at 0: 0.15 s until the radio has learned its own, which it does
  by itself while NTP keeps the clock (at home, on WiFi). The clock must be
  within about 2 s first: Time Sync, at
  a slot start, does that. Further off it moves nothing and says so once
  ("too far: press Time Sync as a slot starts"); stations that disagree
  (two groups of clocks) move nothing either. A clock that NTP or the GPS
  keeps is left alone, and so is one a time station set in the last hour.
  Off, the decodes are still read: the GPS / Clock page's "FT8 says" row
  shows what they say of the clock. The system log has a line a minute with
  what it reads ("ft8: Auto Time Sync: median DT ...").
- CQ Modifier: for example `CQ POTA` or `CQ DX`.

The lane. Over the waterfall, each station on the tiles (heard in the last
2 minutes, as Show lets it) has its call written over its offset, on two
lines where calls would meet; a call with no room on either is left out
(its tile has it). Red: a station that called you in the last minute, until
you select its tile.
White: a CQ. Grey: the others. Yellow: your TX offset ("TX") and, in the
tiles, the station selected.

The list (View: Traffic). A line with the slot's time heads its rows, and
the rows go without theirs; your transmissions are in it, in blue, in their
slot. The time is the slot's start (12:00:15), for each row of the slot and
for your TX: read as the slot's tick came, it was 1 to 3 s late on a busy
band, the slot's last decodes running first. Each row has the message, and
on the right the station's time offset (WSJT-X's DT, "+0.2 s": where it
started in the slot minus 0.5 s; the radio's audio path adds about the same
to every station, so look at how they differ, or at all of them moving
together: then it is your clock), the country with its flag, the distance (when the sender sent
a grid and your QTH is set) and the SNR. The country comes from AD1C's
cty.dat (SP2KMO's upstream PR #282). Settings > Display > INTERFACE >
FT8/FT4 info picks what goes next to the SNR: km, mi, Country, Country + km
(the default) or Country + mi. The "Saved QSO" message and the web Panel's
FT8 list give the distance in the same unit. The CQs stand out of the
traffic, to answer them fast:

| Row | Looks |
|---|---|
| CQ, not worked | bright, a green edge, a green CQ tag |
| CQ, worked on another band or mode | a fainter edge, a "worked" tag |
| CQ, worked on this band and mode | the same, struck through |
| a CQ or a call to you from a country not in your log | a yellow NEW tag |
| the other stations' QSOs (Show: All) | grey |
| a message to you | red |
| your TX | blue |

CQ rows (page 5): Edge, the default, draws the CQs as in the table above;
Filled puts them on green rows as up to v0.3.12, bright green a CQ not worked,
darker one worked on another band or mode, darker still and struck through
one worked on this band and mode, with the same tags and no edge (issue
#359). The choice is kept, for FT4 and FT2 too; the tiles and the 1bit theme
look the same with either.

The row the MFK is on, the one a press calls, has the theme's colours of a
selected row, solid, with a frame around it (gold in RF.Guru, yellow in
Outdoor, blue in Classic, cyan in Black Metal and Total Black); a message to
you and your TX keep their red and blue inside the frame. In the 1bit theme it
has a heavy frame. Up to v0.3.13 that row was only a shade lighter than the
others and half see-through: on a green CQ row it showed, on the dark rows
v0.3.13 gave the CQs and the traffic it hardly did, and on Total Black not at
all (issue #355).

The countries of your log are read from the radio's QSO list as the app
opens, and a QSO logged since adds its own; one deleted or imported meanwhile
counts from the next time the app opens. In the 1bit theme a CQ not worked
has a heavy left border instead of the edge.

The tiles (View: Tiles). One tile a station heard in the last 2 minutes:
flag, call, signal (one to five bars, -24 to -4 dB), country and distance,
and a tag: "calls you" with its report (for 3 minutes after its call; the
tile red for the first minute or until the MFK or a touch selects it, the
text white on it, then plain with the tag in grey), NEW (a CQ from a country not in your log), CQ
(or CQ POTA), worked (a CQ of a station worked before), called you (longer
ago, or logged since), QSO (in a QSO with someone else). The stations that
called you in the last 3 minutes come first, red or not, the newest call first, then the NEW CQs, the CQs, the
CQs worked, the others; the strongest first in each. So a tile does not
jump pages as its red goes, and with Show: CQ a station that called you
stays on the tiles for those 3 minutes, also once selected (F4OLI). A QSO logged ends its
station's red. Nine a page, the page under them (1/2) when there are more.
The MFK goes from tile to tile, its station's offset marked on the
waterfall; a press calls the selected station as a press on its last row
would, and the first press with none selected picks the first tile. A touch
on a tile calls it. A press while transmitting stops TX, as on the list.
The list goes on under the tiles: back on the traffic it is where you left
it, still following the new rows from its last one.

A POTA tag after the message marks a station spotted on POTA right now, and
any `CQ POTA`. The spots are the ones the cluster already fetches from
pota.app; with no spots there is no tag.

Worked comes from the radio's QSO list, `/mnt/qso_log.db`: every FT8, FT4,
FT2 and JS8 QSO, and the QSOs imported from `incoming_log.adi`. A QSO
deleted on the web Logs page, or with its whole log on the Field Ops page,
goes from the list too, and from `ft_log.adi` or `js8call_log.adi`: from the
next decode the call is no longer worked, no restart. A QSO whose call,
time, band or mode is changed there is worked under the new ones. Up to
v0.3.12 a deleted QSO stayed in the list (issue #284); those, and the
imported ones, are in no log on the Logs page, which counts them under
Worked before and forgets them on request.

Replying. Turn the MFK onto a row and press it. The radio
answers that station, moves your TX offset there (unless Hold Freq is on) and
turns TX Call on. A press while transmitting stops TX. Touching a row answers
it too; the MFK stays on its row, and on the last row the list keeps
following new messages. Dragging the list leaves the MFK on the row you let
go on. A row with no call in it (free text, shown with Show: All, or a call
shown as `<...>`, see below) has no station to answer: the radio says "No
call to answer in that message" and sends nothing.

Calling by callsign. To call a station before you decode its CQ, set your
TX offset with the main knob, hold **TX Call** on page 1, type the other
station's callsign and press Enter or the tick. The radio turns TX Call on,
replaces any queued CQ and sends the usual CQ answer at your offset in the
first available slot. Auto and Retries work as for a reply from the list.
If the call doesn't fit, the editor stays open for correction and no new
message is queued. Esc cancels. In Hound mode, select the Fox's CQ instead.

The "For you" strip. Stations that call you stay pinned in a strip under the
list, so they do not scroll away.

- Up to 3 stations, one row each, newest at the bottom.
- A row stays 2 minutes after the station's last message. It leaves earlier
  when you send that station RR73 or 73. A band or mode change clears it.
- An MFK press on a row replies, as in the list.
- With the MFK: down past the last row of the list enters the strip; up from
  its first row goes back to the list.
- For you (page 5), or Show held (page 1), turns the strip off: no pinned
  rows, the calls to you stay in the list only, in red as before. On by
  default. The tiles cover the strip: they have the calls to you in red.
- The strip has no title: a line in the "to you" colour sits on top of it.
  It is hidden when empty.

Log. A QSO is logged by itself once both reports are known, when the other
station sends R+report (you called CQ), RR73, RRR or 73. It is logged once:
the same messages again, or a new call from that station soon after, make no
second entry.

- With Auto on, a plain 73 that ends the current QSO stops any queued
  report to that station once the QSO is logged.
- Moving on before the last message comes does not lose the QSO. Answer
  another station (a row, the For you strip, the browser's reply), press TX
  CQ, turn Hound on or off, or let the retries run out, and a QSO whose
  report has gone out, or that is logged already, is kept aside for 4 slots
  (a minute in FT8), counted again at each message of its station. Its late
  RR73, RRR or 73, or its R+report when you called CQ, still logs it, with
  its report and the last of yours that went out (not one made since that
  never went). Up to 4 QSOs wait like this.
- While another QSO is in progress, a late message gets no answer: the QSO
  you went on to carries on. With none in progress (you pressed TX CQ, the
  retries ran out, or the QSO you went on to has ended: logged, and your RR73
  or 73 gone out), a late R+report makes its QSO the one in progress
  again, and with Auto it gets your RR73, so that the other station can log
  the QSO too. TX CQ resumes afterwards if you started it with a hold. In Hound mode
  no late message is answered, and the Fox's QSO is logged by Hound alone.
- A call from that station, or a press on its row, takes the same QSO up
  again, and it goes on as any QSO does.
- A band key, Freq or Mode change drops them, as the station is no longer
  heard there. A QSO that the last decodes from before the change complete
  is still logged with the old dial frequency and mode.
- "Force QSO save" logs the QSO in progress by hand, once both reports are
  known. The TX message and the sequence go on as they were: with Auto the
  station's RR73 gets your 73, and a station that calls you is answered once
  the other one has been quiet for a slot of yours.

The log is `/mnt/ft_log.adi`; the radio says "Saved QSO de ...". The QSO
also goes into the day's log, which the web configurator's Logs page lists
and exports, as the same ADIF record: the time to the second, the band as
ADIF writes it (`40m`), the frequency in MHz to the Hz, no empty fields.
While an activation runs it goes into the activation's log instead, with
the same call, date, time to the second, band, frequency and mode, and the
activation's fields besides: its reference (MY_SOTA_REF, MY_POTA_REF or
MY_SIG and MY_SIG_INFO) and, in Tiles, the tile as MY_GRIDSQUARE. For LoTW,
upload one of the two (see [Where are my logs?](#where-are-my-logs)).

A compound or long callsign. FT8 packs a base call, with /P or /R at most
(ON6URE, ON6URE/P), together with a grid or a report. Any other call of
yours (PA/ON6URE, ON6URE/MM, KF0QGT/6Y, OT4ABCD, up to 11 characters; the
callsign setting says "Callsign is long, QTH will be omitted") goes the way
WSJT-X sends it: in full in the messages without a report, `<W1ABC>
PA/ON6URE` to a CQ and `<W1ABC> PA/ON6URE RR73` or `73` at the end, the
other station's call as a hash; in the reports as a hash (`W1ABC
<PA/ON6URE> R-10` on the air), which the other station knows from your
first message. So a station that has not heard you before can answer you,
and a call to you (`<PA/ON6URE> W1ABC -05`) decodes from the first slot
on, also after a long pause. These QSOs carry no grid. Your CQ is
`CQ PA/ON6URE`, with no room for the QTH or a CQ Modifier: TX CQ says
"Next TX: CQ PA/ON6URE (no QTH or modifier with this call)". A CQ that does
not encode at all (a callsign too long for FT8) is refused at TX CQ, "No
CQ: callsign ... does not fit FT8", and CQ stays off. An X6200 does this
since v0.3.9, whose update brings the FT8 library: up to v0.3.8 it kept its
card image's older one, with which such a CQ went out as free text or as a
hash (`CQ <...>`), or not at all. The other way round,
a station with such a call answers your CQ with `<ON6URE> PA/W1ABC`, no
grid: that is a call to you, answered (by Auto, or pressed) with your
report `PA/W1ABC ON6URE -07`, its call as a hash on the air. A message
whose call shows as `<...>` (`ON6URE <...> -05`) comes from such a call
that the radio has not heard in full yet: it is in red, a message to you,
but Auto does not answer it and a press does not either, as there is no call
to send the answer to; nothing is logged with it. The call shows once a
message of that station's with its full call has been decoded.

CB callsigns. The app works CB stations on 11 m with a CB call as WSJT-CB,
the 27 MHz edition of the desktop program, does, and the two decode each
other. A CB call (26AT101, 1AT106, 999ZZ999, 999ZZ/ZZ: 1 to 3 digits, 1 or 2
letters, then 1 to 3 digits or a stroke and 2 letters) goes in Settings >
General > STATION as any other callsign; the setting says "CB callsign: FT8 sends no
QTH with it; no DX cluster, RBN or Wavelog". Your CQ is `CQ 1AT106`, with
no QTH. With another CB call the QSO goes as WSJT-CB makes it: your call to
its CQ `<26AT101> 1AT106`, then the reports, RR73 and 73 with the other
station's call alone, as free text: it sends `1AT106 -07`, you `26AT101
R-05`, it `1AT106 RR73`, you `26AT101 73` (FT8 has no message with two
such calls and a report). The messages to you name no sender: the app takes
each one for the QSO whose station it heard on that audio frequency (within
25 Hz), else for the QSO going on; Auto answers them, a press does too, and
the QSO is logged as any other, with no grid. One with no QSO it could be
part of is a message to you (red) that nothing answers. WSJT-CB's call as
free text, its call and then yours (`1AT107 1AT106`), is taken as a call to
you too. With an amateur call on the other side, the QSO goes as with a
long call (above). A CB call has no country: its row shows none and the
maps no place. A call such as 1A1, which FT8 packs as a standard one, works
as any standard call, as in WSJT-CB.

Where a CB call goes: PSK Reporter takes CB calls (it shows the 11 m spots
of WSJT-CB stations), so the app's spots go there as any other, except a
free-text message to you, whose sender the app worked out itself. The DX
cluster, the Reverse Beacon Network, the activation programmes and Wavelog
are amateur ones: with a CB call the cluster does not log in (APP > Cluster
says "CB call: no amateur cluster login"; a Login set on its web page is
used as it stands), the RBN does not start, Field Ops posts no spot, and no
QSO with a CB call on either side goes to Wavelog. Transmitting on 11 m goes
by the radio's rule, as anywhere outside the amateur bands: refused unless
TX outside ham bands is on (see [CB](#cb)).

Log Map. Hold Live Map on page 4 to see logged stations on a world map
centred on you, with great-circle paths, a dot and the callsign for each
station. Calls and dots are larger since v0.119. ESC or Live Map closes it.

Live Map. Page 4 > Live Map puts on the same map every station decoded in
the last 15 minutes that sent a grid (a CQ or a reply with its 4-character
square). The dot's colour is the distance from your QTH square: green under
1000 km, blue under 3000, orange under 8000, pink beyond. Stations heard in the
last minute have a bigger, ringed dot and their call first; a call is left out
where it would cover another. A band change empties it. Your own position is
the centre of your 4-character square, the red dot. ESC or Live Map closes it;
the map is a snapshot, open it again to refresh.

For finer coastlines and lake outlines from 4× zoom, copy
[`coast50.bin`](../tools/coast/coast50.bin) (314 KiB) to the top level
of the DATA partition (`/mnt/coast50.bin`). Reopen Live Map, Log Map,
JS8 or the DMR map to see the change. The world view, including
Propagation, and 2× keep the built-in coastline. Without the file the
built-in coastline works at every zoom.

PSK Reporter. Settings > Cluster > PSK REPORTER > Report decodes (on by default)
sends what you decode in FT8, FT4, FT2 and JS8 to pskreporter.info, the way
WSJT-X does: UDP to report.pskreporter.info:4739, batched about every 5 minutes
(up to 30 s earlier or later, at random), each call once per band in 5 minutes.
Your callsign goes with your QTH square cut to 4 characters (JN35, never the
6-character locator) and "OpenX6X00 v0.x.y" as the software; each spot
carries the call, its grid when the message had one, dial + audio frequency,
SNR and mode. Your own transmissions are never reported. With no network the
batch is dropped quietly; nothing waits on it, the decoding goes on. Search
your call on pskreporter.info to see the spots after a few minutes.
In PSK31, PSK63, Olivia and Contestia the text is free, so a station is reported when the
decoder reads "DE <call>" (as in "CQ CQ DE IK1ABC"), with no grid and 0 dB SNR,
because these modes give no S/N figure.

FT2. FT2 (IU8LMC, 2026) is FT4 at twice the speed: 41.67 Bd, 103 symbols in
2.47 s, 167 Hz wide, 3.75 s slots. Mode cycles FT8 > FT4 > FT2; the band keys
step through the FT2 frequencies (1.843, 3.568, 5.360, 7.062, 10.144, 14.084,
18.108, 21.144, 24.923, 28.184, 50.316 MHz). A transmission starts only in the
first 0.8 s of its slot, so that it ends inside it; the "RX" line comes every
4th slot (15 s). QSOs are logged as ADIF MFSK / FT2. From SP2KMO's upstream
port. The knob moves the TX offset 5 or 10 Hz a click when turned fast again
(4 or more clicks in 30 ms), from randal007's upstream fix.

WSJT-X UDP output. While the app is open the radio sends WSJT-X compatible
UDP messages (heartbeat, status, decodes, logged QSOs), so GridTracker or
JTAlert can follow it. From SP2KMO's upstream PR #275. It is set in
`/mnt/ft8_udp.conf` (`enabled=`, `host=`, `port=`, `id=`); the defaults are
port 2237 and the network gateway (your phone on a hotspot) plus the WSJT-X
multicast group. QSOs logged anywhere else on the radio go out the same way,
as "QSO Logged" and "Logged ADIF", also with the FT8 app closed: the QSO
log, Field Ops, the phone's and the browser's Log tab, the CW line and JS8
(#248). So a logger that listens to WSJT-X (GridTracker, JTAlert, a
log program's WSJT-X input) gets the phone and CW QSOs too. `enabled=0` turns
all of it off.

Custom frequency. DXpeditions often work away from 14.074, e.g. H49A on
14.091. Page 3 > Freq lists the mode's preset frequencies, one per band: pick
one with the knob and press. Hold Freq for the keyboard: type the dial frequency in kHz
(14091) or MHz (14.091) and press Enter. The radio goes there in USB-D, the
rows say "RX FT8 Custom 14.091" and the button shows 14.091. It is kept for
the next time. An empty entry, a band key or a Mode change goes back to the
preset list. Range 1800 - 54000 kHz. The web remote's "base" reports it.

Hound mode. For an FT8 DXpedition in Fox and Hound mode (FT8 only). Page 3 >
Hound: On, then select the Fox's CQ and press. The rules are WSJT-X's (K1JT
and the WSJT-X team, GPL v3):

- You call "FOX YOURCALL GRID" in the second period (:15 and :45). Below
  1000 Hz is the Fox's: if your offset is lower it jumps to 1000-3000 Hz at
  random. Calling stops after 2 minutes; press the CQ again to go on.
- The Fox answers alone or inside a multi-stream message, e.g.
  "K1ABC RR73; YOURCALL <H49A> -12". You send "FOX YOURCALL R-xx" with the
  Fox's SNR, first on the Fox's own offset, then 300 Hz away from it.
  It stops after 11 periods (165 s) without RR73.
- The Fox's RR73 ("YOURCALL RR73; ..." or "YOURCALL FOX RR73") logs the QSO
  and TX stops. Decodes from the second period (other Hounds) are ignored.
- TX CQ and Hold Freq do nothing in Hound mode. The RX rows show the state,
  e.g. "Hound: calling H49A". Hound is off each time the app opens.
- A compound or long callsign of yours (PA/ON6URE; see above) goes to the
  Fox only as a hash, not in full as in the other QSOs: a Fox that has not
  heard it in full reads "H49A <...> JO21" and cannot work you.

The multi-stream messages are now decoded in any FT8 session (ft8_lib left
them out); the Fox's call shows as `<...>` until its CQ has been heard.

SuperFox. Not supported. The SuperFox signal (WSJT-X 2.7) is a 1500 Hz wide
polar-coded waveform. Its code tables in WSJT-X are licensed for WSJT-X only
("NOT free software ... no derived work" without IV3NWV's written
permission), so they cannot go into this firmware, and the Fox check is a
one-time code verified on an internet server. Old-style Fox and Hound works.

### JS8

A JS8Call-compatible decoder and keyboard in the radio, with all four speeds
(Normal, Fast, Turbo, Slow) decoded at once.

First steps:

1. Set callsign and QTH in Settings > General > STATION. JS8 will not send
   without a callsign.
2. The radio clock must be within about 2 s: WiFi sets it, or use Time Sync
   (page 3) after some stations have decoded. It shifts only JS8's own
   timing (a drift shown on the top line); hold the button to reset it.
3. APP > Modes > JS8. The radio tunes the nearest JS8 frequency; the band
   keys step through JS8Call's (or GhostNet's) frequencies, or type your own
   (Settings..., Freq). While JS8 is open the RX filter is 200-3000 Hz, noise
   reduction, noise blanker and notch are off, and the digital power cap applies;
   all go back when you leave.
4. The board shows the stations of the band as cards. Heartbeat (page 1)
   tells them you are here; those that hear you answer and come first,
   "heard you" with their report. A card turns red only for a message to you. Turn the MFK onto a card and press:
   the conversations open on that station.
5. While a message is queued or transmitting, F4 becomes Stop TX on every
   JS8 page, including chat. Tap Stop TX, press F4 or press the MFK to stop
   sending. ESC also stops sending from the board or chat.

Nothing sends by itself: AUTO (automatic replies), HB (heartbeats) and HB ACK
are off every time the app opens.

Buttons (the first one of each row turns the page, hold to go back):

| Page | Buttons |
|---|---|
| 1 | Heartbeat (hold: HB in Settings), CQ (hold: auto CQ), Chat (the station chosen), Inbox (n new) |
| 2 | Query > (HW CPY? first), Reply, Send..., View: Board / Messages / Stations |
| 3 | Time Sync (hold: reset), Power, Ext tune, Settings... |
| 4 | Translate, Map |

The board, the main view: a card for each station of the band, nine a page,
those that heard you first (a heartbeat answered, a call), then the others,
newest first. A card shows the flag, the call and a tag on its top line, and
the country and distance (from their locator, else from their country's
middle, "~") with the signal as you hear it, as bars, on its bottom line
(the bars above the tag where the tag has no room beside the call). The
tag: "2 new" (messages for you not read; a heartbeat's
answer, the SNR report, is not one), "heard you
-12" (their report, in grey), else what they sent last (CQ, HB, X6100). A card is red for a
minute after a message to you, or until the MFK selects it or you open its
conversation; a heartbeat's answer alone does not light it (F4OLI; up to
v0.3.13 every answer made it red for 3 minutes and counted as new). The selected
card is framed; the MFK goes from card to card, its press opens the
conversations. On the right of the TX line: the stations heard and "HB:
say you're here", then after a heartbeat its time and how many heard it,
and the board's page. View (page 2) goes to the list of messages, then the
table of stations, then back to the board.

Turn the main knob to move the TX offset. As you turn, the board or list
steps aside to show the TX band on the waterfall, then returns about a
second after you stop.

The conversations: on the left every station you are talking with (a
message for you, one of yours to them, a heartbeat of yours they heard),
newest first, their flag, last words and unread count; on the right the one
chosen, theirs on the left, yours on the right in blue, their country,
locator, distance and the reports on top. The MFK goes from one station to
the next, its press opens Query > for it. Buttons: < Board, Reply, Query >,
Write... (words for them; MSG first puts them in their Inbox) and Close Chat;
F1, F5 or ESC go back to the board (Heartbeat is on its page 1). The lane and
the TX line stay above it.

From v0.3.14 the small texts of the board and the conversations are one font
size larger, and in the theme's colour for secondary text where they were in
its greyed one (issue #345): a card's country and distance (on a red card in
the callsign's colour), the line over the waterfall and the last heartbeat at
the right of the TX line, a conversation's line on its station, the last
words and the times in the list of stations (in the selected row's own text
colour), the times beside the messages and the line on the way back. As many
cards and rows as before; a card's country and distance have the room up to
its tag, and the rows of the list of stations are as tall as the list lets
them be. VISION, whose type is larger already, keeps its sizes and takes the
colours.

Settings..., Small text: Normal / Larger (issue #345). Larger draws those
small texts one font size larger again, and with them a card's tag and the
calls in the lane over the waterfall (those two not in VISION, where they
fill their place as they are); it is kept. The cards and the rows stay as
many and as large as they are, so a long country and distance may end in dots
("Shetland Islands 1031..."). Normal is the default.

Up to v0.3.17 a card's tag was at its bottom right and the signal bars at its
top right, and the country and distance ended in dots where the tag began
("Netherlands ~1121..." beside "heard you -1"). Now the tag is beside the
callsign and the bars are at the bottom right, so the country and distance
have the bottom line up to the bars. Where the callsign leaves no room for
its tag beside it (a long one as MM0VIK/P with "heard you -12", and VISION's
larger type with any "heard you"), that card is as it was.

The message window (Reply, Send..., Write...): Enter sends. ESC, the MFK
held (with a keyboard), the on-screen keyboard's keyboard key, or the same
button again closes it without sending; what you typed is kept ("Not sent:
kept for Send... or Reply") and comes back in the next window that starts
the same way (Send..., or Reply and Write... to that station), also after
the app was closed (not after a restart). A message sent is forgotten, and
so is one whose text you empty before closing. Up to v0.3.12 the button
again did nothing and the words were lost (issue #280).

Heartbeat (page 1) sends one at once; it reads "Heartbeat auto 10 min"
while the automatic ones go out. Held, it opens Settings on HB to turn them
on or off.

Settings... is one list of the switches set once, each row doing what its
button did: AUTO, HB (on, off) and its interval (the knob), HB ACK, Hold,
Show: No HB / Directed / All, Speed and the selected station's speed,
Decode: All speeds / My speed, Freq: JS8 / GhostNet / kHz (and
GhostNet's nets, reminder and RTTY),
Activation: Off / POTA / SOTA and its reference, Log prompt, Log QSO, a
heartbeat now, Alerts, APRS, Groups / INFO / STATUS / Relay, Small text:
Normal / Larger, and Clear the
list. A switch shows its new value on its row; ESC or Settings... closes it.

The screen: over the waterfall a lane of the calls heard in the last 3
minutes, each over its offset (the one selected in the warning colour,
those with a message to you in the last minute in red, as their card, TX where you send); the newest rows of the
waterfall; the TX line; the list. Each message shows its sender's flag,
country and distance on the right where it fits (the distance from the
locator they sent, else from their country's middle, "~"); the Stations view
has the flag before the call and a country column.

A message for you or your group comes in: besides the line in the list and
the beep, a box says "Message from ..." with its text, their country and
distance. The MFK's press opens it in the Inbox (Reply there); ESC or any
button leaves it in the Inbox for later. It does not open over the keyboard
or a list.

What it does:

- One-press messages (SNR?, GRID?, INFO?, STATUS?, HEARING?, AGN?, RR, 73),
  an Inbox for `MSG` messages, relays and store-and-forward like desktop
  JS8Call.
- Saved messages (page 2, Query >, Saved messages >): ten texts of your own. The
  MFK's press sends one, holding it edits it. They are separate from INFO and
  STATUS: words typed into one stay as they are when you change INFO. Put
  `<MYINFO>` or `<MYSTATUS>` in it instead and it sends the INFO or STATUS set
  at that moment. The list shows these filled in, so hold the MFK on a message
  to see which it has. They are edited on the radio only, not on the web pages.
- Log: the Log popup (Settings..., Log QSO, or when a QSO ends with 73/SK) saves to
  `js8call_log.adi` in desktop JS8Call's ADIF format, with POTA/SOTA
  activation fields. FT8 keeps its own `ft_log.adi`.
- Map (page 4): the stations of the JS8 log on the same map as FT8.
- Translate (page 4): the message on the list's cursor, translated into the
  GUI's language; see [GhostNet](#ghostnet), Translation.
- Alerts: beeps for messages, CQs and new stations, and purple alert words.
- APRS through JS8 gateways: grid and GPS position beacons (optionally with a
  message), POTA and SOTA spots, SMS, email and Winlink.
- Rows in the list: blue sent by you, red to you, green a CQ, dark blue to a
  group, purple an alert word.

The @X6100 group, for stations running this firmware. It is in Groups by
default, and everyone is free to take it out:

- Messages to @X6100 show in red like those to you, also under Show: No HB
  and Directed. In Show Stations, a station heard sending to @X6100 gets a
  small X6100 tag at the end of its row. While you are in the group, a MSG
  to @X6100 goes in the Inbox.
- The radio never transmits to the group by itself: no automatic answers,
  heartbeat acks, ACKs or relays for @X6100 traffic, with AUTO on or off,
  in the group or not. Only what you send yourself goes out.
- To leave it: Settings... (page 3), Groups, INFO, STATUS, Relay...,
  Groups: @X6100. Delete @X6100 from the text and confirm; the radio shows
  "No groups" (or your other groups). It stays out after that, also after a
  restart or an update. To join again, type @X6100 there.

Known limits: relays, store and forward, and most APRS items are not yet
proven on the air (only the grid spot and SMS are). The main screen's
waterfall stands still while JS8 is open.

#### GhostNet

GhostNet is a weekly JS8 net for emergency communication, with a net in
each region on Thursday evening and data bridges between the regions on
Saturday. Freq (Settings..., page 3) has two GhostNet items:

- **GhostNet mode: 7.107 + its groups** tunes 7.107 MHz, the GhostNet
  frequency of the weekly nets (the band keys step through GhostNet's list:
  3.575, 7.107 and 14.107), and puts @GHOSTNET, @GSTFLASH and your regional group
  in Groups (Settings..., page 3: Groups, INFO, STATUS, Relay...). The
  groups go in once; take any of them out in Groups as you would @X6100.
  The row "GhostNet groups: ..." in the list says what you are in. With
  AUTO on, JS8 answers the queries sent to your groups (SNR?, GRID? ...) as
  desktop JS8Call does; AUTO is off every time the app opens.
- **GhostNet: nets, reminder, RTTY...** opens GhostNet's popup:
  - Reminder N min before: On / Off (Off by default). On, a message comes
    up N minutes (10 by default) before each net you chose, over whatever
    screen is open, in the message box above the bottom buttons. It never
    comes while the radio is transmitting: then it comes after, until the
    net starts. When none is chosen yet, the first press chooses your IARU
    region's weekly net (Region 1 Europe, Region 2 North America, Region 3
    Australia).
  - The nets of the next 7 days, each window on its own row: the day and
    time in UTC, in brackets the radio's own time when the time zone
    (Settings > General > DATE / TIME) is not UTC, the mode, the frequency and the net.
    Press a row to choose that net for the reminder or to take it out; the
    rows of the nets chosen are green with a `*`. The reminder comes before
    each net's first JS8 window only. VARA and ALE windows need a PC and are
    not listed; neither is the voice window (LSB 7.190, emergencies only).
  - RTTY 7.077 MHz, 45.45 baud: closes JS8 and opens the RTTY app on
    7.077 MHz USB with Rate 45.45, Shift 170 and Reverse off, for the RTTY
    window of the net, for this time only: when RTTY closes, its own Rate,
    Shift and Reverse come back (the weather stations' 50 baud and 450 Hz,
    for example), also when you turned them while it was open, and so do
    the frequency and mode you were on before, as with any app.
- **@GSTFLASH**: while @GSTFLASH is in your groups, a message to @GSTFLASH,
  or with the word @GSTFLASH in it, comes up in red in the message box for
  20 seconds ("EMERGENCY @GSTFLASH: ..."), with three beeps when Alerts >
  Beep is on, and its row is marked as an alert. The message is only shown:
  nothing in it is run or answered.
- **Regional group**: @GN, the country's three-letter code and the
  department, for example @GNURY01. The country is the radio's (Settings >
  General > STATION > Country, or the first-start guide's), the department
  is set on the web page GhostNet (Groups). A group typed there goes before
  the one made from the country. Without either, only @GHOSTNET and
  @GSTFLASH go in.
- **Own net**: a net of your own (a club's or a region's) with its weekday
  and time in the radio's time zone, length, frequency and mode, set on the
  web page GhostNet. It shows in the popup's list and the reminder treats it
  like the others.

Translation, through MyMemory (mymemory.translated.net, Translated's free
translation memory, used without a key and without an account). GhostNet's
nets are held in English, and some in Spanish:

- **Translate** (page 4): in View: Messages (page 2) turn the MFK onto a
  message, press Translate. The translation into the GUI's language
  (Settings > Display > INTERFACE > Language) comes on a line of its own
  under the message, with the language in front ("NL: ..."), and in its
  bubble in the conversations, and stays while the radio is on. It
  translates from English, or from Spanish when the message reads as
  Spanish; with the GUI in English, from Spanish.
- **Translate arriving messages** (GhostNet's popup, Off by default): each
  message that arrives in English (or Spanish) is translated the same way,
  on any frequency. Messages already in your language, heartbeats and SNR
  reports are not sent.
- **Mine into English first** (GhostNet's popup, Off by default): the first
  OK in the message window puts your text into English, in the letters JS8
  can send, in the window; check it and press OK again to send it, as it is
  or changed. The callsigns and @groups at the front stay as typed. A text
  in English already stays as it is ("English already") and the next OK
  sends it; with the GUI in English the switch does nothing.
- What goes to MyMemory: the text of the message and the two languages,
  over the internet (WiFi or Ethernet), only when you press Translate or
  turn one of the two switches on. The callsigns and commands at the front
  of a message stay on the radio; callsigns, locators, @groups, <macros>
  and e-mail addresses inside the text go as [1], [2] ... and are put back
  in the translation. No callsign of yours, no e-mail address and no
  account. A text translated once is kept (300 texts, until the radio is
  switched off) and not sent again.
- MyMemory's free use is about 5000 characters a day. When it is used up
  the radio says so with the hours until more ("MyMemory's free
  translations of today are used up: more in 9 h") and asks nothing until
  then. No answer from MyMemory: "No answer from MyMemory".
- A translation is a machine's: read it as a help, and check what you send.

The web page GhostNet (Operating > GhostNet in the web configurator) has
the same settings, and more:

- The nets of the next 7 days in UTC and, in brackets, the radio's own time
  (its time zone in Settings > General > DATE / TIME), the window now on
  marked, a star where the reminder comes. VARA, ALE and voice windows are
  there too.
- Reminder: on or off, the minutes before, the nets it is for (the own net
  among them).
- Own net: on or off, its name, weekday and time in the radio's time zone,
  length, frequency (kHz, or MHz under 100) and mode (JS8, RTTY, LSB, USB).
- Groups and translation: the regional group typed by hand (@GN and up to
  12 letters or digits), or the department (up to 3 letters or digits) for
  a group made from the radio's country (the page says which one is used);
  the two translation switches.
- Messages: what JS8 heard to GhostNet's groups, or on GhostNet's
  frequencies (the GhostNet list in use), and what you sent there, the
  newest first, with their translations; messages to @GSTFLASH again in a
  red card at the top. The JS8 app writes them to `/mnt/ghostnet_log.txt`;
  past 256 KB it becomes `ghostnet_log.txt.1` (the one before that goes)
  and a new one starts. No heartbeats or SNR reports.
- Stations heard, with their groups, and a short guide to taking part.

A change saved on the page is used on the radio within seconds, also with
JS8 open; the GhostNet popup and the page write the same file.

The settings are in `ghostnet.conf` on the DATA partition (`/mnt`). The
times are GhostNet version 1.5's (github.com/s2underground/GhostNet), in
`/usr/share/x6100/ghostnet_nets.txt`. A file `/mnt/ghostnet_nets.txt` in the
same format is read instead, for a newer schedule before the next firmware
update; the file says how its lines are made.


### WSPR

APP > Modes > WSPR. The radio tunes the nearest WSPR dial frequency (USB-D,
WSJT-X's list); the band keys step through the others. Cycles are two minutes
from the even UTC minute, so the clock must be right to about a second (GPS
or NTP).

- RX: every cycle not used for TX is decoded at 1:54. The spots go to the
  top of the table (UTC, band, SNR, DT, audio Hz, drift, call, grid, dBm,
  km from your QTH). The band is the one the cycle was heard on, so the
  rows stay right when Hop changes the band.
- TX % (0, 10, 20, 33, 50): the chance that a cycle is a beacon, chosen at
  random as in WSJT-X. TX next sends one beacon in the next cycle; press
  again before that cycle to cancel it. Turning TX % to 0 cancels a beacon
  it had already chosen for the next cycle.
- Stop TX: while a beacon is on the air, and in the second before it starts,
  the TX next button reads Stop TX. A press takes the beacon off the air at
  once and turns TX % to 0 and TX next off. The rest of that cycle is idle;
  the next cycles receive until you press TX % or TX next again. Closing WSPR
  (ESC) also stops a beacon and turns TX % to 0.
- WSPR always opens with TX % at 0, also after a power-off with WSPR open:
  no beacon goes out until you press TX % or TX next.
- Power (page 2) is WSPR's own: 0.1, 0.2, 0.5, 1, 2 or 5 W, 0.2 W by
  default. The radio's power setting is not changed: the radio goes to
  WSPR's power for each beacon and back to its own after it. These steps
  are the WSPR levels (20, 23, 27, 30, 33, 37 dBm) that the radio's 0.1 W
  steps reach exactly, so the power the beacon reports is the power it
  sends. 0.25 W is not one of them: the X6200 would send 0.2 W.
- After the update WSPR beacons go out at 0.2 W until you choose another
  power. Before, WSPR used the radio's power, and its Power button changed
  it for SSB and the other apps too.
- A standard beacon sends the callsign, the first 4 characters of the
  locator and the power. For a compound call such as `XX0/XX0XXX`, the
  first beacon on each band sends the full call and power (Type 2). The
  next beacon on that band sends the 4- or 6-character locator, a hash
  of the full call and the power (Type 3). The two alternate. TX next
  still sends one beacon per press.
- If WSPR cannot encode the callsign or locator, TX next and TX % show
  an error and stay off. Check Settings > General > STATION. WSPR checks
  the locator before each beacon and for each batch of received spots.
  A current GPS fix takes priority. Without one, WSPR uses the latest
  saved QTH, even if you changed it while WSPR was open.
- The main knob moves the TX audio offset (1410-1590 Hz).
- Upload: the spots of each cycle go to WSPRnet (plain HTTP over WiFi). The
  status line counts what was sent and what failed. Each cycle's spots go
  with that cycle's dial frequency, also when Hop has changed the band since.
- Page 2: Power and TX %, the same 0, 10, 20, 33, 50 steps as on page 1,
  Ext tune: a carrier at the TX offset for an external tuner, at the
  TUNE power, not WSPR's (see [TUNE for an external tuner](#tune-for-an-external-tuner)),
  and Hop (F5): band hopping on or off, below.
- Page 3: the bands of the hop. While it is up the table shows the eleven
  bands with their WSPR frequency, their use, their slots and whether the
  ATU has a match stored for them. F2 Band (or the MFK) chooses a row, a
  hold of F2 goes back one. F3 Use sets that band to Off, RX or RX+TX. F4
  is Hop, as on page 2. F5 Go to tunes that band now, as the band keys do.

#### Band hopping

Hop on (page 2 F5, or page 3 F4) makes the band follow WSJT-X's
coordinated hopping, so everyone who hops this way is on the same band at
the same time: the minute of the hour picks the band, in ten 2-minute slots
every 20 minutes.

| Minute | :00 | :02 | :04 | :06 | :08 | :10 | :12 | :14 | :16 | :18 |
|---|---|---|---|---|---|---|---|---|---|---|
| Band | 160m | 80m | 60m | 40m | 30m | 20m | 17m | 15m | 12m | 10m |

Then again from :20 and from :40. Hop off: WSPR stays on its band as
before.

- Each band is Off, RX or RX+TX (page 3); this counts only with Hop on. At
  first the ten slot bands are RX and 6m is Off, so nothing transmits until
  you set a band to RX+TX.
- A slot whose band is Off goes to the other bands that are on, in turn
  (WSJT-X picks one at random; here each gets the same share, the same on
  every radio). 6m has no slot of its own: set to RX or RX+TX it takes its
  turn in those Off slots. Every band Off: WSPR stays where it is.
- The band changes only between two cycles, after the beacon and after the
  decode has the cycle's audio, never in the middle of one. Hop on goes to
  the band of the next cycle at the end of this one; WSPR opened with Hop on
  goes there at once.
- TX % and TX next work as before, on the bands set to RX+TX. A band set to
  RX never transmits: TX next stays armed for the next RX+TX band.
- The band keys and F5 Go to still change the band at once, until the next
  hop.
- A band with no WSPR frequency in the list (the web Digital modes page)
  is skipped. With two on one band (60m), the hop uses the one nearest
  WSJT-X's.
- The header shows "Hop", and "Hop, RX only" on a band that receives only.
- The web Digital modes page sets Hop and the bands too.

**The antenna and the ATU.** Hop sends no tuning carrier by itself. The
radio remembers each match the ATU finds, per frequency (within 25 kHz),
and sets it again when you come back there with the ATU on. So:

- With the ATU on, a band set to RX+TX transmits only when a match is
  stored for its WSPR frequency. Without one that hop is RX only, and the
  message says so ("40m: no ATU match stored, RX only"). Page 3's ATU match
  column shows Stored or None for each band.
- To store one: with Hop off, page 3, choose the band, F5 Go to, then hold
  the ATU key. Once on each band you transmit on is enough: the WSPR
  frequencies don't change. The ATU off: every RX+TX band transmits on the
  antenna as it is.
- If a match is off all the same, the SWR protection stops the beacon, as
  before.
- An external tuner is not seen by the radio, so this rule can't cover it.
  One that keeps its own memory per band: tune it once on each RX+TX band
  with Ext tune (page 2) before hopping. One that needs a carrier at every
  band change can't follow the hops yet: keep a single band at RX+TX and
  the others at RX.

Example: a multiband vertical with the ATU on. Page 3: 40m, 30m and 20m to
RX+TX, 160m and 6m Off, the rest RX. Go to 40m, hold ATU; the same on 30m
and 20m (the ATU match column then reads Stored). TX % to 20, Hop on. At
:06 WSPR is on 40m and may beacon there, at :02 it listens on 80m, at :00
(160m Off) it takes the next band that is on in turn.

### SSTV, WeFax and NavTex

These apps work on known frequencies, so they don't need the waterfall. They
fill the screen in the same look as WSPR, and Freq. opens the list to tune
from (the MFK chooses, a press tunes). The header shows the station or
frequency and the receiver state. Leaving the app gives the VFO back.

- NavTex: NAVTEX 518 and 490 kHz, NAVTEX HF 4209.5 kHz and the HF MSI
  frequencies. The MFK scrolls the text.
- DSC (in NavTex, Mode: NAVTEX / DSC): receive only, MF/HF distress and
  safety calls on 2187.5, 4207.5, 6312, 8414.5, 12577 and 16804.5 kHz (Freq.
  lists them). One row per call, the newest on top: UTC time, category
  (DISTRESS, URGENCY, SAFETY, ROUTINE, ACK), the caller's MMSI with its
  country, then the nature of distress, ALL SHIPS or the called MMSI and the
  proposed mode and frequency. Distress rows are red, with the position and
  the time it was valid. A `?` marks a call whose error check failed. Save
  (page 2) writes the calls to the Files page.
- WeFax: the DWD (Germany), Northwood (UK) and Athens (Greece) stations and
  NOAA's Boston, New Orleans, Pt. Reyes, Kodiak and Honolulu (US). Your own
  stations come after them, under Channels: every [channel](#channels) whose
  name starts with WEFAX (upper or lower case). The list and the header show
  the rest of its name. A channel holds the dial, and the app listens 1.5 kHz
  above it: for a station on 7795.0 kHz, tune 7793.5 kHz USB on the main
  screen (not in the app: it gives the VFO back when it closes), APP >
  Channels > Add, then Edit for the name (WEFAX JMH); or on the web
  configurator's Memories page, frequency 7.7935. A channel on one of the
  stations above (the WEFAX channels a new radio starts with) is not listed
  twice. View (page 2) chooses Big (default), Full (the whole fax) or Small,
  the old low panel that keeps the main waterfall visible above it.
- SSTV: calling frequencies, LSB on 80 and 40 m (3.735, 3.845, 7.165,
  7.171 MHz) and USB above (14.230, 14.233, 18.160, 21.340, 24.975, 28.680,
  50.510 MHz). The picture is on the left, the decoder state on the right,
  the decoding progress in the thin bar under the header. The decoder is
  TheMurusTeam's 1KO125 beta8 one, with a tolerant VIS detection.

WeFax buttons. WeFax opens in RX Auto: it waits for the start tone of a fax,
and saves the fax at its stop tone (or at the next start, or when Auto Plan
moves on). A fax of under 200 rows is a false start, noise taken for a start
tone, and is not saved (a chart is about 1300 rows); Save does save it.

| Page | Buttons |
|---|---|
| 1 | Auto Plan (Plan next HH:MM), Bulletin, All Charts, Close |
| 2 | Freq., RX Auto / Cont, View, Clear |
| 3 | Align, Tilt, Save, Power |
| 4 | Night Auto / On / Off |

Waiting for a fax in Auto, the picture is dark and says what comes next: the
chart Auto Plan takes, its station and frequency, when ("21:36 UTC, in 19
min") and the two after it; with Auto Plan off, that a fax starts by itself
at its start tone. The chart shows as soon as its first rows come in.

Night (page 4) dims the charts at night, white paper would dazzle: Auto dims
them when the sun is down at the station's locator (6 degrees under the
horizon, by the clock; never without a locator or a set clock), "Night Auto
(on)" says it is; On and Off force it. The live picture, the tiles and the
full screen are dimmed alike, a saved chart is not changed.

The Bulletin, All Charts, a chart large, the full screen and Fix have their
own buttons; wherever the app is, F5 goes one level up (ESC too), F1 back to
page 1. The status line under the picture says what the MFK does there. Up
to v0.3.12 the pages were Freq./RX/Clear/Close, Align/Tilt/View/Save, the
browser and Power; the Fax Browser (a list of names, Fix Align and Fix Tilt
on a fax open) became All Charts and Fix in v0.3.13.

| Where | Buttons |
|---|---|
| Bulletin, the tiles | Auto Plan, Open, All Charts, < Fax |
| All Charts, the tiles | Open, Newest, Delete, < Fax |
| A chart large | Full Screen, Fix, Delete, < Tiles |
| Full screen | Fix (F3), any other button back |
| Fix | Auto Tilt, Undo, Cancel, Save & Back |

Delete takes a second press within 3 s: the first one turns the button into
"Delete? Press again" and asks "Delete this chart?"; the chart and its preview
go at the second.

Fix shows the whole chart over the screen, the buttons left visible, with
upright lines to judge its frame by. It first finds the tilt that straightens
the chart (a station's line rate and the radio's never quite agree, each row
comes a little earlier or later and the chart leans): "Tilt -185 (auto)" a
few seconds after; then the MFK touches the tilt up by one, VOL moves the
chart 8 px a step (Align), a press of the MFK (or Auto Tilt) searches the
tilt again. A chart with nothing upright to go by says "no clear tilt" and
the MFK sets it from 0. Undo goes back to the chart as saved, Cancel leaves
without writing (ESC too), Save & Back writes it over its file, with its
preview, and goes back to the chart large.

Auto Plan (page 1) leaves WeFax on its own for the day: the radio follows a
plan of the DWD and Northwood charts (UTC), each on the frequency that comes
in best at its hour (Northwood: 2618.5 kHz at night, 4610 from 06:00, 8040
from 09:00, 4610 from 16:12; DWD: 7880 by day, 3855 at night), tuned in USB
10 s before the chart starts. The button shows the next slot's time ("Plan
next 13:56"), the header too. The plan and the way it keeps the best copy are
F4OLI's (OlivLoze's fork), from his own receiving station.

- A chart coming in is not cut by the next slot; a filler slot of a plan (one
  of your own: the firmware's has none) gives way to a chart of the plan. A chart whose stop tone was missed gives
  way 30 s before its end.
- A clean chart (mark 60 or more) is saved straightened (Auto Tilt,
  as Fix finds it), and its tilt is kept for its station
  (`/mnt/wefax/tilt.conf`, the median of its last five): when the plan tunes
  the station again, Tilt is set to it and its charts come in straight. On
  F4OLI's radio DWD's is about -185, Northwood's about -10.
- Each fax gets a quality mark (0-100: stripes, noise, lost sync, fading,
  times 0.8 when its stop tone was not heard), in its name with the chart:
  `wefax-20261116-062315-NW-surface-analysis-00Z-q91.png`. A fax saved by
  hand or out of the plan has the mark only.
- A chart is sent several times a day: of one chart (the same name within
  16 h) only the best copy is kept; a worse one is not written ("Fax
  dropped: quality 41, a copy has 77"). Charts whose name holds `unknown`
  are all kept.
- Auto Plan stays on: the app opens with it on until its button turns it off
  (off-grid: put up an antenna, open WeFax, the charts come). Tuning by hand
  (Freq., the knob, the web page) stops it until the app opens again.
- Opened during a chart of the plan (with more than 2 minutes of it to come),
  the app takes the chart from where it is: its first 30 rows tell a chart
  from noise, on noise it waits for the next start. Its top is missing and,
  its phasing missed, it can sit sideways (Align in Fix); a full copy of the
  chart replaces it when one comes in.
- The plan is in the firmware (tools/wefax_plan/plan.json, from a 48 h watch
  in November 2026, made for western Europe, each chart named from its title
  as received; DWD's 05:25 and 18:00 charts are the North Atlantic surface
  analysis, in the Bulletin's Analysis; Northwood's 00Z analysis and 24 h
  forecast come again at 04:00 and 05:12 on 2618.5 kHz, its 06Z analysis
  at 09:00 and 10:00 on 8040, the best copy kept); a `/mnt/wefax/plan.json` of the
  same form replaces it (`"slots"`: `t` the UTC start, `st` the station, `hz`
  the frequency the fax is on, `prod` the chart's name, `dur` its length in s,
  690 by default, `fill` true for a filler).
- The browser remote has it too: `wefax plan` and `wefax unplan`.

Bulletin (page 1) shows each kind of chart (analysis, forecasts at 24 h,
36-48 h and 3-5 days, sea and swell, wind, significant weather, rain and
visibility, ice) as a tile, eight a page: its newest copy of fair quality (a
newer poor one, noise or a fade, does not push out a good one; a poor copy
shows only when there is no other), how old it is (the dot green under 6 h,
orange under 24 h, red older) and its quality in a word (good from mark 70,
fair from 30, poor under); a kind with no copy yet says when the plan has the
next one, and the chart coming in draws in its tile ("receiving 40 %"). The
MFK picks a tile, its press (or Open) shows it large: the whole chart, its
station and frequency, when it was received (UTC), its quality, the next
copy, what the dots mean; for a kind with no copy yet, its next four
broadcasts. The MFK goes through them there, < Tiles goes back. A press there
(or Full Screen) shows the chart over the whole screen: the next press goes
x2, then 1:1 (the pressure figures readable), then whole again; the MFK moves
up and down, VOL left and right, a small map in the corner shows where.

All Charts (page 1, or F4 of the Bulletin) has every chart saved as tiles
too, the newest 128 first, named in words (Analysis, Forecast 48 h, Upper air
36-48 h, Sea and swell 12 h, Unsorted for a fax not of the plan) with the
time it was received (UTC), the station and the quality; Newest goes back to
the first one. The tiles come from a small preview of each chart in
`/mnt/wefax/thumbs`, made when it is saved; a chart saved before gets one the
first time it is shown ("preparing" for a few seconds), and the preview of a
chart deleted on the web Gallery goes when the tiles open. The kinds and the
charts in each are the plan's `"bulletin"` (a `/mnt/wefax/plan.json` can have
its own). Bulletin, All Charts, the viewer and Fix are F4OLI's too.

The VOL knob works as on the main screen: turned it changes what it is on
(volume, squelch, RF gain, the filter edges...), a press of VOL switches
between that and choosing what it is on. Up to v0.3.9 it was the volume only
in WeFax (#226).

SSTV buttons:

| Page | Buttons |
|---|---|
| 1 | Start Auto RX, Start Manual RX, RX Mode (Manual RX), TX |
| 2 | Freq., RX Pics Browser, Delete picture, Auto RX Restart (on: a new VIS during a picture starts a new one) |
| 3 | Ext tune, Power, Denoise (ON/OFF), Close (ESC also closes) |

Denoise. SSTV 3:3 > Denoise, on by default. When a picture is complete the
radio saves it as it came off the air (`sstv-20261016-143205.png`), cleans
it and saves the clean copy next to it (`sstv-20261016-143205_dn.png`); the
screen shows the clean one. The clean-up removes the coloured dashes that
QRM and fading leave along a line and the single wrong dots, then evens out
the grain a little without softening edges. A picture without noise comes out
the same. Two limits: a line drawn only 1 pixel high goes with the noise, and
in Robot 36/72 a colour dash covers two lines, so it stays. It takes about
0.1 s per picture after the decoding; the live picture while receiving is
the raw one. With Denoise OFF only the original is saved. In the RX Pics
Browser and the web Gallery both files are listed, the
`_dn` one first with the original right below it; delete either one on its own.

SSTV TX. TX opens the TX menu (turn the MFK, press to choose):

- CALL CQ: a picture with CQ CQ SSTV and your callsign on it.
- REPLY TO / REPLAY TO the target callsign: the reply text on a picture;
  Replay adds a miniature of the last received picture.
- TX IMAGE ONLY: the picture without text. REPEAT LAST TX sends the last
  transmission again.
- SET TARGET CALLSIGN: type the other station's call (Reply and Replay need
  it).
- REPLY MODE: a press switches between AS RECEIVED (the default) and TX
  MODE. As received, Reply and Replay go out in the mode of the last picture
  received whole since the window opened (Martin M1 for a CQ sent in Martin
  M1), and the TX Mode button shows it. Without one, or after Scottie DX,
  which the radio does not send, they take the TX mode as CQ does. Saved
  across restarts.

Then choose the picture, the text (templates like `R575QSB`, `PSEQSL`, `73`)
and its colours; the next press transmits.

- TX Mode chooses Martin, Scottie or Robot. Cancel TX goes back. Halt TX
  stops on the air.
- The TX mode is the one TX Mode was set to last, saved for the next TX
  (CQ, Image only, and Reply with TX MODE), also over a restart; until it is
  first set, the button's mode as the window opened. A received picture no
  longer changes it. Up to v0.3.9 the window opened in Robot 8 each time
  (#229). TX Mode pressed on a Reply in the
  received mode sets the TX mode too. The RX Mode for Manual RX stays as it
  was set for receiving. Up to v0.3.9 every TX went in the mode of the last
  recording Auto RX started, also one a false start (noise) began, so a
  CQ could go out in another mode than the one chosen (#230).
- While a picture goes out the main knob, the band and mode keys and A/B
  leave the frequency, band and mode as they are, as in FT8. Freq. (page 2)
  is off from TX setup to the end of TX: choose the calling frequency
  before TX.
- TX goes through the same player as FT8 and WSPR: the digital power cap, level
  set from the ALC and the power.
- Pictures are in `/mnt/sstv/tx_pics`, text templates in
  `/mnt/sstv/tx_text`; the default ones are copied there at the first start.
  Received pictures are saved in `/mnt/sstv`.
- Pictures can be uploaded from the web configurator's Gallery.

### RADE (FreeDV)

APP > Modes > RADE receives and sends FreeDV's RADE V1 digital voice
(experimental; no RADE V2, no Codec 2 modes). It is jochenhammes' work
(#130), finished for both radios. The window shows Sync, the SNR (dB), the
frequency offset (Hz), the input level, where the speech goes, what was lost
and the processor's time per modem frame. The buttons: Freq., Rec, Send and
Close on the first page; Power, Reporter, Discard and Close on the second.

**Where you hear it.** The radio's speaker can't play the speech: with the
base's firmware it plays the app's audio only in Play mode, and then the base
sends Linux the app's audio instead of the receiver's, so decoding and the
speaker don't go together. The speech goes to:
- **Bluetooth headphones**, with Mute speaker on (Settings > Bluetooth >
  HEADPHONES, the default);
- **the TCI clients**: the VFO-Knob, and the browser's Panel and Remote pages
  with their sound on. While the RADE window is open they hear the speech in
  place of the receiver's audio (RADE's own signal is only a hiss), and
  silence between the overs.

RADE opens only when one of them is connected; otherwise the radio says what
to connect. "Speech to" shows where it goes now.

**Tuning.** The signal is 30 carriers from 750 to 2200 Hz in the audio: above
the dial in USB, below it in LSB. Both stations must use the same sideband.
FreeDV's convention is the one SSB has, LSB below 10 MHz and USB from 10 MHz
up; Freq. opens the FreeDV activity frequencies, and choosing one sets the
dial and the sideband. The filter has to pass 750 to 2200 Hz. Keep AGC and
noise reduction off, and the input level below "too loud": RADE V1 has no AGC
of its own, and a level that is too low or too high loses the sync. It is
amateur radio: send only on the bands and with the privileges you hold.

**Receiving.** "Lost": "input" and "speech" count samples thrown away because
the decoder or the player was behind, "gaps" the breaks in the speech;
"decode" and "synth" are the slowest ms for one 120 ms modem frame, and above
120 the speech breaks up. The callsign that the last End-of-Over carried is
shown after "last over", and only when it reads as a callsign (3 to 8
letters, digits and /, with a letter and a digit). The app reads it in
either form:
- **FreeDV's own**, as FreeDV's program sends it: error correction and a
  check sum, read as FreeDV reads it. It comes through down to about 5 dB
  SNR. FreeDV versions from before July 2026 send / as 0 (K6AQ/5 shows as
  K6AQ05).
- **this app's**, the form rade_c's own test sends (8 characters of 7 bits),
  as this app sends yours. It has no error correction and no check: it needs
  about 15 dB SNR, and below that a bit error can show a callsign a letter
  off.

**Sending: record, then send, not live.** Linux records only the hand mic, and
only while the radio is receiving (the same limit as the
[voice messages](#recording-voice-messages)), so the app works like a voice
message:
- Rec starts the recording from the hand mic and encodes it as you speak (up
  to 60 s); the receiver is off meanwhile. Press Stop (the same button) to end
  it. **Do not press the mic's PTT while recording**: the base would send your
  voice as ordinary SSB. If the radio keys under a recording (the PTT, CAT),
  the recording is dropped.
- The window says "encoding" until the over is ready, then "over ready" with
  its length. Send keys the radio and plays it at **RADE's own power**: Power
  on the second page, 0.5, 1, 2 (the default) or 3 W. The radio's power
  setting and the level the other digital apps use are left alone. The levels
  are low because the power reading follows the average of RADE's signal, and
  its peaks go several dB higher. Stop ends the send. The End-of-Over frame at
  the end of an over carries your callsign (Settings > callsign; the first 8
  characters) in this app's form: this app shows it, FreeDV's own program
  does not. Send again sends the same over once
  more; Discard drops it, and Rec starts a new one.
- Send is refused without a callsign set, while another transmission runs, or
  when the radio does not transmit on this frequency.
- The built-in microphone cannot be used. The level meter shows the mic's
  peak while recording; "too loud" is clipping.

**FreeDV Reporter (off by default).** Reporter on the second page puts the
radio on [qso.freedv.org](https://qso.freedv.org), FreeDV's public list of
the stations on the air, while the RADE window is open. **It publishes your
callsign, your QTH locator and your frequency on a public site**, and with
them when you send, the callsigns of the stations you receive with their SNR,
and your status message if you set one. The locator is the one the radio
works with everywhere: from the GPS while it has a fix, else the QTH locator
of Settings. Press Reporter to switch it on or off; the radio keeps the
choice. It needs the callsign and the QTH locator set in Settings, and the
internet over WiFi or Ethernet.
- While the window is open, the list shows a new frequency within a second
  of tuning, a Send as transmitting until the over ends, and each End-of-Over
  that carries a callsign (the one shown after "last over") as received, with
  the SNR. Closing the window takes the radio off the list.
- Hold Reporter to type the status message, up to 64 characters (kept in
  `freedv_reporter.txt` on the DATA partition). An empty one clears it.
- A QSY request from someone on the list shows on the message line: their
  callsign, the frequency and their words. The radio does not tune or
  transmit because of it.
- **Without the internet, RADE works as it does with Reporter off.** One note
  says it is not connected, and it tries again quietly, waiting longer each
  time (5 s, then up to 2 minutes). Nothing waits for the network: not the
  screen, not the decoder, not a send.
- The connection is encrypted (TLS), and the server's certificate is checked:
  a radio whose clock is wrong connects once the clock is set. The radio
  connects as FreeDV's own radio integrations do, a reporter that does not
  download the list of stations. The mode on the list is RADEV1.

### PSK31, PSK63 and Olivia

Keyboard-to-keyboard modes, ported from SP2KMO's OpenX6100 PSK31 and Olivia
work (randal007's merge). APP > Modes > PSK31, PSK63 or Olivia; Contestia is
in the Olivia window, from its Mode button. The radio
goes to the nearest standard dial frequency in USB-D (PSK 14.070, 3.580, and
on 40 m 7.040, 7.070 or 7.035 by the region of the band plan; Olivia 14.071,
3.5815...); the BAND keys step through the others. The lists, and how to put
your own frequencies in them, are in
[Frequencies of PSK, Olivia and JTTY](#frequencies-of-psk-olivia-and-jtty).
Frequency and mode come back when the app closes.

- The waterfall covers the receive filter; the coloured band is where the
  decoder listens. The main knob moves it (5 Hz a click in PSK, 10 Hz in
  Olivia); in PSK it snaps
  onto the signal underneath when the knob stops. The MFK gives 1 Hz (PSK)
  or 5 Hz (Olivia) steps.
- Received text in the panel under the waterfall, sent text in the TX
  colour; the size follows Settings > Display > Decoder text, as RTTY and CW.
- Hold **Free Text** (F2 on page 1) or tap the text panel to scroll with
  the MFK. Turn left for older lines and right for newer ones. The panel
  keeps up to 24 lines, including the one being written. New text keeps
  coming in while you read. Hold **Free Text** again, tap the panel or
  leave the MFK idle for eight seconds to see the newest text and return
  to fine tuning. Reopening the window starts at the newest line.
- Mode (page 1): PSK31 (31.25 Bd) or PSK63 (62.5 Bd), same Varicode; Olivia
  8/250 (default), 16/500 or 32/1000, then Contestia (CT on the button) 4/250,
  8/250, 4/500, 8/500, 16/500, 8/1000, 16/1000 or 32/1000. Contestia is Olivia
  with a block half as long: about twice the speed, for about 2 dB of
  sensitivity at the same tones and bandwidth (in the host test, 75% copy at
  -13 dB SNR in 2500 Hz in Contestia 8/250, -15 dB in Olivia 8/250), capitals
  only, and what it has no character for goes out as `?`. It is made
  to fldigi's Contestia (the same block, scrambling sequence and alphabet) but
  has not yet been tried against fldigi on the air. The status button shows the
  audio frequency and the lock quality; press resyncs, hold clears the text.
- PSK squelch (page 2, SQL): text is shown only while the decoder's quality
  (how tightly the symbols sit on 0 and 180 degrees, the Q on the button)
  is at the threshold or above, and for 1.5 s after it drops. Noise alone
  reads about 50 (never above 64 in the tests), a readable PSK31 signal 70 and
  more. On at 68 by default, so noise prints nothing. Press, then the MFK sets
  it (0 = off); hold toggles off/on.
  Olivia needs no squelch: it prints only once it has locked (a few blocks,
  about 8 s at 8/250).
- Dial (page 2): the MFK moves the VFO in 1 kHz steps, up to 50 kHz either
  side; hold goes back to the standard frequency.
- On page 2, type the DX call or let the decoder pick it up. A callsign
  on its own fills an empty DX call. A call after `DE` updates it even
  during a contact. Hold DX call to clear the call and both reports.
  Press RST snt to step the middle digit (signal strength).
- TX: Free Text, or the macros (pages 3-5: press sends, hold edits; an empty
  text deletes). Page 6: Ext tune, a carrier at the TX frequency for an
  external tuner. Tokens `<MYCALL>`, `<CALL>`, `<RST>`, `<RSTR>`. Stop TX ends
  with a short carrier tail (PSK) or after the current block (Olivia, Contestia). Nothing is sent on
  opening. TX goes through the same path as FT8: the digital power cap, ALC
  levelling, SWR protection, the TX strip.
- In PSK macros, `<QTH>` inserts the QTH locator saved in Settings >
  General > STATION. A macro that uses it needs a saved locator.
- Files: `/mnt/psk_macros.txt`, `/mnt/olivia_macros.txt`, `/mnt/psk.conf`
  (squelch).
- The macros can also be edited on the web configurator's Macros page.
- What is received and sent is kept on the card, a file a day (see
  [Text log of the keyboard modes](#text-log-of-the-keyboard-modes)).
- In PSK, press RST rcv on page 6 to step the received strength. Hold
  either report button to reset that report to 599. Check DX call and
  press Log QSO on page 6 to save the contact as PSK31 or PSK63. Both
  your station callsign and DX call are required. The contact goes into
  the active Field Ops log or the day's log, and the worked list.
- The [browser panel](#browser-panel) Log tab also records the mode of
  the open app, including Olivia and Contestia.

### Feld Hell

Open **APP > Modes > Feld Hell**. The first time, it uses the current dial
in USB-D. The next time, it returns to the last Feld Hell dial. Turn the
main knob to center the signal in the shaded band at 1500 Hz. The MFK
tunes in 10 Hz steps.

Read the print below the waterfall from left to right. The newest dots
appear at the lower right. Each line prints twice so that you can read
letters that cross the edge of a line. **Hold Print** freezes the view.
Press it again to see the latest print. **Clear** wipes the display.

Press **Free Text**, type `HELLO` and press Enter or tap the check mark
to send. The radio returns to receive after the word. **Stop TX** ends
the transmission early. **Exit** restores the previous dial and mode.

Plain Feld Hell runs at 122.5 baud, about 25 words per minute. A message
can contain up to 64 characters. Letters go out in capitals. You can also
send digits, spaces, `+`, `-`, `?` and `/`.

### JTTY

The keyboard mode added in WSJT-X 3.2 by K1JT and the WSJT-X team (ported
from WSJT-X, GPLv3). APP > Modes > JTTY. The radio goes to the JTTY dial
frequency of the band in USB-D (14.090 on 20 m; WSJT-X's list, or yours, see
[Frequencies of PSK, Olivia and JTTY](#frequencies-of-psk-olivia-and-jtty)).
The layout is the same as
RTTY and PSK: received text in the panel under the waterfall, sent text in
the TX colour. Hold **Free Text** (F2 on page 1) or tap the text panel,
then turn the MFK left for older lines or right for newer ones. Hold
**Free Text** again, tap the panel or leave the MFK idle for eight seconds
to return to the newest line and fine tuning.
Each received line starts with its report, the signal-to-noise
in 2500 Hz in dB, averaged over the message's frames as the text log has it
(`-12 dB  CQ PA3XYZ JO21`); a line from outside the RX window has its audio
frequency in front of that. F1-F8 (pages 2 and 3) are macros: press sends, hold edits
the name and then the text (an empty text deletes, the ones after move up).
With a keyboard CapsLock+1 to CapsLock+8 send them too (up to v0.3.8 its F1
to F8 did).
By default they are the WSJT-X contest keys. In the text, `%M` is your call,
`%H` the DX call, `%E` "599" and the serial number, sent as one frame. Up to
80 characters, kept in `/mnt/jtty_macros.txt`, also on the web configurator's
Macros page. Page 5: Ext tune, a carrier at the TX frequency for an external
tuner. Decoded stations go to PSK Reporter when it is on. TX goes through the same path as FT8 (digital power cap, ALC, SWR
protection). I haven't made a QSO with it yet, so reports are welcome. A
QSO logged from the browser panel's Log tab while JTTY is open goes into the
log as JTTY (ADIF 3.1.8: mode MFSK, submode JTTY).

### ALE

2G ALE (MIL-STD-188-141D, Appendix A) calls a station on the channel where the
two of you hear each other best. When it answers there is a link, and you talk
there in USB. It is made to work with the stations of HFLink (hflink.com). It
has been tried on a PC only, not on the air yet, so reports are welcome.

APP > Modes > ALE turns it on, and leaving the window turns it off. It goes to
the channel of its list nearest to the dial and listens there for calls. It
transmits only what you ask for: a call, the answer to a call, the end of a
link. It never answers by itself, and scanning does not transmit. Your PTT, or
a turn of the main knob, ends a call and the scan. ALE widens a narrow SSB
receive filter to pass 600–2700 Hz. It restores your filter for voice, when
you leave ALE and when you switch the radio off.

- **Scan** (page 1) goes round the channels marked "scan", two a second, with
  the speaker quiet. It stops when a call for you comes in.
- **Call** asks for the address: a callsign, one of your nets (`HFL`), a
  pattern with `?` for any character (`ON6???`), or `@@?` for anybody. Press
  the MFK on a station of the list to have its address filled in. The channel
  you hear that station best on goes first, then the others. A channel in use
  is left for the next one.
- **Answer** takes the call, also while it is still coming in. One you missed
  can be called back for five minutes with the same button.
- **End link** tells the other station that you are leaving. During a call the
  button is Stop call or Ignore.
- Page 2: the list (the stations heard, the log, the channels), **All call**
  (hold it: every station that hears it stops to listen), whether calls go out
  on the best channel or on this one only, and whether it listens before it
  calls.
- Page 3: the channels. The MFK tunes to one. HFLink's for your region are
  built in; your own list is kept in `/mnt/ale_channels.txt`.
- Page 4: your address (made of your callsign), your nets with their slot
  (`HFL:2/5` is the second of five), how long a call goes on, and after how long
  an unused link is over.
- Page 5: Reports asks how the other station hears you (HFLink does not use
  it). Their tuner is the time it may need to tune before it answers.

Split and XIT have to be off. The digital power cap holds for your voice in a link too.

### Frequencies of PSK, Olivia and JTTY

PSK31/PSK63, Olivia/Contestia and JTTY each have a built-in list of dial
frequencies (USB), one a band. Opening the app goes to the one closest to
where the radio is, the BAND keys step through the list, and the Dial button
moves up to 50 kHz away from it. Where the activity differs by region, the
list follows the band plan (Settings > General > STATION > Band plan; Auto
takes the region from the GPS, the locator or the callsign, see
[Band plan](#band-plan)):

| App | 160m | 80m | 40m | 30m | 20m | 17m | 15m | 12m | 10m | 6m |
|---|---|---|---|---|---|---|---|---|---|---|
| PSK31/PSK63 | 1.838 | 3.580 | 7.040 (Region 1), 7.070 (Region 2 and the US), 7.035 (Region 3) | 10.140 | 14.070 | 18.097 | 21.070 | 24.920 | 28.120 | 50.290 |
| Olivia | 1.8375, 1.8255 (Region 2 and the US) | 3.5815 | 7.071, 7.0385 (Region 2 and the US) | 10.1415 | 14.071 and 14.107 (32/1000) | 18.0975 | 21.071 | 24.921 | 28.121 | |
| JTTY | 1.838 | 3.575 | 7.090 | 10.140 | 14.090 | 18.100 | 21.090 | 24.920 | 28.090 | |

The Olivia frequencies assume the waterfall centre at 1500 Hz, where opening
the window and every band change put it. PSK has no single official list:
these are where activity is found. The Olivia ones are those of
oliviadigitalmode.org, the JTTY ones those of WSJT-X.

Your own frequencies: on the web configurator, Frequencies > Digital modes,
Add frequency, with PSK, Olivia or JTTY as the Type (PSK is for PSK31 and
PSK63 both, Olivia for Contestia too). A frequency of yours takes the place
of the built-in one on its band (on 20 m both Olivia ones); several of yours
on one band are all in the list; one on a band without a built-in one (60 m)
is added. The label is what the app shows ("PSK31 40m US  7.070 MHz"); left
empty, the band's. The apps always tune USB-D, whatever the Mode column says.
The list is read at each band key and each opening: no restart. The PSK,
Olivia and JTTY card at the top of the page shows what the band keys step
through now, with the band plan, yours in bold. To go back to the built-in
frequency of a band, delete yours there. The rows are kept in `params.db`
with the other digital mode frequencies, so a backup of the settings has them.

### Text log of the keyboard modes

What PSK31, PSK63, Olivia, Contestia, JTTY and RTTY receive and send is kept
on the card (up to v0.3.13 RTTY only received): a line for each line, in
`/mnt/digi_text/`, one file a UTC day (`2026-10-31.txt`). Leave the radio
listening and read later what came through; the reports you exchange are in
the text.

```
2026-10-31 14:05:12Z 14.071000 PSK31 RX Q87% CQ CQ DE PA3XYZ PA3XYZ K
2026-10-31 14:05:40Z 14.071000 PSK31 TX - PA3XYZ DE ON6URE ON6URE KN
2026-10-31 14:07:02Z 14.090850 JTTY RX -12dB CQ PA3XYZ JO21
2026-10-31 14:09:30Z 14.072500 OLIVIA-8/250 RX Q64% RYRYRY
2026-10-31 14:11:05Z 14.072500 CONTESTIA-16/1000 RX Q71% CQ CQ DE PA3XYZ
```

- Each line: the UTC time the line began, the frequency in MHz where the
  signal is (the dial plus the decoder's audio frequency in PSK, the centre
  in Olivia and Contestia, the lowest tone in JTTY, the RTTY centre), the mode, RX or TX,
  the app's own figure for the signal averaged over the line, and the text.
  The figure: Q, the decoder's quality as on the PSK and Olivia status
  button (0-100 %); dB, JTTY's signal-to-noise in 2500 Hz; `-` none (RTTY
  has no such figure yet, and what is sent).
- The files are plain ASCII: a character past it (a macro's `é`) is written
  as `?` for each of its bytes, as PSK and Olivia send it.
- A received line ends at the decoder's line break, after 10 s without new
  text, when the frequency moves more than 30 Hz (another station), at 200
  characters, and when the app closes. A JTTY message is written once,
  whole, when its last frame is in, or 10 s after its last frame. JTTY
  keeps every message it decodes in the passband, the dim ones in the panel
  too, each at its own frequency.
- PSK keeps what the panel shows: with the squelch on, what the decoder
  makes of noise is not kept either.
- RTTY keeps what went out, as the other end prints it: in capitals,
  without what RTTY has no character for, and a line stopped with Stop TX
  up to where it stopped.
- Settings > General > TEXT LOG: Keyboard modes (on by default) and Size
  limit (1-100 MB, 10 MB by default). Past the limit the oldest day's file
  goes. The newest day's file is never deleted: when it alone reaches the
  limit, nothing more is kept until the next UTC day (or a higher limit).
- The lines go to the card as they end, and the radio has the card write
  them out at most every 15 s: a power cut loses the last quarter minute
  or so, and a day of listening costs the card little. Nothing is written
  while the card's DATA partition is not mounted.
- The web configurator's Logs page lists the days under the QSOs: read one
  in the browser, download it, or delete it.
- To log a contact, press Log QSO on page 7 in RTTY or page 6 in PSK, or use
  the [browser panel](#browser-panel) Log tab in any of these modes.

### RTTY

APP > Modes > RTTY. RTTY has no window of its own: it decodes on the main
screen, into the panel over the waterfall, with a tuning scope at the
panel's right (mark across, space up: two thin ellipses at right angles
when tuned, the tones' offset under them) and the mark and space as two
lines on the spectrum. It opens on its last frequency and mode by default
(see [Opening a mode](#opening-a-mode) for the current-dial option). GEN
closes it and restores the dial and mode you were on.

**Full screen.** Hold DFL to fill the screen with received text. Hold it
again or press F1 to F5 once to return to the panel. If you changed the
key assignment, use the key assigned to **WF full screen on/off** in
Settings > Keys (see [Waterfall](#waterfall)).

**Session file.** The first decoded character starts a plain text file
in the `rtty` folder on the card's DATA partition. Both views show the
filename, for example `DATA/rtty/20270101-141530.txt`. The time is when
you opened RTTY, in UTC. The file keeps the received spaces and line
breaks. Changing views, clearing the panel or crossing midnight leaves
the same file open. GEN finishes it, including any partial line. An
empty session leaves no file.

Settings > General > TEXT LOG > Keyboard modes controls both the session
copy and the [daily log](#text-log-of-the-keyboard-modes). It is on by
default. The size limit and the web Logs page apply to the daily log.
You can copy or delete session files directly on DATA.

| Page | Buttons |
|---|---|
| 1 the decoder | Rate, Shift, Center, Reverse (a press puts it on the knob) |
| 2 sending | Send..., Stop TX, DX call, RST snt |
| 3 macros | CQ, Answer, Report, Stop TX |
| 4 macros | TNX, 73, QRZ, Stop TX |
| 5 | Power, Ext tune, Clear, Preset |
| 6 | Dial |
| 7 logging | DX call, RST snt, RST rcv, Log QSO |

Up to v0.3.13 RTTY had two pages: the decoder's and Power. Up to v0.3.16 it
had six, logging on page 6.

- Amateur RTTY is Rate 45.45, Shift 170 and Reverse Off, in LSB (the usual)
  or USB: press Preset (page 5) until it shows Ham. With Reverse off the
  mark is the higher radio frequency in either. The transmitter takes mark
  and space as the decoder does, Reverse too: what you copy right goes out
  right.
- Preset (page 5): RTTY starts on 50 baud,
  Shift 450 and Reverse On, for the weather stations, and the button shows
  Weather. A press sets Rate, Shift and Reverse for ham RTTY at once (Ham,
  "45.45 Bd, 170 Hz, Reverse Off" in the message); a press on Ham goes back
  to Weather. It shows "--" when the three are neither, and a press then
  gives Ham. Center stays where it is. The decoder follows at once, the
  transmitter from the next transmission, and the three are kept as when
  turned with the knob.
- Center (page 1) goes from 800 to 2470 Hz, up to v0.3.16 to 1600. On 2210
  in LSB, with Shift 170 and Reverse Off, the tones are mark 2125 and space
  2295 Hz, and the dial shows the LSB carrier.
- Dial (page 6) sets what the dial shows. Carrier, the default: the carrier,
  as in SSB; the log gets the middle of mark and space. Mark: the mark's
  radio frequency, which the log gets too. The radio then tunes the mark's
  tone below the dial in USB and above it in LSB, and Center, Shift, Reverse
  and Preset leave the mark where it is. A press keeps the number on the
  dial and moves the radio, so tune the station in again. The setting is
  kept. It counts only in RTTY, in LSB and USB: closing RTTY or another mode
  puts the radio back on the dial. Channels hold the carrier with either.
  With Mark the radio's own tuner does not tune where its carrier, the
  mark's tone from the dial, falls outside the bands.
- Send... (page 2) opens a line to type, up to 199 characters; Enter (or
  the on-screen keyboard's tick) sends it and, with nothing typed, only
  closes it. Esc, or the on-screen keyboard's keyboard key (bottom left),
  closes it unsent (with a keyboard the MFK held too). With a USB or
  Bluetooth keyboard, a letter or digit typed on the main screen opens the
  line with it in.
- Without a keyboard the on-screen one lies over the buttons while you type
  the line, the DX call, a report or a macro. A key of those buttons (F1 to
  F5, GEN, APP, KEY, MSG, DFN, DFL and VM) closes it as Esc does, nothing
  sent or kept, and does nothing else; the next press is the button's again.
  Stop TX still stops a transmission, and the line stays. PTT and the band
  and mode keys work with it up. Up to v0.3.15 its Enter did nothing, nor
  did a slow press of the MFK on its tick or keyboard key, and a key of the
  buttons acted under it, so it could stay over them until the radio was
  turned off (issue #498).
- A transmission starts with half a second of mark, three LTRS (the diddle
  a receiver finds the characters on) and CR LF, so your text starts on a
  line of its own at the other end, and each line ends with CR LF. A line
  sent while one goes out follows it in the same transmission.
- RTTY has capitals, figures and a few signs: lower case goes out in
  capitals, and what it has no character for (`@ % * < > [ ]`, accents) is
  left out. The radio puts in the LTRS and FIGS shifts. After a space in
  figures the next figure gets FIGS again (`599 001`), so that a receiver
  that goes back to letters at a space (unshift on space) prints it right,
  and one that doesn't too.
- What is sent shows in the panel in the TX colour as it goes out; sent and
  received text never share a line.
- Stop TX (on pages 2, 3 and 4) unkeys at once and drops the rest.
- Macros (pages 3 and 4; CapsLock+1 to CapsLock+6 on a keyboard): press
  sends, hold edits the name and then the text (an empty text deletes, the
  ones after move up). `<MYCALL>` is your callsign (Settings > General >
  STATION), `<QTH>` your saved locator, `<CALL>` the DX call,
  `<RST>` the report you send and `<RSTR>` the report you receive.
  A macro with `<CALL>` needs a DX call. PSK and Olivia share the same call
  and reports. RTTY reads `/mnt/rtty_macros.txt`
  each time it opens. You can also edit it on the web configurator's
  Macros page.
- DX call on pages 2 and 7 opens a box for typing the call. A decoded
  call such as `9A7B` in `CQ TEST 9A7B 9A7B` fills an empty box. A call
  after `DE` replaces the current call. Hold DX call to clear the call
  and reset both reports.
- Press RST snt or RST rcv to edit all three digits with the on-screen
  or external keyboard. For example, enter `579` for strength 7. Hold
  the button to reset that report to `599`.
- Hold F1 on page 1 to reach page 7. Check DX call and both reports,
  then press Log QSO. Both your station callsign and DX call are
  required. The contact goes into the active Field Ops log or the day's
  log, and the worked list.
- TX goes through the same path as FT8 and PSK: the digital power cap (Power,
  page 5), the ALC levelling (see
  [Digital-mode TX level](#digital-mode-tx-level)), the SWR protection,
  in LSB-D or USB-D for the transmission and back to LSB or USB after. Outside the amateur bands it is refused as any TX (see
  [amateur bands only](#amateur-bands-only)). In a mode other than LSB or
  USB the radio says "RTTY TX: LSB or USB only".
- The decoder rests while the radio sends, and starts afresh after it.
- Ext tune (page 5): a carrier on the RTTY centre for an external tuner
  (see [TUNE for an external tuner](#tune-for-an-external-tuner)). Clear:
  the panel's text.
- What RTTY receives and sends is kept on the card (see
  [Text log of the keyboard modes](#text-log-of-the-keyboard-modes)).
- CapsLock+L logs the QSO as RTTY, the last call decoded ready in the box
  (see [quick QSO log](#quick-qso-log)).

### WeFax TX

The WeFax transmitter is in the firmware (the TX player), but no screen on
the radio starts it yet: a control for it is still to come.

- WeFax TX: a picture in grey, 1809 px wide (IOC 576), 120 LPM, with APT
  start and stop tones and phasing, at most 800 lines. Pictures go to
  `/mnt/wefax/tx_pics` (uploaded from the Gallery).
- NavTex is receive only.

## CW

The keyer's settings are on the KEY button's pages: KEY 1:2 has Speed,
Volume, Train and Tone, KEY 2:2 Mode, Iambic, QSK time and Ratio. Volume is
the sidetone's level, 0 to 32 on the X6100 and 0 to 63 on the X6200.

Iambic is B by default (up to v0.3.9, A).

- With a single-lever paddle, or when dits go missing from a paddle in the
  KEY jack in Auto-L or Auto-R, use B (KEY 2:2 > Iambic). On an X6100
  (base 1.1.9) with a single-lever paddle in the KEY jack, the base's keyer
  lost dits on A and kept them all on B (issue #109).
- A and B differ in a squeeze, both contacts held: the keyer alternates dits
  and dahs, and when you let go of both, A ends with the element being sent,
  B sends one more of the other contact. If you learned to squeeze on A,
  set A.
- Ultimatic does not alternate: a squeeze repeats the contact pressed last; the
  other one, pressed during an element, keys it once. Iambic offers it only on
  an X6200 with gdyuldin's base firmware 1.1.0 or later, whose keyer has it, so
  also with [OpenX6X00's own base](#openx6x00s-own-x6200-base). On an X6200 with
  another base Iambic shows B if Ultimatic is still set, and every paddle keys
  B: in the KEY jack, on USB or on a keyboard's `[` and `]`.
- The update puts a radio that was on A on B, unless its Iambic was set
  to B and back to A before: only a changed setting is saved, and A was
  the default. If you want A, set it again after the update and it stays A.

Train is for practice: the key, the paddle, the CW messages and the
[CW Trainer](#cw-trainer) sound only the sidetone, and nothing goes out.

- While Train is on and the radio is in CW or CW-R (in split, also when
  the other VFO, the one that transmits, is), the radio holds its TX power
  at 0 W, in every key mode. In Manual the X6200's base (1.0.8) transmitted
  at PWR with Train on, from a key or paddle in the KEY jack, up to v0.3.8
  (issue #127). With Auto-L and Auto-R its keyer already sent nothing.
- The screen shows ON AIR at 0.0 W while the key is down, and the first
  time the key goes down it says "KEY Train: sidetone only, 0 W" (not in
  the CW Trainer).
- A TUNE for an external tuner keeps its own power, and out of CW and CW-R
  (voice, the apps) the power is not held. To transmit CW, turn Train off.
- Outside the amateur bands only the CW Trainer keeps sounding; Train with
  the key, the paddle or the messages is refused there as any CW is (see
  [Amateur bands only](#amateur-bands-only)). Outside South Korea's ranges or
  the own list the trainer's key is refused too.

### CW decoder

Press KEY until the page reads CW 1:2. It has ZAP, CW peak, **DX call**
(F4) and [Log QSO](#quick-qso-log) (F5). Tap CW peak to switch the filter
on or off. Hold it to adjust Q with the MFK. On an X6200 the filter requires
[OpenX6X00's own base](#openx6x00s-own-x6200-base).

DX call shows the last call the decoder confirmed, or `---` if there is
none. Press F4 to correct it or enter a call with the keyboard. Press
Enter or tap the tick to save, or Esc to cancel. Both `{HIS}` in CW
messages and Log QSO use the displayed call. A saved correction stays
in place as new text arrives. Hold F4 or save an empty field to follow
the decoder again. Leaving CW and CW-R clears the correction.

CW 2:2 has Decoder (DeepCW, Classic, Off), Tuner (tuning indicator), Dec
SNR and Parse. Text and speed (WPM) appear in the panel over the waterfall
or over the whole screen. Hold DFL once for the
full-screen waterfall, again for the text (see Full-screen text under
[Waterfall](#waterfall)).

Who reads the text: DeepCW, a neural decoder, is the default. To go back to
the classic decoder, press CW 2:2 > Decoder once: it reads Classic. The
next press switches the decoder Off, the one after that is DeepCW again.
The choice is kept, and it is the [CW Console](#cw-console)'s too: one
setting for both screens. Up to v0.3.17 there was only the classic decoder;
after an update DeepCW reads, and a decoder that was off stays off. The key
action CW decoder on/off goes between Off and the one chosen.

- DeepCW (e04's, [Credits](../CREDITS.md)) is a small neural network that
  the radio itself runs. It listens to a band of 37.5 Hz around the
  station's tone and reads the last 8 s again every second, so it reads
  through noise where the classic decoder gives up. The price is time: a
  letter shows 2 to 3 s after it was sent. It knows A to Z, 0 to 9 and
  , . / ? only: no prosigns, no "=", no Å Ä Ö.
- Classic shows each letter as it ends, the prosigns and the letters below
  too.
- In a test on the PC with 200 keyed stations in noise (12 to 35 WPM, -5
  to 20 dB SNR in 2.5 kHz) DeepCW read 198 without an error and the classic
  decoder 140: it often missed a station's first letters. Of 200 between -9
  and -4 dB DeepCW read 162 and the classic decoder none. Hand keying and
  fading were not tested.

With DeepCW:

- The classic decoder works along: the tuning bars, ZAP and the WPM are
  its, and so is the tone DeepCW reads at. That is the station the bars
  follow, or your key tone while none is followed. Where that tone is
  silent, a station up to 50 Hz beside it is read, as the one that answers
  a little off. Dec SNR is the classic decoder's; DeepCW has no such
  setting.
- What you key while the radio shows ON AIR is read by the classic decoder,
  off the sidetone, and shown after what the station sent before it. It is
  not read aloud ([Speech](#speech)).
- After a small turn of the dial what was heard before it is still shown.
  After a jump of more than 1.5 kHz (another band, a channel), and when you
  change the decoder, the last 2 to 3 s are dropped.
- It takes at most half of one of the processor's cores. If a radio needs
  longer for it, the text comes later, in bigger pieces; if that is too
  slow, use Classic. The console was tried on an X6200; neither the main
  screen's DeepCW nor an X6100 with it was tried yet.
- Without its weight file on the card (`/usr/share/x6100/deepcw/narrow.bin`)
  the classic decoder reads, and the button says Classic.

The classic decoder:

- The receiver comes from gdyuldin x6100_gui 1.0.1: a coherent tone tracker
  that follows the station inside the CW filter, a detector with a noise
  floor, and a time classifier that learns the speed, 10 to 50 WPM (in the
  [CW Trainer](#cw-trainer) from 5).
- On test signals it copies 98-100% from 20 dB down to 0 dB SNR (in 2.5 kHz)
  and still 97-100% at -3 dB; the old decoder stopped at about +5 dB. The WPM
  reading is within about 0.5 WPM.
- Dec SNR (5-30 dB, default 8) is how far over the noise floor a mark must
  be. Lower copies weaker signals but can print noise.
- No characters from noise: lone blips, clicks and steady carriers (birdies)
  on the tone are not decoded and do not change the speed estimate.
- It knows A-Z, the figures, punctuation and the prosigns, and Å Ä Ö Ü É Ñ
  and CH; up to v0.3.12 those came out as <?> (#265). The CW Keyboard and
  TCI key them too.
- A letter shows when the next one starts; the last one after a short pause.
  For 1 s after the decoder is reset (first use, CW peak or key tone change)
  nothing is decoded. A key-down longer than 8 dots (tune-up) is ignored.
- Upstream bugs fixed here: a strong station slightly off tune was never
  decoded, and a dash cut by a retune came out as a dot.
- The decoder hears your own CW through the sidetone. The
  [CW Trainer](#cw-trainer) reads answers from the KEY jack that way.
  The X6100's base puts it in at full scale. Xiegu's X6200 base cuts the
  receiver audio while keying and puts the sidetone in at the KEY Volume's
  level, far under a band's: about -89 dBFS at Volume 10 (the default),
  -66 at 40 and -48 at 63, the Moni level not counting (measured on base
  1.0.8). While the X6200 keys in CW the decoder's audio is raised to make
  up for it. Up to v0.3.9 its decoder read nothing of your keying at the
  usual Volumes, and the trainer missed dits (#198, #199). Up to v0.3.17
  the band's noise between your characters came through in the trainer
  too, and good answers were read as T or E (#718).
- The open X6200 base mixes a louder sidetone with receive audio in
  KEY Train. The trainer checks the level for that base (#763). Keep
  KEY Volume above zero when using the KEY jack. If a station near the
  key tone interferes, try a quiet frequency.
- Your speed: the first key-down of a transmission, after 2 s or more
  without one, sets the decoder to the KEY Speed (KEY > Speed), on both
  radios. Before that it went on at the band's speed, or at whatever speed
  it had read out of the noise between stations, and the first word you
  sent came out wrong (VVV as TTT TTTT). Within a transmission it follows
  your keying, a straight key's speed too.

In CW and CW-R a station on the dial sounds at the key tone (KEY > Tone),
on the X6100 and the X6200 alike, and the waterfall, the spectrum and the
browser Panel draw it on the VFO line, in the middle of the passband. Up to
v0.3.8 the X6200 drew it a key tone off the line, below it in CW and above
it in CW-R, and in CW its ZAP and Tuner went the wrong way (#115). Up to
v0.3.16 they still did in CW with
[OpenX6X00's own base](#openx6x00s-own-x6200-base), and in v0.3.16 the Tuner
and the decoder could stay dead with CW PEAK on and a wide CW filter (#606).
Up to v0.3.17 the CW filter, and the S-meter with it, was off by the key tone
with that base: with a 500 Hz filter at a key tone of 700 Hz a station on the
dial was cut off, and came in with the dial 450 Hz or more below it (#606).
However wide you set it, the CW filter goes no further there than from 100 Hz
to just under twice the key tone: 100-1399 Hz at 700.

- ZAP tunes to the station the decoder follows, to 10 Hz: it then sounds at
  the key tone. The decoder follows keyed signals, not a steady carrier.
- Tuner: a row of bars while the decoder follows a station, the middle one
  when it sounds at the key tone, one bar further for each 10 Hz off, in
  green, yellow or red. In CW the lit bar is on the station's side of the
  dial: turn the dial towards it. In CW-R it is the other way round. The lit
  bar is solid, on the waterfall too: it stays lit a second after the last
  tone and fades back to the others in half a second. The others stay
  faint. Up to v0.3.9 the lit bar was see-through as well, and on the
  waterfall it hardly showed (#232).
- With the spectrum on, the bars start at the top. To move them, go to
  Settings > Display > MAIN SCREEN > CW bar position and choose Middle
  or Bottom. With the spectrum off they stay at the top of the waterfall,
  under the band plan or, if that is off, under the frequency scale.
  Up to v0.3.17 the bars sat 14 px below the current Top position on the
  spectrum, and their box was half see-through. On a busy band the fill
  covered them because it has the same colour as the bars at rest (#606).
  The box is now nearly solid, so the bars show on the fill too. They sit
  to the right of the WPM reading. VISION has them on the decoder panel's top
  line while the decoder is on; with it off, at the top of the waterfall or
  the spectrum, at the left. Amber Trey shows them as CWT on its bar graph.
  Up to v0.3.9, with the spectrum off, they were drawn over the frequency
  scale and the band plan, where they hardly showed (#185, #217).
- In the frequency strip. Where: Settings > Display > MAIN SCREEN > CW tune
  and WPM > Frequency strip (Spectrum by default; also on the web
  configurator's Display page; from v0.3.14, issue #308). In CW and CW-R
  the bars and the speed move into the frequency strip, between the band
  and the frequency, and the spectrum and the waterfall stay clear. The
  speed is the number over "WPM", the bars at its right, at their size on
  the spectrum where the strip has the room. With less room they get
  narrower: LOCK in front of the frequency, a split's two frequencies,
  where "22 WPM" goes on one line over the bars. The band's name stays
  whole; a broadcast station's or a memory's name is cut shorter. The
  frequency, the mode, the callsign and the locator do not move. The bars
  work as on the spectrum: the lit bar solid, the others faint. With the
  Tuner off only the speed is there, with the decoder off only the bars.
  Where the strip has no room for them, they are back on the spectrum
  until it has: a split with LOCK on, and VISION in a split. Under a
  window (Settings, the CW messages, an app) they are back on the
  spectrum too, which the window covers, as before. VISION, with its taller
  strip, has the speed over the bars and its decoder panel no longer has a
  top line for them; its callsign makes room for them as for the band.
  Black Metal, Total Black and Amber Trey keep them where they are: their
  strips hold the meter, the other VFO and the A/B badge, Amber Trey its
  bar graph. Other modes do not change.

While you send in CW or CW-R, the waterfall and the spectrum draw your
carrier on the VFO line, as they draw a station on the dial. On an X6100
with Xiegu's base 1.1.9 that took three tries (#191). While it transmits,
that base sends a picture with your carrier the key tone divided by the
zoom from its middle: at zoom 8 an eighth of the key tone, 150 Hz at a
1200 Hz key tone, above the middle in CW and below it in CW-R. It looks as
if the base leaves that picture unzoomed, centred a key tone off the dial
as 1.1.8 does, and the screen spreads it over the zoom's span. Up to
v0.3.10 the carrier was drawn seven eighths of a key tone below the line in
CW; from v0.3.11 to v0.3.13 an eighth of a key tone above it in CW and below
it in CW-R, growing with the key tone. Now the picture is placed by the key
tone over the zoom, and the carrier is on the line at any key tone. Only
the picture was off: the carrier went out on the dial. Measured at zoom 8
on the reporter's radio; we haven't run it on a 1.1.9 base ourselves, nor
at the other zooms.

With an IF shift (the MFK 2:4 page, an X6100 with base 1.1.9 or later) the
base is tuned that far from the dial and the received picture is centred
there; while it transmits, around the dial, as without one. Up to v0.3.12
the waterfall drew your carrier the IF shift off the line in every mode,
while the spectrum had it on the line (#191; not run on a 1.1.9 base
either). The faint
stripe of the radio's own noise is where the base is tuned: on the line in
USB and LSB, a key tone below it in CW and above it in CW-R; an IF shift
moves it as far the other way (+1000 Hz: 1 kHz lower). Up to v0.3.17, with
an IF shift you had set, the digital apps (FT8 and the others that send
audio) transmitted that far above the frequency they showed, and after the
VFO key you listened that far above the other VFO until you turned the dial.
Both are on it now. That comes from the code and from that base transmitting
its IF shift above what it is sent (#191), not from a radio of ours.

Parse. Where: CW 2:2 > Parse (on by default). The decoder often runs words
together when the spacing is tight: "CQCQDEON6UREK". With Parse on, each
finished word is split on the usual CW words and on callsigns: "CQ CQ DE
ON6URE K", "UR 5NN 5NN", "TU 73 <SK>", "NAME JOE". It only adds spaces,
never changes a letter, and leaves a word alone when it does not read
cleanly (ANTENNA stays ANTENNA). Callsigns show in the theme's accent colour
once confirmed: after or before DE, or sent twice. A call-shaped word heard
once (often noise) stays plain. Abbreviations
and prosigns are dimmer, RST (599, 5NN) in the heading colour. A call
already on the panel decides a doubtful split: with W1AW sent before,
"DEW1AWK" reads DE W1AW K. Parse Off gives the text exactly as decoded.

### CW from the keyboard

With a USB or Bluetooth keyboard you key CW straight from the main screen.
Pair a Bluetooth keyboard in Settings > Bluetooth > DEVICES; it is found
again when it reconnects.

- It works in CW or CW-R, with the VFO inside a CW segment of the band plan
  (the CW part of the strip over the waterfall) and no app open.
- A letter or digit opens a thin line over the bottom of the waterfall with
  what you type. Backspace corrects, Esc clears it (and stops sending).
- Enter keys the line. Lines typed while sending wait in a queue. The line
  on the air is bright up to the key and highlighted after it, the queue is
  grey.
- On the left of the line, the yellow MFK tag with the key speed and an
  arrow to the corner: while the line is open the MFK turns the speed (the
  same as KEY > Speed), and goes back to its control when the line closes.
- When everything is sent the line goes away. Out of CW mode or out of the
  CW segment nothing new is sent and the line is cleared.
- CapsLock+1 to CapsLock+5 key the MSG > CW messages 1 to 5 (in list order)
  as if typed and sent with Enter; Esc stops them. A number with no message
  does nothing. CapsLock+L logs the line typed instead of sending it (see
  [Quick QSO log](#quick-qso-log)), and CapsLock+F opens the frequency box,
  as `f` does outside CW. Like any window (Settings, an app) it drops what
  waits to be sent and empties the line; a message on the air finishes. Up
  to v0.3.8 F1 to F5 keyed the messages.
- In a CW message `{CALL}` is your callsign (Settings > General > STATION),
  also with TX in MSG > CW; with no callsign set it stays as written.
- Until the line is open, the other keys (- = and so on) work as usual; in
  CW [ and ] are the paddle (below).
- With Live on ([CW Keyboard](#cw-keyboard), last page) each letter is keyed
  as you type it.

### CW Keyboard

The CW Keyboard app is CW as you type, with a keyboard or without one, the
same on the X6100 and the X6200. Where: APP > CW Keyboard; a long press can
open it too (Settings > Keys > FRONT KEYS, LONG PRESS: APP CW Keyboard).

- It keys in CW or CW-R. In another mode the box on the right reads NOT CW
  and nothing is taken ("Set CW mode to transmit"). Unlike the main screen's
  line it does not need the CW segment; where the radio may not transmit, or
  while the base sends no data, it says "No TX on ..." or "No TX: no data
  from the base" and why, and keys nothing.
- With a USB or Bluetooth keyboard: type the line under the log, Enter keys
  it, lines typed while sending wait in a queue. Backspace corrects; Esc
  stops what is on the air and queued, and with nothing to stop closes the
  app.
- Without a keyboard: a press of the MFK, or Send, with the line empty opens
  the on-screen keyboard. Turn the MFK to a key and press to type it; OK (the
  tick or Enter) keys the line, the keyboard key at the bottom left closes it
  without sending. With a line typed on a keyboard, the MFK press or Send
  keys it.
- Turning the MFK (or the arrow keys) sets the speed, 5 to 60 WPM, the same
  as KEY > Speed; the head of the window shows it.
- The log: what was sent dim, the line on the air bright up to the key and
  highlighted after it, the queue grey, on as many rows as it takes, the
  newest at the bottom. On the right READY, ON AIR or NOT CW. Up to v0.3.12,
  once the log ran onto a second row, that row came bright and ended in
  colour codes such as "#f1f5f9 #e5a823 475569" (#269).
- Buttons: Send, Stop, Clear (the log and the line), Close. The next pages
  key the MSG > CW messages (up to eight, four to a page), each as a typed
  line; the last page has Live.

Live. Where: CW Keyboard, last page, "Live: On" / "Live: Off", off by
default. The same setting drives the CW line of the main screen (above).

- Live on: each letter is keyed as you type it, no Enter needed; a space is
  the word gap. The empty field reads "Live: keyed as typed".
- On the on-screen keyboard too: it reads "Live:" in front of the line and
  each letter goes out as you press it. The line only shows what you typed;
  full (64 letters) it starts again empty. OK or the keyboard key closes it
  and keys nothing more. Live switched while it is open counts from the next
  time it opens. Letters and Backspace go to the end of the line, wherever
  the arrow keys put the cursor. An MFK press held on a letter keys it once;
  held on Backspace it goes on rubbing out.
- Backspace removes the last letter not keyed yet; a letter already on the
  air stays.
- Limits: there can be up to about 0.1 s of extra space between letters, and
  with a short QSK time the relay may click between them. Not yet tried on
  the air.


### CW Console

The CW Console is a CW QSO on one screen, the same on the X6100 and the
X6200: what the station sends is read and shown as it comes, how well it is
tuned and read stands over it, and what you send is typed or picked from
ready messages and keyed. Where: APP > CW Console (APP 7:8 with all apps
visible); a long press can open it too (Settings > Keys > FRONT KEYS, LONG
PRESS: APP CW Console). New: tried on an X6200, not yet on an X6100; see
the limits at the end.

The idea comes from YO2CR CW, the Windows program of Liviu Robert
Corseanschi YO2CR (<https://yo2cr.ro>): one CW screen with a neural decoder,
the station's call and report picked out of the text, and QSO messages
filled in with them. None of its code is used (it is not published), and
its own decoder, which YO2CR trained further, is not what runs here.

| | |
|---|---|
| ![CW Console: a CQ being read](screenshots/cw_console.png) | ![CW Console: the Call message on the key](screenshots/cw_console_tx.png) |

(The PC build, with keyed CW played as its receive audio: left a CQ as it
is read, the last letters still grey; right the Call message on the key.)

The screen, from the top:

- The head: CW CONSOLE and your keyer speed; the reader in use with its
  load, the station's speed and how well it is read ("DeepCW 20%  RX 24
  WPM  good 21 dB": good from 20 dB, fair from 12 dB, weak below); the
  tuning bar. The bar's middle is your key tone and the mark is the
  station, on the side the main screen's Tuner bars light: green within
  10 Hz ("on tone"), yellow within 20 Hz, red further off ("35 Hz off").
  No mark and "no tone" while no station is followed.
- The text, the newest at the bottom, each turn on a line of its own: the
  station's in white with callsigns in the accent colour, reports bright
  and the usual words (CQ, DE, UR, 73) dim; yours behind ">" in the TX
  colour. The line on the key is bright up to the key and highlighted
  after it, lines that wait are grey. With DeepCW the last second or two
  of the station's text stands grey at the end: read once, it can still
  change until it turns white. A station that was silent for 4 s starts a
  new line.
- DX, RST and rcvd: the station you work, the report you send, and the
  last report heard ("5NN" is shown as 599). After them the other calls
  heard, the newest first, grey while they came only once.
- The line you type, and READY, ON AIR or NOT CW.

Reading. The Decoder button (page 3) chooses who reads the station, DeepCW
(the default) or Classic. It is the main screen's setting: see
[CW decoder](#cw-decoder) for what each one does. Here:

- The console reads also while the main screen's decoder is Off.
- With DeepCW the text shows grey about a second after it was sent, and
  white 2 to 3 s after: until then what follows can still correct it.
- With Classic it comes letter by letter, with that decoder's squelch and
  Parse's word splitting.
- Your own keying is shown as yours, in the TX colour, when you send by
  hand.
- Tune as on the main screen: the station near your key tone, a CW filter
  that leaves it in.
- While the radio transmits DeepCW does not listen; what the station sent
  up to there is still shown.

The console sends only the lines and messages you choose. Decoded text
never starts a send.

- Type the line; Enter (or Send, or a press of the MFK) keys it. Lines
  sent while one is on the key wait in a queue. Backspace corrects. Esc or
  Stop stops what is on the key and drops what waits; the text then shows
  only what went out. Esc with nothing to stop closes the console.
- Without a keyboard: Send or an MFK press with the line empty opens the
  on-screen keyboard; OK keys the line.
- On a USB or Bluetooth keyboard, hold CapsLock and press 1 to 8 to send
  the corresponding MSG > CW message from any console page. Your typed
  draft stays in place. An empty slot does nothing, and the shortcuts
  are inactive while a text box is open.
- It keys in CW or CW-R only: in another mode the box reads NOT CW,
  "Set CW mode to transmit", and the line stays. Everything else is the
  keyer's and the radio's as for the [CW Keyboard](#cw-keyboard): where
  the radio may not transmit nothing is keyed, KEY > Train keys the
  sidetone only.
- Turning the MFK (or the arrow keys) sets your speed, 5 to 60 WPM, as
  KEY > Speed.

The buttons:

| Page | Buttons |
|---|---|
| CONSOLE 1 | Send; Stop; Zero; DX |
| CONSOLE 2 | CQ; Call; Report; 73 |
| CONSOLE 3 | RST; Log QSO; Decoder; Clear |
| CONSOLE 4, 5 | the MSG > CW messages, up to eight |

- Zero moves the dial onto the station that is followed, so that it sounds
  at your key tone (the same as [CW ZAP](#cw-decoder)); "No tone to zero
  on" without one.
- DX sets the station you work. A station that signs after DE ("... DE
  DL1ABC") is taken by itself while none is set. With a callsign typed on
  the line, DX takes that one; otherwise each press takes the next of the
  calls heard, and after the last one none.
- CQ, Call, Report and 73 key "CQ CQ DE {CALL} {CALL} K", "{DX} DE {CALL}
  {CALL} K", "{DX} DE {CALL} UR {RST} {RST} BK" and "{DX} TU 73 DE {CALL}
  E E": {CALL} is your callsign, {DX} the station, {RST} your report with
  9 sent as N. A message with {DX} is not sent while no station is set
  ("Set the DX call first"), and none with {CALL} while the radio has no
  callsign.
- RST: each press takes the strength of the report you send a step down
  (599, 589 ... 519, then 599 again); held, 599.
- Log QSO opens the log box with the station, your report and the one
  heard ("DL1ABC 599 579") to look over, change and save, as the [quick QSO log](#quick-qso-log)
  takes it. Nothing is logged before you save. If the on-screen keyboard
  is open for Send, Log QSO leaves your draft alone. Close the keyboard
  before opening the log.
- The MSG > CW messages are keyed as typed lines; in them {HIS} is the
  console's station. `{LOG}` saves that station and the reports shown by
  Log QSO without opening the box. In CW Console and CW Keyboard, logging
  waits for the radio to accept the first key down. After a successful
  save, DX returns to `none` unless you already chose another station.
  A refused send or failed save leaves DX in place.
- Clear empties the text, the station, the calls heard and the line.

Limits, as of this version:

- Tried on an X6200, not yet on an X6100. How much of the processor DeepCW
  takes on a radio is not measured; the head shows it (the share of one of
  the processor's cores).
- In tests with keyed CW in noise DeepCW read a QSO's text without an
  error at 15, 22 and 32 WPM down to 0 dB (signal over the noise in
  2.5 kHz), with at most one wrong character at -4 dB, and gave nothing on
  noise alone; the classic decoder read the same audio to about -4 dB and
  lost the first letters of a transmission. Hand keying, fading and two
  stations on one tone were not tested.

### TinyMIDI / Bluetooth paddle

The N6ARA TinyMIDI paddle works as a Bluetooth keyboard.

- Put its mode switch on the left (Keyboard Mode) and pair it in Settings >
  Bluetooth > DEVICES like any keyboard: it is a Low Energy one, the scan
  finds it as *keyboard*.
- In CW or CW-R the dit contact (the `[` key) and the dah contact (`]`) key
  the radio. Out of CW they are the volume keys again.
- It follows the KEY settings: Speed, Iambic A, B or Ultimatic, the dit:dah ratio and
  the key mode: Manual makes the dit contact a straight key, Auto-R swaps
  the contacts. Train keys only the sidetone, as with a wired paddle.
- A touch of the paddle stops a CW message or line on the air, as a break.
- The touch paddle goes up to 30 WPM, a paddle on its 3.5 mm jack up to 40.
  Any USB keyboard's [ and ] keys do the same.

### USB paddle

USB paddle interfaces plug into the radio's USB port. The radio reads four
kinds:

- Keyboard type: the adapter sends keys. Default Left Ctrl = dit, Right
  Ctrl = dah (the Vail adapter); [ and ] always work too.
- Mouse type: the paddle shows up as a mouse, default left button = dit,
  right button = dah. An ordinary mouse is not taken for a paddle.
- USB MIDI (highly experimental): notes, default 1 = dit, 2 = dah. SmartCW
  is recognised by itself and needs no Learn: see [SmartCW](#smartcw). The
  radio reads one MIDI device, the first one plugged in.
- USB serial (CH340, FTDI, CP210x, PL2303, CDC ACM): the paddle on the
  modem lines, default CTS = dit, DSR = dah. Off by default: turn on Serial
  port. The first ttyUSB or ttyACM port is read; the radio's own ports are
  never touched, nor on an X6200 the WR12's while WR12 on HOST is on (see
  [WR12 receiver](#wr12-receiver-x6200)).

In CW or CW-R the contacts key the radio; out of CW they do nothing. The
keyer follows the KEY buttons in CW (mode, iambic A, B or Ultimatic, speed, ratio).

- Iambic A: letting go of a squeeze (both contacts) ends with the element
  being sent. Iambic B sends one more of the other contact.
- Ultimatic: a squeeze repeats the contact pressed last; the other one, pressed
  during an element, keys it once.
- A contact pressed during an element and still held when the other one is
  let go is a press of its own, sent in both modes. K keyed dah, dit, dah
  with the dit down just before the dah is let go stays a K (Iambic A sent M).

SET > KEYS > PADDLE shows what is connected and the dit/dah of each kind.
Learn dit and dah > Start, then press the dit contact and the dah contact:
whatever comes in (a key, a mouse button, a MIDI note, a serial line) is
saved for that kind. Each press has 10 seconds. Swap dit and dah exchanges
them for all the USB paddles.


A keyboard-type paddle press stops a CW message on the air; the other kinds
do not.

### SmartCW

SmartCW, RF.Guru's CW keyer, plugs into the radio's USB port with its USB
cable. The radio recognises it by itself: there is nothing to set on the
radio. A few seconds after the plug:

- The radio is on SmartCW's USB network: SmartCW is 192.168.7.1 and gives
  the radio an address (192.168.7.16 to .23). SmartCW is never the radio's
  way to the internet and gives it no DNS: the internet stays on WiFi or
  Ethernet, also when your home network uses 192.168.7.x. SmartCW does not
  show on the ETHERNET card.
- SmartCW's own web page opens through the radio: in the web configurator's
  menu, Operating > SmartCW (there while SmartCW is plugged in) opens it in
  a new tab. Its address is the radio's on port 8073:
  `http://x6100.local:8073/` (`x6200.local`, your
  [network name](#network-name)) or `http://<radio IP>:8073/`. The whole page
  works there: the live keying and decoder, sending text, the memories, the
  beacon, the settings, the configuration file, restart. It is plain http,
  also when you opened the configurator by https.
- SmartCW's MIDI keys the radio in CW and CW-R (below). Settings > Keys >
  PADDLE shows "SmartCW (MIDI)" under Connected.
- SmartCW's USB serial port (its text protocol, for a logger) is never
  taken for a serial paddle, with Serial port on or off.

Plugged in while the radio took an update to this version: unplug SmartCW
and plug it in again.

#### Keying from SmartCW

Choose SmartCW's MIDI mode on its own page (its USB MIDI settings). Leave
its note numbers at SmartCW's own (its defaults, "SmartCW notes"): the radio
knows those.

| SmartCW's MIDI mode | Note | On the radio |
|---|---|---|
| keyed (SmartCW's default) | 65, its keyer | keys the radio as SmartCW timed it: the elements of its paddles, its text, memories and beacon |
| | 64, its straight key | keys the radio while the key is closed |
| paddles | 67, the dit contact | the dit paddle of the radio's own keyer, as any USB paddle |
| | 68, the dah contact | the dah paddle |
| both | 66, PTT | nothing: in CW the key brings the transmitter on |

- Keyed is the mode for most: speed, weight and the keyer are SmartCW's,
  and what you send from its page, its memories or its beacon goes on the
  air. The radio's KEY mode (Manual, Auto-L, Auto-R) and Swap dit and dah do
  not apply: SmartCW's elements key the radio as they come.
- Paddles: the radio's keyer makes the elements, with the KEY buttons in CW
  (mode, iambic A/B, speed, ratio) and Swap dit and dah, as for any USB
  paddle. SmartCW's text, memories and beacon do not reach the radio in this
  mode: SmartCW sends them over MIDI in keyed mode only.
- Other note numbers set on SmartCW (its other preset, or your own) are
  taken as any MIDI paddle's: by the MIDI notes of Learn dit and dah.
- Only in CW and CW-R, as any USB paddle. Out of CW the notes do nothing. A
  change of mode, the SWR protection, or SmartCW unplugged while the key is
  down lets it go at once, and the rest of that element is not sent.
- One keyer at a time: the first to key keeps the key. An element SmartCW
  starts while the radio's own keyer sends (another USB paddle), or while a
  CW message is on the air, is left out whole rather than cut short; the
  radio's keyer waits while SmartCW keys. SmartCW does not stop a CW message
  on the air.
- SmartCW sends nothing over MIDI in its practice mode or with a trainer page
  open: practising on it never keys the radio.

#### Who can use SmartCW's page

Anyone on the radio's network who can open the web configurator can open
SmartCW's page through the radio, and send CW on the air with it: the same
as with the configurator's own Panel. The same rules guard it: sending, a setting, a restart or a configuration upload is taken
only from the page opened by one of the
[radio's own names](#the-radios-own-names) (its address, `x6100.local`, a
name you added), never from another site's page in your browser, and nothing
goes through [Tailscale Funnel](#tailscale-funnel). Reading SmartCW's state
works by any name, as the configurator's pages do.

#### When the page says

- "SmartCW is not plugged in": SmartCW is not on the radio's USB port, or
  its USB network is off (its setting network, on by default). Plug it in,
  wait a few seconds, load the page again.
- "SmartCW did not answer": it is plugged in and still starting (load the
  page again a few seconds later), or its address was changed: the radio
  looks for it at 192.168.7.1, SmartCW's default (its setting ip).
- "Not one of the radio's names": open the page by the radio's address or
  one of its own names, as above.

### CW messages

The MSG > CW messages are sent with TX or as a beacon. Page 1: TX, New,
Edit; page 2: Beacon, Delete, QRSS or Opera; page 3: Start, Until, Freq (in
Opera its speed).

- Edit them on the radio (MSG > CW) or on the web configurator's CW messages
  page (Operating menu): add, edit, delete, 1-64 characters each. The radio
  shows the changes the next time MSG > CW opens.
- While a message or beacon is sent, the break-in delay is raised (one word
  space plus 150 ms, at most 1 s), so the transmitter stays keyed through
  the gaps instead of clicking the relay. It goes back to your setting between
  beacons and when the message ends. Not in [QRSS](#qrss); for
  [Opera](#opera) see there.
- `{CALL}` is your callsign. In a message such as `{HIS} UR 599 599 BK`,
  `{HIS}` uses [DX call on CW 1:2](#cw-decoder). It expands to nothing
  when the button shows `---`.
- `{LOG}` saves one QSO with `{HIS}` when the send starts, using the same
  frequency, mode and reports as Log QSO. It sends no Morse. For example,
  `{HIS} TU 73 {LOG} CQ POTA de {CALL} pse k` logs the contact and calls CQ.
  Once the contact is saved, DX call shows `---` and `{HIS}` is empty.
  A different call selected while the message was waiting stays in place.
  An empty `{HIS}` skips logging. Repeating `{LOG}` in the same message or
  repeating the message as a beacon adds no further entries.
- The side panel shows how long the message takes as sent (`{CALL}` filled
  in), whether the beacon is on, and its start and end.

#### CW beacon

- Page 2, Beacon: Off, or the pause after each send: 10, 30, 60 or 120 s.
  TX then sends the message again after every pause until you stop it. The
  radio receives in the pauses, with the CW decoder if it is on. It sends at
  the radio's power (PWR).
- Not started where the radio may not transmit ("No TX on ...", see
  [Amateur bands only](#amateur-bands-only)); one moved there stops at its
  next element. Nor while the base sends no data ("No TX: no data from the
  base", see [No TX without data from the base](#no-tx-without-data-from-the-base));
  one the data stops in stops at its next element once it has been gone for
  3 s.
- TX (Stop), the front PTT key, ESC or closing MSG > CW (Close, another menu
  key, an app) stop it. So does a transmission during a pause or before
  its start: the mic's PTT, CAT, TCI, the Panel. A beacon only runs while
  MSG > CW is open.
- Its start and end, page 3, for scheduled CW lessons, bulletins, or a
  beacon of a set length:
  - Start: Now, or a time. Press Start, turn the MFK or VOL (5-minute
    steps), press the MFK when done.
  - Until: Stopped (until you stop it), a number of sends (1-99) or a time.
    Each press of Until goes to the next of the three; the MFK or VOL then
    sets the number or the time; press the MFK when done.
  - The times are the screen clock's: the radio's local time in the time
    zone of Settings > General > DATE / TIME, UTC unless you chose one. The
    panel says which: "From 20:00 UTC, 10 sends". The radio's clock must be
    right (NTP over WiFi, GPS, or set by hand).
- With Beacon on, TX arms it. Before its start the panel says "AT 20:00"
  and the hint counts down; the radio receives meanwhile. A start time gone
  by today is tomorrow's; one whose minute the clock shows now starts at
  once. If the clock is set forward past the start while it waits (NTP when
  WiFi connects, GPS, by hand), it starts then; past the end time too, it is
  over without a send.
- It ends after its sends, or when the next send would start at or after
  the end time: the send on the air at the end time is finished, not cut
  off. The screen says "Beacon over: 10 sends" or "Beacon over: 21:00". An
  end time earlier in the day than the start is the next day's, one at the
  start's minute 24 hours later: with Start Now and Until 21:00, TX at 21:05
  runs until 21:00 tomorrow. The page says so ("Now, until 21:00 tomorrow",
  and in the line at the bottom while it waits and runs), so a day of
  beacon is never a surprise.
- With Beacon off, Start and Until do nothing: TX sends once, at once.
- After a restart Beacon (and QRSS or Opera) are off, so a restart never
  starts a beacon by itself. The pause, Start, Until and the QRSS frequencies
  are kept.

#### QRSS

QRSS is very slow CW for receivers that draw a long, narrow waterfall (the
"grabbers" on the web), read by eye. The number is the length of a dot in
seconds, 3 or 6:

| | Dot | Dash | Between elements | Between characters | Between words | A callsign | `CQ CQ DE {CALL} {CALL} K` |
|---|---|---|---|---|---|---|---|
| QRSS3 | 3 s | 9 s | 3 s | 9 s | 21 s | about 3 minutes | about 11 minutes |
| QRSS6 | 6 s | 18 s | 6 s | 18 s | 42 s | about 6 minutes | about 22 minutes |

The side panel shows how long the message takes, the hint counts down the
send.

- Page 2, QRSS: each press goes to the next of Off, QRSS3, QRSS6 and
  [Opera](#opera). In QRSS3 or QRSS6 TX and Beacon send the message in it
  instead of at the keyer's speed. The beacon's pause, start and end work as
  above.
- In CW or CW-R, on 30 m or 80 m. TX moves the radio onto the band's QRSS
  frequency; in CW the carrier goes out on the frequency shown.

  | Band | QRSS window | Default frequency | Grabbers' receivers (USB) |
  |---|---|---|---|
  | 30 m | 10.140000-10.140100 MHz | 10.140050 MHz | 10.138700 MHz |
  | 80 m | 3.569800-3.570000 MHz | 3.569900 MHz | 3.568600 MHz |

- Page 3, Freq: the QRSS frequency of the band the radio is on. Press Freq,
  turn the MFK or VOL (10 Hz steps), press the MFK when done. Kept for each
  band. Look at a grabber first and pick a spot in the window that is free.
- Refused, with a word on the screen: in another mode, on another band,
  with the frequency locked, in split or with a TX shift, with XIT set (it
  would move the carrier out of the window: set it to 0), where the radio
  may not transmit, and while the base sends no data.
- The radio times every element itself (the base's keyer does not go that
  slow) and keeps your break-in delay: it receives in every gap (3 s at
  least, 6 s in QRSS6), with the CW decoder if it is on.
- It stops on TX (Stop), ESC or closing MSG > CW, the front PTT key, the
  SWR protection, any transmission between the elements (the mic's PTT,
  CAT, TCI, the Panel), and a change of frequency, band, mode, VFO, split,
  TX shift or XIT (the knob, the band keys, CAT, TCI, the Panel). The screen
  says why: "QRSS3 stopped: tuned away".
- Its TX time limit: no key-down may last over 10 s. Only the dash of QRSS6,
  18 s, may last longer: 19 s, for that dash alone; as soon as the key is up
  the limit is 10 s again. Past its limit the radio lets go of the key and
  the send stops ("QRSS3 stopped: key held 10 s", "QRSS6 stopped: key held
  19 s").
- Should the radio's program end while the key is down (a crash in the
  middle of a dash), the key is let go as soon as it has ended, before it
  starts again.
- It sends at PWR and keys about half of the time, a QRSS6 dash 18 s without
  a break: on a long beacon mind the radio's heat. QRSS is usually sent at
  low power.
- QRSS3 and QRSS6 only: not QRSS10 or slower, DFCW or FSK-CW.

#### Opera

Opera sends a callsign as a carrier keyed on and off, read by the Opera
program on a PC. The radio sends it, it does not read it.

- Page 2: press QRSS until it says Opera On. TX and Beacon then send your
  callsign (Settings > General > STATION) and nothing else: the message
  chosen does not go out. The beacon's pause, start and end work as above.
- The callsign has 4 to 6 characters: one or two letters or digits, a digit,
  two or three letters (ON6URE, W1AW, 9A1AA). Opera cannot send /P or a
  prefix with a /.
- Page 3, Opera: its speed, the next one at each press; OP2 after a restart.

  | | A send takes | Longest key-down |
  |---|---|---|
  | OP1 | 1 minute | 0.5 s |
  | OP2 | 2 minutes | 1 s |
  | OP4 | 4 minutes | 2 s |
  | OP8 | 8 minutes | 4 s |

- In CW or CW-R, on the frequency shown: TX does not move the radio. Carrier
  frequencies published for Opera (the manual of QRP Labs' Ultimate3S): 1.8375
  MHz in OP4; 3.5485, 7.0395, 10.1365, 14.0635 and 18.1065 MHz in OP2;
  21.0755, 24.9265, 28.0715 and 50.0715 MHz in OP1. Listen first: 10.1365,
  18.1065 and 21.0755 MHz are now among the FT8 or FT4 signals.
- Refused as QRSS is, except that any band will do where the radio may
  transmit. It stops as QRSS does, with the same TX time limit of 10 s.
- In OP4 and OP8 the radio receives in the gaps. In OP1 and OP2 the
  transmitter stays keyed through gaps of up to 0.5 s, as in a CW message, and
  the radio receives in the beacon's pause. A transmission from elsewhere (the
  mic's PTT, CAT, TCI, the Panel) stops those two in the pause only.
- It sends at PWR and keys about half of the time: on a long beacon mind the
  radio's heat.
- Written from a published description, "Opera Protocol Specification" by
  Guido PE1NNZ (2012).

### CW Trainer

APP (page 2) > CW Trainer keys with the radio's own keyer, so it follows the
KEY settings. While it is open the radio is in train mode: sidetone only, no TX,
its TX power held at 0 W in every key mode, Manual too (see [CW](#cw)).

- KEY button, page KEY 2:2:
  - Mode: Manual is a straight key: the keyer makes no dits and dahs, the
    contacts key the radio directly. With a paddle in the KEY jack of an
    X6200 (base 1.0.8) either contact keys, so the paddle works as a
    sideswiper (issue #109; not checked on the X6100 yet). A USB or Bluetooth
    paddle keys from its dit contact only. Auto-L and Auto-R are the iambic
    keyer for a paddle; L and R swap which side gives dits and dahs.
  - Iambic: A or B, B by default (see [CW](#cw)).
  - QSK time and Ratio are on the same page.
- With a paddle, set Mode to Auto-L or Auto-R before opening the trainer, for
  the keyer's dits and dahs. On Manual the paddle is a straight key (on an
  X6200, from the KEY jack, a sideswiper).
- Mode (page 1) goes Learn, Practice, Calls, [Copy](#copy-type-what-you-hear),
  and back to Learn.
- Learn (Koch) plays groups of the characters of your level. The level's
  newest character comes up in about one place of three while it is new,
  less and less over its first 20 tries; after that it comes up as often as
  the others. Weak and little tried characters come up more often (Stats
  shows the last 20 tries of each).
- With a [USB paddle](#usb-paddle), keyboard paddle or [SmartCW](#smartcw)
  over MIDI, Learn, Calls and Practice read the key directly (#749).
  You can answer as soon as the prompt ends. KEY Volume and QSK time
  have no effect on the score. For a straight key or an external keyer,
  set KEY Speed close to your sending speed. The first press selects
  direct reading for that answer, or in Practice until Clear or a mode change.
- A key or paddle in the **KEY jack** goes to the base, which doesn't
  report individual dits and dahs. Here the trainer still uses the CW
  decoder, which hears the radio's group too. The trainer tells the radio's
  own characters from yours by their dits and dahs, and the decoder starts at the
  key speed. Let the group end before you answer: a character begun less
  than two dots after the group's last element runs into it and goes with
  it (in a group of one "Your turn" stays: key it again). Up to v0.3.8 the
  end of the radio's last character could be taken for your answer: at
  13 WPM and slower, at other speeds now and then or after a few dozen groups.
  It showed OK while you were still keying, and the next group then ran
  into your answer, which came out as "?" (issue #144). The pause before
  your answer no longer stretches the decoder's spacing either.
- Your answer ends with its last character, at a word space (Learn only),
  or when no new character comes for 3 s, longer at slow speeds: 30 dots and half a
  second (from 14 WPM down), with KEY Ratio over 3 more (37.5 dots at
  4.5), in dots of the key speed or of the speed the decoder hears,
  whichever is slower (a straight key slower than KEY Speed is waited for
  too). For the KEY jack the decoder gives a character out when the next
  one starts, the last one about 8 dots after it ends. Up to v0.3.8 it was 3 s at every
  speed: at 10 WPM, when the group ended in 0 1 9 , or . the answer's last
  character came out later, the answer was a character short and counted
  wrong (slower, more of them).
- In Calls you may pause inside the call ("N 2JAH", "ON4 ABC"): a word
  space there does not end the answer, and the spaces are left out when it
  is checked. Up to v0.3.9 the space ended it and the call counted wrong
  (issue #202).
- Calls keys a callsign and you key it back. 50 calls make a run. **Speed**
  (page 3) controls the incoming calls, from 10 to 50 WPM.
  - **Adaptive** (the default) makes the next call 1 WPM faster after a
    right answer and 1 WPM slower after a wrong one.
  - **Held** keeps the speed steady. Use **WPM +** and **WPM -** on page 3
    to change it by 1 WPM at a time. Changes apply to the next call.
    Replay and scoring use the speed you heard.
  - The trainer remembers Adaptive or Held. Each time you enter Calls the
    speed starts at KEY Speed, with a minimum of 10 WPM. Starting another
    run while still in Calls keeps the held speed.
- **TX speed** (page 2 in Calls) controls your own keying (issue #270).
  - **Follows** (the default) sets KEY Speed to each call's speed.
    Leaving Calls puts it back.
  - **Fixed** keeps your own sending speed. Turn the MFK or use the arrow
    keys to change it. Before the first call, this also sets the starting
    speed in Adaptive. The hint line shows your speed ("Key back the
    callsign at your 20 WPM").
  - For the KEY jack the decoder listens for each call at the slower of
    the two speeds, and for your answer at yours. A call more than four times faster than
    you can cost your answer its first character.
  - The choice is kept for the next time.
- Start, and Replay (in Learn while it waits for your answer, and in
  Calls), play the group or the call one second after the press, so your
  hand is off the key by then; the screen says "Listen..." meanwhile, and
  nothing you key counts. After Start only the first group or call waits
  that second; the ones that follow come after the result as before. Up to
  v0.3.11 Replay started at once, up to v0.3.12 Start did (issue #202).
- The trainer at work keeps the [screensaver](#screensaver) away: each
  group or call it plays and each character of your answer (or of your
  keying in Practice) counts as use, as a key does. Left waiting for an
  answer, it goes under the screensaver after its minutes, and your answer
  brings the screen back. Up to v0.3.12 nothing of the trainer counted
  (issue #263).
- The trainer keys at the key speed (Calls with TX speed Fixed: each call
  at its own), 5 to 50 WPM, and the decoder follows it, and a straight key,
  down to 5 WPM while the trainer is open (on the band it stops at 10).
  Up to v0.3.8 it stopped at 10 in the trainer too: at 5 WPM it read every
  group and answer wrong (an M as two Ts). Below 10 WPM with KEY Ratio over
  3 it also took a long dah for a steady carrier: dahs and the dits after
  them were lost (a J heard as W, a Z as M).
- A character of your answer the decoder cannot read (dits and dahs that
  make no character, or a prosign such as AR) shows as `<?>`, in Learn and
  Calls, as the CW decoder panel shows it, and is never right; the hint
  line then says "`<?> = not a character`". A `?` heard as one still shows
  as `?`. It counts as one place, so the rest of the answer is still
  checked against the group place by place (the red marks in Calls, Stats
  in Learn); in Calls the characters after it stand a little to the right.
  In Learn, when the Sent or Heard line is too long for the screen
  (several of them in a group of 5, or five long characters such as ?),
  its dits and dahs stop at the last character that fits.
  Up to v0.3.8 it showed as "?", which is itself a character (from level
  32): a garbled answer to a "?" counted right. A prosign took four places,
  and its letters counted for the group's in Stats.

#### Copy: type what you hear

Learn can be passed by keying back the dits and dahs you heard without ever
knowing the character. Copy (Mode, after Calls; issue #290) trains copying:
the radio keys a group, you type it on a USB or Bluetooth keyboard, and the
group is not shown until your answer is in.

- Copy has its own level, group length and Stats, apart from Learn's:
  copying a character is not keying it back. Level +, Level - and Group
  (page 2) and Stats and Reset stats (page 3) are Copy's while you are in
  Copy. It starts at level 2 (K M) with groups of 1; Level + takes it up to
  where you are. As in Learn, 9 of the last 10 groups right brings the next
  character, the level's newest comes up more often while it is new, and
  weak and little tried characters come up more often.
- Start keys the first group a second after the press. Type as you hear it,
  while it plays or after: a `_` stands for each place still to type, and
  Backspace rubs out the last one. The answer is checked when it is as long
  as the group, or at Enter: the places not typed then count as missed
  (Enter with nothing typed gives the group up). No pause ends it: take
  your time.
- Lower case is the same as capitals. Keys that are no character of the
  trainer's 40 (Space, =, a letter such as Å) type nothing.
- The answer is checked place by place, but a character missed or typed
  twice costs that one place, not the rest of the group: KMRSU typed KRSU
  has only M wrong. Two characters swapped are both wrong.
- The result shows the group (Sent) and your answer (Typed), each with its
  dits and dahs. Red: a character of the group you missed or got wrong, and
  a character you typed wrong. Each character of the group counts right or
  wrong in Copy's Stats.
- Right: the next group follows a second later (Pause: stop after this
  one). Wrong: the trainer waits with the right group on screen. Replay
  keys it again, as often as you like; Next, Enter or an MFK press brings
  the next group.
- Replay while your answer is due keys the group again, and your answer
  starts again.
- The groups are keyed at KEY Speed, as in Learn. The arrow keys of the
  keyboard set it at any time, the MFK while no answer is due. There is no
  separate character speed (Farnsworth spacing) yet.
- Without a keyboard: under the lines are keys with the level's characters,
  Del and OK. While an answer is due, turn the MFK to one (the one it is on
  is lit) and press it. The hint line says when no keyboard is found, and
  changes when one comes while the trainer is open.
- The paddle does nothing in Copy: it sounds the sidetone, and nothing of it
  is checked. Esc closes the trainer, as in the other modes.


## Apps

### Mic Shy

APP (page 2) > **Mic Shy** lets you practise a voice contact on either
radio. **Use only the PTT on the side of the radio. Keep your finger off
the hand mic's PTT.** The base handles that button directly and it can
transmit. This still needs a dummy-load check on both radios.

1. Open Mic Shy while receiving, with any voice link stopped. Listen to the
   station or read its line. **Repeat** plays that line again. If a voice link
   is running, Mic Shy asks you to stop it and reopen the window. An active
   relay keeps its receiver audio until the squelch closes.
2. Hold the radio's PTT, say the line beside **You** into the hand mic,
   then let go. Use your own words if you like. M0ABC is an example call.
3. **Listen** plays your reply. Hold the radio's PTT again to replace it,
   or choose **Next** to hear the next line. Only the current reply is
   kept, up to 20 seconds in memory. Moving on or closing discards it.

**Contact** switches exercises. First exchange calls, reports and 73.
Then give a name and town. In the third contact you call CQ first.
Next at the end of a contact starts the next one.

The other station uses the English voice selected in Settings > Voice,
even with spoken feedback off. On a card without [Speech](#speech) the
lines still appear and you can record and replay your reply. There is no
score, speech recognition or internet connection required.

While the window is open the radio PTT goes to practice. The GUI blocks
keying, requests 0 W, disables VOX and turns on KEY Train. Receiver audio
to recorders, TCI, wfview and Winlink pauses during practice. **Close** or
Esc leaves the window and restores the normal controls.

### DX Cluster

Needs WiFi (Settings > Wireless) and your callsign (Settings > General >
STATION), used to log in.

- The client connects in the background as soon as both are there. It
  reconnects by itself (with a backoff) after an error or when WiFi comes
  back.
- It logs in to one server, the one chosen. A cluster network takes a call on
  a few nodes at most (DXSpider: three), and a second login with the same call
  on a node ends the first. When the node refuses the call, or another login
  with it takes over (a logger on your PC), the radio waits 30 minutes before
  it tries again. To run the radio and a logger at the same time, give the
  radio its own login, your call with `-2`, on the web configurator's Cluster
  page (Link card).
- A CB callsign (26AT101, for FT8 on 11 m) is not sent to log in: the DX
  clusters are amateur networks. The status line says "CB call: no amateur
  cluster login", and the link stays off unless a Login is set on the web
  page (for a cluster that takes CB calls).
- Link Off (Cluster page 2, or the web page) ends the login and keeps it off,
  also after a restart. Powering off closes the link at once.
- Spots older than 60 minutes are dropped. After login it asks for the latest
  50 spots (`sh/dx`).

Cluster app (APP > Cluster; pages `(CLUSTER 1:2)` and `(CLUSTER 2:2)`):

- The spots of the current band, sorted by frequency, with a VFO marker row
  among them. The list stays centred on the VFO: tuning scrolls it and
  selects the nearest spot. Spots within 3 kHz of the VFO are highlighted; a
  green `*` marks spots less than 2 minutes old.
- Turning the MFK browses the list (this stops the VFO following). An MFK
  press or the Tune button tunes to the spot. The mode comes
  from the comment (CW, FT8, SSB, ...) or else from the band plan: CW, USB-D
  on the FT8/FT4 frequencies, LSB below 10 MHz, USB above; on 4 m, 2 m and
  70 cm CW at the bottom of the band (below 70.100, 144.100, 432.100), USB-D
  on 70.154 and 144.174, USB up to 70.250, 144.500 and 432.500, FM above
  (and on 70 cm below 432.000).
- 4 m, 2 m and 70 cm (issue #103): their spots are listed like any other,
  above 100 MHz as `144.300` (no 100 Hz digit). The radio tunes them through
  the transverter that covers them (Settings > General > TRANSVERTERS; the
  two cover 144-150 and 432-438 MHz once a shift is set, off by default) or,
  on the X6200, with the WR12 on, to receive ("DG1SMD 144.300.0 - RX only").
  A spot no transverter covers (nor the WR12) is grey, and Tune says so
  ("No transverter: 70.200 MHz", on the X6200 "No transverter/WR12:
  144.300") and leaves the radio where it is. Up to v0.3.7 those spots were
  in no band (the band filter hid them, Band showed them only with All), and
  Tune put the radio on the nearest frequency it could tune instead: 55 MHz
  for a 4 m spot.
- Page 1: Band / All switches between the current band and all bands (always
  all when the VFO is outside the amateur bands); the button shows the view
  (`Band / 20m`, `Band / All`). Tune, Mode (All > CW > SSB > DIG, a quick
  view filter), Close.
- Page 2: Server opens the list of saved servers: MFK to choose, press to use
  it, Server again or ESC to close. The choice is saved in
  `/mnt/cluster.conf`. Order: by frequency around the VFO (`Freq`) or newest
  first (`Time`). Link: the cluster login on or off.
- Order and band view are saved and shared with the cluster column.
- The status line shows the WiFi and cluster state ("Set your callsign",
  "No network: WiFi or Ethernet", "Connecting...", "WiFi - logging in...",
  "Logged in as ON6URE-2", "Cluster link off", or the error and "retrying" or
  "retry in 30 min"). "Logged in" means the call was sent: a node that refuses
  it says so next, and the line shows that. The web configurator's Cluster page
  shows the same line (Link card, On the radio).

Filters and alerts. They are saved in `/mnt/cluster.conf`, shared by the
radio and the web configurator, and apply to the app, the column and the
waterfall.

- On the radio: modes (CW, SSB, DIG, AM/FM), bands (160 m to 6 m, then
  4 m, 2 m and 70 cm; all on = no filter) and activity (POTA, SOTA, WWBOTA,
  HOTA, WWFF, any mix; none lit = all spots). One mode and one band always stay
  on. A change applies at once. Where: Settings > Cluster > CLUSTER FILTERS.
- A band filter set up to v0.3.7 keeps its bands: 4 m, 2 m and 70 cm stay
  off in it (their spots were hidden by it before too) until you turn them
  on. With no band filter (all bands on) they are shown, as they were.
  The bands are kept in `/mnt/cluster.conf` by their number: 2 for 2 m, 70
  for 70 cm.
- POTA / SOTA come from the spot comment: the word POTA or SOTA, a park
  reference (`US-1234`, `IT-0123`) or a summit reference (`I/LO-123`,
  `W7W/KG-001`). WWFF references (`IFF-0123`), TOTA towers (`OKR-0150`),
  WCA castles (`DL-01156`), lighthouses (`USA-1286`) and LLOTA lakes
  (`LLPL-0001`) are not taken as POTA.
  WWBOTA: the word WWBOTA (or BOTA) or a bunker (`B/G-0070`); HOTA: the word
  HOTA or a HOTA reference (`RO-H0390`).
- Select WWFF to filter incoming spots by their comment. `WWFF` and `#WWFF`
  match in either case. A reference alone can match with the designator
  `IFF`, `KFF`, `DLFF`, `ONFF`, `SPFF`, `VKFF` or `3D2FF`, a dash and
  four or five digits, as in `ONFF-0123`. For another designator use a
  separate `WWFF` tag or a label such as `ref=EA8FF-0001`. The labels
  `REF=`, `REF:`, `WWFF=` and `WWFF:` take the reference directly.
  Its prefix before `FF` can have one to four letters or digits, including
  a letter. A three- or four-character prefix must also include a digit.
- Spaces separate comment words. Tags and references can also be joined
  with `/`, `+`, comma, semicolon or `&`, as in `POTA/WWFF` or
  `ONFF-0123/ONFF-0456`. Each part must be a recognized WWFF tag or
  reference, another Activity name (including `BOTA`), `CW` or `SSB`.
  Surrounding quotes or brackets and sentence-ending punctuation are
  accepted. The filter uses the stored comment (up to 47 bytes) and skips
  the final word when it reaches that limit. It needs no WWFF account and
  does not verify references against a directory. Configure a callsign
  alert on the web Cluster page for an optional popup.
- Besides the cluster, the radio reads the activator spots of pota.app,
  wwbota.org, cqhota.app and llota.app once a minute (WiFi needed) and puts
  them in the same list. A llota.app spot reads `LLOTA LLPL-0123 SSB`, as the
  radio's own Spot writes it on the DX cluster.
- On the web configurator (Cluster page): the same modes, bands and activity,
  plus maximum age and spotters to skip (`*` wildcard). Up to v0.3.7 the
  page had no 8 m, and a save there took 8 m out of a filter set on the
  radio.
- Heard in (web configurator, Filters card): only the spots whose spotter is
  in one of these countries, typed as prefixes: `PA, ON` for the Netherlands
  and Belgium. Each prefix stands for its whole country by the country list
  (`cty.dat`): PD and PH are the Netherlands too, OT is Belgium, K is the USA,
  R is European Russia (UA9 or R0 for Asiatic Russia); Sicily (IT9) counts as
  Italy. Up to 16; empty = all spots. The spotter's `-2` or `-#` (a skimmer)
  does not count. Spots from other countries are dropped as they come in, so
  they cannot push the wanted ones out of the list or replace them (the list
  keeps one spot per call and frequency, the newest). Spots from spotters the
  country list does not know are dropped too. A changed list takes the latest
  spots from the cluster again. Alerts still come through. The POTA, WWBOTA and
  HOTA spots are filtered the same way. The cluster itself still sends every
  spot: nothing is set on the node, so a logger that uses the same call there
  is not affected.
- Alerts (web configurator): callsigns or prefixes (`3B8M`, `VP8*`, `*/MM`),
  optionally only on some bands or one mode. Matching spots are magenta with
  an `ALERT` tag and are never filtered out. A new one pops up on the main
  screen for 10 s (an MFK press tunes it).

On the main screen. Where: Settings > Display > MAIN SCREEN.

- Cluster spots: a short cyan line at each spot frequency at the top of the
  waterfall (across the band plan strip), with the callsign under it, in two
  staggered rows on a dark see-through background. Alert calls are pink. The
  waterfall does not move.
- Cluster column: a box at the right of the waterfall (80 % opaque) with the
  spots (kHz, callsign, mode, age) around the VFO marker row, coloured by
  age: green under 2 minutes, yellow under 10, amber under 30, grey older.
  The title shows the view (`Cluster 40m - Freq`). In time order the newest
  spot is on top and there is no VFO marker row.
- While the column is shown, the MFK has two more items, Cluster order
  (Freq / Time) and Cluster bands (Band / All), the same settings as in the
  app.

Cluster view. Where: Settings > Cluster > CLUSTER VIEW.

| Option | What it does |
|---|---|
| Newest first | the same as Cluster order |
| All bands | the same as Cluster bands |
| Spot snap hold (0-5, 0 = off) | with the cluster spots shown, turning the main knob slowly stops the VFO on a spot it passes for this many more detents |
| Spot snap speed (1-5) | how slow counts as slow: at most this many detents every 33 ms. Turning faster goes past. |

Without the cluster spots on the waterfall there is no snap.

Servers. If `/mnt/cluster.conf` has no `server=` lines the app lists fifteen
public clusters (DXFUN, VE7CC, W3LPL, K1TTT, NC7J, W1NR, WA9PIE, K4ZR,
DB0SUE, GB7DJK, AE5E, HamQTH, IZ7AUH, ON0DXK, N2WQ). The default is DXFUN, `dxfun.com` port 8000. Add and
remove servers from the [web configurator](#web-configurator) or in the file
([format](#files-on-mnt)).

### xOTA Hunter

Open **APP > xOTA Hunter** (APP 7:8 with all apps visible) on the X6100 or
X6200. The newest activations appear first, across all bands. Hunter uses
the spots already in [DX Cluster](#dx-cluster), including the sites that
feed it. The status line shows the shared connection. If the list is empty,
check the link, your callsign and **Settings > Cluster > CLUSTER FILTERS**.

Each row shows the programme, callsign, reference (such as `US-23235`),
frequency in MHz, tuning mode and age in minutes. A dash means the spot
names a programme without a recognised reference. Hunter recognises the
Cluster activities POTA, SOTA, WWBOTA, HOTA and WWFF. It also reads Field
Ops spots tagged LLOTA, TOTA, WCA, MOTA, LH or ARLHS, TILES and GMA when
they include a matching reference.

- Tap a row, or turn the MFK and press it or **Tune**. The radio sets the
  frequency and mode and keeps the list open. The mode comes from the
  comment or the band plan, as in Cluster. Digital spots tune to USB-D.
  Use PTT as usual where the radio can transmit. Grey spots need a
  transverter or a suitable receive option.
- **Band** switches between all bands and the current band. **Mode**
  cycles through All, CW, SSB and DIG. Both choices apply for this visit
  only. The saved Cluster filters still apply.
- **Log QSO** opens the [quick log](#quick-qso-log) for the station on the
  dial. Check the call, add reports if needed and confirm to save to the
  day's log. When the call matches the tuned spot, the log takes its
  reference too. Save or cancel to continue browsing.

### Field Ops (SOTA / POTA)

A full-screen interface for portable activations: APP (page 8) > Field Ops,
or a long-press action. GEN or Radio goes back to the normal screen.

- Everything (the reference, the activation running, its log, the screen you
  were on) is kept on the SD card in `/mnt/field`. Coming back, or a restart
  in the middle of an activation, finds it as it was.
- Start here (home screen) opens Field Ops at power on.
- Re-spot (home screen, on by default): the automatic spot after a QSY. Off,
  the radio spots only when the activation starts, when you press Spot and
  the QRT at End.
- The main knob still tunes; the MFK chooses.


| Home | Further along the row |
|---|---|
| ![Field Ops home](screenshots/field_home.png) | ![The home row further along: WCA, MOTA, LH, TILES, LLOTA, BANDS](screenshots/field_llota.png) |
| **Logbook** | |
| ![Field Ops logbook](screenshots/field_log.png) | |

Home: a row of eighteen tiles, LOG first, then NOTA, SOTA, GMA, POTA, WWBOTA, HOTA,
WWFF, TOTA, WCA, MOTA, LH, Tiles, LLOTA, XOTA, Bands, Maps and Competitions. Six and a half fit on the screen (five and a half
with VISION): the row scrolls along as the MFK moves, and Competitions is one MFK
step left of LOG. A press opens. On the PC a drag scrolls the row and a click
opens a tile.

In **Field Ops > Competitions**, press **Sync** while online to save the [WA7BNM Contest Calendar](https://www.contestcalendar.com/)
and browse the next eight days offline, including contests in progress and all start and end times in UTC.

SOTA / POTA, before the activation:

- On the left the reference: summit or park, name, altitude and points
  (SOTA), locator, coordinates and where the position comes from. On the
  right the nearest references with their distance. The nearest one is
  taken; the MFK and a press choose another; Ref... (page 2) types one.
- The position comes from the radio's GPS, else from the phone's (the GPS
  button of the [Browser panel](#browser-panel), "PHONE" in the header) while
  it is under ten minutes old and better than 1 km, else from the QTH
  locator. The dot in the header is green for a real position (GPS or
  phone), yellow for the locator. The phone's position is "(old)" after
  150 s (it comes every two minutes when you stand still), the GPS's after
  60 s.
- Update list (page 2) downloads the reference lists of all the programmes; then it
  works offline. Also from the web configurator's Field Ops page. The radio
  says "Downloading the reference lists: up to half an hour on a slow WiFi",
  then each list with its progress, "Updating POTA (1/11): x.x / y.y MB" up
  to GMA (11/11),
  and "reading it..." once it is downloaded. A download that stops goes on
  from where it stopped, up to 5 tries ("retry 2 of 5"). At the end:
  "Lists: N POTA N SOTA N WWBOTA N HOTA N WWFF N TOTA N WCA N MOTA N LH
  N LLOTA N GMA". A list
  that could not be fetched keeps its previous entries and is named after:
  "Not updated, kept as it was: <list>: <reason>". A run that hangs (a
  connection that never answers) ends after 45 minutes with "timed out".
- Start begins the activation and its ADIF log.

A map on the reference screen, when the card has map tiles: they are not
downloaded (the radio has no network in the field), you make them on a PC
and copy them to `/mnt/field/tiles` (SFTP). Without that folder the
reference screen is as above, on two pages of buttons.

- The tiles are the web map's (web mercator): 256 x 256 pixel JPEGs as
  `tiles/<zoom>/<x>/<y>.jpg`, at zooms 13 (about 3 km a tile), 15 (800 m)
  and 17 (200 m), from aerial photographs or a map whose licence lets you
  keep a copy. Zoom 13 for the whole area, 15 and 17 around the references
  you go to are enough. `tiles/credit.txt`, one line, is the credit the
  source asks for, shown in the map's corner.
- The MAPS tile, and the Maps tab of the web page's Field Operations, count
  the tiles of a zone round you and list the zones on the card. Their
  download is off: it would take a source only when its provider's own terms
  are on record as allowing its tiles to be downloaded in bulk, and none is
  yet (EOX's satellite picture is for non-commercial use only). The plan
  says "Downloads off" and why. Tiles copied to the card or brought by a
  Field Ops pack show as before, and their zones can still be deleted.
- The map shows the reference the MFK is on (a crosshair and its name), the
  references nearby by their kind (WWBOTA's bunkers square, the other
  programmes' places a dot), the activated ones grey and ticked (those with
  an activation log on the card), and where you are when the position is a
  GPS's or the phone's (a dot, the phone's accuracy as a ring; the QTH
  locator is no place on a map). An XOTA place's kind comes from the word
  its name starts with: `Bunker:` a square, `Memorial:` a triangle,
  `Remains:` a diamond, `Abandoned:` a ring, `Ruin:` and anything else a
  dot (`Memoire:`, `Vestige:`, `Abandonne:` and `Ruine:` too); the map shows
  the name without it.
- The zoom by itself is the closest where the reference and you both fit
  and the card has the tiles; further away, the map stays on the reference
  and an arrow on its edge points to you, with the distance. Under the map
  the distance and the heading to the reference (`1.24 km  NE 47`); within
  50 m the status line says "You are there: Start to activate it". A view
  with no tile at all says "No map here, outside the area of the tiles on
  the card".
- Page 3: View steps map and list (the map above the reference, the list
  beside it), map and info (the map over the width, the reference in a band
  under it; the MFK still chooses in the hidden list) and map only (the
  whole window, the reference and its distance in its corner). Zoom - and
  Zoom + zoom by hand; after 10 s the zoom is automatic again.

SOTA / POTA, during the activation: the band, the frequency and the mode,
the S-meter, the CQ text with the reference, the QSO count, the time since
the start and the last call.

- CQ sends `CQ CQ SOTA DE <call> <call> K` in CW (POTA in a park). In SSB it
  sends your voice CQ: record it once with Rec CQ (page 2, before or during
  the activation): press, speak, Stop rec (60 s at most). It records from the
  hand mic only (see [recording voice messages](#recording-voice-messages)). It is `CQ SOTA` /
  `CQ POTA` in `/mnt/msg`, so MSG > Voice lists it too. CQ again while it is
  on air stops it.
- Log QSO: type `CALL`, or `CALL rst_sent rst_rcvd`, the report you sent
  first, as in the main screen's [quick QSO log](#quick-qso-log) (default 599
  in CW, 59 otherwise): `F4ABC 59 57` is 59 sent, 57 received. Up to v0.3.8
  Field Ops took the report received first. Each QSO goes to the SD card at once, in
  `/mnt/field/logs/<date>-<time>_<ref>.adi` with `MY_SOTA_REF` or
  `MY_SIG POTA` / `MY_POTA_REF`. The logs can be downloaded from the web
  configurator's Field Ops page.
- If a QSO can't be written to the microSD the radio says "QSO not saved: "
  and why: "the microSD has an error and is read-only. Restart the radio; if
  it happens again, back up and rewrite the microSD", "the microSD is full",
  "the microSD gave a write error. Restart the radio; if it happens again,
  back up and rewrite the microSD" or "the microSD could not be written.
  Restart the radio; if it happens again, back up and rewrite the
  microSD". The same goes for the day's log outside Field Ops.
- The mode logged is the radio's (CW, SSB, AM, FM), and FT8 or FT4 when the
  radio is on an FT8/FT4 frequency, also in USB. In USB-D or LSB-D anywhere
  else the radio can't tell the mode: no digital app runs while Field Ops is
  open, and a program on TCI or the USB audio isn't known. The QSO is then
  logged without a mode and the radio says so; the screen and the spots say
  DATA. Set the mode on the web Logs page (PSK31, OLIVIA, RTTY...); until
  then the QSO doesn't go to Wavelog.
- Spot: a POTA self-spot on pota.app with the frequency and mode of the radio
  (WiFi needed). The first press shows what will be posted and the button
  reads Spot?; press again within 4 s to post.
- **SOTAmat** works without phone coverage or WiFi. On page 3 of a SOTA or
  POTA activation, press **SOTAmat Text** and copy the message shown by the
  phone app. Enter exactly 13 characters, including spaces. FT8 free text
  accepts A–Z, digits, spaces and `+ - . / ?`. OK keeps the text for this
  activation. Get a new message from the app if the spot frequency or mode
  changes.
- **FT8 Band** steps through the radio's FT8 presets, starting on 20 m.
  Hold it to step back. Choose a band your antenna can transmit on. The
  spot frequency is in the message and can be on a different band.
  Check the clock first, using GPS or Time Sync in the FT8 app if needed.
- Only **Send 3x** starts transmission. The radio switches to USB-D, sends
  the text in three 15-second FT8 slots at the TX power setting up to the
  digital power cap, then returns to the activation frequency and mode. **Stop** or
  leaving page 3 cancels the send and returns to the activation. The count
  shows transmissions. A monitoring station still has to hear the message
  for the spot to appear.
- In POTA the radio also spots by itself: when the activation starts, and
  after a QSY (1 kHz or more away, or another mode) once you have transmitted
  there and stayed a minute. Tuning around and listening doesn't spot. At most one automatic spot in 5 minutes; pota.app keeps
  only your latest spot, so the old frequency goes away. These QSY spots go
  to pota.app only: a DX cluster spot can't be withdrawn.
- Direct SOTAwatch spots are not available yet (they need an API client approved by
  SOTA): post an alert on SOTAwatch and call CQ in CW, RBNHole spots you from
  the Reverse Beacon Network.
- End (page 2), pressed twice, ends the activation. In POTA, if the
  activation was spotted from the radio, End also posts a QRT spot on
  pota.app (WiFi needed).

Bands screen: for each band the cluster spots of the last 30 minutes, the
Reverse Beacon Network skimmer spots of the last 15 and the skimmers that
heard you in the last 10 (with the best SNR); the activity as a bar and
HIGH / GOOD / FAIR / POOR, the best band marked.

- Test beacon sends `TEST DE <call> <call> <call>` once in CW on the band
  chosen (the highlighted row), so you can see who hears you there. The radio must
  be in CW or CW-R. It takes two presses, so that you listen before you
  transmit: a band's CW frequency is a calling frequency, and someone may be
  using it.
- The first press sends nothing. On the band the radio is on, the radio
  stays where you are; on another band it goes to that band's CW frequency
  (the one Use band tunes), in the CW or CW-R it was in. Listen there: the
  message box shows the band and the frequency, and "Press again to send"
  with the seconds left. In split it also shows the frequency the test
  sends on (TX: the other VFO, or the TX shift), where you are not
  listening.
- Press Test beacon again within 10 seconds to send the test there. The
  message box says the band and the frequency it sends on. After a test on
  another band the radio goes back to where it was before the first press,
  once the send is over and the radio receives again. The band you tested
  keeps that frequency, in CW, as after Use band. Your antenna must suit the
  band: the test transmits at the power set.
- No second press within the 10 seconds, or tuning, a band key or another
  mode in that time: nothing is sent, the radio stays where it is now, and
  the message box says so. Use band in that time sends nothing either, and
  the radio goes where Use band takes it. Choosing another band and pressing
  Test beacon in that time listens on that band instead, and the way back is
  still where the radio was before the first press.
- Press Test beacon while it sends to stop the test and go back. Tuning, a
  band key, another mode or Use band during the send also stops it, and the
  radio stays as you set it.
- The screen says why nothing is sent when: the test is on another band and
  the frequency, band or mode is locked; split or a TX shift would put the
  carrier off that band; the radio does not transmit there; the base sends
  no data ("no data from the base", see
  [No TX without data from the base](#no-tx-without-data-from-the-base)); it
  is already transmitting; or MSG > CW is sending or has a beacon on.
- Use band (or a press) tunes a typical activation frequency of the band,
  for the band plan's region (see [Band plan](#band-plan)). In CW or CW-R
  it is the band's CW frequency, and the radio stays in CW or CW-R; in any
  other mode it is the band's phone frequency, in its sideband (LSB below
  10 MHz, USB above and on 60 m).
- RBN is connected while the screen is open (the first minute fills the
  counts); it needs WiFi and the callsign. Not with a CB callsign: the RBN
  is an amateur network, and its state says "not with a CB call".
- The skimmer data comes from the Reverse Beacon Network
  (reversebeacon.net), thanks to its skimmer operators.

LOG tile. The page title is "<program> LOGBOOK <reference>" with a red TEST:
the page and its QRZ upload are experimental. It lists the QSOs of the
activation log (N, TIME, CALL, BAND, MODE, RST S / R). Buttons: Log QSO,
Upload QRZ, QRZ: <call>, Back.

- Upload QRZ (experimental) sends the whole activation log to your QRZ.com
  logbook. QSOs already there are counted, not sent again: "QRZ: 5 sent, 2
  already there". A QSO QRZ refuses (a call it does not take) does not stop
  the others: "QRZ: 5 sent, 2 already there, some refused", then "QRZ
  refused 1: <the reason QRZ gave>".
- QRZ: <call> (page LOGBOOK) shows the QRZ profile the upload goes to, and a
  press turns to the next one: "QRZ profile: <call>". The profiles, up to
  three callsigns each with a Logbook API key, are set on the Field Ops page
  of the web configurator, where the active one is chosen too. With one
  profile the key says "Only one QRZ profile"; with none, "No QRZ profile:
  add it on the web page, Field Ops".
- It needs your QRZ Logbook API key, pasted on the Field Ops page of the web
  configurator.
- Uploading to QRZ needs a QRZ.com Logbook API key, which QRZ.com only gives
  with a paid QRZ.com subscription (XML level or higher).
- Other messages: "Uploading the log to QRZ...", "No log to upload", "No QRZ profile:
  add it on the web page, Field Ops", or "QRZ: HTTP <code> after N sent" when the service itself failed.


Spot also posts the spot on the DX cluster (`POTA IT-0123 SSB`, `SOTA
I/LO-123 CW`), and so does Start in POTA, WWBOTA, HOTA and WWFF; the QSY
spots don't. With a CB callsign nothing is spotted, on the programmes'
sites or on the DX cluster ("No spot with a CB callsign: amateur programmes
only").

WWBOTA (World Wide Bunkers On The Air) and HOTA (History On The Air) work
like POTA, with their own tile.

- Update list downloads the bunkers (wwbota.org) and the HOTA references
  (cqhota.app) with the parks and summits. Lists that did not change since
  the last update are not downloaded again.
- The activation screen shows what a valid activation needs: `QSOs / 25` in
  WWBOTA (`/ 10` for the S5 and Z3 bunkers), `CALLS / 5` in HOTA (different
  calls, the same UTC day, within 500 m), `QSOs / 10` in POTA, `QSOs / 4` in
  SOTA.
- The log has `MY_SIG WWBOTA` or `MY_SIG HOTA` and `MY_SIG_INFO` with the
  reference.
- Spots: the same rules as POTA (Start, Spot, after a QSY, QRT at End).
  WWBOTA spots go to wwbota.org, no account needed. HOTA spots go to
  cqhota.app with your own key: on cqhota.app, My account > Integration API
  key, then paste it in the web configurator's Field Ops page. Without the
  key HOTA spots go to the DX cluster only, and the message says so.

WWFF (World Wide Flora and Fauna) has its own tile too, the blue leaf.

- Update list downloads the WWFF directory (wwff.co) with the other lists;
  the list heading says AREA. A reference is `DLFF-0123`, `ONFF-0456` and
  the like.
- A valid activation needs 44 QSOs: the activation screen counts `QSOs / 44`.
- The log has `MY_SIG WWFF` and `MY_SIG_INFO` with the reference; a park
  to park QSO logs the other reference as `SIG WWFF`, `SIG_INFO`.
- Spots go to the WWFF Spotline (spots.wwff.co) with your own API key,
  asked to the Spotline team, pasted in the web configurator's Field Ops
  page. Without the key WWFF spots go to the DX cluster only, and the
  message says so.

TOTA (Towers On The Air), WCA (World Castles Award) and MOTA (Mills On The
Air) have their own tiles: the orange lookout tower, the grey castle and the
teal windmill.

- Update list downloads their lists with the others: the towers from the
  TOTA site (wwtota.com, its tower list), the castles from the WCA list as
  ON4VT keeps it with positions, the mills from GMA (gma.rocks). The list
  headings say TOWER, CASTLE and MILL.
- A tower is `OKR-0150`, `DLR-0163` or `ONR-0323`, a castle `ON-00001`,
  `DL-01156` or `I-14619`, a mill `X42018`.
- Most castles have no position in the list: those of Belgium, Germany,
  England, the Czech Republic and Sweden have one, those of Italy, France
  and Spain don't. A castle with no position is not among the nearest:
  Ref... (page 2) takes any castle by its number, `DL-1156` as `DL-01156`. A
  number the list doesn't have yet (new castles are activated before the
  list has them) is taken as it is: "not in the castle list, taken as it
  is".
- The activation screen counts what a valid activation needs: `QSOs / 13`
  in TOTA (13 on HF; on VHF 3 are enough, which the count doesn't tell
  apart), `QSOs / 50` in WCA, `CALLS / 4` in MOTA (four different stations;
  33 QSOs when the radio runs on mains or car power). Operate within 200 m
  of the tower, within 1 km of the castle, within 1 km of the mill and in
  sight of it.
- The log has `MY_SIG TOTA`, `MY_SIG WCA` or `MY_SIG MOTA` and `MY_SIG_INFO`
  with the reference. A QSO with another tower, castle or mill (its
  reference typed after the call) logs theirs as `SIG` and `SIG_INFO`, and
  the log shows T2T, C2C or M2M. During a WCA activation a castle sent
  without its zeros (`DL-1156`) is logged as `DL-01156` when the list has
  that castle and no such park.
- Spots go to the DX cluster only, as in SOTA: none of the three has a spot
  service open to the radio. Spot posts `TOTA OKR-0150 SSB`, `WCA DL-01156
  CW` or `MOTA X42018 SSB`. Nothing is spotted by itself: not at the start,
  not after a QSY, no QRT at End. The TOTA Cluster on wwtota.com takes spots
  from its own app and site only, and passes them on to the DX cluster in
  the same form.
- The logs go to wwtota.com (Upload, once registered), to the WCA by email
  (wcalog@qth.cz) and to GMA (ADIF upload) for MOTA. Download them from the
  web configurator's Field Ops page.

LH, the lighthouses, has its own tile too, the red and white lighthouse.
"LH" is what lighthouse activators write on the DX cluster ("LH BEL 002").
The references are the lighthouses' ARLHS numbers, the World List of Lights
of the Amateur Radio Lighthouse Society.

- Update list downloads GMA's lighthouse list (gma.rocks) with the others;
  the list heading says LIGHT. A lighthouse is `BEL 002`, with a space, as
  the list writes it (`USA 1286` and `AUS 079H` have four digits or a
  letter). Ref... also takes `BEL-002`, `BEL002`, `bel 2` or `ARLHS BEL 002`.
  Belgium's lighthouses and lightships (the BLHA's 18 among them) are all
  in the list.
- A valid activation for GMA's Lighthouse Award: 4 different stations,
  operating portable (50 QSOs when you work from the lighthouse on its
  power), within 1000 m of the light and in sight of it. The activation
  screen counts `CALLS / 4`.
- The log has `MY_SIG ARLHS` and `MY_SIG_INFO BEL 002`. A QSO with another
  lighthouse logs theirs as `SIG ARLHS` (the log shows L2L): type it after
  the call as `LH BEL 002` or `BEL-002`, which always work, or as `BEL 002`
  when the list has it (during a lighthouse activation also `BEL002`, and
  `BEL 007` for a number that can be no report).
- Spot posts `LH ARLHS BEL 002 SSB` on the DX cluster: LH for the people
  who look for lighthouses, ARLHS just before the number so Spothole picks
  up the reference. There is no lighthouse spot service open to the radio.
- The log goes to GMA (ADIF upload, the reference typed in the upload
  form), where it counts for the Lighthouse Award and, for the Belgian
  lights, the BLHA.

Tiles (Tiles on the Air, tilesontheair.com, worldwide) has its own tile too,
a lime map with a pin. A tile is a 6-character locator square, 2.5' of
latitude by 5' of longitude (about 5 x 7 km): `JO20ab`. Tiles counts one
activation per tile and UTC day.

![Tiles, before the activation](screenshots/field_tiles.png)

- There is no list to update: the reference is the tile you are in, from
  the GPS or from a 6-character QTH locator ("here (GPS)", "here
  (locator)"), with the eight around it and how far it is to their nearest
  edge. The tile follows you as you move, until you choose another one or
  start. A 4-character QTH locator tells no tile: Ref... (page 2) types
  yours, and takes any tile (`JO20ab`, `jo20AB`).
- One QSO is a valid activation: the screen counts `QSOs / 1`. Every mode
  counts; Tiles' rules want each QSO made by you, no automated ones. An
  activation that runs past 00:00 UTC is two for Tiles: its upload splits
  the log by day.
- The log has the tile in `MY_GRIDSQUARE`, where Tiles reads it, and in
  `MY_SIG TILES` / `MY_SIG_INFO`. A QSO with another Tiles activator: type
  their tile after the call. It is logged as their `GRIDSQUARE` and `SIG
  TILES`, and the log shows T3, Tiles' tile to tile. In the other
  programmes a locator typed after the call is only their `GRIDSQUARE`.
- Spot posts `TILES JO20ab SSB` on the DX cluster. Tiles' own spots (its
  site and apps) need an account key and are not sent from the radio.
- The log goes to tilesontheair.com (the activation form; the ADIF is
  required from 30 QSOs). Download it from the web configurator's Field Ops
  page.

LLOTA (Lakes and Lagoons On The Air, llota.app; Lagos y Lagunas On The Air)
has its own tile too, a light blue lake with reeds.

- Update list downloads llota.app's list of lakes and lagoons with the
  others (some 9,200, each with its position); the list heading says LAKE.
  A lake is `LLPL-0001`: LL, the country's two letters and the number
  (Ireland's have five digits, `LLIE-10001`).
- A valid activation: 10 QSOs, within 200 m of the water's edge. The
  activation screen counts `QSOs / 10`.
- The log has `MY_SIG LLOTA` and `MY_SIG_INFO LLPL-0001`, where llota.app
  finds the lake when you upload it. A QSO with another lake (its
  reference typed after the call) logs theirs as `SIG LLOTA` and
  `SIG_INFO`, and the log shows LL2LL.
- Spot posts `LLOTA LLPL-0001 SSB` on the DX cluster. Nothing is spotted by
  itself. llota.app takes spots only from an activator logged in on the
  site, so the radio cannot post there: spot yourself on llota.app as well
  if you want its hunters to see you there.
- The other way round, the radio reads llota.app's spots once a minute and
  shows them with the DX cluster's (DX Cluster app, the waterfall), as
  `LLOTA LLPL-0123 SSB`.
- The log goes to llota.app (your profile, ADIF upload, within 30 days of
  the activation). Download it from the web configurator's Field Ops page.

GMA (Global Mountain Activity, gma.rocks) has its own tile too, next to SOTA:
two mountains with a mast.

- Update list downloads GMA's mountains (gma.rocks) with the other lists,
  some 35,000; the list heading says PEAK. A mountain is `DA/NI-001`, or
  `CEM-001` in Chile.
- They are the mountains SOTA does not have. A SOTA summit counts for GMA
  too, by its SOTA reference, and is not in this list: activate it with the
  SOTA tile, and upload the same log to GMA as well.
- A valid activation: QSOs with 4 different stations, portable, with no
  part of the station connected to a vehicle and no mains or generator
  power. QSOs through repeaters and with others on the same summit don't
  count. The activation screen counts `CALLS / 4`; it can't tell those apart.
- The log has `MY_SIG GMA` and `MY_SIG_INFO DA/NI-001`. A QSO with another
  GMA mountain (its reference typed after the call) logs theirs as `SIG GMA`
  and `SIG_INFO`, and the log shows S2S. Most GMA references look like a
  SOTA summit's: the radio knows them by the list, so without the list it
  takes `DA/NI-001` for a SOTA summit.
- Spot posts `GMA DA/NI-001 SSB` on the DX cluster. If you enable
  [GMA live logging](#gma-live-logging), GMA can also show the QSOs on
  its spotting services.
- To upload by hand, download the ADIF log from the web configurator's
  Field Ops page and type the reference in GMA's upload form.

XOTA has its own tile too, a concrete bunker with a pennant: a list of
places of your own (bunkers, ruins, remains, abandoned places, spots you
found) that no programme lists. Nobody else knows these references, so the
radio never spots them.

- The list is `/mnt/field/xota.tsv`, made on a PC and copied to the radio by
  hand (SFTP); Update list leaves it alone, and a new copy is read the next
  time the XOTA screen looks for the nearest. One place a line, five fields
  apart by a tab each: `X`, the reference, the name, the latitude and the
  longitude in decimal degrees, as in
  `X<tab>XOTA-W13ZWYH<tab>Bunker: casemate<tab>50.84670<tab>4.35250`. A reference is
  `XOTA-` and 2 to 10 capital letters and digits; taken from the map data's
  own number for the place, two radios with the same list number it alike.
  Without the file the screen says "XOTA is your own list: copy your
  xota.tsv to /mnt/field".
- The list shows the references without `XOTA-` (13 characters do not fit
  its column; the title says XOTA). The CQ text and the log have the whole
  reference.
- One QSO is a valid activation: the activation screen counts `QSOs / 1`.
- The log has `MY_SIG XOTA` and `MY_SIG_INFO XOTA-W13ZWYH`. A QSO with
  another XOTA place (its reference typed after the call) logs theirs as
  `SIG XOTA` and `SIG_INFO`, and the log shows X2X.
- Spot posts nothing: "XOTA is a list of your own: no spot". Nothing is
  spotted by itself either.

NOTA, the tile after LOG (a radar with the programmes' colours around you),
is no programme of its own: the nearest places of every list at once,
SOTA, GMA, POTA, WWBOTA, HOTA, WWFF, TOTA, WCA, MOTA, LH, LLOTA and XOTA, nearest
first, to find what is near wherever you are.

- Each row has its programme before its name (`POTA Forest park`); the
  panel on the left shows the row the MFK is on, its reference in its
  programme's colour. On the map (see above) they are all there.
- A press opens the row in its own programme, with that programme's rules,
  spots and log: the screen becomes that programme's, the row its
  reference. Start activates the row the MFK is on there at once. Ref...
  takes any reference and opens its programme too.
- Spot on the NOTA screen posts nothing ("NOTA: press the row to open it
  in its programme first"). Without a position (GPS, phone or locator)
  there is no row, and Start says "NOTA: no reference near yet".

### Bands

The band overview of Field Ops as an app of its own, in the look of the other
apps: APP (page 3) > Bands, or a long-press action. For what the sun is doing
to the bands, and the beacons heard here, see [Propagation](#propagation).


- Each band shows its activity bar and word, the cluster / RBN spot counts
  and who heard you (skimmers, best SNR); the best band has a thin frame.
  The band chosen is the filled row: the MFK moves it, and Test beacon and
  Use band take it.
- MFK to choose, a press (or Use band) tunes a typical frequency of the band
  (CW in CW or CW-R, which stays, else phone in the band's sideband; for the band plan's region, see
  [Band plan](#band-plan)).
- Test beacon takes two presses, as in [Field Ops](#field-ops-sota--pota): the
  first takes the radio to the band chosen to listen and sends nothing, the
  second within 10 seconds sends `TEST DE <call>` in CW there, and then the
  radio goes back to where it was. ESC closes. A test that is still sending
  carries on and comes back by itself; one waiting for its second press keeps
  its 10 seconds, then sends nothing, and the radio stays where it is.
- The numbers are the same as in Field Ops.

### Propagation

APP > Propagation (APP 4:8, or a long-press action): how the bands are doing,
on a map of the world with your QTH in the middle, night shaded and the grey
line (dawn and dusk, when 80 and 40 m reach furthest) lit. Two views, the
second button changes between them; ESC closes, and the radio goes back to
the frequency and mode it had. The bands the beacons were listened to on
keep their own frequency and mode: the 20 m key goes where it went before.

**Conditions**: N0NBH's solar data and band forecast from
[hamqsl.com](https://www.hamqsl.com/solar.html), fetched (WiFi or Ethernet)
when the app opens and every hour while it stays open, never otherwise; once
an hour at most (**Refresh**: if the last one is 5 minutes old). They are
kept in `/mnt/conditions.txt`, so the last ones show without a network too
(the header says how old they are).

- SFI (solar flux) and sunspots: higher opens the higher bands (15, 12 and
  10 m). A index and K index: geomagnetic unrest, the K of the last three
  hours in words (quiet, unsettled, active, storm); at 4 and up, noise rises
  and paths over the poles fade. X-ray: solar flares (an M or X flare can
  black out the bands on the day side for an hour). Noise: the S-meter level
  expected from space weather. 6m Es: sporadic E over North America.
- The forecast by band group, Good, Fair or Poor, by day and by night; the
  column of the time it is at your QTH is marked.
- The bottom line says what to try now: the best group for day or night here
  (the higher band of a tie by day, the lower by night), the K index, and
  when you are in the grey line.
- The map marks the point the sun is overhead.

**Beacons**: the 18 beacons of the
[NCDXF/IARU International Beacon Project](https://www.ncdxf.org/beacon/)
take turns on 14.100, 18.110, 21.150, 24.930 and 28.200 MHz, 10 s each, a
round of all 18 every 3 minutes. Each sends its call in CW at 100 W, then
four 1 s dashes at 100, 10, 1 and 0.1 W. The schedule is fixed by the clock,
so the radio knows who is calling; it listens in CW and scores each 10 s
slot from the S-meter: its loud readings over the band's noise. Nothing is
sent.

- The table: the 18 beacons by 5 bands. A filled cell was heard in the last
  15 minutes (green 20 dB and more over the noise, amber 10, the accent
  colour under that); a dark one was listened to and not heard; a faint one
  not yet listened to. The beacon on the air now is framed.
- The map: the same for the band the radio is on, a line to the beacon on the
  air now, and the beacon chosen with the MFK named. The bottom line has the
  chosen one: where it is, how far, and where it was heard, with the lowest
  dash that SNR still carries (+26 dB: heard down to 1 W).
- **Sweep** (the default) stays a whole round on each band in turn: every
  beacon on every band in 15 minutes. The button changes it to **Band**
  (stays on one band; the **Band** button steps through them) and **Follow**
  (goes with the chosen beacon from band to band: when it is not on the air,
  the radio waits on the last band). A press of the MFK follows the beacon it
  is on.
- The clock has to be right to the second: with no NTP time (WiFi) or GPS,
  the header shows *clock?* and the names may be one slot off.
- Some beacons are off the air for a while: a beacon never heard on any band
  may be one of those (ncdxf.org has their status).
- What was heard stays while the radio is on, from one opening of the app to
  the next. Retuning by hand drops the slot, the next round takes the band
  back (in Band too); Sweep, Band, Follow or an MFK press takes it back at
  once. A TX drops the slot as well, and so do a switch to Conditions and
  closing the app. Nothing retunes while the radio transmits: the next band,
  or the beacon frequency taken back, waits for receive.
- While the Beacons view is open the radio sits on a beacon frequency in CW.
  The band plans keep 500 Hz either side of it for the beacons: a paddle, a
  CW macro from a logger or PTT would send right on top of them.

### Birdie Cal

Birdies are steady carriers the radio makes inside itself (clock harmonics, the
receiver's own spurs): thin lines on the waterfall that never move with the band.
APP > Birdie Cal finds them. Disconnect the antenna, press **Start**: the scan
steps the receiver across every active band, a spectrum width at a time, and
keeps every narrow carrier that stays put between two looks: a few minutes,
every band the radio transmits on (a transverter's too; not the receive-only
bands). **Stop** ends it early; what
was found so far is kept. **Clear**
forgets them. The list is `/mnt/birdies.txt`, one frequency a line. It holds
2048; a scan that finds more says so at the end ("List full at 2048: ... more not
kept"), which with the antenna still connected means stations: take it off,
**Clear** and scan again.

What is done with them is Settings > Display > MAIN SCREEN > **Birdies** (also
the **Marks** button here and the web Display page): *Marks* draws a short red
tick at each one at the top of the waterfall; *Marks + notch* also puts the DNF
notch on a birdie that falls inside the passband in USB, LSB and the digital
modes, and takes it off again when you tune away (a notch you set yourself is
left alone). The receiver's own centre spike, which moves with the VFO, is not a
birdie and is not kept.

### GPS / Clock

In **APP (page 3) > GPS / Clock**, use the list at the bottom of the Clock
view to choose **USB**, **Network** or **Bluetooth**. Turn the MFK to
move between lists, press to open one, turn to a choice and press again
to select it. Only one receiver supplies the position at a time. Changing
the source drops the previous position. The locator, the band plan and
the green arrow all use the same fix.

- **USB** is selected at every start. Plug the GPS into HOST. Leave the speed
  at **Baud: Auto** for gpsd to find it as before. For a fast receiver such as
  a UM980, choose the baud rate its serial port already uses, up to 921600.
  Set the speed on the receiver separately.
  The X6200 still leaves the WR12 (0483:5740) alone.
- **Network** takes the phone's **position only**. Start an app that serves
  NMEA over TCP (GGA or RMC) and join the phone's WiFi hotspot on the radio.
  The radio connects to the default gateway, the phone on its hotspot.
  No internet is needed. Match the app's port in **Settings > General >
  NETWORK GPS** (default 50000). Its **GPS from network** switch selects
  Network here too. Switching it off returns to USB. The radio ignores NMEA
  time from the phone. The [Browser panel](#browser-panel)'s GPS button is
  separate.
- **Bluetooth** reads NMEA from a Bluetooth Classic serial GPS (SPP).
  Pair it first in **Settings > Bluetooth > Scan**. In GPS / Clock choose
  Bluetooth, then pick the paired receiver by name and the last part of its
  address. Leave Channel at 1 unless the GPS uses another RFCOMM channel.
  The radio reconnects if the link drops. A valid RMC with a date, time and
  checksum can supply time through gpsd. GGA alone gives position only.

After a restart the radio is back on USB with automatic speed detection.
Network and Bluetooth GPS are off and the TCP port is back to 50000.

With a fix the page shows the grid and coordinates. When available it shows
the fix type, satellites used (used/visible for USB) and HDOP. A lower HDOP
means better satellite geometry. HDOP has no units. A bad sentence
does not update the position or clock. FT8 Time Sync remains available when
nothing else keeps the clock.

The clock uses F4OLI's two views from OlivLoze's fork, merged with FT8's
Auto Sync. View switches between Clock and Station. Listen goes to Station.
In Station view the MFK steps the stations both ways. The Station button
steps to the next station in either view.

- Clock: the time in UTC, large, and the date; under it, in a framed box, what
  keeps the clock now ("NTP (WiFi)" with ntpd's estimate of its error, "GPS",
  "RWM 9996 set +0.031 s at 11:12, FT8 only past 0.5 s", "FT8", "Time Sync",
  "phone", or "Clock chip: not set since the start"); the GPS (fix,
  satellites, grid) and what FT8 says of the clock ("ahead 0.32 s, 7
  stations", "on time", "the stations disagree", "learning in FT8: 3 min"). On
  the right, the sources in their order (below), the one that keeps the clock
  green with KEEPS IT, the others "ready" (nothing above keeps the clock: they
  may set it), "waits" (they measure, they may not set it), "off" (FT8 with
  Auto Sync off) or "-" (absent).
- Station: the station listened to, a chip LISTENING or WAITS FOR :10 (a
  minute it sends no marker in), and what keeps the clock. The minute on a
  dial: the marker at the top, the second hand, 15 and 45, and the next
  marker's countdown. The marker tone's level (dB over the noise, five times a
  second), the last four markers heard (their time, how far the clock is off,
  their level, "agree" when one is within 30 ms of the one before: a result;
  while NTP or the GPS keeps the clock, "delay 0.031 s": what the radio learns,
  the clock being right), and the hour as a bar, the minutes with a marker
  green, now marked. With WWV also what its time code says ("Time code:
  29/12/2026 09:31, one more to agree", then "agrees").

| Button | |
|---|---|
| View: Clock / Station | the clock and its sources, or the time station |
| Station | RWM 4996, 9996 (the first), 14996 kHz; BPM 5000, 10000, 15000 kHz; WWV 2500, 5000, 10000, 15000, 20000 kHz; WWVH 5000, 10000, 15000 kHz. On an X6200 with a compatible base, also FM RDS when tuned to broadcast WFM |
| Listen | Tunes an HF station in USB and listens for its minute marker. FM RDS stays on the tuned station. Stop listening ends the check. Closing the page restores the original frequency and mode after HF listening |
| Set time with RDS (X6200) | On the Clock view, searches broadcast FM for the strongest station sending clock time. Stop search cancels it |
| Set from FT8 | the clock moved by what FT8 says (its word of the last 10 minutes, the clock not moved since), as Time Sync by hand |
| Auto Sync | On: in FT8 and FT4 the clock follows the decodes (see [FT8 and FT4](#ft8-and-ft4)). Off by default |

Which source moves the clock, one rule for all, first to last:

1. The radio asks ntpd which source it follows. It shows NTP for an
   internet server and GPS when ntpd uses the USB or Bluetooth GPS for time.
   A position fix alone leaves the clock available for other sources. While ntpd keeps
   the clock, the others only measure and learn what a right clock reads.
2. While Listen is on, an HF time station moves the clock to the
   millisecond. WWV also sets the date. On the X6200, FM RDS can set the
   date and time at the same priority.
   After it FT8 moves the clock only when its word is 0.5 s or
   more off, however long since: the FT8 stations' own clocks and the receive
   path move FT8's word by a tenth of a second, a station does not; half a
   second is the crystal's drift over days away from the station, and the
   radio then says so ("the clock drifted ... since the time station: listen
   to a station again").
3. FT8 and FT4, with Auto Sync on.
4. By hand: FT8's Time Sync, pressed as a slot starts, Set from FT8, or the
   phone's clock (the [Browser panel](#browser-panel)'s GPS button).

Every move goes into the clock chip too. Two minutes after a start with
neither NTP nor GPS time, if nothing set the clock, the radio says so ("Clock
not set since the start").

#### From a time station

A time station sends a marker on each minute; heard, the radio knows when
the minute starts to a few milliseconds. The clock must already be within 30
s (the clock chip keeps it so): which minute it is, is the clock's own. WWV
says that too, so with it a clock that is hours or years off is set as well.

- RWM (Moscow, 4996, 9996 and 14996 kHz): keys its carrier 500 ms on the
  minute in the minutes :10 to :29 and :40 to :59; in the others there is
  none, and the row says until when. Its 100 ms second pulses are told apart.
  Heard across Europe.
- BPM (China, 5, 10 and 15 MHz): a 1000 Hz tone 300 ms on each minute, sent
  20 ms early (the radio takes it off). UTC from :00 to :09, :15 to :24, :30
  to :39 and :45 to :54; UT1 (up to 0.9 s off UTC) from :25 to :29 and :55 to
  :59, and its carrier alone at :10-:14 and :40-:44: those minutes' markers
  are left out. From Europe at times on 10 and 15 MHz.
- WWV (Colorado, 2.5 to 20 MHz): a 1000 Hz tone 800 ms on each minute (1500
  Hz at the hour, not taken). WWVH (Hawaii, on WWV's frequencies) sends 1200
  Hz: each is listened to on its own tone, the other one not heard.
- WWV's time code: the date and the time in UTC, a bit a second on a 100 Hz
  tone under its voice and tones, a whole minute for one reading. For it the
  dial goes 500 Hz below WWV: the steady 500 Hz tone you hear is its carrier.
  NR, NB and the notch are off while the page listens (the auto notch would
  take the carrier out), and come back after.

Two markers 1 to 5 minutes apart that agree within 30 ms move the clock
("Clock moved +0.031 s by RWM 9996"); within 20 ms it is right and left
alone. While NTP or the GPS keeps the clock, a station heard teaches the
delay from the station to the measure instead (the receive path, the
distance), kept in `/mnt/clock_sync.conf` with FT8's learned DT; listen to
one once at home to calibrate. CHU (Ottawa) shut down for good on 22 June
2026 (#261). DCF77, MSF and TDF (#275) send below the
radio's HF range; EBC and IAM are not done yet.

WWV's time code goes by the same rule. Two minutes of it, each with its marker,
that say the same of the clock set the date and the time, the seconds on WWV's
own ("Clock set by WWV 10000, 29/12/2026 09:33 UTC"). That takes two to three
minutes of a clear signal; one minute, or two that disagree, change nothing.
While the code says another minute than the clock, markers alone don't move it;
a minute whose code can't be read ("Time code: not read yet") still has its
marker. WWVH sends the same code, not read yet. With Listen off, as it is at
every start and when the page closes, no station moves the clock.

#### From an FM station (X6200 only)

Open **APP > GPS / Clock** and press **Set time with RDS** beside the
clock. You can start on any frequency and in any mode. With the MFK,
turn one step left from the GPS source list and press. The button is
always there on the X6200. The search needs a base that supplies RDS
reports. A radio on 1.2.4-rfg10 reports that RDS is unavailable.

The radio measures the signal in WFM every 100 kHz from 88.0 through
107.9 MHz. The airband begins at 108 MHz. It checks the strongest
frequencies first, skipping those without RDS groups after two seconds.
A station that sends a name may never send the time. The radio allows
up to 65 seconds for a clock report on each frequency with RDS groups,
so the search can take several minutes. **Stop search** or a search
that finds no clock time restores the original frequency and mode at once.

The radio stays on the strongest station that supplies a clock report.
Station view shows the frequency, programme name when available, RDS
groups and clock times received. Leave the page open in either view.
Two different UTC minutes must agree by the same rule as WWV. The radio
adds the elapsed milliseconds to the broadcast UTC minute and reports,
for example, “Clock set by FM RDS Klara”. Without a name it uses the
frequency. GPS and NTP keep priority. Leaving the page restores the
frequency and mode you started with.

To check a particular station yourself, tune it in broadcast **WFM**
before opening **GPS / Clock**. When **Station** shows **FM RDS**,
press **Listen**. The radio stays on that frequency.

Retuning or a change of station starts the check over. **Stop listening**
or leaving the page ends it. Even two consistent broadcasts can carry a
wrong time if the station's own clock is wrong.

### Channels

Open **APP (page 2) > Channels**, use the long-press action APP Channels
or press V/M on the hand mic. The title shows the active list. Your existing
`/mnt/channels.json` starts as **Default**.

**Hold F1 (Lists)** in Channels to choose the active list. Turn the MFK to
a name and press it. The star marks the current list. Back returns without
changing it. With more than 100 lists, use Prev page and Next page. The
radio remembers your choice after power-off. Add, Delete, Edit and Drag
work on this list alone. The hand mic's channel keys and the Scanner
with **Source** set to **Channels** step through the same list.

On the web configurator's **Memories** page, use **New list** and give it
a unique name of up to 31 printable ASCII characters. Make as many lists
as fit on the SD card, each with up to 100 channels. Choose a list to edit
or rename it. Choosing it here leaves the radio's active list unchanged.
To delete the active list, first choose another on the radio and reload
the page.

**Export JSON** downloads one list in the existing `channels.json` format.
**Import JSON** replaces the channels in the selected list with those in
one JSON file (up to 1 MiB). The list keeps its name. To keep your current
channels, create a new list first and import into that. The Backup page
covers the original `channels.json` only. Export additional lists separately.

The name beside the main frequency appears when the frequency, mode, AGC,
PRE and ATT match a saved channel. Tune away or change any of those settings
and the name disappears. If several channels match, the first in the list wins.

Turn on **Settings > Display > MAIN SCREEN > Memory channels** to see
channel names at their frequencies on the waterfall and spectrum. Where
names would overlap, a short line still marks the frequency. This switch
starts off and has no effect on the name beside the main frequency.

- The CHANNELS window has a row for each channel: the name on the left, the
  frequency and the mode on the right. A channel with no name shows as
  "CHANNEL n".
- The MFK moves along the list; a press tunes the channel (frequency, mode,
  AGC, PRE, ATT) and closes the window, LOCK on or not (LOCK stays on). Not
  while an app holds the frequency or the mode (FT8, WSPR, SSTV on the
  air...): "Channel not tuned" says which, and the window stays. Up to
  v0.3.11 LOCK refused it too ("dial locked", issue #111).
- A channel can name an app that opens with it (from v0.3.14; issue #346):
  RTTY, WeFax, NAVTEX or SSTV, the apps a broadcast is listened to in. The
  row shows it after the name, in the accent colour (RTTY, WEFAX, NAVTEX,
  SSTV). A press on such a channel opens the app first and then tunes the
  channel in it (frequency, mode, AGC, PRE, ATT), so the app is on the
  channel and not where it was last used. Closing the app brings the radio
  back to where it was before the recall, as for an app opened by hand, and
  the app remembers the channel's frequency as its last. The app is set
  with Edit held (it goes through none, RTTY, WEFAX, NAVTEX, SSTV; saved at
  once) or with Opens on the Memories page. The channels a new radio starts
  with whose names begin with RTTY, WEFAX or NAVTEX have theirs; a list from
  before v0.3.14 is left as it is, its channels only tune until you give
  them an app. The hand mic's UP and DOWN and the Scanner never open an app:
  they tune. A channel with no app is recalled as before.
- Close closes it. Add stores the current VFO (frequency, mode, AGC, PRE, ATT)
  as a new channel at the end of the list, with no app. Delete removes the
  channel under the cursor. Edit renames it (the keyboard opens, "Channel
  name"); held, it sets the app.
- Drag picks the channel up and the button becomes Drop: the MFK carries the
  channel up and down, Drop saves the new order.
- Hand mic: V/M opens the window (not over WeFax, NavTex, SSTV, JS8, PSK,
  Olivia or JTTY); UP and DOWN (the H-22's arrow keys) tune the channel
  before or after the last one tuned and show its name for a moment, without
  opening the window. With an app holding the frequency or the mode they do
  not tune either; LOCK lets them through.
- Changes to the active list on the Memories page show on the radio
  within a few seconds, unless the Channels window is open. Add, Delete,
  Edit and Drop save the copy in the window, overwriting any edits made
  on the web since you opened it. Reopen Channels after a web edit. A
  change the radio saves while the page is writing its own is kept: the page
  makes its change again on the radio's list. The page lists them all, on
  any frequency: an entry of `channels.json` that the radio leaves out (a
  field missing or of the wrong kind, an unknown mode or AGC) is left out
  there too, alone. A change made on the page (add, save, delete, up, down)
  leaves every other entry of the file as it was, one the page does not list
  too (the radio drops that one at its next change of the list). A file the
  radio cannot read either is left alone, and so is one with a number too
  big to write back (1e400): the page says so and changes nothing. Up to
  v0.3.8 one channel above 56 MHz (an X6200's on FM broadcast or the
  airband, the WR12's, a transverter's) left the page's list empty, and an
  Add there then replaced all the channels with the new one.
- A Save, Delete, Up or Down on the page names the channel as the page shows
  it. When the list changed meanwhile (a channel deleted or moved on the
  radio or in another tab) it changes nothing: the page says so and shows
  the radio's list, what was typed kept for another Save. Up to v0.3.8 it
  hit the channel that had taken that place: a Save wrote over another
  channel, a Delete took another one.
- The page's own changes go to the radio one at a time. One clicked while
  another is still on its way goes out after its answer, to the channel
  where that answer shows it: Up twice moves a channel two places, a Save
  then an Up or a Delete before the answer moves or deletes the channel as
  saved. One on a channel that is no longer in the list (Delete, then Up on
  it) changes nothing, and the page says so. Up to v0.3.8 a second Up
  before the first answer undid the first.
- A channel saved on the Memories page, and a MEM slot there, takes the
  frequencies the radio tunes: 0.1-55 MHz, and 70-500 MHz for a
  transverter, on the X6100; 0.1-1000 MHz on the X6200 (FM broadcast, the
  airband, the WR12, transverters). Whether the transverter or the WR12 is
  on does not matter: while it is off, the radio tunes such a channel or
  slot to the nearest frequency it can. Up to v0.3.8 both took 0.1-56 MHz
  only, so a MEM slot saved on an X6200's FM broadcast or airband could not
  be saved on the page.
- A Save on the page changes in the channel what was changed there: a name
  or a frequency left as the page shows it stays as the file has it, also
  one the page would not take (a name outside printable ASCII or over 31
  bytes, which the page shows cut to the radio's 31, a frequency outside
  those ranges or with a fraction of a hertz), and so do the entry's other
  keys. A changed name or frequency has to fit. Undo of a delete puts the
  entry back as the file had it, at its place.
- In `channels.json` the app is the entry's `"app"` (`"RTTY"`, `"WEFAX"`,
  `"NAVTEX"` or `"SSTV"`), the one key that may be missing: no key, no app.
  An `"app"` that is not a text of 1 to 11 bytes is read as no app and the
  channel kept; a word this version does not know is kept in the file,
  shown on the page as "not in this version", and opens nothing. A version
  before v0.3.14 reads a file with the key as any other and its channels
  only tune; a change made in that version's CHANNELS window (Add, Delete,
  Edit, Drop) writes the list without the key, so the apps are gone after
  it, while that version's Memories page keeps the key. After a Rollback,
  set them again once back on the newer version.
- A channel whose name starts with WEFAX also shows in the WeFax app's Freq.
  list ([SSTV, WeFax and NavTex](#sstv-wefax-and-navtex)). Its frequency is
  the dial, 1.5 kHz below the fax station's: 7793.5 kHz for a station on
  7795.0 kHz.
- The first list has NAVTEX MF and HF, SHANNON VOLMET, the DWD RTTY stations
  and the DWD and GYA WeFax stations.

### SWL list

Open **APP > SWL list** on the X6100 or X6200 to see which stations EiBi
schedules for the current UTC minute. The list shows frequencies the radio
can receive, in frequency order, with station names and UTC times. The
highlight starts near the dial. A scheduled station may be silent.

Turn the MFK to scroll or use **Page up** and **Page down**. Press the MFK
or **Tune** to tune the highlighted frequency. You can also tap a row.
**Auto-tune** (F2) makes the dial follow the highlight as you scroll. It
starts off each time you open the list. ESC leaves the radio on the last
frequency you tuned.

The list refreshes each minute. It uses the same timetable as the blue BC
name and the nearby SWL panel. Update it in **Settings > Info > Broadcast
list > Update**.

### Scanner

APP > Scanner (APP 4:8, or a long-press action): through a list of
frequencies, a short look at each, a stop on one where something is on the
air, and on again when it has been quiet for the hang time, as a scanner
does. The speaker is quiet while it looks, so there is no burst of noise at
every step. Receive only; ESC closes, and the radio goes back to the
frequency and mode it had. The other bands it tuned to keep their own
frequency and mode: a band key goes where it went before the scan.

| Button | What |
|---|---|
| Source | the list: **Channels** (the active list in [Channels](#channels), using each channel's mode and leaving AGC, PRE and ATT alone), **Airband** (118 to 137 MHz, AM, 25 kHz steps; the X6200), **HF Air** (the [HF Air Band](#hf-air-band) app's frequencies of the area it shows, USB), **CB** (the channels of the plan the [CB](#cb) app shows, in its mode), **Segment** (the band plan segment the dial is in, in 3 kHz steps in SSB, 500 Hz in CW, 5 kHz in AM) |
| Start / Pause / Resume | from the channel the dial is on, else the top |
| Skip | on to the next one, from a stop or a pause |
| Lock out | leaves the one it is on out until the list changes (a carrier that is always there) |
| Stop at | **Auto**, S3, S5, S7, S9: what counts as busy |
| Speed | Fast, Normal, Slow: 120, 250, 500 ms a frequency (Slow for a radio whose S-meter is slow to follow). The first S-meter reading after each step is left out (it may still be of the frequency before), so Fast takes 150 to 200 ms |
| Hang | 2, 5 or 10 s of quiet before it goes on |
| Clear | the levels learnt, the lockouts and the list of what was heard |

- Auto stops 10 dB over what each frequency reads when quiet. It learns that
  as it goes: the first visit of a frequency only learns it (unless enough
  of the others are known), then it follows the quieter readings and lets up
  a little each visit, so a band that gets noisier does not stop it
  everywhere. A frequency that is busy all the time when the scan first gets
  there is taken for quiet: Clear, or a fixed Stop at, catches it.
- The right side lists what it stopped on, the latest first: the time, the
  frequency, the channel name, the strongest level and how long it was busy.
  Left running for an evening on the airband or the CB channels, it shows
  what was active and when.
- Turning the main knob pauses the scan where you tuned; Resume (or Skip)
  goes on. While paused or stopped, the MFK steps through the list by hand.
- Keying (the mic's PTT, TCI, a remote session) holds the scan on the
  frequency it is on, as busy, and the hang time counts from the end of the
  over, so a reply is heard there. Nothing retunes while the radio
  transmits: Start, Resume, Skip, Lock out and the MFK wait for receive.
- The bar is the S-meter, the mark on it the level that stops the scan.
- Airband has the 25 kHz channels only: in Europe most are 8.33 kHz apart,
  and two in three of those are not in the list.
- HF Air and CB take the HF Air Band and CB apps' lists as those apps show
  them: change the area, the plan or the CB mode there. Scan in either app
  opens the Scanner on its list.

### HF Air Band

APP > HF Air Band (APP 8:8, or a long-press action): the HF frequencies of
aviation, to listen to. The VOLMET weather broadcasts, the air traffic of
the oceanic and remote air routes (the ITU's Major World Air Route Areas,
MWARA: NAT the North Atlantic, SAT the South Atlantic, CEP and CWP the
Pacific...), the two common channels 3023 and 5680 kHz (search and rescue
among their uses), and the worldwide frequencies of the airlines' own
operational control (LDOC). All in USB with the dial on the frequency of the
list (the carrier), as aircraft and ground stations use them.

- The list is that of one area: Europe, Africa, Middle East; Americas; Asia
  and Pacific; Worldwide LDOC; All areas. Area goes to the next one; the
  choice is kept. Until one is chosen it is the area of the radio's IARU
  region (see [Band plan](#band-plan)).
- Under each heading (the code and its name, the VOLMET areas first) a row
  for each frequency, with the station the broadcast list (EiBi, Settings >
  Info > Broadcast list) has on the air there now, where it has one. The row
  the radio is on is marked.
- The MFK moves along the frequencies; a press, Tune or a tap tunes the one
  chosen in USB, through the radio's own tuning: the band it lands in keeps
  its own memory, the filter is USB's, a transverter's or the WR12's range
  does as anywhere. Not while transmitting.
- Save channel: what the radio is on into the [Channels](#channels) app,
  named after the station ("Shannon VOLMET") or the row ("NAT 8891"). Scan:
  the [Scanner](#scanner) on this list (Source HF Air).
- ESC closes; the radio stays where it is.
- Where the lists come from: the ITU Radio Regulations, Appendix 27, the
  aeronautical HF Plan (the frequencies of each route area and VOLMET area,
  and the worldwide ones the airlines' LDOC stations use), and a few VOLMET
  stations outside the Plan from the EiBi list (Shannon 5505, the RAF 11253,
  Ezeiza 11369, Cordoba 3434 and 5475, Trenton 6754 and 15034 kHz). The Plan
  gives the frequencies an area may use; which of them are on the air at an
  hour is the stations' choice, so many are quiet: the higher ones by day,
  the lower ones at night.
- Transmitting: these are not amateur frequencies. PTT there does what it
  does anywhere outside the amateur bands: refused ("No TX on 8.891 MHz",
  then "Out of band: Settings > TX Cal") unless TX outside ham bands is on
  (see [Amateur bands only](#amateur-bands-only)), and then in USB, with the
  radio's power and SWR protection as anywhere. Transmitting there is your
  responsibility under your licence.

### HFDL

APP > HFDL (APP 7:8) receives HF Data Link transmissions on the X6100 and
X6200. It runs dumphfdl on the radio. No PC, Internet connection or map
download is needed.

Tap a frequency, or turn the small knob to it and press. The radio tunes
in USB and starts decoding that channel. The list is the 16 ground stations
of system table 52. Some share a frequency and a station may use only a
few of its channels at a time. If you narrowed the USB receive filter for
voice, open it to cover about 200 to 2700 Hz.

- **Stations** returns to the list while listening. Choose another frequency
  to switch, or **Stop** to stop listening. Leaving HFDL restores the radio.
- **ACARS log** shows the last 64 messages, newest first. Turn the small
  knob to scroll. The frame count also includes other traffic such as
  ground station broadcasts. With Settings > General > TEXT LOG enabled,
  the radio also saves the messages to DATA in `digi_text/<UTC date>.txt`.
- **Split radar** shows the [Flights](#flights) plot beside the log. It uses
  position reports heard over HF. The centre is the radio's position or,
  without a fix or locator, the selected ground station. North is up.
  **Range** changes the outer ring. The count includes aircraft outside
  the ring. Up to 64 aircraft are kept for 30 minutes from last reception.
- Tap the plot or press **Full radar** for the whole screen. Turn the knob
  for range and tap again to return. HF positions can be sparse or delayed.
- On the full radar, tap **World map** or press **F4** to see aircraft
  on the same offline map as FT8. Each dot marks the last position
  reported by that aircraft, even outside the radar range. Flight IDs
  appear where space allows. Press **Split radar** to return to the log
  and radar.

### CB

APP > CB (APP 6:8, or a long-press action): the 27 MHz Citizens Band
channels of a country's plan, each with its frequency, the mode it is
tuned in and what the plan keeps it for (9 emergency, 19 the road in most
countries).

| Plan | Channels | Modes | From |
|---|---|---|---|
| Europe (CEPT) | 1-40, 26.965-27.405 MHz | FM, AM, USB, LSB (FM first) | ECC Decision (11)03 |
| Germany (80 channels) | 1-40 as Europe, 41-80 at 26.565-26.955 MHz | as Europe; 41-80 FM only | BNetzA Vfg. 21/2021 |
| United Kingdom 27/81 | 1-40 at 27.60125-27.99125 MHz | FM only | Ofcom IR 2027 (the UK has Europe's 40 too: choose Europe for those) |
| USA, Americas (FCC) | 1-40, 26.965-27.405 MHz | AM, FM, USB, LSB (AM first) | 47 CFR 95.963 and 95.971 |
| Australia | 1-40, 26.965-27.405 MHz | AM, USB, LSB (AM first), no FM; 11 AM only, 16 LSB only | CB Class Licence 2015 |
| Poland (PL) | 1-40, 5 kHz below Europe's | AM, FM, USB, LSB (AM first) | the Polish grid, as Polish sets have it |
| Band A, B, D, E | Europe's 40 moved 900 or 450 kHz down (A, B) or up (D, E; E 11 channels, below 28 MHz) | AM | the export sets' band names, no country's plan |

Channel 23 sits between 22 and 24 in frequency in every plan with the 40,
as the plans number them.

- Plan goes to the next plan; the choice is kept. Until one is chosen it is
  the plan of the country set in Settings > General > STATION > Country
  when it has one here (Germany, United Kingdom, Poland, Australia, and the
  USA's for the USA, Canada and Mexico), else the plan of the radio's IARU
  region: Region 1 Europe, Region 2 USA, Region 3 Australia (see
  [Band plan](#band-plan)).
- Mode goes through the modes the plan allows, the plan's own first. A
  channel that allows only one (Germany's 41-80 FM, Australia's 11 AM and
  16 LSB) is tuned in that one whatever Mode says, and the screen says so
  ("CB 50: FM only").
- The MFK moves along the channels; a press or a tap tunes the one chosen
  in its mode, through the radio's own tuning (the band memory, the mode's
  filter, a transverter's range). Not while transmitting.
- Knob: Channels (the default): while the app is open and the radio is on
  the plan's channels, the main knob steps from channel to channel in the
  plan's numbering (22, 23, 24), the channel shown big for a moment and its
  mode set where the channel needs another. Free: the main knob tunes as
  always. Off the plan's channels it tunes as always too; with LOCK on it
  does nothing, as always, and while the radio transmits it stays where it
  is.
- Save channel: the channel into the [Channels](#channels) app ("CB 19").
  Scan: the [Scanner](#scanner) on this plan (Source CB).
- ESC closes; the radio stays where it is.
- Transmitting: CB is not an amateur band. PTT there does what it does
  anywhere outside the amateur bands: refused ("No TX on 27.185 MHz", then
  "Out of band: Settings > TX Cal") unless TX outside ham bands is on (see
  [Amateur bands only](#amateur-bands-only)), and then in the plan's mode
  for the channel, with the radio's power and SWR protection as anywhere.
  The power a plan allows (4 W in AM and FM, 12 W PEP in SSB under the
  European decision and the FCC's rules, less in some countries) is not set
  by the app: PWR is yours to set. Transmitting there is your responsibility
  under your licence.
- FT8 and FT4 with a CB callsign (26AT101), as WSJT-CB works them: see CB
  callsigns under [FT8 and FT4](#ft8-and-ft4).

### Flights

APP > Flights (APP 8:8, or a long-press
action): the aircraft around you, from their ADS-B positions as networks of
volunteers' receivers share them on the internet (WiFi or Ethernet). Only
aircraft that some receiver near you picks up are there: far from one, the
list stays short or empty. Nothing is received by the radio itself and
nothing retunes it; ESC closes.

- The plot: north up, you in the middle, rings at a third, two thirds and
  the whole range (their distances in km on them). Each aircraft is a dot
  with a stroke the way it flies, named while there are 15 or fewer; on the
  ground in grey, an emergency in red, the one chosen larger.
- The list, the nearest first: flight number (else the registration, else
  the transponder's address), type, altitude in metres (*ground*), speed in
  km/h, distance and bearing from you ("22 km  SW 236"). The MFK chooses
  one; the two lines under the list have its registration, type,
  description, track, climb or descent in m/min and squawk, and
  *EMERGENCY* when it squawks one.
- **Range**: 25, 50, 100 (the default), 200 or 400 km; kept until the radio
  is switched off. **Update** (or a press of the MFK): ask now.
- **On the air band**: while the radio is tuned between 118 and 137 MHz (the
  X6200's airband to receive, after 6 m on the band keys; the app stays open
  while you tune), the header says *Air band: near and low ringed*. The
  aircraft within 30 km of you and under 3000 m, or on the ground there, get
  a ring on the plot and their registration as their name, and their rows
  are in the highlight colour: near an airfield these are the ones most
  likely to be on its tower's or approach's frequency, rather than on an
  area control's far above. The chosen one's second line says which it is:
  *near, on the ground*, *near and low, descending*, *near and low,
  climbing* or *near and low*. It is a guess from the positions: the app
  does not know which frequency an aircraft is on, and it tunes and listens
  to nothing itself. Listening to air traffic is not allowed everywhere:
  your country's rules apply. After the CX8ANM edition (condoruy), which
  marks the aircraft near an airport while its tower is listened to.
- The header says where the plot is centred: *GPS* (the radio's GPS), *Phone*
  (the position the Panel page's GPS button sends, when it is no coarser
  than 1 km), else *Locator* and your QTH locator (Settings > General). A
  GPS or phone position older than 10 minutes is not taken. With none of
  the three the app asks for a locator and fetches nothing.
- [adsb.lol](https://adsb.lol/) provides the data under the Open Database
  Licence (ODbL 1.0). Personal, non-commercial use is free without a key.
  The bottom line shows the source and when the radio fetched the data.
- What is sent: your position rounded to 0.1 degree (about 11 km) and the
  range, with the firmware's name and version (`OpenX6X00/0.3.12`); never
  your callsign. The distances and bearings are worked out on the radio
  from your position itself.
- Flights asks for aircraft when the app opens, then every 60 s while the
  app is open and the screen is lit. The app and the web page share the
  answer for a minute. Both show the original fetch time and ask again
  one minute after that time.
- adsb.lol allows 500 requests a day from an address without a key. If it
  replies "too many requests" (HTTP 429), the radio waits as long as
  requested. If it refuses access (HTTP 401 or 403), the bottom line shows
  *refused* and the reason. The radio waits an hour before trying again.
  Each consecutive refusal doubles the wait, up to a day.
- A narrower range uses the same answer. For a wider range, the app waits
  2 s after the last press of Range. The radio asks adsb.lol at most once
  a minute, even when the range or centre changes.
- The web configurator has the same as Operating > Flights: the plot and
  the list in the browser, with Range and a **Centre** box for another
  place by its locator (empty: the radio's position, as above). It asks
  only while the page is open and in view; a tab in the background waits.
- The answers are kept in `/tmp` (gone at power-off): `x6100-flights.json`
  for the app, `x6100-flights-web.json` for the page.

### Internet radio

APP > Internet radio (APP 4:8, the Web radio tile of the APP grid,
or a long-press action): Internet radio stations on the radio's speaker, at its VOL, or on
Bluetooth headphones while they stand in for the speaker (Mute speaker on).
Needs WiFi or Ethernet. The station lists come from
[radio-browser.info](https://www.radio-browser.info/), the open directory of
Internet radio stations, which anyone can add a station to.

| Button | What |
|---|---|
| Play / Stop | plays the station selected, or stops the one playing (the MFK press and a tap on a row do the same; pressed on the station playing, it stops) |
| Favourite | the station selected into your favourites, or out of them |
| List | Favourites, then the country's stations, the most listened in the world, the last search, and round again |
| Country | the countries the directory has stations of, with how many, opened at the one you chose; a press chooses one, ESC goes back. The radio keeps it for the next start |
| Search | a station's name or a genre (jazz, news: the directory's tags, asked when the names give fewer than 15), or a stream address (`http://...`), which goes straight into the favourites |

- **Search** opens a text box with the on-screen keyboard, or without it
  when a keyboard is plugged in or connected. Enter, or the on-screen
  keyboard's tick or return key, searches; the box opens again on the last
  search. ESC, the on-screen keyboard's keyboard key, the MFK held (with a
  keyboard) and any of the window's buttons (Search again too) close it,
  nothing searched. Up to v0.3.13 the box showed nothing of what was typed
  and the buttons did not close it (issue #316).
- The window opens on your favourites, or the country's stations when there
  are none, or the countries when no country is chosen yet. The lists are
  ordered by how often the directory's listeners play them, 100 stations at
  most; a star (`*`) marks a station that is in your favourites.
- Above the list: the station playing, its format and bitrate, and the title
  of the programme or song when the station sends one. The header says
  Connecting, Playing, Stopped or Error, the reason under the station's name.
  A station that drops is tried again, three times in a row at most.
- **Formats.** MP3 plays on every card image (mpg123). AAC, Ogg Vorbis,
  Opus, FLAC and HLS streams play on a card image that has ffmpeg. On one
  without it the lists have MP3 stations only, the status line says that a
  newer card image plays the others, and a favourite in another format stays
  in the list marked "not playable". A playlist address (`.pls`, `.m3u`,
  `.asx`, `.xspf`) plays its first stream.
- **It stops** when the window closes (ESC, GEN, another app), at Stop, and
  as soon as the radio transmits, whatever keys it: the PTT, CAT, TCI, the
  browser, an app, the hand mic, VOX, the KEY jack. Nothing in it keys the
  radio, and a station never plays into what the radio sends. Play again
  after the over.
- While a station plays the speaker plays it in place of the receiver, as
  for the RX recorder's playback; the receiver comes back at Stop.
- While a station plays the S-meter shows how loud it is, marked so that it
  is not taken for a signal: the box says Audio (AUDIO on Codec and Ops
  Room, AF on Black Metal and Total Black) and its scale reads -60, -40,
  -20, -10 and 0 dB of full scale where the S units were. It shows the
  receiver again the moment the station stops, and the TX meter in TX; CAT,
  TCI and the remote keep the receiver's reading (issue #360). VISION's
  S-meter row and Amber Trey's bar graph are under the window.
- A message of a [Zello](#zello) channel or an over on an
  [SVXConnect](#svxconnect) talkgroup (with its Simplex repeater on, the
  session stays when its app closes) is heard over the station: the station
  drops out while the message plays and comes back after it, on the speaker
  and on Bluetooth headphones alike.
- The radio fetches a list when you show it and keeps it an hour (the
  countries a day), and it fetches the station only while it plays: nothing
  goes out while the window is closed. To the directory it says
  `OpenX6X00/<version>`, never your callsign, and as the directory asks of
  players, each station started is counted on it (its click count). The
  radio picks one of the directory's servers at random each time, as the
  directory asks, and the next one when a server does not answer.
- The favourites are in `/mnt/iradio/favorites.tsv`, the chosen country in
  `/mnt/iradio/country`. The web configurator's Internet radio page edits
  the favourites: add any stream address there, rename, reorder, delete.
  Both are in the Backup (its Apps' lists). Up to v0.3.13 the country was
  written but not read back, and the radio forgot it at each start (issue
  #316); the file that version wrote is read now.
- The lists are what the directory has: a station may be off the air, or
  have moved. Error says why one did not play ("not a stream: a web page",
  "the station answered HTTP 404").

### Zello

APP > Zello (APP 5:8, or a long-press action) puts the radio on a channel of
Zello, the push-to-talk voice service on the internet (the free Zello, as in
the app on a phone). It needs
the network (WiFi, Ethernet or USB) and goes over the internet only: talking
on Zello never keys the radio's transmitter and never changes a TX setting.
The one thing in the app that transmits is the
[Simplex repeater](#zello-simplex-repeater), which is off until you turn it
on. The name is the service's; the app's icon is a plain cloud, not Zello's
logo.

**The account**, on the web configurator's Zello page (Operating > Zello):

- Your Zello user name and password.
- A developer key, which Zello asks of every program on its Channel API: on
  developers.zello.com log in with the same account, Keys, Add Key, and copy
  the Issuer and the Private Key to the page. The radio signs a short token
  with the key at each logon, so its clock has to be right (Settings >
  General > DATE / TIME, or the network's time).
- The channels, one a line, as Zello writes them (20 at most).
- Save, then Test: the radio logs on with what is saved, on the first
  channel, and off again ("Logged on: Test channel, 3 online").
- The password, the Issuer and the key are kept on the radio's DATA
  partition (`/mnt/zello`), readable by root only, never shown again (the
  page says Set or Not set; the user name as its first two characters),
  never written to a log, not in a Backup and not on the Files page. They go
  to Zello's servers and nowhere else. Clear account takes them away; the
  channels stay.

**On the radio:**

- The list shows the channels. Turn the MFK to one and press it (or
  Connect): the radio connects to Zello and joins the channel. The top line
  says what happens: "Connecting to ...", the channel and how many are
  online, a channel not online, or "lost: again in 4 s". Press the MFK on
  the same channel, or Disconnect, to leave it. After a channel change on
  the web page: Reload channels.
- What the channel says plays on the speaker at the radio's volume (VOL),
  or on the Bluetooth headphones while they stand in for the speaker. The
  line under it says who talks. Between messages the speaker is the
  receiver's, as without the app. A message that comes while the
  [Internet radio](#internet-radio) plays a station wins: the station drops
  out for the message and comes back after it. On the headphones the
  receiver is muted while a message plays, and heard between them.
- To talk: press and hold the radio's PTT key (or press Talk, and again to
  end) and speak into the **hand mic, without pressing the hand mic's own
  PTT**. The hand mic's PTT keys the radio, as always. The built-in
  microphone can't be used: the baseband keeps it off while receiving (as
  for [voice messages](#recording-voice-messages)). With no hand mic, after
  3 seconds the radio says "No audio: talking on Zello uses the hand mic". A
  message ends after two minutes, as in Zello's own apps.
- Talk via (page 2): **Hand mic** (as above) or **Bluetooth**, a Bluetooth
  headset's microphone. Talking through it never keys the radio either, and
  the radio's own audio stays on meanwhile. Talk says "No BT mic" (and the
  line above it "No Bluetooth mic") while none is there. A headset's
  microphone works only hands-free (HFP), which takes a USB Bluetooth dongle
  (see [A headset's mic on the air](#a-headsets-mic-on-the-air)): on the
  radio's own Bluetooth a headset stays on A2DP, the music profile, which has
  no microphone.
- While the app is open the PTT key talks on Zello and never keys the radio.
  A headset's own button does neither: the screen says "a voice app is open,
  use the PTT key".
  It keys the radio again the moment the app has closed. A PTT key held for
  the radio when the app opened stays the radio's until it is let go.
- While the radio transmits for any other reason (the hand mic's PTT, CAT,
  TCI, the browser's PTT, an app, the tuner) the channel's audio pauses, so
  none of it goes out with the TX audio, and a message being sent to Zello
  ends. It comes back half a second after the radio receives again.
- The radio is connected only while the app is open on a channel, or while
  the Simplex repeater is on (below). Closing the app (ESC) leaves the
  channel and closes the connection, unless the Simplex repeater is on;
  nothing connects at power on. A connection lost (the network gone, Zello's
  server) is tried again by itself, at once and then after 1, 2, 4 ... up to
  30 s; an account or key that Zello refuses is said once and not tried
  again.
- A report for a problem: `/mnt/app_logs/zello.txt` (Files page), the
  connections, why they ended and the messages, never a password, key or
  token.

#### Zello: Simplex repeater

The Simplex repeater links the channel to the frequency the radio is on: the
channel's messages are transmitted there, and what the radio receives goes
to the channel. It is a link station (a gateway) that can run with nobody at
the radio, so **you must hold a licence that allows an internet-linked or
unattended station where you operate it**, on that band and frequency. Many
countries ask for a special permit or a club or repeater licence for this,
allow it on some bands or frequencies only, or not at all. Check before you
turn it on. Both directions are off until you turn them on.

Its switches are on pages 2 and 3 of the app and are kept:

- **Zello>RF** (page 2): a message on the channel is transmitted on the
  frequency, in the mode the radio is in (LSB, USB, AM or FM; never in CW or
  the data modes), at the voice messages' level (the CQ level in Field Ops).
  The radio unkeys when the message ends. While Zello>RF is on, the
  channel's messages go on the air instead of the speaker. It needs your
  callsign (Settings) while the CW ID is on, and the squelch (SQL above 0):
  the link keys only while the squelch is closed.
- **RF>Zello** (page 2): what the receiver hears while the squelch is open
  goes to the channel as a message, which ends 1.5 s after the squelch
  closes.
- Both directions need the squelch: set SQL so that it stays closed on noise
  and opens on a station (neither can be turned on with SQL at 0, and with
  SQL turned to 0 later they pause: the main screen says "(no SQL)"). The
  radio sees the squelch in its audio, which the baseband mutes while the
  squelch is closed. Xiegu's bases for the X6100 do not in FM
  ([FM on the X6100](#fm-on-the-x6100)): there the link takes the squelch for
  open all the time.
- **CW ID** (page 2): your callsign in Morse, as a tone (800 Hz, 20 WPM)
  sent the way the messages are. It goes at the end of the link's first
  transmission, then at least once each interval while the link transmits:
  at the end of a message, or on its own when the frequency is free. The
  interval is 60 minutes unless you change it (5, 10, 15, 30, 60, 90 or 120
  minutes); Off turns the ID off, for where your licence asks for none. When
  you turn Zello>RF off after it has transmitted, the ID it owes goes at
  once.
- **TX limit** (page 3, 30 to 300 s, 120 s unless you change it): the
  longest a transmission lasts. Then the radio unkeys (with the ID if it is
  due) and the rest of that message is not sent. A message to Zello is held
  to the same limit, and the next one waits until the squelch has closed.
- **Pause** (page 3, 1 to 30 s, 3 s unless you change it): the time between
  the end of one transmission and the next relayed message.
- **Tone** (page 3, Off unless you change it): a CTCSS tone under what the
  link transmits in FM, for a repeater or a receiver whose squelch opens on
  a tone only (#141). A press goes to the next tone up, a hold to the next
  one down; Off sits between the highest and the lowest. The 50 usual tones
  are there, 67.0 to 254.1 Hz. The tone is on from the moment the radio keys
  to the moment it unkeys, under the gaps and the CW ID too. One setting for
  both voice apps: SVXConnect's Tone button is the same one, and so is the
  [SvxLink repeater](#svxlink-repeater)'s CTCSS tone.
  - **FM only**: in LSB, USB and AM no tone goes out.
  - **Only what the link transmits**: your own voice from the hand mic
    never carries the tone. Neither baseband has a tone of its own, and the
    hand mic's voice goes straight into it, past the part that adds the
    tone.
  - **Level**: each tone has its own, aimed at 350 to 380 Hz of deviation.
    That was measured on an X6200 for 91.5 and 123.0 Hz; the other tones
    follow from those two, and nothing was measured on an X6100. The level
    holds with Play gain and Line-in (Settings > Audio) at their defaults:
    both move the tone as they move the voice. The voice messages' level
    (the CQ level) does not move it. A test set, or a receiver with a tone
    squelch, tells whether your radio's tone is right.

It keeps every TX rule of the radio:

- It transmits only where the radio may: the TX ranges, the
  [amateur bands](#amateur-bands-only), the transverter's limits and
  [data from the base](#no-tx-without-data-from-the-base). If the radio
  refuses a transmission, or the SWR protection or a band stop ends one,
  Zello>RF stops (its button says Stopped) until you turn it off and on
  again.
- **Amateur bands only**, always: the link keys only inside the
  [table of the amateur bands](#amateur-bands-only) or on a transverter's
  range you turned on, even with TX outside ham bands on or a TX list of your
  own that reaches outside them. The radio tunes CB and the aeronautical
  bands too, and a link left running there would put the internet's voices
  on CB or on an aeronautical frequency with nobody at the radio. Tuned
  outside them, the link does not key and says "Link: amateur bands only"
  once; its button says No ham band and the main screen Z>RF(no ham band).
  Tuned out of a band while it transmits, it unkeys at once, and the rest of
  that message is not sent.
- **RF>Zello** sends what the radio receives inside the amateur bands or a
  transverter's range. Outside them (CB, the aeronautical bands, broadcast)
  it follows TX outside ham bands:
  - Off (the default): nothing goes to the channel, and the app says "Link:
    amateur bands only, nothing to Zello" once; its button says No ham band
    and the main screen RF>Z(no ham band). Tuned out while a message goes to
    the channel, it ends at once ("Link: amateur bands only, RF to Zello
    ended").
  - On (for MARS, CAP and the like): it goes, and the radio says "RF>Zello:
    outside the amateur bands, check your licence" when RF>Zello starts out
    there or the radio tunes out of the bands while it is on (not at every
    message); its button says Outside bands and the main screen
    RF>Z(outside bands).
  The frequency that counts is the one the radio receives on: in split,
  Zello>RF looks at the TX frequency and RF>Zello at the receiver's.
  Zello>RF stays inside the amateur bands, whatever TX outside ham bands
  says (above).
- One link at a time: while SVXConnect's Simplex repeater is on, Zello's
  switches say so and stay off (and the other way round).
- The digital power cap and the radio's supply and transverter limits
  apply to your TX power setting.
- Never over anyone: it does not key while the squelch is open, while the
  radio transmits for anything else (your PTT, an app, CAT, TCI, the
  browser's PTT, the keyer or a beacon), while you talk on Zello, or in the
  half second after a transmission.
- You come first: the radio's PTT key (or any PTT through the radio: the
  keyboard's, the browser's, CAT's or TCI's) unkeys the link at once, and the
  rest of that message is not sent. Talk does the same. While the link
  transmits the radio is already in TX, so it can't see the hand mic's own
  PTT: use the PTT key, or wait for the end.
- No loop: nothing goes to Zello while the radio transmits or in the half
  second after.

While the link is on, the main screen shows **ZELLO LINK** at the top left of
the spectrum, with the directions that are on (Z>RF, RF>Z) and "..." while
the radio is not on the channel. It turns red with [TX] while a message goes
on the air and [ID] during the CW ID, and shows [RX>Z] while the receiver
goes to the channel. Z>RF(off) means the radio stopped Zello>RF. In the app
the top line says SIMPLEX REPEATER and what the link is doing.

Connect to a channel with a direction on to start it. Closing the app then
keeps the radio on the channel ("Zello link stays on"); open the app and
press Disconnect to stop it. Nothing starts it at power on: after a restart
it is off until you connect again.

### SVXConnect

APP > SVXConnect (APP 5:8, the tile after Zello in the APP grid, or a
long-press action) puts the radio on the talkgroups of an SvxLink reflector,
the servers that link repeaters and hotspots over the internet. The radio is a
client of the reflector, as SVXConnect is on a computer: the same program
([SVXConnect-CLI](https://github.com/Guru-RF/SVXConnect-CLI), MIT licence,
`/usr/bin/svxconnect`), with the radio as its sound card. It logs in with a
certificate the reflector's sysop signed, its audio encrypted (protocol V3),
or with an auth key and nothing encrypted (V2, for networks whose reflector
takes no certificates, as FM Poland and SQLink). Up to eight reflectors can be
set up, and one is chosen on the radio. It needs the network (WiFi, Ethernet
or USB) and goes over the internet only: talking on a talkgroup never keys the
radio's transmitter and never changes a TX setting. The one thing in the app
that transmits is the [Simplex repeater](#svxconnect-simplex-repeater), off
until you turn it on. Everything that is not about the reflector works as in
[Zello](#zello).

**The settings**, on the web configurator's SVXConnect page (Operating >
SVXConnect):

- **Reflectors**: a profile for each reflector you use, 8 at most, each with
  its own callsign, certificate or auth key, talkgroups and the rest below.
  The list chooses the one shown on the page, Add makes a new one, Remove
  takes the one shown off the radio with its key and certificate. Which one
  the radio connects to is chosen on the radio (Profile, below). Up to
  v0.3.19 there was one reflector, and V3 only (issue #773): it is the first
  profile now, with its certificate, and needs nothing done again.
- **Name**: what the radio calls the profile; empty, the reflector's host
  name.
- **Protocol**: the reflector's sysop knows which. **V3** (SvxLink 25.05 and
  later) takes a certificate the sysop signs, and is encrypted. **V2**
  (SvxLink before 25.05) takes an auth key the sysop gives you, and is
  [not encrypted](#svxconnect-a-v2-reflector-is-not-encrypted).
- Callsign, e-mail and the reflector (its host name; the port when it has no
  DNS record of its own, 5300 unless its sysop says otherwise). The
  callsign and the e-mail go into the certificate request. V2 needs no
  e-mail, and its callsign is written as the sysop has it, with its ending
  when it has one (ON7ABC-1).
- **Auth key** (V2): the password the sysop gave you for that callsign. Once
  saved it is never shown again: the page says Set or Not set, an empty
  field at Save keeps it, Clear auth key removes it. It is for this
  reflector only: with another host name in Reflector, Save removes the old
  key, and the new reflector's has to be typed.
- **Switchable**: the talkgroups you choose in the app and talk on, as `8,
  1745, 8000`. **Monitored**: those you hear and see the talkers of, as
  `8++, 1745+, 9990`. A + gives a talkgroup priority (up to +++): a talker
  on a talkgroup of higher priority pulls the radio over from a quieter one,
  unless the talkgroup is locked. 32 talkgroups at most in the two lists.
- Start on (the talkgroup selected at Connect, one of the switchable ones; 0
  the first of them),
  Locked at the start, **Linger** (seconds a talkgroup is held after its
  talker stops before another may pull the radio over, 30 unless you change
  it), **Idle** (seconds of quiet everywhere after which it drops to
  monitoring only; 0, never, unless you change it), **TX time-out** (seconds
  after which an over of yours ends by itself, 30 to 600, 120 unless you
  change it), Roger beep, and a Location shown with your callsign on the
  reflector.
- **Certificate** (V3): Request makes a key on the radio and sends the request
  with your callsign and e-mail to the reflector, where the sysop signs it by
  hand. That can take minutes or days: the page says "Waiting for the sysop
  to sign the request" while the radio asks again every 30 seconds. The page
  can be closed meanwhile; Stop, and a new Request, carry on with the same
  request. Signed, the page says until when the certificate is valid and
  from when the reflector renews it. With a certificate, Request (then
  "Check with the reflector") asks the reflector whether it still takes it.
  The reflector renews a certificate by itself once two thirds of its time
  have gone, while the app has been connected for ten minutes; the page says
  "renewal due" until then. A new callsign or another reflector needs a new
  certificate: Remove certificate, then Request. Each profile has a key and a
  certificate of its own: for a second reflector, Add a profile.
- The auth keys, the keys, the requests and the certificates are kept on the
  radio's DATA partition (`/mnt/svxconnect/pki`, from the second profile on in
  a folder each), readable by root only (the DATA partition is FAT, which has
  no owners: on the radio everything runs as root), never shown, never written
  to a log, not in a Backup and not on the Files page. The settings are in
  `/mnt/svxconnect/svxconnect.conf`, the other profiles' in
  `svxconnect-2.conf` to `svxconnect-8.conf`, which the page writes whole at
  each Save; they are in the Backup's Apps' lists. After a restore on a new
  card, type the auth keys and request the certificates again.

**On the radio:**

- Connect (page 1) logs in to the reflector with the saved settings. The top
  line says what happens: "Connecting to the reflector", the reflector, the
  talkgroup selected (and "locked") and how many nodes are on, with "not
  encrypted" on a V2 reflector, or why it is not connected; a missing, expired
  or not yet valid certificate and a missing auth key are said there too.
  "Access denied" from a V2 reflector: the callsign or the auth key is not
  what the sysop has, or the callsign is still logged in from somewhere else.
  A connection lost is tried again by itself.
- **Profile** (page 1) lists the profiles in place of the talkgroups, with
  the callsign and V2 or V3 of each; > marks the one in use. Turn the MFK to
  another and press it to use it; Profile again, or ESC, goes back without a
  change. Connected, the radio leaves the one reflector and logs in to the
  other. Not connected, press Connect. The choice stays over a restart. The
  radio's letters are the Western European ones: Łódź in a name shows as
  Lódz.
- The table lists the talkgroups: > marks the selected one, + its priority,
  "listen" one that is monitored only, and on the right who talks on it and
  for how long. Turn the MFK to a switchable talkgroup and press it to select
  it. **Lock** (page 1) keeps the selected talkgroup whoever talks
  elsewhere.
- **Recent**, on the right: the last overs, newest first: the callsign, the
  talkgroup, how long ago and how long.
- What the selected talkgroup says plays on the speaker at the radio's
  volume (VOL), as Zello's channel does, and the line under the top line says
  who talks. Between overs the speaker is the receiver's. An over wins over
  the [Internet radio](#internet-radio)'s station, which drops out for it and
  comes back after it.
- To talk: press and hold the radio's PTT key (or press Talk, and again to
  end) and speak into the **hand mic, without pressing the hand mic's own
  PTT**, as in Zello. The over goes to the selected talkgroup; with none
  selected (monitoring only, after Idle) choose one first. Someone talking
  on it already: "not sent: ON7ABC is talking on TG 8". An over ends by
  itself at the TX time-out. With no hand mic, after 3 seconds the radio
  says "No audio: talking on SVXConnect uses the hand mic".
- Talk via (page 2), the PTT key while the app is open, the pause while the
  radio transmits and the connection only while the app is connected or the
  Simplex repeater is on: as in [Zello](#zello).
- A report for a problem: `/mnt/app_logs/svxconnect.txt` (Files page), and
  `svxconnect-enroll.txt` beside it for the last certificate request
  (`svxconnect-enroll-2.txt` for the second profile's, and so on); never a
  key.

#### SVXConnect: a V2 reflector is not encrypted

Protocol V2 sends everything in the clear, and the reflector does not prove
which server it is. With a V2 profile:

- Others on the way (the owner of the WiFi, a provider) can hear the audio
  and see your callsign and talkgroups.
- The auth key itself never goes over the network, only an answer made with
  it. Who records that answer can try passwords on it at leisure: a long
  random key holds, a short word does not. Use one you use nowhere else.
- Others on the way could put in audio of their own. So what comes from a V2
  reflector never goes on the air under your callsign: **SVX>RF stays off**,
  and its button says "Not on V2". Switched on for a V3 profile, it waits
  while a V2 one is in use and works again with the V3 one. Listening,
  talking and RF>SVX work as with V3.

#### SVXConnect: Simplex repeater

The Simplex repeater links the selected talkgroup to the frequency the radio
is on: its overs are transmitted there, and what the radio receives goes to
the talkgroup. It is a link station (a gateway) that can run with nobody at
the radio, so **you must hold a licence that allows an internet-linked or
unattended station where you operate it**, on that band and frequency. Many
countries ask for a special permit or a club or repeater licence for this,
allow it on some bands or frequencies only, or not at all. Check before you
turn it on. Both directions are off until you turn them on.

- **SVX>RF** and **RF>SVX** (page 2), **CW ID** (page 2), **TX limit**,
  **Pause** and **Tone** (page 3) are Zello's, with the same rules and the
  same defaults (Tone is one setting for both): see [Zello: Simplex repeater](#zello-simplex-repeater). That
  includes **amateur bands only**: the link keys only inside the
  [amateur bands](#amateur-bands-only) or a transverter's range, whatever TX
  outside ham bands and the TX ranges say ("Link: amateur bands only"; the
  button says No ham band). RF>SVX sends what the radio receives inside
  them; outside them only with TX outside ham bands on, with the warning
  "RF>SVX: outside the amateur bands, check your licence" (with it off:
  "Link: amateur bands only, nothing to SVX", and RF>SVX says No ham band).
- SVX>RF needs a V3 reflector: a V2 one
  [is not encrypted](#svxconnect-a-v2-reflector-is-not-encrypted).
- The talkgroup selected is the one relayed. A talker on a talkgroup of
  higher priority pulls the selection over, and its overs then go on the
  air too: Lock the talkgroup for a link that relays one talkgroup only.
  RF>SVX needs a talkgroup selected, and is refused while someone talks on
  it.
- One link at a time: while Zello's Simplex repeater is on, SVXConnect's
  switches say so and stay off (and the other way round).
- The main screen shows **SVX LINK** with the directions that are on (S>RF,
  RF>S), red with [TX] or [ID] while it transmits and [RX>S] while the
  receiver goes to the talkgroup.

Connect with a direction on to start it. Closing the app then keeps the
radio on the reflector ("SVXConnect link stays on"); open the app and press
Disconnect to stop it. Nothing starts it at power on.

### Network voice apps

**AllStarLink**, **EchoLink** and **D-Star/Fusion** each open directly from
APP on the X6100 and X6200. Each starts **off**. These apps use the internet
and never key the HF transmitter or relay received audio to RF. While one
is open the digital power cap applies. Leaving restores the usual limit.

Set your callsign in **Settings > General > STATION**. Put one line for
each network you use in `/mnt/digital-voice.conf` on the card. Replace the
words in angle brackets with your own settings, without the brackets.
Use the UDP port your peer specifies where shown.

```text
allstar <host> 4569 <your-node-number> <target-node-number>
echolink <target-node-number>
dstar <host> 30051 <local-module> <reflector-ID> <target-module>
ysf <host> 42000
```

1. Open the app and check the destination. If **Voice session busy** appears,
   disconnect the active link first, including any Zello or SVXConnect link
   left running in the background.
2. Press **On / Off** (F4). Press and release the **radio's PTT** once to
   connect. Nothing goes to the network before this press. The first press
   only connects, even if you hold it down.
3. When **Listening** appears, hold the radio's PTT to talk into the hand mic
   and release to listen. Leave the hand mic's own PTT alone, as it can key RF.
4. Press F4 again or **Back** (F5) to disconnect and switch off.

#### AllStarLink

**APP > AllStarLink** (APP 5:8, F4) connects to an analog voice node
through a direct IAX2 call using G.711 µ-law. Use a node that accepts your
node number and address on its `radio` account. The app does not register
a node or handle password challenges.

#### EchoLink

**APP > EchoLink** (APP 5:8, F5) calls one analog voice node by number.
Use your validated EchoLink callsign and put your password on one line in
`/mnt/echolink/password`. Create the `echolink` folder first.

EchoLink has no encryption. The password goes to its directory over the
internet as plain text, and anyone who can read that traffic can log in as
you. **Use a password that you use nowhere else.** It is stored as plain
text too, so keep the card private. The web Files page blocks downloads
from this folder.

The first PTT logs in to the directory and looks up the node. The radio
uses TCP 5200 for the directory and UDP 5198 and 5199 for GSM 06.10 voice
and control. See [EchoLink's network setup](https://www.echolink.org/firewall_solutions.htm).
The app accepts replies from the selected peer only. It does not answer
incoming calls.

#### D-Star/Fusion

**APP > D-Star/Fusion** (APP 6:8, F4) opens the digital voice app. Choose
**D-Star** (F1) or **Fusion** (F2) before switching on. Changing between
them disconnects and returns the app to Off.

- D-Star uses DCS, including DCS on XLX reflectors. Use single uppercase
  letters for the modules and a base callsign of up to seven characters.
- Fusion uses DN (V/D mode 2) on the reflector's default room, DG-ID 0.

D-Star uses AMBE and Fusion DN uses AMBE+2. The radio build supplies both
through the mbelib-neo software vocoder in the network voice helper. Neither
needs a separate AMBE3000 or ThumbDV.

### DMR

APP > DMR (APP 6:8, the tile after EchoLink in the APP grid, or a
long-press action) listens to the talkgroups of a DMR network over the
internet. The radio logs in to one of the network's servers (its masters)
as a hotspot does, with the MMDVM hotspot protocol, and plays what the
talkgroup says. **It only listens**: it sends the network no voice and no
data, only its login, its options, a keepalive every 10 seconds and its
logout, and it never keys the transmitter. It needs the network (WiFi,
Ethernet or USB), and it is logged in only while the app listens to a
talkgroup: closing the app logs out, and nothing logs in at power on.

**What the networks ask** (as they say in November 2026):

- **Your own DMR ID and callsign.** radioid.net gives a DMR ID to a licensed
  radio amateur, and the networks check the ID against the callsign. The
  radio logs in with the ID and two digits (the hotspot ID, 01 to 99, another
  pair for each hotspot of yours on the network) and with its own callsign
  (Settings > General; ON6URE of ON6URE/P). Never use someone else's ID or
  hotspot password.
- **FreeDMR** is for licensed amateurs and takes hotspots of any kind; its
  site (freedmr.uk) lists the servers for hotspots and the hotspot password.
  The talkgroup is asked for in the hotspot's options: the radio sends
  `TS2=<talkgroup>;DIAL=0;VOICE=0;` (the talkgroup on time slot 2, no
  dial-a-talkgroup, no voice announcements).
- **BrandMeister** keeps its hotspot protocol for repeaters and hotspots with
  a radio of their own, and asks programs without one to use another
  protocol (its wiki, "Homebrew repeater protocol"), whose own page still
  calls itself a draft. The radio has no DMR radio, so it does not log in to
  BrandMeister: the web page and the app refuse its servers.
- **Other**: a network of the same protocol, with its own rules and options.

What the radio tells the server about itself: the callsign, no frequency
(it has no DMR radio), power 0, colour code 1, no position, "Listen only",
and its software, "OpenX6X00" and the version.

**The settings**, on the web configurator's DMR page (Operating > DMR):

- **Network**: FreeDMR or Other. **Server**: the master's host name, and its
  port (62031 for most).
- **DMR ID**: yours, 7 digits, and the hotspot's two digits after it (01 unless
  you change it); the page shows the hotspot ID and the callsign sent with
  it.
- **Hotspot password**: the one the network gives for hotspots. Write only:
  the page says Set or Not set, an empty field keeps it, Clear password
  takes it away. It is kept on the radio's DATA partition
  (`/mnt/dmr/password`), readable by root only, never shown, never in a log,
  never on a command line, not in a Backup and not on the Files page; the
  server gets only a proof of it (SHA-256 of it with a number the server
  sends), never the password.
- **Options**: sent at the login, `{tg}` the talkgroup chosen in the app.
  Empty: the network's own (FreeDMR's above; Other: none).
- **Talkgroups**: one a line, its number and a name (`91 Worldwide`), 32 at
  most. None: the app has one row, the talkgroups the server has for the
  hotspot (the login without options).
- **Test** logs in to the server with what is saved, on the first
  talkgroup, and out again. **On the air** shows, while the app listens, the
  server, the talkgroup, who talks and the last heard.

The settings are in `/mnt/dmr/dmr.conf`, in the Backup's Apps' lists.

**The listening log**, on the same page: every call the app heard for half
a second or more, the newest first, with its date and time (the radio's
local time), the station's callsign and name as radioid.net had them, the
talkgroup (*private* for a call to your own DMR ID), the seconds and the
network. These are listening reports (SWL), not QSOs: nothing went on the
air and nobody was worked.

- **Search** narrows it: part of a callsign or a name (or a DMR ID), a
  talkgroup's number, a first and a last day. The page shows the newest 500
  of what the search finds.
- A callsign, here and under On the air, is a link to its page on
  [QRZ.com](https://www.qrz.com/), in a new tab. The link is made in your
  browser: the radio itself asks QRZ.com nothing.
- **Download ADIF (SWL)** and **Download CSV** give all the search finds, in
  UTC. Each ADIF record is a listening report: `SWL` Y, `MODE` DIGITALVOICE
  with `SUBMODE` DMR, `PROP_MODE` INTERNET, the station's callsign and name,
  the times it started and ended, your own callsign as `STATION_CALLSIGN`,
  and the talkgroup, the network, the seconds and the DMR ID in `COMMENT`;
  no band, no frequency and no report, since nothing was on the air. A
  logging program that knows `SWL` keeps them apart from your QSOs; check
  what yours does before you import them, and do not send them to a QSL
  service as contacts. A station whose DMR ID has no callsign at radioid.net
  is in the CSV only.
- The log is `/mnt/dmr/heard.tsv` on the DATA partition (Files page), a
  line a call, tab-separated: the start (Unix time), the DMR ID, the name,
  the talkgroup, the seconds, the network, `group` or `private`. It stays
  over a restart and an update. Over 2 MB (some 40 000 calls) it becomes
  `heard.tsv.1` and a new one starts; the page reads both. It is not in the
  Backup; delete the two files on the Files page to start again.
- After the CX8ANM edition of OpenX6X00 (condoruy), whose listening log this
  is.

**The map**: **Map** (the second button of the app; **List** goes back, and
so does a press of the MFK) shows the world in place of the two lists, with
a dot for each station the radio heard in the last 24 hours, brighter when
that was within 5 minutes. The station talking now is a larger dot in two
rings with its callsign, and a window has its callsign, name, city and
country and the talkgroup. The MFK zooms (2, 4, 8, 16 times) around the
station talking, or around where you are when nobody talks; the bottom line
counts the stations. The web page's **Map** shows the same, and names a
station when the pointer is on its dot.

- The places are approximate: DMR sends no positions. A station is drawn in
  the country of its callsign (cty.dat, the list the FT8 table's countries
  come from), a little apart from the others of that country; a station
  without a callsign at radioid.net is not on the map. The station talking
  is drawn in the city of its radioid.net record when that city is found,
  else in its country.
- Finding the city asks two services, and only for a station the radio
  hears while a map is open on the radio or on the web page, once for a
  station: radioid.net for the record's city, state and country, and
  [OpenStreetMap's place search](https://nominatim.openstreetmap.org/)
  (Nominatim; its data are © OpenStreetMap contributors, under the Open
  Database Licence) for where that city is, never more than one request a
  second, as its usage policy asks. Both get the firmware's name and version
  (`OpenX6X00/0.3.12`) and nothing of yours: no callsign, no DMR ID, no
  position. The answers are kept in `/mnt/dmr/places.json` (the last 2000
  stations).
- The map is of what your own radio heard, from the listening log, on the
  network you chose. It is not the activity of a whole network: that would
  take a network's feed made for it, and the radio uses none.
- Without the app connected the map still shows the stations of the last 24
  hours; nobody talks then, and nothing is looked up.
- After the CX8ANM edition of OpenX6X00 (condoruy), whose DMR map of the
  world this follows: the map on the radio, the country of the callsign and
  the city of the station heard.

**On the radio:**

- Turn the MFK to a talkgroup and press it: the radio logs in and listens to
  it (> marks it). Another talkgroup: press it, and the radio logs in again
  with it. **Connect** (the button) logs in with the talkgroup last chosen;
  **Disconnect** logs out.
- The top line says what happens: "Logging in to the network", then the
  server, the talkgroup and the hotspot ID; or why it is not connected
  ("the master refused the hotspot password", "no DMR ID: set yours on the
  radio's web page (DMR)"). A server that does not answer or stops answering
  is tried again after 10 seconds, then 20, 40 and so on up to 5 minutes; a
  refusal (the password, the ID, the callsign) is not tried again.
- **Talking now**: the station's callsign and name as radioid.net has them
  (its DMR ID until they are known), the talkgroup and for how long; a call
  to your own DMR ID says "a private call to you". **Heard**, on the right:
  the last calls, newest first, with how long ago and how long. The radio
  asks radioid.net once for each station it hears and keeps the answer on
  the DATA partition; it asks again when the station is heard after 30 days
  (a new callsign or name), or after a day for an ID radioid.net did not
  know yet.
- The calls play on the speaker at the radio's volume (VOL), or on the
  Bluetooth headphones while they stand in for it, one call at a time: a
  second call while one is on is not heard. Between calls the speaker is the
  receiver's. If **Voice session busy** appears, disconnect the active
  voice link before starting DMR.
- When the radio transmits (the PTT, the hand mic, VOX, the KEY jack, a
  digital mode), the call's audio stops at once; the next call plays once
  the radio has received for a second.
- A report for a problem: `/mnt/app_logs/dmr.txt` (Files page): the logins,
  why they ended, the calls heard; never the password.

The voice is decoded on the radio by mbelib, an independent decoder of the
AMBE+2 voice, receive only (see [Licences](../CREDITS.md#licences)).

### Weather

APP > Weather (APP 6:8, the tile before SWL list in the APP grid, or a
long-press action): the weather where you are, five days of forecast and the warnings
in force there, in the place's own time. It needs the internet (WiFi or
Ethernet). Nothing is received by the radio itself, nothing retunes it and
nothing keys it; ESC closes.

| Button | What |
|---|---|
| Now | the temperature, the sky, how it feels, today's low and high, sunrise and sunset; wind and gusts, humidity, pressure, today's chance of rain and how much, clouds, dew point, visibility, UV index. Under them, the place's own warning of the highest level, on its colour, or that none is in force |
| 5 days | each day's high and low, the sky, the chance of rain and how much, the strongest wind and its gusts, a UV index of 3 or more |
| Warnings | each warning in force: its level, what it is, from when to when, when it was issued, its areas, and the service's text and instructions as it gives them; the place's own first (*here*), then those nearby. The MFK scrolls |
| Update | ask now (so does a press of the MFK) |
| Notices | warning notices on any screen, Off (the default) or On: see below |

- Where: the radio's GPS, else the phone's position from the Panel page's
  GPS button (when no coarser than 1 km), else the centre of your QTH
  locator, else the capital (or largest city) of the country set in
  Settings > General > STATION > Country. A GPS or phone position older than
  10 minutes is not taken. The header says which: *GPS*, *Phone*, *Locator*
  and the locator, *Country* and its name, *Place* for a place typed. The
  country's place is only where the weather is asked for: the QTH locator is
  never set from it. With none of these, the app says what to set and
  fetches nothing.
- Another place: Settings > General > STATION > Weather from. *Auto* (the
  default) is the order above. *Locator* takes the QTH locator's centre
  whatever the GPS says (a radio by the window with a fix that wanders, a
  mast elsewhere), else the country. *Typed* takes the place in Weather
  place: degrees, latitude first ("50.85, 4.35", "-34.9 -56.16",
  "34.9S 56.16W"; a point for the decimals, a comma, a semicolon or spaces
  between) or a locator of 4, 6 or 8 characters. Typing a place there sets
  Weather from to *Typed*; one that is not a place is refused with a note;
  an empty field clears it and goes back to *Auto*. While no place is typed,
  *Typed* works as *Auto*. The place is kept as typed; what leaves the radio
  is rounded as below. The choice came from the CX8ANM edition (condoruy).
- Times are the place's own (its time zone as Open-Meteo gives it), with the
  zone's abbreviation: "Mon 16 15:00 to Tue 17 09:00 CET".
- Units: Settings > General > STATION > Weather units, while Units there
  is Per app; Metric or US there decides instead (see [Units](#units)),
  and the web page's Units choice waits, greyed out. *Metric*, the
  default: °C, km/h, hPa, mm and km. *US*: °F, mph, inHg, inches and miles,
  rounded as a US forecast has them: whole degrees and mph, the pressure and
  the rain to the hundredth (29.92 inHg, 0.25 in), the visibility to a tenth
  of a mile under 10 miles. The app, its notices and the web page all
  follow it; the app open on the screen changes at once when the web page
  sets it. Only what is shown changes: the radio asks for and keeps the
  weather in metric units, and the warnings worked out from the forecast
  (below) keep their metric limits. A warning's own text stays as the
  service wrote it (the NWS's in US units, MeteoAlarm's in metric).
- The MFK: in Now and 5 days, on to the next view; in Warnings, up and down
  the text.
- How often: when the app opens, with Update, then every 15 minutes while
  the app is open and the screen is lit; not in the background, unless you
  turn the notices on (below). The app and the web page share an answer for
  2 minutes.
- What is sent: your position rounded to 0.1 degree (about 11 km), the
  screen's language and the firmware's name and version
  (`OpenX6X00/0.3.12`); never your callsign. The warnings of a country or an
  area are matched to your position itself on the radio.

Where the data come from; the bottom line of the app and the web page name
each source of what they show, as their terms ask:

| What | From | Terms |
|---|---|---|
| the weather now, the forecast, the time zone | [Open-Meteo](https://open-meteo.com/) | free for non-commercial use; the data under CC BY 4.0, "Weather data by Open-Meteo.com" |
| the place's name (town, region, country) | OpenStreetMap's [Nominatim](https://nominatim.org/) | © OpenStreetMap contributors, ODbL. Asked only when you open the app or the page, or press Update, never on the 15-minute timer; at most once a second; one request for each 0.1-degree square, kept for good in `/mnt/meteo/places.json` (the last 100). Without a name, the locator is shown |
| warnings in the US and its territories | the US National Weather Service (api.weather.gov) | public domain; the warnings for the point itself |
| warnings in the 38 countries of MeteoAlarm (most of Europe, and Israel) | [EUMETNET – MeteoAlarm](https://www.meteoalarm.org/) | CC BY 4.0. Times may lag meteoalarm.org, where the latest warnings are |
| warnings in Argentina | SMN, the Servicio Meteorológico Nacional (its CAP feed) | CC BY 4.0 |
| warnings in Brazil | INMET, the Instituto Nacional de Meteorologia (its Alert-AS feed) | may be reproduced with the source cited |
| warnings elsewhere | worked out on the radio from Open-Meteo's forecast | not official |

- The country whose service is asked: where you are, as OpenStreetMap names
  it (the radio abroad), else the one set on the radio.
- A warning's text, areas and times are shown as the service gives them, in
  its language: MeteoAlarm's in the screen's language where the country
  issues one in it, else in English. The level's colour (yellow, orange,
  red) is the service's level; the NWS's levels show as its severity
  (Moderate, Severe, Extreme).
- MeteoAlarm names areas, not positions: the place's own warnings are those
  whose area is your town, county or region as OpenStreetMap names it; the
  country's other orange and red ones are listed as nearby (at most 12), its
  other yellow ones are left out. Until the place's name is known (looked up
  once, on the first opening with the internet), none count as the place's
  own.
- SMN's and INMET's warnings come with their areas as polygons: inside one
  the warning is the place's own, within 150 km it is nearby. Each warning
  is fetched once and kept in `/tmp` (gone at power-off).
- Uruguay: INUMET publishes its warnings on its website only, with no data
  service and no terms for their reuse, so the radio works them out from
  the forecast there.
- Worked out from the forecast, for today and tomorrow: gusts of 65 km/h or
  more (orange from 90, red from 120), 50 mm of rain or more in the day
  (orange from 100, red from 150), thunderstorms (yellow), thunderstorms
  with hail (orange), a high of 36 °C or more (orange from 40, red from 44),
  a low of -12 °C or less (orange from -20), a UV index of 11 or more
  (yellow). Each says *from the forecast*: they are not official warnings.
  When the country's service does not answer, the app works them out too
  and says so.
- `/mnt/meteo/nominatim.url`: one line, another Nominatim server's address
  (`https://...`) to ask in its place, or `off` to ask none (the locator is
  shown instead).
- The web configurator has the same as Operating > Weather: now, five days
  and the warnings in the browser, with a **Place** box for a look somewhere
  else by its locator (empty: the radio's position, as above). It asks while
  the page is open and in view, every 15 minutes. The country and the QTH
  locator are set on the radio only. **Units** there is the radio's Weather
  units: changed on the page, it changes on the radio too.
- The answers are kept in `/tmp`: `x6100-meteo.json` (the app's and the
  page's), `x6100-meteo-web.json` (a locator typed on the page).
- After the CX8ANM edition of OpenX6X00 (condoruy), whose Meteo app this is.

#### Warning notices

APP > Weather > Notices (Off by default; the setting `meteo_alerts`) lets the
radio check the warnings where it is in the background and tell you of a new
one on any screen:

- The check: 2 minutes after the start, then every 30 minutes, for the same
  position as the app (GPS, phone, locator, else the country's capital). It
  asks Open-Meteo (two days of forecast) and the country's warning service,
  never Nominatim, so a place's name it has not looked up before is not
  known to it: MeteoAlarm's warnings then count only once the app has been
  opened there. No check while the app is open (it asks itself). With the
  notices off, nothing is asked in the background.
- A notice is a warning for the place itself: from the country's service
  yellow and up (NWS: Moderate and up), worked out from the forecast orange
  and up. It shows for 10 seconds in the message box ("Weather warning.
  Yellow: ..." and under it "Mon 16 15:00 to Tue 17 09:00 CET"), one at a
  time and each once: only while receiving (never in TX, while the tuner works or during
  an SWR scan), with the screen lit, and not while APP > Weather is open.
  One that must wait shows when it may.
- Each warning is shown once: those shown, and those the app has shown you,
  are kept in `/mnt/meteo/seen` until the warning is over (one without an
  end for 3 days), so a restart does not show them again.
- The bottom line of the app says when the notices are on; so does the web
  page.
- The message box, not a window: it never takes the keys or covers the
  buttons, and goes by itself.

## Bluetooth

### Bluetooth headphones

Radio RX audio to A2DP headphones. Everything is in Settings > Bluetooth:
pairing and connection in DEVICES, the audio switches in HEADPHONES.

1. Switch Bluetooth on, put the headphones in pairing mode and press Scan
   (16 s).
2. An MFK press on a device marked *new* pairs, trusts and connects it; it
   also opens the pairing window (the Pairing switch counts down). What it is
   doing, or why it failed, shows on the Activity row. On a paired device
   the menu offers Connect / Disconnect, Connect at startup and Forget.
3. HEADPHONES, with the headphones connected:

| Option | What it does |
|---|---|
| RX to headphones | a PulseAudio loopback from the radio RX audio (`alsa_input.platform-sound.stereo-fallback`) to the headphones |
| Volume | the headphones sink volume |
| Mute speaker | AF volume and TX monitor 0 while the headphones are connected, back to the previous values when they disconnect. The AF volume does not change the audio sent to the headphones. |

- On the radio's own Bluetooth only A2DP is used, on both radios: HFP/HSP
  (SCO) gives no audio on the X6100's chip and drops the WiFi, so PulseAudio
  has no headset backend (`rootfs/etc/pulse/system.pa.d/btaudio.pa`). A
  headset's mic needs a USB dongle: see
  [A headset's mic on the air](#a-headsets-mic-on-the-air).
  The same file stops PulseAudio from looping a phone or tablet that
  connects for CAT (it also appears as an A2DP source) into the radio TX
  audio.
- The headphones get mono audio, like the radio's, with about 0.4 s of delay;
  it can grow to 0.7 s when the link is busy.
- CW: the headphones get the receiver's audio, which the base cuts while it
  keys. The X6100's base puts its sidetone in at full scale, so the
  headphones hear it, that much late. The X6200's base puts it in at the KEY
  Volume's level, about -89 dBFS at Volume 10, so the headphones hear next
  to nothing of your keying (#192). For your own sidetone on an X6200, turn
  Mute speaker off: the radio's speaker plays it.
- WiFi runs at 20 MHz only, so it leaves more of the band to the headphones.
- Bluetooth keyboards (for [CW from the keyboard](#cw-from-the-keyboard)) are paired the
  same way: Scan also finds keyboards, marked *keyboard* in the list (one
  that never sends its name shows as *Keyboard* and its address). After the
  MFK press, press the keyboard's pairing key when asked; if it asks for a
  code, the code to type (then Enter) shows on the Activity row. A keyboard
  that takes a new address at each pairing is found again by its name.
  To reconnect at startup, press MFK on the paired keyboard and turn on
  **Connect at startup**. The radio waits for a stable external power
  reading before trying, whether you use the built-in Bluetooth or a USB
  dongle. On battery you can still choose **Connect** or wake the keyboard
  to let it reconnect by itself.
- Pairings are kept in a backup on `/mnt` (`backups/bluetooth.tgz`) and
  restored at the first start of a new image (`S39btpairings`), so it does not
  forget them. A radio that has pairings of its own keeps them as they are.

> **WiFi and Bluetooth share one chip.** With both on, the headphone audio can
> skip, WiFi slows down and the chip sometimes resets. The built-in WiFi is
> weak anyway: for the web configurator and the TCI server a cable works better, a
> USB Ethernet adapter ([Ethernet](#ethernet)) or a phone on
> [USB tethering](#usb-tethering).

#### A headset's mic on the air

Where: Settings > Bluetooth > ADAPTER > USB dongle, HEADPHONES > Mic and Mic
gain, and BUTTON PTT.

With a USB Bluetooth dongle in the X6100's USB-A port or the X6200's HOST port
and USB dongle on, a headset or a speaker-microphone is used hands-free (HFP):
you hear the radio in it, and its mic goes on the air, with its own button or
with the PTT key on the radio's side. From OlivLoze's fork (F4OLI).

- USB dongle is off by default: the radio's own Bluetooth, as always,
  whatever is plugged in. On, a dongle plugged in takes over from the
  radio's own Bluetooth for everything (headphones, the CAT phone,
  keyboards), and the chip's Bluetooth is let go (`bt-dongle`), which leaves
  the chip to its WiFi. Plugged in while the radio runs, the dongle takes
  over within seconds; unplugged, the radio's own Bluetooth comes back at
  once (`98-bt-dongle.rules`), and so it does when USB dongle is switched
  off. The note beside the switch says which one is in use: *the radio's
  own in use*, *in use, the radio's own off*, *not plugged in*, or *not
  recognised, no mic*.
- Never hands-free on the radio's own Bluetooth: that audio link gives no
  audio on the X6100's chip and drops its WiFi. So the radio looks each time
  at what an adapter is and where it sits:
  - X6100: its own is the one on the processor's MUSB host, a dongle any
    other USB one.
  - X6200: its own is the one that is a WiFi adapter too, or that has its
    chip's USB id (0bda:d723); a dongle is one in the HOST port that is
    neither. So take a dongle for Bluetooth alone: one for WiFi and Bluetooth
    counts as the radio's own (*not recognised*).
  - What fits neither is *not recognised*, and no headset is used hands-free
    on it. `bt-dongle list` (over SSH) says what each adapter is taken for.
- Pairings belong to an adapter: pair each device once on the dongle. Those
  paired on the radio's own stay paired there, for when the dongle is out.
- A headset with a mic goes hands-free by itself when it connects;
  headphones without one stay on A2DP. Hands-free audio is voice quality,
  16 kHz (mSBC) where the headset has it and 8 kHz otherwise, the RX audio in
  the headset too. With Mute speaker on, the radio's speaker is quiet
  meanwhile. In DEVICES it has the tag *TX mic*.
- VOL is the headset's volume while it is connected, as for A2DP
  headphones. It does not change the mic's level on the air.
- Mic: *hands-free*, side PTT or its button (either sends it), or why there
  is none: *with a USB dongle only*, *no dongle plugged in*, *dongle not
  recognised*, *none: music only (A2DP)* (a headset without a mic), *no
  headset*.
- Mic gain, -20 to +20 dB, -6 by default: the headset mic's level on the
  air, taken as it plays, so it can be changed while on the air. Turn it
  down if the ALC climbs: on F4OLI's radio a headset at 0 dB drove it to
  7.6 on a dummy load.
- The PTT key on the radio's side keys the radio with the headset's mic,
  sent as an app's audio is (the modem): the screen says `TX: MIC BT`. The
  radio's own mic is not used for that TX. Let go of the key and the radio is
  back on receive, after a long hold too.
- The headset's own buttons are a PTT beside that key (BUTTON PTT):
  - A headset's call button: one press keys its mic, the next lets go. There
    is no switch for it. It needs the card image that came with this function
    (image level 5): on an older one the headset never tells the radio of it.
  - A speaker-microphone's PTT button: on the air while you hold it, for one
    whose Bluetooth name starts with "KST", without a switch. It presses
    rewind as it goes down and lets go of rewind as it comes up. The radio
    hears these over the remote control link for music, which it opens by
    itself; no music goes over it. Its fast forward, if it sends one, keys
    nothing.
  - PTT on play/pause (off by default): the play/pause button does the same
    as the call button, for a headset that has only that one.
  - PTT on fast-forward / rewind (off by default): on any other headset, fast
    forward keys its mic and rewind lets go; fast forward again goes on. For
    a headset whose skip buttons you want as a PTT. The banner says *rewind
    to stop*. While it is on, the radio keeps the remote control link of the
    headset in use open, as for a "KST" one. Off, fast forward and rewind key
    nothing: on most headsets and music speakers they skip music. A "KST"
    speaker-microphone's PTT button works the same with this switch on or
    off.
  - Another device's buttons key nothing, such as a music speaker's beside
    the headset. A music speaker that has a mic and is itself used hands-free
    keys only with a switch on: its play/pause with PTT on play/pause, its
    fast forward and rewind with PTT on fast-forward / rewind.
  - Safety stop (30 s to 5 min, 2 min by default): a TX keyed with a button
    lets go by itself, counted down in a banner under the TX panel.
  - Last press shows the key the radio heard last, whether it keyed or not:
    *call button*, *play/pause*, *fast-forward* or *rewind*. A
    speaker-microphone's PTT button shows *rewind*; letting go of it is not a
    press. A way to see what a headset sends without going on the air.
  - A press always lets go of a TX a button keyed. From receive it keys
    nothing, and the screen says why, while the headset has its mic muted, in
    CW, without a hands-free mic, or with an internet voice app open (Zello,
    SVXConnect). While an app is on the air (FT8) it does nothing. Several
    presses seen at once (the screen held up for a moment) key nothing: press
    again.
- The headset gone while you talk lets go at once, whatever keyed it (`PTT
  off: the headset is gone`): its Bluetooth link down (switched off, out of
  reach once Bluetooth gives the link up, disconnected or forgotten in
  Settings > Bluetooth, the dongle pulled out, the Bluetooth service stopped),
  or its audio closed while it stays connected. The TX stays off when the
  headset comes back: a press made before, or a PTT button still held, keys
  nothing, a new press does. The radio letting go another way (the SWR
  protection, the end of the band) lets go too. A press where the radio may
  not transmit keys nothing, as for any TX.
- The hand mic's PTT keys with the hand mic, as before; so does
  CapsLock+Space on a keyboard. In CW the side key keys the carrier, as
  before. A press while a voice message plays stops it, as the PTT key does;
  while an app is on the air (FT8) it keys nothing and the app's
  transmission goes on.
- Without a headset hands-free, or with USB dongle off, the side PTT key does
  what it always did.
- Tried on F4OLI's radio with a dongle and a headset: clean RX audio and mic,
  WiFi unharmed, the ALC on a dummy load as above. OpenX6X00's take of it
  (the USB dongle switch, the call and PTT buttons, the fast-forward / rewind
  switch, all of it on the X6200) has been tested on a PC only.

### Bluetooth CAT

`btcat` (`btcat/btcat.c`) opens the real CAT UART (`/dev/ttyS2`) and
bind-mounts a pty over it, so the GUI talks to btcat. USB CAT and up to 3
Bluetooth clients share the CAT port: one request at a time, replies go back
to whoever asked, transceive frames (dst `0x00`) go to everyone.

Where: Settings > Bluetooth (ADAPTER and BLUETOOTH CAT cards).

| Option | What it does |
|---|---|
| Bluetooth | adapter power |
| Pairing (3 min) | visible and pairable for 3 minutes, then off by itself; the label counts down |
| Clients | Bluetooth CAT clients connected now, or "bridge not running" |

CAT accepts paired devices only (RFCOMM security level medium): a device in
range that has not paired cannot open the port. Outside the pairing window
the radio is hidden, not pairable and its pairing agent refuses every
request; paired devices still connect. To pair a phone or PC once: switch Pairing on, then pair from
the phone or PC within 3 minutes (Just Works, no PIN). When the window closes
the new devices are marked trusted and the pairings are saved on `/mnt`.
Pairing a keyboard or headphones from the device list opens the window too.
On Linux: `rfcomm connect /dev/rfcomm0
<BT-MAC> 1`, then use `/dev/rfcomm0`. On Windows and Android the paired
device exposes an outgoing COM/SPP port. Log files: `/tmp/btcat.log`,
`/tmp/btcat-setup.log`. Connection details: [reference](#bluetooth-cat-connection).

### TCI over Bluetooth

The [TCI server](#tci-server) is also offered over Bluetooth, for a device
that has no network to reach the radio by: the VFO-Knob's Bluetooth
firmware. The knob tunes and keys the radio and transmits its microphone; the
radio's speaker plays the receiver, as always.

- **The service:** "OpenX6X00 TCI", a Bluetooth serial port (RFCOMM) on
  channel 22, with service class UUID
  `1d21eea1-57bf-4f53-9ad6-721d624f2e67`. A device looks it up by that UUID.
  Bluetooth CAT keeps channel 1.
- **What runs over it:** the same TCI WebSocket as over the network, opened
  with the same HTTP upgrade request. A device that sends no `Origin`
  header is taken for a TCI program, not a browser page.
- **Paired devices only:** the link must be encrypted, so a device that has
  not paired can't connect.
  - Pair once, in the pairing window, as for CAT: Settings > Bluetooth,
    Pairing, then pair from the device within 3 minutes (Just Works, no PIN).
  - Afterwards the device connects whenever it likes, also after a restart
    of either, without the window.
- **Asked before it transmits:** it is a client like one on the network,
  known by the device's address. Its first key brings up the question on
  the screen: "Bluetooth AA:BB:CC:DD:EE:FF (its name) wants to transmit"
  (see [Ask before TX](#tci-server)). Always keeps that address in the
  TCI page's Allowed list.
- **TCI's own switch:** turning TCI off (Settings > General > TCI SERVER,
  or System > TCI on the web configurator) closes and refuses Bluetooth
  connections too. Listen only applies to them as well.
- **The PTT when the link goes:** Bluetooth notices a link that died
  without a word (the knob carried out of range) only after its own timeout
  of up to 20 s. So the radio ends a Bluetooth client's transmission:
  - at once when the link or the WebSocket closes;
  - after 0.5 s without its TX audio, when it keys with its audio;
  - after 5 s without a word from it otherwise (the radio pings it every
    2 s);
  - after 3 minutes on the air, as for every client.
- **Up to 4 TCI clients in all**, over the network and Bluetooth together.
- **Log:** the TCI lines in the GUI's log (`tci: Bluetooth ... connected`),
  and the service in `/tmp/bt_pair.log` (`tci: service registered`).

### A PC on Bluetooth

When a PC (or a phone) pairs with the radio it gets:

- CAT, over the radio's Bluetooth serial port ([Bluetooth CAT](#bluetooth-cat)).
- An audio output: the radio as a Bluetooth speaker (A2DP). It plays
  nowhere, on purpose: the radio drops what is sent to it, so the sound of a
  PC or a phone can't end up in the TX audio (see
  [Bluetooth headphones](#bluetooth-headphones)). If the PC made the radio
  its speaker, pick the PC's own speaker again.
- No audio input. A PC makes a Bluetooth microphone from the headset profile
  (HFP/HSP), and the radio does not offer it: on the X6100's WiFi/Bluetooth
  chip, SCO (the link the headset audio goes over) gives no audio and drops
  the WiFi.

For a program on the PC, use the USB cable (the radio's USB sound card and
CAT; the CAT settings are in the [reference](#bluetooth-cat-connection)) or
the [TCI server](#tci-server): CAT and audio both ways over the network, on
WiFi or better on [Ethernet](#ethernet).

## Speech

The radio can say what it does, for blind and low-vision operators: every
key, knob, F-key page, window, list, setting and message. It is off by
default. With feedback off, only [Mic Shy](#mic-shy) loads the voices for
practice. The work is Jimr9's (OpenX6X00 Speech Access).

Turning it on without seeing the screen: hold the DFN key. Each hold goes one
step, and says which: "Speech when the screen is off", "Speech always",
"Speech off. Hold D F N for speech again". The same choice is Settings >
Voice > Voice mode. (Holding DFN is the long-press action of that key on a
radio that never set another one: Settings > Keys > FRONT KEYS, LONG PRESS,
action Speech mode.)

- Screen off only: silent while the screen is lit, spoken once it is dark,
  for the operator who saves the battery with the screen off.
- Always: spoken whatever the screen does. In this mode a short press of the
  power key reads the screen aloud instead of switching it off and on: the
  frequency, mode, VFO, band, time and battery on the main screen, the open
  window and its F-keys elsewhere. A key or a knob that wakes a dark screen
  then also does its work at once; without speech the first press only wakes
  the screen.

What is spoken:

- The frequency after the main knob comes to rest, as megahertz and
  kilohertz ("14.074"), and the band on a band key.
- A key: what it switched and to what. An F-key page: its name and its
  buttons. An F-key press: the button, and its new value.
- VOL and the MFK: the control's name once, then its values alone while the
  knob turns, the name again every few values (Name repeats).
- A window: its title, then the control the knob lands on with its kind and
  value, a list's row with its place ("3 of 12"), and what a control is for
  where the name does not tell.
- Messages on the screen. One that comes up during a transmission is said
  once the radio is back on receive.
- Decoded text (CW, RTTY, PSK, Olivia, NavTex), a few words at a time, with
  Read decoded text on. Callsigns and locators in FT8 and JS8 rows are
  spelled.

Never on the air: nothing is said during a transmission, a tuning cycle or
an SWR scan, and what is being said is cut off as the radio keys. Nothing is
said while the recorder runs or a voice message is recorded.

Where it is heard: the radio's speaker or wired headphones; with Bluetooth
headphones connected, in those. While it speaks, the receiver's audio makes
way for it and comes back after.

Settings > Voice:

- Voice mode: Off (default), Screen off only, Always.
- Voice: SLT or CLB (female), Alan or BDL (male), all English. A change says
  the voice's name in that voice.
- Rate, Pitch, Volume: 50 to 150 % of the voice's own.
- New speech interrupts (default on): a newer announcement cuts the one
  being said. Off, a new one is dropped while one is said, and a knob's
  value is said one second after it stops.
- Read decoded text (default on).
- Interrupt delay (default 100 ms): how long a knob must rest before its
  value is said. Tuning delay (default 1000 ms): the same for the main knob.
- Name repeats (default 5): after how many values a control's name is said
  again; 0 says the name every time.

The texts are spoken in English, whatever the GUI's language: the voices are
English ones.

Speech needs a card image that has the synthesizer (RHVoice, with the four
voices: about 25 MB). An update from the radio's screen or over SSH brings
the settings and the Voice tab but not the voices; with an older card image
the tab says so and the DFN key held shows "Speech is not on this card
image". Write the newer card image to hear it.

## Themes

Every colour of the GUI comes from a role (background, button, selected row,
header text, OK, TX, ...). A theme gives each role a colour, plus corners,
borders, gradients, the font and the waterfall palette.

Where: Settings > Display > INTERFACE > Theme (also on the web
configurator's Display page). The new theme applies at once, with no
restart.

| Theme | Look |
|---|---|
| RF.Guru | default: near-black surfaces, gold for what is on, electric blue as the second accent |
| Classic | black, grey keys, the look of a classic transceiver with its own Hack font |
| Outdoor | for the sun: light, black text, grey waterfall, S-meter in one grey gradient |
| Outdoor-Negative | Outdoor with the lightness inverted: dark, white text, the hues kept |
| VISION | for weak eyes: big type, white digits on dark grey, orange for what is on, aqua frames; the S-meter on a row of its own, always bars |
| Black Metal | designed by 2E0JFS: two rows of state on top (ATT PRE, NR NB DNF, AGC, SPL ATU, RIT XIT; mode, filter, BW, IF, STEP, scope span), S/SWR/ALC scales beside a big frequency with the 10 Hz digits smaller, the other VFO and an A/B badge, the span edges in the spectrum, the buttons in capitals at the state rows' size; brushed grey panels, cyan for the tuned digit, Roboto |
| Total Black | designed by 2E0JFS: Black Metal on pure black with a thin grey top border on each button |
| 1bit | black on one white, like a monochrome LCD: every pixel ink or paper, a pixel font, inverted boxes for what is on or selected, the frequency in big pixel digits, the S-meter as segments, the spectrum as black bars, the waterfall as dots (the stronger, the denser); its own font and icons |
| Amber Trey | designed by OM0WT: an amber segment LCD over everything above the bottom buttons: the bar graph with the S, SWR/CMP and RF/ALC scales and a CW tuning aid, the filter graphic with the notch, the VFO in use in seven segments with VOX, ATU, RIT, XIT, SPLT, AGC, ATT, PRE, NB and NR under it, the other VFO in fourteen segments, the lock, A and B for which is which, TX for the one that sends, and the mode icons. Under it a spectrum strip, shown whatever Settings > Display > Spectrum says, and under that the power, IF, the time in UTC (not the local time the other themes show) and the voltage; in CW, while sending and for 10 s after decoded text, the strip takes the left half and the text runs in fourteen segments on the right. The buttons 36 px high with one line of text (an action's two lines joined with a space), a line between them, no frames; Roboto, its own font |
| your files | `/mnt/themes/<name>.json`, or a folder `/mnt/themes/<name>/theme.json` with PNG images |
| in the source, to copy | the source's `themes/` folder ([themes/README.md](../themes/README.md)): Holo and Material 3 (theme files), and two folders designed by Trey (rewtraw): Codec (green phosphor boxes with corner brackets, its own font, the S-meter as a SIGNAL bar) and Ops Room (amber operations-room frames, a 7-segment clock with the battery's time left, a hexagon S-meter, a red TRANSMIT band while sending). Copy one to `/mnt/themes/` |

- A theme file sets only what it changes; the rest comes from its `base`
  theme.
- A folder theme can draw the background, the buttons (normal, active,
  disabled, page), the top bar, the frequency strip, the app windows and the
  encoder LED with PNG images, 9-sliced to the size of each surface.
- The RS theme (another maker's remote-control look) no longer comes with
  the image: it is cut from a screenshot of that software. `themes/make_rs.py` in the source still
  makes that folder from such a screenshot, for personal use. A card that has
  `/mnt/themes/RS` from an earlier version keeps it.
- Legacy is kept in the code but not offered in the menu.
- File format, images and the list of roles:
  [docs/THEMES.md](THEMES.md).

Button text. Each theme writes the bottom buttons in one text size, on every
page and in the apps: the page button, an action and a name over its value
alike. Black Metal and Total Black write them in capitals at the size of their
state rows, a name and its value on one line where it fits ("VOLUME 30") and
the name over the value where it does not; a unit after a number keeps its
case ("2950 Hz"). A text too wide for its button takes the biggest smaller
size it fits in. Amber Trey writes every text on one line, an action's two
lines joined with a space. VISION and the walkie screen's buttons fit each text
to its button instead. A theme file sets the size and the capitals with
`btn_text_size` and `btn_caps`.

Encoder LED. In Black Metal and Total Black the line across the top of a bottom
button is amber for VOL and cyan for MFK. It is brightest on the control each
knob adjusts now. In RF.Guru, Outdoor, Outdoor-Negative, Classic and VISION
the current control has a red bar on the left edge. In 1bit its bar is solid
and twice as wide. A theme file can also supply LED images. See
[Buttons and knobs](#buttons-and-knobs) and [theme files](THEMES.md).

In Settings > Display > INTERFACE > Font, choose Hack (default), Roboto
or DejaVu. Hack Regular is a monospaced font by Source Foundry
([licence and notices](../src/fonts/LICENSE-Hack.txt)). Older settings
that selected Sony Sketch or Arial now use Hack.

## Web configurator

A small web server (vendored in [webserver/](../webserver/), Python/bottle) runs
on the radio on port 80. Open `http://x6100.local/` (or `http://<radio IP>/`)
from any browser on the same network. The radio picks up changes within a few seconds.

A change is taken only from a page opened by one of the
[radio's own names](#the-radios-own-names): its address, `x6100.local`
(`x6200.local`, or the [network name](#network-name) you gave it), its name
in your network's domain (`x6100.home.lan`), a name you added on the Network
page, or its Tailscale name (the full `*.ts.net` one, or the short one on your
tailnet). The same goes for the Files page (your mail, logs and recordings)
and the Backup download (the WiFi passwords, with WiFi ticked), and for the
connections of the Panel and the Remote page (the Panel's sound too). Opened
by another name, the pages show the settings but do not save them, the Panel
and the Remote page do not connect, and they say by which name the page was
opened, by which names it works and where to add that name: a web site can
point a name of its own at the radio (DNS rebinding), and through your browser
it could otherwise change settings, download your files or key the
transmitter. Logs > Export and the
Gallery's ZIP download hold no secret and work by any name; TCI programs, which
are not browsers, connect by any name as before.

The menu has General and six groups:

| Group | Page | Does |
|---|---|---|
| | General | index of the pages |
| Remote | Panel | the radio's own controls in the browser, for a touch screen (see [Browser panel](#browser-panel)) |
| | Screen | the radio's screen live, its keys and knobs, the audio both ways (see [Browser remote](#browser-remote)) |
| | Tailscale | Enabled, status, Log in to Tailscale, the radio on your tailnet, Log out, and Funnel (see [Tailscale](#tailscale) and [Tailscale Funnel](#tailscale-funnel)) |
| | WireGuard | Save or remove a configuration, switch the tunnel on or off and check the last handshake (see [WireGuard](#wireguard)) |
| Apps | FT8 | the radio's FT8 app: its own waterfall with the calls of each slot, the stations on a map, the band's decodes, the QSO under way, the app's buttons and its next message (see [FT8 in the browser](#ft8-in-the-browser)). Select **Open** to start FT8 (see [Browser apps](#browser-apps)) |
| | JS8 | the radio's JS8 app: its own waterfall with the calls heard, the stations on a map, the band's messages or the stations heard, the conversation with a box to write, the app's buttons (see [JS8 in the browser](#js8-in-the-browser)) |
| | WeFax | the radio's WeFax app: the chart live as it comes in, open and close, RX Auto or Cont, Auto Plan, Save now, Clear, the stations, the last charts (see [WeFax in the browser](#wefax-in-the-browser)) |
| Frequencies | Bands | band edges, default modes and TX shifts ([TX shift](#tx-shift)); the band plan the radio uses, whose region 160m, 80m, 40m SSB and 6m follow unless edited ([Band plan](#band-plan)). A band may overlap an inactive broadcast band (80m to 4 MHz over Broadcast 75m): the radio takes the band |
| | Digital modes | add, edit and delete the FT8/FT4, JS8, WSPR and FT2 frequencies, and your own for PSK, Olivia and JTTY in the place of their built-in ones; a card shows what the band keys of those three step through, with the band plan ([Frequencies of PSK, Olivia and JTTY](#frequencies-of-psk-olivia-and-jtty)); WSPR band hopping: Hop and each band's Off, RX or RX+TX, set live (see [Band hopping](#band-hopping)) |
| | Markers | search the current plan’s calling marks, manage personal waterfall labels and import or export CSV (see [Waterfall](#waterfall)) |
| | Memories | MEM 1-9 slots and named [channel lists](#channels) with JSON import and export. Opens sets the app to launch on recall (RTTY, WeFax, NAVTEX, SSTV) |
| Operating | Cluster | DX cluster servers, filters and alerts (writes `/mnt/cluster.conf`) |
| | Field Ops | [GMA live logging](#gma-live-logging), QRZ Logbook profiles (three callsigns with their API keys, the active one), Upload every QSO ([QRZ Logbook](#qrz-logbook)), [World Radio League](#world-radio-league) automatic upload and history, HOTA key, WWFF key, update the reference lists, download the activation logs |
| | [eQSL](#eqsl) | Direct upload to eQSL.cc, credentials, QTH nickname by station callsign, Test connection and Send now |
| | Wavelog | every logged QSO to your Wavelog: URL, API key, station profile (one, or Automatic by the radio's callsign), connection test, Send now; the live link: Show the radio in Wavelog, Radio name, Tune from Wavelog, the radio's address for Wavelog, Wavelog in the browser (writes `/mnt/field/wavelog.conf`, see [Wavelog](#wavelog) and [live link](#live-link)) |
| | Winlink | Winlink email over HF with Pat and ARDOP, or Mercury, XARA or VerityRF (experimental): Enabled, callsign, locator, the Winlink password (write only, and where Pat's is set), the modem, ARDOP's, Mercury's or XARA's bandwidth, Mercury's version (Legacy 1.9.25 or Current 1.9.27), the VARA HF licence tick box (XARA's full speed; the radio does not check it), the status and Open the mailbox (Pat's page on port 8080), the radio before a connection, the last connection with what to do next, and the logs as a download (writes `/mnt/winlink.conf`, see [Winlink](#winlink)) |
| | GhostNet | GhostNet's nets of the next 7 days in UTC and the radio's own time, the reminder and the nets it is for, the own net, the regional group, the two translation switches, the messages JS8 heard and sent there with their translations, the stations heard, a short guide (writes `/mnt/ghostnet.conf`, see [GhostNet](#ghostnet)) |
| | CW messages | the MSG > CW messages: add, edit, delete (1-64 characters) |
| | Macros | the PSK31, Olivia and JTTY macros (add, edit, move up, delete) and the JS8 INFO and STATUS answers (see below) |
| | Logs | every QSO on the radio, day by day: edit, delete, export as ADIF or CSV (a QSO deleted or edited here is so in the worked-before list of FT8, FT4 and JS8 and in `ft_log.adi` or `js8call_log.adi` too); Worked before: the QSOs that list has besides (imported, or deleted by v0.3.12 or older), counted and forgotten on request; the text of the keyboard modes, a file a day: read, download, delete (see [Text log of the keyboard modes](#text-log-of-the-keyboard-modes)) |
| | Internet radio | the [Internet radio](#internet-radio)'s favourites: add a station by its name and stream address, edit, move up, delete; whether this card image plays more than MP3 (writes `/mnt/iradio/favorites.tsv`) |
| | Zello | the [Zello](#zello) app's account (user name, password, the developer key's Issuer and Private Key: only Set or Not set shown again, the user name as its first two characters), Clear account, Test (logs on to zello.io and off again), and the channels, one a line (writes `/mnt/zello`, for root alone; the account not in a Backup and not on the Files page, the channels in the Backup's Apps' lists) |
| | SVXConnect | the [SVXConnect](#svxconnect) app's reflectors, 8 at most, Add and Remove: the name, the protocol, the callsign, the reflector, the auth key (V2, only Set or Not set shown again) or the certificate (V3: Request, Stop, Remove certificate), the talkgroups and the rest (writes `/mnt/svxconnect`; the auth keys, keys and certificates for root alone, not in a Backup and not on the Files page, the settings in the Backup's Apps' lists) |
| | DMR | the [DMR](#dmr) app's network, server, DMR ID and hotspot digits, the hotspot password (only Set or Not set shown again), options and talkgroups, Test (logs in to the server and out again), and On the air (writes `/mnt/dmr`; the password for root alone, not in a Backup and not on the Files page, the settings in the Backup's Apps' lists) |
| | Flights | the aircraft around the radio, as APP > Flights shows them: plot, list, range, a centre by locator (see [Flights](#flights)) |
| | Weather | the weather where the radio is, as APP > Weather shows it: now, five days, the warnings, a place by its locator (see [Weather](#weather)) |
| | SmartCW | SmartCW's own page through the radio, in a new tab on port 8073; in the menu while SmartCW is plugged in (see [SmartCW](#smartcw)) |
| Files | Files | browse and download `/mnt` |
| | Gallery | screen recordings, voice recordings, screenshots, SSTV and WeFax pictures (see below) |
| | Backup | download settings, memories, cluster, TCI server, QSO log, voice messages, your own boot picture, the apps' lists (GhostNet's settings and nets file, the Internet radio's favourites and country, the Zello channels, the SVXConnect settings, the DMR settings; Flights, HF Air Band and CB keep theirs in the settings) (optionally CW trainer and WiFi) as one file, and restore the parts you choose (restored WiFi networks are taken a few seconds after, no restart needed; see below) |
| System | Display | every display option of the radio, a few station options of the other tabs (independent VFOs, the band plan, the WR12, [TX ranges, the own list and TX outside ham bands](#amateur-bands-only) in the Transmitter card), and the [boot picture](#boot-picture) (see below) |
| | Keys | assign short presses, main screen F1 through F5, long presses and hand mic keys, or restore their defaults (see [Keys tab](#keys-tab)) |
| | Time | local and server time; Sync sets the radio clock from the browser's, in the radio's timezone; NTP sync; timezone |
| | Network | the radio's [network name](#network-name), its [other names](#the-radios-own-names), and DHCP or a static address for each [saved WiFi network](#wireless-tab) and the [USB Ethernet adapter](#ethernet) |
| | TCI | enable the [TCI server](#tci-server), set its port |
| | wfview | set the [wfview server](#wfview-server) login and turn the server on or off |
| | SSH | the keys that may log in over SSH: list, add, remove (passwords are not taken, see [SSH](#ssh)) |
| | Update | Check and Install the latest release, install a bundle file, go back to the previous version (see [Updating the firmware](#updating-the-firmware)) |

### Editing, saving, deleting

Every page says what a change is in and when the radio takes it. A card's
title carries "Takes effect: ..." (at once; within a few seconds; at the next
spot, upload, band key or MEM tap; the next time the window opens on the
radio; the screen restarts). Each row of a list (CW messages, memories and
channels, macros, bands, digital modes) says Unsaved as soon as it is edited,
Saving..., Saved, or Failed with the radio's reason, the typed values kept so
they can be corrected or saved again with Save. A row keeps its draft while
another row is saved and while the list is read again from the radio; a bar
in the card counts the unsaved and failed rows and offers Save all and
Discard. A row says Saved only when it holds what the radio confirmed:
while a row is being saved its Save is unavailable, and an edit typed
meanwhile stays, Unsaved, for the next Save. The changes to one list go to
the radio one at a time, each after the answer to the one before, so with
Save all the rows waiting their turn say Saving... On the Bands and Digital
modes pages the row's fields and Close are locked until the answer comes,
and Add is refused, with a message, until the row being edited is saved or
closed. A row the radio changed meanwhile (another browser, the radio
itself) says "Changed on the radio meanwhile": Save keeps yours, Reload
takes the radio's. The browser warns before a page is left with a row
unsaved, failed or still saving.

On the Bands, Digital modes, Memories, Cluster, CW messages, Macros, Display
and TCI pages a save that fails says why: the radio's own reason (an invalid
port, a list that is full), "No reply from the radio in 15 s: reload the page
to see what was saved" (the radio may have saved it), "The radio's web server
could not be reached (WiFi?)" (the browser got no answer at all: the WiFi, a
phone that went to sleep) or "The radio's web server failed (HTTP N)". The
Tailscale, Winlink and Wavelog pages say the same, but wait longer than 15 s:
they run a helper. The other pages (Field Ops, Logs, Network, Time, Update,
Backup) give the radio's reason when it sent one, else only that the save
failed, and wait as long as the browser does.

Display applies each option as it is changed and the row says Applied on the
radio, or Failed with the control back to what the radio has. Forms (TCI,
Network, the cluster filters, the JS8 answers) say Unsaved and enable their
Save once a field differs from the radio's.

Deleting is the same everywhere: the question names what goes (the message,
the channel with its frequency, the band), and for twenty seconds the status
line offers Undo, which puts the entry back where it was. QSO logs and
activation logs cannot be undone and say so, with the advice to export first.

Stored secrets (the QRZ Logbook and WRL keys, the HOTA and WWFF keys, the Wavelog
key, the eQSL, GMA and Winlink passwords) are never sent back to the browser: not shown on
their page, not in any answer of the radio, not on the Files page. Each row
says only Set or Not set. A key or password typed in replaces the stored one,
the row's Clear button takes it away, and a field left empty keeps it. What a
server or a helper program answers (Wavelog's Test, a reference list update,
Winlink's messages) is shown with any stored secret in it replaced by
"(hidden)". The Files page lists the files that hold them (`field/wavelog.conf`,
`eqsl.conf`, `gma.conf`, `qrz.conf`, `hota.conf`, `wwff.conf`, and `backups/`, with the copy of the WiFi
passwords, the SSH host keys and the Bluetooth pairings made at power-off), but
does not download them; take the SD card out to copy them. The Backup download
holds the WiFi passwords when its WiFi part is ticked, as it did: that file is
yours, keep it to yourself. Up to v0.3.10 the Files page downloaded those files
as well.

Gallery: a folder per kind (screen recordings, voice recordings, screenshots,
SSTV and WeFax received and to send) with count and size.

Macros page (Operating > Macros): the macro buttons of the PSK31 and Olivia
windows (up to 12 each, name up to 23 characters, text up to 199, tokens
`<MYCALL>`, `<CALL>`, `<RST>`, `<RSTR>`, plus `<QTH>` in PSK), the JTTY F1-F8
keys (text up to 80, tokens `%M`, `%H`, `%E`) and the JS8 answers to
INFO? and STATUS? (up to 64 characters each). Plain ASCII only. It writes
`/mnt/psk_macros.txt`,
`/mnt/olivia_macros.txt`, `/mnt/jtty_macros.txt` and the INFO and STATUS lines
of `/mnt/js8_texts.txt`. JS8 picks up changes while it is open. Close and
reopen the other windows to see their changes.


- Multi-select (tap, checkbox, shift for a range, all/none); delete the
  selection with one confirmation or download it as a ZIP.
- Upload several pictures into the SSTV and WeFax TX folders (other formats
  are converted to PNG in the browser).
- Convert AVI to MP4 in the browser (HTTPS page only) or on the radio.

Backup page (Files > Backup): the WiFi part holds every saved WiFi network
and the [Ethernet](#ethernet) setting (the files in
`/etc/NetworkManager/system-connections`). Restored, they are taken a few
seconds after the page says Restored, with no restart. A restored one that
replaces the network the radio is on with another profile of the same name
(one from another radio, or from before the radio was flashed again and the
network joined anew) makes the radio leave that network and join the
restored one: the link to the browser drops for a few seconds. A restored
Ethernet setting with another radio's static address moves the radio to
that address; open the web configurator there. A restored network the radio
has saved under another file name (the same network name, the SSID) is
written onto the radio's own profile of it, so the radio keeps one profile
per network; a backup holding a network twice leaves the one joined last.

Display page (System > Display): the options of Settings > Display and a
few station options of the other tabs, applied on the radio as you change
them.

| Card | Options |
|---|---|
| Theme | Theme (the radio's screen restarts with the new one) |
| S-meter | S-meter type (Bars, Needle), Colours (Theme, Scale, Level), Needle lamp; with a preview |
| Waterfall | Waterfall on/off, Mode (Centered, Fixed), Jump at (40%, Passband, Line) and Jump to (Center, Other edge, Scroll), greyed unless Mode is Fixed (see [Waterfall](#waterfall)), Speed (1-5), Auto level, Auto level offset (-15 to +15 dB), Center line, Zoom, Smooth scroll, 3D, 3D colours (Strength, Waterfall, Blue), 3D depth, tilt, floor, range, peaks, glide (greyed unless 3D is on; under Amber Trey 3D off and greyed with them) |
| On the waterfall | Band plan, Plan (Auto or a plan, with what Auto takes and from what; see [Band plan](#band-plan)), Cluster spots, Cluster column |
| Backlight | Brightness, Brightness when idle (greyed with Idle after Off), Idle after (Off, 5-120 s), Button lights (Always off, Always on, Temporarily on), Screensaver (None, Matrix rain), Screensaver after (1-120 min, greyed with None), Rain speed (Normal, Slow, Very slow; greyed with None), Screen off after (0-120 min), Screen always off (the screensaver's rows greyed while it is on); see [Screensaver](#screensaver); Panel stripes fix (see [Panel stripes fix](#panel-stripes-fix)) |
| Receiver | the X6200 only: WR12 on HOST (see [WR12 receiver](#wr12-receiver-x6200)) |
| Transmitter | TX ranges (Ham bands, South Korea, Own list), TX outside ham bands (Settings > TX Cal), and the own list as a text field: Save writes `tx_ranges.conf` and the radio reads it at once, the ranges it took and a line it could not read said under it (see [Amateur bands only](#amateur-bands-only)) |
| Text and info | Independent VFOs, Birdies (Off, Marks, Marks + notch), Mode from band plan, Zoom and step per mode, Step per zoom, Tuning steps from, Tuning steps to (see [Waterfall](#waterfall)), Power display (% + time, Volts, Alternate, % + V; see [battery time](#battery-time)), Low external voltage (Off by default), Callsign (see [Display tab](#display-tab)), Band name from list, Frequency (14.074.000, 14.074000; see [Display tab](#display-tab)), CW tune and WPM (Spectrum, Frequency strip), [CW bar position](#cw-decoder) (Top, Middle, Bottom), 12-hour clock, Icon menus, Knob info, Hide buttons (Off, 3 s, 5 s, 10 s; see [Buttons and knobs](#buttons-and-knobs)), Keep knob lines, Decoder text (Large, Compact), Magnify frequency, Magnify info, TX panel (the radio's Popups TX) |
| Apps | a switch for each app of the radio's APP grid and APP button pages, Show all (see [Apps tab](#apps-tab)) |
| Boot picture | the picture the radio starts with, Upload, Default; kept by the web server, not a Settings option, so it works with the radio's screen down too (see [Boot picture](#boot-picture)) |

HTTPS. The server also listens on port 443, with a self-signed certificate
made on first start (valid 10 years, stored in `/mnt/https/`). The browser
warns about it; accept it (Advanced, then Proceed; Accept the Risk and
Continue in an older Firefox). The browser keeps that for the address it was opened by: by
another one (`x6100.local`, the IP address, the Tailscale name) it asks once
more. The https Panel and Screen page open their sockets on the same port
(`wss://<address>/ws/remote` and `/ws/tci`, which the server hands on to the
GUI), so the one certificate covers them too. Up to v0.3.7 they used ports
50003 and 50004, which Firefox wanted accepted on their own: the page said
"Connection lost" and gave no pairing code
([#58](https://github.com/Guru-RF/OpenX6X00/issues/58)). Since v0.3.9 those
two ports are closed: a Panel or Screen page still open from v0.3.7 says
"Connection lost" until it is loaded again. A certificate that is expired or
not valid yet by the radio's clock (one made while the clock was wrong) is
made anew at the next start, and the browser asks once more. While the clock
is not set (a date before 2026: no network or GPS yet, a clock chip that lost
its time) the certificate is left as it is, and checked again once the clock
is set. In-browser MP4 conversion in the
Gallery only works on the HTTPS page (WebCodecs needs a secure context);
"Convert on radio" works on both.

Server options: `--host`, `--port`, `--https-port` (0 = off), `--cert-dir`,
`--db`, `--cluster-conf`, `--tci-conf`, `--channels-file`,
`--filebrowser-path`, `--debug`; see
[webserver/README.md](../webserver/README.md).

### Boot picture

The picture on the screen while the radio starts, until the main screen
comes: the built-in logo, which draws itself piece by piece, or a picture
of your own. Where: web configurator, System > Display, the Boot picture
card. No SSH needed.

- Your picture: a PNG of 800x480 pixels (the screen's size, landscape), up
  to 2 MB. Choose it and press Upload; it shows from the next start. The
  card shows the picture the radio starts with, with its size and date.
- The page checks the picture before it keeps it and says why when it does
  not take it: another size ("The picture is 1024x600 pixels: the radio
  needs 800x480, the screen's size"), not a PNG (a JPEG renamed), or a file
  cut short or damaged on the way. It also turns down the few kinds of PNG
  the radio's picture reader cannot show safely at the start: an interlaced
  one, a palette one with transparency, or one carrying a lot of embedded
  text or a colour profile. Scale or crop it to 800x480 in any picture
  editor and save it as a plain PNG (interlacing off; for transparency pick
  RGBA, not a palette) and it is taken.
- It fades in as a whole over about 3 seconds, from the colour of its
  top-left pixel; the built-in logo's steps are made for that logo alone.
  With the [boot sound](#audio-tab) on it ends with the sound's last
  character, as the logo does. What is transparent in it shows black. The
  callsign of Settings > Display > MAIN SCREEN > Callsign goes on the
  built-in logo only, not on yours.
- The built-in logo has two versions in its lower corners, not on a picture
  of yours either: SOFTWARE, the one Settings > Info shows, and BASEBAND, the
  [base firmware](#the-x6200s-base-firmware)'s as the base last reported it.
  The base is read after the logo, so a base changed outside OpenX6X00 shows
  one start later. "not known": no base has reported one yet, as at the first
  start with a new card, or none has since the last base firmware write.
- It is kept on the card's DATA partition (`/mnt/bootlogo.png`), so updates,
  which put the built-in logo back with the rest of the system, leave it as
  it is, and so does a new card image that keeps the DATA partition. The
  [Backup](#web-configurator) takes it along (the Boot picture part) and
  Restore puts it back.
- Default removes it: the built-in logo from the next start.
- A picture the radio can't read gives the built-in logo, never a dark
  start. One copied to `/mnt/bootlogo.png` by hand (SFTP) is shown as well;
  if it is of another size or damaged, the card says so, and why. One
  copied over the system's own `/usr/share/x6100/bootlogo.png`, as was done
  before this card, is replaced by every update: upload it on the card.

## eQSL

In **Operating > eQSL**, enter your eQSL username and password. **Test connection** tries the login as typed, before you save. It sends a record without a callsign so it cannot create a card. Switch on **Upload to eQSL** and **Save**. The radio sends new contacts directly to [eQSL.cc](https://www.eqsl.cc/qslcard/ImportADIF.txt) over HTTPS. Wavelog and QRZ have their own switches.

- For one QTH, enter the nickname exactly as it appears in your eQSL profile. Capitalization matters. Leave it empty to let eQSL choose by QSO date.
- For several QTHs, choose **By the radio's callsign**. Enter one pair per line, for example `ON6URE=Home` and `ON6URE/P=Field Day`. The radio uses the station callsign logged with each QSO. If a nickname is missing or eQSL refuses it for the QSO date, that contact waits while the others go through.
- Daily and activation logs share the same upload rules. Only contacts from the time you enable uploads go out. CB contacts stay on the radio. A contact without a mode waits until you set one on the Logs page.
- A few seconds after logging, the display says “eQSL: DL1ABC uploaded” or “eQSL: DL1ABC was already there”. The radio remembers both results and skips that QSO on later reads, even if you edit its report.
- Offline contacts wait in `/mnt/field/eqsl.queue`. The radio retries at the next QSO, about a minute after startup and every five minutes after a connection failure. **Send now** uses the saved settings. **Operating > QSO uploads** lists waiting, sent and refused contacts. Correct a refused record on the Logs page before trying it again.
- The password stays in `/mnt/field/eqsl.conf` on the SD card. Files and Backup exclude it. The page shows only whether a password is set. Leave the field blank to keep it. **Clear** removes it and switches uploads off.

## GMA live logging

Open **Operating > Field Ops > Setup > GMA live logging**. Enter your GMA
username and password, turn on **GMA live logging** and press **Save**.
The switch starts off and goes off at every restart. It is available once
the firmware has GMA's numeric software ID for OpenX6X00 (`LOGC` in
`/etc/x6100-gma.logc`).

- A few seconds after you log a QSO, the radio sends it to the GMA logbook
  over HTTPS. GMA can show it immediately on its spotting services.
  The [GMA logging API](https://www.gma.rocks/doc/index.php?file=logging_api_documentation.md)
  requires your activation reference or the worked station's reference.
  QSOs without either stay on the radio.
- Offline QSOs wait in `/mnt/field/gma.queue`. The radio retries at the next
  QSO and every five minutes after a connection failure. Switching off pauses
  the queue. Switching on resumes it and starts collecting new QSOs from
  that point. **Operating > QSO uploads** shows waiting and sent contacts.
  If GMA refuses a QSO, it stays in the queue while the radio tries the next
  one. Once GMA confirms a contact, editing its report does not send it again.
- The radio stores your username and password in `/mnt/field/gma.conf`.
  Files and Backup exclude it. The page shows only whether a password is set.
  Leave the password blank to keep it. **Clear** removes it and turns live
  logging off.

## Wavelog

Every QSO the radio logs goes to your [Wavelog](https://github.com/wavelog/wavelog) as well, a few seconds after it is logged: FT8, FT4, FT2, JS8, voice, CW and the keyboard modes (the phone's logger, the CW keyboard) and the Field Ops activations, all that the web Logs page lists. The radio's own logs stay as they are. Where: web configurator, Operating > Wavelog.

If Wavelog is on your tailnet, turn on [Tailscale](#tailscale) on the radio
under **Remote > Tailscale > Enabled** and wait for **Connected**. In
**Operating > Wavelog**, enter the server's full Tailscale URL, for example
`https://log.tail1234.ts.net`, or use its Tailscale IP address. Include any
port and path you normally use. A short name such as `log` uses the ordinary
network. Enter the API key for that address and press **Test connection**.
For QSOs, load the station profiles, choose one and turn on **Upload to
Wavelog**. For the [live link](#live-link), turn on **Show the radio in
Wavelog**. Save each section. Saving Wavelog settings leaves Tailscale as it is.
With Tailscale off, posts to the tailnet stop and unsent QSOs wait on the card.

- Set up: the Wavelog URL (the address you open Wavelog with), a read & write API key (Wavelog: your account menu, API Keys, Create a read & write key; in Wavelog 3.1 and later under Legacy API Keys (API v1)), then Load, choose the station profile and switch Upload to Wavelog on. Test connection asks Wavelog for its version and the key's rights, with what is typed, before Save: a read-only key, with which every QSO would be refused, fails the test. Test connection, Load and Send now wait for Wavelog one at a time, their buttons off meanwhile. A Wavelog that doesn't answer gives "no connection" after 20 s; a name lookup the radio's network never answers holds the radio's side longer, and Test connection or Load then says, at 40 s, "no answer in 40 s: check the URL, and that the radio can reach that address". The API tokens of Wavelog's API v2 (wl2_...) don't work yet: the page says so at Test connection, Load and Save. The saved key goes only to the server it was saved with: with the URL of another server (your Wavelog moved), type the key again for Test connection, Load and Save.
- Station profile Automatic: each QSO goes to the Wavelog profile with the callsign the radio logged it with (Settings > General > STATION). With a profile DF8MH and one DF8MH/P in Wavelog, changing the callsign on the radio is all it takes; when several profiles have the callsign, the one Wavelog marks active. A QSO whose callsign has no profile waits, "Wavelog: no station profile for DF8MH/M, 1 QSO waiting", and the others still go; make the profile in Wavelog, then Send now.
- From the moment it is switched on: the QSOs logged before are not sent. To send an older log, import its ADIF in Wavelog (Files, Logs page, Export).
- A CB QSO (a CB callsign on either side, 26AT101: FT8 on 11 m) stays on the radio: Wavelog is an amateur log, with no 11 m band.
- The display says what happened: "Wavelog: DL1ABC uploaded", "Wavelog: DL1ABC was already there" (Wavelog found it as a duplicate), "Wavelog: no connection, 2 QSOs waiting". A failure is shown once, on the QSO that met it.
- Open **Operating > QSO uploads** or **View upload status by QSO** under Wavelog's Status. The page lists waiting, sent and refused QSOs, newest first. It shows the QSO time in UTC, the other station, band, mode and your station callsign. Wavelog remembers sent QSOs for seven days, including duplicates. Opening the page sends nothing.
- Each QSO goes once. The radio tells QSOs apart by the other station, the date and time to the second, the band, the mode and your station callsign: two QSOs with DL1ABC in the same minute, or one as ON6URE and one as ON6URE/P, are two, and both go. Wavelog itself takes a second QSO with the same station, band and mode within 15 minutes, under the same callsign of yours, for a duplicate.
- The mode goes as ADIF 3.1.8 has it: PSK31 and PSK63 as mode PSK with that submode, FT4, FT2, JS8 and JTTY as mode MFSK with theirs, FT8, OLIVIA, CONTESTI, RTTY, CW, SSB, AM and FM as they are. A QSO logged without a mode (by hand in USB-D or LSB-D with no app open, away from FT8 and FT4) waits on the radio: it goes once the Logs page gives it one, so Wavelog never gets it without a mode and then again with one.
- Without a network, or behind a WiFi login page, the QSOs wait on the SD card (`/mnt/field/wavelog.queue`) and go at the next QSO, a minute after the next start, every 5 minutes while some wait, or with Send now on the web page.
- A QSO Wavelog refuses (a record it can't take) goes to `/mnt/field/wavelog.failed.adi` and is not sent again unless it is edited on the Logs page. A refused key stops the upload until a new key is saved; the QSOs wait.
- The Wavelog page's Status card lists the QSOs that wait and those Wavelog refused, with the reason it gave: they are saved on the radio, not accepted by Wavelog. A refused QSO corrected on the Logs page shows as waiting from the next run, and leaves the list once Wavelog takes it. The list has the last 100 refused, from this version on; `wavelog.failed.adi` has them all.
- A QSO edited on the Logs page after it was sent goes again with the next upload. Wavelog adds QSOs and changes none it has. When the QSO's call, date, time, band, mode and own callsign are as they were (a report or a name corrected), Wavelog keeps its own copy, and the display says "Wavelog: DL1ABC was already there, edit it in Wavelog too". An edit of any of those reaches Wavelog as another QSO: it is added ("uploaded"), or, within 15 minutes of the old one with the same call, band and mode, found as a duplicate ("was already there"); either way the old one is to be corrected or deleted in Wavelog by hand. A QSO edited while it waits (no network) goes as it stands then, once; deleted while it waits, it does not go. A QSO deleted on the Logs page after it was sent stays in Wavelog.
- HTTPS is checked against the radio's root certificates. Check the certificate off only for a Wavelog at home with a self-signed certificate.
- The key is kept in `/mnt/field/wavelog.conf`. The Wavelog page says only Set or Not set, Clear takes the key away and stops the upload, and it is not in the Backup. Like the QRZ, HOTA and WWFF keys it is not on the Files page either (up to v0.3.10 anyone who reached the web configurator could download it there). The upload uses Wavelog's API v1 (`api/qso`, `api/station_info`, `api/version`, `api/auth`); QSOs sent through it are not uploaded on to other services by Wavelog at once and get no callbook lookup there.
- By hand: `x6100-wavelog sync`, `x6100-wavelog stations`, `x6100-wavelog test` (one line each, as the other helpers).

### Live link

Wavelog follows the radio, and the radio follows a click in Wavelog: two switches on the Wavelog page, each off by default. Both use the Wavelog URL and the read & write API key saved above them, whether Upload to Wavelog is on or not. Where: web configurator, Operating > Wavelog > Live link.

- Show the radio in Wavelog: the frequency, the mode and the power go to Wavelog (its `api/radio`) as you tune, so Wavelog's QSO form and band map follow the radio. In Wavelog, choose the radio in the radio list of the QSO page or of the band map. The web server sends it, not the screen program: it asks the radio what it is on twice a second, and a post that waits for Wavelog never holds up the radio.
- When it goes: once the value has stayed the same for 1.5 s (the knob stopped), at most one post every 4 s, and the same again once a minute while nothing changes, so that Wavelog doesn't take the radio for gone (its Radio Timeout Warning, 30 minutes unless changed). That is 15 posts a minute at most while you tune, and one a minute otherwise. Wavelog limits nothing unless its admin set a rate limit (`api_rate_limits` in its `config.php`, counted per API key; its example allows 60 a minute for `api/radio` and 30 for the others), and when Wavelog answers "too many" (HTTP 429), the radio waits as long as Wavelog says, up to 5 minutes.
- What goes: the radio's name (the model, X6100 or X6200, unless Radio name says another; Wavelog keeps a radio by its name, so two radios with one Wavelog need two names), the frequency in Hz where the radio transmits, in split the receive frequency too, the power in W as set (up to the digital power cap while a digital app is open), and the mode the quick QSO log would log now: FT8, FT4 or another app's mode, CW, AM, FM, voice as USB or LSB, a data mode with no app open as USB-D or LSB-D (Wavelog shows those as USB and LSB).
- The line under the switches says what was sent last: "14.074.000 MHz FT8, 5 W, sent 14:03:12". With no network, Wavelog down or a WiFi login page in the way, each post gives up after 6 s, the line says "Not sent since 14:02: no connection (...). The radio tries again", the system log gets one line (not one a post), and the radio tries again after 10, 20, 40 and 80 s, then every 2 minutes. A key Wavelog refuses, or a certificate that fails the check: "Wavelog refused it: ... Fix it, then Save"; it is tried again after a Save, or after 10 minutes.
- Tune from Wavelog: a click on a spot in Wavelog's DX cluster or band map (with the band map's CAT connection on) tunes the radio, frequency and mode, nothing else. It never transmits. It is refused while the radio transmits, while the frequency is locked (the lock, or an app that holds the frequency) and where the radio doesn't receive now (a transverter's band with the transverter off); while an app holds the mode, only the frequency changes. The display says "Wavelog: 14.074.0 USB-D" ("- RX only" where the radio may not transmit), control comes back to you at the radio, as with a turn of the knob, from a browser remote or a TCI program, and the page shows the last tune. Tune from Wavelog needs Show the radio in Wavelog: Wavelog learns the radio's address from its posts.
- How it works: with Tune from Wavelog on, each post carries the radio's address for Wavelog (Wavelog's `cat_url`), `<address>/cat/<secret path>`, and on a click Wavelog's page calls `<address>/cat/<secret path>/<Hz>/<mode>`. It is the browser you use Wavelog in that calls the radio, not the Wavelog server: that browser has to reach the radio, on the radio's own network, or from anywhere over Tailscale with Tailscale on that computer too.
- The modes: Wavelog's for tuning, LSB, USB, CW, AM and FM as they are, RTTY, PKT, DIG and PKTUSB as USB-D, PKTLSB as LSB-D, PKTFM as FM (the radio has no FM data mode); any other is refused. Wavelog's DX cluster and band map send RTTY for every digital spot (FT8, PSK31 ...), so those tune USB-D, as the radio's own DX cluster tunes them. Wavelog's DX waterfall on the QSO page sends the mode of the QSO form instead, and FT8 there as USB or LSB (by the frequency): a click there moves the radio from USB-D to USB unless an app holds the mode. Wavelog sends the frequency with a fraction of a hertz at times (1000999.9999999999 for 1.001 MHz): the radio rounds it to the nearest hertz.
- The radio takes that call only with its secret path, only from the page of your Wavelog (the address you open it with in the browser: the Wavelog URL, or Wavelog in the browser when you open it by another name than the radio reaches it by), only by one of the radio's own names or addresses, or the name in the address typed for it on the page, and only for a frequency in the radio's receive range and one of the modes above. Every other page and device gets nothing, and none of its other pages takes more than before.
- The secret path: random, made when Tune from Wavelog is switched on, kept in `/mnt/field/wavelog.conf` with the key, never shown on the page or sent back to the browser (Wavelog has it: that is how it calls). New address makes a new one, and so does switching Tune from Wavelog off and on: the old address stops working at once. Reload Wavelog's page afterwards, as it keeps the address it read until then. Clear (the key) switches both off and drops the secret path.
- The radio's address for Wavelog, empty (automatic): https while the radio's HTTPS server runs (the default), on the radio's Tailscale name while Tailscale runs, else on its address on the network; the page shows which one it is now. With [Tailscale Funnel](#tailscale-funnel) on, the Tailscale name's https is Funnel's, which serves the Panel alone, so automatic then gives the address on the network. Type an address when automatic gives one that the browser can't reach (another name, a port your router forwards): `http://` or `https://`, a name or an address, the port when it is not the usual one, and nothing after it.
- http or https: a Wavelog opened over https (most are) may only call an https address, as a browser blocks a call from a secure page to a plain http one (mixed content). The radio's certificate is its own (see HTTPS under [Web configurator](#web-configurator)), which no browser knows: open the radio's address once in the browser you use Wavelog in (Open it once, on the page) and accept the warning (Advanced, then Proceed); the browser keeps that for the address. The Tailscale name serves the same certificate and needs it once too. A Wavelog opened over plain http (at home, on a NAS) can call either; Wavelog's page tries the other one by itself when the first fails.
- Chrome and Edge may ask once whether Wavelog's site may reach devices on your local network: allow it, or a click does nothing. The radio answers the browser's check for this (Private Network Access) for your Wavelog's page alone.
- Wavelog keeps the last address it was sent: with Tune from Wavelog switched off on the radio it still has it, and the radio refuses its clicks. Wavelog's Hardware Interfaces page (Edit on the radio) clears it there.

## QRZ Logbook

The radio can send each QSO it logs to your QRZ.com logbook by itself, a few
seconds after the QSO is logged. It is off until you switch it on: web
configurator, Field Ops, QRZ Logbook, **Upload every QSO**. It needs a
profile there with its callsign and its Logbook API key, which QRZ.com only
gives with a paid QRZ.com subscription (XML level or higher).

- What is sent: the QSOs logged on the radio while the switch is on. FT8,
  FT4, FT2 and JS8 QSOs, the quick log, the phone's logger, the CW log line
  and Field Ops QSOs. Nothing else, ever: not the QSOs logged before you
  switched it on, not a log imported from `incoming_log.adi`, not a log
  copied onto the card. Switching it off drops the QSOs that still wait;
  switching it on again starts with the next QSO.
- Where it goes: at QRZ.com a logbook serves one callsign, every character of
  it, so ON6URE and ON6URE/P are two logbooks with two keys. A QSO goes to
  the profile whose callsign is exactly the QSO's station callsign. With two
  profiles of the same callsign the active one takes it. With no such
  profile the QSO waits: "QRZ: no profile for ON6URE/P, 1 QSO waiting". Add
  the profile and it goes. A profile with a key and no callsign is not used.
  The QSO is sent as it is logged; the radio never asks QRZ.com to replace a
  QSO it has.
- No network: the QSOs wait on the card, also while the radio is off, and go in the
  order they were logged once the network is back. The radio tries after
  each QSO, a little after it starts, and then every 5 minutes, waiting
  longer after each failed try (up to an hour).
- Messages: "QRZ: DL1ABC uploaded", "QRZ: 3 QSOs uploaded", "QRZ: DL1ABC was
  already there", "QRZ: no connection, 2 QSOs waiting". The Field Ops page
  shows how many wait, the last run's line and the QSOs sent but not
  confirmed.
- **Operating > QSO uploads** also lists automatic QRZ uploads by QSO.
  The same page opens from **Field Ops > Setup > QRZ Logbook**. It shows
  30 days of QRZ history plus QSOs still in the queue or in the refused
  and unconfirmed files. A duplicate counts as sent. A refused key leaves
  the QSO waiting. A dash marks a mode missing from the upload history.
  The separate Upload QRZ command in Field Ops has no entries here.
- A QSO QRZ.com refuses (a date outside the logbook's range, a call it does
  not take) is not sent again: "QRZ: refused DL1ABC", followed by what it
  was about when the radio can tell ("the date is outside the logbook's
  range", "the station callsign is not this logbook's"). The text QRZ.com
  sent is not shown and not kept, on the radio or in its files.
  The QSO is kept in `field/qrz.failed.adi` (Files). After three refusals in a row
  for one callsign the radio stops sending for that callsign, because the
  key is then more likely another logbook's: "QRZ: ON6URE is held after
  refusals: save its profile again". The QSOs wait until you save the
  profile on the Field Ops page.
- A key QRZ.com refuses: "QRZ: key refused for ON6URE". The QSOs wait.
- Each QSO is sent once at most. QRZ.com answers each QSO: taken, or not
  taken (a duplicate, a refusal). When that answer does not come back (the
  connection drops after the QSO was sent, QRZ.com answers with an error
  page, the radio is switched off during the upload), the radio cannot know
  whether your logbook has the QSO, and nothing QRZ.com documents lets it
  find out safely. It does not send the QSO again, since that could put it
  in your logbook twice. It tells you: "QRZ: DL1ABC was sent but not
  confirmed, and is not sent again: check your QRZ logbook (web page, Field
  Ops)". The Field Ops page then lists these QSOs under **Sent, not
  confirmed**: look each one up at QRZ.com; if it is missing, download
  `qrz.unconfirmed.adi` there and import it at QRZ.com (or enter the QSO by
  hand), then press Clear the list. So a QSO can end up not uploaded, and
  you are told which; it is never uploaded twice by the radio.
- A QSO that could not be sent at all (no network, no connection to
  QRZ.com) is not in that list: it waits and goes later.
- The upload follows the day's log and the activation logs (the Logs page).
  An FT8, FT4 or FT2 QSO is first written to the radio's own QSO list
  (worked-before marks) and `ft_log.adi`, and a moment later to the day's
  log, where its upload is noted with it. If the radio loses power in that
  moment, the QSO is in `ft_log.adi` and not in the day's log, and it is
  not uploaded (nor sent to Wavelog).
- A QSO edited on the Logs page while it waits goes as edited. One deleted
  there does not go. One whose callsign, date, time or band you correct
  while it waits is not sent: enter it at QRZ.com. A QSO edited after it was
  uploaded is not sent again: edit it at QRZ.com too.
- A QSO logged without a mode waits until the Logs page gives it one. A QSO
  with a CB callsign is never sent.
- Upload QRZ on Field Ops' LOG tile and the Wavelog upload work as before
  and are not tied to this switch. The radio does not check one against
  the other: a QSO sent to QRZ.com by Upload QRZ and by this switch may be
  in your logbook twice. Use one of the two for a log.
- The files: `field/qrz_auto.conf` (the switch), `qrz.outbox`, `qrz.queue`
  and `qrz.state` (what waits, what was sent). The keys stay in
  `field/qrz.conf` and go only to `logbook.qrz.com`, over a verified
  connection.

## World Radio League

On the web configurator's **Field Ops** page, **World Radio League** can send each new radio-logged QSO
to one of your WRL logbooks. Upload starts switched off, including on an upgrade.

1. In your WRL account open **Integrations → Developer API** and generate a key. WRL shows it once.
   One key covers the account. Access depends on WRL's permissions for that account, key and source
   address. A membership restriction or missing scope can prevent writing.
2. On the radio's local web page enter the key and click **Load logbooks**. The radio checks the account
   and lists up to 100 logbooks. Loading the list sends no contacts and leaves the current settings in effect.
3. Check the account and destination. The page selects the WRL default when the list includes it as unlocked.
   With several books and no default, choose one explicitly. If more books exist, enter the UUID of another.
   If none is usable, create or unlock one in WRL and reload the list.
4. Click **Turn on for this logbook**. The radio verifies the account and that WRL reports this specific book
   as unlocked. Every write includes its ID, even if the default changes later. The key stays on the radio's
   system partition, outside the web backup. A new card image may require entering it again.

The upload takes a snapshot as the radio saves a QSO in its day or activation log. It sends UTC date and time,
frequency in MHz, band and the most specific logged mode (including FT4, FT2, JS8 and PSK31). Available reports,
callsigns, locators, name, QTH, comments and supported activity references also go with it. WRL accepts POTA,
SOTA, IOTA and WWFF activities. Other programmes remain in the local ADIF. A missing required field, a CB contact
or a reference WRL rejects goes to the local history for review. Changes in the Logs editor do not change a
queued snapshot. Deleting the local entry also leaves that snapshot in the queue. Make later corrections in WRL.

Only new day and activation log saves produce upload intent. Existing logs, ADIF imports and worked-before
records produce none. FT8/FT4/FT2 and JS8 save to SQLite before the day-log write. Power loss in between
can leave a worked-before record with no WRL upload. The day-log writer records a WRL note before the append
and a receipt after the QSO reaches disk. A note missing its receipt goes to history for review. If the card
cannot store even the note, the radio still tries to save the local QSO and reports the missing upload receipt.

**Refresh status** shows the processed queue and upload history, with the original account and logbook IDs.
A new QSO wakes the background sender. A minute timer checks again after restart and when work waits.

- **Pending** waits on the card. A failed connection before sending backs off from one minute to one hour.
  Upload runs send up to 12 contacts. WRL documents 60 writes per minute and 5,000 per day, with separate read
  budgets. A documented rate-limit refusal with a delay in seconds waits at least that long, across new saves and
  restarts. A missing or malformed delay holds writes for manual review with a one-day minimum. A delay over
  one day also needs verification and keeps the longer deadline. Clearing the key does not reset a quota wait.
- A key, access or logbook refusal pauses this destination. After correcting the problem, load the logbooks
  again, select the same book and turn uploads on. An unchanged account, key and book can resume eligible
  pending records. Changing any of them, turning off, or forgetting the key retires the old pending records.
  History retains their original destination for manual reconciliation.
- **Confirmed** carries WRL's created contact ID. **Duplicate** carries the existing contact ID from WRL.
  WRL matches the worked call, station callsign, band and a compatible mode within **15 minutes**. SSB, USB and
  LSB match, as do a parent mode and its submode. Different submodes such as FT4 and JS8 are distinct. WRL
  checks a contest logbook on its own and other logbooks across the account. Check the matched contact in WRL
  to compare its time, reports and other fields.
- **Unconfirmed** can mean the radio restarted at the send boundary, WRL accepted the QSO but its answer
  was lost, or the reply could not be verified. The reason also identifies missing local receipts. The
  sender never automatically retries an unconfirmed record. Check the original account and the local log
  before manually entering a missing QSO. **Rejected** and **Retired** also stay in the history.
- WRL has its own switch, queue and key. QRZ and Wavelog each follow their own settings. The radio sends
  WRL individual contacts only. WRL's account limits and matching rules are in its
  [versioned API guide](https://api.worldradioleague.com/v1/llms.txt).

## Winlink

Since v0.3.6. [Winlink](https://winlink.org) email over HF from the
radio alone, with no computer and no internet: [Pat](https://getpat.io) is the
mail program, and its mailbox is a web page you open on a phone, a tablet or a
laptop on the radio's network; ARDOP is the HF modem
([ardopcf](https://github.com/pflarue/ardop)), working through the radio's own
audio. [Mercury](#mercury-experimental), [XARA](#xara-experimental) and
[VerityRF](#verityrf-experimental) are experimental modem choices.
[Data2G](#data2g-experimental) is available in Mail for testing only.
Receive does not work yet with Data2G. Pat
calls a Winlink RMS gateway, the radio tunes there and transmits, and your
mail goes out while the new mail comes in. Where: web configurator,
Operating > Winlink. Off by default; when it is off, Pat and the modem do not
run. With no phone or laptop at hand, [APP > Mail](#mail-on-the-radio) reads,
writes and sends the same mail on the radio itself.

Setting it up:

1. You need a Winlink account: your callsign and its password.
   [winlink.org](https://winlink.org) explains how to get one.
2. On Operating > Winlink, fill in the Station card and Save:
   - Callsign: your Winlink account. Empty takes the radio's callsign
     (Settings > General) without its portable part: ON6URE for ON6URE/P.
   - Enter your six-character Maidenhead locator for Winlink, or leave
     Locator empty to use the QTH saved in Settings > General. With a
     four-character or invalid entry, Mail still opens and gateway distances
     stay unknown. The upgrade keeps your saved entry until you supply
     the subsquare. You can change other Winlink settings in the meantime.
   - Winlink password: kept on the radio and never shown again; a field left
     empty keeps it, Clear takes it away (also one typed in Pat's own
     Settings). The row says where the password Pat uses is set: "Set" (here),
     "Set in Pat's own Settings" or "Not set". With
     Winlink on and none set anywhere, the page says so in red at the top
     (see the password below); it is a warning only, since a new account's
     first connection over the air needs none.
   - Modem: ARDOP (the default), Mercury (experimental, see
     [Mercury](#mercury-experimental) below) or XARA (experimental,
     VARA-compatible, see [XARA](#xara-experimental) below). For a temporary
     choice, select [VerityRF](#verityrf-experimental). One runs at a time.
   - ARDOP bandwidth: the widest ARDOP may use, 200, 500 (the default), 1000
     or 2000 Hz. It counts for every connection, also with a gateway that
     Pat's gateway list shows wider: see "The ARDOP bandwidth" below. With
     Mercury chosen, Mercury bandwidth in its place: 500, 2300 (the default)
     or 2750 Hz, and Mercury version: Legacy, Mercury 1.9.25 (the default),
     or Current, Mercury 1.9.27 (see [Mercury](#mercury-experimental)). With XARA, XARA bandwidth (500, 2300, the default, or 2750
     Hz) and VARA HF licence, off by default: tick it only if you hold a
     VARA HF licence of your own. The radio does not check it; off, XARA runs
     VARA's free speed levels.
   - After a call from the radio: Go back (the default) or Stay on the
     gateway's frequency, for connections made from APP > Mail's gateway
     list (see [Mail on the radio](#mail-on-the-radio), After call).
3. Switch Enabled on. Status says "Running as ON6URE" once Pat and the modem
   run. From then on they start with the radio, also after a new card image.
   The Before you connect card shows the radio as Winlink will use it, once
   the modem is on the radio's audio; what is red keeps Winlink from
   transmitting, or from being heard well:
   - Frequency: where the radio listens, and whether it transmits there too
     ("No TX: split would send on 14.200.000, not 14.105.000", XIT, RIT, a
     TX shift, outside the amateur bands, "No TX: no data from the base").
   - Mode: Pat's QSY to a gateway sets USB-D (USB is kept), and so does the
     modem's first key in any other mode, for a connection with no
     frequency in it (a call typed in): up to v0.3.12 it keyed in the
     dial's mode, in CW with almost no power. After the connection the mode
     from before is back (below). While an app holds the mode
     (the CW Trainer, an SSTV transmission) it does not key: "Winlink: no
     TX, the radio is in CW, not USB-D (an app holds the mode)".
   - Filter: whether the RX filter (and the TX filter, on a base that has
     one) covers ARDOP's passband at the page's bandwidth: 1250-1750 Hz at
     500 Hz, 500-2500 Hz at 2000 Hz. Mercury's: 375-2625 Hz at 2300 Hz,
     125-2875 Hz at 2750 Hz, 1200-1800 Hz at 500 Hz. XARA's, VARA HF's
     carriers: 350-2650 Hz at 2300 Hz, 120-2880 Hz at 2750 Hz, 1240-1760 Hz
     at 500 Hz. For 2750 Hz set the TX filter's low edge to 120 Hz or lower
     (Settings > Audio > TX AUDIO): its default is 160 Hz, 180 Hz on the X6200.
   - Power shows the radio's PWR up to the [digital power cap](#digital-mode-tx-level)
     (7 W by default). It also shows when the battery or a transverter
     limits Winlink further (see [Transmitting](#transmitting)).
   - Apps: a digital app open (red: close it), or LOCK on (Pat's QSY is not
     made).
   - SWR hold: after high SWR stopped a Winlink transmission, the minutes
     left and where ("4 min left on 30m"); red while the radio is in the
     hold, not when it is on another band, where Winlink transmits.
   - Last no TX: the radio's last reason not to key, in the last 10 minutes.
     It also goes into Pat's log ("OpenX6X00: no TX, FT8 is open, close it.
     Close the app on the radio, then connect again"), once, and again after
     a minute; so does a QSY not made.

   The Connections card keeps apart what is often lumped together:
   - Service: Pat and the modem run.
   - Modem: ARDOP is on the radio's audio (ardopcf connected to the GUI), or
     Mercury (x6x00-mercury), or XARA; "Waiting for the radio's audio" until
     it is. With Mercury or XARA, "Ready, but it fell behind the receiver
     lately" in red when it could not keep up (see
     [Mercury](#mercury-experimental)). With XARA, the speed it says it runs
     at: "VARA's free speed levels", or "full speed (VARA HF licence
     ticked)".
   - Session: Idle, Calling a gateway or Connected, as Pat says, and in how
     many browsers the mailbox is open: Pat asks there what it needs during
     a connection (go ahead on a busy channel, the password).
   - Last connection: Calling, Connected (with ARDOP's or XARA's
     bandwidth, and XARA's speed), Delivered ("Done with DM6TS at 500 Hz: 1
     sent, 0 received"), Done (nothing to send or receive) or Failed, with
     what to do next, from Pat's log, ARDOP's or XARA's and Pat's event log
     (`/run/winlink`):

     | What happened | What to do |
     |---|---|
     | No answer from the gateway (Connect timeout) | Check the power, antenna and SWR, and the radio's screen for "Winlink: no TX"; on a weak path choose 500 or 200 Hz; or another gateway or band |
     | The gateway refused the bandwidth (INCOMPATIBLE BW) | Choose 500 Hz, or the bandwidth the gateway list gives |
     | The gateway is busy with another station | Try later, or another gateway |
     | The frequency stayed busy, or Abort was chosen | Try later, another gateway or band |
     | The password prompt timed out (context deadline exceeded) | Set the password on this page, or keep the mailbox open to type it |
     | The gateway refused the password (secure login failed) | Check the password; one set before 31 January 2018 is in capitals |
     | The link dropped during the exchange | What was delivered counts; connect again, narrower on a weak path |
     | Pat could not tune the radio (Unable to QSY) | The radio's screen says why |

     The same line goes into Pat's log, so the mailbox shows it too. A
     connection refused while another is under way ("no connection through
     ARDOP: one through VARA HF is under way") shows until the one under
     way comes to something, which then takes its place.
   - Logs, Download: Pat's log, its output, ARDOP's, Mercury's, XARA's (and
     its settings), Pat's event log, the radio's state and the status, as one
     text file to attach to a bug
     report. The passwords in them are masked: the Winlink page's, the ones
     on Pat's Configure page, and the one Pat prints for a new account ("DO
     NOT LOSE YOUR PASSWORD"). The gateways and the subjects of your mail are
     in it; like the Files page, it opens only by the radio's own names.
4. Press Open the mailbox, or open `http://x6100.local:8080/` (`x6200.local`
   on an X6200, or the radio's address): Pat's own page, where you write and
   read your mail. Its Configure page (Action > Configure) has the rest of
   Pat's options. The callsign, the locator and the ARDOP, VARA HF (Mercury,
   XARA) and radio settings are set again by the radio each time Pat starts,
   and so is the password once one is set on the radio's Winlink page: change those
   there, not in Pat. A password typed on Pat's Configure page is kept while
   the Winlink page has none (up to v0.3.6 it was emptied at Pat's next
   start, #80). The radio's rig is x6x00 on that page, under Rig Control >
   Hamlib rigs (TCP, 127.0.0.1:4532, the radio's own rigctld), and it is the
   Rig of the ARDOP and Vara HF sections. Its values are grey there like
   Pat's examples, but they are the radio's: leave them as they are. The
   radio writes them again each time it starts Pat, so an edit saved there
   lasts only until then.

Connecting to a gateway:

- In the mailbox: Connect, ARDOP as the transport, then the gateway list (the
  RMS list): the gateways that run ARDOP, with their callsign, frequency and
  distance. Pick one on a band that suits the time of day and your antenna,
  and Connect.
- Which gateways the list has (from v0.3.14; issue #324): Winlink keeps the
  gateways under service codes, and Pat asks for the ones in its Service
  codes (Action > Configure). Sysops register an ARDOP gateway under PUBLIC,
  one that runs XARA under XARA and one that runs Mercury under MERCURY. The
  radio sets all three, PUBLIC, XARA and MERCURY, each time it starts Pat,
  whichever modem is chosen. Pat's list does not say which code a gateway
  is under, and Mercury and XARA do not talk to each other: a gateway that
  never answers one may be the other's, so try the other modem (APP > Mail,
  Modem). Codes of your own typed there (EMCOMM and the like) stay, behind
  the radio's. Up to v0.3.13 the list had the PUBLIC gateways only. Pat
  keeps a list of its own for each set of codes: the first time after the
  update it downloads the new one when the radio has internet, and shows
  the list it comes with when it has none.
- A download of the list that does not finish (issue #439): up to v0.3.14 it
  left part of the list on the card, and from then on APP > Mail's Connect
  said "Gateways: Pat: unexpected EOF" and the mailbox's gateway list stayed
  empty, also after a new card image, since the DATA partition stays. Such a
  download is one the connection lost, one Pat was stopped during, or a slow
  one APP > Mail gave up on after a minute ("Pat does not answer"). Now Pat
  keeps a list only once all of it is there, shows the list it comes with
  when a download does not finish, and downloads again a list it finds cut
  short. Update cache, under the gateway list in the mailbox's Connect
  dialog, downloads it again.
- The transport you connect through chooses the modem (from v0.3.13; issue
  #296): ARDOP while Mercury or XARA runs makes the modem ARDOP, VARA HF while
  ARDOP runs makes it XARA, or Mercury when that was the last of the two you
  chose on the Winlink page. The same from Pat's API and from
  [APP > Mail](#mail-on-the-radio). Pat waits the few seconds until the new
  modem is on the radio's audio, then calls; its log says so ("OpenX6X00:
  switching the modem from ARDOP to XARA for this connection through VARA
  HF"). The Winlink page's Modem follows and stays there afterwards; the
  bandwidths, the VARA HF licence tick and the rest stay as set. When the
  modem does not come up, Pat does not call and its log says why ("OpenX6X00:
  no connection through VARA HF: XARA did not start ..."). APP > Mail's
  Abort while Pat waits for the modem ends the connection there (the
  mailbox's status line offers Abort only once Pat calls): Pat does not call
  ("OpenX6X00: no connection through VARA HF: Abort was chosen while the
  modem switched"), and the modem goes on to the new one, which the Winlink
  page shows. No switch while
  a connection through the other transport is under way; telnet and the
  other transports are not touched. Up to v0.3.12 such a connection went
  nowhere until the modem was changed on the Winlink page.
- When the modem hears the frequency in use, Pat waits for it to clear
  before it calls ("Waiting for clear channel...") and asks in the mailbox
  and on APP > Mail: Continue anyway, or Abort. After 5 minutes it gives up.
  Abort on the mailbox's status line ("Dialing..."), or on APP > Mail's
  Connection page, ends that wait at once too, with ARDOP and with VARA HF
  (Mercury, XARA): no call goes out, and the next connection can go. Up to
  v0.3.12 the call went on until the 5 minutes were up, and with ARDOP it
  could still go out once the frequency cleared.
- Pat gives the radio the gateway's dial frequency: the radio tunes there,
  switches to USB-D (unless it is in USB or USB-D already), and tunes back
  after the session. Winlink uses the radio's PWR up to the same
  [digital power cap](#digital-mode-tx-level) as the other digital modes.
  To tune the antenna on the gateway's frequency before the call, connect
  from [APP > Mail](#mail-on-the-radio). The first press puts the radio
  there and transmits nothing.
- A second or two after the connection the mode from before is back: LSB
  where the radio was in LSB, on the gateway's band and on the one Pat tunes
  back to, however the connection began or ended. USB-D stays only where it
  was the mode before. A mode you choose yourself during the connection stays
  too, but not LSB-D, which the SSB button makes of USB-D. With FT8, the
  Scanner or another app open that puts the radio back when it closes, the
  mode comes back after that; after a gateway chosen in the mailbox with no
  connection made, in a minute. Up to v0.3.15 the radio was left in USB-D
  (issue #466): a microphone's PTT gives no power in it, and a press of the
  SSB button only goes to LSB-D (hold the button for LSB or USB).
- ARDOP keys the radio the way the radio's own digital modes do, and
  identifies with your callsign in CW. Its call carries your callsign too
  and counts as an ID: no ID frame keys the radio by itself about 9 minutes
  after a call nobody answered. The radio does not key for Winlink
  while it is already transmitting, nor, for 5 minutes after a high SWR
  stopped a Winlink transmission, on the band where that happened: Pat's
  and ARDOP's next tries go out there, into the same antenna, and are held.
  The band is the one the screen names under the frequency (30m, 40m), and
  the hold also covers 100 kHz either side of where it happened (across a
  band's edge, and outside the bands). Another band transmits at once: call
  a gateway on a band where the antenna is fine. The hold is the last trip's:
  a trip on another band moves it there. A high SWR that stops something
  else (a PTT, FT8) holds nothing for Winlink. Up to v0.3.8 the hold was on
  every band, until its 5 minutes were over or the radio's software
  restarted, and such a stop after a Winlink transmission could start it
  too (#147). The screen says so as it happens ("TX stopped: SWR 3.2", then
  "Winlink: no TX on 30m for 5 minutes, check the antenna") and at each
  refused key with the time left ("Winlink: no TX, high SWR on 30m, the hold
  ends in 4 min"; outside the bands "near 5.403.500 MHz"); the Winlink
  page's SWR hold row counts the minutes down and says where, and Pat's log
  says when it ends ("OpenX6X00: high SWR stopped a Winlink transmission on
  30m: no TX there for 5 minutes, until 14:32; another band transmits").
  A tune or an SWR scan does not end the hold: the SWR
  protection watches the transmissions themselves, at their
  power.
- Close the radio's digital apps first. While one is open (FT8, FT4, JS8,
  WSPR, PSK, Olivia, JTTY, RTTY, SSTV, WeFax, NavTex) it holds the radio's
  frequency, mode and audio: Winlink does not key ("Winlink: no TX, FT8 is
  open, close it") and Pat's QSY is not made. One opened while Winlink
  transmits stops that transmission ("Winlink: TX stopped, FT8 is open").
  Up to v0.3.6 a connection without a QSY could key on the app's frequency,
  between its slots.
- When Pat's QSY is not made, the screen says why, where Pat's log only has
  "Unable to QSY": "Winlink: no QSY to 7.061.500 MHz, FT8 is open, close
  it", "..., the radio is on the air", "..., the frequency is locked (LOCK)"
  (the [frequency lock](#buttons-and-knobs): the LOCK key, the browser
  panel's LOCK, a key given Frequency lock), "..., not a frequency the
  radio can tune" or "..., the radio was busy, try again".
- The TX level is the one the radio's digital apps share (see
  [Digital-mode TX level](#digital-mode-tx-level)). It is first judged about
  2 s into a frame (1.3 s for the base to settle, then half a second of
  readings), so a shorter frame leaves it as it is. Up to v0.3.6 ARDOP frames
  could pull the level down, frame after frame, until the power fell to a few
  tenths of a watt (#66). One or two FT8 transmissions bring it back.
- Winlink transmits only on the frequency the radio listens on, which is the
  gateway's once Pat has tuned there. This is checked as each transmission
  begins, on the band Pat's QSY brought (split and the [TX shift](#tx-shift)
  belong to a band):
  - Split on with VFO B on another frequency, or a TX shift on: no key,
    "Winlink: no TX, split would send on 14.200.000, not 14.105.000" or
    "Winlink: no TX, a TX shift is set on this band". Pause the
    [TX shift](#tx-shift). For ordinary split, turn split off or put B
    on the same frequency.
  - XIT or RIT set (the XIT and RIT buttons): no key, "Winlink: no TX, XIT is
    set (+500 Hz)" or "Winlink: no TX, RIT is set (+500 Hz)". XIT moves the
    transmission off the gateway's frequency, RIT moves what ARDOP hears. Set
    them to 0.
  - A frequency the radio may not transmit on (outside the
    [amateur bands](#amateur-bands-only), receive only): no key, "Winlink:
    no TX, 27.185.000 MHz: outside the amateur bands (Settings > TX Cal)",
    on the page's last connection and its line before a connection too.
    Pat's QSY there is still made.
  - Split turned on, the other VFO chosen, XIT set or the dial turned while
    Winlink transmits: that transmission stops, "Winlink: TX stopped, it left
    14.105.000 MHz".
  - A QSY Pat asks while the radio transmits is made when the transmission
    ends. A frame ARDOP sends right after that transmission goes out after the
    QSY, as a transmission of its own, on Pat's new frequency. If the radio
    cannot go there (an app or LOCK holds the frequency): no key, "Winlink: no
    TX, the radio could not go to Pat's 7.100.000 MHz", until the radio is on
    that frequency or Pat tunes again.
  - A connection keeps its frequency: the one Pat tuned last, or where ARDOP
    last transmitted. Turn the dial or choose the other VFO between two
    transmissions, and Winlink does not key: "Winlink: no TX, the radio left
    14.105.000 MHz". Go back there, or connect again with the gateway's
    frequency. A minute after Pat's last QSY and ARDOP's last try the dial
    counts again: a connect without a frequency then transmits where you
    listen (ARDOP hears that frequency too). Pat's tune-back after a session
    is a QSY too, so retuning right after a session and connecting at once
    without a frequency waits that minute.
- While the base sends no data (see
  [No TX without data from the base](#no-tx-without-data-from-the-base)):
  no key, "Winlink: no TX, no data from the base", on the page's last
  connection and its line before a connection too.
- The ARDOP bandwidth: Pat's gateway list fills in each gateway's widest
  ARDOP bandwidth (2000MAX for a gateway listed as ARDOP 2000), the Connect
  dialog takes it over and the browser remembers it for the next time. The
  radio's Pat keeps to the bandwidth on the Winlink page instead: a gateway
  listed wider is called at that bandwidth, and Pat's log says so ("ARDOP
  bandwidth 500MAX, the widest set on the radio (Operating > Winlink), not the
  2000MAX asked"). A gateway that runs 2000 Hz takes a 500 Hz call and the
  session runs at 500 Hz. Up to v0.3.6 the gateway list's bandwidth won, and
  the page's only counted for a connection without one.
  - 500 Hz (the default) is the one to start with. Reported from the air
    (#18): at the radio's few watts a 200 Hz session connected at once where
    the gateway list's 2000MAX did not. ARDOP's calls are the same narrow
    frames whatever the bandwidth, but a 2000 Hz session starts with four
    carriers and its most robust frame is 500 Hz wide, while a 200 or 500 Hz
    session can fall back to ARDOP's most robust frame (200 Hz, one carrier);
    500 Hz is the faster of the two on a good path.
  - 200 Hz is the most robust, for a weak path, but slower, and a gateway
    fixed at 500 Hz or wider refuses it ("REJECTED ... INCOMPATIBLE BW" in
    `ardopcf.log`). 1000 and 2000 Hz are faster on a good path, with a gateway
    that runs them; a gateway fixed at 1000 or 2000 Hz refuses a narrower call.
  - Pat's Connect dialog still shows the gateway list's bandwidth; what is
    sent is the narrower of the two.
- Pat listens before it calls: on a busy frequency it asks in the mailbox
  whether to go ahead.
- Keep the mailbox open during a connection, on a phone too (a phone that
  goes to sleep closes it): Pat asks there what it needs, whether to go
  ahead on a busy frequency and the password when none is set, and gives up
  when nobody answers (after a minute for the password). The Connections
  card says in how many browsers the mailbox is open.
- Lines in the mailbox's log that start with "OpenX6X00:" are the radio's:
  what Pat cannot see itself. No password set, a transmission or a QSY the
  radio refused and why, the SWR hold, and how each connection ended with
  what to do next.
- The gateway asks for the password once its welcome is in (the line ending
  in `>`). With none set, Pat asks for it in the mailbox and gives up after a
  minute: "Exchange failed: context deadline exceeded", and the connection
  ends. Set the password on the Winlink page (its Password row says whether
  Pat has one, and where it was set), or keep the mailbox open during the
  connection to type it there. A new account's first connection over the air
  goes without one: the gateway then sends the account's password in a
  message, and Pat's log shows it ("DO NOT LOSE YOUR PASSWORD"; the logs
  download masks it).
- The gateway list: the first time, Pat fetches it from winlink.org when the
  radio has internet, and keeps it on the SD card. Without internet, or when
  the download does not finish, it uses the list built into Pat (November
  2026). Updating it (Update cache, under the gateway list in Pat's Connect
  dialog) needs the internet.
- With the radio on the internet (WiFi, Ethernet), Pat's Telnet transport
  (Connect, Telnet) sends and fetches the mail with no radio at all: a first
  test of the account and the mailbox.

Good to know:

- The mailbox has no login of its own. Anyone who reaches the radio's
  network, and your tailnet with Tailscale on, can read and send your mail and
  make the radio transmit under your callsign. Turn Winlink off on a network
  you do not trust (a campsite's WiFi, a shared hotspot).
- The mailbox answers only to the radio's address and its
  [own names](#the-radios-own-names) (`x6100.local`, its name in your network's
  domain, the names added on the Network page, the Tailscale name, the short
  name on your tailnet), and refuses requests from the pages of
  other sites, so a web page you happen to visit cannot use it through your
  browser. It never answers a request that came from the internet through
  Tailscale Funnel. The configurator changes Winlink only when opened by those names
  too. ARDOP and the radio's frequency control for Pat listen on 127.0.0.1,
  which Tailscale (userspace mode) also opens to your tailnet.
- Anyone can send you a Winlink message (an email to `yourcall@winlink.org`
  with `//WL2K` in its subject is enough), so the mailbox treats what a
  message holds as text: the sender and the other addresses, the subject, the
  attachments' names and the log's lines are shown as they are and never run
  as part of the page. Up to v0.3.7 that was not so: an attachment named like a
  piece of a web page ran as a script in the mailbox when its message was
  opened, and such a script could send mail, connect and transmit (found by a
  security review on [#105](https://github.com/Guru-RF/OpenX6X00/issues/105)).
  On v0.3.7 or older, update before you open mail from someone you do not
  know, or turn Winlink off.
- An attachment is saved when you click it (under its own name), not opened in
  a page of the radio's: a `.html` or `.svg` file sent to you opens on your
  computer, away from the radio, and only if you open it there. A picture
  (JPEG, PNG, GIF) still opens in a tab of its own. A Winlink form sent to you
  opens in a tab as before (Pat shows it in a box that cannot reach the
  mailbox).
- Reply on a message sent with a Winlink form (an ICS 213, say) opens the
  form's reply page in a window of its own; its Submit closes that window and
  puts the reply in the message you are writing, to check and send. On v0.3.7
  that Submit was refused ("Forbidden: cross-origin request").
- A form or a template picked with the message's Template... button opens the same
  way, in a window of its own (Pat 1.0.1 shows it in the same box as a form
  sent to you), and its Submit puts it in the message you are writing. A
  text-only template picked for a reply has the message replied to in it.
- The mailbox's pages run only Pat's own scripts (a Content-Security-Policy
  that forbids any other), and a page of the mailbox (port 8080) cannot open
  the radio's TCI or Panel sockets: a script that ever got into it could not
  key the radio that way.
- The password is kept on the radio's system partition (`/var/lib/winlink`),
  out of reach of the web pages: never shown again, not in the Backup, not on
  the Files page. A new card image keeps the settings (`/mnt/winlink.conf`)
  but asks for the password again.
- The mail is on the DATA partition (`/mnt/winlink/pat/mailbox`, one file per
  message), so it survives a new card image. Like the other files on `/mnt`,
  anyone who reaches the web configurator can download it from the Files page.
- Pat's own calls home are off: the version report, the release check and the
  password-recovery check. When the radio is online, Pat still fetches the
  gateway list from winlink.org, checks the account at a connection (once
  every 100 days) and fetches the forms when you update them.
- Pat runs behind the GUI and the audio (lower priority).
- Over SSH, `x6100-winlink status` prints the state, and
  `/run/winlink/pat.log`, `/run/winlink/ardopcf.log`,
  `/run/winlink/mercury.log` and `/run/winlink/xara.log` have the programs'
  output (in memory).
  `/run/winlink/radio` is the radio's state as the GUI writes it each second
  while the modem is on its audio (the Before you connect card's).

Sessions with gateways work, as reported on
[#18](https://github.com/Guru-RF/OpenX6X00/issues/18): KM4GKD on an X6100,
80 m to W4NWG, a message sent; M7SVA from the UK to DM6TS on 40 m, a message
sent at 200 Hz (2000MAX did not connect); EA5JTT's X6200 reached HB9MM at
2000MAX and stopped at the password, which was not set
([#80](https://github.com/Guru-RF/OpenX6X00/issues/80)). Tested here: the
receive path, Pat's page and its guard, ARDOP's ID frames on the air at 1 W
(X6200) and its frames at 5 W into a dummy load (X6100). More reports are
welcome on #18.

Pat's Configure page has "Listen for inbound P2P traffic": on the radio it
does nothing, and the page says so under it. Pat answers a station's P2P call
only while APP > Mail has Listen on, with you at the radio (from v0.3.14; see
[Listening for P2P calls](#listening-for-p2p-calls)). Listening on its own
would make the radio transmit, unattended, on whatever frequency it is on. Up
to v0.3.13 the radio turned the box off each time Pat started and answered no
call at all.

Pat 1.1.0 (MIT, Martin Hebnes Pedersen LA5NTA) and ardopcf (MIT, Rick Muething,
John Wiseman, Peter LaRue) come with the firmware: Pat with small changes (its
page answers only to the radio's names and never through Tailscale Funnel, no
calls home, the Winlink page's ARDOP bandwidth as the widest, its log open to
the radio's lines, a reply with a Winlink form or a text-only template that
reaches the composer), ardopcf with its audio and PTT through the radio's GUI.

Pat supports serial PACTOR through the port configured in Pat. A profile that
selects the optional upstream PTB driver cannot start on OpenX. Set `pactor.engine`
to `serial` in that profile to use a serial modem. Serial PACTOR supports outbound
connections. Remove an explicit `pactor+ptb` entry from the profile’s `listen` list
before starting Pat. The supervisor leaves the profile intact for the operator.

### Mail on the radio

Since v0.3.13 (#294). APP > Mail (the APP grid's Mail tile, APP 8:8, or a
key's long press given APP Mail in Settings > Keys) reads, writes and sends
Winlink mail on the radio, with the touch screen, the
MFK or a USB or Bluetooth keyboard: no phone, no laptop and no WiFi. It is
the same mailbox as Pat's web page: a message written on the radio shows in
the web mailbox, and the other way round. Plain text only: a message's
attachments are named with their size, and they and Winlink forms stay in the
web mailbox.

- The list: Box goes through the Inbox, the Outbox (what the next
  connection sends) and Sent. Unread messages are marked with `*` and
  counted at the top right, with the messages waiting to go. The MFK (or Up
  and Down) chooses, a press (or Enter) reads; a message touched is read at
  once. On a keyboard N writes a new message, C connects, B goes to the next
  box, L opens Listen.
- Reading: Up and Down, the MFK, the space bar or a finger scroll. Reply fills in the
  sender and "Re:" and quotes nothing: over HF every byte takes air time.
  Delete, pressed twice, deletes the message; in the Outbox it is then not
  sent.
- New: To and Cc (callsigns or e-mail addresses, commas between them), the
  subject (at most 128 characters) and the text. On a keyboard type into the
  field; Enter or Down goes to the next field, and in the text Enter is a new
  line. Without one, the MFK chooses the field and a press (or Edit) opens the
  on-screen keys: a field takes the whole line typed, the text a line at a
  time. Send puts the message in the Outbox; Cancel twice drops it. Pat
  writes mail in Latin-1, as Winlink carries it: accents and umlauts go out
  and show as they are, and what is beyond Latin-1 is written out (typographic
  quotes and dashes as plain ones, the euro sign as EUR, Ł as L), where Pat
  would put "?". If Pat asks something during a connection while you write,
  its question comes first; the message comes back after the answer, or with
  New.
- Connect: Pat's gateway list for the modem chosen (the modem row on page
  4, the Modem button on page 2, or the
  Winlink page: ARDOP, or the VARA HF gateways for Mercury, XARA and VerityRF), the
  nearest first, the ones called from the radio lately on top (`+`, on the
  band chosen). The rows read the distance (km, or mi with US units,
  Settings > Units), the predicted link quality of the radio's own path as
  a % (issue #153: worked out on the radio by the prediction server that
  answers Pat's VOACAP engine, at the radio's own transmit power, and left
  out until it has an answer for that gateway). The server reads the
  ionospheric coefficient maps from an operator-supplied folder — the
  firmware ships none: run tools/hfcast/fetch_ccir_data.py on a PC and
  put its hfcast/ folder on the SD card (it then reads hfcast/coeffs
  there) or into /hfcast on the radio. Until that is done the column
  stays hidden, and the Winlink predictions log says so once.
  and the modes: `1150 km  42%  ARDOP200`. Band
  goes through the bands; the MFK, the arrows or a touch
  choose a gateway. The list comes from the card: without internet Pat takes
  the one it last downloaded, or the one it comes with.
  - While Pat reads the list, the page says "Reading Pat's gateway list...".
  - When the list does not come, the page says why in its place. It keeps
    saying so after the note at the bottom is gone. Before, it read "No
    gateway on this band.", as if the band had none.
  - The reason is, for example, Pat's own error ("Pat: ...") or "Pat does
    not answer: Winlink is off or still starting". The second one also
    covers a Pat that is still busy after a minute.
  - Back and Connect, or Band, ask Pat again.
- Two presses call a gateway, and only the second transmits (from v0.3.14;
  issue #322). The first, Set freq (or an MFK press, or Enter), puts the
  radio on the gateway's dial frequency, in USB-D unless it is in USB or
  USB-D already, and sends nothing: the status line says "On 7100.0 kHz for
  DM6TS, nothing sent: tune the antenna now if needed", and there is no time
  limit, so run the antenna tuner for that frequency if it needs one. The
  button now reads Connect: the second press calls the gateway as Pat's
  Connect does, with the same checks before each key (see above), and Pat
  sends the Outbox and fetches the new mail. Another gateway chosen, or the
  dial turned, and the next press is a first one again. When the radio
  cannot go there the line says why ("Not on 7100.0 kHz: FT8 is open, close
  it"; the radio on the air; LOCK). It never moves the radio under a
  connection, also one begun from the web mailbox while the list is open:
  the app asks Pat at the press ("Not on 7100.0 kHz: a connection is under
  way", "Pat is calling a gateway", "the modem is being switched for a
  connection", or "Pat just tuned the radio for a connection, try again in a
  moment" in the 4 seconds after Pat tuned). Back, another band or closing the app
  without calling takes the radio back to where it was before the first
  press, in the mode it was in, and so does the end of the connection, as
  Pat's own tune back does for a connection from the web mailbox; a dial you
  turned yourself in between stays where you put it. After Set freq you can
  also connect from the web mailbox: the radio is then left on the gateway's
  frequency, where Pat found it, in the mode from before.
- After call (the list's second button page, CONNECT 2:2; or After a call
  from the radio on the Winlink page; issue #336) says what the radio does
  once that connection is over. Go back, the default, is the above. Stay:
  the radio is left on the gateway's frequency after the connection, and
  also when you leave the list or close the app after Set freq without
  calling; the frequency it was on before is not brought back, the VFO
  simply stays where the gateway was. The mode does come back, to the one
  this band was in before Set freq (up to v0.3.15 it stayed USB-D). The next
  press on that gateway is a Set freq again, which moves nothing. It is for
  connections from this list only: one from the web mailbox ends as Pat ends
  it.
- A gateway with no frequency in Pat's list is called
  where the radio is: Connect, twice within 5 seconds. Up to v0.3.13 the
  radio changed frequency only as it began to transmit.
- The Connection page shows Calling or Connected, the progress of each
  message on the bar, Pat's last log lines, and at the end what happened,
  with what to do next as the Winlink page says it, on as many lines as it
  takes (up to v0.3.13 it was one line, cut at the right edge; issue #321).
  Abort ends the connection; pressed again, at once.
- Pat's questions during a connection come up on the buttons, as in the web
  mailbox: a busy channel (Continue anyway or Abort; Pat waits for it to
  clear meanwhile, and the Connection page's Abort ends that wait too), the
  password when none is set (typed in a hidden field),
  an account Pat cannot confirm (Continue anyway: the account is activated
  over the air and a message brings its password, the only key to it, so
  write it down), a new account's password message (Download now or Later)
  and messages waiting at the gateway over Pat's size limit (Get all, Get
  small or Later). A question answered in the web mailbox goes away on the
  radio.
- Page 2: Winlink On or Off (as the Winlink page's Enabled; Pat and the
  modem start with the radio from then on), Modem, the Winlink password
  (kept on the radio and never shown, as the Winlink page keeps it; Pat
  starts again with it) and Refresh. Close is on pages 1 and 3. Page 3
  has Listen, HF APRS and Data2G. Page 4 has the other modem keys. The callsign is the
  radio's (Settings > General) unless the Winlink page sets another; the
  bandwidths and the VARA HF licence tick are set on the Winlink page.
- Modem (from v0.3.14; issues #322, #323) goes through the modems on the
  radio, starting with ARDOP, Mercury and XARA, then [VerityRF](#verityrf-experimental)
  and [Data2G](#data2g-experimental). A press chooses the next one.
  Pat stops, the modem that runs stops, the new one
  starts and Pat starts again, which takes a while. The status line
  follows it ("Modem: switching to XARA... Restarting Pat with the new
  settings...") and ends with "Modem: XARA is ready", or with why it is not
  ("Modem: XARA did not start: ...", or "XARA needs your callsign: ..."
  when XARA cannot take the one set). The gateway list is then that
  modem's. The Winlink page saves ARDOP, Mercury or XARA even with
  Winlink off. VerityRF and Data2G last only for this visit to Mail.
  Leaving Mail restores the saved modem after any active call.
  Changing modems restarts Pat, so a change must wait until the connection ends.
  The radio checks that itself as the press comes, so it
  also holds for a connection the app has not shown yet: one begun from
  the web mailbox or a call that came in a moment before, or one still
  getting ready (Pat checks the Winlink account, switches the modem and
  tunes the radio before its status says it calls). Then "Modem: a
  connection is under way: after it", and nothing changes. While the modem
  changes, Pat begins no connection: a Connect then (from the web mailbox,
  say) does not call, and Pat's log says "no connection: the radio's modem
  is being changed"; connect again once the modem is ready.
- Page 4 has a key each for ARDOP, Mercury, XARA and VerityRF.
  The Data2G key is on page 3. Each key shows its modem name,
  with `now` beside the current choice and `next` beside the new one
  during a switch. A missing modem is dark, and pressing the chosen one
  again changes nothing. A press there chooses that one the Modem button's
  way, with the step through them left out: the same checks, the same
  status line.
- Closing the app leaves a connection running, as one from the web mailbox;
  APP > Mail shows it again ("A connection is under way") and Abort ends it.
  The radio still goes back to where it was when that connection ends.
- The app holds neither the radio's audio nor its frequency, so it is not
  one of the digital apps that keep Winlink from keying.

Over SSH, `x6100-winlink-mail` is what the app runs: `status`, `list in`,
`read in <ID>` and `gateways 40m` print what the app shows, as JSON.
`x6100-winlink modem` says the modem chosen and the ones on the radio, and
`x6100-winlink modem xara` (or `ardop`, `mercury`) chooses one as the app's
Modem does.

#### Listening for P2P calls

From v0.3.14 (issue #357). Another station can call your callsign station to
station (P2P) and exchange mail with the radio directly, with no gateway in
between, but only while you are at the radio: Pat answers calls only while
APP > Mail is open with Listen on. When a station calls, the radio
transmits by itself to answer it, so **stay with the radio while Listen is
on**, as you would during a connection you made.

- APP > Mail, page 3 (MAIL 3:4), Listen, or L on a keyboard: the Listen page
  says what it would do ("Pat answers a station that calls N0BBB peer to peer
  (P2P) on 7101.5 kHz, ARDOP, and the radio transmits for it"). Tune there and
  set the power first, and run the antenna tuner then if it needs one.
- Listen: Off/On turns it on. The radio stays where the dial is, in USB-D
  unless it is in USB already (as for a connection; the mode from before is
  back once Listen is off and no call is under way), and Pat listens with
  the modem chosen (Modem, page 2): ARDOP, or VARA HF with Mercury, XARA or VerityRF.
  The page says "Listening for calls to N0BBB on 7101.5 kHz, ARDOP", the top
  right of every page of the app "Listening 7101.5", and the Winlink page's
  Session row "Listening for P2P calls on 7.101.500 (APP > Mail)".
- With Mercury selected, **Monitor** (F3 on the Listen page) is off by
  default. The radio remembers your choice. Turn it on to see the last two
  stations heard while waiting for a call. "Heard: PA3AKC CALL" means
  PA3AKC made a call. The frame does not say whom it called. "CQ" means a
  general call. Hearing either does not connect you or key the radio.
  The extra decoders run only while listening. Turning Monitor off clears
  the line and leaves Listen on.
- Listen is off each time the app opens. It goes off, and Pat stops
  listening within a second, when Listen is pressed again, the app closes
  (Close, Esc, or another app opening), the dial or the mode changes, the
  screen goes dark (Screen off (min), Screen always off, or POWER), Winlink
  goes off, the modem changes, Pat restarts, the GUI restarts or the radio
  shuts down. Set freq and Connect ask for Listen off first. Nothing turns
  it on at boot. A note says "Winlink: P2P listening stopped" and the page
  says why ("the radio left 7.101.500 MHz").
- The screensaver does not end it: waiting for a call is minutes without a
  key, and the screensaver goes as soon as the radio transmits. LOCK does
  not end it either: it holds the dial, and so the frequency listened on. A
  dark screen does: nobody sees what the radio does then.
- It does not start while the radio may not transmit there: outside the
  amateur bands, split or a TX shift, XIT or RIT, an SWR hold, a dark screen,
  an app that holds the radio (FT8 and the like: close it), the radio on the
  air, the modem not running, or a connection under way. The page says which. Every check of a
  connection (above) applies to an answer too, with the same power and TX
  level.
- A station that calls: a note "Winlink: a call from N0AAA", and the Listen
  page shows "Connected: N0AAA called on 7101.5 kHz" with Abort, which ends
  the connection; the top right says "Connected N0AAA". Pat sends what the
  Outbox has for that station and takes what it sends; the mail shows in the
  boxes as any other. The Winlink page and the list's status line give the
  outcome ("N0AAA called on 7.101.500, exchanging mail", then "Done with
  N0AAA at 500 Hz: 0 sent, 1 received"). A connection that came in goes on
  when Listen goes off or the app closes, as one you made does: Abort ends
  it. For 10 seconds after Listen goes off the radio sends nothing that
  belongs to no connection, so a call that came in just then is not
  answered.
- Each modem answers its own kind of call only: ARDOP an ARDOP call, Mercury
  a call of the Mercury version chosen, 1.9.25 or 1.9.27 (VARA HF stations get
  no answer from it), XARA a VARA
  HF call. The other station calls with the modem chosen here.
- The GUI writes `/run/winlink/listen` each second while it listens, and the
  radio's Pat listens only while that file is fresh (3 s): a GUI that hangs
  or stops cannot leave the radio answering calls.

### HF APRS

APP > Mail, page 3, **HF APRS** sends and receives positions on the radio
using Mercury Legacy 1.9.25. Agree on a clear HF dial frequency with another
Mercury DATAC3 station. Both radios use USB-D. A 300-baud packet receiver
cannot decode these transmissions.

1. Tune the dial and select USB-D. In APP > Mail turn Winlink on (page 2)
   and select Mercury (page 4). If you changed Mercury versions, select
   Legacy on the Winlink web page. Wait for the modem to be ready and leave
   P2P Listen off.
2. Open **HF APRS**. The radio listens without transmitting. The list
   holds the last 24 stations by callsign and SSID, newest first, with the
   time heard in UTC. Turn the MFK or use Previous and Next to see a
   station's latitude and longitude and highlight it on the map.
3. **Beacon** previews your station callsign (Settings > General), the
   position source and coordinates. The radio uses a recent GPS fix, then
   a recent phone fix, then the centre of your saved locator. Check the
   position and listen for a clear frequency. **Beacon again within five
   seconds transmits that position once.** Anyone listening can receive it.
   There is no automatic beacon or acknowledgement.
4. Back ends APRS and releases the modem for mail. A completed beacon
   leaves no Winlink session behind. Closing Mail, changing
   frequency or leaving USB-D also ends APRS. The heard list lasts only
   for this visit. A Winlink connection and APRS cannot run together.

The radio uses the [broadcast method documented by NeoAPRS](https://neo.oh2gba.eu/aprs-over-hf-mercury.html).
Mercury takes AX.25 UI frames on its local KISS port (command 0) and
supplies the DATAC3 framing and CRC. A beacon is a 36-byte AX.25 frame
with destination APRS, no digipeaters and an uncompressed position.
Reception covers ordinary full-precision and compressed station positions
with or without a timestamp. This page does not relay packets to APRS-IS.

### Mercury (experimental)

[Mercury](https://github.com/Rhizomatica/mercury) is a second HF modem for
Winlink, from Rhizomatica's HERMES project: OFDM modes up to 2.25 kHz wide
(2.75 kHz at its widest bandwidth), faster than ARDOP on a good path, down to
an MFSK mode for the weakest signals, and a VARA-style connection that Pat
drives as its VARA HF transport. It comes with the firmware in two versions,
one running at a time: Legacy, Mercury 1.9.25 (`x6x00-mercury`, the default,
the one firmware up to v0.3.14 has), and Current, Mercury 1.9.27
(`x6x00-mercury-current`, upstream's release, #432). Each is Mercury with the
radio's GUI as its sound card and PTT, as ardopcf has, with the same settings:
the same bandwidths, TX level and ports, and none of 1.9.27's encryption.

It is experimental. Two stations connected and exchanged mail through it on a
PC, each with the radio's own Winlink code and Pat, but it has not been on the
air from a radio yet. It needs far more of the radio's processor than ARDOP:
on an X6100, into a dummy load, about one of its four cores, the radio at
39 % of its processor with Mercury listening (18 % with ARDOP) and at most
51 % during calls, its receiver never falling behind. The X6100 has no
temperature sensor to read. Not measured on an X6200 yet. Those figures are
Mercury 1.9.21's; 1.9.25, which has more modes and listens for calls on two
MFSK widths, has run on a PC only, not on a radio yet, and so has 1.9.27.

Choosing it: on Operating > Winlink, the Station card's Modem, Mercury
(experimental), and its bandwidth, then Save. One modem runs at a time, since
the radio's audio takes one: with Winlink on, Pat stops, ARDOP stops, Mercury
starts and Pat starts again; the same way back to ARDOP. Status says "Running
as ON6URE" once Pat and Mercury run, and the Connections card's Modem row
"Mercury on the radio's audio".

Mercury version, on the same card: Legacy, Mercury 1.9.25 (the default), or
Current, Mercury 1.9.27, then Save. The two do not connect to each other, in
either direction: choose the one the other station runs. The version is saved on
its own: a Save that changes it and another setting is refused, nothing saved,
and says so; put the version back, Save the other changes, then choose the
version and Save again. With Mercury running, the change restarts Pat and
Mercury once, and only while no connection is under way: during one, Save says
"a connection is under way: after it" and nothing changes. When the new version
does not start, Save says why, and the one before runs again, chosen again. With
Winlink off or another modem chosen, the choice is kept until Mercury runs.
Running, in the row, is the version that runs as Mercury itself said when it
started; when Current is chosen on a radio without it, Legacy runs and Status
says so. Pat's mailbox, its messages and its settings stay as they are. Nothing
changes the version by itself, also not for a call. From a shell,
`x6100-winlink mercury` says the choice and `x6100-winlink mercury legacy` or
`current` makes it, the same way.

Who answers:

- Only a station of the Mercury version chosen. Mercury 1.9.27 connects to
  1.9.27 only: it and 1.9.26 or older refuse each other's calls (its release
  notes; on a PC here, #432). Before it, the versions connect in groups, as
  the release notes of 1.9.25 give them: 1.9.25 to 1.9.25 (and, by upstream's
  word, 1.9.26, not tried here);
  1.9.20 to 1.9.24 to one another; 1.9.19 and 1.9.18 each to itself; 1.9.17
  and older to one another. 1.9.25 does not connect to 1.9.24 or older in
  either direction (the notes say nothing yet of versions after 1.9.25), and
  Mercury does not talk to VARA or ARDOP at all. Ask the other station which
  version it runs. A firmware up to v0.3.13 has Mercury 1.9.21, which
  connects to 1.9.20-1.9.24 and not to 1.9.25.
- Another Mercury station, station to station (P2P). The radio calls; it
  answers a call only while APP > Mail has Listen on, with you at the radio
  (from v0.3.14, see [Listening for P2P calls](#listening-for-p2p-calls)).
  Otherwise the other station listens.
- The few Winlink RMS gateways that run Mercury behind their VARA driver:
  KO0OOO (its banner gives 7.101.5 MHz) and K7EK-10 were seen in Mercury's
  issues in 2026; K7EK finds 30 m works best and 80 and 40 m poorly. Winlink's
  gateway list has no Mercury: Pat's VARA HF list shows VARA gateways, which do
  not answer it, and ARDOP's gateways do not either.

Dialling: in the mailbox, Connect, VARA HF as the transport, then the other
station's callsign as the target and its dial frequency in kHz by hand, and
Connect. The radio tunes there in USB-D and back afterwards, as with ARDOP.
The bandwidth field may stay empty: Mercury then takes the Winlink page's.

- The bandwidth: each has its own set of modes in 1.9.25. 2300 Hz (the
  default) goes up to modes 2250 Hz wide; 500 Hz keeps it narrow (562 Hz at
  the most), and its most robust mode, the MFSK floor, is then a 500 Hz MFSK
  at half the speed (about 27 s a frame); 2750 Hz has two modes 2750 Hz wide
  at the top, for a good path. The narrower of the two stations' is used.
  The RX filter has to cover Mercury's audio: 375-2625 Hz at 2300 Hz,
  125-2875 Hz at 2750 Hz, 1200-1800 Hz at 500 Hz (1.9.21's widest modes were
  2100 Hz, 450-2550 Hz). The Before you connect card checks it.
- Mercury's keys are longer than ARDOP's: a call on its MFSK floor took 27 s
  on the PC, and a round in a session is up to 30 s on the air plus its head
  and tail. The radio stops a Mercury key after 40 s ("Winlink: TX stopped
  after 40 s"), an ARDOP one after 30 s. The same digital power cap applies,
  and everything above holds for Mercury too: simplex, the apps, the SWR hold,
  a QSY asked during a key.
- Mercury sends no CW ID (it takes Pat's CWID ON and sends none): the
  callsigns go in its own call frames.
- The transmit level is what it was: Mercury 1.9.25 by itself sends its audio
  4 dB louder than 1.9.24 and before, and the radio turns that back (`tx_gain_db
  = -4` in the settings it writes for Mercury), so the drive and the ALC are
  as with the firmware before.
- Stopping it with a session still up: Mercury first ends the session on the
  air, so the other station is let go at once and does not wait for its own
  timeout (4 minutes). That is one more transmission of about 4 s, which may
  wait for the other station's turn: about 20 s on the PC, 42 s at the very
  most, after which Mercury is stopped whatever happened, and the radio is
  unkeyed when it goes. It happens when Winlink is turned off, another modem
  is chosen or the radio shuts down while a session is up; normally Pat has
  ended the session before (Abort, or the end of the mail exchange) and
  Mercury stops at once. Meanwhile Status says "Mercury is ending its session
  on the air before it stops (up to 42 s)...", on the Winlink page and in APP
  > Mail, and a switch to another modem takes that much longer. To have the
  transmitter quiet at once instead: anything that stops a Winlink key on the
  radio still stops the one that is on (a digital app opened, the dial
  turned, split or XIT changed), and over SSH `x6100-winlink stop`, or `x6100-winlink off`, given
  a second time stops Mercury without the rest of its goodbye.

When it does not work:

- The Connections card's last connection says what happened, as with ARDOP:
  no answer (the other station needs Mercury 1.9.25, a VARA gateway
  from Pat's list does not answer it), "answered with Mercury 1.9.24 or
  older, which does not connect to this radio's" (such a station still
  answers the call, and Mercury 1.9.25 ignores the answer: it has to update,
  nothing on the radio helps), a dropped link (500 Hz on a weak
  path), "Pat called through ARDOP, but the radio runs Mercury" (VARA HF in
  Pat's Connect dialog, or ARDOP on the page), "Mercury was not ready", a
  bandwidth Mercury does not have (500, 2300 or 2750).
- The Modem row says "Ready, but it fell behind the receiver lately" in red,
  and Pat's log "OpenX6X00: Mercury could not keep up with the receiver": one
  of Mercury's decoders dropped audio, or it threw away audio it had not
  decoded yet ("decoder ring full" or "RX backlog exceeded" in its log), and
  its connections fail. The radio's processor is short for it: use ARDOP, and send
  the logs download on [#18](https://github.com/Guru-RF/OpenX6X00/issues/18),
  it helps the measurement.
- Mercury's log is `/run/winlink/mercury.log` (in the logs download too), its
  settings `/run/winlink/mercury.ini`, written at each start: its TNC ports
  8300 and 8301 for Pat and its broadcast port 8100, all on 127.0.0.1 (which
  Tailscale's userspace mode also opens to your tailnet, as ARDOP's), no web
  UI, no message store.

Mercury (GPL-3.0-or-later, Rafael Diniz and Rhizomatica's HERMES project; its
FreeDV part LGPL-2.1 with KISS FFT in it BSD-3-Clause, its iniparser, nanorq
and oblas MIT) comes with the firmware as upstream has it, with two small
changes: its TNC and broadcast ports listen on 127.0.0.1 only, and it answers
Pat's VERSION with a VERSION line, so Pat never hangs starting it
(`third-party/mercury/UPSTREAM.md`).

### VerityRF (experimental)

Choose **VerityRF** under **Operating > Winlink > Modem** and press **Save**.
Keep that tab open and open the mailbox in a second tab. On the radio, use
**APP > Mail** and the VerityRF key on page 4 instead. With Winlink enabled,
wait for the modem to be ready. Choosing the modem sends nothing.

Start a call in the mailbox with **Connect > VARA HF**, or use the gateway
list in Mail. The default bandwidth is 2300 Hz unless the connection asks
for another. XARA's licence and bandwidth controls apply only to XARA.
The radio uses its usual Winlink power limit.

Leaving the Winlink tab or exiting Mail restores your saved modem, initially
ARDOP. An active call finishes first. If the browser stops responding, the
temporary choice expires after 90 seconds without an update. Choosing
VerityRF never changes which modem Pat remembers for VARA HF.

[VerityRF](https://verityrf.com/) runs as a separate program. Its audio and
keying use the same radio controls as the other Winlink modems. Testing so
far covers host operation without RF. Radio performance and gateway
interoperability remain unverified.

### Data2G (experimental)

**Transmit may work. Receive does not work yet.** The X6200 test of
upstream Data2G exhausted one CPU core and lost receiver audio. The
firmware build has only been tested on a PC, including under ARM
emulation. Do not rely on it for mail delivery.

1. Open **APP > Mail** on the radio. Choose **Data2G** on page 3 or
   cycle through **Modem** on page 2. Turn Winlink on if needed.
   Selecting it alone sends nothing.
2. Keep Mail open. In Pat's mailbox, use **Connect > VARA HF** for a
   test call to a known Data2G station. The two programs use the same
   command protocol. An ordinary VARA HF gateway cannot decode Data2G.
   The default bandwidth request is 2300 Hz. Incoming calls, Monitor
   and HF APRS are unavailable with this modem.
3. Leaving Mail restores the saved modem (ARDOP by default) once any
   connection ends. The Winlink web page shows Data2G while it runs.
   Its Modem setting still shows what will run afterwards.

Data2G uses the same audio socket, PTT checks and digital power limit
as XARA. The log download includes `/run/winlink/data2g.log`. See
[the build and licence notes](../tools/data2g/UPSTREAM.md).

### XARA (experimental)

[XARA](https://github.com/NR5P/xara) is a third HF modem for Winlink: an
independent program by other authors that speaks VARA HF on the air and
VARA's interface to Pat. So the VARA HF gateways in Pat's list answer it,
where they do not answer Mercury. x0rro wrote it and stopped it on 8
November 2026; NR5P (Nathan Rigg) carries it on, and the firmware follows
his. It comes with the firmware, pinned at NR5P's version of 9 November 2026
and built from its source with the modem of x0rro's last version (0.1.3, as
up to v0.3.9, but for NR5P's detector of a busy channel) and four changes of
ours: the radio's GUI is its sound card and PTT, as for ardopcf and Mercury,
it identifies in CW with any callsign, a call you cancel ends at once, and
its busy detector reads the noise of the radio's passband as a clear channel
(below). Every transmission goes through the radio's own TX path, as for the
other digital modes: the amateur bands only, simplex, the digital power cap, the SWR
hold, no TX while a digital app is open.

It is experimental. Up to v0.3.9 the firmware had x0rro's 0.1.3: two
stations exchanged mail through it on a PC, each with the radio's own
Winlink code and Pat, at the free speed and at full speed, and from an X6100
on 80 m it delivered mail to and from VARA HF gateways at the free speed
([#120](https://github.com/Guru-RF/OpenX6X00/issues/120)). Listening on the
bench X6200 it took 6-7 % in `top`. NR5P's version has been tested on a PC
only so far: two stations at the free speed and at full speed, driven as
Pat drives XARA, not yet with Pat itself, nor on the radios or on the air.
Keyed, XARA's processor load and its timing through the radio's audio are
not measured yet. XARA itself is young (its first release came out on 21
October 2026) and still changes fast.

Choosing it: on Operating > Winlink, the Station card's Modem, XARA
(experimental, VARA-compatible), its bandwidth and the VARA HF licence box
(below), then Save. One modem runs at a time, as with Mercury.

XARA needs your callsign, the Winlink page's or the radio's (Settings >
General): 1 to 7 letters and digits, with an SSID from -1 to -19 if any, not
N0CALL. With none, or one it does not take, the Status says so and XARA does
not start.

The speed:

- VARA HF has free speed levels, and faster ones for those who bought a
  licence. On the air the difference is one bit in the caller's connect
  frame: the station called follows it, and nothing else is checked.
- By default XARA runs VARA's free levels (1 to 4), without compression, as a
  VARA without a licence does. The Connections card's Modem row says "VARA's
  free speed levels".
- The VARA HF licence box: tick it only if you hold a VARA HF licence of your
  own. It is your statement; the radio does not check it. Ticked, XARA calls
  as a registered VARA station does, and the link may use every level ("full
  speed (VARA HF licence ticked)"). When the radio calls, its own setting is
  the one that counts on the link; when it answers a call (APP > Mail's
  Listen, below), the caller's does.
- XARA's first author shipped his builds without the faster levels, so that
  using them took a build of one's own; NR5P's have them, off until asked
  for. This firmware has them built in, off, behind the box: ticking it is
  your statement that you hold a licence.

Dialling: in the mailbox, Connect, VARA HF as the transport, then a gateway
from the VARA HF gateway list, or another station's callsign and dial
frequency by hand, and Connect. The radio tunes there in USB-D and back
afterwards, as with ARDOP. The bandwidth field may stay empty: XARA then
takes the Winlink page's. Call a gateway at the bandwidth its list entry
gives.

- The bandwidth: VARA HF's 500, 2300 (the default) or 2750 Hz. The RX filter,
  and the TX filter on a base that has one, have to cover XARA's audio:
  350-2650 Hz at 2300 Hz, 120-2880 Hz at 2750 Hz, 1240-1760 Hz at 500 Hz. The
  Before you connect card checks it.
- XARA's keys are a few seconds long (6 s at the most on the PC, with the CW
  ID). The radio stops one after 30 s ("Winlink: TX stopped after 30 s").
- XARA identifies in CW as each session ends, and after a call that got no
  answer or that you cancelled, since Pat asks it to (CWID ON), with any
  callsign: yours without its SSID, at about 28 words a minute, at the end of
  its last transmission. A call you cancel in Pat ends at once, and its ID
  goes out straight away (or in the same transmission, when the call was
  still on the air), on the call's frequency: the radio tunes back for Pat
  only after it. When the other station ended the link and identifies too,
  the radio first waits out its ID, keyed and silent (about 3 s), then sends
  its own. The ID is part of a key like the rest of XARA's audio: the radio's
  checks and power hold for it, and the silent wait leaves the TX level as it
  was. XARA itself sends one only with a US callsign (such as K1ABC or
  N0AAA), and after a cancelled call only once the call's wait for an answer
  is over, when Pat may have tuned the radio back already; ours with any, a
  European one too, and at once.

The radio calls, and answers a call only while APP > Mail has Listen on,
with you at the radio (from v0.3.14, see
[Listening for P2P calls](#listening-for-p2p-calls)). XARA starts with
listening off, and Pat turns it on only then. Otherwise a station that calls
your callsign over VARA HF gets no answer, and the radio does not transmit
for it, also with Winlink on.

When it does not work:

- The Connections card's last connection says what happened, as with ARDOP
  and Mercury: no answer (call the gateway at the bandwidth Pat's list gives
  it), a dropped link (500 Hz on a weak path), "Pat called through ARDOP, but
  the radio runs XARA" (VARA HF in Pat's Connect dialog, or ARDOP on the
  page), "XARA was not ready", a bandwidth XARA does not have (500, 2300 or
  2750). A delivered connection says its speed: "Done with YO4CIL at 2300 Hz
  at VARA's free speed: 1 sent, 0 received".
- After a call that got no answer, or right after you cancel one, the radio
  keys once more for a few seconds: that is its CW ID, not another call.
- Pat says the frequency is busy: XARA reads a channel busy for about 4 s
  after it starts, while it learns the noise of the radio's passband, then
  clear on a quiet band or a dummy load. Its log says what it heard each
  time BUSY comes on: "busy: a tone at 1406 Hz" (a carrier there), "busy: a
  VARA signal (level 5)" (another VARA station), "busy: a tone at ... Hz
  (the noise shape not learned yet)" (its first seconds). Before, BUSY came
  on at the start and could stay on for good behind the radio's filter, so
  Pat never called, and plain noise read as "a VARA signal" every so often.
- The Modem row says "Ready, but it fell behind the receiver lately" in red,
  and Pat's log "OpenX6X00: XARA could not keep up with the receiver": XARA
  fell behind the radio's audio by 400 ms or more ("xara is falling behind
  real time" in its log), and its connections fail. The radio's processor is
  short for it: use
  ARDOP, and send the logs download on
  [#120](https://github.com/Guru-RF/OpenX6X00/issues/120), it helps the
  measurement. "audio: no receiver audio from the GUI for ... ms" in XARA's
  log is something else: the radio's audio stopped for a moment and came
  back all at once. XARA hears silence for that moment, drops the audio that
  came late, so its timing stays the air's, and does not count it as falling
  behind. Nor is one "falling behind" line of 100 to 300 ms: a block that took
  long, as when XARA makes its own frame to send, and drained at once. From
  400 ms on, the line after it says where XARA's time went while it fell
  behind: the processor time it had, its wait for the radio's audio, and the
  time it did not run at all (something else had the processor). "dropped
  unread" is receiver audio that waited 2 s and was thrown away.
- XARA's log is `/run/winlink/xara.log` (in the logs download too), its
  settings `/run/winlink/xara.conf`, written at each start: its commands on
  127.0.0.1:8300 and its data on 8301 (which Tailscale's userspace mode also
  opens to your tailnet, as ARDOP's), no KISS port, no web UI of its own.

XARA (MIT, by x0rro, carried on by NR5P) comes with the firmware built from
NR5P's source at a pinned commit, with x0rro's 0.1.3 modem and resampler and
five changes of ours: its sound card and PTT through the radio's GUI, its CW
ID with any callsign, a cancelled call that ends at once, a busy detector
that learns the radio's passband, and a search for data that needs less of
the radio's processor (`tools/xara/UPSTREAM.md`). The Rust crates in it are
MIT (some also Apache-2.0, Zlib or 0BSD) and the Rust standard library
Apache-2.0 or MIT; their texts are on the radio in
`/usr/share/x6100/licenses/xara`.

## Browser panel

The radio worked natively from a browser: `http://x6100.local/panel` (the
web configurator's Remote > Panel page). Not a picture of the radio's screen
but the radio's own controls, laid out for a touch screen, on a phone, a
tablet or a PC, portrait or landscape: what the closed phone app does, as a
web page, nothing to install, any device with a browser. Away from home it
works over Tailscale, and with [Tailscale Funnel](#tailscale-funnel) from a
browser paired at home on any device.

![The Panel page on a tablet](screenshots/web_panel.png)

- The spectrum and the waterfall, live from the radio's own FFT (a kilobyte a
  frame, fifteen a second: a tenth of the Screen page's bandwidth), with the
  frequency scale, the band plan strip, the VFO line and the passband.
  Tap or drag to tune, pinch (or Ctrl + the mouse wheel) to zoom, the wheel
  to tune by the step. Colours: Blue, Fire, Ice, Grey.
- The frequency: tap it for a keypad (kHz). BAND up and down, MODE, STEP,
  ZOOM, VFO A/B, LOCK; the knob buttons tune by the step. LOCK shows and sets
  the radio's [frequency lock](#buttons-and-knobs). While an app holds the
  frequency, the frequency is greyed and stays put, and LOCK stays as you set
  it.
- PRE, ATT, NB, NR, AGC, ATU on and off; VOL, SQL, RF GAIN and POWER with
  - and +, or a slider on a tap; ATU TUNE (a long press of the key); TUNE for an
  external tuner, a press to start and another to stop (see
  [TUNE for an external tuner](#tune-for-an-external-tuner)).
- FILTER: presets for the mode and the edges by hand, by the radio's own
  filter rules: in SSB and DIG both edges (presets 1.8 to 3.6 kHz); in CW
  and CW-R the width, around the key tone (100 Hz to 1 kHz), so an edge
  typed alone takes the other one along, as the radio's own Filter low and
  Filter high do, and the two typed give their width; in AM, NFM and
  SAM the high edge alone, the low one is always 0 (2.5 to 6 kHz); in WFM
  the same up to 8 kHz, the presets and the button showing the whole width,
  twice the edge (10, 12, 14 and 16 kHz). No edge goes past 6 kHz, 8 kHz in
  WFM (up to v0.3.12 10 kHz, which the base took as 16 kHz too). A field
  left empty, or holding no number, keeps its edge. The preset lit is the
  one whose edges the radio has.
- The S-meter, the power and SWR while transmitting, the battery.
- Spots: the DX cluster's spots as the radio filters them (see
  [DX Cluster](#dx-cluster)), newest first, tap one to tune to it; the calls
  stand on the waterfall too, an alert in orange.
- FT8: the FT8 / FT4 / FT2 app from the browser. Open starts it on the radio
  (Close ends it), its decodes come as they arrive, CQs and calls to you
  coloured, the sender's country and distance, "worked" when the log knows
  the call; tap a CQ or a call to answer it as a press on the radio's list
  does, CQ calls, STOP ends the transmission, AUTO and HOLD are the app's
  switches, TX is the app's TX Call (armed or off), MODE steps FT8, FT4,
  FT2, TX Hz sets the audio frequency. The QSO logs itself as always. The
  last rows are kept, so a page that opens later sees them. What the app
  does now and next is a timeline above the list, see below.
- CW: the text of the radio's [CW decoder](#cw-decoder) as it comes, DeepCW's
  or the classic decoder's (in CW mode);
  LOG takes the last call sign in it to the Log tab.
- Log: a QSO by hand (voice, CW, or a keyboard mode such as PSK31): call,
  RST sent and received, a name, LOG. During Field Ops the Panel shows
  the programme, reference, station and count. LOG adds to that activation.
  A change of activation before the radio writes the QSO cancels the entry.
  Reopening the tab reads the activation and its last stored QSO from the radio.
  Check the frequency, mode, UTC and reference there. Correct last QSO changes
  the call, reports or name in place, keeping those details and the next draft.
  Spot, automatic uploads for that contact and a manual QRZ upload of the log
  have separate results. Check any copies already uploaded after a correction.
  Outside an activation, and through Tailscale Funnel where the log editor
  and Field Ops are unavailable, LOG writes the day's log.
  The mode is the one of the digital app open on the radio
  (PSK31, PSK63, OLIVIA, CONTESTI, JTTY, RTTY, SSTV, FT8, FT4, FT2, JS8, WSPR), else
  the radio's (CW, SSB, AM, FM, and FT8 or FT4 on their frequencies). In CW
  or CW-R it is CW, also with RTTY or SSTV open (they leave the mode free).
  The radio's message names it. In USB-D or LSB-D with no app open, away from
  FT8 and FT4, the radio can't tell (a program on TCI or the USB audio isn't
  known): the QSO is logged without a mode, the radio says so, and it waits
  for Wavelog until the mode is set on the Logs page.
- Keys: the front keys and knobs, for the radio's menus and apps; the Screen
  tab shows the radio's display, so an app opened with APP is worked from
  here. The [Browser remote](#browser-remote) is the same thing full size.
- Sound (the RX audio in the browser) and Mic (the browser's microphone while
  PTT is held) as on the Screen page, over the TCI server; PTT without Mic
  keys the radio's own microphone.
- GPS: the phone's position to the radio, for Field Ops when no GPS is
  plugged in (see [Field Ops](#field-ops-sota--pota)), and the phone's clock
  with it. The browser asks first, and gives a position to the https page
  only. It is sent when the phone moved 20 m or more and every two minutes
  standing still, as soon as the browser is paired (a browser that only
  watches sends nothing); a second press stops it, and the radio keeps the
  last one ten minutes. The radio sets its clock from the phone's when it is
  more than 0.3 s off and nothing else keeps it, neither NTP (WiFi) nor a GPS:
  in the field, so FT8 and the other digital modes have the time right. The
  radio says "Clock set from the phone: +12.3 s", and the clock goes into
  the radio's RTC too. A round trip over a second is not taken.
- Light: a light theme for the sun. App: the panel alone, without the
  configurator's header, for a phone. Fullscreen.
- Keyboard: left and right arrows tune (Shift: ten steps), `[` and `]` the
  volume. Hold Space to talk with the PTT button focused. To use Space
  with nothing focused too, enable "Space bar keys the radio when no control
  has focus" in this browser's PTT options (off by default). Space on
  another button presses that button. Radio shortcuts stay off in fields,
  lists and dialogs.
  Enter or Space on a key of the Keys tab is a short press of it. On a side
  tab the arrows go to the next tab and do not tune.
- Phone in portrait: the radio on top, the Spots, Keys and Screen tabs below.
  Tablet or PC in landscape: side by side. The page follows the screen.

What the page shows is the radio's state, never what it hopes. A tune or a
level (the frequency, VOL, SQL, RF GAIN, POWER) shows at once, in faint
italics, until the radio confirms it; the VFO line on the panorama stays
where the radio is meanwhile. When the radio refuses it (another place has
control, LOCK or an app holds the frequency, a frequency the radio does not
tune, the radio busy) the status line says why and the radio's own value
shows again; a change neither confirmed nor refused within two seconds goes
back to the radio's value too. A browser that only watches, or does not
have control, does not send the change at all: it says why and opens the
pairing or Take control dialog. With LOCK on, the frequency stays and the
status line says so. A text of the status line that says how things are
("Take control first", "On the air", "LOCK is on", "The radio does not
answer") goes once it is no longer so, within a second; news ("QSO logged")
stays until the next.

The page talks to the GUI's remote WebSocket (port 50002, the Screen page's;
the https page at `wss://<address>/ws/remote`, which the web server hands on):
`panel 1` subscribes to the state (`state {...}` as JSON: frequency, mode,
filter, the switches and the levels, whenever something changes; `lock` is 1
while the frequency is locked by the user or held by an app, `ulock` the
user's lock alone; `kt` the key tone, and `cwrise` 1 where CW's tone rises
as the dial goes up, as CW-R's does, the X6200 with Xiegu's base: its CW
passband lies like CW-R's; `carrier` the carrier's distance from the dial in Hz, from where the
LSB or USB passband lies: 0, but in RTTY with Dial on Mark), the
S-meter (`m <dB>`, ten a second), the TX meters (`t <W> <SWR> <ALC>`), the
bands and the band plan (`bands`, `plan`; again when either changes: another
plan or region, a band edited on the web page), the spots (`spots [...]`) and the
spectrum as binary frames (16 bytes header `{u16 0xFFFF, u16 bins, u32
centre Hz, u32 width Hz, u32 sequence}`, then one int8 dB per bin). The
state reports the selected width in Hz as `span`. The values `zin`, `zout`
and `widest` give the zoom IDs for one step in, one step out and the widest
view on this radio.

`psd?`
(no role needed) asks for the spectrum before the screen's processing: one
binary frame, to that client only (20 bytes header `{u16 0xFFFC, u16 bins, u32
centre Hz, u32 span Hz, u32 sequence, u8 kind, u8 flags, u8 zoom, u8 0}`, then
an int16 a bin in tenths of a dB, -32768 for no data). Kind 1, the X6200, is
the base's own spectrum in dBm over all it sends (192 kHz at zooms 1 and 9,
384 kHz at zoom 10). Kind 2 on the X6100 gives the waterfall's FFT in dB
without the zoom's lift. Flag bit 0: just
tuned, the data may still be of the frequency before. The answer is `err psd:
no spectrum yet` before the first one, `err psd: busy` when the client's queue
is full, and `err unknown command psd?` on firmware without it. `set NAME
VALUE` changes the radio: `freq`, `mode` (0-7, the order of the mode list; 8 SAM and 9 WFM on the X6200),
`agc` (0-3), `pre`, `att`, `nb`, `nr`, `atu`, `lock` (0/1: the user's lock; an app's hold stays), `sql`, `rfg`
(0-100), `vol` (0-55 on the X6100, 0-100 on the X6200), `pwr` (tenths of a watt: 1-100,
1-80 on the X6200, 1-50 there on battery), `step`, `zoom` (1-8, plus 9 for 192 kHz and
10 for 384 kHz on the X6200), `band` (+1/-1), `vfo` (toggle), `filter LO HI` (in Hz, as the radio keeps them: in CW
centred on the key tone, the low edge no lower than 0; in AM and FM LO is
0). A `set` the radio refuses is
answered `err ...` (`err freq: locked (LOCK, or an app holds the
frequency)`, `err freq: not a frequency this radio tunes`, `err NAME: the
radio is busy, try again`, `err unknown setting NAME`, the role and
control refusals) and followed by the whole `state`, changed or not, so a
client that showed what it asked for can show the radio's again. One the
radio drops because an app locked the frequency, mode or band in between
gets no `err`, but the whole `state` goes to every panel client. The keys
and knobs go as on the Screen page. The apps: the FT8 list's rows come as `ft8r {...}` (id, type,
text, call, grid, audio Hz, SNR, to me, worked, distance, country and
`flag`, the number of its flag as the radio's list draws it, -1 for none), the app's
state as `ft8 {...}` (open, proto, cq, tx, auto, hold, sending, txf, next,
gatherer selected, gathering while running, limit in minutes),
the CW decoder's text as `cw "..."`; `ft8 open|close|cq|stop|auto|hold|mode`,
`ft8 txcall`, `ft8 txfreq HZ` and `ft8 reply ID` work the app.
In ordinary FT8 and FT4, `ft8 cq` acts like a tap on TX CQ and `ft8 cqrun`
acts like a hold. The `cqrun` field stays 1 while TX CQ is repeating,
including during a contact. Send `ft8 stop` to end the run and disarm TX.
The `digmax` field gives the current digital power ceiling in tenths of a
watt. With control, send `ft8 power N` in the same units. A queued message
can stay in place. The radio checks RX and the power limits again before
applying the change. Check the returned panel state for the setting.
`ft8cap handback` tells the panel that a paired operator or admin can request
`control handback` in RX. This takes control only from the front panel or
when control is free. Check the returned `ctl` before acting. The same roles
can send `ft8 stop` while the front panel has control, even during FT8 TX.
This leaves control with the front panel and grants no TX permission.
`ft8 gatherer 1` selects Gatherer, `ft8 cq` starts it and `ft8 gatherer 0`
turns it off. Set `ft8 limit 0|5|10|15|30|60` before starting (0 is unlimited).
`wefax
open|close|auto|cont|save|clear|plan|unplan` works the WeFax app as its buttons
do (RX Auto, RX Cont, Save, Clear, Auto Plan on and off; operate and control, `err wefax WHAT` for one it
does not know), and the panel state's `app` names the digital app open
(`"FT8"`, `"WeFax"`, `""` for none); its state comes as `wefax {...}` (open,
auto, fax: a chart coming in, tx and txp, gen: a new picture, rows kept,
freq, station, saved: the last file written to `/mnt/wefax`, saves), and to
a client that sent `wefax rows 1` (no role needed) the picture row by row as
binary frames (8 bytes header `{u16 0xFFFE, u16 width, u32 the row's number
in the picture, from 1}`, then a grey byte a pixel); to a client that sent
`ft8 wf 1` (no role needed either) the FT8 app's own waterfall row by row,
binary too (`{u16 0xFFFD, u16 bins, u16 low Hz, u16 high Hz}`, then a signed
byte a bin, dB over the noise floor, the app's filter from its low edge to
its high one); `js8 open|close|cq|autocq|hbnow|hb|auto|hold|speed|stop`,
`js8 txfreq HZ`, `js8 select CALL` and `js8 send TEXT` (500 characters at
most, macros filled as on the radio) work the JS8 app as its buttons do
(operate and control); its messages come as `js8r {...}` (id, utc, snr,
audio Hz, speed, tx: ours, me, cq, hb, grp, lc: low confidence, part: still
coming in, chk, fr, to, g: the sender's locator, x: the text), the last 64
again to a client that connects later, a message coming in keeping its id as
it grows; its state as `js8 {...}` (open, busy, sending, acq, hb, auto, hold,
speed, frame and frames, txf, selhz, hbmin, next in seconds, sel, where,
text, and note, noteerr, notefor and notes: the answer to the last command,
"Queued: 3 frames, 45 s" or why not, and that command's word); `js8 wf 1`
brings its waterfall as FT8's. A text message longer than 1023 bytes is
answered `err message too long for the radio`; the FT8 state carries the timeline too (`in` ms to our next slot, `slot` its length, `rep`
the sends left, `qso`, `hound`, `nocall`, `logged` and `logged_s`), once a
second while a countdown runs; `log CALL|RSTS|RSTR|NAME`
writes the day's log and is answered with `logged ok|no`. `logq ID CALL|...`
is the same QSO with a number the client chose (the Panel takes 53 random
bits, so no two tabs or reloads of a browser pick the same), answered
`logged ID ok|no` to the clients of the session that sent it; the radio
keeps the last 64 answers, each bound to its QSO: a number a session sent
before with the same QSO is written only once (the answer goes out again),
with another QSO it is answered `logged ID conflict` and not written.
`logq? ID CALL|...` asks for one again: `ok`, `no`, `pending` (still being
written), `conflict` (the number holds another QSO) or `unknown` (never
seen, the radio restarted since, or no longer kept). `pos LAT LON [ACC]`
(operate, no control needed) gives the radio the phone's position, in
degrees, its accuracy in metres; `err pos LAT LON [ACC]` for one that is no
position. `clk? MS` (MS the client's time in ms since 1970) is answered
`clk MS OURS`; `clk MS RTT` (operate), the client's time and the round trip
it measured, sets the radio's clock to MS + RTT / 2 and is answered `clk set
D`, D the difference in ms, or, leaving the clock alone, `clk ok D` (0.3 s
or less off), `clk ntp D` (NTP keeps it), `clk gps D` (ntpd follows
the USB GPS), `clk slow D` (a round trip over a second). After `size` the radio lists its keys (`keys GEN APP
...`: the X6200 has no PRE, V/M, AGC or LOCK key) and, to a panel, `modes 8|10`
(the X6200 adds SAM and WFM; `set mode` with one the radio has not is answered
`err mode: not on this radio`), `volmax 55|100`, the AF volume's range, and `pwrmax 100|80`, the top of
`pwr` in tenths of a watt. The greeting `hello <version> <boot>` ends with a
number chosen when the GUI started: a client that sees it change knows the
radio restarted. Sessions and control: `pair?` puts a code on the radio's
screen, `pair CODE NAME` answers `paired TOKEN ROLE TX`, `auth TOKEN` at each
connection answers `role view|operate|admin TX NAME`; `control take|release`
and the radio's `ctl none|local|tci|browser NAME MINE` say who controls the
radio (while the code shows, the screen mirror of unpaired viewers pauses:
the code is for the eyes at the radio); an admin's `sessions` lists the paired browsers as JSON and `revoke N`
ends one; `unpair` forgets the caller's own; `tx 0|1` goes to every client
when the radio keys or unkeys. `key PTT 1 N` keys the radio's own microphone,
N the page's number for this press, and is repeated every second as the
lease; `key PTT 0` lets go (see Transmitting from the browser). `tune 1 N`
starts a TUNE for an external tuner the same way, repeated every second while
the state says `"tune":1` (`"tune_s"` its time limit); `tune 0` stops it, one
the radio or another page started too with operate and control; the radio's
refusals and stops come as `err tune: ...` and `err tune stopped: ...`. Settings > General > BROWSER REMOTE turns the
server on and off for both pages. A page opens on a tab with `/panel#ft8`,
`#cw`, `#log`, `#keys` or `#screen`.

### When the link drops

Both pages, Panel and Screen, say how each of their links to the radio is
doing, in the bar at the top: Link (the commands and the state), Spectrum
or Picture, Sound and Mic, each green when flowing, amber when connected but
silent (the radio does not answer: what is shown is old), red when down, grey
when not in use; then Access (what this browser may do) and Control (who
operates the radio), see Pairing and control below. The controls grey out and the panorama says how old the
shown state is ("What is shown is from 12 s ago") the moment the connection
is lost or stalls, so a stale page never looks live.

The page comes back by itself: one second after the loss, then two, four,
eight, at most fifteen seconds between tries, with a Try now button. It also
says why it waits when it can tell: the radio not reachable (off, restarting,
or on another address after a network change), the browser remote turned off
(with the button to turn it on), an update being installed (the page returns
when the radio has restarted). A changed boot number says "The radio
restarted".

Nothing crosses a gap on its own. A key held when the link went is released
and stays released (the radio drops it as well), a transmission from the
browser microphone ends, a tune on its way is dropped: when the page is back
it shows the radio's real state and the operator presses again, on purpose.
Nothing is replayed: not a frequency, not a PTT, not a CQ, not a QSO. What
the operator typed is kept: the log fields, the chosen tab, through a lost
link and a reload.

A link that stalls (connected, but the radio does not answer) counts as lost
for everything that touches the air, because what the page sends meanwhile
waits in the connection and would arrive late, all at once: the transmission
ends on the page (the PTT button shows "TX ended", the status line "The radio
does not answer: keys released, press again when it answers"), held keys are
let go (the releases follow whatever is stuck, so they arrive too), a tune on
its way is dropped, and a key, a knob, a setting, an FT8 command or PTT
pressed meanwhile is not sent ("The radio does not answer: nothing is sent
until it does"). The link counts as back when the radio answers a ping sent
after the silence: by then everything that was on its way from the radio has
been read, so the page shows its real state before the next press. The page
asks again every few seconds until it is answered, so an answer the radio
dropped on the way (its queue for the page full) does not keep it stalled.

A QSO from the Log tab is the one thing that must not be lost or doubled, so
each goes with a number of its own and shows "sending..." until the radio
answers "logged" or "refused". One sent into a gap ("waiting for the
connection"), or left without an answer by a reload, is asked about when the
link is back, and the radio's answer settles it. When the radio has no
record of it (it never saw it, restarted since, or no longer keeps the
answer: it cannot tell which), the row says so and leaves it to the
operator. Check again asks only for the receipt. The Panel holds another
entry for that call until the radio answers or you choose Forget. Check
the Logs page before doing so. Enter the QSO again only if it is missing.

The number is one no other tab and no reload of the browser picks, and the
radio's answer is bound to the QSO it was given for, so two Panel tabs open
side by side never take each other's "logged". The QSOs waiting for an
answer are kept in the browser one by one, so neither tab's list overwrites
the other's and a reloaded tab still has its own (without the browser's
storage, as in some private windows, they live as long as the page). A
number the radio already holds for another QSO shows as a receipt
conflict. Check the Logs page as for a missing answer.

### Pairing and control

Anyone on the network can open the Panel and the Screen page and watch: the
spectrum, the picture, the state, the sound. To operate the radio a browser
is paired once, with a code the radio shows:

1. The page's bar says "View only · Pair to operate". Tap it, or any key or
   knob on the page, which opens the same dialog: the radio puts a six-digit
   code on its screen for two minutes (Settings > General > BROWSER REMOTE >
   Pair code shows it again, and the card shows it too).
2. Type the code and a name for the browser ("Kitchen phone", "Shack PC").
   Three wrong tries burn the code; Pair asks for a new one. A browser gets a
   new code at most every 30 s, and after each burned code it waits twice as
   long as the time before (1 min, 2, 4, up to an hour), with "Pairing paused"
   on the radio's screen and in the dialog: guessing the six digits from a
   browser would otherwise take less than an hour. Settings > General >
   BROWSER REMOTE > Pair code gives a code at once and starts the waits over.
3. The browser is paired: the bar shows its name, and it stays paired through
   reloads and restarts of either side (a token in the browser's storage,
   shared by the Panel and the Screen page). The radio keeps up to sixteen
   paired browsers in `/mnt/remote_sessions.conf`, each as a hash (SHA-256)
   of its token: the Files page hands out what is in `/mnt`, and a hash is no
   use to whoever reads it. A file from before the hashes is converted at the
   first start; the browsers paired before stay paired.

The first browser ever paired is the admin: it operates the radio and manages
the others (Sessions in the bar lists them, with their name, their address,
"via Funnel" for one last seen from the internet, whether they are connected
now and when they were last seen; Revoke ends one at once, its open
connections included). Every later browser is an operator:
it operates the radio but manages nothing. A browser unpairs itself from its
name in the bar. Settings > General > BROWSER REMOTE > Forget all revokes
every browser at the radio, for a radio that changes hands or a code that
was seen by the wrong eyes; the next pairing is the new admin.

What a browser may do:

| Role | Watch and listen | Log a QSO | Tune, mode, keys, knobs, PTT, FT8 | Manage browsers |
|------|------------------|-----------|-----------------------------------|-----------------|
| View only (not paired) | yes | no | no | no |
| Operator | yes | yes | yes, with control | no |
| Admin | yes | yes | yes, with control | yes |

Control: one holder at a time for what touches the RF side (frequency, mode,
filter, keys and knobs, PTT, the FT8 app), so two browsers, a TCI client and
the operator at the radio never fight over the VFO without knowing. The bar
says who has it: "Control: free" (the first to tune or key takes it), "In
control · Release" (this browser), "Kitchen phone · Take control", "At the
radio · Take control" (someone used the radio's own keys or knobs), "TCI
client · Take control". A key, a knob or a setting pressed in a browser
without control is not sent to the radio: a Take control dialog opens, says
who has control, and its button brings control here (as the button in the
bar does at any time); the status line then says "In control", and no longer
"Take control first". One exception: while the radio transmits, control
stays where it is until the transmission ends.
Release gives it up without anyone taking it. The radio's own keys and knobs
always take control back (the operator standing at the radio has the last
word). A browser takes it again on request or, on the
[FT8 page](#ft8-in-the-browser), automatically in RX if you choose.
A TCI client takes it as the knob always did, the moment it tunes or keys,
unless someone is on the air.
What it only asks (the frequency, the TX state: a logger through Hamlib asks
at every poll) takes nothing, and control stays where it is.
When it keys while it does not have control (it tuned nothing, or someone
took control since), control goes back when that transmission ends: to the
browser, the radio or the program it came from, or free if it was free or
that browser left meanwhile; not when a knob at the radio took it during
the transmission.
Mic on keys the browser's microphone through the TCI: during such an over
the bar says "TCI client", and after it control is where it was, with no
Take control needed. The page gives the browser's key on its TCI link, so
the radio does not ask about it before it transmits (Ask before TX, under
[TCI server](#tci-server)): the pairing decides, and a browser whose
session may not transmit is refused without a question. A page left open
since before the update that brought this gives no key, and the radio asks
about it as about any TCI client until it is reloaded. Sessions lists, under
the browsers, the TCI programs the radio was answered Always for, with
Forget, which makes the radio ask about that program again. The TCI page's "Clients may" (or Settings > General >
TCI SERVER > Clients) set to Listen only makes TCI clients hear and follow
the radio without tuning or keying it, for a shared network. A browser that
loses its link loses control with it. Web Logs and the configurator pages
are not gated: they change settings, not the air.

### Transmitting from the browser

A PTT press from a page is a request; the radio answers, and the button
shows what the radio did, never what the page hoped:

- PTT (hold), with "TX audio: microphone at the radio" or "browser
  microphone" under it, so what will go on the air is known before the
  press. Mic on means the browser's microphone; Mic off, the radio's own.
  When the browser's microphone is wanted but not ready (not granted yet,
  refused, gone) the press is refused with "No TX" and the reason: the
  radio's microphone is never used in its place.
- Keying... until the radio confirms it is on the air (within 1.5 s, else
  "No TX: the radio did not key"); ON AIR with the seconds counting; on
  release Unkeying... until the radio confirms RX. If a short press never
  gets a TX report, the button is ready again after 1.5 s. If TX was
  reported and RX is still unconfirmed, check the radio before trying again.
- TX ended, when the radio ended it: the link dropped or stalled, the
  microphone went away, the page lost sight of the key (a tab switch, a call
  on the phone), the lease ran out. The operator presses again, on purpose.
- TX (not this browser), while the radio is keyed from elsewhere.
- No TX and the reason, for 5 s after a refused press. A reason that is how
  things are (control elsewhere, the radio not answering, the microphone not
  ready) goes once it is no longer so: after Take control the button is
  PTT (hold) again at once.

A held PTT is a lease. With the radio's microphone the page renews the key
every second: three seconds without a renewal (the link gone, the page
frozen) and the radio unkeys by itself, as it does after three minutes on
the air whatever happens; the page is told why ("ptt released: no renewal
from the page"). With the browser microphone the TCI rules apply: the radio
unkeys half a second after the audio stops and after three minutes. Nothing
keys the radio across a gap: a reconnect never re-presses PTT, and every
press has a number of its own that its renewals carry. A hold the radio let
go (the lease ran out, three minutes, a release) stays over: renewals of it
that a stalled link delivers late are ignored, only a new press keys again.
A press where the radio may not transmit (outside the
[amateur bands](#amateur-bands-only), receive only) is refused with the
reason, "no TX on 27.185 MHz: outside the amateur bands (Settings > TX
Cal)", and nothing is keyed. So is a press while the base sends no data,
with "no data from the base" (see
[No TX without data from the base](#no-tx-without-data-from-the-base)).
A Panel or Screen page left open since before the update that brought the
numbers cannot key the radio's own microphone until it is reloaded: its PTT
button shows "No TX" and the status line "this session may not transmit
from a page older than the radio: reload the page". With Mic on (the
browser's microphone, through the TCI) such a page still transmits, once
allowed on the radio, which asks about it as about any TCI client (Ask
before TX, under [TCI server](#tci-server)).

#### PTT options

PTT options, under the Panel and under the Screen page, are kept per browser
(a phone with its headset keeps its own), and each is off until chosen
(#241):

- PTT button: Hold to talk, or Tap on, tap off. A tap keys, the next tap
  unkeys, and the button says "tap to stop" while on the air. The radio's
  three minutes still end a transmission, and so does the page going out of
  sight. Space stays held to talk.
- Bluetooth headset button: Off, Play/pause (the middle button), Next track
  or Previous track, each a tap on, tap off; or Speaker mic, held to talk,
  for a Bluetooth speaker mic whose PTT sends forward when pressed and
  backward when let go: it keys while held. For this the page plays a few seconds of silence in a loop and is the
  phone's media player ("PTT", OpenX6X00 in the notification), and the
  headset's buttons come to it as to any player. A phone needs a tap on the
  page once before it plays. The buttons work while the page is on screen; a
  page out of sight lets PTT go and keys nothing. A phone's volume keys, and
  the selfie remotes that send them, never reach a web page: a remote that
  sends Space (a small Bluetooth key or presentation clicker) is held to
  talk instead.
- Headset mute as PTT: for a headset whose mute sends digital silence, such
  as one that mutes when its boom is raised. With Mic on, the headset's sound
  keys the radio (about 0.1 s after the boom comes down) and its silence
  unkeys it (about 1.5 s after the boom goes up). It arms only once it has
  had some sound and then digital silence (below -90 dBFS), so a phone's own
  microphone, never that silent, keys nothing; mute the headset once to arm
  it. A transmission it keyed that the radio ended or refused waits for the
  mute again before it keys once more; a PTT keyed otherwise is not unkeyed
  by it.

The line under the options says what each still waits for (a tap on the
page, Mic on, the mute). Through Tailscale Funnel they work the same.

TUNE for an external tuner (the button beside ATU TUNE) is a press, not a
hold: Tuning... until the radio says it tunes (within 2 s, else "No tune",
the radio did not start it), then TUNE with the seconds against its
limit ("TUNE 4 / 15 s"), the power and SWR on the meter; a press stops it.
While it is on the page renews it every second as a held PTT is renewed: if
the link drops or stalls the radio stops the tune three seconds after the
last renewal it got ("tune stopped: no renewal from the page"), and its time
limit ends it in any case. On a stall the page also sends the stop behind
the renewals still stuck in the link, so that if they get through late the
stop comes with them. A tune started at the radio shows on the button
too ("from the radio"), and a press stops it. Refused as PTT is (a browser
that watches, a session without TX, control elsewhere), and where the radio
would not tune ("No tune" and why); as with PTT, "No tune" goes once its
reason does (control back here, the radio back on receive after "on the
air").

### What the FT8 app will do next

The FT8 tab shows the app's automation as a timeline, Listening > Queued >
Next slot > Sending > Logged, the current step lit, with the facts under
each: who AUTO answers, the queued message and its station, the seconds to
the slot it goes out in and the tries left, what is on the air, the last
QSO logged and how long ago. The line under it says the same in a sentence,
with the condition: "Next: ON6URE JO21 in 7 s (every 30 s, our 15 s slot),
until a station answers or CQ off", "Listening, nothing queued. AUTO: a
station calling you is answered by itself. CQ calls, a tap on a CQ answers
it", "No callsign set on the radio: the app decodes but never transmits".

Three things are kept apart: a message queued but not armed (TX off: it
stays a draft, the dry run), one armed (TX on: it goes out in the next slot
of ours, counted down) and one on the air. TX is the app's TX Call: off, the
app listens, decodes and queues and nothing keys the transmitter, so a new
setup, a doubtful antenna or a first look at a band costs no transmission;
CQ, a tap on a call or TX itself arms it, and the radio says so on its
screen as well ("TX off: receive only until TX Call, CQ or a call is
pressed").

For FT8 or FT4, set **CQ limit** and select **Gatherer** beside AUTO.
**Ready** means it is selected. Press **Start CQ** to begin. **Running**
stays lit through each contact and the next CQ. **End run** or **STOP**
disarms TX. The limit covers the entire run, even if the browser disconnects.

The decodes are listed under the buttons, the newest at the bottom as on
the radio. The button "Newest at the bottom" turns
the list round to "Newest on top": each new decode then comes in right under
the buttons, which stay in view (on a tablet in portrait the list is taller
than the screen). This browser keeps the choice. At the bottom, the list
follows the newest once you have scrolled to its end; on top, what you are
reading stays put while you are scrolled down. The distance is in km or in
miles as the radio's Settings > Display > INTERFACE > FT8/FT4 info has it
(mi or Country + mi), or as its Settings > General > STATION > Units says
when that is Metric or US; the radio's "Saved QSO" message follows it too.
The sender's country has its flag in front, the radio's own as on its FT8
list; a call of no known country has neither.
Up to v0.3.9 the page showed km only, the radio's message too (issue #227).

STOP is one button with one stated outcome: the transmission under way and
the queued message are dropped, CQ goes off, TX goes off; the line then
says what stays armed ("AUTO stays on and answers callers once armed") until
the state moves on. CQ off alone stops the calling and keeps the rest; AUTO
off stops the answering; Close ends the app.

All of it runs on the radio: CQ and AUTO go on calling and answering when
the page closes or loses its link, and a page that opens later finds the
timeline where the radio is. The same holds for the radio's other automation
the browser does not drive: JS8's AUTO, heartbeats and acks and WSPR's TX %
beacons (set on the radio, off whenever their app opens, see JS8 and WSPR)
continue on the radio until stopped there.

## Browser remote

The radio in a browser: its screen live, every front key, the three knobs,
the audio both ways. A phone, a tablet or a PC on the same network opens
`http://x6100.local/remote` (the web configurator's Remote > Screen page) and works the
radio as if standing in front of it, apps and settings included, since it is
the radio's own screen that is shown. This is what the closed phone apps did;
here it is a web page, nothing to install.

<!-- IMG web_remote.png: the Remote page in a browser -->

- The screen: streamed as JPEG frames, up to ten a second, by the GUI itself
  (`remote_server.c`, WebSocket on port 50002). An unchanged screen is sent
  once a second. The Walkie Talkie portrait screen is shown upright.
- Picture (next to Fullscreen): Sharp sends the whole screen as it is (about
  40 kB a frame with a moving waterfall), Balanced the same at a lower JPEG
  quality (about 33 kB), Fast half the size, drawn over the whole picture
  (about 12 kB). The frames a second follow the link: on a WiFi link that
  carries 150 kB/s, Sharp gives about 4 and Fast about 9. The choice is kept
  in the browser. A frame goes out only when the last one has reached the
  browser, so a slow link shows fewer, current frames rather than late ones.
- The keys and knobs are where the radio has them. Over the screen, the
  radio's top side: PTT on the left, BAND down and up over AM, CW and SSB,
  and on the right A/B, PRE, ATU over V/M, AGC, FST. Left of the screen, top
  to bottom: VOL, POWER, GEN to DFL and the MFK. F1-F5 under the screen. Right
  of it LOCK and the MAIN knob. The page takes the layout of the radio it is
  on: the X6100 has GEN, APP / KEY, MSG / DFN, DFL in two columns, the X6200
  GEN, APP, KEY / MSG, DFN, DFL in two rows, and A/B, ATU, FST in one row
  (it has no PRE, V/M, AGC or LOCK key, so the page shows none). On a phone
  the screen takes the whole width, with the left column and the MAIN knob
  under it, each on its own side. Up to v0.3.13 the knobs and all the keys
  were in one block right of the screen, on both radios (issue #318).
- A key is held as long as it is pressed, so long presses work; the page
  releases every key it holds when it loses the connection.
- VOL, MFK and the MAIN knob: drag around the ring, the mouse wheel over it,
  or the - and + buttons. A click or a tap on the VOL or MFK knob is its push,
  as on the radio; held, the knob stays pushed until you let go (a long
  press). A drag is a turn, never a push.
- Keyboard: F1-F5, left and right arrows turn the main knob (Shift: ten
  detents at a time), `[` and `]` the volume, PageUp and PageDown the MFK.
  Space follows the Panel's PTT option. Tab goes to a key, a knob's - and +
  or the VOL or MFK knob; Enter or Space there is a short press of it.
  Enter elsewhere does not push the MFK.
  Radio shortcuts stay off in the picture list and in dialogs.
- Sound: the RX audio to the browser, over the TCI server (so TCI must be on,
  the default). Browsers need a tap before they play: press Sound once.
- Mic: the browser's microphone goes to the radio while PTT is held, over the
  TCI server as any TCI client does it, with the paired browser's key, so
  the radio does not ask before it transmits (Pairing and control, above). Browsers only give the microphone to
  an https page: open `https://x6100.local/remote` and accept the radio's
  certificate, once for that address: the page's picture, sound and
  microphone come through the same port (see HTTPS under
  [Web configurator](#web-configurator)). Without Mic, PTT keys the radio's
  own microphone or hand mic, as the PTT key on the radio does.
- Fullscreen fills the display with the remote; the status line shows the
  frame rate and the bandwidth (about 300-500 kB/s with a moving waterfall).

Where: the Remote link in the web configurator's menu. Settings > General >
BROWSER REMOTE turns the server on and off (on by default) and shows who is
watching; the web page offers to turn it on when it is off. The port is in
`/mnt/remote.conf`. Up to four viewers at a time, the Panel and Screen pages
together, two of them at most from the internet through
[Tailscale Funnel](#tailscale-funnel).

The screen is streamed even while the radio's panel is dark (Screen off after,
Screen always off): a radio with its screen off, worked from the browser, is
the intended setup for a remote shack corner. While the page is open the
[screensaver](#screensaver) waits: the page shows the radio's screen. The link's health, the greyed
last picture with its age when the link drops, the reconnection and what is
never replayed across a gap are as on the Panel page (When the link drops,
above); so are the pairing, the roles, control of the radio and the PTT as
the radio confirms it (Pairing and control, Transmitting from the browser,
above): anyone on the network watches, a paired browser operates. The web
configurator itself has no login: use it on a network you trust. Pages from
other sites cannot connect (the browser's Origin is checked), nor can Pat's
Winlink mailbox (port 8080). So the Panel and the Screen page do not connect
either when you open them at port 8080 of your own computer, through an SSH
tunnel or a forwarded port: use another port for that, 8000 for instance.

## Browser apps

The web configurator's Apps menu works the radio's apps from a browser, over
the Panel's link (the same port, pairing, control and health chips, see
[Browser panel](#browser-panel)). The radio does the work on its own, with
or without the page: it decodes, answers and saves as it does when no browser
is open, and a page that closes or drops leaves it as it was. Anyone on the
network sees the pages; a change needs a paired browser in control, as on
the Panel. These pages came from OlivLoze's fork (f4oli-apps).

The JS8 and WeFax pages try to open their app once when the browser is
paired and in control and the radio has no digital app open. They leave
any other running app alone. After you select Close, select Open or load
the page again to restart the app. FT8 waits for you to select Open.

### FT8 in the browser

Choose **Apps > FT8** (`/ft8`) for FT8, FT4 or FT2 on the radio. The page
uses the configured callsign and locator each time it opens. The browser
shows the waterfall, map, band activity and current exchange. A wide screen
shows all four together. On a phone, choose the waterfall, map or list only
in **Display** and switch between reports and **QSO**. The map shows stations
heard in the last half hour. A tap on the waterfall sets the TX tone unless
you turn that off in Display.

Tap the mode button beside **Arm TX** at the bottom, then **Open** to start
FT8 if the radio is idle. If someone else has control, tap an action in RX
to bring up **Take control**. Taking control alone never arms TX.

- If you use the knobs and the browser together, select **Automatically take
  control** in **Radio controls**. This browser remembers the choice. With
  the FT8 page in focus it asks for control back from the front panel as
  soon as it sees live RX. It leaves another browser or TCI client in control.
  On older firmware, use **Take control** manually.
- Tap the **speaker** at the top to hear the receiver on a phone or desktop.
  The app must be open and the radio's [TCI server](#tci-server) on. Sound
  starts muted, falls silent during TX and resumes in RX. Tap again to mute.
  Hiding the page or losing the radio link turns sound off. Tap the speaker
  again to listen. Listening takes no control and uses no microphone.
- Use the arrows beside the dial to step through presets, or tap the dial to
  select a preset for FT8, FT4 or FT2. The page waits for the radio to confirm
  each step. Losing control or the connection cancels the remaining steps.
  Check the frequency before transmitting.
- **A** and **B** mark even and odd slots on each decode. The indicator
  beside the countdown highlights the current slot.
- In FT8 or FT4 with Hound and Gatherer off, **Call CQ** sends one CQ.
  **Repeat CQ** keeps calling just like holding F3 on the radio. Both arm
  TX and leave **Auto** unchanged. While repeating, tap **Stop CQ** or
  **Stop** to end the run and disarm TX.
- Drag the map to pan, use **+** and **−** to zoom, **Reset** to return to
  the near view and **Lock** to keep the view in place. **Sat** toggles the
  satellite image.
- In RX, tap a fresh report or a station on the map to review a reply.
  Confirming the reply arms TX.
- **During FT8 TX, tapping a fresh report selects the next reply directly.**
  The current transmission finishes. Once the radio reports RX the page
  submits the reply, replacing the queued message and arming TX. This
  requires control and TX permission. It is available in ordinary FT8 only,
  with Hound and Gatherer off. Tap another report to change the choice,
  or **Next · CALL ×** to cancel.
  The choice lasts at most 15 seconds. Leaving the page, losing control
  or the link, changing frequency or pressing **Stop** cancels it.
- **Stop** sends the request straight away, even during FT8 TX or with a
  dialog open. A paired operator or admin can also stop FT8 after a knob
  turn gave control to the radio. Wait for **RX · TX off · queue empty**.
  If Stop is unconfirmed, check the radio immediately. Closing the page,
  pausing reports or losing Wi-Fi leaves the radio running.
- Tap the message beside the countdown or select **Queue & retries** in the
  radio controls. The radio queues one outgoing message at a time. The count
  shows how many sends remain for it. During TX it shows how many more may
  follow. A reply can advance the sequence before they are used.
  **Retries per message** counts the first send. It changes the radio's
  Retries setting for new messages. The current queue keeps its count.
  Final messages can use a single send. Hound uses its own timeout.
- Tap the selected **All** tab to hide worked stations, show
  CQ only or set a minimum SNR. Its dot is yellow while filtering and green
  otherwise. **QSO** shows the exchange. **Finished** lists contacts logged
  since midnight UTC in the current mode, across bands, including earlier
  sessions. The browser remembers display and filter choices.
- Choose **FT8 > Download today’s ADIF** on a phone or desktop to save the
  current mode's logged contacts for today UTC, across all bands. Select
  **All modes** to include the rest of the day's log. The radio exports
  saved ADIF records, including earlier sessions. Activity filters do not
  affect the download. If a new QSO is still being written, download again
  after it appears in the radio's log.
- During TX the page shows the power and SWR reported by the radio. In RX,
  tap each reading to switch its last transmission between peak and median.
  The mode button shows the power setting. In RX you can change **Set power**
  there with a message queued. Power stays locked during TX and tuning.
  To change band, mode or tuner settings, first **Stop** or **Clear** the queue.
- Tap **ATU** to switch the tuner on or off. With TX and Auto off, hold
  **ATU** for one second and release to enable it and start tuning.
  **Tuning transmits RF.** Check the antenna and frequency first. Move
  your finger off the button before releasing to cancel. Once tuning starts,
  FT8 Stop cannot stop the internal tuner.
- Tap the day and night ratings at the top left for five minutes of local
  activity and the N0NBH / HamQSL forecast shared with **Propagation**.
  In RX, a paired operator can select **Refresh on radio** without taking
  control. The radio uses its own internet connection, with at most one
  manual request every five minutes across all clients. The last successful
  forecast stays available offline. The age follows the published bulletin
  when its timestamp is available. Local activity is independent of it.
  On older firmware, refresh in **Propagation > Conditions** and set
  **Retries** on the radio's second FT8 button page.

### JS8 in the browser

Open **JS8 Settings** on Apps > JS8 (`http://x6100.local/js8`) to edit the
same Groups, Info and Status as on the radio's JS8 3:4 Settings page. Separate
up to ten groups with spaces or commas. The radio stores them in capitals
with an `@` before each name, up to 95 characters including spaces. Info and
Status answer INFO? and STATUS? and take up to 64 printable ASCII characters
each. Clear a field and save to remove its value. **Reload** discards your
edits and reads the radio's settings. Opening the page and saving settings
do not queue a transmission or turn on automatic replies.

For live directed messages in **JS8Spotter**, open JS8 on the radio. In
JS8Spotter's settings, enter the radio's LAN IPv4 address and TCP port
**2442**. Keep the computer on the same local network. The radio listens
while JS8 is open and sends complete `RX.DIRECTED` messages, including
traffic for other stations and groups. On [QO-100](#qo-100), `DIAL` is the
downlink in Hz and `FREQ` includes the audio offset. This receive-only subset of the
JS8Call API answers callsign and speed queries. JS8Spotter cannot change
the speed or transmit through it. Use a trusted network as there is no
password. The radio keeps up to four connections. When one more comes, the
computer that has the most loses one.

The inbox file is still available. After the first saved MSG,
**Download js8_inbox.txt** gets a copy of
`/mnt/js8_inbox.txt` without marking messages read. The inbox holds up to
200 messages for you and your groups. For scripts, fetch
`/files/js8_inbox.txt` again after changes. The radio replaces the file on
each save. Skip lines starting with `#`. Each v2 row has seven tab-separated
fields in order — ID, UTC time in milliseconds since the Unix epoch, `U`
(unread) or `R` (read), sender, destination, path and text.

For live traffic beyond the inbox, the radio's existing remote WebSocket
provides `js8r` messages with a `panel 1` subscription. For complete received
messages with a destination, look for `tx` and `part` both zero and a
nonempty `to`. This interface uses the radio's remote protocol.

The browser shows the radio's [JS8](#js8) app as four screens over its
buttons, as on the FT8 page.

- Waterfall: the app's own (five rows a second), the calls heard at their
  offset on the row they came in, the station selected in green and our TX
  offset in red. A click moves our TX offset there.
- Map: the stations heard at the locator they sent (called me, CQ,
  heartbeat, the others, each its colour), us at the radio's locator, and Sat
  as on the FT8 page.
- Band activity: the messages with the time, the dB, the audio Hz (F, T or S
  after it for Fast, Turbo or Slow), the sender's flag, a message still
  coming in in italics, growing as its frames arrive. HB hides the
  heartbeats and their SNR answers; Stations lists the stations heard
  instead (those that called us first) with their flag and how far they are:
  from the locator they sent, or about (≈) from their country's centre. A tap on a message or a station selects it on the radio, as its map
  does.
  When the radio changes band or frequency, a line with the new one sets the
  messages apart, as on the radio. Loading the page again clears these lines.
- Conversation: our messages, those to us and those of the station
  selected, and a box to write in (500 characters, Enter sends). With a
  station selected, chips fill in the usual questions (SNR?, GRID?, INFO?,
  STATUS?, HEARING?, AGN?), RR, 73 and our grid.
- The buttons: Open or Close, Speed (Normal, Fast, Turbo, Slow), TX Hz with -
  and + (10 Hz), CQ, Auto CQ, HB (on or off), HB now, Auto, Hold and Stop,
  as on the radio. Under them what is on the air or queued, what goes out by
  itself (auto CQ, HB, Auto) and the seconds to the next frame.

Send queues the message as OK in the radio's keyboard does: its macros
filled, an APRS message checked, and to the station selected on its offset
when Hold is off, as Reply. The radio's answer shows on the page's status
line ("Queued: 3 frames, 45 s", "Already sending: Stop first", or why it was
not sent). The page sends what was typed: GhostNet's Mine into English first
works in the radio's keyboard only. A page that opens later gets the last 64 messages the
radio kept.

Chat (the switch at the top, the browser keeps the choice) shows the same
messages as conversations, for writing from a computer's or a phone's
keyboard:

- The chats: one per station (what it sends us and what we send it, its
  flag, country and distance) and one per group (@NAME), the newest on top
  with its last message and the messages not read yet; the stations heard in the last half hour under
  them, a tap starts a chat. A call or a group typed in the box above starts
  one with a station not heard yet (a sked) or with @ALLCALL. Heartbeats, CQs
  and SNR answers stay out. Open and CQ are there too.
- A chat: the messages as bubbles with the time and the dB, a message still
  coming in growing with three dots, a message of the station to another one
  paler, ours with a clock while the radio has it queued, two ticks once on
  the air, ON AIR while it goes out, or the radio's reason when it was not
  sent. Opening a chat selects the station on the radio (its offset); Send
  writes its call first, as Reply on the radio. Chips fill in the usual
  questions, our grid and the radio's saved messages (Query > Saved on the
  radio, which edits them; a `<CALL>` in front is the chat's call).
- The conversations are kept in this browser (the last 600 messages), not on
  the radio: another browser has its own, and both get the radio's last 64
  messages when they connect.

On a phone the page has the FT8 page's tabs, and a bar under the thumb with
what goes out next, the seconds to it, Open, CQ, HB, Auto and Stop; a chat
opens over the whole screen, the arrow goes back to the list.

### WeFax in the browser

Apps > WeFax (`http://x6100.local/wefax`) shows the radio's
[WeFax](#sstv-wefax-and-navtex) app:

- Chart: the picture row by row as the radio decodes it, the station and its
  frequency, receiving, waiting for a start tone or listening, the signal and
  the rows kept. The radio keeps a chart's last 2400 rows, and so does the
  page: past those the picture moves up as on the radio. With nothing coming
  in, the chart shows the last one the radio saved.
- Open the app or Close it, RX Auto (waits for a chart's start tone, saves at
  its stop tone) or RX Cont (takes the rows at once), Save now (writes the
  rows kept to `/mnt/wefax` and starts over), Clear (asks first: what was not
  saved is lost).
- Auto Plan: turns the app's Auto Plan on or off; while it runs, the button
  shows the next chart's time, station and frequency. Tuning a station by hand
  stops it until the app opens again, as on the radio.
- Stations: the app's own list (DWD, Northwood, Athens and NOAA's five) and
  your channels named WEFAX ([Channels](#channels), the Memories page), and a
  box for any other station by its published frequency in kHz. A tap tunes
  the radio 1.5 kHz under it in USB, as the app's Freq. list does; the station
  the radio is on is marked.
- Last charts: the newest eight on the card with their time, and for Auto
  Plan's the chart and its quality; a tap opens one; all of them in the
  Gallery.

The page receives only: the WeFax transmitter ([WeFax TX](#wefax-tx))
stays on the radio.

## Hamlib NET rigctl

A logger on the same WiFi network can read and set the radio's dial frequency
and mode directly. **There is no login.** The server listens on all IPv4
interfaces. Anyone who can reach the port can retune the radio. Use it
only on a trusted network.

1. Turn on **Settings > General > HAMLIB NET RIGCTL > Dial and mode**.
   The switch is off by default. The radio saves your choice. Turning it
   off disconnects all clients.
2. On the PC choose **Hamlib NET rigctl** (model 2), the radio's IPv4
   address and TCP port **4533**. Leave PTT off. Winlink's separate
   listener at `127.0.0.1:4532` is for Pat.
3. To check the connection from a terminal, substitute the radio's address
   in `rigctl -m 2 -r 192.168.1.42:4533 f m`. The three lines give the
   frequency in Hz, mode and filter width in Hz.

The server also answers Hamlib's extended protocol (a `+` before the
command), with which Ham2K PoLo reads the dial and mode.

Use `F 14074000` to tune to 14.074 MHz and `M PKTUSB 0` to select USB-D.
LSB-D is `PKTLSB`, CW-R is `CWR` and NFM is `FM`. The radio keeps its own
filter setting for each mode. Changes are refused during transmission,
while Winlink is busy, while another remote holds control or when a lock
prevents the change. This port offers no PTT, split, meters or audio.

## wfview server

The X6100 and X6200 can serve one wfview client on the local network.
The server is **off by default**. TCI and Hamlib have their own switches.

1. Open **Settings > General > WFVIEW SERVER** on the radio or **System >
   wfview** in the web configurator. Set a user name (1–16 characters) and
   a unique password (8–16). Use printable ASCII without spaces. Turn the
   server on. In the browser, press **Save**. A blank password field there
   keeps the saved password.
2. In wfview on the PC, choose a network connection to the radio's IPv4
   address on UDP port **50001**. Enter the same login. The radio also uses
   UDP 50002 for CAT and 50003 for audio. TCI uses TCP and can stay on.
3. Start with **PCM16, one channel, 16 kHz** for both RX and TX. Choose the
   PC audio input that carries your program's output. Turn the waterfall
   off. Both radios use the existing CI-V address A4, so wfview may show
   an IC-705.

Use a trusted LAN. wfview's protocol cannot encrypt the login. Anyone who
captures the network's traffic while you log in can read the user name and
the password, and key the radio with them. **Use a password that you use
nowhere else.** The login is stored in `/mnt/wfview.conf` on the card.
Anyone with access to the configurator can change it. Changing the login or
switching the server off ends the session. A logged-in client can key the
radio without a prompt. TCI's **Ask before TX** applies only to TCI.

After five wrong logins from one PC, the radio does not answer that PC's
logins for a minute. After sixteen from several PCs, it does not answer any
PC that has not logged in since the radio started.

PTT uses audio from the PC. It requires a TX audio stream, a free transmitter,
an amateur-band TX frequency and a mode other than CW or CW-R. The radio's
own TX restrictions still apply. The transmission ends on PTT release,
disconnect, loss of audio for half a second or after three minutes.

## SvxLink repeater

The radio can be a node on the reflector of an [SvxLink](https://www.svxlink.org)
network: the transmit site or the receive site of a repeater whose two halves
stand in different places, or a simplex link on one frequency. It works on
10 m, 8 m, 6 m and, through a transverter, 4 m. The idea is
[TailChaser](https://github.com/Guru-RF/TailChaser)'s (#193). The other nodes
on the talkgroup see one more SvxLink node.

It can transmit with nobody at the radio, so **you must hold a licence that
allows an unattended or internet-linked station where you operate it**, on
that band and frequency. Many countries ask for a special permit or a
repeater licence for this, or do not allow it at all. Check before you turn
it on.

**Settings > General > SVXLINK REPEATER > Repeater** has four choices:

| Choice | What the radio does |
|---|---|
| Off | Keys nothing and sends nothing to the network. This is the default, and the choice after every start of the radio |
| Transmit, from the reflector | The transmit site: what the talkgroup says goes on the air. What its own receiver hears goes nowhere |
| Receive, to the reflector | The receive site: what the radio hears goes to the talkgroup. It never transmits, and sends no CW ID |
| Simplex, both in turn | One radio on one frequency: what it hears goes to the talkgroup, and what the talkgroup says goes on the air, never both at once. Its own transmission is not sent back |

To set it up:

1. **Reflector**: its name, from the reflector's sysop. Add `:port` when the
   port is not 5300. An address works only if the sysop has put it in the
   reflector's certificate.
2. **Talkgroup**: its number. Both sites of a repeater use the same one.
3. **Password**: the sysop's, for a reflector that works with passwords.
   Leave it empty for one that works with certificates alone.
4. **Node callsign**: the name the reflector knows this node by, such as
   ON0XXX-1. Empty, it is the radio's callsign. Every node on a reflector
   needs a name of its own.
5. Tune the radio to the frequency and choose the mode: LSB, USB, AM or FM.
   For Receive and Simplex, set the squelch (SQL) so that it stays closed on
   noise and opens on a station.
6. Choose Transmit, Receive or Simplex. **Status** says when the radio is
   on the reflector, who talks, or why it does not work yet.
7. The first time, Status says that the reflector's CA is not confirmed.
   Confirm it as below.

**Confirm the reflector's CA.** The CA is the certificate with which a
reflector proves that it is the one you chose. Until you have confirmed it,
the radio does not log in, and tells the reflector neither its callsign nor
anything about the password.

1. Press **Show** at **Reflector's CA**. The radio shows the CA's SHA-256:
   64 digits and letters, in groups of four.
2. Ask the sysop for it, by telephone or another way that does not go through
   the reflector. The sysop reads it on the reflector with
   `sha256sum /var/lib/svxlink/pki/ca-bundle.crt` (the usual folder).
3. If all of it is the same, choose **Yes, it is the same**. The radio logs
   in. If not, choose **Cancel**: the address is wrong, or somebody else
   answers in the reflector's place.

The radio asks this once for each reflector.

The reflector needs SvxLink 25.05 or newer. An older one has no encryption,
so the radio does not log in to it, also not with a password.

The first time, the radio also asks the reflector for a certificate. With a
password it logs in without waiting for it. With no password, Status says
"waiting for the reflector's sysop to sign the certificate of" and the node's
callsign. Once the sysop has signed it, the radio logs in by itself.

**A repeater on two sites needs two frequencies.** Put the receive site on
the frequency its users transmit on, and the transmit site on the one they
listen on. A receive site that hears the transmit site sends that audio back
to the talkgroup, round and round.

The other settings:

- **TX time limit** (30 to 300 s, 120 s unless you change it): the longest a
  transmission lasts. The rest of that over is not sent. An over to the
  reflector has the same limit.
- **CW ID every, 0 none** (60 minutes unless you change it): the station's
  callsign in Morse, at the end of the first transmission and then at least
  this often while the repeater transmits. Turn it to 0 only where your
  licence asks for no ID.
- **CTCSS tone, FM**: a tone under what the repeater transmits. It is the
  Tone of [Zello's Simplex repeater](#zello-simplex-repeater), one setting
  for both.

What it keeps to:

- **10 m, 8 m, 6 m and 4 m only**, as the [amateur bands](#amateur-bands-only)
  have the first three. 4 m is 70.0-70.5 MHz, where a transverter you set in
  Settings > General > TRANSVERTERS covers it. Anywhere else the repeater
  does not start and says why, also with TX outside ham bands on. Tuned off
  these bands while it is on, it unkeys, turns itself off, and Status keeps
  the reason.
- **The radio's own TX rules**: the TX ranges, the transverter's power limit
  and the SWR protection. Your TX power setting and the digital power cap apply.
  When the radio stops a transmission, the repeater turns itself off and says
  so.
- While a web SDR is selected or Mic Shy asks you to stop the link, the
  repeater skips incoming talkgroup messages. It stays connected and can
  relay the next over after you return to the radio.
- **You come first**: your PTT unkeys the repeater at once, and the rest of
  that over is not sent. What you say goes on the air, not to the reflector.
- **One at a time**: turning the repeater on ends a Zello or SVXConnect
  connection, and connecting one of those turns the repeater off.

The speaker stays the receiver's: the talkgroup is not heard on it. The main
screen shows **REPEATER** at the top left of the spectrum, with TG>RF for the
talkgroup to the air and RF>TG for the receiver to the talkgroup. It turns
red with [TX] while the repeater transmits and with [ID] during the CW ID,
and shows [RX>TG] while the receiver goes to the talkgroup.

**What others can read.** The login and the audio are encrypted, with a
password as well as with a certificate. Others on the network can still see
which reflector the radio connects to and, once it has a certificate, the
node's callsign. Everyone on the talkgroup hears what the radio sends to it.

The radio transmits only audio that comes from the reflector you confirmed.
It logs in to no other one, also when that one answers at the same address.
When a sysop has replaced the reflector's CA, Status says "the reflector has
another CA than you confirmed". Ask the sysop whether that is right. Then
compare and confirm the new one as above.

The settings with the password are in `/mnt/repeater` on the card, and so are
the key, the certificate and the CA you confirmed. They are not in a Backup
and not on the Files page. Anyone who has the card can read them. A report
for a problem is `/mnt/app_logs/repeater.txt` (Files page), without the
password or the key.

## TCI server

While a TCI client transmits (the knob's PTT, AetherSDR, the browser remote's
microphone) the radio's speaker and TX monitor are quiet, and come back as they
were when the client unkeys. A frequency change from a TCI client wakes a blanked
screen or ends the screensaver like a key does (not with Screen always off).

TCI (Transceiver Control Interface, version 2.0) is the protocol of Expert
Electronics' SDRs, the one AetherSDR serves to WSJT-X and to the
[VFO-Knob](https://github.com/Guru-RF/VFO-Knob). The radio serves it too:
one WebSocket carries the frequency, mode, filter, AGC, RIT, drive and PTT
both ways, the S-meter and the TX meters, the audio, and CW text for the
radio's own keyer with its speed, so a knob or a program on the network tunes
the radio, hears it, keys it and sends CW with it.

- On by default, on whatever network the radio is on. Turn it off in Settings > General > TCI SERVER or on the
  web configurator's TCI page (System > TCI). The port is 50001, the one TCI
  clients expect; both places can change it. Stored in `/mnt/tci.conf`
  (`enabled=0|1`, `port=`, `trust=operate|view`, `tx_confirm=0|1`).
- What clients may do: Operate (the default: tune, change the mode, key, as
  always) or Listen only (the TCI page's "Clients may", the card's Clients):
  a listening client hears and follows the radio, and its tuning and keying
  are answered with the state as it is, unchanged. An operating client takes
  control of the radio the moment it tunes or keys, as the knob always did,
  unless someone is on the air. What it only asks takes no control and is
  answered with the state: `vfo:0,0;`, `trx:0;`, and `modulation`,
  `rx_filter_band`, `agc_mode`, `rit_enable`, `rit_offset` or `drive`
  without a value. Hamlib's TCI backend asks `VFO:0,0;` and `TRX:0;` at
  every poll, so a program that polls through it leaves control with the
  browser or the program that has it. One that keys while it does not have
  control (it tuned nothing, or someone took control since) gives it back
  when its transmission ends, to whoever had it (or free); after one that
  tuned, a browser that was operating sees "TCI client · Take control" and
  takes control back on purpose (Pairing and control, under Browser panel).
- Not on the internet: TCI has no login, so a connection through Tailscale
  Funnel is refused, also from a funnel set up by hand (`tailscale funnel
  50001`). The one exception is the browser Panel's own sound and microphone
  from away, which gives a paired browser's key first and may then only set
  its audio and key with it ([Tailscale Funnel](#tailscale-funnel)). A TCI
  program away from home connects over Tailscale on that machine.
- One transmission at a time: the client that keyed holds it, and its unkey
  or its leaving unkeys the radio, whoever has control by then. Another
  operating client's key meanwhile, also one sent while the first key is
  still on its way to the radio, is answered `trx:0,false;` and changes
  nothing, not even who has control: the client that keyed still tunes
  during its over. A key the radio refuses (someone on the air, TCI audio in
  CW or CW-R) is answered `trx:0,false;` too, to the client that sent it
  alone, and so is a PTT key that, once at the radio, does not put it on the
  air within a second (a frequency it does not transmit on, no data from the
  base). A key still on its way when its client unkeys or leaves keys
  nothing, and a client whose key was refused or cancelled unkeys nothing:
  a transmission keyed meanwhile with the PTT key on the radio or the
  browser's PTT stays on the air. A client's CW text is a transmission too
  (CW from a client, below).
- There is no login or pairing for TCI clients: enable it only on a network
  you trust, or set Listen only, and turn it off when it is not needed.
  Anyone who reaches the port can tune the radio when clients may operate,
  and key it once it is allowed at the radio (Ask before TX, below), or at
  once with Ask before TX off. A web page is the exception: a browser names the page's site
  (Origin) when it opens the socket, and the radio refuses a page from any
  site but its own, so a page you happen to visit cannot key the radio
  through your browser. Pat's Winlink mailbox (port 8080) is refused too: it
  is the radio's, but it shows what anyone can send by Winlink. TCI programs
  send no Origin and are not affected.
- Ask before TX (on by default): a client on the network that was not
  allowed yet does not key the radio. Its start is answered `trx:0,false;`,
  as any refused key, and the radio asks on its screen, over whatever is on
  it (the main screen, an app, Settings; a dark screen or the screensaver
  wakes up): "192.168.1.20 (JTDX) wants to transmit", Allow once, Always,
  No. No is chosen when it opens, so a press meant for something else lets
  nothing on the air. Turn the MFK to choose and press it, or tap a choice;
  a keyboard's arrows and Enter do the same, Esc is No. No answer in 20 s is
  No, with a note on the screen.
  - Allow once: the client may transmit while that connection stays open; it
    is asked again when it connects again. Always: kept in
    `/mnt/tci_allowed.conf` (address, name, when allowed, when last seen),
    through restarts too, up to sixteen clients; with sixteen kept, Always
    is Allow once and a note says so. No, or no answer: its starts are
    refused without a question until it connects again.
  - Nothing keys by itself after an answer: the client's next start keys.
    The radio's own rules still decide then, as for any key: the
    [amateur bands](#amateur-bands-only), the WR12, the PTT locks, someone
    else on the air.
  - The client is known by its address alone. TCI has no login: the name in
    brackets is the one the program gives (its User-Agent, when it sends
    one), whatever it says, so it would protect nothing, and the radio would
    ask again after every update of the program. A computer that gets
    another address is asked again; a fixed address (a DHCP reservation in
    the router) keeps it allowed.
  - One question at a time: a second start of the same client while it is
    asked opens nothing more. A start of another client meanwhile is refused
    (`trx:0,false;`) without a question of its own; its next start, once
    the first is answered, asks.
  - Not asked: programs on the radio itself (from 127.0.0.1, not a browser
    page and not through a proxy); the browser Panel and Screen page with
    Mic on, which give the paired browser's key on their TCI link, so the
    pairing decides (Pairing and control, under Browser panel); the Panel
    over [Tailscale Funnel](#tailscale-funnel), whose session decides as
    before. A client over Tailscale or through the web configurator's https
    port comes to the TCI server from the radio itself: it is known, and
    asked about, by its own address, which those proxies pass on.
  - Listen only refuses every start and asks nothing, and so does a start
    while someone is on the air.
  - Settings > General > TCI SERVER: Ask before TX turns it off and on;
    Allowed lists the clients kept (address and name), and Forget all
    forgets them. On the Panel the admin sees each under Sessions, "TCI
    program, may transmit", with Forget for one. A forgotten client is asked
    at its next start, also on a connection that is open.
  - Off (Ask before TX, on the card or the TCI page): every operating client
    keys at once, as before. A `/mnt/tci.conf` from before has no
    `tx_confirm` and asks. Turning it off while the radio asks closes the
    question; the client's next start keys.
- The TCI SERVER card shows "connected" beside the port while a client is,
  and on the row under it, Connected from, the address of each client
  connected ("via Funnel" or "via Bluetooth" after one that came so), "no
  client" otherwise. Addresses that do not fit on one line go on two in a
  smaller size: four addresses, or an IPv6 one over Funnel. Allowed shows how
  many are kept and as many of them as fit on its two lines.
- What it carries: `vfo`, `modulation` (lsb, usb, cw, cwr, am, nfm, digl,
  digu), `rx_filter_band`, `agc_mode`, `rit_enable` / `rit_offset`,
  `drive` ([TX power](#transmitting), 0-100 % from 0.1 W to 10 W or 8 W
  on the X6200 with external power, capped on a stock battery at 5 W
  from 50 % up on the X6100 and 62 % up on the X6200),
  `trx` (PTT; `trx:0,true,tci;` keys with the client's
  audio as the microphone), `cw_macros`, `cw_macros_stop`,
  `cw_macros_speed` and `cw_keyer_speed` (CW, below), `rx_smeter` and `rx_channel_sensors` (the
  S-meter in dBm, after `rx_sensors_enable:true;`), `tx_sensors` (mic level,
  forward power, SWR, ALC, after `tx_sensors_enable:true;`; 0 from the key
  until the radio's first reading, the SWR 1.0, never less), the RX audio
  stream (`audio_start`, in the client's format, below) and the TX audio
  frames the client answers to each `TX_CHRONO`. The greeting ends with
  `start;` then `ready;`: the radio is running, as ExpertSDR3 says of an SDR
  that is on. A client cannot switch the radio on or off: `start;` and
  `stop;` are both answered with `start;`.
- The VFO-Knob can show the radio's receive waterfall. A client starts
  the rows with `spectrum_event:on;` and stops them with `spectrum_event:off;`.
  Each binary type 4 frame carries one row of float32 dBm bins, low to
  high. Words 8 and 9 of the 64-byte header (counting from zero) give
  that row's lower and upper edges in Hz. Audio is independent.
- Audio formats: each client gets the RX audio as it asks with
  `audio_samplerate` (24000 or 48000), `audio_stream_sample_type` (int16,
  int24, int32, float32), `audio_stream_channels` (1, or 2 with the same
  audio in both) and `audio_stream_samples` (100 to 2048 a frame); a value
  the radio does not have is answered with the one it keeps. A client that
  asks for nothing gets TCI's defaults, which WSJT-X and JTDX expect without
  asking: 48 kHz, float32, stereo, 2048 a frame (about 3 Mbit/s from the
  radio). A client that asks for 24 kHz and not for a channel count gets one
  channel in frames of 512, as the radio always sent it (the VFO-Knob does
  this). The receiver is heard at 24 kHz: for 48 kHz the radio doubles the
  rate with a filter, flat to 9 kHz. The greeting gives the client's format,
  a change is answered with what moved, and every frame's header says its
  rate, type, length and channels.
- TCI audio on the air (`trx:0,true,tci;`): in every mode but CW and CW-R,
  where the key is refused (CW goes as text, below). DIGU and DIGL take it as the radio's own FT8,
  PSK and Winlink take theirs in USB-D. Every 21.3 ms a `TX_CHRONO`
  asks for 21.3 ms of audio in the client's format (1024 samples of each
  channel at 48 kHz, 512 at 24 kHz); the radio takes 8 to 48 kHz in any of
  the four types and transmits the first channel. A frame whose size is not
  what its header says ends the transmission at once (the radio unkeys);
  WSJT-X's and JTDX's frame, twice the size with the audio in its first half,
  is taken as theirs.
- CW from a client (#179): `cw_macros:0,CQ DE ON6URE K;` keys the text with
  the radio's own keyer, the one the CW keyboard, the stored messages and the
  beacon use, at KEY Speed (KEY > Speed). This is what QLog's "Morse over
  CAT" CW keyer sends through its TCI rig.
  - CW and CW-R only. In another mode the text is refused, `trx:0,false;`,
    with "TCI CW: set CW or CW-R mode" on the screen, and nobody is asked.
    A text that goes stops when the mode leaves CW and CW-R ("TCI CW
    stopped: not CW").
  - A text is a start, as a key is: Listen only answers it with the state
    (`trx`); Ask before TX asks at the client's first text, which does not go
    out, so send it again after Allow once or Always; while someone else is
    on the air, another client's text or key goes, or the radio's own keyer
    sends (the CW keyboard, a message, a beacon, its pauses too) it is
    refused with `trx:0,false;`. It takes control as a key does and gives it
    back at the end. A client that holds the PTT (`trx:0,true;`) cannot send
    a text: the keyer keys the radio itself.
  - The radio's own rules: where it may not transmit (the
    [amateur bands](#amateur-bands-only), receive only, the WR12, no data
    from the base) the keyer's first key is refused with the radio's words
    on the screen, and the client hears `trx:0,false;`. The SWR protection and
    a move out of the band stop it as they stop the radio's own CW.
  - More text from the client while its text goes waits and follows it, as
    TCI says, up to 1024 characters; the texts are joined as they come, so
    put the spaces in them.
  - Every client hears `trx` as the radio goes on the air and back. All of it
    sent, the client hears `cw_macros_empty:0;` (TCI sends it as the last
    character starts; the radio as it ends). Cut short, it hears
    `trx:0,false;` then `cw_macros_empty:0;`: the operator started a text on
    the radio (the last one started takes the keyer), the SWR, the band.
  - `cw_macros_stop;` stops the client's own text at once and drops what
    waits; its `trx:0,false;` and its leaving (the program closed, the
    connection lost) do the same. It does not stop another client's text or
    the operator's.
  - The text: TCI's stand-ins `^` for `:`, `~` for `,` and `*` for `;` (the
    protocol's separators; QLog writes them); the letters between two bars
    run together as one sign: `|SK|` and `|VA|` are SK, `|BT|` is =, `|AR|`,
    `|KN|`, and a run the radio has no sign for goes as its letters; `>` and
    `<` raise and lower the speed by 5 WPM for the rest of that text, within
    5 to 50 WPM, and the next text starts at KEY Speed again. Letters in any
    case; a character the radio has no Morse for is left out. `{CALL}` and the
    like are for the radio's own messages: a client fills in its own macros.
  - Speed: `cw_macros_speed` and `cw_keyer_speed` are both KEY Speed, the one
    speed of the radio's keyer, its paddle and its messages, 5 to 50 WPM.
    `cw_macros_speed:25;` sets it (`cw_macros_speed:0,25;` too, and a value
    outside is taken to the nearest end), `cw_macros_speed;` asks. The
    greeting gives both, and every client hears both when the speed
    changes, from a client or on the radio. A text on the air keeps the
    speed it started at. Asking takes no control; setting takes it, as
    `drive` does.
  - Not there: `cw_msg`, `cw_terminal`, `cw_macros_delay`,
    `cw_macros_speed_up` and `cw_macros_speed_down`, and `keyer`: left
    unanswered, as TCI says of a command a radio does not have.
- VFO-Knob: build or flash its AetherSDR firmware, set the radio's address
  on the knob's configuration page as the AetherSDR computer, port 50001.
  The knob tunes, changes mode, filter and AGC, keys the radio, shows the
  S-meter and the TX meters, plays the RX audio on its jack and sends its
  microphone when keyed. Its Bluetooth firmware reaches the radio without a
  network: see [TCI over Bluetooth](#tci-over-bluetooth).
- Other clients: anything that talks to AetherSDR or ExpertSDR3 over TCI
  (loggers, CW keyers) should work for what the radio has; what it does not
  have is answered with the radio's own value.
- Commands in any case, as TCI says the case of the letters does not matter:
  `VFO:0,0,7074000;` and `TRX:0,TRUE,TCI;` (Hamlib's TCI backend sends its
  commands in capitals) are `vfo:0,0,7074000;` and `trx:0,true,tci;`, the
  words in them too (`USB`, `INT16`). The radio answers in lower case.
  `dds` (the receiver's centre, which Hamlib sends before each `vfo`) is
  answered with the frequency, set or asked, and changes nothing; a command
  the radio does not know at all is left unanswered, as TCI says.
- WSJT-X, WSJT-X Improved and JTDX: CAT and audio over the one connection,
  no sound card or cable. The audio takes about 3 Mbit/s from the radio, and
  about 6 Mbit/s more from the PC while it transmits (they send each TX frame
  at twice its size).
  - Settings > Radio: Rig "TCI Client RX1", Network Server the radio's
    address and port (`x6100.local:50001`), PTT Method CAT (the only one TCI
    has), Mode Data/Pkt (the radio in DIGU, as for its own FT8) or USB; or
    None, with the radio's mode set yourself. Split Operation None or Fake
    It. Up to v0.3.6 TCI audio did not go out in DIGU, so Mode had to be
    USB.
  - Settings > Audio: "Use TCI Audio" on, then restart the program. The Rx
    dB box beside it sets the receive level. Keep it on: their keying always
    sends TCI audio (`trx:0,true,tci;`), so with it off the radio is keyed
    with silence.
  - The transmit level is their Pwr slider; set it so the radio's ALC shows
    little or none, as with a sound card.
  - On the radio, Clients on Operate (Settings > General > TCI SERVER, or
    the TCI page's "Clients may"). With Listen only, their band and mode
    changes are answered with the radio's state, unchanged, and they stop
    with a Rig Failure.
  - Their first over asks on the radio (Ask before TX, above) and does not
    go out. Choose Always for a PC that keeps its address: with Allow once,
    each restart of the program, or a change in its Radio settings, which
    connects again, asks again.

## Network name

The radio announces itself on the LAN by mDNS (Avahi), so `http://x6100.local/`
opens the web configurator and `x6100.local:50001` is the TCI server, on WiFi
and on Ethernet alike, without knowing the address. Phones, tablets, Macs,
Linux and current Windows resolve `.local` names out of the box.

The name is `x6100` by default, `x6200` on an X6200. Change it in Settings >
Wireless > NETWORK NAME (the keyboard opens; letters, digits and `-`, up to
32) or on the web configurator's Network page. It is saved in `/mnt/hostname.conf` on the DATA
partition, so it survives a new card image, and takes effect at once: the
radio's hostname changes and Avahi announces the new name within a few
seconds. Two radios on one LAN need two names.

Where mDNS is blocked (some corporate or guest networks) or the browser does
not resolve `.local`, the IP address shown in Settings > Wireless still works.

### The radio's own names

The web configurator takes changes, opens the Files page and the Backup
download, and the Panel, the Screen page and the Winlink mailbox connect, only
when the page was opened by one of the radio's own names. By any other name a
web site could do the same through your browser: it can point a name of its
own at the radio (DNS rebinding). Its own names are:

- its address, any of them (`http://192.168.1.40/`);
- its network name: `x6100.local` (`x6200.local`, or the name you gave it);
- `<name>.<domain>` for the domain your network gives the radio, the one your
  router's DHCP hands out (`x6100.home.lan`, `x6100.fritz.box`,
  `x6100.example.nl`), on WiFi and on Ethernet. The Network page shows which
  ones the radio has now. A domain that is a public suffix on its own (`nl`,
  `com`, `co.uk`, or a single word other than `lan`, `home`, `localdomain`,
  `internal`, `intranet`, `corp` and `private`) does not count: anyone could
  register `x6100.nl`;
- the names you add under Other names on the Network page (System > Network):
  a name your own DNS server gives the radio that is not `<name>.<domain>` (an
  A record such as `shack.example.nl`), or a reverse proxy's name. Only names
  of your own: a page opened by a listed name can change everything the
  configurator can, so never add a name a web site or a message asks you to
  add, and a reverse proxy's name only when it serves the radio alone (another
  site behind the same name could change the radio's settings too) and the
  internet does not reach it (these pages have no login). Whole names
  only, up to 8: no addresses (they count already), no wildcards, not a
  public suffix alone (`nl`, `co.uk`) and not a single word. The list is kept
  in `/mnt/own_names.conf` on the DATA partition, so it survives a new card
  image. It is not in the Backup, as the network name is not: these are this
  radio's names on this network. It changes only from a page opened by one of
  the radio's own names, so a site that reached the radio by a name of its own
  cannot add that name;
- with Tailscale on, its Tailscale name (the full `*.ts.net` one, or the short
  one on your tailnet).

Opened by another name, the page says by which name it was opened, which names
work (the Tailscale name only while Tailscale runs) and, for a name the list
takes, that it can be added on the Network page if it is your own: open that
page by one of the names that work, add the name, and it works at once. TCI
programs, which are not browsers, connect by any name.

## SSH

SSH on the radio takes keys only: logging in with a password is off, because
every radio came with the same root password. Without a key on the radio, SSH
lets nobody in. The radio's everyday use needs no SSH: the web configurator's
Files page downloads files from the card, and Backup and Update are there too.

A key has two halves, made once on each computer you log in from:

- The public half (`id_ed25519.pub`, one line that starts with `ssh-ed25519`)
  goes on the radio, on the web configurator's System > SSH page.
- The private half (`id_ed25519`, without `.pub`, or PuTTY's `.ppk` file)
  stays on the computer. Never paste it anywhere; the SSH page refuses it.

In short: make a key on the computer, paste its public half on System > SSH
and press Add, then `ssh root@x6100.local`. The radio takes ed25519 keys (the
ones made below), ECDSA keys, RSA keys of 3072 bits or more, and keys on a
[FIDO2 security key](#a-key-on-a-security-key). This section
writes `x6100.local`: an X6200 answers as `x6200.local`, a radio you gave a
[network name](#network-name) by that name, and every radio by its address.

### A key on Windows

Windows 10 (version 1809 or later) and Windows 11 come with OpenSSH's `ssh`
and `ssh-keygen` (the OpenSSH Client feature). They run in PowerShell.

1. Press the Windows key, type `PowerShell` and open it.
2. Type `ssh-keygen -t ed25519` and press Enter. It asks three questions
   (where to keep the key, and a passphrase twice): press Enter three times.
   The key is now in `C:\Users\<you>\.ssh\`: `id_ed25519` and
   `id_ed25519.pub`.
3. Type `cat ~\.ssh\id_ed25519.pub | clip` and press Enter. The public half
   is now copied: paste it on the radio
   ([Adding the key on the radio](#adding-the-key-on-the-radio)).
4. Then, in PowerShell: `ssh root@x6100.local`
   ([The first login](#the-first-login)).

- PowerShell says the term 'ssh-keygen' is not recognized: the OpenSSH client
  is not installed. Press the Windows key, type `Optional features` and open
  it, then Add a feature (View features on Windows 11): choose OpenSSH
  Client and install it. Then open PowerShell again.
- `ssh-keygen` asks "Overwrite (y/n)?": this computer has a key already. Type
  `n` and go on with step 3 with that key; a new one would lock you out
  wherever the old one logs in.
- A passphrase is up to you: it locks the private half on the computer, and
  `ssh` asks for it at each login ("Enter passphrase for key"). The radio
  never sees it.

### A key on a Mac or on Linux

1. Open Terminal (on a Mac: Applications > Utilities > Terminal).
2. Type `ssh-keygen -t ed25519` and press Enter. It asks the same three
   questions as on Windows: press Enter three times. The key is now in
   `~/.ssh/id_ed25519` and `~/.ssh/id_ed25519.pub`.
3. Copy the public half. On a Mac, `pbcopy < ~/.ssh/id_ed25519.pub` copies
   it. On Linux, `cat ~/.ssh/id_ed25519.pub` prints the line: select all of
   it and copy it (Ctrl+Shift+C in most terminals).
4. Paste it [on the radio](#adding-the-key-on-the-radio), then
   `ssh root@x6100.local` ([The first login](#the-first-login)).

### A key in PuTTY

PuTTY keeps the private half in a `.ppk` file made by PuTTYgen, which comes
with PuTTY. WinSCP takes the same file.

1. Open PuTTYgen. Under Parameters, Type of key to generate: EdDSA, with
   Ed25519 (255 bits) in Curve to use for generating this key (PuTTYgen 0.74
   and older: Ed25519). PuTTYgen's default, RSA of 2048 bits, is refused by
   the radio.
2. Press Generate and move the mouse over the empty part of the window until
   the bar is full.
3. The box Public key for pasting into OpenSSH authorized_keys file now holds
   the public half, as one line. Right-click in it, Select All, right-click
   again, Copy, and paste it [on the radio](#adding-the-key-on-the-radio).
   Not the Save public key button: it writes another format, which the radio
   does not take.
4. Press Save private key. Without a passphrase PuTTYgen asks whether to save
   the key without one: Yes (or type one in Key passphrase and Confirm
   passphrase first). Keep the `.ppk` file.
5. In PuTTY, on Session: Host Name `root@x6100.local`, Port 22, SSH. Then
   Connection > SSH > Auth > Credentials (in older versions Connection > SSH >
   Auth itself): Private key file for authentication, Browse..., the `.ppk`
   file. Back on Session, type a name under Saved Sessions and press Save,
   then Open ([The first login](#the-first-login)). Next time, double-click
   the name.

WinSCP: New Site, SFTP, Host name `x6100.local`, User name `root`, then
Advanced... > SSH > Authentication > Private key file: the `.ppk` file (an
OpenSSH `id_ed25519` chosen there is converted to one).

### A key on a security key

A FIDO2 security key holds the secret that signs each login: `ssh` logs in
only while it is plugged in and touched. There are two kinds, and the radio takes both the same way:

- Non-resident (`ssh-keygen`'s default): logging in needs both the stub file
  `ssh-keygen` writes on the computer (`id_ed25519_sk`, without `.pub`) and
  the security key.
- Resident (`-O resident`): only the security key is needed, since the key
  lives on the device. On another computer, `ssh-keygen -K` writes the stub
  file again from the key.

It needs OpenSSH 8.2 or later on the computer, built with security
key support: most Linux distributions' is; a Mac's own `ssh` is not
(Homebrew's `openssh` is).

1. Plug the key in. In a terminal: `ssh-keygen -t ed25519-sk`, and touch the
   key when it blinks. A key that does not know ed25519 (some older
   security keys) says so: `ssh-keygen -t ecdsa-sk` then.
2. To ask for the key's PIN at each login as well as the touch, add
   `-O verify-required` (the key needs a PIN set), and on the radio type
   `verify-required ` in front of the line before pressing Add: the radio
   then refuses a login made without the PIN.
3. Paste the line of `~/.ssh/id_ed25519_sk.pub` (or `id_ecdsa_sk.pub`)
   [on the radio](#adding-the-key-on-the-radio), then
   `ssh root@x6100.local`: it says "Confirm user presence for key", touch the
   key.

- `no-touch-required` in front logs in without the touch (the key must have
  been made with `-O no-touch-required`). It is up to you, but a key that logs
  in untouched is little more than a file.
- A security key's smart-card (PIV) keys are ordinary ECDSA or RSA keys: the
  page takes them as such. Some security keys make RSA keys of 2048 bits
  only, which the page refuses: make an ECDSA P-256 one instead.

### Adding the key on the radio

1. In a browser on the radio's network, open the web configurator:
   `http://x6100.local/`, or `http://` and the radio's address (Settings >
   Wireless: the first address of IP / Gateway on the WIFI card, or Address
   in use on the ETHERNET card).
2. System > SSH (or the SSH keys tile on General).
3. Click in the box under Add a key, paste (Ctrl+V, on a Mac Cmd+V) and press
   Add. The page says "Added: it logs in from now on", and the list shows the
   key with its comment (`you@laptop`, the computer's user and name;
   `eddsa-key-20261030` from PuTTYgen) and its fingerprint.

- Once for each computer, up to 32 keys. The bin (Remove) on a row removes
  that key; Undo puts it back for twenty seconds. Removing a key does not end
  a session already open with it.
- It takes ssh-ed25519, ecdsa-sha2-nistp256/384/521, ssh-rsa of 3072 bits
  or more, and sk-ssh-ed25519@openssh.com and sk-ecdsa-sha2-nistp256@openssh.com
  ([security keys](#a-key-on-a-security-key)), one key at a time, as
  `ssh-keygen` writes it. The only options it takes in front are a security
  key's `verify-required` and `no-touch-required`.
- The keys are root's, in `/root/.ssh/authorized_keys`.
- The page opens only by the radio's address or its
  [own names](#the-radios-own-names), as the Tailscale page: a page from
  another site cannot add a key through your browser.
- `/mnt/ssh/authorized_keys` on the DATA partition, which the X6100's card
  images of v0.3.1 to v0.3.5 also read, is no longer read: at the first start
  after the update its keys move into root's file (they show on the page) and
  it is renamed `authorized_keys.imported`.

### The first login

`ssh root@x6100.local` (PuTTY: Open). The first time from a computer, it does
not know the radio yet and asks:

```
The authenticity of host 'x6100.local (192.168.1.40)' can't be established.
ED25519 key fingerprint is SHA256:...
This key is not known by any other names.
Are you sure you want to continue connecting (yes/no/[fingerprint])?
```

Type `yes` (the whole word) and press Enter. The computer keeps the radio's
host key, in `.ssh/known_hosts`, and checks it at every login after that; it
does not ask again. PuTTY asks the same in its PuTTY Security Alert window:
Accept. You are then root on the radio; `exit` ends the session.

### After a new card image

- The radio keeps root's keys and its own host keys in `backups/backup.tgz`
  on the DATA partition, after each change on the SSH page and at every clean
  power-off.
- At the first start of a newly written card it takes them back from there:
  the same keys log in, and the computers see the same radio, with no
  warning.
- Writing an image normally keeps the DATA partition (see
  [Updating the firmware](#updating-the-firmware)). An image written to
  another card, or to a card a tool wiped, starts without it: add the key
  again (the computer still has it: copy it as when it was made) and tell the
  computer to forget the old host key (below).
- An update (Settings > Info > Update) leaves the keys as they are.

### When SSH does not let you in

- `Permission denied (publickey)`: the radio has no key of this computer.
  - Check that the SSH page lists it: `ssh-keygen -lf ~/.ssh/id_ed25519.pub`
    (in PowerShell: `ssh-keygen -lf $env:USERPROFILE\.ssh\id_ed25519.pub`)
    prints the key's fingerprint, the same `SHA256:...` as on the page.
  - Log in as root: `ssh root@x6100.local`. Plain `ssh x6100.local` logs in
    with the computer's user name, which the radio does not have.
  - A key kept in a file of another name: `ssh -i <file> root@x6100.local`.
- PuTTY says "No supported authentication methods available (server sent:
  publickey)": no `.ppk` file in Connection > SSH > Auth > Credentials, or
  its public half is not on the radio. "Server refused our key": the `.ppk`
  file is not the one whose public half is on the radio.
- The page says "An RSA key of 2048 bits: 3072 or more, or an ed25519 key":
  RSA keys of 2048 bits (the old default of `ssh-keygen`, and still
  PuTTYgen's) are refused. Make an ed25519 key as above. The old key can stay
  for other servers: `ssh` tries both.
- The page says "That is a private key, which stays on your computer": the
  file without `.pub` was pasted. Paste the line of the `.pub` file.
- The page says "One key at a time, on one line": the file of PuTTYgen's
  Save public key (it starts with `---- BEGIN SSH2 PUBLIC KEY ----`), or a
  line an editor broke in two. Copy the key from PuTTYgen's box (Load with
  the saved `.ppk` file shows it again), or the `.pub` file's line as above.
- The page says "This page was opened as ..., which is not one of the radio's
  own names": it was opened by a name the radio does not know as its own (an A
  record of your own DNS server). Open it by one of the names the message
  lists, or, when it is a name of your own, add it on the Network page
  ([the radio's own names](#the-radios-own-names)).
- `Could not resolve hostname x6100.local` (PuTTY: "Host does not exist"):
  this computer does not resolve `.local` names (some Windows computers, and
  networks that block mDNS). Use the radio's address instead,
  `ssh root@192.168.1.40`, from Settings > Wireless.
- `Connection timed out`: the computer does not reach the radio: a wrong
  address, or another network (a guest WiFi keeps its devices apart).
- `WARNING: REMOTE HOST IDENTIFICATION HAS CHANGED!` and
  `Host key verification failed.`: the computer knew another host key under
  that name or address. The card was written without its old DATA partition (above),
  or another device has that address now. Once you know why,
  `ssh-keygen -R x6100.local` forgets the old key (and
  `ssh-keygen -R 192.168.1.40` when you logged in by the address); log in
  again and answer `yes`. PuTTY says "WARNING - POTENTIAL SECURITY BREACH!":
  Accept takes the new key.
- `Too many authentication failures`: the computer offered many keys before
  this one (an agent holding six or more), and the radio counts each.
  `ssh -o IdentitiesOnly=yes -i ~/.ssh/id_ed25519 root@x6100.local` offers
  only that one.
- `Enter passphrase for key`: the passphrase given to the key when it was
  made. The radio itself never asks for a password.

## Tailscale

[Tailscale](https://tailscale.com) puts the radio on your own private network,
your tailnet. With Tailscale on a laptop or a phone you reach the radio from
anywhere as if you were on its LAN: the web configurator, the
[Browser panel](#browser-panel), the [Browser remote](#browser-remote) and the
[TCI server](#tci-server). Nothing is opened on the router: Tailscale finds its
own way out, and relays the traffic when it must.

Turning it on (the radio needs the internet for it):

1. Settings > Wireless > TAILSCALE > Tailscale on, or Remote > Tailscale >
   Enabled on the web configurator.
2. The first time, the radio downloads Tailscale from Tailscale's own site
   (version 1.106.4 for 32-bit ARM, 38 MB, to the DATA partition) and checks
   it against the checksum that comes with OpenX6X00. Status shows the
   download. When the link breaks off, Status says where, and a minute later
   the radio asks for the rest only: on a weak WiFi link it gets there in a
   few tries.
3. Status says "Waiting for your login". Scan the code on the radio's screen
   with a phone, or press Log in to Tailscale on the web page, and log in with
   your Tailscale account (a free Personal account will do). If your tailnet
   approves new devices by hand, Status says so: approve the radio in
   Tailscale's admin console.
4. Status says Connected. Address shows the radio's name on the tailnet, its
   network name with your tailnet's suffix (`x6200.tail1234.ts.net`), and its
   address (`100.x.y.z`).

From the laptop or the phone, with Tailscale on: `http://<name>/` (the full
name, `http://x6200/` with MagicDNS on, or the `100.x.y.z` address), with
`/panel` and `/remote` after it; a TCI client connects to the same name, port
50001. The browser's microphone needs the https page (`https://<name>/remote`),
with the radio's certificate accepted for that name, as on the LAN.

Good to know:

- Everyone on your tailnet reaches the radio as if they were on its LAN: the
  web configurator has no login, TCI clients need none, and SSH takes the keys
  added on System > SSH ([SSH](#ssh)). Share the radio's machine in Tailscale
  only with people you would let in at home. The Panel and Screen pages still
  ask for pairing before they operate.
- Tailscale runs in userspace mode because the radio's kernel has no TUN
  device. The radio can reach [Wavelog](#wavelog) on your tailnet through
  Tailscale's built-in proxy. Full `*.ts.net` names and Tailscale addresses
  (`100.64.0.0/10` and `fd7a:115c:a1e0::/48`) select the proxy automatically.
  This works without Funnel. Other apps keep their usual network routes.
- Tailscale forwards incoming connections to 127.0.0.1, so what listens on
  this radio only is open to the tailnet too while Tailscale runs: the hamlib
  port of Winlink (4532, it tunes the radio), ardopcf's host ports (8515 and
  8516, which can make it transmit while Winlink is on) and gpsd (2947, the
  radio's position). Another reason to share the radio's machine only with
  people you would let in at home.
- Its log upload to Tailscale is off (`--no-logs-no-support`), and so is its
  DNS on the radio.
- The login (the radio's key) is kept on the radio's root filesystem, out of
  reach of the web pages. A new card image keeps Tailscale on but asks for a
  new login; the radio then shows up as a new machine (remove the old one in
  the admin console).
- Log out forgets the login; while Tailscale is on, a new login is asked for at
  once. Off stops Tailscale and keeps the login. On the radio Log out takes two
  presses; the web page asks first, and warns when it was itself opened over
  the tailnet, since Off or Log out then cut that very connection.
- Files sent to the radio with Taildrop are refused: they would land on the
  radio's small system partition, so it gives them 1 MB of memory only.
- The [network name](#network-name) is the radio's name on the tailnet: a new
  name goes to Tailscale too.
- tailscaled takes about 30 MB of the radio's memory, and runs behind the GUI
  and the audio (lower priority).
- Tailscale's version comes with OpenX6X00: Tailscale cannot update itself on
  the radio. The admin console shows the version the radio runs, and its
  "Update available" stays until a firmware update brings the version it asks
  for. Such an update changes over by itself a minute after the radio starts
  the new firmware, once that has proved itself: Tailscale restarts on the
  version already on the card, back on the tailnet within seconds with its
  login, downloads the new one in the background, and restarts once more on
  it. If the new one does not start, or is not connected within two minutes,
  the one before comes back, and the new one is tried again the next time
  Tailscale starts. Remote > Tailscale shows the version it started, and
  while an earlier one runs, why: a download that broke off or failed its
  check is tried again every 15 minutes, from where it stopped. Funnel off
  and Tailscale off work as always meanwhile. With Tailscale off nothing is
  downloaded until it is turned on.
- Over SSH, `x6100-tailscale status` prints the state (`version=` is the
  Tailscale program it started, as its checksum tells, or with none started
  the version this firmware brings; `update=` says why an earlier one runs),
  and `/run/tailscale/tailscaled.log` has tailscaled's own log.

The tailscaled program is Tailscale's own build (BSD-3-Clause), fetched from
pkgs.tailscale.com; OpenX6X00 does not include it.

### Tailscale Funnel

Funnel puts the browser Panel on the internet, for a phone or a PC that does
not run Tailscale (a work PC, a friend's tablet, a hotel's computer): the
Panel and the Screen page at `https://<name>.<tailnet>.ts.net/panel`, with
their sound and microphone, through Tailscale's relays, with nothing opened on
your router. Only browsers paired at home get in.

What goes on the internet, and what does not:

- The Panel and the Screen page, as pages that tailscaled serves itself: the
  web server writes them at its start into the radio's memory
  (`/run/x6100-funnel`), without the menu and nothing of the configurator,
  and again when the radio's name on the tailnet changes: the pages may
  connect to that name alone. Any other address on that name leads to the
  Panel. Before a key, that is all anyone gets: the pages are the same on
  every radio of a version but for that name, with no callsign and nothing of
  the radio's state, and their files carry no time, so they do not tell when
  the radio last started. A browser therefore loads them whole at each visit
  and reload, about 265 kB for the Panel and 206 kB for the Screen page, over
  the radio's own connection (tailscaled runs on the radio).
- Their two sockets: the browser remote's (50002) and TCI (50001), which take
  nothing from the internet, not even a greeting, before the key of a browser
  paired at home, within 5 s; a wrong key closes the connection, and ten wrong
  keys within ten minutes refuse Funnel for ten minutes (a note on the radio's
  screen). Over TCI only the Panel's own audio and its key go, for a session
  that may transmit; TCI programs cannot pair and do not come over Funnel.
  The sound and the microphone go to one browser at a time; a phone that
  changes networks (from the WiFi to its mobile data) has them back within
  seconds, in place of its connection from before.
- Never: the web configurator (it has no login: every request from the
  internet gets a 403, also through a funnel set up by hand), TCI programs,
  Pat's mailbox, SSH, rigctld, ardopcf, gpsd.
- At most two browsers come from the internet at once; the home network
  always has two more. Sessions shows a browser from the internet with its
  address there and "via Funnel"; the log says so too.

Turning it on:

1. Tailscale is on and Connected (above), and BROWSER REMOTE is on (Settings >
   General).
2. Settings > Wireless > TAILSCALE > Funnel on, or Remote > Tailscale >
   Tailscale Funnel on the web configurator.
3. The first time, your tailnet must allow it: HTTPS certificates and the
   "funnel" node attribute (Tailscale's default policy gives it to its
   members). Until it does, Public on the radio shows a code, and the web page
   an Allow in Tailscale link: the admin console's own page that turns them on
   for your tailnet (it needs MagicDNS on). Once allowed, the radio goes on by
   itself.
4. Public shows `https://<name>.<tailnet>.ts.net/panel`. The name can take up
   to ten minutes to be found everywhere, and the first visit waits a few
   seconds while tailscaled fetches its certificate.

Getting a browser in (pair at home, use from anywhere):

- Pairing is refused over Funnel. Pair the browser at home as always
  ([Pairing and control](#pairing-and-control)), then, on the Panel at home,
  press **Use away from home**: the radio makes that browser a key of its own,
  "NAME (away)", with the same rights, and the page offers the link to the
  Panel on the internet with the key in it, after `#`, which no server sees.
  Open it in the same browser and keep the page (a bookmark): it takes the key
  out of the address bar and remembers it. A new away key replaces the one
  made before; Revoke in Sessions ends it, as any browser's. The key never
  shows on the radio's screen, which any viewer may watch.
- A device with Tailscale on can also open the same address over the tailnet
  and pair there, as at home.
- Opened without a key, the page says it is not paired for use away from
  home, and stops trying.

Good to know:

- The name becomes public: Funnel needs an HTTPS certificate for it, and every
  certificate is listed in public logs that scanners read, so anyone can find
  the address. Only paired browsers get in, but pick a network name you do not
  mind being seen.
- You remain the control operator of every transmission from away, as your
  licence requires: the Panel shows the radio's state, and PTT is held by the
  button and let go when the link stalls.
- Bandwidth: the sound takes about 50 kB/s each way, the spectrum about
  15 kB/s, the Screen page's picture much more (Picture: fast helps).
- While Funnel is on, port 443 on the tailnet is the Panel's (with a real
  certificate); the configurator stays at `http://<name>/`, and its https page
  is reached by the radio's address on the LAN.
- The radio owns Funnel: a funnel set up by hand (`tailscale funnel ...`, the
  command is not installed on the radio) is taken off the internet within a
  minute, whether Funnel is on or off; serving to the tailnet alone stays.
- It stays on through restarts, and after a new card image it comes back by
  itself once Tailscale has its new login (the name may then be `x6200-1`
  while the tailnet still has the old machine: remove it in the admin console).
  Tailscale turned off, and the radio's shutdown, take the funnel out of
  tailscaled; the next start puts it back within seconds.
- Over SSH, `x6100-tailscale status` prints `funnel=` (off, starting, enable,
  on, error) with `funnel_text=` and `public=`; `x6100-tailscale funnel on|off`
  is the switch. Its setting is `funnel=0|1` in `/mnt/tailscale.conf`.

## WireGuard

On an X6100 or X6200, use a card image that includes WireGuard. An in-radio
update leaves the old kernel in place. WireGuard starts off. It works with
Tailscale on or off.

1. Open the radio's web configurator over HTTPS on a trusted network. Choose
   **Remote > WireGuard**. Only give trusted peers access to the radio. Its
   web pages have no login.
2. Paste the radio's IPv4 WireGuard configuration and press **Save**.
   Include `PrivateKey` and `Address` under `[Interface]`, then `PublicKey`
   and `AllowedIPs` under each `[Peer]`. Add `Endpoint` (host and port) for
   a peer the radio calls. The page also accepts `ListenPort`, `MTU`,
   `PresharedKey` and `PersistentKeepalive`. Leave out DNS and script hooks.
   Use the networks you want to reach for `AllowedIPs`. With `0.0.0.0/0`,
   traffic without a more specific route goes through the peer.
3. Switch **Enabled** on. The radio starts the tunnel now and at boot.
   **Up** means the local interface is running. Ping the radio's tunnel
   address from the peer and check **Last peer handshake** for a fresh time.

Switch WireGuard off from the local network to replace the configuration or
select **Forget configuration**. Off alone keeps the file. The radio stores
it for root only on the system partition, outside Files and Backup. Keep your
own copy to use after writing a new card image. The page never shows saved
keys. Leave keys and configuration files out of test reports.

## Ethernet

A USB Ethernet adapter in the radio's USB port gives it a wired connection
instead of WiFi. Adapters with the common chips work (ASIX, Realtek
RTL8152/8153, CDC Ethernet/NCM). It can be plugged in at any time.

While the adapter is connected with a gateway (cable in, an address and a
gateway got: the cable is the radio's way to the internet) the WiFi radio is
held off: the info bar shows a USB plug in the WiFi cell, lit, and the
WiFi status says "Ethernet in use". The WiFi/BT chip
stays on, so Bluetooth keeps working. Pull the cable or the adapter and
WiFi comes back on its own. An adapter plugged in without a cable shows the
plug unlit, and WiFi stays as it was.

A cable without a gateway, to a computer for the web configurator or the
TCI server, reaches only its own subnet: WiFi stays on and keeps the
internet (update check, spots, Wavelog), its DNS servers first, and the
info bar's cell stays WiFi's while WiFi is connected (with WiFi off or no
WiFi network in reach it shows the plug, lit). For such a cable set Mode to
Static with an address in the computer's subnet and leave Gateway and DNS
empty. A gateway that is the computer itself takes the internet off WiFi,
and it works only when the computer shares its internet on that port; DHCP
works there too then, since the sharing hands out the addresses. In DHCP
mode a cable to a computer that gives no addresses never connects: the
radio asks for 45 seconds, gives up and asks again later, and WiFi is left
alone.

Where: Settings > Wireless > ETHERNET, or the Network page of the web
configurator (System > Network). Both show the same settings. The ETHERNET
card is there only while an adapter is plugged in: it appears and goes away
with the adapter, also with the page open. Without one the web page says
"No Ethernet adapter connected".

- Status: connected, no cable, connecting or not connected, and the
  adapter's name (eth0). SmartCW's USB network is no Ethernet adapter and
  does not show here (see [SmartCW](#smartcw)).
- Address in use / Gateway in use: what the adapter has now.
- Mode: DHCP (the default, the network gives the address) or Static.
- IP address, Netmask, Gateway, DNS: used in Static mode. The netmask can be
  written as 255.255.255.0 or /24. Gateway and DNS can stay empty.
- Apply: checks all the fields and saves them. Nothing changes until Apply.

On the radio, move to a field with the MFK and press it: the keyboard opens
for that field (the 1# key gives the digits). OK keeps the value only if it is
a valid address.

Apply refuses an address that is not a dotted quad, a netmask that is not
valid, the subnet's network or broadcast address, and a gateway outside the
subnet. The setting is kept across restarts and belongs to the port, not to
one adapter: another adapter gets the same address.

WiFi and Ethernet together: a cable with a gateway carries the internet and
holds WiFi off, as above. Leave the gateway empty and the cable reaches only
its subnet, while internet stays on WiFi. Changing Ethernet never touches
the WiFi settings.

### USB tethering

> **Experimental.**

An Android phone or tablet with USB tethering can sit on a cable in the
radio's USB-A port. Turn on USB tethering on the phone: the phone gives the
radio an address, and the two reach each other over the cable. The radio's
internet stays on WiFi or Ethernet.

- There is no screen for it on the radio, and it does not show on the
  ETHERNET card.
- iPhone is not supported.
- Not tried with many phones yet.

## Troubleshooting and FAQ

#### The screen stood still, the audio stopped, then the radio came back by itself

The GUI restarts when its audio server (PulseAudio) goes away: `x6100_daemon`
starts the audio server again and then the GUI, within a few seconds. The log of
the run that ended is in `/mnt/app_logs/`; the last lines say why. A power-off
with the POWER key saves the run's log there too (`..._off.txt`); the newest 50
logs are kept.

#### The radio stops at the boot logo, or the screen stays dark after it

The radio writes each step of its start to `app_logs/start_trace.txt` on the
DATA partition as it goes (the run's own log is kept in memory until the GUI
ends, so a start that stops leaves nothing else). Each line has the time in
UTC and the seconds since power-on:

1. "boot: OpenX6X00 ..., card image ..." at the beginning of each start
2. a line before and after each start script ("S00adata start", "S00adata
   end", ...), with ", exit N" after one that failed, and "init scripts done"
   after the last. S00adata checks the DATA partition at every start and makes
   it at the first start of a new card; its own lines ("S00adata: fsck.fat of
   ...", "fsck.fat exit N", "formatting ...", "... formatted as DATA and
   mounted") show a check that takes long. A third partition it leaves alone
   is said with why and what to do ("not touched (it holds ext4); for DATA
   there, format it as FAT32 on a PC"), in `data_fsck.log` too, and so is a
   DATA it cannot find or mount ("DATA partition not found ...", "mount of
   ... failed; check it on a PC (chkdsk /f on Windows) ..."); see also
   [no DATA drive](#on-a-pc-the-card-has-no-data-drive-only-an-unknown-partition).
3. "x6100_daemon: GUI start N" before each start of the GUI, then the GUI's
   own lines:
   1. "GUI start", with the version
   2. "settings: ..." only when the settings file could not be used (see
      ["Settings file unusable"](#settings-file-unusable-put-aside-defaults-loaded));
      "... the last good copy of <date time> loaded" when the copy took its
      place (see ["Settings file damaged"](#settings-file-damaged-restored-from-2026-11-13-1402))
   3. "settings read"
   4. "base: no answer (try N)" for each try while the base gives no answer,
      and "base: reset" after about 6 seconds of that; then "base answered".
      "base: its pins or its line could not be opened" instead when the GUI
      cannot reach the base at all
   5. "screen built"
   6. "base: version ..."
   7. "services: WiFi set up", "services: Bluetooth set up", "services: CAT,
      TCI and the browser's servers up", "services: QSO log read", "services
      started"
   8. "first frame": the screen is the GUI's from here on
   9. "battery: readings count", 15 to 20 seconds later
   10. "base: no data in 60 s" when no data has come from the base since
       the start (see
       [The waterfall stays black](#the-waterfall-stays-black-and-the-s-meter-does-not-move))
4. "x6100_daemon: GUI ended, exit code N" when the GUI stops (139: it crashed),
   then the next start of the GUI

The scripts after S95gui (the web server, Tailscale, Winlink) run while the GUI
starts, so their lines come between the GUI's. The last line of the failed
start says how far it got. If the radio still starts on the external supply,
open the web configurator's Files page, `app_logs`, and send `start_trace.txt`
(and `start_trace.1.txt` if it is there) with your report, saying when the
failed start was and on what power. If it does not start far enough for the
web configurator, read the file on a PC.

#### Reading the start trace on a PC

1. Switch the radio off and take out its SD card. Put the card in a PC.
2. Open the card's large FAT32 partition, labelled DATA: Windows and macOS show
   it as a drive. Windows may offer to format the card's other partitions:
   cancel that, never format.
3. In `app_logs`, open `start_trace.txt` (and `start_trace.1.txt`). The last
   "boot:" line begins the newest start. Send the file with your report,
   saying when the failed start was and on what power; the `x6100_log_*.txt`
   files from that time help too.
4. When the newest start is not in it (the last "boot:" block is from an
   earlier start), that start stopped before the DATA partition was ready,
   in its check or its first making (S00adata). Those lines are on the card's
   system partition, the second one (ext4: Linux reads it, Windows and macOS
   need an ext4 reader), in `/var/lib/x6100/start_trace.txt`. When that file
   has no "boot:" line for it either, the start stopped before Linux ran its
   start scripts (in U-Boot or the kernel): say so in the report. A start
   whose DATA partition did not mount, or went read-only after card errors,
   has all its lines in that file too, the GUI's included.

#### An X6200 stays dark with the card in

A radio that went dark while its base was written has another fault: see
[The radio stays dark after a base write](#the-radio-stays-dark-after-a-base-write).

Some X6200s do not start from the card: the LEDs come on, the screen
stays black and the radio goes off again, while the same radio starts
Xiegu's firmware with the card out (issue #47). Where it could be seen,
the start stops in the first stage of the boot loader. Three of these
radios reportedly started with a changed processor clock, which the X6200
images have since v0.3.15. Others stayed dark with v0.3.15 and v0.3.16.

X6200 images after v0.3.16 have another first stage: U-Boot 2017.11's, the
one Xiegu's own boot loader has. One radio that stayed dark has started
with it, from a v0.3.16 test card. Others may still stay dark.

Only a card image brings the boot loader, not an update. If your X6200
starts from its card, you do not need a new one for this. If it stays dark,
write the new image to a spare card and leave the radio's internal storage
alone. In issue #47, report the hardware and base versions, the power
source, and how many cold starts worked and failed. If the new card fails,
power off and put your known-good card back in, or start without a card.

#### "Settings file damaged, restored from 2026-11-13 14:02"

The radio keeps a last good copy of its settings: a minute after each start
whose settings loaded, and at each power-off with the POWER key (the
low-battery power-off too). When the settings file, `params.db` on the DATA
partition, is damaged at a start (the radio lost its power, or the card was
pulled, while it was being written) or left empty, it is put aside as
`params-unusable-<date>Z.db` and the copy takes its place. The settings come
back as they were at the time in the message, by the radio's clock; what was
changed after it is lost. Attach the put-aside files to a report: they show
what happened to the file.

- Without a good copy (a new card image, or the copy damaged too), the default
  settings are loaded instead (see below).
- The copy is on the card's system partition, `/var/lib/x6100/params-good.db`:
  ext4, which keeps a file whole through a power cut. DATA is FAT, which does
  not, and a copy beside `params.db` could go with it. Each new copy is checked
  before it replaces the one before: a copy of a file that went bad never
  replaces a good one.
- A new card image starts without a copy, until a minute after its first start.
- A Factory reset deletes the copy too. No `params.db` at all (after a factory
  reset, or deleted by hand) is not damage: the radio starts on the defaults,
  never on the copy.
- The copy is made only of settings that came from `params.db`, not of a start
  on the defaults that saves nothing ("... defaults, not saved", below).

#### "Settings file unusable: put aside, defaults loaded"

The settings file, `params.db` on the DATA partition, could not be used at the
start: empty, damaged (the radio switched off or the card pulled while it was
being written), or not this firmware's. Up to v0.3.5 the radio then stopped at
the boot logo at every start. Now the file is renamed
`params-unusable-<date>Z.db` (its `-wal` and `-shm` files with it), the
default settings take its place and the radio starts. Since v0.3.11 the last
good copy takes its place when there is one (above), and this message is for a
radio without one. Set it up again, or restore a Backup on the web
configurator. Attach the put-aside files to a report: they show what happened
to the file.

"Settings not readable: defaults, not saved" means the card would not let the
radio use or replace the file (it went read-only after card errors, or it was
busy). That start runs on the default settings and saves nothing; the file on
the card stays as it is. Switch off and on again; if it says so at every start,
check the card on a PC.

"Settings not usable by this version: defaults, not saved" means the file is
sound but this version could not bring it up to date or use it: a fault of the
version, not of the file, which is kept. That start runs on the default
settings and saves nothing. A version installed by an update is then not
confirmed: after three such starts, the next start goes back to the version
before, and says so ("Update ... taken back to ...: it could not use the
settings file"). Please report it, with the run's log from `app_logs`.

#### On a PC the card has no DATA drive, only an unknown partition

Up to v0.3.8 the first start of a newly written card (a new card, or one a
tool wiped) made the DATA partition but did not format it: a PC shows the
card's third partition as unknown or RAW, with no drive, and the start trace
on the system partition says "holds another filesystem: not formatted", then
"not FAT32: not touched" at every start. The radio worked, but kept its
settings, QSO log and the rest in the system partition's own `/mnt` folder,
which a new card image overwrites.

Now the first start after the update recognises that partition, formats it as
DATA and moves those files onto it: the radio comes up with its own settings
and log. The start trace says so ("... is the DATA partition an earlier start
made and never formatted: formatting it", "... formatted as DATA and mounted",
"files found in the system's /mnt moved to DATA's top level"). When they
cannot all be copied onto it (a card error), they stay where they are and that
start does not use DATA ("... formatted as DATA, not mounted: files found in
the system's /mnt not all copied onto it, ..."): the radio comes up with them,
and the next start copies them again. Leave the partition alone on the PC. One
formatted there as FAT32 is used as DATA, and as it has no settings of its own
(no `params.db`), those files go onto its top level the same way: the radio
comes up with its settings and log. It is DATA at the first start after a new
card image too, but the settings and log kept on the system partition go with
the old image then: update the radio instead (Settings > Info > Update), or
download the Backup first. One formatted as exFAT, NTFS or FAT16 (Windows'
"FAT"), named DATA or not, or holding anything else, is never touched, and the
radio goes on without DATA. Nor is a FAT32 that the radio's partition tool
does not read ("not touched (a FAT32 to blkid, not to parted)"): check it on a
PC first (chkdsk /f on Windows).

A DATA drive that worked and later shows as unknown is a different case: its
first sector (the boot sector) is most likely damaged, by a power cut while
the radio wrote it at a start. The radio does not format it, and runs without
DATA meanwhile, on the system partition's `/mnt` folder. It tells such a
partition from a new one by what is left of the filesystem: the copy of the
boot sector that FAT32 keeps in its sector 6 (exFAT in sector 12), or, when
the card lost the sectors around it too, one of the two FATs (its tables of
where the files lie) that follow them. And by the mark each start that mounts
DATA leaves on the system partition, which a new card image takes with it. The start trace says why at every start, and
what to do: "not touched (a FAT32 whose boot sector went bad, its copy in
sector 6 found); its files are most likely still there: copy them off on a PC
with a recovery tool, then format it there as FAT32", or "not touched (DATA
was mounted at an earlier start, its boot sector gone bad since); ...", and
at the first start of a new image "... holds a FAT32 whose boot sector went
bad, ...: not formatted; ...". Those lines are on the system partition, but
the same is in `data_fsck.log` in the `/mnt` folder the radio runs on
meanwhile: the web configurator's Files page shows it.

What to do then:

1. Don't let Windows format the drive when it offers to, and don't delete
   the partition: the next start makes it again, and formats it when it
   finds nothing of the old filesystem on it, the mark or not.
2. The files are most likely still there: copy them off on a PC with a
   recovery tool. TestDisk (free) can usually put the boot sector back from
   its copy; the drive then opens again, and the radio uses it as before.
3. Then, or when nothing on it is worth keeping, format the partition as
   FAT32 on the PC: the next start uses it as DATA, with the settings, QSO
   log and the rest the radio kept on the system partition meanwhile on its
   top level. Windows' own tools format FAT32 only up to 32 GB: for the DATA
   of a larger card use a FAT32 formatting tool (exFAT or NTFS is never
   used).

The radio formats such a partition only when it finds nothing of the old
filesystem and no mark: everything up to its second FAT lost (more than the
first 3 MiB on a 4 GB card, 7 MiB on 8 to 64 GB, 15 MiB on 128 GB, 30 MiB on
256 GB, 60 MiB on 512 GB; on a larger card more than the first 32 KiB), and a
new image written since, or DATA last mounted by v0.3.8 or older (by v0.3.5
or older, whose starts leave no trace, or with many starts without it since).
The other way round, a card whose third partition held a FAT32 before (an
earlier DATA) and was wiped by a tool that clears only its first sectors can
be taken for a damaged DATA and left alone: formatting the partition as
FAT32 on a PC settles it.

#### FT8, JS8 or WSPR decode nothing, or nobody answers

Check the clock: FT8 and JS8 need it within about 2 s, WSPR within about a
second. WiFi (NTP) or GPS sets it, and in the field the phone's clock (the
[Browser panel](#browser-panel)'s GPS button). FT8 and JS8 also have Time Sync (FT8's
for a clock that neither keeps), and Auto Sync (on the
[GPS / Clock](#gps--clock) page), which keeps the clock right from the FT8
decodes once Time Sync has it within about 2 s. A time station (RWM, WWV,
WWVH, BPM) on the same page sets it to the millisecond.

#### The clock is back at the same time after every power-off

The radio keeps the time in a clock chip while it is off. Some of these chips
come stopped (their STOP or TEST1 bit set) and never count. The radio starts
such a chip at boot and says so in the system log ("Clock chip ... was
stopped ... started"). The chip takes the right time at the next NTP sync
(when WiFi or Ethernet comes up), from FT8's Time Sync, or from the date and
time set in Settings > General > DATE / TIME, or a time station on the
[GPS / Clock](#gps--clock) page, and keeps it from then on.

#### The GPS icon turns grey after a while

The arrow at the top is green while a GPS position has come in the last 10
seconds. For USB, when nothing comes from the GPS for 5 seconds, the radio connects
again to gpsd, the program that reads the GPS. With the GPS still plugged in
and nothing for about a minute, it starts gpsd again, and then again after 2,
4, 8 minutes and so on, up to every 30 minutes, for as long as nothing comes.
Once the GPS sends again the arrow is green, with no restart of the radio. If
it stays grey, unplug the GPS and plug it in again. The radio's log
(`/mnt/app_logs/`, the newest `x6100_log_*.txt`) has a line starting with
`gps:` for each of these steps. Up to v0.3.10 the radio could stop reading the
GPS after a while until it was restarted (issue #237).

#### A USB GPS mouse shows nothing

The radio reads a GPS through gpsd. A mouse with a USB port of its own (a
`ttyACM` port) is read as soon as it is plugged in. One behind a USB-serial
bridge (a `ttyUSB` port) is read when its bridge is one gpsd takes for a GPS:
the common ones, and the newer series of the most common bridge (USB IDs
067b:23a3 to 23f3, issue #301). For another bridge, hand the port over by hand
over SSH (`gpsdctl add /dev/ttyUSB0`) and open an issue with the mouse's USB
ID, so it can be added.

#### The ALC reads about 1 in FT8 or JS8. Is it too high?

No. The TX level settles with the ALC working a little, with the power at the
setting. It comes down by itself over 3. On the X6200 the ALC reading does not
follow the level and changes nothing; with gdyuldin's base from 1.2.4-rfg8 on
it does, and the level comes down until it reads under 1. See
[Digital-mode TX level](#digital-mode-tx-level).

#### The ALC reads about 5 in CW. Is it too high?

No. In CW the base sets the power with its own ALC, and the bar is grey for
that reason. See [ALC in CW](#alc-in-cw).

#### I can't record a voice message with the built-in microphone

The radio's baseband records only from the hand mic: plug it in to record. See
[recording voice messages](#recording-voice-messages).

#### The power drops to 7 W when I open a digital app

Both radios default to 7 W for digital apps. You can change the
[digital power cap](#digital-mode-tx-level) in Settings > TX Cal > TX PROTECTION.
Your PWR setting comes back when you leave the app.

#### FT8 or another digital app transmits at 0 W

The radio says "TX 0 W: level ... dB, Line-in ..." after such a
transmission. Check Settings > Audio > Line-in: it should be 10 unless you
changed it yourself (see [Audio tab](#audio-tab)). On the X6200 the next
transmission starts again from the default level. If it happens again, send
the newest log in `/mnt/app_logs/` (a power-off with the POWER key saves the
run's log there) and the base log `/mnt/base_i2c.log` with your report.

#### The X6200's WiFi stalls or drops on channel 11

The X6200's own clocks put two steady lines into the 2.4 GHz band, at 2457.6 and 2470.6 MHz, inside WiFi channel
11, where its WiFi chip hears them: on an access point on that channel its WiFi stalled for seconds and dropped
under steady upload (a TCI client's audio, for one), while an X6100 beside it did not. The X6200's WiFi driver
notches both lines on the channels they fall in (`options rtw_8723d host_spur_khz=2457600,2470614` in
`/etc/modprobe.d/x6200-wifi-spur.conf`): channel 11 held a 3 Mbit/s upload at 99-100 % of real time instead of 33 %.
The driver comes with a card image built after this change; `cat /sys/module/rtw_8723d/parameters/host_spur_khz`
says `2457600,2470614` when the radio has it. Channel 13 (Europe) is covered too but not tested on the air.
The why and the measurements:
`buildroot/x6200/rtw88/README.md`.

#### The DX Cluster shows no spots

Read the status line in the Cluster app. It needs WiFi and your callsign.
Check also the filters (Settings > Cluster): one mode and one band always
stay on, so a narrow choice can hide everything. On the web configurator's
Cluster page, Heard in keeps only the spots from the countries listed: on a
quiet band that can be none.

The web page's Link card shows the same status line (On the radio). "Not
taken up by the radio yet", more than a few seconds after a change made
there, means the radio still uses the server or the link it had: save the
change again; a restart of the radio reads the file anew.

#### The MP4 conversion does not work in the Gallery

Open the web configurator on HTTPS (`https://<radio IP>/`) and accept the
certificate once, or use "Convert on radio".

#### A Bluetooth headset gives no audio for the microphone

On the radio's own Bluetooth only A2DP (listening) is used: HFP/HSP gives no
audio on the X6100's chip and drops the WiFi. With a USB Bluetooth dongle,
see [A headset's mic on the air](#a-headsets-mic-on-the-air): Settings >
Bluetooth > HEADPHONES > Mic says why there is none.

#### A Bluetooth headset's button does not key the radio

The screen says why when a press came but may not key (muted, in CW, no
hands-free mic, a voice app open). When it says nothing, look at Settings >
Bluetooth > BUTTON PTT > Last press:

- Nothing new there after a press: the radio did not hear it. A call button
  is heard with card image level 5 or newer only: Settings > Info > Update
  says "New card image for this version" on an older one. Fast forward and
  rewind, and so a speaker-microphone's PTT button, are heard only with a
  dongle in use: the note beside USB dongle says *in use, the radio's own
  off*. Over SSH, `/tmp/bt_pair.log` has each key as it came
  (`button: fast forward`; a "KST" speaker-microphone's PTT button as
  `button: PTT down (rewind pressed)` and
  `button: PTT let go (rewind released)`).
- *play/pause*: turn on PTT on play/pause.
- *fast-forward* or *rewind*: turn on PTT on fast-forward / rewind, unless it
  is a "KST" speaker-microphone's PTT button, which needs no switch. See
  [A headset's mic on the air](#a-headsets-mic-on-the-air).

#### A PC on Bluetooth has an audio output but no input

That is how the radio is set up: the output plays nowhere, and there is no
Bluetooth audio input. See [A PC on Bluetooth](#a-pc-on-bluetooth): a
program on the PC takes its audio from the USB cable or [TCI](#tci-server).

#### The new font did not change anything

Classic, Black Metal, Total Black, 1bit, Amber Trey and theme files that set a
font have their own and keep it: pick another theme to see the font you chose.

#### The waterfall stays black and the S-meter does not move

The radio gets no data from its base, the board that receives and
transmits. The spectrum, the waterfall, the S-meter, the battery and supply
readings, the TX meters and the SWR protection all come from that data. The
digital apps still decode: they work on the audio, and FT8 draws its own
waterfall from it.

After 30 s without data in receive, or 60 s after a start when none has
come yet, the radio says so, one message after the other, 4 s each:

- "No data from the base"
- "No spectrum, no SWR protection"
- "Baseband: Settings > Info"
- "Base versions: see the README"

If the data comes back meanwhile, the ones still to come are left out.

Not in the first 60 s after a start (an X6200 on base 1.0.8 has sent its
first data 16 s after the start), not while the radio transmits from the
screen, an app, the CW key, a tune or an SWR scan, and not for 30 s after.
Without the data the radio cannot see a transmission keyed by the hand mic's
PTT, VOX or the KEY jack, so the messages can come during one, TX on the
screen or not. It is said once, and again only if the data came back and
stopped again. The base log (`/mnt/base_i2c.log`) gets "no data from the
base for N ms: said on the screen", and the start trace "base: no data in
60 s" when none came since the start.

Meanwhile:

- What the radio keys itself is refused from 3 s without data, and before
  the first data after a start: PTT, the apps, CW, the tuner, TUNE and the
  SWR scan, with "No TX: no data from the base" (see
  [No TX without data from the base](#no-tx-without-data-from-the-base)).
  The hand mic's PTT, VOX and the KEY jack still transmit, without SWR
  protection and with no power reading: don't transmit that way into an
  antenna you don't know.
- A tune or an SWR scan the data stops in is given up 3 s after the last
  data: "Tuner: no data from the base", "SWR scan: no data from the base".
- A transmission from the screen, an app or the CW key that the data
  stopped in shows TX until PTT, the app or the CW key let go (the CW key
  3 s after) and the data has been gone for 3 s, then the radio is back in
  receive. One keyed by the hand mic's PTT, VOX or the KEY jack the radio
  cannot see let go: it shows TX until the data has been gone for 30 s,
  then receive even if it is still keyed. If the radio's commands to the
  base fail as well (the base log says "register block not sent"), its PTT
  off may not have reached the base: the radio shows TX until one gets
  through. Up to v0.3.8 it stayed in TX, and the digital apps did not
  transmit, until a restart.
- The hand mic's keys do nothing, and on the X6200 the POWER key neither:
  the base reports them in the same data. An X6200 POWER key the data
  stopped on while down counts as let go, so a tap cannot turn into a
  power-off. The X6100's POWER key has a line of its own and still
  switches the radio off (up to v0.3.8 it said "Power off" and saved, but
  the radio stayed on).

Look at Settings > Info > Baseband and at the tables in
[The baseband](BASEBAND.md). An X6200 base older than 1.0.7 sends
its data in a form OpenX6X00 does not read: update it (the same page). On an X6200 with base 1.0.6 (issues #94 and #95) the waterfall
stayed black, the needle at S1, with no battery reading and no tuner, until
the base update.

On an X6200 with base 1.0.7 or 1.0.8 the cause is not known yet. OpenX6X00
reads 1.0.7's data (our X6200 ran it, and in issue #14 its battery and TX
readings came through), yet the radio in issue #152 shows these signs on
1.0.7. Update to 1.0.8 all the same: another X6200 with them got it all
back that way (issue #47). If it stays on 1.0.8, or on an X6100, open an
issue with a photo of Settings > Info and `base_i2c.log` from the web
configurator's Files page.

If only the S-meter stays at S1, -121.0 on an X6200 while the waterfall and
the battery reading work, that is a fault of base 1.0.7 itself (issue #14):
1.0.8 fixes it.

#### The main screen's waterfall stands still

That is normal while JS8 is open.

#### Thin coloured stripes in the dark parts of the screen

Some newer X6100s show thin vertical coloured stripes in the darkest
shades: the dark bars and buttons, the frequency strip. Turn on Settings >
Display > BACKLIGHT > Panel stripes fix (see
[Panel stripes fix](#panel-stripes-fix)): the darkest shades then look a
little lighter, and the stripes go. The radio's log has a line starting
with `panel:` when it is turned on or off.

#### The screen feels slow: measuring it

A performance overlay at the bottom right of the screen shows what the GUI does each second: the frames
drawn, the draw time (average/longest, in ms), the longest pass of the GUI's loop, and the time from a turn
of the main knob to the end of the first frame that shows it (average/longest; "-" without a turn). It is
on when an empty file named `perf` is on the card's DATA partition (`/mnt/perf`) at the start, and on
the PC build with `X6100_PERF=1`. The same line goes into the GUI's log every 10 s (`perf: ...`). Delete
the file and start again to turn it off. Its own label is redrawn once a second, a little of what it
measures.

#### FT8 decodes missing: the decoder's record of each slot

For finding out where a slot's decodes went (issue #228), the FT8, FT4 and FT2 decoder can write one line
a slot, numbers only: no call, no message. It is off unless asked for: create an empty file
`/tmp/x6100-ft8-diag` on the radio (or start the GUI with `X6100_FT8_DIAG=1`), then open the app, or change
its dial or mode. The file is read as the decoder starts, so delete it and change the dial or reopen the app
to turn it off; `/tmp` is empty again after a restart. The lines go into the GUI's log,
`/tmp/x6100_log.txt`, as `ft8d {...}`, and into the browser Panel's feed while a Panel page is open, beside
its other FT8 lines (the page does not show them: they are for a program that reads the feed). Each line says
when the slot's audio started and ended against the slot's time, how many blocks
of audio the decoder got and how many samples it could not take, its searches, candidates and decodes, the
time its passes and the app took, the longest pass of the decoder's loop, and the rows of the list the GUI
could not take. The fields are described in `src/ft8/slot_diag.h`. A line numbers its record (`seq`): a
number missing, and `drop`, tell of records lost before they were written. The decoder's stop adds a line
with `"close":1`. With the record off, nothing is measured and nothing is written.

#### Where are my logs?

FT8/FT4/FT2 in `/mnt/ft_log.adi`, JS8 in `/mnt/js8call_log.adi`, Field Ops in
`/mnt/field/logs/`, the QSOs logged outside an activation in the day's log. The web configurator's
Logs page shows them all. What PSK, Olivia, Contestia, JTTY and RTTY received and sent is in
`/mnt/digi_text/`, a file a UTC day, on the Logs page too ([Text log of the keyboard modes](#text-log-of-the-keyboard-modes)).
The plain text received during each [RTTY](#rtty) session is also in `/mnt/rtty/` on DATA.

The log and its ADIF export keep the power in watts (`TX_PWR`). FT8, FT4
and FT2 use the radio power at the time of the report, even if you turn it
up or down before the contact is logged. With [logged power](#logged-power-with-an-amplifier)
set, every app uses the watts you entered. Clearing it leaves earlier
contacts alone.

To start a fresh FT8 file, open **Operating > Logs > FT8 log file** in the
web configurator. Choose **Download ft_log.adi** and import it into your
logbook. Check the import, then choose **Delete ft_log.adi** and confirm.
This removes the whole file, including FT4 and FT2 contacts, regardless of
the filter. Cancel leaves it untouched. Your logbook, the radio's daily
and activation logs and the worked-before list all keep their contacts.
The next FT8, FT4 or FT2 contact creates a new file at the same path.

An FT8, FT4 or FT2 QSO is in two of them, `ft_log.adi` and the day's log
(or the activation's), and a JS8 QSO in `js8call_log.adi` and that log. For
LoTW or another logbook, upload one source, the Logs page's Export ADIF: it
has every QSO (FT8, FT4, FT2, JS8, the ones logged by hand, the
activations), the other files one app's each. LoTW tells QSOs apart by call,
band, mode, date and time, and `ft_log.adi` and the day's log once wrote the
time in two ways (`1802` and `180259`): the same QSO uploaded from both
counted twice. `ft_log.adi` and the day's log write it as the same record
now (issue #174); an activation's log has the same call, date, time to the
second, band, frequency and mode, with the activation's reference fields
besides. The records `ft_log.adi` got before stay as they were written. A
band set on the Logs page goes in the same way (`20m`). `ft_log.adi`,
the day's and the activations' logs and the export start with the same
header: a line naming the file, ADIF_VER 3.1.8, PROGRAMID OpenX6X00 and
PROGRAMVERSION, the firmware's version (Settings > Info). An `ft_log.adi`
begun before keeps the header it had (PROGRAMVERSION 1.0.0, ADIF_VER 3.14);
`js8call_log.adi` keeps desktop JS8Call's.

The logs on the Logs page are the ones that count. A QSO deleted there (or
with its log on the Field Ops page) is deleted from `ft_log.adi`,
`js8call_log.adi` and the worked-before list (`qso_log.db`) too; a QSO
edited there is edited in them, field for field. The other files' records
of QSOs not on the page stay as they are.

## Reference

### Bluetooth CAT connection

| | |
|---|---|
| Transport | Bluetooth SPP, RFCOMM channel 1 (or USB CAT) |
| SPP UUID | `00001101-0000-1000-8000-00805F9B34FB` |
| Pairing | required once, in the 3-minute pairing window; Just Works, no PIN; device name `X6100` (`BTCAT_ALIAS` in `/etc/default/btcat`) |
| Protocol | CI-V, radio address `0xA4` |
| Frame | `FE FE A4 <ctrl> <cmd> [sub] [data] FD`; reply `FB` = OK, `FA` = NG |
| Baud (USB) | 19200 8N1 (ignored over BT) |
| Hamlib / flrig | rig model Xiegu X6100 |
| Transceive frames | held back while a program sends a request or waits for its answer, and for 0.3 s after its last byte or answer; the frames that waited are folded to the latest frequency, mode and VFO. One already on its way can still arrive just as a program starts a new request (Hamlib then tries that request again). With Bluetooth CAT on, USB and each Bluetooth client are held back on their own |
| Late answers (Bluetooth CAT) | when the radio takes more than 0.3 s to answer, the next request, from any program, goes on meanwhile. The late answer goes only to the program that asked, and only while it is still connected and has sent nothing since; otherwise it is dropped, and that program times out and asks again. No answer ever goes to another program |

### Supported CI-V commands

| Cmd | Sub | Function | Read | Write |
|---|---|---|:-:|:-:|
| `00` | - | Frequency (transceive, sent automatically on every change) | - | yes |
| `01` | - | Mode (transceive, sent automatically on every change; mode byte only, no filter) | - | - |
| `03` | - | Read frequency | yes | - |
| `04` | - | Read mode | yes | - |
| `05` | - | Set frequency (5 BCD bytes) | - | yes |
| `06` | - | Set mode (`00` LSB, `01` USB, `02` AM, `03` CW, `05` NFM, `07` CW-R) | - | yes |
| `07` | - / `00` / `01` / `A0` / `B0` | VFO: read current, VFO A, VFO B, A=B, swap A/B; `07 00` / `07 01` also sent automatically when the VFO changes (transceive) | yes | yes |
| `0F` | - | Split off/on | yes | yes |
| `10` | - | Tuning step (`00` 10 Hz, `01` 100 Hz, `02` 500 Hz, `03` 1 kHz, `04` 5 kHz; the 10, 25 and 100 kHz steps are read as `04`) | yes | yes |
| `11` | - | Attenuator | yes | yes |
| `14` | `01` | AF volume (0-255) | yes | yes |
| `14` | `02` | RF gain (0-255) | yes | yes |
| `14` | `03` | Squelch (0-255) | yes | yes |
| `14` | `09` | CW pitch (0-255 = 300-900 Hz) | yes | yes |
| `14` | `0A` | TX power (0-255 = 0-10 W, subject to the [supply limit](#transmitting)) | yes | yes |
| `14` | `15` | Monitor level | yes | - |
| `15` | `02` | S-meter (the CI-V scale, 120 = S9, for network clients) | yes | - |
| `15` | `11` | TX power meter (0 in receive, and in a transmission until its first reading) | yes | - |
| `15` | `12` | SWR meter, on the CI-V scale: 0 = SWR 1.0, 48 = 1.5, 80 = 2.0, 120 = 3.0, 200 = 5.0, the most the radio reads (as the power meter: 0 before a reading). Up to v0.3.8 it turned down above SWR 3.2: SWR 5 gave 23, which a CAT program reads as 1.2 | yes | - |
| `15` | `13` | ALC meter (as the power meter) | yes | - |
| `16` | `02` | Preamp | yes | yes |
| `16` | `22` | Noise blanker | yes | yes |
| `16` | `40` | Noise reduction | yes | yes |
| `16` | `44` / `46` | Compressor / VOX (always off, write ignored) | yes | - |
| `19` | `00` | Transceiver ID (returns `A4`) | yes | - |
| `1A` | `01` | Band (the CI-V codes `01` 160 m ... `09` 10 m, `10` 6 m, `15` none); write tunes the band's centre | yes | yes |
| `1A` | `03` | IF filter width (BCD index) | yes | - |
| `1A` | `06` | Data mode + filter; write only adds or drops the data mode (USB ↔ USB-D, LSB ↔ LSB-D) | yes | yes |
| `1C` | `00` | PTT (`00` RX, `01` TX); a TX the radio refuses (outside the [amateur bands](#amateur-bands-only) or the TX ranges, receive only, [no data from the base](#no-tx-without-data-from-the-base)) answers NG (`FA`) | yes | yes |
| `25` | `00` / `01` | Frequency of selected / unselected VFO | yes | yes |
| `26` | `00` / `01` | Mode + data mode of selected / unselected VFO | yes | yes |
| `27` | `10` / `11` | Scope on (always) / wave data output: accepted, a stub | yes | yes |
| `27` | `14` / `15` | Scope centre mode (always centre) / span (follows the waterfall zoom, write sets the zoom) | yes | yes |
| `27` | `19` | Scope reference level (stub) | yes | - |

Anything else returns `FA` (NG).

Example, read frequency: `FE FE A4 E0 03 FD` →
`FE FE E0 A4 03 00 50 07 14 00 FD` (14.075.000 Hz).

### btcat-ctl

| Command | Effect |
|---|---|
| `btcat-ctl bt on\|off` | Bluetooth adapter power (= Settings > Bluetooth > Bluetooth) |
| `btcat-ctl discoverable on\|off` | Open / close the 3-minute pairing window: visible and pairable, the GUI's agent accepts pairing (= Pairing (3 min)) |
| `btcat-ctl dongle on\|off` | A USB dongle in place of the radio's own Bluetooth (= Settings > Bluetooth > USB dongle) |
| `btcat-ctl status` | Print power, the USB dongle setting and the time left in the pairing window |
| `btcat-ctl apply` | Re-apply power from `/mnt/btcat.conf`, close the pairing window |
| `/etc/init.d/S94btcat start\|stop\|restart` | Start/stop the bridge (set `BTCAT_ENABLE=no` in `/etc/default/btcat` to disable) |

### btaudio-ctl

Used by Settings > Bluetooth for the headphone audio. Scan, pair,
connect and remove are in the GUI itself, straight to BlueZ over D-Bus, with
its own pairing agent (log in `/tmp/bt_pair.log`).

| Command | Effect |
|---|---|
| `btaudio-ctl status` | Headphone audio state (tab separated) |
| `btaudio-ctl save` | Copy the pairings to `/mnt/backups/bluetooth.tgz` |
| `btaudio-ctl autoconnect MAC on\|off [keyboard]` | Connect at startup. Add `keyboard` for a keyboard, which the radio connects only on external power. |
| `btaudio-ctl rx on\|off` | RX audio to the headphones (loopback) |
| `btaudio-ctl volume N` | Headphone volume, 0-100 % |
| `btaudio-ctl mute on\|off` | AF volume and TX monitor 0 while headphones are connected |
| `btaudio-ctl boot` / `monitor` | Started by `btcat-setup`: keeps the headphones on A2DP (a headset with a mic hands-free on a USB dongle) with the loopback up, connects the "Connect at startup" devices |
| `btaudio-ctl sync` | The same once: PulseAudio's headset backend for the adapter in use, the profiles, the loopback, the headset's mic (`/tmp/btaudio-mic`) |
| `bt-dongle` | The adapter in use (`hci0`, or a USB dongle's); `bt-dongle dongle` is true while a dongle is in use, `bt-dongle own` while the radio's own is there |
| `bt-dongle list` | Every adapter: its name, what it is taken for (own, dongle or unknown), its USB id and where it sits |

### Files on /mnt

The DATA partition, readable on a PC.

| File | What |
|---|---|
| `params.db`, `qso_log.db` | the radio's settings and QSO database |
| `params-unusable-<date>Z.db` | a settings file the radio could not use, put aside at a start (["Settings file unusable"](#settings-file-unusable-put-aside-defaults-loaded)) |
| `cluster.conf` | DX cluster server in use, saved servers, filters and alerts |
| `cw_trainer.json` | CW trainer statistics and Calls best score |
| `tci.conf` | TCI server on/off, port, Clients and Ask before TX |
| `tci_allowed.conf` | the TCI clients allowed to transmit without asking (Always), one a line: address, name, when allowed, when last seen |
| `btcat.conf` | Bluetooth power and USB dongle, written by `btcat-ctl` |
| `btaudio.conf` | RX loopback, speaker mute, Connect at startup for headphones and keyboards |
| `ft_log.adi`, `js8call_log.adi` | FT8/FT4 and JS8 logs (ADIF) |
| `ft8_udp.conf` | WSJT-X UDP output (FT8/FT4/FT2, and every logged QSO): `enabled=`, `host=`, `port=`, `id=` |
| `app_freqs` | the last frequency and mode of each digital app |
| `psk_macros.txt`, `olivia_macros.txt`, `psk.conf` | PSK and Olivia macros, PSK squelch |
| `js8_inbox.txt`, `js8_held.txt`, `js8_texts.txt` | JS8 inbox, messages held for others, INFO/STATUS/alert words/groups |
| `freedv_reporter.txt` | the RADE app's [FreeDV Reporter](#rade-freedv) status message, one line |
| `incoming_log.adi` | put an ADIF log here to import it at the next start; a record with neither OPERATOR nor STATION_CALLSIGN is logged under your callsign |
| `field/` | Field Ops state and activation logs (`field/logs/`) |
| `digi_text/` | the [text log of the keyboard modes](#text-log-of-the-keyboard-modes): `YYYY-MM-DD.txt`, a file a UTC day |
| `rtty/` | received [RTTY](#rtty) text, one `YYYYMMDD-HHMMSS.txt` per session with a decode |
| `repeater/` | the [SvxLink repeater](#svxlink-repeater)'s reflector, talkgroup and password (`repeater.conf`), its key, its certificate and the reflector's CA you confirmed (`pki/`) |
| `svxconnect/` | the [SVXConnect](#svxconnect) app's reflectors (`svxconnect.conf`, `svxconnect-2.conf` to `svxconnect-8.conf`), their auth keys, keys and certificates (`pki/`) |
| `conditions.txt` | the Propagation app's last band conditions from hamqsl.com |
| `iradio/` | the [Internet radio](#internet-radio)'s favourites (`favorites.tsv`: name, address, format, kbps, country and the directory's id, tab-separated, a station a line) and the chosen country (`country`) |
| `meteo/` | the [Weather](#weather) app's place names (`places.json`), the warnings its notices have shown (`seen`) and, if you put it there, `nominatim.url` |
| `screenrec/` | screen recordings (AVI) |
| `themes/` | theme files and folders ([docs/THEMES.md](THEMES.md)) |
| `sstv/` | received SSTV pictures; `tx_pics/` pictures and `tx_text/` text templates to send |
| `wefax/` | received faxes; `tx_pics/` pictures to send |
| `https/` | the web configurator's HTTPS certificate |
| `hostname.conf` | the radio's [network name](#network-name) |
| `own_names.conf` | the [other names](#the-radios-own-names) the radio answers to, one per line, written by the web configurator's Network page |
| `tailscale.conf` | Tailscale on or off: `enabled=0|1` |
| `tailscale/` | the tailscaled program, downloaded when Tailscale is turned on and checked before every start |
| `winlink.conf` | Winlink: `enabled=0|1`, `mycall=`, `locator=` (empty: the radio's), `bandwidth=200|500|1000|2000` (the widest ARDOP may use), `modem=ardop|mercury|xara`, `mercury_bandwidth=500|2300|2750`, `xara_bandwidth=500|2300|2750`, `vara_licence=0|1` (1: you say you hold a VARA HF licence, XARA's full speed; nothing checks it), and for measuring on the bench, not on the page, `xara_path_ms=CAPTURE,KEYING,OUT` (XARA's audio path in ms, default 25,50,80) |
| `winlink/` | Pat's mailbox (`winlink/pat/mailbox/<call>/`), forms and gateway list |
| `app_logs/` | the log of each run of the GUI (`x6100_log_*.txt`), `wifi.txt` after a failed join, `start_trace.txt`: each step of each start ([a start that stops](#the-radio-stops-at-the-boot-logo-or-the-screen-stays-dark-after-it)) |
| `perf` | an empty file: the [performance overlay](#the-screen-feels-slow-measuring-it) at the next start |
| `bootlogo.png` | your own [boot picture](#boot-picture), from the Display page of the web configurator |
| `tx_ranges.conf` | the own TX list for TX ranges > Own list: one `from-to` range a line in MHz, `#` comments; none or empty: no TX with Own list (see [Amateur bands only](#amateur-bands-only)) |
| `data_fsck.log` | what the last start's check of DATA found, or that the start formatted it and moved the system's `/mnt` files onto it. While the radio runs without DATA, why it left the partition alone and what to do, in the system's `/mnt` folder it runs on (the Files page shows that one then) |
| `found_on_system/` | files the radio wrote into the system partition's `/mnt` folder while DATA was there but not mounted, put here at the next start that mounted it; `found_on_system.2/`, `.3/` ... when one is there already (nothing on DATA is written over). A DATA without settings of its own (no `params.db`, as after a format on a PC) gets them on its top level instead, the names it has already left here (a database with its `-wal`, `-shm` and `-journal` when DATA has one of those names: SQLite reads a journal into the database of its name). Files that cannot all be copied, or found when the check did not leave DATA clean ("check not clean: ..." in `data_fsck.log`), stay on the system partition until a start that can move them; a DATA without settings of its own is then not used at that start: the radio comes up with the settings kept there |

`cluster.conf` example (the `host=`/`port=` lines are the server in use, each
`server=` line is a saved server, `name|host|port`):

```
host=dxfun.com
port=8000
server=DXFUN|dxfun.com|8000
server=NC7J|dxc.nc7j.com|7373
filter_modes=CW,DIG
skip_spotters=K1TTT-#
filter_spotter_dxcc=PA,ON
alert=VP8*|20,17|CW
login=ON6URE-2
```

The other lines are the filters and alerts (see [DX Cluster](#dx-cluster)):
`filter_modes=`, `filter_bands=`, `filter_activity=`, `max_age=` (minutes),
`skip_spotters=`, `filter_spotter_dxcc=` (Heard in), `alert=` (pattern, bands,
mode) and `alert_off=`, `alert_popup=`, `alert_beep=`, `enabled=0` (link off)
and `login=`. The radio and the web page replace the file whole on each
change.

Defaults for the Bluetooth bridge are in `/etc/default/btcat`
(`BTCAT_ENABLE`, `BTCAT_BT`, `BTCAT_ALIAS`, `BTCAT_DONGLE`); the
runtime state in `/mnt/btcat.conf` overrides them.

### Processor speed

The processor runs at 1008 MHz all the time, as the radios' kernels start it.
On an X6200 it slows down only when it gets too hot (see
[Processor temperature](#processor-temperature-x6200)).

v0.3.11 had a Processor setting (Settings > General > CONTROLS, and the web
configurator's Display page) with Full speed and Saves power. v0.3.12 took it
out. On our bench X6200, Saves power ran no cooler. The base's data came late
about once a second ("Flow reset" in the log), and once the audio server
stopped (the GUI then started again by itself). A radio that v0.3.11 left on
Saves power runs at full speed again from the update on, without a restart.

On a card written from the v0.3.11 image or later, the kernel lowers the
processor's voltage with its speed (1.04 V up to 648 MHz, 1.1 V to 816 MHz,
1.2 V above). At 1008 MHz it stays at 1.2 V, as before, so this only matters
when an X6200's processor slows down because it is too hot.

Reading it over [SSH](#ssh): the speed now in kHz, and the processor's
governor (`performance`):

```
cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq
cat /sys/devices/system/cpu/cpufreq/policy0/scaling_governor
```

The kernels keep no statistics of the time at each speed; a count of a
minute's readings, ten a second, stands in for it:

```
for i in $(seq 600); do cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq; sleep 0.1; done | sort -n | uniq -c
```

### Processor temperature (X6200)

The X6200's kernel reads its processor's temperature sensor (with the
`sun4i-gpadc-iio` driver) on a card written from the v0.3.10 card image or
later (PR #216). The card images up to v0.3.9 have no driver for it, so
nothing reads how hot the processor gets; the update in the radio does not
bring it, as it never changes the kernel: only a new card does. The kernel's
thermal zone `cpu-thermal` watches it, with the trip points of the
processor's device tree:

- 75 °C: the processor slows down a step at a time, to 120 MHz at most (it
  runs at 1008 MHz, see [Processor speed](#processor-speed)), and speeds back
  up as it cools.
- 110 °C: the kernel powers the radio off.

The zone's other trips, 85 °C for the GPU and the "hot" ones at 90 and
95 °C, do nothing: the GPU driver registers no cooling device, and nothing
acts on a "hot" trip.

Reading it over [SSH](#ssh), in thousandths of a degree Celsius:

```
cat /sys/class/thermal/thermal_zone0/temp
```

The same value is under hwmon as `iio_hwmon` (`temp1_input`). It is the
first hwmon device, so the power chip's battery, AC and USB entries come
after it: find those by their `name`, not their number
(`grep . /sys/class/hwmon/*/name`).

The kernel turns the sensor's reading into degrees with the same formula for
every radio; there is no calibration for each processor. There is no setting
for it, and the X6100's kernel is not changed.

## Build

GitHub Actions (`.github/workflows/main.yml`, *Build image*, about an hour)
builds the SD image with
[AetherX6100Buildroot](https://github.com/Guru-RF/AetherX6100Buildroot) (our fork of Aether Radio's),
using this repository's GUI, the vendored `webserver/`, the boot logo
`boot/logo.png` (800x480) and the Bluetooth files in `rootfs/`.

- Run it manually (`workflow_dispatch`) on `main` for a test image, uploaded
  as the artifact `OpenX6X00-<ref>-sdcard.img.zip`.
- Push a tag: the same image is attached to a GitHub Release.

Locally: follow [docs/UPSTREAM_README.md](UPSTREAM_README.md): clone
AetherX6100Buildroot next to this repository, configure it with
`./br_config.sh` and `make` in its `build` directory, then run
`buildroot/build.sh` from this repository. The workflow's patch steps show
what to change in the buildroot tree to use this repository (GUI and
webserver from local sources, `boost` and `fftw-single` for JS8, RHVoice
dropped, boot logo).

After a full build, the GUI alone is rebuilt in WSL with `make
x6100-gui-rebuild` (then `make`) in `~/AetherX6100Buildroot/build`. Buildroot
copies the local GUI sources with `rsync -u`, so a newer file edited inside
`build/build/x6100-gui-*/` survives a rebuild: always edit this repository,
never the copy in the build tree.

The Winlink modems are built by the GUI's CMake and installed with it, so
the image and the update bundle carry them: ardopcf (`third-party/ardopcf`)
and, experimental and chosen on the Winlink page,
`x6x00-mercury` (`third-party/mercury`: Mercury v1.9.25's daemon build and
our program around it, which takes its audio and PTT through the GUI's
modem socket). Pat is built outside, by `tools/pat/build.sh`. In the PC
build both modems are built only when named (`cmake --build build-host
--target ardopcf x6x00-mercury`); `tools/winlink` then tests the GUI's
modem socket with them, Pat to Pat over Mercury and over XARA included
(see its README).

XARA, the third Winlink modem (experimental), is built outside too, by
`tools/xara/build.sh`: NR5P's source at the pinned commit (GitHub's tarball
of it) and the crates its `Cargo.lock` names (from crates.io), the official
Rust 1.99.1 (buildroot's Rust is too old), each download's SHA-256 checked
and kept in `$HOME/.cache/openx6x00`, with our patches: x0rro's 0.1.3 modem
and resampler, the GUI's modem socket as its sound card and PTT, its CW ID
with any callsign, a cancelled call that ends at once. Linked with the
buildroot tree's own gcc, which `local-build.sh` makes first (`make
toolchain`), it is installed as `/usr/bin/xara`, its licence and the notices
of the Rust crates in it in `/usr/share/x6100/licenses/xara`
(`tools/xara/UPSTREAM.md`).
`tools/xara/build.sh --host` builds it for the PC, for `tools/winlink`'s
`make modems`.

U-Boot's release tarball comes from ftp.denx.de; buildroot's own mirror
has the X6100's 2026.07 but not the X6200's 2023.01. When ftp.denx.de
doesn't answer and the tree's `buildroot/dl/uboot/` hasn't got the file,
`local-build.sh` makes it from U-Boot's tag archive on GitHub: the tar
inside is the release's byte for byte, and bzip2 gives back the release
tarball itself. Whichever site it came from, the script checks the file
against the release's SHA-256, since buildroot checks none for a U-Boot
version of one's own. A U-Boot version the script has no SHA-256 for
stops the build; bumping the version means adding its release SHA-256 to
the table in `uboot_source` too.

The X6200's card image has the first stage of its boot loader, the SPL,
from an older U-Boot, 2017.11, for the X6200s that
[stay dark with the card in](#an-x6200-stays-dark-with-the-card-in).
`buildroot/x6200/spl/build.sh` builds it from source in every X6200 image
build. It needs U-Boot's 2017.11 tarball (sources.openwrt.org, or the same
file on sources.buildroot.net) and Bootlin's toolchain with GCC 8.4.0: 108
MB, downloaded once and kept in `$HOME/.cache/openx6x00/x6200-spl`. The
build stops when one of them cannot be had with its SHA-256, or when the
SPL does not come out byte for byte. `make -C tools/x6200_spl` checks the
same on a PC. U-Boot itself stays the tree's 2023.01, and the X6100's image
has nothing of this.

The private tests and UI harnesses of the original author are not part of
this repository.
