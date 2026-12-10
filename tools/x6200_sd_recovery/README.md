# X6200: a card with Xiegu's boot loader, made on your PC (issue #47)

Optional, and for the X6200 only. Some X6200s stay dark with the OpenX6X00 card in (the manual's
[An X6200 stays dark with the card in](../../docs/MANUAL.md#an-x6200-stays-dark-with-the-card-in)). Try the
official card image first, on a spare card. If the radio still stays dark, `x6200_sd_recovery.py` makes a copy of
the official X6200 card image with Xiegu's own boot loader in it, on your PC, from files you download yourself.

It is not the default fix and not an OpenX6X00 release image. OpenX6X00 publishes this script and these
instructions, never Xiegu's boot loader and never an image made with it.

What differs from the official image is only the boot loader area, the first megabyte before the first partition:
bytes [8 KiB, 455325) come from Xiegu's X6200 1.0.8 update (its SPL and U-Boot 2017.11), followed by zeros up to
1 MiB. The first 8 KiB (including the partition table) and every partition match the official image byte for byte.

## What you need

- A PC with Python 3.8 or later. Nothing to install. On Windows, install Python from python.org and type `py`
  where the steps say `python3`.
- From one OpenX6X00 release page, v0.3.15 or later: `SHA256SUMS` and `OpenX6X00-x6200-v<version>-sdcard.img.zip`.
  Do not unzip the zip.
- The script: `OpenX6X00-x6200-sd-recovery-v<version>.py` on the same release page (from the release after v0.3.15), or
  `tools/x6200_sd_recovery/x6200_sd_recovery.py` from the release's tag.
- Xiegu's X6200 1.0.8 update, build 260820001: `x6200udimg-260820001.zip` from xiegu.eu, or the dealer's V1.0.8
  zip, which holds the same file. Unzip `sdcard.img` from it (856686592 bytes, SHA-256 `a968d278…5d0bc3f`). The
  script takes this file and no other. Do not write it to a card, and do not run Xiegu's updater.
- A spare microSD card (branded, 8-32 GB). Keep your working card as it is.

## Steps

1. Put the files in one folder on the PC's own disk (not on a USB stick or a memory card) and open a terminal there.
2. Run (one line):

   ```
   python3 OpenX6X00-x6200-sd-recovery-v<version>.py --sums SHA256SUMS --release-zip OpenX6X00-x6200-v<version>-sdcard.img.zip --xiegu-image sdcard.img
   ```

   It checks every file first, then writes `OpenX6X00-x6200-v<version>-sdcard-xiegu-1.0.8-loader.img` in that
   folder (`--out NAME` for another name; it never writes over a file) and prints the new image's SHA-256 last.
   For v0.3.15 that is `51d66f86a7b9a0782f16e9979811465d5104e97f88c0212b3a125830e3fecabc`, the image tested in
   issue #47. When it refuses a file, it says which and writes nothing: download that file again. Do not edit
   the script to make it take a file.
3. Write the new image to the spare card with [balenaEtcher](https://etcher.balena.io/), which checks what it
   wrote. This erases the spare card.
4. Put the card in and switch on as with the official card. In issue #47, please report the hardware and base
   versions, the power source, and how many cold starts came up and how many stayed dark, for this card and for
   the official card on the same radio and supply.

## Going back

- Power off and put your working card back. Nothing else was changed: the radio's internal memory, Xiegu's own
  system on it and the base firmware are as they were.
- Or write the official `OpenX6X00-x6200-v<version>-sdcard.img.zip` to the card again, as in the README's
  [Install](../../README.md#install): that brings back OpenX6X00's own boot loader.
- Updates from the radio (Settings > Info > Update) work on this card as on the official one. They never write
  the boot loader, so Xiegu's stays. When a release needs a new card image (the radio says so), make the card
  again with the script and that release's files, or go back to the official image.

## Do not

- Run Xiegu's updater or its UPGRADE menu, write Xiegu's `sdcard.img` to a card, or write anything to the radio's
  internal memory (eMMC) for this. Copying the boot loader from the radio's internal memory, as was done by hand in
  issue #47, is not needed.
- Share the image you made: no upload, no attachment to an issue or a post. It holds Xiegu's boot loader, and no
  licence comes with Xiegu's files that would let anyone pass it on. Its SHA-256 line says enough.
- Use it on an X6100. The script refuses X6100 files; issue #47 concerns the X6200.

## What the script checks, and what that proves

- The release zip is known by its SHA-256, which must be in `SHA256SUMS` under the X6200 card image's name; the
  zip's own file name does not matter. That proves the zip is the one `SHA256SUMS` lists, and no more: download both
  from the [release page](https://github.com/Guru-RF/OpenX6X00/releases). The script prints `SHA256SUMS`' own
  SHA-256, which GitHub shows next to that file on the release page.
- The zip holds one member named as the asset without `.zip`, not encrypted. It is unzipped block by block straight
  into the new file, never to the disk as itself, no further than its stated size, and its CRC-32 is checked.
- The model, four ways: the name in `SHA256SUMS`, the member's name, the board name in the release image's boot
  loader (`sun8i-r16-x6200`) and U-Boot's `fdtfile=sun8i-r16-x6200.dtb`. Never the file name alone.
- The layout: an MBR partition table, no GPT; every partition at 1 MiB or later, inside the image, none overlapping;
  partition 1 the bootable FAT partition the boot script is read from; the release's own boot loader whole (eGON
  checksum, U-Boot's CRCs) with nothing behind it below 1 MiB that would be lost.
- Xiegu's file: size and SHA-256 of the whole `sdcard.img` as fixed in the script, then its boot loader's own
  checks, its end (455325) and its SHA-256 (`ad980eb8…bb6220f`). Another version, Xiegu's X6100 image, the zip:
  refused. There is no option to take another file.
- The new file is written as a hidden `.partial` file beside it, read back and compared with what was written, and
  only then named, by a hard link, which never replaces an existing file. FAT and exFAT (USB sticks, memory cards)
  have no hard links: there the script refuses and says so; make the image on the PC's own disk (NTFS on Windows,
  APFS on a Mac, ext4, btrfs or xfs on Linux) and write it to the spare card from there. After a refusal or an error
  no file of that name is left. For v0.3.15 the result must be the image tested in issue #47,
  or the script stops.
- The script reads files and writes one. It opens no device, mounts nothing, downloads nothing, and never runs
  anything from Xiegu's files.

## Limits

- One affected X6200 started the v0.3.15 image 10 times out of 10 (issue #47). That is one radio; no other radio,
  affected or normal, has a result yet.
- Xiegu's U-Boot 2017.11 sets the board up before OpenX6X00's kernel: its console is 480x854, it looks for a
  `logo.bmp` the card does not have, it does not wait, and it uses its own default settings. Please report the
  screen, backlight, audio, WiFi, TX power and battery readings on such a card.
- Later releases: the script takes any X6200 card image a release's `SHA256SUMS` lists. Xiegu's boot loader starts
  OpenX6X00 by reading `boot.scr`, `zImage` and `sun8i-r16-x6200.dtb` from partition 1. A release that changes
  those is checked again before its notes point here.
- Xiegu 1.0.8 (260820001) only; other Xiegu versions have not been checked.

## Test (PC only)

`make -C tools/x6200_sd_recovery test`: offline, on small images the test makes, no Xiegu or release file needed
(the cases are listed in `test_x6200_sd_recovery.py`). On the real files (the v0.3.15 release, Xiegu 1.0.8, and
the X6100 and v0.3.14 files as wrong inputs) the script gives the image tested in issue #47 again, identical outside
[8 KiB, 1 MiB) to the release image and inside it to Xiegu's boot loader, followed by zeros.

## For maintainers: with each release

1. Before publishing, check the X6200 zip the way the script will:
   `python3 -I tools/x6200_sd_recovery/x6200_sd_recovery.py --check-release --sums SHA256SUMS --release-zip OpenX6X00-x6200-v<version>-sdcard.img.zip`
   It needs the zip's one member named `OpenX6X00-x6200-v<version>-sdcard.img` and the zip's line in `SHA256SUMS`.
2. From the tag's checkout, make the asset and add its line to `SHA256SUMS`:
   `python3 -I tools/x6200_sd_recovery/package.py --version v<version> --out-dir DIR >> DIR/SHA256SUMS`.
   The git blob it prints must equal `git rev-parse v<version>:tools/x6200_sd_recovery/x6200_sd_recovery.py`.
   The asset is the script byte for byte: text only, never any image or Xiegu bytes.
3. If the X6200's `boot.scr`, kernel format or device tree name changed since v0.3.15, check a made card on a
   radio before the notes point here.
4. Release notes, a short paragraph: "X6200 only, optional: an X6200 that still stays dark with the official card
   (issue #47) can try a card with Xiegu's 1.0.8 boot loader, made on a PC with
   `OpenX6X00-x6200-sd-recovery-v<version>.py` from your own download of Xiegu's update. Not the default fix; see
   tools/x6200_sd_recovery/README.md. We publish only the script, never such an image."
5. Never attach an image made with the script, or any file of Xiegu's, to a release, an issue or a CI run.
