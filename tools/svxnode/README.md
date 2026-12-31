# SvxLink repeater host test

    make -C tools/svxnode test

It builds and runs everything in about 20 seconds. It needs GCC, Make, Python 3, the `openssl` command, and the
development files of OpenSSL and Opus (Debian: `libssl-dev libopus-dev`). It uses no radio, no sound device and no
network but 127.0.0.1.

One test by name: `cd tools/svxnode && python3 test.py simplex`. A test that fails leaves its folder, with the radio's
log and settings, and prints where it is.

The thread sanitizer: `make -C tools/svxnode clean`, then `make -C tools/svxnode test SAN=-fsanitize=thread`.

## What runs

- **The radio** (`host.c`): the GUI's own `node.c`, `node_rules.c`, `node_conf.c`, `voice_net.c`, `voice_link.c` and
  the files they use, on a radio of the test's making. The key, the receiver, the codec, the clock's timers and the
  settings are the test's. It says when the transmitter is keyed and writes down what the codec plays.
- **The node** (`x6100-svxnode`): the program the radio runs, started by `node.c` as on the radio.
- **The reflector** (`reflector.py`): a stand-in on 127.0.0.1. It sends the messages a real one sent, and notes
  every packet it gets.
- **The recordings** (`recorded/`): what SvxLink's own `svxreflector` and nodes sent each other in a closed lab
  network, versions 24.02 (a password) and 26.05.2 (a certificate), and what our node and 26.05.2 did (a password). The
  password in them, `lab-secret-1`, was made up for the lab.

`build/unit` holds the node's messages and its cipher against the 26.05.2 recording, byte for byte, and gives it the
same messages cut short and damaged.

## What `test.py` checks

| Test | What it holds |
|---|---|
| `transmit` | The recorded over of the reflector goes on the air. What the receiver hears goes nowhere |
| `receive` | The recorded over of a receiver goes to the reflector. Nothing keys the transmitter: not a carrier, not an over from the reflector, not an ID |
| `simplex` | Both, in turn. The radio's own transmission does not go back to the reflector |
| `off` | With every setting filled in: no connection, no packet, no key. Switched off while it runs: at once |
| `bands` | No mode starts outside 10 m, 8 m, 6 m and 4 m, or on 4 m without a transverter, and it says why |
| `leaves` | Tuned off those bands in the middle of a transmission: unkeyed, off, and it says why |
| `asks` | A setting that is missing is asked for by name. The settings' file is for root alone |
| `operator` | The operator's PTT, by the key or CAT, ends the transmission |
| `limit`, `ident`, `stopped`, `lost` | The time limit, the CW ID, the SWR protection, a lost connection |
| `login`, `password` | The login with a password, as the real reflector took it. A wrong one. Audio from anyone but the reflector is not transmitted |
| `old` | A reflector without encryption gets no login, with a password or without |
| `certificate` | The login with a certificate |
| `other_ca` | A reflector whose CA the operator has not confirmed gets nothing from the node, nor does one that shows another CA later |

The levels, the timing of the real base and a real antenna are not in it. Those need a radio.
