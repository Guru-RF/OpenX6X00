# The baseband

[The X6100](#x6100) · [The X6200](#x6200) ·
[From OpenX6X00, the X6200](#updating-the-x6200s-baseband-from-openx6x00) ·
[The X6100 from a computer](#the-x6100s-baseband) ·
[With Xiegu's own system](#updating-the-baseband-with-xiegus-own-system)

Each radio runs two firmwares. OpenX6X00 is the Linux side, on the card. The
**baseband** is the firmware of the radio board (DSP, RF, power, keyer), from
Xiegu. OpenX6X00 talks to it and never changes it. Settings > Info > Baseband
shows its version.

## X6100

| Baseband | What it is | With OpenX6X00 |
|---|---|---|
| V1.1.8 (240915003) | Xiegu's base on most radios since late 2024 | Works. The bench X6100 runs it. |
| V1.1.9 (251127001) | Xiegu's newer base. Some radios carry it, not yet flashed, on their internal memory. | Should work: OpenX6X00 uses its zoom and IF shift, as the upstream GUI did. In NFM it keeps the oscillator 12.5 kHz off the dial, without which this base rattles, and does the squelch, which this base has for the other modes only ([manual](MANUAL.md#fm-on-the-x6100)). Not yet run on the bench. |
| [x6100_base_patch](https://github.com/gdyuldin/x6100_base_patch) r13 | gdyuldin's patched base, built on V1.1.6 | Works. It adds the TX audio and calibration options (compressor shape, band output gain, TX filter, CESSB, FM emphasis) and a battery percentage from a measured discharge curve. On a radio that shipped with V1.1.8 we saw its power about 10 % high at 5 W and 20 % high at 10 W before calibration, next to no power on the first transmission after a band change (on 6 m nearly always, on other bands now and then), and the external voltage read as 0 V ([TODO.md](../TODO.md)). |
| [X6100-Baseband](https://github.com/Guru-RF/X6100-Baseband/releases/tag/v0.1.0-alpha.2) v0.1.0-alpha.2 (`tx1a2-test`) | **TEST ONLY, not validated on a radio.** RF.Guru's own test release on V1.1.9 (251127001), with a compressor/gate, CESSB and an adjustable TX filter added. A base file you can install, with Xiegu's own system, as its [TESTING.md](https://github.com/Guru-RF/X6100-Baseband/blob/v0.1.0-alpha.2/TESTING.md) says. | For testing only, into a dummy load first. Its RF output and power, its timing and the way back to Xiegu's base are still to be checked on a radio. OpenX6X00 from v0.3.13 on knows it by its exact version and shows its compressor, CESSB and TX filter, marked TEST ONLY, with the compressor and CESSB off at each start ([manual](MANUAL.md#the-x6100-test-base)). An older OpenX6X00 runs it as Xiegu's V1.1.9, without them. |

The settings that need a newer base are hidden when the base is too old.

## X6200

| Baseband | What it is | With OpenX6X00 |
|---|---|---|
| Older than 1.0.7 | Xiegu's earlier bases (1.0.6 in issues #94 and #95) | Not supported: update the base. OpenX6X00 reads the base's data in the form 1.0.7 brought in, as 1.0.8 sends it too. On 1.0.6 the waterfall stayed black, the S-meter at S1, with no battery reading and a tuner that did not tune, until the base update. The SWR protection and the TX meters come from the same data. The sound comes another way, so listening and the digital apps' decoding can still work, but without the base's data the radio does not transmit from the screen, the apps, the CW messages or the USB paddle. The hand mic's PTT, VOX and a key in the KEY jack still transmit then, with no SWR protection and no power reading ([manual](MANUAL.md#no-tx-without-data-from-the-base)). It says "No data from the base" 60 s after a start ([manual](MANUAL.md#the-waterfall-stays-black-and-the-s-meter-does-not-move)). |
| 1.0.7 | Xiegu's base | Works, with a fault of the base: its S-meter can stick at -255 dBm, which OpenX6X00 shows as S1, -121.0 (issue #14, where the battery and TX readings still came through). 1.0.8 fixes it. |
| 1.0.8 (August 2026) | Fixes the CW keyer speed and an S-meter stuck at -255 dBm, adds CW macros | Works. The bench X6200 runs it. |

The X6200's settings show only what its base can do. OpenX6X00 v0.3.1 to
v0.3.3 lose the transmit power about a second into a transmission on the
X6200, on both bases (issues #1 and #8). v0.3.4 fixes it: tested into a dummy
load on 1.0.7 and 1.0.8.

## Updating the X6200's baseband from OpenX6X00

Settings > Info > Base
firmware lists every base Xiegu has published and OpenX6X00's own
([X6200-Baseband](https://github.com/Guru-RF/X6200-Baseband/releases)),
fetches the one chosen from xiegu.eu or GitHub and writes it, without Xiegu's
own system and its card swaps; or from a computer over SSH,
`tools/base_update/flash.sh`. It does what Xiegu's own app 1.0.8 does from its
UPGRADE screen, step for step, and only ever writes an X6200's base with an
X6200 file ([tools/base_update](../tools/base_update/README.md),
[manual](MANUAL.md#the-x6200s-base-firmware)).

A base older than Xiegu's 1.0.8 takes Xiegu's 1.0.8 first and nothing else,
and no write starts under 13.0 V at the DC input or on the battery alone
([#775](https://github.com/Guru-RF/OpenX6X00/issues/775)).

The radio asks the two
sites only when its owner does: Get and Check in that window, and a once-a-day look
for a newer base that is **off by default**. To turn the daily look on:
Settings > Info > Daily base check.

From Xiegu's 1.0.7 or older, write 1.0.8 first and OpenX6X00's own base from
there: two radios that went to it straight from 1.0.7 stayed dark (issue
#775, and issue 11 of X6200-Baseband). For a radio that no longer starts after
a write, see [the manual](MANUAL.md#the-radio-stays-dark-after-a-base-write).

## The X6100's baseband

The X6100's baseband is written by the same writer from a computer over
SSH, `tools/base_update/flash.sh --file` with Xiegu's X6100 file (V1.1.8,
V1.1.9) or RF.Guru's test base, the X6100's way into its bootloader (its Morse
key line held low while the base is reset); `--dry-run` goes in and out again
without writing ([manual](MANUAL.md#the-x6100s-base-firmware)). The X6200's
two rules, 1.0.8 first and 13.0 V or more, do not hold here.

## Updating the baseband with Xiegu's own system

Xiegu's own system stays on the radio's
internal memory when OpenX6X00 runs from the card.

1. Run the radio from a 13.8 V supply (3 A or more) with the battery out, for
   the whole update.
2. Write Xiegu's update image for your radio (from
   [xiegu.eu](https://xiegu.eu/downloads/), for example
   `x6200udimg-260820001.zip` for the X6200's 1.0.8) to a spare microSD card,
   not the OpenX6X00 one. Boot the radio from it: it writes Xiegu's system to
   the internal memory in about a minute, then switches off.
3. Take the card out and switch on: Xiegu's system starts. System Setting >
   Firmware Upgrade, choose the new file (`x6200_mcu_20260820141208.xgf` for
   the X6200's 1.0.8), UPGRADE, wait for 100 %, QUIT. Then Factory Reset, which
   clears Xiegu's settings only.
4. Switch off, put the OpenX6X00 card back and switch on. OpenX6X00 keeps its
   settings on its card.

Xiegu's tutorial:
[X6200 firmware upgrade](https://xiegu.eu/wp-content/uploads/sites/4/2024/07/X6200FirmwareUpgradeTutorialWS-JSZL-2407-01ENRevised.pdf).
The patched X6100 base comes with its own instructions, and so does RF.Guru's
X6100-Baseband test release (its TESTING.md, with the way back to Xiegu's base).
