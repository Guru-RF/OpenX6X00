# U-Boot patches (the X6200's boot loader)

Applied by `buildroot/local-build.sh` to U-Boot 2023.01, the version the X6200's buildroot tree builds. The X6100
builds U-Boot 2026.07 and gets none of this.

The card image has another SPL now (`../spl`). All three patches change code that only the SPL has, so they are still
in the U-Boot 2023.01 that buildroot builds, but not on the card any more.

- `0001`: the SPL changes the processor's PLL gated, with M = 1, and waits for its lock, for the X6200s that stay
  dark with the card in (issue #47).
- `0002`: if all 100000 reads miss the lock bit, keep the CPU on the 24 MHz oscillator and stop the SPL.
- `0003`: before the DRAM training the SPL reads the two byte lanes' control registers (DXnGCR0) back and writes one
  again that does not hold its value. That is what made one radio stay dark (below).

## Why

Some X6200s do not start from the card: the SPL prints `DRAM: 1024 MiB` and stops before `Trying to boot from MMC1`.
U-Boot 2023.01's `clock_set_pll1()` writes new factors to the running PLL in one write, waits `sdelay(200)` and
moves the processor back onto the PLL without a look at its lock bit; for 1008 MHz it uses M = 2. Linux needed
two fixes for this PLL on this processor (`790d929b5406`, `372fa10172a2`), and Allwinner's own A33 boot code
keeps M at 1 and waits for the lock. `0001` makes the SPL do the same:

1. write the new factors with the PLL gated, then ungate it;
2. poll for the lock bit up to 100000 times, then delay before switching;
3. keep M at 1 (1008 MHz is N=21, K=2, M=1);
4. run `sdelay(400000)` after the switch back onto the PLL. Its duration depends on the CPU clock.

Why U-Boot's sequence fails on some radios and not on others is not known.

## Tested

Three affected X6200s reportedly started with `0001` alone (#450, #47). Two had hardware V1.0.1 (one
consistently dark, one intermittent) and one had V1.0.0 (consistently dark). The public #450 contains only
`0001`. Friday's X6200 SD image needs both patches and the Buildroot staging correction.

The owner's normally booting X6200 started once from a v0.3.14 bench card carrying both patches. Readback
confirmed the card's SPL and SD root filesystem. There is no matched series for this pair. Four other affected
X6200s stayed dark with it, or usually did (v0.3.15 and v0.3.16, #47).

`0001` continues to the PLL after the last unsuccessful read. With `0002` the SPL stops on the oscillator at
that point. The first call (408 MHz) precedes console and DRAM setup and stops silently. The second (1008 MHz)
can print `PLL1: no lock`; both stops precede the SPL's MMC access. Booting onward at 24 MHz has not been validated.

The host regression in `tools/spl_pll1` and an ARM SPL instruction trace cover both calls, including a lock on the
last read. The two versions preserve programmed delay counts and successful register accesses. Their compiled
poll loops can take different instruction counts per unsuccessful read, so this does not establish identical
elapsed time on a radio. A set bit may be stale and cannot establish electrical stability. None of the three radio reports
tested `0002` or recorded the bit during the wait. An affected unit that starts with `0001` may stop with `0002`.

Buildroot records applied names in `build/build/uboot-2023.01/.applied_patches_list`. The local build also records
the overlay patch hashes there in `.openx6x00-patches` after patching succeeds. A missing or changed record causes
a clean U-Boot patch step. Use separate build trees for other branches; their build scripts may keep this overlay.

## 0003: what makes one radio stay dark

Found on one X6200 (hardware V1.0.1) with a console on its DEV port (#47). In a dark start one of the two DXnGCR0
writes under "Set ODT" in `mctl_channel_init()` is not taken as sent: the register reads `0x00001c70`, not
`0x7c000881`, and that byte lane is off. Training and size detection pass on the other lane, the SPL prints
`DRAM: 1024 MiB` and hangs at its first real use of DRAM. One more write of the value is taken, and the radio starts.

Whether a build is hit, and in which lane, follows from where `sunxi_dram_init()` sits in the SPL, modulo 32 bytes.
Of 31 builds run on that radio, the 4 with it at one position started and the 27 others stayed dark. `0001` moved
that code, and that is why this radio started with it: a build with the unpatched clock code at that position
started too, and builds with `0001`'s clock code at other positions stayed dark, v0.3.15 among them (4 of 4).

With `0003` that radio starts from the SPL of `0001` to `0003` together, as this folder builds it, 2 of 2. Without
`DEBUG` the check prints nothing. With `DEBUG` set in `dram_sun8i_a33.c` the same SPL started 2 of 2 and showed
lane 0's register at `0x00001c70` and one write putting it right, both times. v0.3.14's SPL with `0003` and `DEBUG`
started 2 of 2 and showed the same in lane 1.

Why the write is lost is not known. No other radio was tried. The SPL of 2017.11 that is on the card now has the same
two writes and no check; it starts that radio.
