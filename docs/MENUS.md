# Menus, and where things are

OpenX6X00 opens its apps and settings from grids of icons: the **APP** key shows the apps
grid, **Modes** in it the digital modes grid, and Settings has an icon rail. The MFK moves
along the tiles, a press opens, ESC or the key again closes. The text button pages under
the grid still work as before, and Settings > Display > INTERFACE > **Icon menus** brings
the old text menus back.

The icons are ours (`tools/icons/mkicons.py` draws them into
`rootfs/usr/share/x6100/icons`, white, coloured by the theme). Anyone coming from the
X6100 firmware this project was forked from, which grew icon menus of its own in its
closed v0.129, finds the same things under these names:

## APP grid

On the button bar below the grid, hold **Frequency** to open
[RX / SDR](MANUAL.md#web-sdrs). Turn the MFK to choose a receiver and
press to listen.

| Here | There (v0.129) | What it is |
|---|---|---|
| Modes, "FT8, JS8, PSK, SSTV..." | Modes, "FT8, JS8, PSK, RTTY, SSTV..." | the digital modes grid |
| Cluster, "DX spots" | Cluster, "DX spots" | the DX cluster app |
| Field Ops, "SOTA, POTA, WWFF..." | Field Ops, "POTA, SOTA activations" | activations |
| Bands, "Band activity" | Bands, "Band activity" | cluster and RBN activity per band |
| Propagation, "Conditions, beacons" | - | solar data and the band forecast, the NCDXF beacons heard, day and night on a map |
| Channels, "Memory channels" | Channels, "Memory channels" | named channels |
| Scanner, "Stops on activity" | - | scans the channels, the airband, the HF air band, CB or a band segment |
| SWR Scan, "Sweep, transmits" | SWR scan, "SWR sweep, transmits" | |
| Recorder, "RX audio" | Recorder, "Record and play RX" | the RX recorder |
| CW Trainer, "Learn CW" | CW Trainer, "Learn CW" | |
| Mic Shy, "Voice practice" | - | [Practise a contact](MANUAL.md#mic-shy) using the radio PTT. The hand mic PTT can transmit. |
| CW Console, "Read, tune, send" | - | the [CW Console](MANUAL.md#cw-console): the station read live (DeepCW or the classic decoder), tuning, the calls and report heard, QSO messages, typed CW |
| CW Keyboard, "CW as you type" | - | the CW Keyboard app: with Live each letter is keyed as it is typed |
| Mail, "Winlink, no phone" | - | Winlink mail on the radio: read, write, connect to a gateway |
| GPS / Clock, "Position, time" | GPS, "Position and time" | the position, the satellites and the clock: NTP, GPS or a time station |
| Screen Rec, "Screen and audio" | Screen Rec, "Record screen and audio" | starts or stops a screen recording |
| Walkie, "Portrait screen" | Settings > Walkie | the Walkie Talkie screen |
| Settings, "All settings" | Settings, "All settings" | |
| Birdie Cal, "Find birdies, antenna off" | Birdie Cal, "Find birdies, antenna off" | the radio's own carriers: found, marked, notched |
| HF Air Band, "Oceanic routes, VOLMET" | - | the HF aviation frequencies by area, tuned in USB |
| HFDL, "HF aircraft data, ACARS" | - | offline reception, message log and the Flights plot |
| CB, "27 MHz channels" | - | the CB channels of a country's plan, in its mode |

## Modes grid

The same fifteen modes as the text menu, five to a row, with an icon by family: a clock
for the timed modes (FT8, FT4, FT2), a keyboard for the typed ones (RTTY, JTTY, PSK31,
PSK63, Olivia), a bubble for JS8, a beacon for WSPR, a picture for SSTV and WeFax, lines
of text for NavTex, a tuning scale for ALE.

## Settings rail

| Here | There (v0.129) |
|---|---|
| General (station and band plan, date and time, controls, transverters, QO-100, WR12 on the X6200, TCI and wfview servers, Hamlib NET rigctl, SvxLink repeater) | Station, "Call, clock" |
| Display (backlight, spectrum, waterfall, main screen, interface) | Display, "Screen, theme" |
| Audio (RX and TX audio, microphone, VOX, AGC) | Audio, "Mic, VOX, AGC" |
| Wireless (WiFi, network name, Tailscale and its Funnel, Ethernet) | Wireless |
| Bluetooth | Bluetooth |
| Keys (long presses, hand mic keys, paddle) | Keys, "Keys, paddle" |
| Cluster (filters, view, PSK Reporter) | Cluster, "Spots" |
| TX Cal (calibration, CESSB, protection, S-meter front end) | TX Cal, "TX audio, SWR" |
| Info (version, update, baseband, broadcast list, factory reset, power) | System, "Update, power" |
| Walkie | (in the APP grid here as well) |

The web configurator has the same **Icon menus** switch on its Display page.
