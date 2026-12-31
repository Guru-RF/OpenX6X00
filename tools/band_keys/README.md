# Main dial, BAND keys and groups

OpenX6X00 · X6200 and X6100

## Choose the stops

Under **Settings → General → Station**, turn on **Band keys follow current mode**.
The same switch is available under **Display** on the web. It starts off.
The main tuning dial has its own independent switch.

* In SSB, BAND up from 40 m visits 20 m, 17 m, 15 m, 12 m, 10 m and 6 m with the stock Region 1 list. The radio selects the destination's usual sideband, including USB on 60 m.
* In CW or CW-R the keys retain that exact mode. From 40 m the next stop is 30 m, then the CW part of 20 m.
* Other modes keep the ordinary band selection. Apps that own the keys keep them. At either end, or when no matching stop exists, the dial stays put.
* The radio remembers the dial when a successful mode-aware BAND step leaves a matching segment. Each band and VFO has separate SSB and CW memories. CW and CW-R share the frequency. Changed edges, disabled bands and the current plan take precedence over old memories.

For a shorter route, use **Frequencies → Bands** on the web. Edit the **Group** field of each wanted row to the same name, for example **Portable**, and leave **Active** checked. Use up to 16 ASCII letters, digits, spaces, underscores or hyphens, starting with a letter. Names are case-sensitive. Leave the field blank to ungroup a row.

Open **Band group** in Station on the radio. Reopen the page after editing names on the web.

| Choice | Eligible rows |
| --- | --- |
| Default (no filter) | All active rows the hardware can tune |
| None | Only active rows with a blank group |
| All | Active rows with any group name |
| Named group | Active rows with that exact name |

The mode switch further filters those rows. A renamed or empty group stays selected. If it has no active bands the radio can tune, a BAND press shows **No bands available. Check Band group**. Select the new name or **Default (no filter)**. To browse a group of broadcast or aviation rows, use the appropriate receive mode or turn off mode following.

Mode-aware BAND steps skip a destination saved with split on and no TX shift. Its two stored VFOs stay together. Ordinary band selection still recalls that pair.

## Tune with the main dial

Turn on **Main dial follows mode** under **Settings → General → Station** or on the web **Display** page. It starts off. There is no need to create a group or enable the BAND switch. Leave **Band group** on **Default (no filter)** to include every eligible band.

In SSB the main dial follows the selected plan's **ALL MODES / SSB** intervals. In CW and CW-R it follows CW intervals and retains the CW direction. Fast turns stop in the first eligible interval. At either end of the plan the dial stays put. Starting outside the built-in plan, for example on CB, 2 m through a transverter or a WR12 frequency, the dial tunes normally in both directions.

For USB the dial leaves room below the segment end for the TX filter's high edge. For LSB it leaves that room above the start. A base without an adjustable filter reserves at least 3 kHz. CW and CW-R leave a key tone on each side. The dial rounds inward at a guarded edge. If no tuning step fits, it uses the first usable Hz. An interval too narrow for the margin is skipped.

With the stock Region 1 rows and a 1 kHz step, moving up from 7.199 MHz LSB lands on 14.112 MHz USB. One step back returns to 7.199 MHz LSB. With a 3 kHz filter high edge, moving down from 18.120 MHz USB lands on 14.346 MHz USB. These stops are independent of BAND key memories. TX limits remain unchanged.

This takes precedence over **Mode from band plan** while following SSB or CW on the main dial. The dial skips inactive bands, rows outside the chosen group, and destinations with split enabled. An active split, apps, transmit, other modes, microphone keys, keyboard and remote commands retain ordinary behavior. Frequency lock stops tuning, and band, mode or A/B locks prevent automatic jumps. Turn off **Main dial follows mode** to restore ordinary dial tuning.

## First visits

The following are starting dials in MHz for the stock Region 1 plan. Most HF entries use the [IARU Region 1 HF QRP activity centres](https://www.iaru-r1.org/wp-content/uploads/2019/08/hf_r1_bandplan.pdf). The 160 m phone and 60 m values are listening examples. The [Region 1 VHF handbook](https://www.iaru-r1.org/wp-content/uploads/2024/11/VHF_Handbook_V10_02.pdf#page=36) covers 6 m. The presets provide no transmit authorization and never change the TX range controls.

| Band | CW / CW-R | SSB |
| --- | --- | --- |
| 160 m | 1.836 | 1.910 LSB |
| 80 m | 3.560 | 3.690 LSB |
| 60 m | 5.353 | 5.360 USB |
| 40 m | 7.030 | 7.090 LSB |
| 30 m | 10.116 | Skipped |
| 20 m | 14.060 | 14.285 USB |
| 17 m | 18.086 | 18.130 USB |
| 15 m | 21.060 | 21.285 USB |
| 12 m | 24.906 | 24.950 USB |
| 10 m | 28.060 | 28.360 USB |
| 6 m | 50.090 | 50.150 USB |

The built-in plan determines which frequencies are eligible. An extended row can add colour to the waterfall without adding a tuning stop. A dial saved in Region 2 at 52.525 MHz stays in memory when Region 1 is selected, but the next BAND visit uses the Region 1 preset.

If 3.690 MHz is outside the phone segment, the 80 m fallback is 3.860 MHz. This is a listening position chosen away from the emergency centre at 3.985 MHz in the [IARU Region 2 plan](https://www.iaru.org/wp-content/uploads/2020/10/IARU-Region-2-Band-plan.pdf#page=6). User memories still take precedence when eligible.
Alternate listening dials cover shorter CW segments and plans with a higher start for phone. A custom row needs a matching preset or a previously learned dial. In reverse split, a candidate that would push VFO A into a different band is skipped.

## Restore ordinary navigation

Select **Default (no filter)** and turn both **Band keys follow current mode** and **Main dial follows mode** off. This keeps tuned dials and saved groups. Group membership, the switches, selection and dial memories use the existing settings tables. No schema migration is needed. Startup hardware recovery bypasses both filters. The existing **Zoom and step per mode** and **Hand mic UP/DOWN** settings are independent.

## Offline regression tests

From the source root, run `make -C tools/band_keys test`. The runner needs Python 3.9 or later, Node.js 18 or later, C and C++20 compilers, pkg-config and SQLite 3.39 or later with its headers. Set `SANITIZE=undefined` to check undefined behavior. Each run uses temporary data.

The runner compiles the settings manager and database code for both board configurations. It exercises the production encoder, key handlers, group dropdown, plan tables and reload logic. LVGL events, radio state, spot input, integer alignment and editor fields use host stand-ins. The tests check all seven built-in plans in both directions at nine step sizes. Additional tests change regions while retaining edited and stock rows. Separate processes save, reload and restore settings. These tests do not build an ARM image, render the hardware display or access a radio.
