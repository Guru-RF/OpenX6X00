# U-Boot patches (the X6200's boot loader)

Applied by `buildroot/local-build.sh` to U-Boot 2023.01, the version the X6200's buildroot tree builds. The X6100
builds U-Boot 2026.07 and gets none of this.

- `0001`: the SPL changes the processor's PLL gated, with M = 1, and waits for its lock, for the X6200s that stay
  dark with the card in (issue #47).

## Why

Some X6200s do not start from the card: the SPL prints `DRAM: 1024 MiB` and stops before `Trying to boot from MMC1`.
U-Boot 2023.01's `clock_set_pll1()` writes new factors to the running PLL in one write, waits `sdelay(200)` and
moves the processor back onto the PLL without a look at its lock bit; for 1008 MHz it uses M = 2. Linux needed
two fixes for this PLL on this processor (`790d929b5406`, `372fa10172a2`), and Allwinner's own A33 boot code
keeps M at 1 and waits for the lock. `0001` makes the SPL do the same:

1. write the new factors with the PLL gated, then ungate it;
2. wait for the lock bit, then about as long again;
3. keep M at 1 (1008 MHz is N=21, K=2, M=1);
4. wait about 1 to 3 ms after the switch back onto the PLL.

Why U-Boot's sequence fails on some radios and not on others is not known.

## Tested

Three radios that stayed dark start with it: two Hardware V1.0.1 (one dark on every start, one now and then) and one
Hardware V1.0.0 (dark on every start). Not tested on a radio that starts without it. The test builds and the
results are in pull request #450 and issue #47.

To check a build: the tree's `build/build/uboot-2023.01/.applied_patches_list` names the patch.
