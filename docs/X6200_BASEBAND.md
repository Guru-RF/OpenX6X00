# X6200 baseband: integrating gdyuldin's x6200_bb_fw

_The source of this plan is `INTEGRATE.md` in Guru-RF/X6200-Baseband; keep the two in step._

This is the plan for this repository.

**Release rule:** the baseband is not released to users until every item in section 6 is done. Until then it is a
bench-only firmware.

Bench results for v1.2.4 (2026-12-20) are in Guru-RF/X6200-Baseband#1. The code review is in
`docs/review-x6200_bb_fw-v1.2.4.md` in Guru-RF/X6200-Baseband.

## 1. What the base is

- **Firmware:** STM32H725 firmware by Georgy Dyuldin (github.com/gdyuldin/x6200_bb_fw). It replaces Xiegu's X6200 base
  firmware and speaks the same I2C register protocol to the Linux side (bus `/dev/i2c-0`, address 0x72), so stock
  OpenX6X00 runs on it unchanged.
- **Flash layout:** bootloader 0x08000000-0x0801FFFF (Xiegu's own, kept); application from 0x08020000, up to 896 KiB.
- OpenX6X00's **current base** is [1.2.4-rfg10](https://github.com/Guru-RF/X6200-Baseband/releases/tag/v1.2.4-rfg10).
  Its file is `x6200_bb_fw_1.2.4-rfg10.xgf` (692224 bytes), with SHA-256
  `fe6a61370d4f3eb029da79a9d3ce6ba0348b2a7f796937903ca5506c1c87384a`.
  The `.xgf` is that release's `.bin` encrypted with the repository key (`XGF_KEY`). The writer sends the `.xgf`
  unchanged and the bootloader decrypts it. The raw `.bin` cannot be used for this update.
  The previous release, 1.2.4-rfg9, and earlier releases remain in the list.
- For **DEV-port USB receive**, 1.2.4-rfg3 feeds the left line output from the same right DAC as the speaker
  and unmutes it at the USB line-out gain.
- **Version string:** the base reports `1.2.4-rfg10` (gdyuldin's own build reports `1.2.4`) in the same info block
  Xiegu's firmware uses (string at 0x41 of the 128 bytes `x6200_control_get_fw_version()` returns).
- **Extended page:** on top of Xiegu's protocol it has an extended register page (`App/app_hostlink_ext.h`):

| Address | Access | Content |
|---|---|---|
| 0x4000 | write | 8-byte magic `R2RFE_FW`. It opens the page; command writes before it are ignored. |
| 0x4008 | read (also with the page closed) | 3 x u32 LE: layout version (1), host audio rate (24000), samples per frame (64). Xiegu's firmware has no such block: use it to tell the bases apart. |
| 0x4100 + 4*i | write | Command word i, u32 LE. 0xFFFFFFFF = "not sent", ignored. A word is applied only when it differs from the last value written. |

Command words:

| Word | Address | Meaning |
|---|---|---|
| 0 | 0x4100 | TX filter. Bits 31..16 = HPF edge Hz, 15..0 = LPF edge Hz (RX filter packing). |
| 1 | 0x4104 | CESSB. Bit 0 = on; bits 8..15 = level in 0.1 dB (0..60, clamped). |
| 2 | 0x4108 | CW peak filter. Bit 0 = on; bits 8..15 = Q in 0.1 (10..100). Default on, Q 2.0. |
| 3..7 | 0x410C-0x411C | Stream mode, audio routes, demod tap, telemetry profile, AGC noise delta. OpenX6X00 must NOT write these: they change the stream format the GUI reads. |
| 8..63 | | Reserved: no handler. |

- **Defaults at every base start:** CESSB **on, +2.0 dB**; CW peak on, Q 2.0; TX filter 180-2900 Hz; the page closed.
  A base reset, power cycle or flash closes the page and restores these defaults. The CW peak's and the TX filter's
  are from the sources of 1.2.4-rfg1 (`sdr_cw.c`, `sdr_tx.c`); the "Q 4" in the comments of `app_hostlink_ext.h` is
  out of date.

## 2. Install path (done: #518, and the fetch from GitHub)

- `x6x00-base-flash` takes an unknown `.xgf` up to 896 KiB on the X6200 (PR #518). Verified on hardware: 664 packets,
  39 s, base answered 1.2.4, PA-bias calibration kept.
- **Two sources, no third:** Xiegu's releases from xiegu.eu, and OpenX6X00's own from the releases of
  Guru-RF/X6200-Baseband on GitHub. We do not list gdyuldin's own releases, look for them or take them: a file named
  `x6200_bb_fw*` is ours only when its size and SHA-256 are a line of our list, and any other is refused by the screen
  and by the writer, `--unknown-ok` or not. A test build is written under another name, as an unknown file.
- `rootfs/usr/share/x6100/base_releases.txt` and `base_flash.c` `known[]` have a line for each of our releases (name,
  size, sha256). Check and the daily check find a newer one on GitHub; Get keeps it when its SHA-256 is the one in the
  `SHA256SUMS` of the same release, and adds its line to `/mnt/base_update/ours.txt`, which the screen and the writer
  (`--list`) read after their own list.
- The X6200's card image comes with the file of the newest listed release (`tools/base_update/image_base.py`, run by
  `buildroot/local-build.sh`): fetched at build time, checked against the list, or the build stops.
- Xiegu 1.0.8 stays in the list as the way back, and as the way in: a base older than it takes 1.0.8 first and no other
  file, and no write starts unless the base reads 13.0 V or more at the DC input (`src/base_gate.h`, #775). The writer
  holds both; the screen and the start's notice offer by them.

## 3. Detecting the base

- In `hw_start()` (src/hw/x6200/hw_x6200.c), after the version string: read 12 bytes at 0x4008 with `base_read()`,
  up to 3 tries.
- **Extended base:** layout version == 1 (no other: the firmware changes the number when the words change) and rate
  24000. Then `ext.present` is set and `hw_caps()` has `HW_CAP_CESSB`, `HW_CAP_TX_FILTER` and `HW_CAP_CW_PEAK`.
- **Xiegu base:** the read is answered with anything else. Keep today's behaviour exactly; nothing is written.
- **Read not answered** (Xiegu's base NAKing, or a transfer gone wrong on gdyuldin's):
  - Treated as Xiegu's for now.
  - The info block is read once more with each of the next 10 keepalive blocks, until one is answered. Reads only,
    never a write.
  - Settings that arrive meanwhile (CESSB, the TX filter, the CW peak) are kept and sent when the page is found;
    `hw_caps()` has the three caps from then on.
- The read is harmless on Xiegu's firmware: it answers the address with its own map or NAKs. Check this on a 1.0.8
  base before merging (at most 13 reads at a start when it NAKs).

## 4. CESSB control (the required part; implemented in #519)

The base's default stays as it is: **on, +2.0 dB**. OpenX6X00 must not switch it off behind the user's back.

1. **Settings.** X6200 values of their own, so the X6100 test base's defaults (off, 3.7) are not reused:
   - `cessb_on` default 1, level default 5.0 dB. That is the measured choice on a base with the clip fix (more
     average power, the adjacent channel still at the floor). The base itself still starts at +2.0 dB until the GUI
     sends this. Range 0.0-6.0 in 0.1 steps (the base clamps to 6.0).
   - Either per-model defaults on `p_cessb_on` / `p_cessb_power_up`, or new params. Pick whichever keeps the X6100
     path untouched.
2. **Backend.** In `hw_set_i(HW_CESSB)` and `hw_set_f(HW_CESSB_POWER_UP_F)`, when `ext_page`:
   - Send the magic (once per base start) and then the command block, words 0..7, 32 bytes, with 0xFFFFFFFF in
     every word except word 1. Without `ext_page`, return false as now.
   - **Always send the whole 32 bytes with sentinels.** A base without fix Guru-RF/X6200-Baseband#2 (a partial
     write applies zeros to the other words) would otherwise turn off the CW peak and the stream audio routes.
   - Words 8..63 have no handler and can be left out.
   - Respect `held` (no writes while the flash tool owns the base), like every other write in the file.
   - Word 1 carries a count in bits 16..23, one up with every magic sent (the base reads only bit 0 and bits
     8..15). Without it, a word that reached a closed page (base restarted unnoticed) is remembered but not
     applied, and the same word after the magic is skipped. Ask Georgy to keep bits 16..23 unused, or to not store
     words written to a closed page.
   - No block is sent before both on/off and level have come in at a GUI start.
   - A setting made while the base is lent to the flasher is kept, and sent with the first keepalive after it is
     given back.
3. **After every base start** (GUI start, `hw_bb_reset`, after a flash): send the magic and the current CESSB word
   again. The base has forgotten them.
4. **GUI.** The CESSB card (settings_window.cpp, TX CAL page, `caps & HW_CAP_CESSB`) appears on the X6200 with this
   base: "CESSB on, level".
   - Show the base's default in the text: "on, +2.0 dB at base start".
   - On a Xiegu base the card stays hidden.
5. **Tests.**
   - Unit-test the block encoding (word 1 value, sentinels, 32 bytes, magic first) against a fake I2C.
   - Test that a Xiegu base (no info block) never gets a write to 0x4000/0x4100.

## 5. TX filter and CW peak (implemented; not yet on the bench)

Both go the way of CESSB's word (`src/hw/x6200/ext_page.c`): the whole block, 0xFFFFFFFF in every word a send does not
set, `held` respected, sent again after every base start and when the flasher gives the base back, nothing on a Xiegu
base. Each has X6200 settings of its own, whose defaults are the base's own start: sending them changes nothing until
the user moves one. No word is sent before both its settings have come in.

- **TX filter** (word 0): `HW_TX_FILTER_LOW/HIGH`, `HW_CAP_TX_FILTER`. Default 180-2900 Hz, the X6100's stays 160-3000.
  Settings > Audio > TX AUDIO, low edge 50-400 Hz, high edge 2000-4000 Hz. The base takes 50 to 5900 Hz, at least
  50 Hz apart; edges it would not take are not sent. Bench-check the edges.
- **CW peak** (word 2): `HW_CW_PEAK` / `HW_CW_PEAK_Q`, `HW_CAP_CW_PEAK`. Default on, Q 2.0; range Q 1.0 to 10.0 in 0.1
  steps. Settings > Audio > CW PEAK, and the CW 1:2 page.
- The magic goes before every block with word 0 or 2: a base that restarted unnoticed has its page closed, and these
  two words have no bits left over for the count CESSB's word carries. Two blocks are at least 20 ms apart: the base
  looks at a stored block later, and one that follows at once replaces it.
- **Leave alone:** words 3..7. The GUI's stream reader depends on the default framing and telemetry.

## 6. Release checklist

- [x] #518 merged (writer, 896 KiB).
- [ ] Our releases listed with sums; fetch from GitHub; Xiegu 1.0.8 kept as the way back.
- [ ] Extended-page detection; nothing changes on a Xiegu base (bench check on 1.0.8: no writes to 0x4000/0x4100,
      same behaviour as before).
- [ ] CESSB on/level from the GUI. Bench: the TX series of Guru-RF/X6200-Baseband#1 (`tx_series.sh`) with CESSB
      switched from the GUI, not by hand. Results must match the hand-switched ones: two-tone power -2.2 dB when off,
      equal within 0.3 dB when back on.
- [ ] Settings survive a base reset and a GUI restart (CESSB state re-sent; check with the two-tone power).
- [ ] Guru-RF/X6200-Baseband#2 (partial-write fix) in the released base, or the whole-block write kept.
- [ ] The CESSB speech skirt (section 7) understood with Georgy, and fixed or accepted, before CESSB ships on by
      default.
- [ ] Remaining bench items from Guru-RF/X6200-Baseband#1: TX0 (10 dB step), TX8 harmonics (wiring D), 10 m with CESSB off.
- [ ] Review findings A/B/C (`docs/review-x6200_bb_fw-v1.2.4.md` in Guru-RF/X6200-Baseband) triaged with Georgy (gdyuldin/x6200_bb_fw #6-#8):
      no open TX-safety item.
- [x] User documentation: what the base is, how to install it and how to go back to Xiegu 1.0.8.
- [ ] Separate from this work: the X6100 r13 license question.

## 7. Bench reference (2026-12-20, X6200, OpenX6X00 0.3.15, base 1.2.4, dummy load, coupler corrected)

Power: 1 W on 20 m and 10 m, 0.5 W on 160/80/40 m, because at 3 W the Red Pitaya's input would clip. Full figures
are in Guru-RF/X6200-Baseband#1.

- **Below the clip point:** CESSB on is +2 dB of gain and nothing else. IMD, opposite sideband, carrier and
  adjacent power match "off at equal PEP" within 0.4 dB; on vs on again within 0.2 dB.
- **Overdriven two-tone (1500/1800):** PAPR 1.44 vs 2.00 dB, average +0.64 dB, adjacent unchanged, in-band IMD3
  -13.7 vs -18.9 dBc.
- **Overdriven speech, an open finding:** at equal average power and equal PEP, CESSB on has 3.4-3.7 dB more
  adjacent-channel power (-39.3/-42.1 vs -42.7/-45.8 dBc). It is a broad skirt 5-7 dB up on both sides of the
  channel. It comes from the clipping, not the ALC.
- **Key-down after a full-level burst:** no leftover.
- **CW:** 1.8 ms rise, no overshoot, skirts -78 dBc at 2-3 kHz.
- **IMD3 at 700/1900 per band:** -47.7 / -53.1 / -46.6 / -39.8 / -31.0 dBc (160/80/40/20/10 m). 10 m is the PA's
  weak band.
