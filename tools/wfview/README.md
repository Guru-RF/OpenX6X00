# wfview host test

Run `make -C tools/wfview` with GCC, G++, Make and Python 3. It builds for
both board selections and runs a Python UDP client against the real server
on loopback ports 35121–35123. Use `make -C tools/wfview clean` before
changing `PORT` or `EXTRA` (for example `EXTRA=-fsanitize=address,undefined`).

The client exercises the switch and login, negotiation, CI-V, retransmission,
PTT and audio in both directions. It also plays hosts without the login: they
take the server's places and guess the password from many addresses, and the
owner still gets in. The server uses the production CAT handler,
amateur-band table and network audio player. The radio, settings, scheduler
and PulseAudio are stubs. The TCI test's capture source generates a 1 kHz
tone at the requested rate. Its playback file in a temporary directory
records the result of sending 16 kHz PCM16 mono. The test checks the tone,
sample count and modem keying, and fails on any microphone PTT call.

Run `make -C tools/wfview web` with Bottle installed for the configurator
page and API. Set `PYTHON` to the absolute path of a virtual environment's
Python if needed. The test uses a temporary configuration and no HTTP listener.

These tests use no radio or sound device. A desktop wfview session and
RF output remain to be checked on hardware.
