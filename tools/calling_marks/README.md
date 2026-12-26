# Regional calling marks

**Calling marks** in Settings > Display > Main screen or the web Display page follows the active band plan. Both X6200 and X6100 default to off. A saved `call_marks` value is respected on either model.

The labels show frequencies in MHz. They replace DX tags on the waterfall and pause DX tuning snap while visible. Turn the switch off to return to the saved **Cluster spots** preference. Alerts and the cluster side column stay independent. These labels are display references only. They do not change transmit limits or indicate permission to transmit.

The display uses the resolved plan, including changes made by Auto while the dial is still. Each visible frequency gets one tick. Where activities coincide, the label combines them. The 20 FT8 and FT4 dial references come from the stock `digital_modes` rows in `sql/params.sql`. Editing the digital memories leaves these labels unchanged.

| Plan | Labels | Examples and selection |
| --- | ---: | --- |
| Region 1 | 49 | Original list, including 7.090 SSB QRP and 51.510 FM CALL |
| Region 2 | 54 | Includes 1.812 CW QRP, 7.285 SSB QRP and a combined 14.285 SSB QRP/AM label |
| Region 3 | 55 | Includes 3.690 SSB QRP/DV, 7.095 DX PHONE and 21.295 DX PHONE |
| US presets | 58 candidates | The active class and location filter the US list before display |

QRP indicates low power, QRS slow Morse, DV digital voice and IMAGE an image activity centre. The Region 3 QRP labels leave the mode unspecified where the source does. The list omits beacon and emergency centres. Region 3 lists 18.160 MHz for both digital voice and emergency traffic, so it is omitted. No 30 m SSB calling label is inferred from national exceptions.

The US lists use Region 2 references with ARRL-specific entries. For example, 14.285 SSB QRP and 14.286 AM CALL have separate ticks. The US presets also include 7.171 SSTV, 50.125 SSB CALL, 50.620 PACKET and 52.525 FM SIMPLEX. US presets use the selected class and location. Phone and image marks use ALL segments, CW uses CW or ALL, and digital modes normally use DIG or ALL. The display suppresses beacon and out-of-class segments.

Two FT4 dials fall in segments that the waterfall labels CW. The 21.140 MHz label appears for General, Advanced and Extra. The 28.180 MHz label appears for all four classes. The exceptions affect the overlay alone. The plan colours, tuning logic and transmit limits stay unchanged.

| US preset | Standard 40 m window | With the extra 40 m phone window |
| --- | ---: | ---: |
| Extra | 56 | 57 |
| Advanced | 55 | 56 |
| General | 53 | 54 |
| Technician | 17 | 17 |

## References

* [IARU Region 1 HF plan](https://www.iaru-r1.org/wp-content/uploads/2021/06/hf_r1_bandplan.pdf) and [VHF handbook v10.02](https://www.iaru-r1.org/wp-content/uploads/2024/11/VHF_Handbook_V10_02.pdf), section 7.2.
* [IARU Region 2 plan](https://www.iaru.org/wp-content/uploads/2020/10/IARU-Region-2-Band-plan.pdf), September 2020, pages 5–11.
* [IARU Region 3 plan](https://www.iaru-r3.org/wp-content/uploads/2025/01/R3-004-Band-Plans-IARU-Region-3.pdf), R3–004 Rev. 2, November 2024, pages 5–13.
* [ARRL band plan](https://www.arrl.org/band-plan), 40 m, 20 m and 6 m.
* [US frequency allocations by class](https://www.arrl.org/frequency-allocations), [47 CFR § 97.305](https://www.ecfr.gov/current/title-47/section-97.305) and [§ 97.307](https://www.ecfr.gov/current/title-47/section-97.307).

## Custom markers

**Custom markers** starts on with an empty list. Personal labels are independent of calling marks and DX spots. Turn on **Hold VOL to mark** in Settings > Display > Main screen to use the optional shortcut. On the receiving main screen, a 400 ms VOL hold opens a name popup over the dial. **OK** saves a yellow marker for that frequency and region. **Cancel** leaves the list unchanged.

At the exact frequency of a saved marker, the popup offers **Edit**, **Delete** and **Cancel**, even when markers are hidden or the list is full. In **Edit**, open the frequency keypad and type or turn the main dial. Each click changes the displayed number by the tuning step shown above it. **OK** accepts the field and **Save** applies the draft. The region, colour and receiver frequency stay unchanged. **Delete** requires confirmation. Both operations check for a change of region or a concurrent web edit before writing. See the [manual](../../docs/MANUAL.md#waterfall).

The web configurator's **Frequencies > Markers** page lists the resolved plan’s built-in references in frequency order. Search by MHz, Hz or label. The read-only list uses the waterfall’s filter even when the overlay is hidden or a personal label takes priority.

The editor defaults to the current region. It includes shared entries and keeps other regions’ rows out of the editor. A plan change refreshes the list on the open page. Switch back to resume an unsaved draft or use **Reload** to discard it.

Import can append or replace the shown rows from a UTF-8 CSV of up to 8 KiB. Check the preview and choose **Save changes**. Export reads saved personal markers across all regions. Built-in marks use no personal slots and stay out of CSV.

```csv
frequency_hz,name,region,colour
14300000,Maritime Net,All,Yellow
7090000,Local net,1,Blue
```

- Use whole Hz, a printable name of 1–24 UTF-8 bytes, region `All`, `1`, `2` or `3`, and Yellow, Green, Orange, Pink, Blue or White. Omit surrounding spaces and avoid `=`, `+`, `-` or `@` at the start of a name.
- The 32 entries can share a frequency in disjoint regions. US presets follow Region 2 for personal labels. Built-in calling marks keep their class filters.
- The server checks the original visible rows, merges the edit with the other regions and sends the full snapshots to the GUI. The GUI checks the region and original list again before updating `marker_list_v1` through the settings queue. Reload after a conflict.
- Personal labels take priority at the same Hz and leave 24 slots available for calling marks or DX spots. Crowded labels can appear as ticks. Only visible DX reports can attract the tuning dial. Light themes use darker variants of the saved colours.

## Host tests

Run both suites with `make -C tools/calling_marks test`. They include checks for interrupted VOL holds, Outdoor contrast and DX snap with a full personal list.

Run `python3 -IBS tools/calling_marks/check_custom.py` for both board profiles. It needs C11 and C++20 compilers, pkg-config, SQLite and GLib development files. The test uses a temporary settings database and separate processes to verify dial selection, edits, conflict handling and persistence. It also checks CSV handling and request limits. Run with `SANITIZE=undefined` for undefined behaviour checks.

Run `python3 -IBS tools/calling_marks/check_marks.py` from the source root. The test compiles the renderer with the actual plan tables and a simulated display. It checks all seven selections, both US location variants, stationary plan changes, label geometry, edges, DX fallback, tuning snap and birdie ticks. The test needs Python 3, a C11 compiler and pthreads. Set `SANITIZE=undefined` for additional checks.
