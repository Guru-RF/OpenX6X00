# Features and screenshots

What OpenX6X00 does, in more detail than the [README](../README.md). How to use
each part is in the [manual](MANUAL.md).

[Features](#features) · [Screenshots](#screenshots)

## Features

| | |
|---|---|
| **Digital modes** | FT8, FT4 and FT2 (CQ, reply, auto sequence, Hound, POTA tag, ADIF log), JS8 (JS8Call compatible, all four speeds at once, inbox, relays, heartbeats, APRS), WSPR (decode and beacon, WSPRnet upload), PSK31, PSK63, Olivia, Contestia, JTTY, RTTY, SSTV (receive with VIS, transmit with templates, denoise), WeFax, and NavTex with DSC (receive only). FT8, FT4, FT2, JS8, PSK, Olivia, Contestia and JTTY decodes go to PSK Reporter (on by default), and the FT8 app sends WSJT-X UDP for GridTracker and loggers. No PC, no sound card cable: APP > Modes. |
| **CW** | Received CW read by a neural decoder (e04's DeepCW, run on the radio) or by the [classic decoder](MANUAL.md#cw-decoder), with Parse splitting run-together words, CW as you type (a line on the main screen from a USB or Bluetooth keyboard, and the [CW Keyboard](MANUAL.md#cw-keyboard) app, APP > CW Keyboard, with one or with the on-screen keyboard) with a send queue and Live mode that keys each letter as it is typed, messages with `{CALL}` and `{HIS}`, USB and Bluetooth paddles, a CW trainer. The [CW Console](MANUAL.md#cw-console) (APP > CW Console) is a QSO on one screen: the station read live by the same decoder, a tuning bar and Zero, the calls and report heard, QSO messages with the station's call and report, typed CW; new, tried on an X6200 only. |
| **DX Cluster** | Spots on the waterfall, in a column beside it and in a full app that follows the VFO; filters by mode, band, activity (POTA, SOTA, WWBOTA, HOTA) and the spotter's country (only the spots heard in PA and ON, say), alerts on calls and prefixes, spot snap when turning slowly; fifteen public servers built in, DXFUN by default. One login, a Link switch, and a login of its own if you set one (your call with `-2`, on the web Cluster page) so a logger can use the call at the same time. |
| **Field Ops** | A second interface for SOTA, GMA, POTA, WWBOTA, HOTA, WWFF, TOTA, WCA, MOTA, lighthouse (LH, ARLHS) and LLOTA (lakes and lagoons) activations with big tiles for gloves: the summit or park found from the GPS or the locator, the references of the whole world offline after one Update list with internet, CQ, a log straight to ADIF with the references, self-spots to pota.app, wwbota.org, cqhota.app and the WWFF Spotline (the last two with your own key) and to the DX cluster (the only spot for SOTA, TOTA, WCA, MOTA, LH and LLOTA), QRZ Logbook upload. Tiles on the Air: the 6-character locator square you are in, from the GPS, with the eight around it. |
| **eQSL** | Send new QSOs directly to eQSL.cc. Use one QTH nickname or choose it by station callsign. Offline contacts wait on the SD card. |
| **Wavelog** | Every QSO the radio logs, in every mode, goes to your own [Wavelog](https://github.com/wavelog/wavelog) a few seconds later: a queue on the SD card while there is no network, the station profile chosen by the radio's callsign (DF8MH, DF8MH/P), the result on the display. |
| **QRZ Logbook** | Switched on, every QSO logged on the radio goes to your QRZ.com logbook a few seconds later, to the logbook of its station callsign: a queue on the SD card while there is no network, each QSO sent once at most, never the log from before or an imported one. Needs a QRZ.com Logbook API key (paid subscription). |
| **World Radio League** | On the Field Ops web page, choose a verified WRL logbook and opt in to upload each new day or activation QSO. The radio keeps an offline queue and lists uncertain uploads for review. [Setup and upload history](MANUAL.md#world-radio-league) |
| **Winlink** | Winlink email over HF from the radio alone, no computer and no internet: [Pat](https://getpat.io) is the mail program, its mailbox a web page on a phone or a laptop, and ARDOP the modem, through the radio's own audio, or Mercury (experimental: faster, with the few stations that run it), or XARA (experimental: speaks VARA HF, so the VARA HF gateways answer it; VARA's free speed unless you tick that you hold a VARA HF licence, which the radio does not check). [VerityRF](MANUAL.md#verityrf-experimental) is an experimental VARA HF choice for the current visit. When Pat calls a gateway the radio tunes there in USB-D and keys itself. Turned on in the web configurator, Operating > Winlink, with your callsign, locator and Winlink password; the page shows the radio as Winlink will use it and how each connection went, with what to do next ([manual](MANUAL.md#winlink)). With no phone at hand, APP > Mail reads, writes and sends the same mail on the radio itself, with the touch screen, the MFK or a keyboard ([manual](MANUAL.md#mail-on-the-radio)), and its Listen answers another station's P2P call while you are at the radio ([manual](MANUAL.md#listening-for-p2p-calls)). |
| **Bands** | A live picture of 160 to 6 m from the cluster and the Reverse Beacon Network, and a test beacon that shows who hears you from your own antenna. |
| **Propagation** | [Solar data and the band forecast](MANUAL.md#propagation) (N0NBH, kept for when there is no network) on a world map with your QTH, the night and the grey line, and the 18 NCDXF beacons followed through their 3-minute cycle: which you hear, how strong, on which band. |
| **Scanner** | [Stops on activity](MANUAL.md#scanner) through the memory channels, the airband (X6200), the 40 CB channels or the band plan segment you are in, the speaker quiet while it looks; a level learnt per frequency, lockouts, hang time. Receive only. |
| **Voice links** | [Zello](MANUAL.md#zello) and [SVXConnect](MANUAL.md#svxconnect) (the talkgroups of an SvxLink reflector, up to eight set up on the web page and one chosen on the radio, each with a certificate requested there, or with an auth key where the reflector still uses protocol V2): talk from the hand mic or a Bluetooth headset, and a Simplex repeater between the network and the frequency you are on, which keys only inside the amateur bands, with a CW ID (every 60 minutes by default), a time limit and a pause; one link at a time. [DMR](MANUAL.md#dmr): a DMR network's talkgroups heard over the internet with your own DMR ID, listening only (FreeDMR or another network of the MMDVM hotspot protocol). The [SvxLink repeater](MANUAL.md#svxlink-repeater) makes the radio a node on an SvxLink reflector instead: the transmit site, the receive site or both in turn, on 10 m, 8 m, 6 m and, through a transverter, 4 m. |
| **On the road** | [Internet radio](MANUAL.md#internet-radio) (the radio-browser.info directory, favourites; AAC, Ogg, Opus, FLAC and HLS stations from a new card image), [Weather](MANUAL.md#weather) (Open-Meteo's forecast and MeteoAlarm's warnings for where you are), [Flights](MANUAL.md#flights) (the aircraft around you), [HF Air Band](MANUAL.md#hf-air-band) (VOLMET and the oceanic air routes) and [CB](MANUAL.md#cb) (your country's channel plan); the last two transmit only with TX outside the amateur bands on. In JS8, [GhostNet](MANUAL.md#ghostnet): its groups, its net schedule with reminders, and messages translated. The first-start guide asks the language and the country. |
| **Radio** | Band plan strip for IARU Region 1, 2 or 3, Auto from the GPS, the locator or the callsign, or the US sub-bands of your licence class with the rest in grey (60 m too, and a strip for each band you add; guidance only, it never stops the key or the microphone), 60 m on the band keys, which step over a band the radio cannot tune (4 m), a TX shift per band for FM repeaters (split kept by itself, REV on the VFO key), [QO-100](MANUAL.md#qo-100) through converters with the satellite's uplink and downlink on the screen and in the log (off by default), Birdie Cal (the radio's own carriers found, marked, notched), S-meter in bars or a needle, long-press actions on every key, editable bands, memories and channels, the broadcast bands in AM, transverters (off by default), RX recorder, screen recording and screenshots, voice messages, SWR scan, Walkie Talkie portrait mode, PRE and ATT on the VOL 2:2 page, local time on screen with UTC in the logs. |
| **X6200** | SAM and WFM on the AM key, [spectrum and waterfall spans up to 384 kHz](MANUAL.md#waterfall), the two-ring MFK, FM broadcast (87.5-108 MHz) and the airband (118-137 MHz) to receive after 6 m on the band keys, Xiegu's WR12 54 MHz-1 GHz receiver on the HOST port, driven over its USB serial port when its switch is on (from 54 MHz up the radio listens through it, 2 m and 70 cm included, and transmits nothing meanwhile; gpsd leaves it alone; not yet tried with a WR12, [manual](MANUAL.md#wr12-receiver-x6200)), the PA bias from its own base's factory calibration, as Xiegu's firmware does ([manual](MANUAL.md#pa-bias-x6200)), PRE and ATT on the VOL 2:2 page since it has no PRE key, the volume over the base's whole range (0 to 100), the low-battery power-off at 7.0 V, minutes before the base cuts the power by itself, also on a supply the radio reads under 12.0 V (Xiegu's 12 V charger among them), which did not hold a flat battery up ([manual](MANUAL.md#low-battery)). |
| **Screen** | DRM/KMS output with the GUI on a transparent layer over a waterfall drawn one line at a time, about half the CPU of the old path, or, by default, as a 3D band scope (the last seconds in perspective, coloured by strength; Settings > Display > 3D off for the flat waterfall); a main knob with every detent timed in its own thread and acceleration that grows with the speed; the buttons hidden after a few seconds without a key, for the waterfall down to the bottom (Settings > Display > Hide buttons, off by default); a screensaver, Matrix rain, after 5 minutes without use, the screen dark after it or not, as set ([manual](MANUAL.md#screensaver)). |
| **Speech** | For blind and low-vision operators: every key, knob, F-key page, window, list, setting and message spoken, the frequency once the knob rests, decoded text read aloud, never anything on the air. Off by default; the DFN key held turns it on (screen off only, always). Four English voices (RHVoice); needs a card image with them. Jimr9's work. See [Speech](MANUAL.md#speech). |
| **Themes** | Every colour, corner, font and waterfall palette comes from the theme. RF.Guru, Classic, Outdoor, Outdoor-Negative, VISION, Black Metal, Total Black, 1bit and Amber Trey (an amber segment LCD) come with the image; Holo and Material 3, and Codec (green phosphor boxes with corner brackets, its own monospaced font and a SIGNAL bar meter) and Ops Room (amber operations-room frames in Roboto Condensed, with a TRANSMIT band while the radio transmits), both designed by Trey (rewtraw), are in [themes/](../themes) to copy to the card; your own go on the card too ([docs/THEMES.md](THEMES.md)). |
| **Wireless** | WiFi (a failed join says why on the screen), a USB Ethernet adapter with DHCP or a fixed address, USB tethering, a network name of your own; Bluetooth CAT for three clients, headphones and keyboards with pairings that survive a new image; with a USB Bluetooth dongle a [headset's or speaker-microphone's mic](MANUAL.md#a-headsets-mic-on-the-air) on the air, keyed with its own button. |
| **Browser panel** | `http://x6100.local/panel` (`x6200.local` on an X6200): the radio worked natively from a phone, a tablet or a PC, portrait or landscape: the spectrum and the waterfall live (tap or drag to tune, pinch to zoom), the frequency, band, mode, step and zoom, every switch and level, the S-meter, the DX spots (tap to tune), the FT8 app (decodes, tap to answer, CQ, auto, hold), the CW decoder's text, a log entry, RX audio and the browser's microphone for TX, a light theme for the sun. What the closed phone app does, as a web page. |
| **Browser remote** | `http://x6100.local/remote` (Remote > Screen in the web menu): the radio's screen live in any browser (up to four browsers at a time, the Panel and Screen pages together), every key and knob, RX audio and the browser's microphone for TX, a Picture choice (Sharp, Balanced, Fast) for a slow link, for the radio's own menus and apps. |
| **Remote station** | A browser watches until it is paired with a six-digit code from the radio; one holds the control at a time (a browser, a TCI client or the radio itself). Sound and Mic go over the TCI server; the microphone needs the https page. A key pressed without the control offers Take control, and Speaker always off (Settings > Audio) keeps the speaker silent. |
| **Tailscale** | The radio on your own tailnet, so a laptop or a phone with Tailscale reaches it from anywhere (the configurator, the Panel and Screen pages, TCI) with nothing opened on the router. Turned on in Settings > Wireless or Remote > Tailscale; the login is a code on the radio's screen or a link on the web page. Tailscale's own build is downloaded once (37 MB) and checked against a pinned checksum ([manual](MANUAL.md#tailscale)). Funnel puts the browser Panel alone on the internet, for browsers paired at home ([manual](MANUAL.md#tailscale-funnel)). |
| **Web configurator** | `http://x6100.local/` (mDNS, `x6200.local` on an X6200, or the radio's IP): bands, digital frequencies, memories, cluster, Field Ops, Wavelog, eQSL, CW messages, macros, logs, files, a gallery, backup and restore, display, time, network name, Ethernet, TCI, the SSH keys (SSH takes keys only, no password), the update. No login; pages from other sites are refused. |
| **TCI server** | The VFO-Knob and any TCI client on the network: tune, mode, filter, AGC, PTT, the meters and the audio both ways; the clients may be set to Listen only, all of them together. |

## Screenshots

Taken on 25 October 2026 on an X6200 (base 1.0.8) on an antenna, during the
CQ WW SSB weekend: the signals, decodes and spots are real. The X6100 runs
the same GUI. How they are taken: [docs/screenshots](screenshots/README.md).

### On the air

| | |
|---|---|
| ![The APP menu](screenshots/apps_grid.png) **APP**: the apps and tools, each with a line on what it does | ![DX Cluster app](screenshots/cluster.png) **[DX Cluster](MANUAL.md#dx-cluster)** on 20 m: 85 spots, the list following the VFO |
| ![Bands app](screenshots/bands.png) **[Bands](MANUAL.md#bands)**: 160 to 6 m from the cluster and the RBN, the best band framed | ![Channels](screenshots/channels.png) **[Channels](MANUAL.md#channels)**: NavTex, VOLMET and the DWD weather stations |

### Digital modes

| | |
|---|---|
| ![Modes menu](screenshots/modes_grid.png) **[APP > Modes](MANUAL.md#digital-modes)**: thirteen modes, from RTTY to NavTex | ![FT8](screenshots/ft8.png) **FT8** on 20 m: decodes with country, flag and SNR, CQ calls marked |
| ![JS8](screenshots/js8.png) **JS8** on 40 m: two QSOs in the receive log | ![RTTY](screenshots/rtty.png) **RTTY**: the DWD marine forecast on 10.1008 MHz, with the XY tuning scope |

### Portable

| | |
|---|---|
| ![Field Ops home](screenshots/field_home.png) **[Field Ops](MANUAL.md#field-ops-sota--pota)**: one big tile per programme | ![Field Ops logbook](screenshots/field_log.png) **Field Ops logbook**, ready for an activation |
| <img src="screenshots/walkie.png" width="240" alt="Walkie Talkie mode"><br>**[Walkie Talkie](MANUAL.md#walkie-talkie-mode)**: the radio held upright | ![GPS](screenshots/gps.png) **GPS**, with no receiver plugged in here: a USB GPS gives Field Ops the position and the locator |

### Radio tools

| | |
|---|---|
| ![CW Trainer](screenshots/cw_trainer.png) **[CW Trainer](MANUAL.md#cw-trainer)**: Koch's method, keyed back with the paddle or typed on a keyboard (Copy) | ![Birdie Cal](screenshots/birdie_cal.png) **[Birdie Cal](MANUAL.md#birdie-cal)**: finds the radio's own carriers to mark and notch them |
| ![SWR Scan](screenshots/swr_scan.png) **SWR Scan** around the VFO, 50 to 500 kHz wide (it transmits, so not run here) | ![RX Recorder](screenshots/recorder.png) **RX Recorder**: record, rename and play back |

### In the browser

| | |
|---|---|
| <img src="screenshots/web_panel.png" width="520" alt="Browser panel"> | <img src="screenshots/web_panel_phone.png" width="150" alt="Browser panel on a phone"> |
| **[Browser panel](MANUAL.md#browser-panel)** on a desktop, with the spots | The same panel on a phone |

![Browser remote](screenshots/web_remote.png)

**[Browser remote](MANUAL.md#browser-remote)**: the radio's own screen
live, its keys and knobs, Sound, Mic and the Picture choice.

### Settings

| | |
|---|---|
| ![Settings, General](screenshots/settings_general.png) **[Settings](MANUAL.md#settings) > General**: the station, the ten tabs down the left | ![Settings, TCI server and Browser remote](screenshots/settings_general_remote.png) **General**: the TCI server and the browser remote |
| ![Settings, Display](screenshots/settings_display.png) **Display**: backlight, screensaver and screen off | ![Settings, Audio](screenshots/settings_audio.png) **Audio**: Speaker always off |

<details>
<summary>More Settings tabs</summary>

| | |
|---|---|
| ![Settings, Wireless](screenshots/settings_wireless.png) **Wireless**: WiFi, with Ethernet in use | ![Settings, Network name](screenshots/settings_wireless_name.png) **Wireless**: the network name |
| ![Settings, Bluetooth](screenshots/settings_bluetooth.png) **Bluetooth**: the adapter, pairing and devices | ![Settings, Keys](screenshots/settings_keys.png) **Keys**: the long-press actions |
| ![Settings, Cluster](screenshots/settings_cluster.png) **Cluster**: the spot filters | ![Settings, TX Cal](screenshots/settings_txcal.png) **TX Cal**: SWR protection and the S-meter |

</details>
