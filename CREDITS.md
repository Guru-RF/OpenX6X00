# Credits and licences

[Credits](#credits) · [Licences](#licences)

## Credits

The JS8 app builds on Randal Warren VE7NHW's [x6100-js8](https://github.com/randal007/x6100-js8).

Oleg Belousov R1CBU and Georgy Dyuldin R2RFE wrote the R1CBU GUI this firmware
stands on (CW receiver, CW tune indicator, DRM/KMS output, direct spectrum
rendering, the main knob handling); Rui Oliveira CT7ALW and R1CBU Aether
Radio's X6100 control library, which Georgy Dyuldin (gdyuldin) carries on and
made the X6200's from, with the X6200 GUI our X6200 port follows; Giovanni Ricciardi IU1WXY the rewrite of the GUI, the theme system,
Field Ops, Bands, the DX cluster, WSPR, SSTV TX, RTTY, WeFax TX, the CW
keyboard, the Bluetooth work and the layer system; Hany El Imam (1KO125) the
WeFax, NavTex and SSTV decoders; Jordan Sherer KN4CRD and the JS8Call
contributors the JS8 engine; K1JT and K9AN wsprd (made a library by VA2GKA);
K1JT and the WSJT-X team JTTY; Rafael Diniz and Rhizomatica's HERMES project
the Mercury modem; x0rro the XARA Winlink modem, which NR5P carries on; SP2KMO the Bluetooth tab, PSK31, PSK63 and Olivia, the
WSJT-X UDP output, the FT8 country and distance, and FT2 (IU8LMC's mode);
randal007 the PSK and Olivia merge, the Bluetooth scan and
recovery, the JS8 map, the high-SWR guard and the digital-mode drive level;
2E0JFS the Black Metal and Total Black themes.

Thanks to kubbur for fixing band selection at shared edges and overlaps and
preserving the remote station's QTH in the local QSO database (#460).

Pull requests to OpenX6X00: OM0WT (Pavol Calfa, om0wt) the Amber Trey theme
(#98), independent VFOs, where a band key or a band edge moves the active VFO
only (#60, #96), the TCI start that gives a browser its control back (#97), the
locator clear of NR NB DNF (#99) and Settings pages that scroll to their end
(#61); EA4ILN (ea4iln-debug) the X6200's TX power caps (#75), its charger
setting in the top bar (#76), the base's warnings (#77), the H-22's band keys
(#136), the SWR scan's SWR (#140) and the base's own band table while the WR12
is in use, with docs/WR12.md (#176), and on his radio the finds behind the PA
bias (#173) and the base's byte 280; Chris Lawson (cjlawson02) the radio's
ranges (#171) and knob steps (#188) in board.h, the panel size from
BOARD_DISP_W/H with a landscape blit (#162), taps on the F-bar and decoded keys
(#163), the spectrum left unpainted while hidden (#177) and TCI's drive, VFO
limits and RIT clamp from board.h (#189); Calin Rigo (timerealm) the 3D band
scope (#161); Spyyena Contestia (#154) and the SSH page's FIDO2 security keys,
with verify-required or no-touch-required (#274), and Flights asking once a
minute however often the range is changed (#349); DF8MH the Wavelog upload (#12); Trey
(rewtraw) the PC build in Docker (#180), LVGL's clock from CLOCK_MONOTONIC
(#182), the GUI loop that wakes on keys, knobs and events (#183), the
Propagation and Scanner apps (#184), APPS and Modes over the whole strip, the CW
bars off the band plan and Settings' switches in the theme's colours (#185), the
Codec and Ops Room themes (#186, #187) and the performance overlay (#181);
jochenhammes the RADE app (#129,
#130) and APP > Mail, Winlink mail read, written and sent on the radio (#295); MAVProxyUser tools/data_partition on Debian and Ubuntu,
with parted, mkfs.vfat and blkid in /usr/sbin (#287), and the X6200's base firmware updater, from the radio's screen
and over SSH, Xiegu's UPGRADE steps with their tests (#259), which also writes
the X6100's base, by the way in of Franco Venturi's (fventuri)
x6100-base-experiments flasher, and the X6200's WiFi notch for the radio's
own lines in channels 11 to 13 (#327); erikkt a keyboard's and a Bluetooth knob's
volume keys on the RX volume, never the CW paddle (#306), and Tuning steps
from, to, the range of steps FST, a keyboard's + and _ and a knob's Step go
through (#314); HarryEMartland the Panel page's worked FT8
stations struck through (#326) and the FT8 page's flags (#335); Daolang239342
the Chinese (zh_CN) translation's missing texts and its words made one (#356);
rapierzhang the portrait Walkie's TX frame drawn without shifting the layout,
and its RX or TX state shown from the first paint (#422).

Dreikor17 contributed the X6200 SD boot loader's gated processor clock change and lock wait (#450).

From their forks: condoruy (Cóndor Tecnológico, the CX8ANM edition) the GUI's
languages, the hook that passes every text to LVGL through the language and
the matching line by line, with the first Spanish, French, German and Italian
lists, and the first-start guide's language and country, the Weather,
Internet radio, Zello, Flights, HF Air Band and CB apps, GhostNet in JS8,
the spectrum's fill by level, the callsign on the boot logo, more German, Italian, French and Spanish from
their v1.1.7 lists, the multiboot card's warning before a new card image,
the weather from the locator or a place typed, DMR heard over the internet
with mbelib, DMR's listening log with its ADIF of listening reports, DMR's
map of the stations heard, Flights' marks on the aircraft near and low
while the radio is on the air band and the battery's % on a worn pack (the base's, not the voltage's that sags
under load, capped near the end); OlivLoze NOTA, XOTA, the map of a reference's surroundings, the phone's
position and clock from the Panel, the WeFax commands of the browser remote,
WeFax's Auto Plan and its plan named from the charts received (Northwood's
night charts on 2618.5 kHz too), Bulletin (the newest copy of fair quality), All
Charts as tiles, full-screen viewer, Fix over the full screen, Auto Tilt, the
view waiting for the next chart and Night, the clock from a time station's
minute marker and ntpd's own word, JS8's board of stations (red for a minute
after a message, or until selected; a heartbeat's answer neither red nor new; AUTO going idle while the list
follows its new rows), its lane over the waterfall and its conversations with their
way back, FT8's tiles (red for a minute or until selected, a station that called first and shown for 3 minutes), the calls over its waterfall, its list by slot with the
CQs standing out and its buttons by task, a Bluetooth headset's mic on the air through a USB dongle with the
side PTT key, and the browser's Apps pages, which open their app on the radio:
FT8, JS8 with its chat and WeFax, their waterfalls, maps, flags and countries; Chris Lawson (cjlawson02) the spectrum's dB without powf and log10f,
the paddle keyer's start after the settings, the 3D waterfall drawn on a
thread of its own and its picture without planes drawn in columns and turned
over in tiles, the WiFi device followed when it goes and comes, with the
switch flipped twice ending as it stands, and the remote screen's picture
completed off the GUI thread; Jimr9 (OpenX6X00 Speech Access) the speech for blind and low-vision
operators: every key, knob, F-key page, window, list, setting and message spoken, the frequency after the knob rests,
a control's name once and then its values, decoded text read aloud, nothing said on the air, with RHVoice's voices
(Settings > Voice, or the DFN key held).

Patches, captures, logs and tests from the issues: BrunoKlu the capture and the
driver patch of #29; KR8MER the diagnosis and the patch of #50; marcoverheiden the panel tests of #239
that found the cure for the stripes, and R4D4R the photos and readings there; DL9RP the
S-meter measurements of #125; 123tcpip (Bob G6CKK) the start-pulse captures of
#53; ea4iln-debug and edegraaff the battery logs; km4gkd, amystikis (M7SVA) and
joanpao (EA5JTT) the Winlink logs from the air; doodlecomms the Mercury and XARA
leads; firatsoygul the tests over https, a tailnet and Funnel; SQ9SZ how LLOTA's
spots are posted. And everyone who opened an issue: 123tcpip, airis01, Al-k6avp,
amystikis, andybateman, AndyKeir, Arizona-Steve, baumertjohn, bbear1153, BG7JAF,
BrunoKlu, ct7arf, ctsquid, DC6NS, Derek000, DG1SMD, DL1EJD, dl1sdz, DL9RP,
doodlecomms, dr4g0nized, ea4iln-debug, ea8ee, edegraaff, ericb2B, erikkt, F4ESO,
F8GHE, firatsoygul, Flight3R, forshaws, fredfeierstein, gati111, gilcomnz-eng,
giuseppepassera61-dot, gogoterie, Guecar66, hecpilot, in3fob, ItsRonan-Honest,
joanpao, jochenhammes, johny1time-code, jonnybb1, K3SLH, K4DB, KB0WLF, kb3hjc,
KC7BJE, Kealper, keithwhite1982, kj7prs, km4gkd, KR8MER, kutteg, Lomax73X6X00,
marcoverheiden, Meges111, morel666, muratbedir, nmunlin, oh8mbu, OlivLoze,
on2lvc, ON2ON-HAM, orome, oxoocoffee, pat0691, peterbmarks, pkoerner81929,
PLAN8VR, Qinka, RjulianTN, RSZ-Nld, rwensley, sa5qed, scotty123, SQ9SZ, srg9832,
stevearish, theMadCatter, UA0AOS, Urminme, VakrLothbrok, VariousGames, VR2XKP,
W3POPat, W5CPB, W8LID, waydenie, WheezeNL, xes, XRF03, yo4cil and z1pppo78.

Libraries: LVGL, cJSON, FFTW,
liquid-dsp, ft8_lib, libpng, Boost, Eigen, CRCpp, bottle, jQuery, mp4-muxer,
PulseAudio, BlueZ. The country list is AD1C's cty.dat. The band plans are our
reduction of the IARU Region 1, 2 and 3 band plans, 47 CFR Part 97 (FCC) and
the ARRL band plan. Fonts:
Roboto, Roboto Condensed (Black Metal's, Total Black's, Amber Trey's and Ops Room's, OFL-1.1,
src/fonts/LICENSE-RobotoCondensed-OFL-1.1.txt), DejaVu, Hack Regular by Source Foundry
([licence and notices](src/fonts/LICENSE-Hack.txt)), Inter (the boot logo), Terminus (the 1bit theme's
pixel font, OFL-1.1, src/fonts/LICENSE-Terminus-OFL-1.1.txt), Noto Sans CJK JP (a subset:
the screensaver's characters, OFL-1.1, src/fonts/LICENSE-NotoSansCJK-OFL-1.1.txt), Noto Sans CJK SC (a GB2312
subset: the Chinese language, OFL-1.1, rootfs/usr/share/x6100/fonts/OFL.txt), Share Tech Mono (the Codec
theme's, OFL-1.1, src/fonts/LICENSE-ShareTechMono-OFL-1.1.txt). The skimmer spots
come from the Reverse Beacon Network, the broadcast schedule from the EiBi
list by Eike Bierwirth, and the Propagation app's solar data and band forecast from
N0NBH (hamqsl.com). The Field Ops reference lists come from POTA, SOTA,
WWBOTA, cqhota.app, WWFF, TOTA (OK2IH, wwtota.com), the WCA castle list as
ON4VT keeps it, GMA (gma.rocks) for its mountains, the mills and the lighthouses, and LLOTA
(llota.app) for the lakes and lagoons.
OpenX6X00 is maintained by RF.Guru (Joeri Van Dooren ON6URE).

## Licences

The wfview LAN server (`src/wfview*`, `src/wf_proto.*`, GPL-3.0-or-later)
adapts OpenX6X00's archived wfbridge by Joeri Van Dooren ON6URE. Its packet
layouts and login coding table follow [wfview](https://github.com/wf-group/wfview)
by Elliott H. Liggett W6EL, Phil E. Taylor M0VSE and the wfview contributors.
Thanks to YO4CIL for reporting the missing TX audio and testing details.

The [SvxLink repeater](docs/MANUAL.md#svxlink-repeater) (`svxnode/`, `src/node*`, LGPL-2.1-or-later) was written for
this repository. What its three modes do follows [TailChaser](https://github.com/Guru-RF/TailChaser) (GPL-3.0): its
documentation was read, none of its source. The protocol is that of the SvxReflector in
[SvxLink](https://www.svxlink.org) by Tobias Blomberg SM0SVX, written down from what SvxLink 24.02 and 26.05.2 nodes and
reflectors send each other and from [SVXConnect-CLI](https://github.com/Guru-RF/SVXConnect-CLI) (MIT).

The neural [CW decoder](docs/MANUAL.md#cw-decoder), the main screen's and the [CW Console](docs/MANUAL.md#cw-console)'s,
is [DeepCW](https://github.com/e04/deepcw-engine) by e04
(MIT, Copyright (c) 2026 e04): its narrow model's weights (`model_narrow.onnx` of deepcw-engine a0ec8524, the same file
[web-deep-cw-decoder](https://github.com/e04/web-deep-cw-decoder) ships), taken out unchanged as plain numbers by
`tools/deepcw/export_weights.py` into `/usr/share/x6100/deepcw/narrow.bin` with e04's licence beside it, and the way the
overlapping windows are joined, ported to C from its `examples/python/decode_morse.py` (`src/deepcw/deepcw_stream.c`).
The model is run by our own C code (`src/deepcw/deepcw_model.c`), no ONNX runtime. The console itself was prompted by
[YO2CR CW](https://yo2cr.ro), Liviu Robert Corseanschi YO2CR's Windows CW program, as its manual describes it: one
screen with a neural decoder, the call and report read from the text, QSO messages. None of its code or of its own
decoder is used.

[HFDL](docs/MANUAL.md#hfdl) runs [dumphfdl](https://github.com/szpajder/dumphfdl)
1.7.0 (GPL-3.0-or-later) on both radios. The [build](third-party/hfdl/CMakeLists.txt)
pins its source, libacars 2.2.3 (MIT) and libconfig 1.7.3 (LGPL-2.1-or-later).
Their notices ship in `/usr/share/x6100/licenses/dumphfdl`. See the
[offline capture test](tools/hfdl/README.md).

The GUI is LGPL-2.1-or-later ([LICENSE](LICENSE)); js8core and wsprd
(vendored), the JS8 and WSPR code (`src/js8`, `src/js8_window.c`, `src/wspr`,
`src/dialog_wspr.c`), JTTY (ported from WSJT-X by K1JT and the WSJT-X team,
`src/jtty*`, `src/dialog_jtty.c`) and the PSK Reporter upload
(`src/pskreporter.c`) are GPLv3, so the firmware image is GPLv3. Mercury, the
second Winlink modem (vendored in `third-party/mercury`, GPL-3.0-or-later, its
FreeDV part LGPL-2.1 with KISS FFT in it BSD-3-Clause, its iniparser, nanorq and
oblas MIT, see its [UPSTREAM.md](third-party/mercury/UPSTREAM.md)), and
`x6x00-mercury`, our program that links it, are GPL-3.0-or-later; both come in
the image and the update bundle, the source in this repository. ardopcf and
Pat are MIT. XARA, the third Winlink modem (x0rro's, carried on by NR5P, built
from NR5P's source by `tools/xara/build.sh`, with our patches), is MIT, and so
are the Rust crates in it as used here (some also Apache-2.0, Zlib or 0BSD),
with the Rust standard library Apache-2.0 or MIT; their texts are in the image
(`/usr/share/x6100/licenses/xara`), see
[tools/xara/UPSTREAM.md](tools/xara/UPSTREAM.md).
Andrew Rodland's Data2G (Artistic License 2.0) is built as the separate
`x6x00-data2g` modem. Thanks to swissalpsboy for the X6200 test report.
See [tools/data2g/UPSTREAM.md](tools/data2g/UPSTREAM.md) and
`/usr/share/x6100/licenses/data2g` for the sources and notices.
[VerityRF](https://verityrf.com/) 0.1.28 is a separate GPL-3.0-or-later
Winlink modem. Its licence and notices are in
`/usr/share/x6100/licenses/verityrf`. See [source and build notes](tools/verityrf/UPSTREAM.md).
RADE, the RADE app's modem (`tools/rade/build.sh`), is
freedv/rade_c (BSD-2-Clause, with its kiss_fft, BSD-3-Clause) and the Opus fork that has
the FARGAN vocoder (BSD-3-Clause), linked statically into the GUI; its reader of the
callsign in FreeDV's own form (`src/freedv_text.c`) is ported from freedv/freedv-backend
(BSD-2-Clause, [src/LICENSE-freedv-backend.txt](src/LICENSE-freedv-backend.txt)). mbelib, the DMR app's
voice decoder (vendored in `third-party/mbelib`, ISC, see its [UPSTREAM.md](third-party/mbelib/UPSTREAM.md)), is
an independent decoder written from the published P25 half-rate vocoder standard (TIA-102.BABA-1) and the
vocoder's patents, receive only; the AMBE+2 patents have expired in Europe, a US patent (US 8,359,197) may
apply there until May 2028.

The network voice helper (`x6100-dv`, GPL-3.0-or-later) uses
[mbelib-neo](https://github.com/arancormonk/mbelib-neo) and
[pffft-neo](https://github.com/arancormonk/pffft-neo) by arancormonk.
[The build](dv/CMakeLists.txt) pins the sources, excludes TETRA and installs
the license and attribution files under `/usr/share/x6100/licenses/dv`.
EchoLink speech uses [GSM 06.10](https://www.quut.com/gsm/) by Jutta Degener
and Carsten Bormann, built from source with its copyright notice installed
alongside the other licenses. SmartSPOT served as the protocol reference for
the DCS, Fusion DN, IAX2 and EchoLink connections. Thanks to forshaws for proposing YSF.

RHVoice, the speech synthesizer of Settings > Voice, is not linked: the GUI opens the card
image's library when speech is turned on (LGPL-2.1-or-later, built without MAGE; its two C headers in
`third-party/rhvoice`, see its [UPSTREAM.md](third-party/rhvoice/UPSTREAM.md)), with the voices SLT, Alan, BDL and CLB. The web server is LGPL-2.1
([webserver/LICENSE](webserver/LICENSE)). Every file keeps the copyright
notice of its authors.
