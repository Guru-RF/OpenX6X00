# Host tests of 2G ALE

    make -C tools/ale -j3

builds and runs all of them on a PC with a C compiler, in about a quarter of a minute. No radio, no LVGL, nothing to
install. `make -C tools/ale run_link_test` runs one; `./link_test x` in this folder prints what every station sends and
is told.

| Test | What runs | What it shows |
| --- | --- | --- |
| `ale_test` | `src/ale.c`, `ale_modem.c`, `ale_lqa.c`, `ale_setup.c` | The tone order of known words. An individual call goes out as audio and comes back as the same two addresses, for addresses of 3 to 15 characters. Individual, net, all, wildcard and any calls told apart after a trip through noise. The stronger of two channels chosen, both ways round. The receiver in noise, off tune and with fading, two hours of noise without a false word, and the busy detector. The settings and the channel list from their files, bad lines among them, and HFLink's channels for each region. |
| `link_test` | the same with `src/ale_ear.c` and `ale_link.c`, up to four stations | Calls, answers, acknowledgments, links and their ends, with the time each transmission starts. Ten minutes of scanning, and forty calls and more of every kind, without one transmission. A closed station sends nothing. The operator's PTT ends a transmission within a step and nothing follows it. A channel in use is left for the next best one, and where nothing was measured the call begins on the channel the radio is on. |
| `tx_test` | `src/ale_link.c` on `src/ale_tx.c` | Off means no PTT, from the operator's key to `tx_player.c`, which is a stand-in here. The dial and the level are left as they are. |
| `paths` | the sources | Of the ALE files only `ale_tx.c` calls `tx_player.c`, and none keys the radio, sets its power or writes to the base. |

## Where the expected values come from

They are never taken from the code under test.

- The 49 tones of the words in `tone_order()` were worked out by a separate program written from the rules of
  MIL-STD-188-141D, Appendix A: the generator polynomial, the inverted check bits, the order of the bits, the table of
  tones.
- The Golay code word, the addresses cut into words, the orders of the channels and the slot times are the standard's own
  examples (A.5.2.2.2, A.5.2.4, figure A-27, A.5.5.4.1.4).
- The numbers of links to reach in noise are those of table A-II, the detection of a channel in use those of table A-I.
- The callsigns turned into addresses follow HFLink's published convention.

The receiver was also run on a recording of two real 2G ALE transmissions, taken off the air by somebody else. It is not
in the tree. All 56 words came in without a wrong bit, and the tones `ale_word_tones()` makes for them are the ones in the
recording.
