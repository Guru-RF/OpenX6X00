# To do

## SVXConnect: V2 reflectors and profiles, on a radio (#773)

Host tests only (tools/svx, tools/secrets, the PC build), the login against a stand-in made after a recording of SvxLink
24.02's reflector. No real reflector was used and nothing has run on a radio. Before the release:

- **An update from v0.3.19**, its reflector with a certificate: Connect logs in as before, nothing set again.
- **A V2 reflector**, FM Poland's or SQLink's or an SvxLink 24.02 of our own: Protocol V2 and its auth key on the web
  page, Connect. A talker is heard, an over with the PTT key is heard by another node, a second receiver hears nothing
  on the radio's frequency. With a wrong key: "Access denied", and with the right one saved the next Connect logs in.
- **Profile**, a V3 and a V2 one: over and back, connected and not. The one left is gone from its reflector's list of
  nodes. After a restart the radio has the last one chosen.
- **SVX>RF on with the V3 profile, a dummy load**, then over to the V2 one while somebody talks there: the radio does not
  key, the button says Not on V2. Back on the V3 one it keys again.
- **Disconnect with three talkgroups listed, one of them not heard yet**: the window stays. v0.3.19's GUI ends there.

## The v0.3.18 security fixes, on a radio: SvxLink's CA, wfview, JS8Spotter

Host tests only (tools/svxnode, tools/wfview, tools/js8_tcp, the PC build), and the node against SvxLink 26.05.2 and
24.02 in a closed lab network. Nothing has run on a radio. Before the release:

- **SvxLink repeater**, on Receive, with a reflector of SvxLink 25.05 or newer: Status asks for the CA, Show gives the
  SHA-256 that `sha256sum` gives on the reflector, Cancel leaves it off the reflector, "Yes, it is the same" logs it in,
  a restart of the radio asks nothing. Once with a password and once with a certificate.
- **wfview** itself logs in, tunes and plays the receiver. A wrong password six times, then the right one: no answer for
  a minute.
- **JS8Spotter** itself connects, and stays connected with another program connected from the same PC.

## Mic Shy on both radios (#723)

Host tests only. Before release, check the X6100 and X6200 on a dummy load
with a second receiver. Check for any keying or RF while opening Mic Shy,
holding and releasing the radio PTT, retrying, playing back and closing
with the key held. Check that the hand mic is audible and that VOX and
power return to their settings on exit. The hand mic's own PTT keys the
base directly. Its behaviour needs a separate dummy-load test and the
window must keep warning against using it.

## X6100: NFM without the rattle in its middle, and its squelch, on a radio (#734, #727)

On Xiegu's base 1.1.9 the LO is kept 12.5 kHz under the dial in NFM, by the base's IF shift (src/cfg/fm_shift.h,
`SettingsManager::fm_look`): the receiver's own 0 Hz was in the middle of the FM channel. On every base of Xiegu's for
the X6100 the GUI mutes FM at SQL's level, from its S-meter (src/fm_squelch.h, `radio_fm_squelch`). Host tests:
tools/cursor_tune (the shift, on the real settings), tools/radio_wr12 (`make fm`, what radio.c sends), tools/hw_x6100
(the base's registers), tools/scope_span (no reading of a TX for the squelch); the PC build with
`HOST_STUB_IF_SHIFT=1`. Nothing has run on a radio. That the base leaves FM open is from #727 and from Xiegu's app,
which has no register for an FM squelch either, not from the base itself. The bench X6100 has V1.1.8, which has no IF
shift: V1.1.9 goes on it first. Before a release that has it:

- **Transmitting first, V1.1.9, a dummy load, the lowest power, a second receiver**: NFM on 29.600 with the hand mic,
  the PTT key and CAT, on VFO A and on B: on the frequency shown, not 12.5 kHz beside it, and nothing else there. Then
  split, and a TX shift of -100 kHz: on the TX frequency shown.
- **Receiving, V1.1.9, no antenna**: 27.415, 27.060 and 29.600 in NFM: noise alone, the S-meter at rest. The IF shift
  turned to 0 there (MFK 2:4): the rattle is back. Xiegu's own system with its Center mode ON: the same rattle, OFF:
  none. With an antenna: a station on the frequency shown, the line on it on the waterfall.
- **The squelch, V1.1.8 and V1.1.9**: without an antenna SQL turned up until it is quiet, and the SQL at which that is.
  A station opens it at once, its flutter does not chop it. No burst of noise after an over. VOL turned, the spoken
  menus and a voice message played back with it closed; SQL 0 and a change to USB: heard at once.
- **Where V1.1.9 transmits in split with an IF shift**: USB, a shift of 1 kHz set by hand, VFO B 5 kHz up: on the TX
  frequency shown, or 1 kHz off. On it, NFM can have its shift in split and with a repeater's TX shift too
  (`fm_lo_apart`).
- **Around it**: USB, NFM and back, a BAND key, the VFO key, a zoom in, an SWR scan started in NFM, a restart: the
  frequency shown is the one heard, no loud click, and an IF shift set in USB is back there.
- **The patched base from r8 on, and an X6200**: NFM as before, the line in the middle, the squelch the base's.

## QO-100: the satellite's frequencies on the screen, the converters' IF at the base, on a radio (#394)

With Settings > General > QO-100 on and the dial on the RX converter's IF, the screen and the log have the satellite's
frequencies (src/qo100.h, `radio_sat`). With two IFs the radio transmits elsewhere than on its dial: the X6100's base
through its split, the X6200's by the GUI moving the VFO for what it keys, the WR12 in its bypass meanwhile. Host test:
tools/radio_wr12 (`make qo100`); the PC build. Nothing has run on a radio. Before a release that has it, all of it into
a dummy load, a second receiver on the frequency named, no converter connected until the last point:

- **Off, the default**: 6 m, a TX shift, split and the log as before.
- **Still off, a satellite frequency typed with F-INP, X6100, receive only**: 2400.2, and off again, 10489.7. Each time
  10489.700 and TX A 2400.200 on the screen, the dial on 50.700 over CAT, the two messages.
- **One IF, 50.500 both ways, both radios**: dial 50.700 (10489.700 on the screen). PTT, the hand mic, CW and FT8 go out
  on 50.700 at the PWR set. At 51.001 all of them are refused, the hand mic at 0 W.
- **X6100, RX 50.500 and TX 28.500**: the same four on 28.700, split with VFO B 5 kHz up on 28.705, A/B in the middle of
  it. Nothing on 50.700 at any moment, the first instant of the hand mic's PTT after a turn of the knob included.
- **X6200, RX 50.500 and TX 28.500, then RX 739.500 with a WR12 and TX 51.000**: the PTT key on its side, CAT, FT8 and a
  voice message on the TX IF. The hand mic, VOX and the KEY jack at 0 W, nothing on the RX IF. With the WR12: how long
  from the key to the carrier, and the WR12 in its bypass before it and back out after, ten times in a row.
- **With converters and a dish**: the lower beacon on 10489.500, a QSO in SSB and one in FT8, the two log lines.

## X6100: the waterfall's Cursor, on a radio (#243)

With Settings > Display > WATERFALL > Cursor on, the main dial's steps go into the base's IF shift and the LO stays,
until the line would be more than 40 % of the span from it (src/cfg/cursor_tune.h, `SettingsManager::cursor_move`).
Host tests: tools/cursor_tune (the dial on the real settings) and tools/radio_wr12 (`cursor_x6100`, what radio.c sends
the base); the PC build with `HOST_STUB_IF_SHIFT=1`. Nothing has run on a radio. The bench X6100 has V1.1.8, which has no
IF shift: V1.1.9 or the patched base goes on it first. Before a release that has it, transmitting included:

- **Cursor off, the default**: the dial, the waterfall in Centered and in Fixed, and an IF shift set with the MFK, all as
  before. On V1.1.8 and on an X6200 the row is not there.
- **Cursor on, an antenna, V1.1.9 and the patched base**: a carrier on a known frequency (a time station) in CW and USB,
  tuned over the whole span in steps of 10, 100 and 500 Hz. Zero beat at the same reading as with Cursor off; no click
  and no gap at a step, at every 100 Hz with steps of 10 Hz, and where the LO moves; the birdies stand still until then.
  The patched base cuts the shift it receives with to 100 Hz, V1.1.9's own is not known.
- **Transmitting into a dummy load, the line near each end of the span**: a second receiver hears USB, CW and FT8 on the
  frequency shown, and split on the other VFO's. The power as with Cursor off, and after the over the same signal at
  the same place.
- **Around it**: A/B, a BAND key, the dial over 7.040 and 14.070 with the mode from the band plan, a zoom in and Cursor
  off with the line far out, a restart. The frequency shown is the one heard, each time.

## The two rules before a base firmware is written, on a radio (#775)

An X6200 whose base is older than Xiegu's 1.0.8 is offered 1.0.8 and takes no other file, and no write to an X6200
starts under 13.0 V at the DC input (src/base_gate.h). The writer reads the supply from the packets the base's
application sends. An X6100 has neither rule. Host tests: tools/base_update/test (`run.sh`), tools/x6200_ext_page; the
X6200's screens on the PC. Nothing has run on a radio and no base was written. Only the last two points write one:

- **Refused, an X6200 on 1.0.8 or later**, with the file of the release it runs already: the supply at 12.5 V with the
  battery in, then the battery alone. Flash in the window says "Not written" and what the top line shows.
  `flash.sh --flash` says "refused: the external supply reads 12.5 V", then 0.0 V, and the GUI is back on the same base.
  This is the first time the writer reads real packets.
- **An X6100 on gdyuldin's r13**, over SSH: `flash.sh --flash --file` with Xiegu's V1.1.8 writes it, and the log has
  nothing about the supply.
- **An X6200 still on 1.0.7 or older, 13.8 V**: the notice at the start and the window have 1.0.8 and nothing else, and
  `flash.sh --check --to 1.2.4-rfg10` refuses. Then 1.0.8 written, the radio switched on again: the notice offers
  OpenX6X00's own base.

## X6200: the digital modes' level comes down on base 1.2.4-rfg8, on a radio

1.2.4-rfg8 takes the host's audio 8 dB louder. One FT8 transmission on it at 1.0 W, from the default level (0 dB), read
1.0 W and ALC 1.8 from its start to its end: a little into the base's limiter, and nothing took the level down. Now, on
1.2.4-rfg8 and later rfg only, an ALC of 1 or more in two windows in a row with the power at the setting takes it down a
step (src/tx_level.c, `tx_level_alc`). Host test: tools/txlevel (`rfg8_bench`, `rfg8_bounds`), its model of that
base's limiter from its source and fitted to that transmission. The change has not run on a radio.

- **On the X6200 with 1.2.4-rfg8, a dummy load, 1.0 W**: FT8 on 14.074 twice. The first at 1.0 W and ALC 1.8, then the
  ALC falls, under 1 from about 7 s on, and the log has one "tx_player: level ... -> A dB" line, A about -0.6. The
  second begins there: ALC under 1 all along, 0.9 or 1.0 W, no line. The same at 5 and 7 W, and with FT4, JS8 and PSK31.
- **On 80 and 10 m, and with a poor antenna** (SWR over 2, where the base holds the power lower): the level goes up to
  the setting where the band needs it, and is not taken down by an ALC with the power under the setting.
- **On 1.2.4-rfg7 or older, and on Xiegu's base**: as before, whatever the ALC reads.

## X6200: FT8 and FT4 at the set power from the start of a transmission, on a radio (#591)

On gdyuldin's base (1.2.4-rfg4) at 2 W into a dummy load, FT8 went from 0.2 W up 1 dB a second to 1.4 W, and the FT4
after it from 0.3 W again. That base scales the audio and never makes it louder, and the level that gives the setting
on Xiegu's is about 7 dB short on it; one transmission could go up 5.65 dB, so the level was never found nor kept. Now
a constant level goes up in measured steps (src/tx_level.c, `tx_level_measured`) with room for all of it, and what they
brought is kept. Host test: tools/txlevel (`ours_bench`, `ours_bounds`), its model fitted to that bench's readings; the
PC build with a stub radio that answers as that base. Nothing has run on a radio.

- **On the X6200 with gdyuldin's base, a dummy load, 2.0 W**, as on that bench: FT8 on 14.074 twice, then FT4 on 14.080
  twice. The first FT8 at 0.2 W for about 3 s, 1.5 W, then at the setting from about 5.5 s on; every one after it there
  from its start. In the log one "tx_player: level 0.00 -> A dB" line, A about 7; the figure is one radio's, note
  yours. The same at 0.5 and 5 W, and on 80 and 10 m: the level goes up at most once more on a band that needs more.
- **On an X6200 with Xiegu's base**: no line at all, the power as before. After a change from the one base to the other,
  the first FT8 starts from the level 0 dB.
- **PSK31, and a Winlink session** on both bases: the level as before this change. A weak supply (the battery nearly
  empty at 7 W): one step up and back in a transmission at most, the level the same after ten.

## Winlink: the mode from before a connection, back after it, on a radio (#466)

Winlink set USB-D for a connection and left it there, on the gateway's band and on the one Pat tuned back to. Now the
mode it replaced comes back a second or two after the connection (src/winlink.c, `mode_look`); After call: Stay keeps
the gateway's frequency only. Whether a connection is over goes by Pat's session lock in `/proc/locks`. Host test:
tools/winlink (winlink_proto_test.py, the `WL_MODE_BACK` steps); the PC build with the real Pat and ardopcf, a call
nobody answered: LSB and CW back, also with the Scanner opened and at a power-off. Nothing has run on a radio.

- **On an X6100 and an X6200, a dummy load, the dial in LSB on 40 m**: Connect from the web mailbox to a gateway on 80 m
  that does not answer: USB-D there while it calls, then 40 m in LSB, and 80 m in LSB with the band key. The same with
  CW as the mode before; with APP > Mail's Set freq and Connect, After call on Go back and on Stay; Abort during the
  call; the Scanner opened during it and closed after it; Listen on and off; POWER held during a call while it
  receives, and the mode at the next start (nothing is changed on the air: held during a frame, USB-D stays). Then a
  voice PTT gives power.
- **A session that carries mail**, ARDOP and VARA HF: USB-D from the QSY to the modem's last ID frame, no change of mode
  in it.

## Bluetooth: a speaker-microphone's and a headset's own button as the PTT, on both radios (#526, #506)

With Settings > Bluetooth > USB dongle on, a headset or a speaker-microphone on a USB dongle goes hands-free, now on
the X6200 too, and its call button or PTT button keys its mic beside the side PTT key. The PTT button keys on rewind
pressed and unkeys on rewind let go: the two packets the owner's raw HCI monitor showed on an X6200, the same for two
presses, with no fast forward. PTT on fast-forward / rewind (off by default) makes any other headset's fast forward
key and its rewind unkey, and Last press shows every key pressed, whether it keyed or not. Host tests only:
tools/bt_headset (from what BlueZ, PulseAudio and the kernel say to the transmitter, the two captured packets among
them, and PulseAudio's patched backend with a headset at the end of a socket pair), tools/bt_button and
tools/bt_dongle.

The owner's first try, on an X6200 with only the GUI bind-mounted, keyed nothing with the speaker-microphone's PTT
button. That card's own `bt-dongle` never hands Bluetooth to a dongle on an X6200 (its `xiegu,x6200` line sets
`BTCAT_DONGLE=no`), so the radio's own Bluetooth stayed in use: the GUI reads the keys on a dongle only, and
`btaudio-ctl` gave no hands-free mic. Nothing else has run on a radio.

- **Not the GUI alone**: the update bundle, which brings this version's `bt-dongle`, `btaudio-ctl`, `btcat-setup` and
  `btaudio.pa`; the card image of level 5 for the call button and the mute too. Then USB dongle's note says "in use,
  the radio's own off", and Mic "hands-free". Hold the PTT button: on the air, "let go to stop", Last press
  "rewind". Let go: off. `/tmp/bt_pair.log` has `button: PTT keys read on hciN`,
  `button: <address> is a speaker-microphone`, `button: <device>: opening its music link for its PTT keys`, then
  `button: PTT down (rewind pressed) <address>` and `button: PTT let go (rewind released) <address>` for each
  press. Nothing in Last press: the keys do not reach the radio (`no music link for its PTT keys`, or
  `no PTT keys, the Bluetooth monitor: ...`). "rewind" there and still no TX and no message on the screen: the log
  has `button: rewind <address>` instead, the device not known as a speaker-microphone (its name).

- **First, on an X6200, nothing keyed**: `bt-dongle list` with WiFi on, without and with a dongle in the HOST port:
  the chip has to say own, the dongle dongle. The rule rests on the kernel's and the board's sources: nobody has read
  an X6200's own link yet. Then USB dongle on: "in use, the radio's own off", and WiFi stays connected.
- **Then hands-free audio in the X6200's HOST port, still nothing keyed**: that port is the MUSB host, the one on
  which the X6100's own chip gives no audio and drops its WiFi. If a dongle there does the same, the X6200 has to go
  back to music only.
- **On both radios, the card image of level 5, a dummy load**: RX audio in the speaker-microphone and the radio's
  speaker quiet; 16 or 8 kHz (`pactl list short sources`); its PTT button on the air while held; a headset's call
  button on and off; the side PTT key as before; its own mic on the air each time. Muted at the headset: not keyed,
  and the screen says so. `/tmp/bt_pair.log` has each button as it came.
- **Lost while on the air, each way**: switched off, out of reach (and how long that takes), the dongle pulled out,
  disconnected in Settings: off the air, and not on again by itself.
- **To find out with the speaker-microphone**: whether it keeps the music link that the radio opens for its PTT button
  (one it opens itself it closes after some 4 s), whether being switched on or off sends its PTT keys, and whether it
  says that its mic is muted (`AT+VGM=0`).

## Winlink: Mercury Legacy (1.9.25) and Current (1.9.27), the version choice on a radio (#432)

Operating > Winlink's Mercury version and `x6100-winlink mercury legacy|current`: Legacy stays the default; Current is
upstream's v1.9.27 from its pinned tarball (third-party/mercury-current). Host tests (tools/winlink: winlink_test.py's
MercuryVersion and MercuryVersionWithTheSupervisor, winlink_web_test.py's MercuryVersion) and both programs with the
real Pat on stub radios on a PC: each version reached its own and not the other. Nothing has run on a radio.

- **On an X6200 and an X6100, Winlink on, Mercury chosen, a dummy load**: Current saved: one restart of Pat and
  Mercury, Running "Mercury 1.9.27", Pat's VERSION line in its log 1.9.27; Legacy saved again: 1.9.25 back. Save during
  a connection: "a connection is under way: after it", nothing changed. The radio's processor and heat with 1.9.27
  listening and during calls, as measured for 1.9.21, and its TX level into the dummy load against 1.9.25's.
- **Later**: when Legacy may go, by an explicit decision; Current moved to a later release with UPSTREAM.md's steps.

## Winlink: APP > Mail's Modem during a connection, on a radio

APP > Mail's Modem (`x6100-winlink modem`) is refused while a connection is under way, also one Pat's status does not
show yet: Pat patch 0013 holds `/run/winlink/session.lock` shared from Connect's start and while a call that came in
runs, and the command takes it exclusively and keeps it until the Pat it restarts is gone or its wait expires. Host tests
(tools/winlink: winlink_test.py's ModemChoiceDuringAConnection and ModemChoiceWithTheSupervisor; Pat's
app/radio_session_test.go), and an amd64 build of the patched Pat under the supervisor on a PC with stand-ins for XARA
and the GUI's rigctld: Modem pressed during the QSY's 3 s before a call was refused, the same Pat dialed on, and so was
Modem waiting for the settings file while a Connect or a call began. The exact ARMv7 pair also passed an isolated
X6200 comparison against main with simulated modem and rig endpoints: both races, incoming calls, the idle restart
and release of the lock. The installed software and radio state were not changed. The live APP > Mail flow and the
X6100 have not been tested.

- **On an X6200 and an X6100, Winlink on, a dummy load**: Connect from the web mailbox through VARA HF, with a
  frequency, to a station that does not answer, and APP > Mail's Modem pressed while the radio tunes:
  "Modem: a connection is under way: after it", the modem and Pat as they were, the call goes out. With nothing under
  way: one restart of Pat, the new modem ready as before. A Connect from the web mailbox during that restart: no call,
  Pat's log says the modem is being changed.
- **Still open**: Operating > Winlink's Save restarts Pat for a changed setting (the modem among them) also during a
  connection, which it ends. Next: the page's settings written by the supervisor under the same lock, refused while a
  connection is under way, and the page showing that.

## World Radio League individual uploads (#64)

Release checks for both X6100 and X6200 include the DATA card's log/receipt writes and SQLite recovery after
power loss, save latency while the card is busy, boot with Wi-Fi down, and TLS with the installed CA bundle and
radio clock. Verify a day-log and Field Ops activation save on each model. With an authorized WRL account and
test logbook, verify account entitlement, logbook discovery and selection, a created contact ID, the existing
ID on a duplicate, and key rotation with a pending QSO. The host tests use synthetic records and loopback.

## QRZ Logbook: Upload every QSO, on a radio and against QRZ.com (#64)

Web configurator, Field Ops, QRZ Logbook, Upload every QSO: each QSO logged on the radio goes to the QRZ.com logbook
of its station callsign (rootfs/usr/sbin/x6100-qrz; the upload note of each QSO in src/field/flog.c), once at most.
Checked with tools/qrz_auto only: the GUI's writer and the helper against a stand-in for QRZ's API on 127.0.0.1 with
made-up keys, and the PC build's GUI logging QSOs through its own save path (qrz_gui_probe.py). **Not on a radio,
and no request has gone to QRZ.com.** Open:

- With a real Logbook API key (the reporter of #64 offered to test): what QRZ.com really answers. The helper takes
  as final only what QRZ's Developer Guide has, with HTTP 200: `RESULT=OK` with one record id as `LOGID`
  or `LOGIDS` (the guide's table has the first name, its example the second; inserted), `RESULT=FAIL`
  (not inserted: "already there" when its REASON says duplicate, "key refused" when it names the key, access or
  subscription, a refused QSO otherwise) and `RESULT=AUTH`. The REASON texts are not in the guide: a wrong key's
  real answer and a duplicate's real REASON have to be seen once. A wording we do not expect costs a QSO kept in
  `qrz.failed.adi`, never a second upload. QRZ's REASON is only read for what it means: it is not shown, stored
  or written anywhere. Whether QRZ.com refuses a QSO it already has (sent by Upload QRZ too) is not in the guide
  either.
- How often an answer is really lost on the radio's WiFi: each one is a QSO the operator has to look up (Field
  Ops page, Sent, not confirmed). If that is too often, the next step is a check with QRZ's FETCH (by call, band,
  mode and date) before a QSO is listed, once FETCH's answers have been seen with a real key.
- On both radios: a QSO in FT8, one from the quick log and one in an activation, each on the display as "QRZ: <call>
  uploaded"; WiFi off for a few QSOs, then on; the radio switched off with QSOs waiting, and during an upload; the
  helper's time and memory on the radio; the TLS connection (the radio's CA bundle, its clock before NTP); the
  directory fsync of qrz.queue on the card's FAT.
- Not done: an FT8 QSO that reached `ft_log.adi` and not the day's log (power lost in between) is not uploaded; a
  QSO whose call, time or band is corrected while it waits is not sent; one edited after its upload is not sent
  again.

## Winlink: confirm gateway cache recovery with the reporter (#439)

Pat patch 0012 passed the host tests, an isolated ARM comparison on the X6200, and a live X6200 test:
APP > Mail > Connect detected a seeded partial cache on the SD card's FAT DATA partition, downloaded a
fresh list from Winlink, and displayed it without error. The embedded-list fallback was tested offline,
not through the live GUI. The reporter's cache and rollback method are still unconfirmed.

- On v0.3.14, try **Update cache** under the gateway list in the Pat web mailbox's Connect dialog with
  the radio online. Wait for the list, then try **APP > Mail > Connect** on the radio again. No gateway
  connection or mail transfer is needed. Ask whether the refresh worked and whether the v0.3.13 return
  was an in-radio rollback or a card image.
- After a release containing 0012, ask the reporter to retest the gateway list and report the model,
  firmware version, and any error. If needed, check cache size and JSON validity read-only; do not ask
  for the full Pat configuration, which can contain credentials.

## Winlink: APP > Mail's gateway page says why the list did not come, on a radio

When Pat's gateway list does not come, the page now shows the helper's reason where the rows would be. It stays
after the 8 s note, until the list is asked again. Before, the page read "No gateway on this band.", as if the band
had none. Found on #418's bench. Tested only on a PC: the host GUI's real APP > Mail, its worker and helper, with
main's Pat (prediction engine disabled) on loopback. Three cases ran there: Pat stopped before Connect, Pat answering
an error, and a list that does come. Not on a radio.

- **On an X6100 and an X6200, Winlink on**: open APP > Mail and wait for the inbox. Stop Pat, then press Connect
  within the app's 15 s look at Pat. The page should read "Pat does not answer: Winlink is off or still starting",
  also after the note is gone. Then Back and Connect again, Pat running: the list.

## Tailscale 1.106.4 (#416): the change-over after a firmware update, on a radio

rootfs/usr/sbin/x6100-tailscale pins 1.106.4, Tailscale's stable of 2026-12-04: pkgs.tailscale.com's ARM tarball and
the tailscaled in it checked against Tailscale's own SHA-256 and the tarball's signature (distsign, under the root keys
of the v1.106.4 tag), the program run offline under qemu-arm (`--version` 1.106.4, commit 88274021a, the v1.106.4 tag).
A radio of v0.3.7 to v0.3.13 runs 1.104.2, one with a bench build of 2026-12 may run 1.104.7: both are earlier programs
(EARLIER) it may start. After the update, x6100-update confirm (a minute after the GUI starts) runs
`x6100-tailscale restart`: the old supervisor stops, the new one starts the earlier program from the card, downloads
1.106.4 into `tailscaled.next` in a thread of its own once connected, and restarts on it with the earlier one kept as
`tailscaled.prev` until 1.106.4 is connected (2 minutes, or the earlier one comes back). The tailscaled flags, the
local API calls and the serve config the helper uses are the same in 1.104.7 and 1.106.4 (their sources compared).
Host tests only (tools/tailscale, upgrade_test.py, with stand-ins for tailscaled); nothing of the change-over has run on
a radio or a tailnet, and no radio has run 1.106.4.

- **Before the release, on an X6100 and an X6200 with Tailscale on and logged in, Funnel on**: the bundle installed
  over v0.3.13; within a few minutes of the GUI's start `x6100-tailscale status` says `version=1.106.4` with no
  `update=` line, the admin console shows 1.106.4 and the same machine (no new login), Funnel's address answers again,
  and `/mnt/tailscale` holds `tailscaled` alone. Funnel turned off on the radio while 1.106.4 downloads: off within
  seconds (the address no longer answers). Then with the WiFi cut during the download: 1.104.2 stays connected,
  `update=` says why, and 1.106.4 follows once the link is back. Tailscale off during the update: nothing downloaded,
  still off after it. FT8 decoding and the audio as before while 1.106.4 downloads and unpacks (gunzip and tar run at
  the supervisor's priority, not tailscaled's lower one). The reporter of #416 to say whether the admin console's
  notice is gone (it stays if Tailscale has a newer stable by then).

## Waterfall: the 3D band scope on the radios (PR #161, merged)

Merged on main 5 November (Calin Rigo, timerealm, PR #161, squashed): Settings > Display > WATERFALL > 3D, all
drawing in src/waterfall_view.c (its "3D" section), for the DRM plane and the LVGL image. On by default since 5
November (the owner's call): a radio that never switched it starts in 3D, one switched off keeps its stored 0; under
the Amber Trey display it stays off. Run on the PC build only: d3_render() 0.18-0.65 ms a picture there (our timing, his
~175 us), the GUI thread from 46 % to 84-88 % of a PC core with 3D on, most of it LVGL drawing the picture, as the PC
has no DRM planes. The radios take the DRM path, which nobody has run yet; drm_wf_present_ring() then runs up to 30
times a second instead of 15. 1.5 MB for the background, allocated the first time 3D is on.

- **Before the next release, on an X6100 and an X6200, 3D on and off**: the DRM path (the picture the right way round,
  the labels at the front edge, the 2D waterfall back whole after 3D, a theme change and a new spectrum height with 3D
  on); CPU with `top -d 1 -p $(pidof x6100_gui)` in 2D and 3D receiving on a busy band, the dial turning fast, depth
  64, FT8 open, 3D glide on and off; FT8 decodes and CW keying with 3D on; the 1bit theme and the MFK 4:4 page; Hide
  buttons on (the front edge down to the bottom while hidden); walkie mode and the screen dark draw nothing (read from
  the code only), a remote viewer still gets the picture. If 30 pictures a second are heavy on the X6100, 3D glide off
  is the step at each row. He has no X6100; his `top` numbers from an X6200 may come first. As it is on by default: an
  update from v0.3.8 starts in 3D, and a radio with 3D switched off stays flat after the next update. So the release
  waits for this check on both radios. If the DRM path draws wrongly, takes the CPU FT8 needs, or the GUI falls over
  in 3D, the default goes back to 0 for that release: a GUI that does not stay up cannot switch it off (the web
  Display page goes through the GUI's socket), only wf_3d = 0 in params.db on the card would.
- **After that**: 3D shots for the README gallery from the radio, on an antenna. The front labels sit under the Knob
  info lines at the bottom left (seen on the PC build, zoomed in).

## Screensaver: Matrix rain on the radios

Settings > Display > BACKLIGHT, Screensaver and Screensaver (min) (src/screen_saver.c, the times src/screen_idle.c):
the rain of the VFO-Knob's screensaver after 5 minutes without use, never dark until Screen off is set; a radio whose
Screen off was changed keeps its moment (migrations.c _16). An LVGL object over the screen, the GUI under it not
drawn, the waterfall, 3D and the spectrum paused. Run on the PC build only: 14 pictures a second, ~90 000 pixels and
~40 areas each, 0.18 ms a picture of LVGL's own work there (lv_timer_handler with the screensaver up, less the SDL
flush and the dark screen's), so some 4 to 8 % of an A7 core by the usual factor of 15 to 25, plus the DRM copies
(MAX_RECTS raised to 128 for its two areas a column).

- **On an X6100 and an X6200**: `top -d 1 -p $(pidof x6100_gui)` with the screensaver up (Screensaver (min) 1), lit
  in 3D and dark, receiving with FT8 open; the rain on the panel (the overlay plane the right way round, no GUI
  showing through, the top layer's messages hidden, every glyph whole: tools/screen_saver draws it the radios' way
  off the radio), RF.Guru, 1bit and Amber Trey; the first key, a knob turn (all of it) and a hand mic key only bring
  the screen back; FT8 auto's TX and an SWR scan end it at once and none comes while on the air; saver then dark,
  then a key: the GUI at once, not the rain, the waterfall and the spectrum current; POWER on it, a theme change
  from the web page and the walkie mode under it; a radio updated with Screen off 3 goes dark at 3 with the rain
  from 2, on FT8 auto too. If the X6100 finds it heavy: a slower rain or fewer columns (the work follows the cells
  the columns move over a second, hardly the pictures a second).

## X6200: radios that stay dark with the card in (#47)

X6200 card images after v0.3.16 have the SPL of U-Boot 2017.11 (buildroot/x6200/spl), the one Xiegu's boot loader has.
One affected radio started with it, on v0.3.16's card. Before it, three reportedly started with the clock change of #450
(buildroot/x6200/uboot), and others stayed dark with v0.3.15 and v0.3.16, which have it.

- **Before the release**: a few cold starts from the new image on an X6200 that starts normally. None is recorded with
  this SPL and our U-Boot, and the memory runs at 384 MHz with it, not at 432 MHz.
- **After it**: invite the affected owners to try the image on a spare card. Record hardware and base versions, cold
  starts and any console output. A dark start is still possible, and #47 stays open until the image is the release.
- The two patches of #450 and tools/spl_pll1 are for the SPL of 2023.01, which is not on the card any more: they can go
  once the 2017.11 one has held up.

## X6200: the short pulse at the start of each transmission, register 32 (#53)

Seen 5 November on an external transient analyser: the X6200 sends a narrow RF pulse at the start of each
transmission, well above the steady level at low power; another radio is clean. Why is not known. On main
(unreleased): at each start the X6200 sets its base's register 32 to 0x0a, as Xiegu's firmware does (the X6200
control library's copy of the stock app's writes, commented out in its low/control.c: 0, then 0x0a, between the CW
keyer's register and the QSK time's); before, it stayed at the library's 0. What the register does is not known, a
TX timing value maybe. Host test tools/hw_x6200: the real hw_x6200.c and control library on a base of the test's.
- **Next**: the same captures with this build (the GUI log says "base: register 32 = 0x0a, as Xiegu's firmware" at
  the start), at low power and at 8 W, SSB and CW: the pulse gone, smaller, or as it was. As it was: register 32 is
  not the cause, and it stays at Xiegu's value.

## FT8/FT4/FT2: answer other stations' CQs by themselves (when not worked yet)

Asked 2026-10-24. Today Auto answers the stations that call *you*, also while you call CQ (what
other programs call "Res"), and sends the next message of a QSO by itself; it never answers
somebody else's CQ (docs/MANUAL.md, FT8 section, "Auto"). The wish: an automatic hunt mode that
answers a CQ it decodes when that station is not in the log yet for this band and mode.

- **Worked before, with a time window**: "not in the log" counts QSOs within a window the
  operator chooses: this band and mode ever, this year, the last month, the last week, today.
  The log already answers worked / worked in this mode for a call and band
  (`qso_log_search_worked()` in src/qso_log.c, used for the list's colours); it needs a date
  limit (`QSO_DATE`/`TIME_ON` in the qso_log table) and the window as a setting.
- **Which CQs**: honour the CQ's modifier (`CQ DX` from the own continent, `CQ NA`, `CQ POTA`...
  only when it applies), skip stations already being worked, prefer the strongest or a POTA/
  SOTA/TOTA... activator (the cluster's activity and the FT8 POTA tag), never answer while a QSO
  of our own is going on, keep Hold Freq and TX Call as they are.
- **Safety**: an explicit switch, off at every start (the radio transmits by itself), visible on
  the screen and in the browser panel; a stop after N answers without a reply or after a time;
  the same retries as a normal QSO; logged as usual.
- **Other digital modes**: FT4 and FT2 share the FT8 app and come with it. JS8 deliberately
  never transmits to the group by itself (MANUAL, JS8 section): an auto answer there would be a
  separate decision. RTTY/PSK are keyboard modes and WSPR a beacon: not candidates.
- **Gatherer first** (#156, asked 2026-11-06 as the priority): CQ again by itself once a QSO is logged and the RR73
  or 73 has gone out, while nobody else calls; the same switch, time limit and stop on any key or knob as above.
  The smaller half, so it can come before the hunt.

## X6100: the patched base (gdyuldin/x6100_base_patch r13) on radios that came with base V1.1.8

Tested 2026-10-24 on the bench X6100 (shipped with stock base V1.1.8), then put back on stock V1.1.8,
where it stays for now. Backups, test tools and full measurements: ../x6100-baseband-backup/ on the
build PC (tx-test-2026-10-24.txt, i2c-baseline-2026-10-24.txt) and /mnt/baseband/ on the radio.

- **Flashing from OpenX6X00 works**, no SD card swap: fventuri/x6100-base-experiments
  `base-flasher/x6100_base_flash.py --gpio-backend sysfs --no-verify-addr` (our libgpiod CLI is v1, the
  flasher's cli backend expects v2), GUI stopped first, external power. r13 and back to stock each
  about a minute. The base cannot be read back: Xiegu's official X6100_BBFW_V1.1.8_240915003.xgf
  (same build string) is the way back.
- **What r13 changes here** (the radio's own meter, FM carrier into a dummy load):
  - TX level about 10 % high at 5 W and 12 W or more at the 10 W setting before calibration (stock: 4.9 /
    10.9 W, ALC holding it); "TX codec gain" alone does not fix it, the bands drift apart, per-band
    "Band output gain" does (160, 40, 20, 15, 10 m calibrated within -1.3..+1.2 dB at codec -3 dB;
    partial values in /mnt/baseband/r13-partial-calibration.txt).
  - **The first carrier after a band change sometimes has next to no power** (6 m nearly always; 17, 80,
    30, 12 m now and then); the second is fine. Never seen on stock in 40 tries. This blocks a full
    calibration and would send a first over on a new band with no power.
  - External supply voltage reported as 0 V (the GUI then shows a battery runtime instead of external
    power); whether charging still works on r13 is untested.
  - The calibration window over I2C (0xF000) reads zeros on r13; the stock calibration came back intact.
  - Linux-side I2C to the base: no errors (1000 reads), RTC fine; RX not compared (no antenna on the
    bench).
- **To look at later**: whether the band-change dropout is the patch's band/PA switching on this board
  revision (issue #3 reports I2C trouble on V1.1.8 radios, base-side), a TX hold-off after a band change
  in the GUI as a workaround, the external-voltage report, and Xiegu's stock V1.1.9 base (found unflashed
  on the radio's eMMC: OpenX6X00 already enables zoom and IF shift for it) as the low-risk alternative.

## CESSB in the base firmware, X6100 and X6200 (later: once there is a stable build)

Asked 2026-10-25 (CESSB first, the other TX options when they come for free); the owner, 5 November: CESSB is only
possible in the base's firmware, so this waits until OpenX6X00 has a stable build. CESSB (controlled-envelope SSB,
W9GR) gives SSB more average power without splatter: the SSB envelope is clipped and the overshoot the filtering
brings back is controlled. Today only gdyuldin's patched X6100 base has it (x6100_base_patch rev 12 and up, built on
Xiegu's base V1.1.6; `HW_CAP_CESSB`, Settings > TX CAL), and r13 is not usable on V1.1.8 radios (the section above).
Xiegu's newest bases, X6100 V1.1.9 and X6200 1.0.8, have no CESSB, and the X6200's no TX filter either
(src/hw/x6200/hw_x6200.c, `hw_caps()`).

- **Not on the Linux side.** The SSB signal is made in the base: its SSB filter, ALC and PA come after anything
  the GUI could do to the audio, so an envelope controlled on the audio would not stay controlled (the filtering
  after the clipper brings the overshoot back), and the GUI cannot see or steer those stages: the base doesn't
  expose them. The idea of a CESSB chain on the voice path (the mic recorded by Linux and played into the
  transmitter as voice messages are) is dropped for that reason; the same goes for a wider SSB bandwidth (#69).
- **The way**: see whether the bases' firmware can be reverse-engineered, as gdyuldin did for the X6100 from V1.1.6,
  and CESSB added for both radios: X6100 V1.1.8/V1.1.9 and the X6200's 1.0.8. Reverse engineering for
  interoperability is allowed in the EU. Start from gdyuldin's patch (what it hooks, how the GUI controls it),
  then the X6200 base, which is another firmware.
- **With it, maybe**: r13's other TX options on the stock bases: a TX filter (the X6200 has none), the compressor's
  shape, FM pre-emphasis, a TX equaliser.
- **Before any image carries a patched base**: how it is flashed and rolled back safely (flashing a base needs the
  owner's go), and that a radio without it keeps working as today.

## FreeDV: RADE and the Codec 2 modes (#37, #52)

Asked 2026-10-27 (#37; #52 asked the same and was closed for it). FreeDV's RADE (https://github.com/freedv/rade_c,
with the FARGAN vocoder model from the Opus project) as a digital voice mode in APP, and FreeDV's older Codec 2
modes (1600, 700D) with it. No date.

- **In (experimental), from PR #130** (jochenhammes, 2026-10-31), finished by us 2026-11-12 for both radios: RADE V1
  as APP > Modes > RADE, receive and send as record-then-send, like a voice message, through `tx_player_stream()` at
  RADE's own power (`rade_pwr`, 0.5-3 W). The speech goes to Bluetooth headphones and to the TCI clients (the
  VFO-Knob, the browser's Panel and Remote pages: `tci_server_speech_write()` in place of the RX audio); the app opens
  only with one of them there. Built in the image and the bundle by tools/rade/build.sh from local-build.sh, every
  download pinned. Still open: a decode of a real over on a radio (the X6100 or the air), the X6100's CPU, live speech
  (needs the mic in Linux while transmitting, as below), RADE V2 and the Codec 2 modes.
- **The audio path is there**: RADE is a modem in an SSB passband, and the digital apps (FT8, Winlink) already take
  the receiver's audio into Linux and transmit audio from Linux (`radio_set_modem()`). What is new: the decoded
  voice on the speaker while receiving, and the mic recorded in Linux while transmitting (`AUDIO_PLAY_VOICE_REC`),
  the same path the CESSB entry above needs.
- **CPU and memory are the question**: fventuri's multithreaded radae-nopy decodes in real time on an X6100, using
  both cores (https://github.com/fventuri/x6100-buildroot, board/X6100/patches/radae-nopy). The encoder is the
  heavy part (strijar, on a dual-core ARM), and transmitting needs it next to the GUI and the spectrum. RADE's
  developers have efficiency work coming (peterbmarks, 2026-10-30): measure again when it is out. The FARGAN
  model's memory on 1 GB.
- **Not counted on**: fventuri's base firmware that streams audio and IQ over USART6 to Linux and back is a base
  of its own, so a card image cannot rely on it.
- **Codec 2 1600 and 700D** need far less CPU (they run on a microcontroller): a first step that
  needs only the audio path.
- **Reporting**: FreeDV Reporter (https://qso.freedv.org), #37: Reporter in the RADE app (off by default),
  rootfs/usr/sbin/x6100-freedv-reporter as role report_wo. To see on the air: whether a QSY request reaches a
  report_wo client (FreeDV's radio integrations connect that way; the server's code is not public), and the
  callsigns FreeDV's own program sends once the receiver reads them.

## Winlink over HF: Pat with ARDOP on the radio, Mercury and XARA (#18, #19, #43)

Asked 2026-10-26 (issues #18 and #19). Winlink email from the radio alone, with a phone on its WiFi to read and
write it: Pat (getpat.io, Go, MIT) as the client, ARDOP as the HF modem.

- **In v0.3.6**: Pat v1.0.0 built with a pinned Go (tools/pat, a few patches: its page answers
  only to the radio's own names and refuses other sites' requests, no release or password-recovery check) and
  ardopcf (github.com/pflarue/ardop, MIT, C) in third-party/ardopcf, both in the image and the bundle. ardopcf's
  audio and PTT go through the GUI (src/winlink.c: a socket, 12 kHz, TX through tx_player), which also answers
  Pat as a rigctld on 127.0.0.1:4532: it tunes and sets USB-D. A supervisor (x6100-winlink, S98winlink) runs both
  while Winlink is on; the web configurator's Operating > Winlink sets the callsign and locator (the radio's by
  default), the Winlink password (root filesystem, 0600, never shown, not in the Backup) and the ARDOP bandwidth,
  and links Pat's mailbox on port 8080 ([manual](docs/MANUAL.md#winlink)).
- **On the air, reported** (#18, #80): sessions with RMS gateways work (KM4GKD X6100 80 m, M7SVA 40 m UK to
  DM6TS, a message each; EA5JTT's X6200 reached HB9MM and stopped at the unset password). M7SVA: the gateway
  list's 2000MAX did not connect, 200 did: the page's bandwidth now caps the list's (Pat patch 0003; 200, 500,
  1000, 2000 Hz, 500 the default).
- **In v0.3.7** (#43): the radio's state before a connection (/run/winlink/radio from the GUI, the
  page's Before you connect card), the outcomes kept apart (service, modem, session, last connection with what to
  do next, also in the mailbox's log through Pat patch 0004), no key while a digital app is open, a refused QSY
  said, the SWR hold's minutes, where the password is set, the logs as a download, Funnel refused by Pat.
- **Still to do on the bench / air**: the acceptance write-up for both radios (ARQ at 200, 500 and 2000;
  turnaround; per-frame power and ALC with the shared level steady; split, a dial turned, the 30 s key limit and
  an SWR trip at low power into a mismatch; CPU). A linearity check of ARDOP's multi-carrier frames
  (TWOTONETEST, TXFRAME 4PSK.1000.100 and 16QAM.2000.100 into the dummy load) decides whether ARDOP needs a drive
  below the FT8-learned level and whether to start ardopcf with `-H "FASTSTART FALSE"`. P2P listen stays off
  (Pat's own setting is undone at each start) until it has its own refusal rules and an on-air P2P test.
  ardopcf's maintainer has stepped back (its README asks for forks), so fixes may have to be ours.
- **Mercury** (github.com/Rhizomatica/mercury, GPL-3.0-or-later): faster OFDM with a VARA-style TCP interface,
  which Pat's varahf transport talks to. Some Winlink RMS gateways do run it, behind RMS Trimode's or BPQ32's
  VARA driver: KO0OOO (its banner gives 7.101.5) and K7EK-10, seen in Mercury's issues (#162, #384, #442).
  Mercury's versions connect in groups (its docs/RELEASE-1.9.25.md and discussion #637): 1.9.25 to 1.9.25 only,
  1.9.20-1.9.24 to one another, 1.9.19 and 1.9.18 each to itself, 1.9.17 and older to one another. VARA itself is
  closed and Windows-only: out.
  - **v1.9.25 vendored** (#328, 2026-11-22; v1.9.21 from v0.3.7 to v0.3.13): it does not connect to 1.9.24 or
    older in either direction, so the radio follows the gateways. Mercury's own level kept as before
    (tx_gain_db = -4: 1.9.25 alone is 4 dB louder), a stop with a session up ends it on the air first (Mercury's
    DISCONNECT through the bridge, 42 s at most, the status saying so; at once with none), an answer from
    1.9.24 or older told as that, the Filter row's spans (375-2625 Hz at 2300, 125-2875 Hz at 2750). Tested on
    the PC only (make modems, two 1.9.25 stations): **not on a radio and not on the air yet**; open there: the
    processor load (more modes, two MFSK call listeners), the drive and ALC at the kept level, a session with a
    gateway on 1.9.25, and the goodbye at a stop as the radio keys it.
  - **Built, experimental, chosen on the Winlink page** (v0.3.7): Mercury vendored as its daemon build
    (third-party/mercury, two local patches: the TNC and broadcast ports on 127.0.0.1, VERSION answered with a
    VERSION line that names Mercury and its version), linked into x6x00-mercury, which takes the audio and the PTT through the
    GUI's modem socket in its protocol 2 (8000 Hz, keys of up to 40 s; ardopcf stays on protocol 1). In the image
    and the bundle. Operating > Winlink's Modem (ARDOP or Mercury, one at a time) and Mercury's bandwidth (500,
    2300, 2750); x6100-winlink runs x6x00-mercury in place of ardopcf with /run/winlink/mercury.ini, Pat's varahf
    on 127.0.0.1:8300 (P2P listening off), Mercury's readiness and outcomes, its decoders falling behind ("decoder
    ring full", "RX backlog exceeded") said on the page and in Pat's log ([manual](docs/MANUAL.md#mercury-experimental)). tools/winlink
    tests it on the PC: Pat to Pat peer to peer over two stubbed radios (make modems), the supervisor's and the
    page's side (winlink_test.py, winlink_web_test.py).
  - **Go/no-go on the bench X6100, 2026-10-29** (dummy load): go, as experimental. With `top -H` the radio at
    38.6 % of its four cores with Mercury listening (17.6 % with ARDOP), 51 % at most in calls, no "decoder ring
    full" or "RX backlog exceeded" in mercury.log; keys of up to 13.5 s at 5.7-6.3 W on average, 7.0 W at most,
    the shared digital level from -23.58 to -22.08 dB. The X6100 has no temperature sensor.
  - **Next**: the same on the bench X6200; a 30-40 s key at up to 7 W, PTT to RF and unkey to RX audio, the
    drive level loop on OFDM (QAM16C2 needs a linear chain). Then on the air: P2P with a Mercury station, then a
    gateway (KO0OOO, K7EK-10) once the Winlink account works. Upstream reports to post: the VERSION reply (Pat's
    start race), the daemon build's two missing Android hooks, an option for the TNC ports' address, nanorq's and
    oblas's licence files, PUBLIC in TNC.md.
- **XARA** (x0rro's, MIT, a VARA-compatible modem in Rust, discontinued by him on 8 November; NR5P's fork
  github.com/NR5P/xara since, the owner's decision of 9 November; #120): built, experimental, the third Winlink
  modem (branch gh44-xara, 2026-11-04; the owner's decision of 4 November), in v0.3.9 as x0rro's v0.1.3 from its
  release tarballs. Since branch gh54-xara (2026-11-09) NR5P's main bd8300a, from GitHub's tarball of the commit and
  crates.io, with a pinned Rust 1.99.1 (tools/xara, its UPSTREAM.md): 0001 NR5P's port of x0rro's 0.1.3 modem core
  (its branch upstream-0.1.3-fixes, not merged), 0002 0.1.3's resampler, our 0003 for the GUI's modem socket
  (--audio x6x00, --ptt x6x00), 0004 for the CW ID with any callsign when Pat asks (CWID ON; the owner's decision
  of 4 November: XARA identifies only with a US call) and 0005, a call Pat cancels given up at once, its ID on the
  call's frequency before Pat tunes back. VARA's free speed by default; its `registered` feature is
  compiled in and used only with the Winlink page's VARA HF licence tick box, the user's own statement, which nothing
  checks. Tested between two stations on a PC (0.1.3: make modems, eight runs: free, levels 2 to 4; ticked, the
  highest level 9 to 14; NR5P's: without Pat only, free level 4, ticked up to 11; make modems owed, it needs a Pat
  for the PC); on the air with 0.1.3 (km4gkd, #120).
  - **Bench** (the owner; no air yet): `top -H` on the X6100 and the X6200 with XARA listening and in calls (48 kHz
    f64 DSP next to the GUI; "xara is falling behind real time" in xara.log). The audio path XARA times its
    replies by: path()'s 25/50/80 ms (capture, keying, out) are guesses; measure with XARA's `--record` (a FLAC
    with PTT) against the GUI's log and the dummy load, per radio, then set them (xara_path_ms= for the test, the
    patch's PATH_MS after). VARA calling XARA leaves about 150 ms of margin for XARA's answer. A GUI playback
    underrun (XARA's audio comes just in time, the stream's 60 ms prebuf is the only cushion) would cut a frame:
    listen for gaps in the dummy load's audio. P2P between the X6100 and the X6200 into dummy loads at 2300 Hz,
    free and ticked; a 30 s key; the PA's linearity on the full-speed OFDM levels (PAPR 8-9 dB) at up to 7 W and
    the shared digital level on XARA's frames (drive-db 0). The CW ID with an ON call at each session's end and after
    a call with no answer, heard whole on a receiver; the station that did not end the link keys about 3 s silent
    first, waiting out the other's ID: tx_level takes no readings in silence nor in the 0.75 s after it
    (tools/txlevel). Check that key on its own, in the GUI's log (/tmp/x6100_log.txt, then app_logs/): each key that
    moved the shared level has a "tx_player: level A -> B dB, N windows decided in M blocks, S of them silent" line.
    The ID-wait key (S about 58 to 77, 2.7 to 3.6 s) should have none, or N at most (M - S - 16) / 12 (about 3) and
    no more of a rise than the radio's own ID key at the end of a session it ends (S 0); before the fix about 7
    windows, 3 or 4 of them stepping up on the silence. The level before and after a whole session says nothing: on
    the X6100 every key's level is kept, and the session's data keys and the ID's audio move it too. A call
    cancelled in Pat (Dialing..., then the second click that forces it): the ID at once on the call's frequency,
    Pat's tune back after it (0005; make modems tunes half a second after ABORT). At many a key's start the first
    read waits up to 70 ms for an R the GUI no longer sends (as in 0.1.3; NR5P's pump says "audio loop slow while
    keyed"): listen for a gap at the start of a key in the dummy load's audio; Audio::keyed() could end that wait.
  - **Then on the air**: yo4cil against his own gateway (YO4CIL, VARA and ARDOP on 4 bands), free speed first; a
    test build announced on #120 first.
  - **Upstream**: 0004 and 0005 apply to NR5P's main as they are (not offered yet; 0004 was prepared for x0rro
    with a PR text); drop 0004 once NR5P acts on CWID ON, 0005 once a cancelled call gives up at once there, 0001
    once NR5P merges upstream-0.1.3-fixes, 0002 once its resampler is 0.1.2's.
  - **Watch**: NR5P's main (OpenSlot builds its modem from it too). x0rro's 0.1.4 ("libxara") will not come, and
    his open PRs for slow audio paths (#39 the extra answer lead, #40 the detector before a reply deadline, #38 the
    ACK margin, #37) went with his repository; any statement by EA5HVK (VARA's author).
- **Mail on the radio** (#294): APP > Mail reads, writes and sends Winlink mail with no phone or WiFi, through
  Pat's own API (rootfs/usr/sbin/x6100-winlink-mail; src/winlink_mail.c). Tested on the PC build against Pat 1.0.1
  (tools/winlink, make mail; the GUI driven headless): lists, reading, a message typed and sent into the outbox,
  the gateways, Pat's questions answered on the buttons, a connection that fails without a modem. Still to do: a
  session with a gateway on the air from the app, on the X6200 (the issue's reporter offers it) and the X6100;
  attachments and forms stay in the web mailbox, P2P is not offered (Pat listens for no P2P call on the radio).

## X6200: the H-22 hand mic's keys (#56)

Reported 2026-10-27 (X6200, base 1.0.7, the H-22 that comes with the radio). The GUI knows the X6100 mic's codes
only (the X6200 control library copied them from the X6100's; R1CBU's X6200 GUI notes list the hand mic as not
working). On the H-22 only F1, the step keys, 1, 2 and F-INP work; F2, F3, HOME, the volume keys, 3-9, 0 and the
dot do nothing. Every code the base reports is in the log now: `hand mic: key 0x.. (..)` (none while a text
window is open, which can hold a WiFi password).
- What the report shows: 3-9, 0 and the dot do nothing on the main screen and in the F-INP box alike, where 1 and 2
  work, and mic_keys.c takes every digit the same way. F2 tells nothing yet: it has no action until one is set in
  Settings > Keys (None by default). F3, HOME and the volume keys are not on the X6100's mic.
- The table, 2026-10-30 (ea4iln-debug, X6200 with v0.3.7 and base 1.0.8, next to what Xiegu's app 1.0.8 does with
  each code): 1 and 2 0xE1/0xE2, 3-9 0x18-0x1E, 0 0x17, * (the dot) 0x1F, # 0x28 (F-INP), F1/F2/F3 0x48/0x44/0x13,
  the arrows 0x84/0x04, HOME 0x24 (Xiegu's app: backspace, not a home frequency), VOL+/VOL- 0x14/0x15 (the RX
  volume +1/-1), A/B 0x16 (Xiegu's app: as XFC), MODE 0xE8, V/M 0x81. The side UP/DOWN keys send nothing (no line,
  short or held); Xiegu's app knows 0x12/0x11 as band up/down, never seen.
- Done in v0.3.8: the X6200 knows the H-22's own codes besides the X6100 mic's (no code in common), F3
  with its own actions (Settings > Keys, X6200 only), VOL+/VOL- the volume a step a press and repeating while held,
  A/B as the front A/B key, 0x12/0x11 as the BAND keys; the X6100 keeps its mic's table. Harness `mic-keys.c` walks
  both mics on both boards; manual: Getting started > Hand mic.
- After v0.3.8 (#145): PR #136 gave every digit on the X6200 the H-22's band, the X6100 mic's too (its 3 at 60 m).
  A key sent with one of the H-22's own codes is marked now and takes the H-22's print, the rest the X6100 mic's.
  This rests on the X6100 mic sending its own codes on the X6200, as the X6200 library's table has them: no log of
  it from a radio yet (on v0.3.8, which #145 reports right, 0xE4 and 0x18 both give 40 m).
- **Next**: on the bench X6200 with its H-22, on the main screen, each key pressed once (and VOL+, A/B, a digit
  held): the band on 3-9 and 0, the dot and HOME in the F-INP box, F3 with an action set, the volume stepping on
  while VOL+ is held and stopping when let go, A/B swapping and its hold copying. Then the X6100's mic in the same
  radio (#145): 3, 9 and the dot on the main screen log `hand mic: key 0xE4 (3)`, `0xA4 (9)` and `0x21 (.)` and
  give 40 m, 10 m and no band, and the H-22's 3 again `0x18 (3)` and 60 m. If the X6100 mic sends 0x18 there, the
  radio cannot tell the mics apart by their codes: the manual's line that it does goes, and #145 is open again.
- Open: the H-22's side UP/DOWN. If they are to work, they are outside the packet's key word (Xiegu's manual names
  two data lines on the mic's plug, MDATA and MSVSW): the packet's other words (`reserved_2`, `reserved_3`, the flag
  bits the library leaves unnamed) logged when they change, in hw_x6200.c.

## Keyboard: CapsLock's chords, the quick QSO log and PTT, on a radio (#175)

Asked 2026-11-04 (F4ESO, X6200, random SSB QSOs logged from a Bluetooth keyboard). Done after v0.3.8: CapsLock is the
keyboard's hyper key (src/kbd_hyper.c), the one way to shortcuts, so they work on any keyboard: L logs a QSO (the CW
line's in CW, else the main screen's Log QSO box; the owner: "reuse L"), K the dial lock, P a screenshot, S Settings,
F the frequency box, 1-5 the CW messages (1-8 JTTY's macros), Up/Down the band, Space a PTT toggle (src/kbd_ptt.c).
The keyboard's F keys and PgUp/PgDn do nothing any more. Field Ops' Log QSO takes the report sent first, as the box
does. Checked with tools/keyboard (kbd_hyper, kbd_keymap, kbd_ptt) and the two PC builds only: not on a radio, nor in
the PC build's window.
- **Next**: on the bench X6200 with a USB keyboard and a Bluetooth one, on the main screen in USB: CapsLock+L opens
  `Call [sent [rcvd]]:`, `F4ABC 59 57` and Enter log `QSO logged: F4ABC 59 57 SSB` (59 sent on the Logs page), no L
  typed and Caps Lock still off after it (a letter typed comes out small), the Caps Lock light off again once L
  went down. CapsLock tapped alone: the light and capitals on, tapped again both off. CapsLock+L in Settings, FT8
  and the box itself: nothing. In CW with `F4ABC 599` typed in the CW line: CapsLock+L logs it, the line empties,
  nothing keyed; with the line empty (sending) the box opens and the line stays. Field Ops, a test activation:
  `F4ABC 59 57` logs 59 sent, 57 received. Then the X6100 (the light is the console's: KDSKBLED on /dev/tty0).
- **Next, the same bench**: CapsLock+K and Scroll Lock say "Dial locked" / "Dial unlocked"; CapsLock+P and Print
  Screen take a screenshot (P also in Settings, an app and the quick log's box); CapsLock+S opens Settings; CapsLock+F
  the frequency box, in CW too (f goes into the CW line there); CapsLock+Up/Down one band a press, held too; in CW
  CapsLock+1-5 key the CW messages; in JTTY CapsLock+1-8 its macros. F1-F10, PgUp and PgDn: nothing anywhere. In
  the WiFi password box and the quick log's box none of them types. The Scroll Lock light is the console's own,
  which turns at each press: it can show the lock the wrong way round (left as it is). CapsLock tapped and A typed
  fast over it: a capital A, Caps Lock on. In walkie mode CapsLock+S, L and Space: nothing. The screen dark (Screen
  off 1 min): the first CapsLock+L only lights it. In USB after CW with a call decoded: CapsLock+L's box empty.
- **Next, PTT, into a dummy load**: CapsLock+Space keys (`PTT on: CapsLock+Space for off`, the TX panel or the S-meter
  box's power and SWR), again lets go; in CW the carrier. Then, each while keyed: the side PTT pressed and let go
  (unkeyed, `PTT off: CapsLock+Space for on`; the next chord keys), Settings opened from the front key then
  CapsLock+Space (lets go), the USB keyboard pulled and the Bluetooth one switched off (`PTT off: keyboard gone`), CW
  keyed then the mode to USB and CapsLock+Space (no carrier left down), CAT PTT off in CW (no carrier left down),
  three minutes keyed (`PTT off: three minutes on the air`). Out of band: `No TX on ...`, the next chord tries again.
  A browser paired meanwhile: its PTT refused ("controlled by the radio's operator").
- Open: more chords, a line each in kbd_hyper.c's table.
- **Asked next (F4ESO, 2026-11-06)**: name, QTH/locator and a comment in the same Log QSO box, after the reports, each
  after a comma, all optional (`F4ABC 59 57, Jean, Paris JN18du, nice signal`): a locator into GRIDSQUARE, the rest
  of the QTH into QTH, the comment into COMMENT. Settle a comment without a name or a QTH, and a comma inside one.
  A QRZ.com lookup: not now (the PC logger fills these in at import).

## WSPR: band hopping (#190)

Asked 2026-11-06 (rwensley). Today the WSPR app stays on the band chosen. A first version: each WSPR band Off, RX or
RX+TX, and a Hop switch on WSPR 2:2 F5; the coordinated 2-minute slots first (the minute of the hour picks the band,
160 to 10 m), the band changed between two cycles, never during a beacon; TX % as it is. The ATU's stored match per
frequency covers the hops once each WSPR frequency is tuned; an external tuner would need Ext tune at each hop, later.
The parts of the day (grayline, day, night) later: the radio doesn't work out sunrise and sunset yet. ALE: out of
scope.

## WiFi: a static address, as Ethernet has (#17)

Asked 2026-10-26. Ethernet (Settings > ETHERNET, web System > Network) has DHCP or Static; a WiFi network has
DHCP only, and a reporter's router never got on with the X6100's DHCP. A Static choice per saved network
(NetworkManager `ipv4.method manual`, address, gateway, DNS), with Ethernet's fields and checks.

## PSK, Olivia and JTTY: a Log QSO button in the apps (#55)

Asked 2026-10-27 (#55). FT8, FT4 and FT2 log their QSOs by themselves, and JS8 has Log QSO (page 5, and its popup
at 73 or SK); the keyboard apps log nothing themselves (docs/MANUAL.md, PSK31, PSK63 and Olivia: "The apps don't log
QSOs themselves yet"). Today a QSO from them goes into the log only from the browser panel's Log tab, in the app's
mode (#92), and since v0.3.8 the text log keeps what they receive and send (/mnt/digi_text), which is not a log of
QSOs.

- **The button**: on a page of PSK31, PSK63, Olivia (Contestia too) and JTTY, and of RTTY once it sends. It takes the
  DX call and the two RSTs the apps already keep (src/digi_qso.c, shared by them), the time, the frequency and the
  mode as the Log tab gives it, into the radio's log as JS8 does (`qso_log_record_create()` and
  `qso_log_record_save()`, `dialog_field_day_log()`; src/js8_window.c): so it shows on the Logs page and goes to
  Wavelog and Field Ops.
- **Only on a press** at first: the end of a QSO is hard to tell in a keyboard mode, so no offer at 73 or SK as JS8
  makes (the #55 reply of 29 October). The reporter cared most about the text and the reports, which the text log
  now keeps.

## CW Trainer with a paddle (#749)

On the X6200 and X6100, check Learn, Calls and Practice with a USB paddle, including a quick E after the prompt
and a call keyed back at a fixed speed. Each character should appear once even at the lowest KEY Volume.
Host tests only so far. Check which input NY7X uses. The KEY jack still needs the sidetone decoder. Direct
scoring there needs the base to report the keyer's marks and gaps. X6200 base 1.2.4-rfg9 reports TX through
the QSK delay, so that flag cannot time them.

## CW Trainer: the receiver turned down while it is open (#110)

Asked 2026-10-31 (joanpao, #110). The trainer leaves the receiver as it is in Learn, Practice and Calls, so the
band's noise plays under the side tone, and the trainer's decoder, which listens to the side tone to check the
keying, hears it too: while it waits for an answer, noise can come out as extra letters. The idea: the trainer turns
the RF gain down by itself while it is open and gives it back when it closes, as it already does with key train and
the mode (src/dialog_cw_trainer.c, `construct_cb()` and `destruct_cb()`). By hand today: RF gain to 0 before opening
it (the #110 reply of 31 October).

- **To check first, on both radios**: that the side tone stays as loud with the RF gain at 0 (the X6200's is made in
  the base and follows the volume) and that the decoder still hears it, in all three modes.
- **How**: given back on every exit, as key train is. The RF gain is a saved setting (`rfgain`, sent to the base by
  radio.c as `HW_RFG`): better to set the base's gain alone and leave the setting as it is, so a power-off with the
  trainer open doesn't leave the radio deaf at the next start. Meanwhile the S-meter's correction for the RF gain
  (src/smeter.c) and the browser panel's RF gain (`P_RFG`) should see the gain the user set.

## Winlink: VOACAP predictions in Pat's gateway list (#153)

Asked 2026-11-02 (km4gkd, #153). Pat's gateway list (the mailbox's Connect dialog) has a VOACAP column with each
gateway's predicted path quality; on the radio it stays hidden, because x6100-winlink sets Pat's `prediction` engine
to `disabled` (the image has no `voacapl`). The wish: that column on the radio, to choose a gateway and a frequency in
the field. For the reporter a minute or two for the list to fill in is fine, and so is a VOACAP server on the device
Winlink is used from (the #153 replies of 3 and 4 November).

- **How Pat predicts**: it writes a deck (method 30, the CCIR maps, 50 W: app/rmslist.go and
  internal/propagation/voacap/encode.go in Pat v1.0.1), runs `voacapl` with an itshfbc data tree once per gateway
  frequency, as many at a time as GOMAXPROCS (all four cores), and reads its printed listing. Its `voacap-api` engine
  POSTs the same deck to `<address>/predict` and reads the same listing back.
- **The engine**: `voacapl` is Fortran, which the radios' build does not compile. hfcast-engine
  (github.com/jonathanmcsweet/hfcast-engine, linked on #153 by doodlecomms, 5 November) is VOACAP translated into
  Rust (Apache-2.0, no dependencies, rust-version 1.87), checked cell by cell against the Fortran, with the
  coefficients compiled in through its `embedded-coefficients` feature (a build from the repository only) so no
  itshfbc tree; it covers method 30 with the CCIR maps. It would build with tools/xara's pinned Rust (1.99.1, armv7).
  It takes JSON (its `predict`) or a library call, not Pat's deck: a small program of ours on the library, Pat's deck
  in and the method-30 listing out (its `api::listing`), either as a `voacapl` for Pat's `voacap` engine or as a
  server on 127.0.0.1 for Pat's `voacap-api` engine, which needs no Pat patch.
- **Speed**: fewer workers than Pat's default, next to the GUI; a full gateway list measured on an X6100. A prediction
  must never disturb a Winlink session or the radio.
- **Power**: our Pat build predicts for the radio's 7 W at most instead of Pat's fixed 50 W, or the list looks better
  than the radio can do.
- **The data's status**: hfcast's own notes (NOTICE, docs/licence.md, embedded/README.md) leave the redistribution of
  the coefficient files partly open (CCIR Reports 322 and 340, which ITU-R Study Group 3 publishes "free from any
  copyright assertions", plus NTIA/ITS work). The same data comes in `voacapl`'s itshfbc, so either route ships it:
  settle it before an image carries it.
- **Then** x6100-winlink sets the engine when the program is in the image, instead of `disabled`.

## GSOC: the G90 driven from Xiegu's GSOC touchscreen head (this week, from cjlawson02's fork)

Planned 2026-11-16. cjlawson02's fork (cjlawson02/OpenX6X00, branch `gsoc/g90-probe`, 25 commits on our main of
about 13 Nov) runs OpenX6X00 on the GSOC head driving a G90 over its DE-9 cable: a third board next to the X6100 and
X6200 (`HW_BACKEND=g90`, `hw_g90`, a GSOC panel profile and `gsoc_input`). We take it in ourselves and credit them;
no pull request asked. What their branch has, to port onto main as it is then:

- **The board**: board.h ranges for the G90 body, the dialogs, F-bar and meter widths from `BOARD_DISP_W` (the GSOC
  panel is landscape, 1024 x 600), the rotary encoder (one detent one step), the clock tap opening APP, the boot
  animation centred, dimmer defaults, the shutdown pulse.
- **The link to the body**: their `libg90` library (github.com/cjlawson02/libg90, pinned by commit through
  FetchContent; check its licence and build it like our other libraries, not fetched at build time), the body's
  firmware profiles 1.78/1.81 picked from its replies, starting without the body and picking it up when it answers
  (`BOARD_BASE_DETACHABLE`, Connected/Disconnected by the S-meter).
- **Audio**: the head's codec unmuted, the headphones bit, the AF on the cabinet speaker through a loopback or an
  analog path (`G90_AF_ANALOG`), VOL on the body's VOL byte.
- **IQ and spectrum**: the IQ from the head's DMA buffer (`G90_IQ_MMAP`), the body band + codec skirts fuse
  (`G90_FUSE_IQ`) with its quickselect percentile.
- **Display speed**: DRM planes on the landscape panel with the strips on planes of their own, and the 3D waterfall
  drawn in columns and turned over in 64 x 64 tiles on a thread of its own (on the GSOC: the GUI from a full core to
  about 42 %; tools/d3_colmajor_test checks the pictures). Only landscape framebuffers take that path; the X6100 and
  X6200 (portrait, `BOARD_FB_ROTATE_90`) draw as today.
- **WiFi**: the head's WiFi is a USB adapter with no power pin; Off also disconnects it and turns autoconnect off,
  On asks NetworkManager to join again (the rfkill switch left that adapter dead until replugged).
- **Images and updates**: a buildroot tree for the GSOC (theirs or ours), its card image and update bundle, the
  model name in x6100-update and the web server, and an image level line in rootfs/usr/share/x6100/image-required.
- **Already on main** from that branch: dB <-> power without powf/log10f, and the paddle keyer's start after the
  settings (both 16 Nov).
- **Needs**: a GSOC head and a G90 on the bench.
