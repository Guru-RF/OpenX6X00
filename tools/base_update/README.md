# The X6200's and the X6100's base firmware, written from OpenX6X00

The X6200 runs two firmwares: OpenX6X00 on the card (Linux, the GUI), and Xiegu's **base** firmware in the radio
board's own processor (DSP, RF, power, keyer). Xiegu's way to update the base needs Xiegu's own system on the
radio's internal memory: a card swap, a menu, another card swap ([README.md, The
baseband](../../README.md#the-baseband)). These tools do it from OpenX6X00, without taking the card out:
from the radio's own screen, or from a computer over SSH. Any release Xiegu has published, up or down, and
OpenX6X00's own base.

The X6100's base is written by the same writer, another way into the same kind of bootloader, from a computer over
SSH only: [The X6100](#the-x6100) below.

| Piece | Where | Does |
|---|---|---|
| **Settings > Info > Base firmware** | the radio's screen ([dialog_base_update.c](../../src/dialog_base_update.c)) | the releases, Get, Check, Flash, with everything shown as it happens |
| **x6x00-base-fetch** | [rootfs/usr/sbin](../../rootfs/usr/sbin/x6x00-base-fetch), on the radio and here | fetches a release: Xiegu's from xiegu.eu as a stream, keeping only the base file, OpenX6X00's own from GitHub; the check |
| **x6x00-base-flash** | [base_flash.c](base_flash.c), on the radio | writes the base the way Xiegu's own app 1.0.8 does, step for step |
| **S99basecheck** | [rootfs/etc/init.d](../../rootfs/etc/init.d/S99basecheck) | once a day, online, on an X6200: is there a newer base on xiegu.eu or GitHub? Says so, never more |
| **base_releases.txt** | [rootfs/usr/share/x6100](../../rootfs/usr/share/x6100/base_releases.txt) | the releases known: version, file, size, SHA-256, Xiegu's zip and its address |
| **image_base.py** | [here](image_base.py), run by [local-build.sh](../../buildroot/local-build.sh) | puts OpenX6X00's own newest listed base file in the X6200's card image |
| fetch.sh, build.sh, flash.sh, install.sh | here | the same from a computer |

## The releases

OpenX6X00's own X6200 base and all of Xiegu's X6200 base files, as
[base_releases.txt](../../rootfs/usr/share/x6100/base_releases.txt) has them. Files are told apart by their SHA-256,
never by name or date (the date is the one in Xiegu's own file name):

| Base | File | Bytes | Where | |
|---|---|---|---|---|
| **1.2.4-rfg10** | x6200_bb_fw_1.2.4-rfg10.xgf | 692224 | [Guru-RF/X6200-Baseband](https://github.com/Guru-RF/X6200-Baseband/releases), v1.2.4-rfg10 | OpenX6X00's current base, gdyuldin's x6200_bb_fw as RF.Guru builds it |
| 1.2.4-rfg9 | x6200_bb_fw_1.2.4-rfg9.xgf | 692064 | the same, v1.2.4-rfg9 | OpenX6X00's previous release |
| 1.2.4-rfg3 | x6200_bb_fw_1.2.4-rfg3.xgf | 690208 | the same, v1.2.4-rfg3 | |
| 1.2.4-rfg1 | x6200_bb_fw_1.2.4-rfg1.xgf | 690272 | the same, v1.2.4-rfg1 | |
| 1.2.4-rfg0 | x6200_bb_fw_1.2.4-rfg0.xgf | 680176 | the same, v1.2.4-rfg0 | OpenX6X00's own |
| **1.0.8** | x6200_mcu_20260820141208.xgf | 524288 | xiegu.eu, `x6200udimg-260820001.zip` | fixes the S-meter stuck at -255 dBm (S1, -121.0 on screen), the CW keyer's speed; CW macros back |
| 1.0.7 | x6200_mcu_20260116092100.xgf | 401024 | not on xiegu.eu: the factory build, on the test X6200's internal memory | a later 1.0.7 build than xiegu.eu's: what the test X6200 came with (below) |
| 1.0.7 | x6200_mcu_20250916150221.xgf | 524288 | xiegu.eu, `x6200 FW 1.0.7 (251012).zip` | |
| 1.0.6 | x6200_mcu_20250111134652.xgf | 524288 | xiegu.eu, `Xiegu X6200 update V1.0.6 (240115).zip` | |
| 1.0.3 | x6200_mcu_20240924203603.xgf | 524288 | xiegu.eu, `X6200_UD_Image_1.0.3.zip` | |

**OpenX6X00's own base** is checked as Xiegu's files are, by its size and SHA-256. It comes from the releases of
[Guru-RF/X6200-Baseband](https://github.com/Guru-RF/X6200-Baseband/releases) and from nowhere else, read through
GitHub's public API, with no account and no key:

- **What counts as a release**: a published one, no draft or pre-release, whose tag is `v` and a version of ours
  (`1.2.4-rfg3`: gdyuldin's version with RF.Guru's number), with `x6200_bb_fw_VERSION.xgf` and `SHA256SUMS`.
- **One in the list** is kept only when its size and SHA-256 are the list's.
- **One newer than the list** is found by Check. Get keeps it only when its SHA-256 is the one in the `SHA256SUMS` of
  the same release, and then writes its line into `ours.txt` beside it, which the screen, flash.sh and the writer
  (`--list FILE`) read after the list. Once an image's list has that release, the list's line is the one that counts.
- **For the next image**, its line goes into both lists by hand, base_releases.txt and `known[]` in
  [base_flash.c](base_flash.c), newest first (`fetch.sh --discover` prints it), and its version into `BASE_OURS_VER` in
  [base_ours.h](../../src/base_ours.h): on an X6200 whose base is older, Xiegu's or ours, the GUI's start says so, and
  its Flash now opens the screen with that release chosen, or with Xiegu's 1.0.8 on a base
  [older than that](#two-rules-before-a-write). A later base gets no notice. The tests compare the three.
- **A file named as ours that is none of these is refused**, by the screen and by the writer, `--unknown-ok` or not:
  another build, a damaged copy, or gdyuldin's own releases of x6200_bb_fw, which are not listed, looked for or offered.
  A test build of the base goes under another name (`test_NAME.xgf`), as an unknown file.
- **In the X6200's card image**: [local-build.sh](../../buildroot/local-build.sh) runs `image_base.py`, which takes the
  newest line of ours in base_releases.txt, downloads exactly that file, checks it, and puts it in
  `/usr/share/x6100/base` of the image; the build stops when it can't. The base's release has to be on GitHub before
  its line is in the list. Settings > Info > Base firmware copies the file to `/mnt/base_update` when it opens, as it
  does with the files of Xiegu's own system. The file is in no git repository of ours, and not in the update bundle: a
  radio updated in place gets it with Get.

**Two 1.0.7 builds.** Xiegu published 1.0.7 once, in October 2025, with a base file built on 16 September 2025. Our
X6200 left the factory in January 2026 with a later build of the same version, which Xiegu never put on its site:

- **It came from the radio, not from a backup.** A base's firmware cannot be read back (its bootloader only takes a
  file in, and the processor is read-protected), so nothing was backed up before the first write. The file is the one
  Xiegu's own system keeps for its UPGRADE screen, `/usr/firmware/x6200_mcu_20260116092100.xgf` on the radio's
  internal memory (`/dev/mmcblk2p2`).
- **Xiegu built that system on 16 January 2026.** The base file is dated 09:18 China time that morning (its name
  says 09:21), the system's last files 10:02; the only newer file there is the 1.0.8 we copied in on 13 November 2026
  ([install.sh](install.sh)). No update on xiegu.eu carries that system, so it came with the radio.
- **The base ran that build.** Before any write, on 7 November 2026, the base reported `fw version: 1.0.7`, `fw date:
  Jan 15 2026,16:35:01`: not xiegu.eu's September 2025 build. Written back in the downgrade below, the base reports the
  same date again. Without a readout, that is as close a match as can be had: same version, same build date.
- **What differs between the two is not known.** The files are encrypted and Xiegu wrote no release note for the later
  one. It is 401,024 bytes; every base file on xiegu.eu is padded to 524,288.

Another X6200 may carry another factory build. The radio's screen copies whatever is in `/usr/firmware` to
`/mnt/base_update` and names it by its SHA-256, or as UNKNOWN when the list does not have it.

Xiegu's files are Xiegu's: they are fetched from Xiegu's own site and nothing of them is in this repository or in the
card images.

## Two rules before a write

X6200s went dark while OpenX6X00's own base was written to them, and did not start again
([#775](https://github.com/Guru-RF/OpenX6X00/issues/775)). The one that left a log ran Xiegu's 1.0.7 and was on its
battery alone. The cause is not known. A write to an X6200 now starts from neither
([base_gate.h](../../src/base_gate.h)); [an X6100](#the-x6100) has neither rule:

1. **Xiegu's 1.0.8 first.** An X6200 whose base is older than 1.0.8 takes Xiegu's 1.0.8 and no other file: none of
   OpenX6X00's own, no other release of Xiegu's, none of your own. Once its base runs 1.0.8 or newer, it takes every file
   it took before, older releases too. A base whose version can't be read counts as an older one.
2. **13.0 V or more at the DC input.** No write starts under that, 1.0.8's included: not at 12.9 V, not on the battery
   alone (`ext 0.0 V`), and not when the base sends no reading.

The writer holds both, and no option gets past them, so the screen and a computer over SSH meet the same refusal: exit
1, with nothing sent to the base, not even the question for its bootloader. The notice at the GUI's start and the screen
say it sooner, and offer an older base 1.0.8 and nothing else.

- **The version** is the one the base reports over I2C just before the write.
- **The supply** is the base's own measurement, and only its application has it: in the packets it sends on the serial
  port some 20 times a second, whoever reads them. The writer reads the port for a second before it asks for the
  bootloader (up to three seconds when nothing comes), checks each packet's CRC-32 and goes by the lowest reading. It
  knows the packets of 552 bytes and of 2088 (bases before 1.0.7), as they are or framed as gdyuldin's base sends them.
  The form of 2088 is from the history of Aether's library, not yet tried on a radio.
- **Recover is the one exception.** After a write that failed past the erase no application runs, so there is no
  reading and no version. Only such a base is written without a reading: leave the 13.8 V supply connected. Its version
  is then the one it ran when that write began (`/var/run/x6x00-base-ran`, gone with a power-off); when that is not
  known either, 1.0.8 is the one file it takes.
- **After that first second** nothing measures the supply any more: one that fails during the write is not seen.

## From the radio: Settings > Info > Base firmware

Settings > Info > Base firmware > Open... (an X6200 only). Its window takes the screen; Close goes back.

- **The list**: each release, HERE when its file is in `/mnt/base_update` (whatever it is called: its SHA-256 says
  which it is; the card image's own file and those on Xiegu's own system's `/usr/firmware` are copied there first), ON
  XIEGU.EU or ON GITHUB when it can be fetched, `<- NOW` on the one the base runs. OpenX6X00's own base says
  `OpenX6X00`. Any other `.xgf` there is listed as UNKNOWN (one of your own), and a release that the last check found
  and the list does not have as new. A file named as OpenX6X00's own (`x6200_bb_fw*`) that is none of its releases is
  REFUSED. The MFK chooses.
- **Get** fetches the chosen release. One of Xiegu's from xiegu.eu: its update zip streamed, the base file taken out as
  it goes by (the zip's card image, its FAT partition, rootfs.tar, `./usr/firmware/*.xgf`), nothing else kept: about
  two thirds of the 370 MB come down and none of it is stored, so a radio has room for it. Checked against the list;
  4½ minutes on the test X6200's WiFi (255 MB at 0.9 MB/s). One of OpenX6X00's own from GitHub: the 0.7 MB `.xgf`
  itself. A file with another sum is not kept, and the window says so with both sums.
- **Check** reads xiegu.eu's downloads page and OpenX6X00's releases on GitHub now, as the daily check does, whether the
  daily check is on or off. When one of the two does not answer, its last word stays and the other is read all the same.
- **Flash** shows what it is about to do (versions, Xiegu's power conditions and the radio's own supply now), then
  **FLASH NOW** writes it. An unknown file asks once more first (**UNKNOWN: OK?**). The GUI stays up: it lends the
  base to the writer (it stops reading the base's port and sends it nothing, as Xiegu's own app pauses its own
  reading of the port) and shows, as they come: the writer's lines, every kernel message, and the base's serial port
  once a second.
- **On a base older than 1.0.8** the list has one row, Xiegu's 1.0.8, and the window says that it has to be written
  first. **Under 13.0 V** Flash and FLASH NOW write nothing and say what the supply reads; the top line shows it, once a
  second. Both are [the rules above](#two-rules-before-a-write).
- **After the write**: "the base's firmware is running" once its stream comes back (9 to 12 kB/s on ttyS1, ten
  seconds after the transfer), and, about three minutes later, "the base stopped its stream: it is switching the radio
  off". **Then switch the radio on again**: it runs the new base. Everything also goes to `/mnt/base_update.log`,
  flushed to the card every second, and the window shows its end when opened after the power-on.
- **The version on the boot logo** (BASEBAND, both radios) is what the base last reported, kept in
  `/var/lib/x6100/base_version` ([base_seen.h](../../src/base_seen.h)): the GUI keeps it at each start; the writer
  removes it before it writes, and keeps the new one when the base reports it after the write. Without it the logo says
  "not known".

### The daily check

**Off by default:** the radio asks xiegu.eu and GitHub nothing until its owner turns it on, in Settings > Info >
**Daily base check** (`base_daily_check` in `/mnt/params.db`, kept with the other settings). Get and Check work the
same either way.

[S99basecheck](../../rootfs/etc/init.d/S99basecheck) runs `x6x00-base-fetch daily` on an X6200 5 to 35 minutes after
the start (a random wait: radios do not all ask at once). While the setting is off (or `params.db` cannot be read) it
stops there with exit 3, nothing sent, and asks the setting again ten minutes later; so a switch turned on takes effect
within ten minutes, without a restart. On, it is `x6x00-base-fetch check`, then every 24 hours, or every hour while
there is no network. It reads xiegu.eu's X6200 downloads (nothing of the X6100's) and OpenX6X00's own base releases on
GitHub, and compares them with the list and with the base's version (the GUI writes it to `/tmp/x6x00-base-version`),
into `/mnt/base_update/check.json`. One of Xiegu's is newer when it comes after the base's version. One of ours is newer
when it comes after the base's own, or, on a base of Xiegu's, after the newest in the list. A newer release is said on
the screen once ("Base firmware 1.0.9 is out: Settings > Info > Base firmware"), and Settings > Info shows it next to
Base firmware. It never downloads a base file and never writes the base. On an X6100 it does nothing.

## From a computer

```bash
tools/base_update/fetch.sh
```

```bash
tools/base_update/build.sh
```

```bash
tools/base_update/flash.sh root@<radio> --check
```

```bash
tools/base_update/flash.sh root@<radio> --flash
```

1. **fetch.sh** does what Get does, into `build/base_update`: `fetch.sh` the latest of Xiegu's, `fetch.sh ours` the
   latest of OpenX6X00's own, `fetch.sh 1.0.6` or `1.2.4-rfg3` one release, `fetch.sh all` every one on xiegu.eu and
   GitHub, `fetch.sh --discover` whatever the two have that the list does not, `fetch.sh --url URL` or `--zip FILE` an
   update zip of Xiegu's by its address or one here. No zip is kept. It needs Python 3 and nothing else (no 7-Zip).
2. **build.sh** builds the writer for the radio, statically linked, with any ARM hard-float Linux cross compiler
   (`arm-linux-gnueabihf-gcc`, or another prefix in `CROSS_COMPILE`). The image builds it as `x6x00-base-flash`.
3. **flash.sh --check** reads only, and never asks the base for its bootloader: the file, what holds the base's
   serial port and I2C bus (the GUI, while it runs), the base's version over I2C, and whether that base takes the file.
   It does not read the supply: a write to an X6200 does that itself. flash.sh stops when the writer on this computer
   was built before [the two rules](#two-rules-before-a-write), or when they still held for an X6100: build it again.
4. **flash.sh --flash** says what it is about to do and asks for `FLASH` to be typed (`--yes` does not ask). On the
   radio, apart from the SSH session ([run_on_radio.sh](run_on_radio.sh), under `setsid`): the GUI stopped, the lock
   `/etc/init.d/S95gui start` takes held (a GUI start waits), the write, the GUI started again; flash.sh follows the
   log. `--to VERSION` writes another release (`--to 1.2.4-rfg3`: OpenX6X00's own), its file found in
   `build/base_update` by its SHA-256 (the newest build when a version has two); `--file FILE.xgf` a file of your own;
   `--recover` again after a write that failed after the erase. On an X6200's base older than 1.0.8 only 1.0.8 goes on,
   which is what it writes when nothing else is asked for.
5. The base then switches the radio off a few minutes later: switch it on again; `--check` shows the new version.

**install.sh** is the other way, with Xiegu's own system: it puts the 1.0.8 file in `/usr/firmware` on the internal
memory, where Xiegu's MENU > SYSTEM > UPGRADE lists it (switch off, card out, switch on, UPGRADE, card back in).

**Power.** As Xiegu asks for its own update: a 13.8 V supply of 3 A or more and the battery out, for the whole write.
Do not switch the radio off while it writes. On an X6200 the writer does not start under 13.0 V
([above](#two-rules-before-a-write)). The three writes of 13 November 2026 below were on an 11.8 V external supply with
the battery in and charging: each went through, and each would be refused now.

**If it fails.** The writer says where, in Xiegu's own words, and its exit status says what to do:

| Exit | Meaning | Then |
|---|---|---|
| 0 | written | switch the radio on again after it switches itself off |
| 1 | refused: nothing was sent to the base (not a file it writes, something else holds the port, no base on I2C; on an X6200 also a file its base does not take yet, or the supply under 13.0 V) | what it says |
| 2 | the bootloader did not answer its handshake: nothing erased | switch the radio off and on |
| 3 | failed at or after the erase: the base has no firmware now | **Recover** on the screen, or `flash.sh --recover`; do not switch off |

The bootloader is in the processor's first sectors, which the erase does not touch, so it should take the file
again. That is how Xiegu's design reads; no write here has needed it yet.

**A log that just ends.** The writer logs every 64th packet and waits 10 s for each answer. A base that stops answering
therefore leaves an error and exit 3, the screen still on and **Recover** on it. A log that ends without an error means
that Linux lost its power during the write. The base's processor switches Linux's supply, so a restart of that processor
does it. So do a supply that fails and a radio switched off, and the log cannot tell which. The bootloader then starts
what was written so far, unchecked, and the radio stays dark. What its owner can do is in
[the manual](../../docs/MANUAL.md#the-radio-stays-dark-after-a-base-write), what is known about the cause
[below](#radios-that-went-dark-issue-775).

## Your own files, and a new release

- **A file of your own**: put it in `/mnt/base_update` on the radio, or `build/base_update` on the computer, as
  `NAME.xgf`. It is offered as UNKNOWN when the list does not have its SHA-256, and written only after one more
  confirmation (`--unknown-ok` from the computer). The writer takes it only if it passes what can be checked of an
  encrypted file: a multiple of 16 bytes, 16 KiB to 896 KiB on the X6200 (the application area above its 128 KiB
  bootloader; OpenX6X00's own 1.2.4-rfg3 is 690208 bytes) or 512 KiB on the X6100, and not a plain ARM image
  (one starting with a stack pointer and a reset vector would be decrypted into garbage by the bootloader). Its name
  must not start with `x6200_bb_fw`: that is OpenX6X00's own, and refused when it is none of its releases.
- **A new release from Xiegu**: Check (or the daily check, when it is on) finds it on xiegu.eu's downloads page and
  the screen lists it as new;
  Get (or `fetch.sh --discover`) fetches it, keeps it as unverified (`NAME.xgf.json`, with the version from Xiegu's
  release note) and prints its line for `base_releases.txt`. Added to the list and to `known[]` in
  [base_flash.c](base_flash.c) (the test suite checks the two agree), it is a known release like the others.

## Each radio its own base, and its own files

Xiegu encrypts the X6100's, the G90's and the X6200's base files with the same key, so nothing in an encrypted file
says which radio it is for, and the X6100's base is written another way altogether (its Morse key line held low while
the base is reset). Every step keeps the radios apart:

- **The writer knows the radio from its device tree.** Before it opens the base's port or bus, x6x00-base-flash reads
  `/proc/device-tree/compatible`: `xiegu,x6200` is written the X6200's way, `xiegu,x6100` the X6100's, anything else
  is refused with not one byte sent. The writer is in both radios' images; the fetcher, the list of releases, the
  screen, the daily check and the hooks that lend the base are the X6200's only.
- **Only that radio's files are written.** A file is known by its SHA-256 in the writer's `known[]`, each entry for
  one radio, never by its name: an X6200 file is refused on an X6100 and the other way round (tested: the `x6100` and
  `x6100-x6200dt` scenarios below). Any other file needs `--unknown-ok` and a second confirmation, and a file named
  for another radio (X6100, G90, G106, X5105 on an X6200; X6200, G90, G106, X5105 on an X6100) is refused even then.
- **A test build only when asked.** RF.Guru's X6100 test build (`V1.1.9 ... tx1a2-test`) is in `known[]` marked as a
  test: refused without `--test-ok`, and flash.sh asks for `TEST` to be typed.
- **Only the X6200's releases are fetched.** The fetcher and the daily check read only xiegu.eu's links titled
  "X6200 Firmware Upgrade", and take only `./usr/firmware/*.xgf` from those zips; on GitHub only
  `x6200_bb_fw_VERSION.xgf` of Guru-RF/X6200-Baseband, the X6200's own base.
- **Only an X6200 offers it.** The screen is built for the X6200 only (`BOARD_X6200`), and the daily check runs only
  where the device tree says `xiegu,x6200`.

## How it works

Xiegu's app 1.0.8 (`/usr/app_qt/x6200_ui_v100` in its update) was disassembled to see what its UPGRADE screen does:
`UiFwUpgrade::upgradeFirmware` reads the file whole and hands it to a worker thread, `XMWorker::slot_start`, with the
base's serial port, which its main loop stops reading meanwhile (`BaseComm::pause`). The writer does the same, with
the same timeouts, the same messages and the same error handling:

1. **The port** (`uart_create`, `BaseComm::start`): `/dev/ttyS1`, raw 8N1 at 1152000 baud, `VMIN` and `VTIME` 0 so
   every read returns at once, opened blocking without a controlling terminal, both queues flushed.
2. **The bootloader asked for**: a `c` on the port and host command `0x800a` over I2C, both again every 100 turns of
   a loop that sleeps 1 ms and reads up to 10240 bytes each turn. The host command is one write to the base at
   address `0x72` on `/dev/i2c-0`: register `0xfffe` high byte first, the command low byte first, `FF FE 0A 80`
   (`BaseCommIIC::iicWrite`; the same bytes as `x6200_control_host_cmd` in Aether's library). A one-byte read of `Y`
   or `y` counts; more than 10 end the loop. So do 10000 empty reads (`[ERR] Wait IAP respond timeout`) or 10000
   others (`[ERR] Clear rx buffer timeout`), and Xiegu's app goes on all the same: only the next step decides. The
   X6200 uses no GPIO for this (the X6100's updater pulls the Morse key line low and resets the base).
3. **The handshakes** (`send_cmd`): `c` for `y` (`[ERR] IAP failed, connect timeout`: nothing erased yet), then `r`,
   the erase, for `g` (`[ERR] IAP failed, can't erase flash`), then `p`, program, for `g` (`[ERR] IAP failed, can't
   start xmodem`). Each byte written, then up to 5000 one-byte reads 1 ms apart for the answer, written again up to 10
   more times (`[ERR] no respond to cmd %c, retry %d`).
4. **The file** (`Xmodem::sendFile`), as it is: XMODEM-1K with a CRC. The bootloader decrypts the `.xgf` itself, so
   no key is needed, here or anywhere. A 2-byte read whose second byte is `C` within 10 s, then 1024-byte packets
   (STX, the packet number from 1, its complement, the data with the last block padded with `0xFF`, CRC-16/XMODEM high
   byte first), each answered within 10 s by one byte: ACK the next, CAN, NAK or anything else the end; no retries.
   Then EOT, answered by ACK (`1k xmodem send finished.`).
5. **The end**: Xiegu's app ends every way the same and neither resets the base nor sends it a command.

On the radio's screen the GUI keeps running meanwhile: `radio_base_hold()` ([radio.c](../../src/radio.c)) parks the
radio thread out of its read of the port, and `hw_base_hold()` ([hw_x6200.c](../../src/hw/x6200/hw_x6200.c)) keeps
every write off the base (the library's own entry, the register block, the power-off, the reset and key lines, but
not the reset of LOCK held for five seconds) until
the radio is switched off. The writer runs with `--held-by` the GUI's process, whose open port and bus it then lets
be; anything else holding them is refused.

## How it was checked

- **[test/run.sh](test/run.sh)**, on a Mac or a Linux PC, in about two minutes, without the network, and on GitHub
  for every change to the updater ([base_update.yml](../../.github/workflows/base_update.yml), with a stand-in for the
  base files):
  - unit tests: SHA-256 against FIPS 180-2's vectors; the packet's CRC against CRC-16/XMODEM's check value and against
    Xiegu's own CRC routine (rewritten from its disassembly) on 2000 random packets; the packet's frame; the writer's
    `known[]` against `base_releases.txt`; Xiegu's files taken, any other refused; a file named as OpenX6X00's own
    taken only when its size and SHA-256 are one of its releases', gdyuldin's v1.2.4 and a damaged copy refused, with
    `--unknown-ok` too;
  - the writer itself, its port on a pseudo-terminal, against a simulated base in each of these:

    | Scenario | The simulated base | The writer |
    |---|---|---|
    | ok | streams, then answers as the bootloader | the file whole, byte for byte; exit 0 (also with 1.0.7's 392 packets) |
    | silent | says nothing until the writer has given up waiting | `[ERR] Wait IAP respond timeout`, goes on as Xiegu's app does; exit 0 |
    | stream | keeps streaming until the writer has given up | `[ERR] Clear rx buffer timeout`, goes on; exit 0 |
    | dead | never answers | `[ERR] IAP failed, connect timeout`; exit 2 |
    | noerase | never answers the erase | `[ERR] IAP failed, can't erase flash`; exit 3 |
    | nostart | never sends the `C` | `1k xmodem timeout.`; exit 3 |
    | nak, can, garbage | NAK at packet 100, CAN at 50, an `X` at 10 | `1k xmodem bad packet`, `… transfer canceled.`, `… error, = 88`; exit 3 |
    | eot | no ACK for the EOT | `1k xmodem error, = 0 (after EOT)`; exit 3 |
    | hang | says nothing from packet 449 on | `1k xmodem error, = 0 (packet 449 of 676)` after 10 s; exit 3 |
    | cut | restarts at packet 500 and takes Linux's power: the writer killed | the log ends with packet 448's line, no error, as in #775 |
    | x6100 | an X6200 file on an X6100's device tree | `refused: nothing was sent to the base`; exit 1 |
    | ours, newer | OpenX6X00's own 1.2.4-rfg3; a release only `ours.txt` has (`--list`) | the file whole; exit 0 |
    | notours | `x6200_bb_fw_1.2.4-rfg9.xgf`, which is no release, with `--unknown-ok` | `refused: nothing was sent to the base`; exit 1 |

    and against a simulated X6100 base ([test/sim6100.py](test/sim6100.py)), its key and reset lines a log, which
    streams as its application until the key line is low while the reset is let go, then greets as its bootloader:

    | Scenario | The simulated X6100 base | The writer |
    |---|---|---|
    | ok, zeros | answers as the bootloader (zeros: 0 bytes before its answers) | the file whole; the lines in order: key low, reset pulse, key up; exit 0 |
    | dry | answers | `--dry-run`: no erase, no packet; the application started again (key up, reset pulse); exit 0 |
    | nogreet | never greets | `[ERR] Wait IAP respond timeout`, the application started again; exit 2 |
    | noerase, noprog, nostart | no answer to `r`, to `p`, no `C` | each its error; exit 3 |
    | nak, eot | NAK at packet 100, no ACK for the EOT | `1k xmodem bad packet`, `1k xmodem error, = 0 (after EOT)`; exit 3 |
    | x6200dt | an X6100 file on an X6200's device tree | `refused: nothing was sent to the base`, no line touched; exit 1 |
    | low, battery, nosupply | its packets say 12.9 V, 0.0 V; it sends none | the file whole: [the two rules](#two-rules-before-a-write) are the X6200's; exit 0 |
    | old | its base is older than 1.0.8, and its packets say 0.0 V | the file whole; exit 0 |
    | recover | no application: nothing on I2C, no packets | `--recover`: the file whole; exit 0 |
    | check | its packets say 0.0 V | `--check`: nothing sent, no line touched, the supply not mentioned; exit 0 |

  - [the two rules](#two-rules-before-a-write), through the writer against X6200 bases that say which version they run
    and what their supply reads ([test/gate.py](test/gate.py)). Refused is exit 1 and not one byte to the base:

    | The base runs | Its supply reads | Written | Refused |
    |---|---|---|---|
    | 1.0.7, 1.0.6 | 13.8 V | 1.0.8 | OpenX6X00's own, Xiegu's 1.0.7, an unknown file |
    | no version read | 13.8 V | | OpenX6X00's own |
    | 1.0.8, 1.2.4-rfg1 | 13.8 V, 13.0 V | OpenX6X00's own, 1.0.7 | |
    | 1.0.7, 1.0.8 | 12.9 V, 0.0 V, a dip to 12.9 V, nothing | | 1.0.8 and OpenX6X00's own alike |
    | nothing (`--recover`) | nothing | what the firmware it ran before takes; 1.0.8 when that is not known | any other |

    and flash.sh stops when the writer was built before the rules, or when they still held for an X6100. The notice and
    the screen's list have theirs in
    [tools/x6200_ext_page](../x6200_ext_page/base_notice_test.c): what each version is offered, and which rows of the
    list it may have written;

  - the fetcher on small update zips made as Xiegu's are ([test/synth.py](test/synth.py): a zip written as a stream,
    an MBR, a FAT16 boot partition, a Linux one, a FAT16 one with rootfs.tar), through Python's zlib and through libz
    as on the radio (whose Python has no zlib module): Xiegu's 1.0.8 file out and checked, an unknown one out whole,
    unverified, with its line for the list;
  - OpenX6X00's own releases on GitHub ([test/ours.py](test/ours.py)), its answers a fixture: which releases Check
    takes and which it leaves (a draft, a pre-release, one without its `SHA256SUMS`), one site down, both down; Get by
    the list's sum and by the release's own, and nothing kept of a damaged, short, too long or redirected download;
  - the card image's base file ([test/image.py](test/image.py)), on a small checkout and buildroot tree: the newest
    listed release of ours and no other `x6200_bb_fw` file, or the build stops. local-build.sh's own lines are run;
  - the daily check's switch (`x6x00-base-fetch daily`, the network a closed port): no `params.db`, no
    `base_daily_check` row and 0 all stop with exit 3 and ask nobody anything; 1 goes on to ask both sites.
- **run_on_radio.sh on the radio** with a stand-in that sends nothing: the GUI stopped, nothing left holding the port
  or the bus, the lock held, the GUI started again.
- **Fetching on the radio**: 1.0.8 from xiegu.eu, the file out and checked after 255 of the zip's 371 MB, in 272 s;
  68 MB of memory in use. On the Mac, from the zip: 0.9 s.

### Three real writes, 13 November 2026

An X6200 on its 11.8 V external supply with its battery in, charging (89 to 90 %):

| | 1.0.7 -> 1.0.8 (flash.sh) | 1.0.8 -> 1.0.7 (flash.sh, the downgrade) | 1.0.7 -> 1.0.8 (the radio's screen) |
|---|---|---|---|
| file | xiegu.eu's 1.0.8 | **the factory 1.0.7** (x6200_mcu_20260116092100.xgf, Jan 2026, 392 packets) | xiegu.eu's 1.0.8 |
| bootloader answers | 4.6 s | 4.6 s | 4.6 s |
| erase (`r` sent twice: it takes more than 5 s, as in Xiegu's app) | 6.7 s | 6.8 s | 6.8 s |
| transfer done, EOT acknowledged | 32.4 s | 27.9 s | 32.4 s |
| new firmware streaming on ttyS1 | (not watched) | yes | 10 s after the transfer |
| radio switches itself off | a few minutes after | about 4 minutes after | 3 min 10 s after its stream began |
| after the power-on | base 1.0.8, Aug 19 2026 | base 1.0.7, Jan 15 2026 | base 1.0.8, Aug 19 2026 |

- **A downgrade works**: 1.0.8's bootloader takes an older file as readily as a newer one, with the same steps and
  the same times.
- **The power-off is the base's own**: nothing on Linux sends it (no command to the base, no kernel message; the GUI
  writes its log to the card when it switches the radio off itself, and there was none). The new firmware starts
  (its stream on the serial port), but its I2C to Linux stays locked (`mv64xxx: I2C bus locked`) and it never gets
  the start-up Linux sends it over I2C; about three minutes on it stops its stream and cuts the power. Switched on
  again, it starts normally.
- **The calibration stays**: the base's calibration block came through every write, its PA bias the radio's own
  (3226/3958) each time.

### Radios that went dark: issue 775

Three X6200s went dark during a base write from the screen, and stayed dark. **The cause is not shown.** One of them
left a log ([#775](https://github.com/Guru-RF/OpenX6X00/issues/775#issuecomment-8284288873), v0.3.19, 1.0.7 to
1.2.4-rfg10, on the battery alone: `ext 0.0 V`):

- **First try**: the log ends 0.3 s after the start, when the bootloader had been asked for. Nothing was erased:
  switched on again, the base still ran 1.0.7.
- **Second try**: the handshake, the erase (6.9 s) and the packets went as on the bench, 41 ms each. The last line is
  packet 448 of 676 at 29.9 s, with no error after it. Packet 512 was due at 32.5 s, and the log goes to the card once
  a second, so the power went between 29.9 s and about 33.5 s.

Writes of more than 512 packets, by the base they started from. Xiegu's own files have 512 at most, OpenX6X00's 665 to
676:

| From | Radios | Result |
|---|---|---|
| 1.0.7 | two: #775, [X6200-Baseband#11](https://github.com/Guru-RF/X6200-Baseband/issues/11) | both dark |
| 1.0.8 | the bench X6200 (664 packets); four owners who say so (#569, #47, X6200-Baseband#19, and x6200_bb_fw#4 four times); seven more who last reported 1.0.8, one of them at the second try (#47) | all written |
| 1.2.4 builds | the bench X6200, seven logged writes (668 to 678 packets) | all written |
| not reported, nor which file | the other radio in #775 | dark |

One more owner reported 1.0.7 in November and 1.2.4-rfg10 in January (#772); the steps between are not known.

What was checked and does not explain it:

- **The writer**: a base that stops answering gives an error (`hang`). This log takes Linux gone from one moment to
  the next (`cut`).
- **A limit of 512 packets left in the flash**: the erase takes the same 6.4 to 6.9 s from 1.0.7, 1.0.8 and our own
  base, so the bootloader clears the same area each time, and that area takes 678 packets.
- **The bootloader's version alone**: `Jan 11 2025 12:46:45` is on a dark radio and on two that took such files.
- **The GUI**, which keeps running meanwhile: a crash or restart of it leaves the base alone, and none of its timers
  resets the base or switches the radio off. One key does: LOCK held for five seconds resets the base, during a write
  too. No owner mentions it.

What fits, and is not shown:

- **1.0.7's hand-over to the bootloader.** The bootloader starts the processor's watchdog, which restarts it 32.8 s
  after it was last fed. If nothing feeds it after 1.0.7 hands over, a write ends at about 33 s. A file of 512 packets
  is through at 32.4 s, one of OpenX6X00's needs 39 s. From 1.0.8 and from our own base those 39 s pass, so there it
  is fed.
- **The supply**: this write ran on the battery alone.

A check that erases nothing: with 1.0.7 on the base, ask for the bootloader, then send nothing for 40 s. A radio that
goes dark at about 33 s shows the first of the two, and starts again with its base untouched. Until the cause is
known, the manual says to write 1.0.8 first from 1.0.7.

## The X6100

From a computer over SSH, with a file of your own: Xiegu's X6100 base files come in Xiegu's X6100 updates, and none
is fetched here. The X6100 has no Base firmware screen and no daily check.

```bash
tools/base_update/flash.sh root@<x6100> --check --file X6100_BBFW_V1.1.8_240915003.xgf
```

```bash
tools/base_update/flash.sh root@<x6100> --dry-run --file X6100_BBFW_V1.1.8_240915003.xgf
```

```bash
tools/base_update/flash.sh root@<x6100> --flash --file X6100_BBFW_V1.1.8_240915003.xgf
```

- **The files known**: Xiegu's V1.1.8 (`X6100_BBFW_V1.1.8_240915003.xgf`, 391584 bytes, `8516de0b...`) and V1.1.9
  (`X6100_BBFW_V1.1.9_251127001.xgf`, 392048 bytes, `87a3e96e...`), and RF.Guru's test build
  ([X6100-Baseband v0.1.0-alpha.2](https://github.com/Guru-RF/X6100-Baseband/releases/tag/v0.1.0-alpha.2),
  `--test-ok`). Any other with `--unknown-ok`, as on the X6200.
- **--dry-run** first: the base asked for its bootloader and, once it answers, its application started again. Nothing
  is erased or written: it shows the way in works on this radio.
- **The way in** is the one of Xiegu's own X6100 updater and of Franco Venturi's
  [x6100-base-experiments](https://github.com/fventuri/x6100-base-experiments) flasher (LGPL-2.1-or-later), which wrote
  the bench X6100's base first on 24 October 2026: the Morse key line (GPIO 203 on `/dev/gpiochip1`, the bootloader's
  strap) held low while the base's reset line (204) is pulsed for 100 ms; the port at 1500000 baud; the bootloader's
  greeting `A`; the key line let go; `r` (the erase, up to 60 s) and `p`, each answered by any byte but 0; then
  XMODEM-1K as on the X6200 (steps 4 and 5 above). The X6200's `c` handshake and I2C host command are not used.
- **After the write** the bootloader starts the new firmware by itself: it answered on I2C 4 s after the transfer.
  For about a minute its version text (I2C register 0) then mostly read without its first three bytes
  (`1.8 Sep 15 2024,...`), and empty once; the writer says so, and the GUI reads it again at its start
  ([hw_x6100.c](../../src/hw/x6100/hw_x6100.c), `hw_control_init`), which it did not before: after the first write
  it took the test base for no known base until a restart. The radio does not switch itself off, unlike the X6200.
- **Power** as Xiegu asks: a 13.8 V supply of 3 A or more, the battery out, the radio not switched off while it
  writes. The two writes below were on a 13.6 V supply with the battery in. The writer does not check any of it:
  [the two rules](#two-rules-before-a-write) are the X6200's. gdyuldin's patched base r13 reports its external supply
  as 0 V, and is written over like any other. That has not been done on a radio with this writer yet: the bench radio
  went back from r13 to V1.1.8 with Franco Venturi's own flasher.
- `--recover` takes the same way in; after a failed X6100 write it has not been needed yet.

### Two real writes, 15 November 2026

The bench X6100, OpenX6X00 running, from a computer over SSH:

| | V1.1.8 -> alpha.2 (the test build) | alpha.2 -> V1.1.8 |
|---|---|---|
| bootloader greets | 1.0 s | 1.0 s |
| erase answered (`g`) | 7.1 s | 7.2 s |
| transfer done, EOT acknowledged | 396 packets, 6.9 s | 383 packets, 6.8 s |
| the base answers on I2C | not the same version twice in 60 s (each state not logged then) | 4 s after the transfer |
| the GUI's version | after a restart (the fix above came after) | on its third read |
| the calibration block (I2C 0xF000, 816 bytes) | the same | the same, and the same as on 24 October |

## Files

| File | |
|---|---|
| [base_flash.c](base_flash.c) | the writer: `--check FILE`, `--flash FILE --yes [--recover \| --dry-run] [--held-by PID] [--unknown-ok] [--test-ok] [--list FILE]`, `--identify FILE` |
| [base_gate.h](../../src/base_gate.h) | the two rules before an X6200's base is written, for the writer, the screen and the start's notice |
| [build.sh](build.sh) | the writer for the radio, static |
| [fetch.sh](fetch.sh) | releases from xiegu.eu and GitHub into build/base_update, by x6x00-base-fetch |
| [image_base.py](image_base.py) | OpenX6X00's own newest listed base file into the X6200's card image, or the build stops |
| [flash.sh](flash.sh) | from a computer: `--check`, `--flash`, `--recover`, `--dry-run` (X6100), `--to VERSION`, `--file FILE`, `--test-ok` |
| [run_on_radio.sh](run_on_radio.sh) | on the radio, apart from the SSH session: GUI off, lock, write, GUI on |
| [install.sh](install.sh) | the 1.0.8 file to `/usr/firmware` on the internal memory, for Xiegu's own UPGRADE screen |
| [test/](test) | run.sh, the unit tests (units.c), the simulated bases (sim.py, sim6100.py) and their packets (packets.py), the two rules (gate.py), the synthetic update zips (synth.py), our releases on GitHub (ours.py), the card image's base file (image.py) |
