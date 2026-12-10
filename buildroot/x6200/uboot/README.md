# U-Boot patches (the X6200's boot loader)

Applied by `buildroot/local-build.sh` to U-Boot 2023.01, the version the X6200's buildroot tree builds. The X6100
builds U-Boot 2026.07 and gets none of this.

- `0001`: the SPL changes the processor's PLL gated, with M = 1, and waits for its lock, for the X6200s that stay
  dark with the card in (issue #47).
- `0002`: if all 100000 reads miss the lock bit, keep the CPU on the 24 MHz oscillator and stop the SPL.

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

Three radios that stayed dark reportedly started with `0001`: two Hardware V1.0.1 (one dark on every start, one now and then) and one
Hardware V1.0.0 (dark on every start). Not tested on a radio that starts without it. The test builds and the
results are in pull request #450 and issue #47.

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
