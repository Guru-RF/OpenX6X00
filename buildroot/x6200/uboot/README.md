# U-Boot patches (the X6200's boot loader)

Applied by `buildroot/local-build.sh` to U-Boot 2023.01, the version the X6200's buildroot tree builds: copied to
the tree's `br2_external/board/X6200/patches/uboot/`, where buildroot looks for them (the defconfig's
`BR2_GLOBAL_PATCH_DIR`). The X6100 builds U-Boot 2026.07 and gets none of this.

- `0001`: the SPL changes the processor's PLL gated, with M = 1, and waits for its lock and again after the switch,
  for the X6200s that stay dark with the card in (issue #47). Explained below.
- `0002`: the SPL stops when that lock does not come, with the processor on the 24 MHz oscillator. `0001` alone goes on
  without it. Not tested on a radio. Explained in "When the lock does not come".

## Why an X6200 stayed dark with the card in

**Symptom.** Some X6200s do not start from an OpenX6X00 card: LEDs on, screen black, then off (#47), some on every
start and some only now and then. With the card out the same radios start Xiegu's firmware. The serial logs in #47
end after the SPL's `DRAM: 1024 MiB`, before `Trying to boot from MMC1`.

**Cause on the one radio this was tested on: how the SPL changes the processor's PLL.** The SPL sets the PLL (PLL1,
`PLL_CPUX`) with `clock_set_pll1()` twice: to 408 MHz from `clock_init_safe()` at its very start (the first call
below), and to 1008 MHz from `sunxi_board_init()` after the DRAM set-up (the second call). U-Boot 2023.01 moves the
processor to the 24 MHz oscillator, writes the new factors to the running PLL in one write, waits `sdelay(200)` and
moves the processor back without a look at the PLL's lock bit. For 1008 MHz it writes N=21, K=4, M=2.

That radio (Hardware V1.0.1, FPGA V1.0.0, base V1.0.8) was dark on every start with v0.3.13, v0.3.14 and test-47-b.
On it:

- The first call decides it. Two builds leave out the step to 1008 MHz and differ only in how the 408 MHz change at
  the start of the SPL is done: U-Boot's way is dark (E2), this patch's way starts (P5).
- The SPL does not stop at that change. Backlight markers in the unchanged SPL show it past the DRAM set-up and past
  the second call, and stopped before `spl_boot_device()`: the stretch where the serial logs end.
- It is not the DRAM values, and not the PLL's factors alone: a build with all four register values found to differ
  from Xiegu's own SPL (U-Boot 2017.11) set as Xiegu has them is dark (XA).

**Why this change.** It makes the SPL do what Linux and Allwinner's own boot code do with this PLL:

- Linux had hangs at changes of this PLL on this processor, and got two fixes. `790d929b5406` ("clk: sunxi-ng: fix
  PLL_CPUX adjusting on A33": "the PLL is temporarily driven too high, and the system hangs") moves the processor to
  24 MHz during a change, as U-Boot does. `372fa10172a2` ("clk: sunxi-ng: a33: gate then ungate PLL CPU clk after
  rate change") gates and ungates the PLL after a change and waits for its lock, which U-Boot does not.
- Allwinner's A33 boot code (BPI-SINOVOIP/BPI-M2M-bsp, `u-boot-sunxi/arch/arm/cpu/armv7/sun8iw5/spl/clock_spl.c` and
  `sun8iw5/clock.c`) writes this PLL with M = 1 only (1008 MHz is N=21, K=2, M=1 in its table) and waits for the
  lock bit before the processor goes back onto it. Its SPL then waits 1 ms.
- `sdelay(200)` is some tens of microseconds (estimated from the SPL's code); the A33's manual gives the lock bit
  255 microseconds by default.

`0001` therefore:

1. waits a little after the switch to 24 MHz;
2. writes the new factors with the PLL gated, then ungates it;
3. waits for the lock bit (100000 reads at most), then about as long again;
4. keeps M at 1: 1008 MHz is N=21, K=2, M=1 (408 MHz was N=17, K=1, M=1 already);
5. waits about 1 to 3 ms after the switch back onto the PLL.

Why U-Boot's sequence fails on some radios and not on others is not known. Linux's authors had no measurement of
the PLL either ("We lack any hard evidence", the cover letter of the series with `372fa10172a2`).

## Proof

One radio, one sitting (2026-12-05/06), one 64 GB card, on the external supply. Each boot loader was built from the
buildroot tree at `aa1c7a5` with buildroot's GCC 12.3.0, the `cpu-supply` line `local-build.sh` adds, and one change
in the SPL. Unchanged (E0), it is the v0.3.14 card's boot loader apart from 70 bytes of build time stamps and the
checksums over them. Every SPL was compared with E0's function by function at instruction level: only the intended
functions differ. Each card is the v0.3.14 image with the boot loader alone replaced (bytes 8192 to 564327).

Single changes to U-Boot 2023.01's SPL:

| Build | Change to the SPL | Result |
|---|---|---|
| E0 | none (control) | dark |
| E2 | no second call, the processor stays at 408 MHz | dark |
| K3 | PLL factors of U-Boot 2017.11 (N=28, K=3, M=2) | dark |
| D1 | about 2 ms wait after the second call | dark |
| L1 | wait for the PLL's lock bit before the processor goes back onto it | dark |
| XD | the three DRAM values of U-Boot 2017.11 (384 MHz, DRAMTMG8 0x08, rank 1 first) | dark, 0 of 2 |
| XA | XD and K3 together | dark, 0 of 2 |

`0001` (F1) and its parts, each on both calls:

| Build | Change to the SPL | Result |
|---|---|---|
| **F1** | **`0001`: PLL gated during the change with a lock wait, M = 1, wait after the switch** | **starts, 3 of 3** |
| **FM0** | **F1 and a backlight marker** | **starts, 2 of 2** |
| G1 | only the gated change with the lock wait | dark, 0 of 2 |
| N1 | only M = 1 (1008 MHz as N=21, K=2, M=1) | dark, 0 of 2 |
| D2 | only the wait after every switch onto the PLL | dark, 0 of 2 |
| F2 | F1 without the wait after the switch | dark, 0 of 2 |
| F3 | F1 with U-Boot's factors (N=21, K=4, M=2) | dark, 0 of 2 |
| ND | F1 without the gating and the lock wait | dark, 0 of 2 |

F1 with one thing taken away on one call:

| Build | What is taken away from F1 | Result |
|---|---|---|
| P1 | first call: PLL changed U-Boot's way (one write, `sdelay(200)`) | dark, 0 of 2 |
| P2 | first call: no wait after the switch | dark, 0 of 2 |
| P3 | second call: PLL changed U-Boot's way (M = 1 kept) | dark, 0 of 2 |
| P4 | second call: no wait after the switch | dark, 0 of 2 |
| **P5** | **the whole second call: F1's first call, the processor left at 408 MHz** | **starts, at least 15 of 15** |

Where no count is given (E0, E2, K3, D1, L1) the starts were not counted. P5 was about 5 of 5 in the sitting; its card
stayed in use afterwards, on the supply and on the battery, and has not stayed dark once. With F1, FM0 and P5 the
radio comes up into OpenX6X00 and works as far as it was used.

Where the unchanged SPL stops, by a backlight marker (no serial console; 2 starts each, none started the radio):

| Build | Marker | Backlight |
|---|---|---|
| M0 | before the DRAM set-up | on |
| M1 | after the DRAM set-up returned | on |
| M2 | after `clock_set_pll1()` for 1008 MHz returned | on |
| M3 | in `spl_boot_device()` | never on |

## When the lock does not come

`0001` looks at the lock bit 100000 times at most. When it has not come by then, `0001` alone goes on as if it had: the
processor goes onto a PLL that has not said it is stable, and the start carries on without a word. With `0002` the
start ends there:

- The processor stays on the 24 MHz oscillator, which it is moved to before the PLL is touched, and the SPL stops
  (`hang()`, as when it finds no memory). It does not go on at 24 MHz: the DRAM set-up and the rest of the boot were
  never tried at that speed.
- The radio stays dark, as in #47, and starts Xiegu's firmware with the card out. The SPL has not touched the card or
  the internal memory by then. On a serial console, `PLL1: no lock` after `DRAM: 1024 MiB` is the second call. On the
  first call there is no console yet: nothing comes at all, not even the `U-Boot SPL` line.
- A start whose lock comes is as with `0001` alone: the same register writes, waits and factors, in the same order.
- 100000 looks take 14 ms or more (7 instructions each, at best two a clock, at 24 MHz), over 50 times the lock time
  below. A stop means that the bit did not come, not that it came late.

What the lock bit is worth, by the A33's manual (release 1.1): it says that "the PLL has been stable", and it comes a
fixed time after the PLL is switched on or changed, 255 microseconds by default (`PLL_STABLE_TIME_REG1`). That reads as
a timer: the manual does not say that the PLL is measured. Nor does it say when the bit goes back to 0, so on the second
call the first look may still see the bit of the 408 MHz setting. `sdelay(4000)` is then all the PLL is sure to get
before the processor goes onto it: 167 microseconds if a turn of its loop takes one clock. `0002` changes nothing about
either.

`tools/spl_pll1` runs U-Boot's own function with these patches on a PC, with the lock early, late, with the last look
and never. It fails without `0002`.

## Checking a build

In the buildroot tree, `build/build/uboot-2023.01/.applied_patches_list` names
`0001-sunxi-clock-sun6i-gated-PLL1-change-with-lock-wait.patch` and
`0002-sunxi-clock-sun6i-stop-when-PLL1-does-not-lock.patch` when the boot loader was built with them.
`local-build.sh` builds U-Boot again in a tree whose U-Boot was built before the last of them came. It goes by that
patch's name: after one of them was edited or taken out, run `make uboot-dirclean` in the tree's `build/` first, or the
boot loader keeps the old one.

## Limits

- **One radio**, Hardware V1.0.1, one sitting, 2 to 5 starts per build. It never starts with U-Boot's sequence, so
  each run is a clear yes or no, but 5 of 5 is a small count.
- **`0002` was NOT on any radio.** Whether the starts with F1, FM0 and P5 saw the lock bit is not known: without it they
  would have gone on after 100000 looks. On a radio whose PLL never shows the bit, `0001` alone may start and `0002`
  stays dark. On a running radio, `devmem 0x01c20000 32` shows it: `0x9...` with the bit, `0x8...` without.
- **`0001` itself NOT tested on the battery.** Every start of F1 and FM0 was on the external supply. P5, which has
  its first clock change and leaves out the second, starts on the battery too.
- **NOT tested on a Hardware V1.0.0 radio.** Most of the dark radios in #47 are V1.0.0 (four of five when they were
  counted on 5 November). Nothing here shows that they stay dark for the same reason.
- **NOT tested on a radio that stays dark only now and then**, as one in #47 does.
- **NOT tested on a radio that starts without it.** No build with this patch has run on such an X6200, so that it
  does no harm there is not shown. It adds a few milliseconds to a start.
- **The X6100 is not touched**, and nothing was tried on one: its U-Boot is 2026.07, built without these patches.
- Not explained: Xiegu's own SPL changes the PLL U-Boot's way (with N=28, K=3, M=2) and starts that radio from its
  internal memory every time, while a card build with Xiegu's factors and DRAM values (XA) is dark. Something not
  compared still differs, such as the timing between the steps or the boot source. The PLL change is where this
  radio can be made to start; the root may lie elsewhere.
- A dark result cannot tell "did not help" from "broke something else", though each build is one small step from
  one that starts.
- The boot loader is in the card image: an update bundle does not bring it.
