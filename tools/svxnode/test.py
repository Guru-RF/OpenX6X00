#!/usr/bin/env python3
"""The SvxLink repeater (#193) on a radio of the test's making (host.c) and a stand-in reflector on 127.0.0.1 that
sends what the real ones sent (reflector.py, recorded/). `python3 test.py [<test> ...]`; README.md says what is what.

SPDX-License-Identifier: LGPL-2.1-or-later
Copyright (c) 2026 Joeri Van Dooren ON6URE / Guru-RF
"""
import array
import concurrent.futures
import ctypes
import ctypes.util
import glob
import hashlib
import math
import os
import re
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from reflector import (AUTH, CA_BUNDLE, CHALLENGE, CSR, FLUSH, HEARTBEAT, LOGIN, NODE_INFO, PROTO_VER,  # noqa: E402
                       SELECT_TG, START_TLS, Authority, Reflector, bare, number, over, recorded, recorded_26)

RATE = 44100                                                    # the codec's
IN_THE_CLEAR = over(recorded("reflector-24.02.txt"), "N0AAA-1")     # 1.2 s of 1100 Hz, as 24.02 sent it
REFLECTOR_OVER = bare(IN_THE_CLEAR)
REFLECTOR_HZ, RECEIVER_HZ, TAIL_HZ = 1100, 700, 440
OFF_BANDS = "Only on 10 m, 8 m, 6 m and 4 m"
NOT_CONFIRMED = "the reflector's CA is not confirmed: check it below"
ANOTHER_CA = "the reflector has another CA than you confirmed: ask its sysop why"
NOT_THIS_CA = "the reflector sent another CA than the one confirmed"
TOO_OLD = "this reflector has no encryption: it needs SvxLink 25.05 or newer"

_opus = ctypes.CDLL(ctypes.util.find_library("opus"))
_opus.opus_decoder_create.restype = ctypes.c_void_p


def decode(packets):
    err = ctypes.c_int()
    d = ctypes.c_void_p(_opus.opus_decoder_create(16000, 1, ctypes.byref(err)))
    pcm, buf = array.array("h"), (ctypes.c_int16 * 1920)()
    for p in packets:
        n = _opus.opus_decode(d, p, len(p), buf, 1920, 0)
        assert n > 0, f"opus_decode: {n}"
        pcm.extend(buf[:n])
    _opus.opus_decoder_destroy(d)
    return pcm


def until(what, want, s=5):
    """what() has become want"""
    end = time.monotonic() + s
    while (got := what()) != want:
        assert time.monotonic() < end, f"{got}, not {want}"
        time.sleep(0.02)


def share(pcm, rate, hz):
    """How much of the sound is within some 20 Hz of hz, 0 to 1"""
    n, k = rate // 25, 2 * math.pi / rate
    on = whole = 0.0
    for at in range(0, len(pcm) - n + 1, n):
        block = pcm[at:at + n]
        energy = sum(x * x for x in block)
        if energy < n * 200 * 200:
            continue
        c = s = 0.0
        for i, x in enumerate(block):
            c += x * math.cos(k * hz * i)
            s += x * math.sin(k * hz * i)
        on += 2 * (c * c + s * s) / n
        whole += energy
    return on / whole if whole else 0.0


def loud_s(pcm, rate):
    """Seconds of it that are not silence"""
    n = rate // 50
    return sum(1 for at in range(0, len(pcm) - n + 1, n) if max(map(abs, pcm[at:at + n])) > 500) / 50


class Radio:
    """The harness, with its helper"""

    def __init__(self, folder):
        self.dir = os.path.join(folder, "radio")
        os.makedirs(self.dir)
        env = dict(os.environ, X6100_NODE_BIN=os.path.join(HERE, "build", "x6100-svxnode"))
        self.p = subprocess.Popen([os.path.join(HERE, "build", "host")], cwd=self.dir, env=env, stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=open(os.path.join(self.dir, "stderr"), "wb"))
        self.lines, self.more = [], threading.Condition()
        threading.Thread(target=self._read, daemon=True).start()
        pcm = decode([m[8:] for _, _, m in over(recorded("receiver.txt", "to"))[:-1]])
        up = array.array("h", (pcm[int(i * 16000 / RATE)] for i in range(int(len(pcm) * RATE / 16000) - 1)))
        with open(os.path.join(self.dir, "receiver.s16"), "wb") as f:
            up.tofile(f)

    def _read(self):
        for line in self.p.stdout:
            ms, _, text = line.decode().rstrip("\n").partition(" ")
            with self.more:
                self.lines.append((int(ms), text))
                self.more.notify_all()

    def do(self, command):
        """A command, its answer"""
        with self.more:
            answers = lambda: [t for _, t in self.lines if t.startswith("= ")]
            n = len(answers())
            self.p.stdin.write(command.encode() + b"\n")
            self.p.stdin.flush()
            assert self.more.wait_for(lambda: len(answers()) > n, 10), command
            return answers()[n][2:]

    def ok(self, *commands):
        for c in commands:
            r = self.do(c)
            assert r == "ok", f"{c}: {r}"

    def pki(self, port, host="127.0.0.1"):
        """The folder with a reflector's CA, made as an earlier connection would have"""
        folder = os.path.join(self.dir, "repeater", "pki", f"{host}_{port}")
        os.makedirs(folder, 0o700, exist_ok=True)
        return folder

    def set_up(self, port, password="lab-secret-1", host="127.0.0.1", ca=None):
        """ca: the SHA-256 the operator confirmed on an earlier day"""
        self.ok(f"set reflector {host}:{port}", "set talkgroup 8", f"set password {password}")
        if ca:
            self.pki(port, host)
            self.ok("confirm " + ca)

    def events(self, start):
        with self.more:
            return [(ms, t) for ms, t in self.lines if t.startswith(start)]

    def wait(self, start, n=1, s=15):
        """Until the nth event that starts so; its ms"""
        with self.more:
            hit = lambda: [ms for ms, t in self.lines if t.startswith(start)]
            assert self.more.wait_for(lambda: len(hit()) >= n, s), f"no \"{start}\" ({n}) in {s} s"
            return hit()[n - 1]

    def status(self, want, s=15):
        """Until the status is so"""
        end = time.monotonic() + s
        while not re.fullmatch(want, got := self.do("status")):
            assert time.monotonic() < end, f"status \"{got}\", not \"{want}\""
            time.sleep(0.05)

    def keyed(self):
        """The transmissions: (ms on, ms off or None)"""
        k = [(ms, t[4:]) for ms, t in self.events("key ")]
        assert [t for _, t in k] == ["on", "off"] * (len(k) // 2) + ["on"] * (len(k) % 2), k
        return [(k[i][0], k[i + 1][0] if i + 1 < len(k) else None) for i in range(0, len(k), 2)]

    def air(self, n):
        """The nth transmission's sound"""
        pcm = array.array("h")
        with open(os.path.join(self.dir, f"air-{n}.s16"), "rb") as f:
            pcm.frombytes(f.read())
        return pcm

    def helpers(self):
        """The helper's processes of this radio"""
        out = subprocess.run(["ps", "--ppid", str(self.p.pid), "-o", "pid=,args="], capture_output=True, text=True)
        return [x for x in out.stdout.splitlines() if x.strip()]

    def log(self):
        """The repeater's log"""
        return "".join(open(p, errors="replace").read() for p in glob.glob(self.dir + "/app_logs/*"))

    def end(self):
        self.p.stdin.close()
        rc = self.p.wait(15)
        with open(os.path.join(self.dir, "stderr"), errors="replace") as f:
            err = f.read()
        both = err + self.log()
        assert rc == 0, f"the radio ended with {rc}: {err[-1500:]}"
        assert "Sanitizer" not in both and "runtime error" not in both, both[-3000:]
        assert not self.events("audio to the codec"), "audio to the codec with the transmitter off"
        assert not self.events("speaker"), "the reflector's audio went to the speaker"
        assert not self.events("too much power"), "keyed with more power than the apps may use"


def never_both(radio, refl):
    """Not one packet of audio to the reflector while the radio transmitted, nor in the half second after"""
    for on, off in radio.keyed():
        during = [ms for ms, _ in refl.audio() if on + 200 < ms < (off or on + 1e9) + 500]
        assert not during, f"{len(during)} packets sent while it transmitted ({on}-{off})"


def is_reflector_over(radio, n):
    pcm = radio.air(n)
    assert share(pcm, RATE, REFLECTOR_HZ) > 0.75, f"on the air: {share(pcm, RATE, REFLECTOR_HZ):.2f} of it the over"
    assert 1.0 < loud_s(pcm, RATE) < 1.4, f"{loud_s(pcm, RATE)} s of the over on the air"


def is_receiver_message(refl, first=0):
    pcm = decode([p for _, p in refl.audio()[first:]])
    assert share(pcm, 16000, RECEIVER_HZ) > 0.75, f"to the reflector: {share(pcm, 16000, RECEIVER_HZ):.2f} of it"
    assert 0.6 < loud_s(pcm, 16000) < 1.0, f"{loud_s(pcm, 16000)} s of the message to the reflector"


def sent(refl, n):
    """The nth over to the reflector has ended"""
    until(lambda: len(refl.messages("udp", FLUSH)), n, 10)


def reflector_for(radio, mode, **kw):
    refl = Reflector(**kw)
    radio.set_up(refl.port, ca=refl.sha256())
    radio.ok("mode " + mode)
    assert refl.on.wait(10), f"not logged in: {refl.said} {refl.bad} {radio.do('status')}"
    radio.status(mode + " 1 .*")
    until(lambda: [m.hex() for _, m in refl.messages("tcp", SELECT_TG)], ["006a00000008"])
    return refl


# ---------- the tests

def transmit(radio, folder):
    """Transmit: the reflector's over goes on the air, whatever the receiver hears; the receiver goes nowhere"""
    refl = reflector_for(radio, "transmit")
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off")
    is_reflector_over(radio, 0)
    (on, off), = radio.keyed()
    assert off - on < 2500, f"{off - on} ms on the air for an over of 1220"
    radio.ok("hear receiver.s16")
    time.sleep(1.5)
    assert len(radio.keyed()) == 1, "the receiver keyed the transmitter"
    radio.ok("carrier 5000")
    time.sleep(0.4)
    start = time.monotonic() * 1000
    refl.replay(REFLECTOR_OVER)
    assert radio.wait("key on", 2) < start + 500, "the over waited for the receiver's carrier to go"
    radio.wait("key off", 2)
    is_reflector_over(radio, 1)
    time.sleep(2)
    assert not refl.audio(), "a transmit site sent its receiver to the reflector"
    return [refl]


def receive(radio, folder):
    """Receive: what the receiver hears goes to the reflector; nothing keys, not a carrier, not an over, not an ID"""
    radio.ok("par id_min 1")
    refl = reflector_for(radio, "receive")
    refl.replay(REFLECTOR_OVER)
    radio.ok("hear receiver.s16")
    sent(refl, 1)
    is_receiver_message(refl)
    radio.ok("carrier 3000")
    refl.replay(REFLECTOR_OVER, 2)
    sent(refl, 2)
    time.sleep(0.7)
    assert not radio.keyed(), "a receive site transmitted"
    return [refl]


def simplex(radio, folder):
    """Simplex: both, in turn; its own transmission is neither heard nor sent back"""
    refl = reflector_for(radio, "simplex")
    refl.lag = 1
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off")
    is_reflector_over(radio, 0)
    time.sleep(2.5)
    assert not refl.audio(), "it sent its own transmission back"
    radio.ok("hear receiver.s16")
    until(lambda: bool(refl.audio()), True)
    # While the station is still on: it waits for the frequency. The sound before its talker's name, as happens
    refl.replay(REFLECTOR_OVER[1:3] + REFLECTOR_OVER[:1] + REFLECTOR_OVER[3:])
    radio.wait("key off", 2)
    is_receiver_message(refl)
    is_reflector_over(radio, 1)
    time.sleep(2.5)
    n = len(refl.audio())
    radio.ok("hear receiver.s16")
    sent(refl, 2)
    is_receiver_message(refl, n)
    time.sleep(1.5)
    never_both(radio, refl)
    assert len(radio.keyed()) == 2, "it keyed for its own message to the reflector"
    assert "8:N0BBB" not in radio.log(), "it took itself for the station that talks"
    return [refl]


def off(radio, folder):
    """Off: all filled in, no connection, no packet, no key; switched off, at once"""
    refl = Reflector()
    radio.set_up(refl.port, ca=refl.sha256())
    radio.ok("hear receiver.s16", "carrier 1500")
    time.sleep(2)
    assert refl.connections == 0 and not refl.got and not radio.helpers(), "off, and it went to the network"
    for i, mode in enumerate(("transmit", "receive", "simplex")):
        radio.ok("mode " + mode)
        assert refl.on.wait(10), f"{mode}: not logged in"
        radio.status(mode + " 1 .*")
        if mode == "receive":
            radio.ok("carrier 4000")
            until(lambda: bool(refl.audio()), True)
            time.sleep(0.3)
        else:
            threading.Thread(target=refl.replay, args=(REFLECTOR_OVER,), daemon=True).start()
            radio.wait("key on", 1 if i == 0 else 2)
            time.sleep(0.3)
        radio.ok("mode off")
        t = time.monotonic() * 1000
        time.sleep(1.5)
        assert all(o and o < t + 400 for _, o in radio.keyed()), f"{mode} off, still on the air: {radio.keyed()} {t}"
        late = [m.hex() for ms, _, m in refl.got if ms > t + 400]
        assert not late and not refl.on.is_set(), f"{mode} off, and it still sent {late[:3]}"
        assert radio.do("status") == "off 0 " and not radio.helpers(), f"{mode}: the helper is still there"
        assert refl.connections == i + 1
    radio.ok("par slow 80", "mode transmit")
    assert refl.on.wait(10)
    radio.status("transmit 1 .*")
    n = len(radio.events("power"))
    refl.replay(REFLECTOR_OVER[:5])
    radio.wait("power", n + 1)              # a transmission on its way, not keyed yet
    radio.ok("mode off")
    time.sleep(0.5)
    assert len(radio.keyed()) == 2, "it keyed once it was off"
    return [refl]


def bands(radio, folder):
    """Off 10 m, 8 m, 6 m and 4 m, or without a transverter on 4 m, no mode starts, and it says why"""
    refl = Reflector()
    radio.set_up(refl.port, ca=refl.sha256())
    modes = ("transmit", "receive", "simplex")
    for hz in (0, 1840000, 7100000, 14200000, 21300000, 24950000, 27185000, 27999999, 29700001, 39999999, 45000001,
               49999999, 54000001, 69999999, 145500000):
        radio.ok(f"par freq_a {hz}")
        for mode in modes:
            assert (r := radio.do("mode " + mode)) == OFF_BANDS, f"{hz} {mode}: {r}"
    radio.ok("par freq_a 70200000")
    for mode in modes:
        assert radio.do("mode " + mode) == "On 4 m only through a transverter (Settings > General)"
    radio.ok("par xvtr 1", "par freq_a 70600000")       # the transverter covers it, 4 m does not
    assert radio.do("mode receive") == OFF_BANDS
    radio.ok("par outside 1", "par freq_a 27185000")    # TX outside ham bands is for the operator, not for this
    for mode in modes:
        assert radio.do("mode " + mode) == OFF_BANDS
    radio.ok("par freq_a 29600000", "par freq_b 14200000", "par split 1")
    for mode in ("transmit", "simplex"):
        assert (r := radio.do("mode " + mode)) != "ok" and "10 m, 8 m, 6 m" in r, r
    radio.ok("par split 0", "par no_tx 1")
    assert radio.do("mode transmit") == "No TX here: outside the TX ranges (Settings > TX Cal)"
    radio.ok("par no_tx 0")
    time.sleep(0.5)
    assert refl.connections == 0 and not radio.helpers() and not radio.keyed(), "refused, and it started"
    for hz in (28000000, 29700000, 40680000, 50150000, 53999000, 70000000, 70500000):
        radio.ok(f"par freq_a {hz}", "mode receive")
    assert refl.on.wait(10)
    radio.ok("mode off")
    return [refl]


def asks(radio, folder):
    """It starts with nothing left out: what is missing is named"""
    refl = Reflector()
    assert radio.do("status") == "off 0 "
    assert radio.do("mode receive") == "Set the reflector's address first"
    assert radio.do("status") == "off 0 Off: Set the reflector's address first"
    radio.ok(f"set reflector 127.0.0.1:{refl.port}")
    assert radio.do("status") == "off 0 ", "it still asks for what is set now"
    assert radio.do("mode receive") == "Set the talkgroup first"
    radio.ok("set talkgroup 8", "call ")
    assert radio.do("mode receive") == "Set the node callsign first"
    radio.ok("set callsign n0ccc-1", "par id_min 60")
    assert radio.do("mode transmit") == "Set your callsign first, it is sent as the CW ID"
    radio.ok("call N0CCC", "par squelch 0")
    for mode in ("receive", "simplex"):
        assert radio.do("mode " + mode) == "Set the squelch (SQL) first, it tells when a station is on"
    radio.ok("par squelch 20", "par mode 4")            # CW
    for mode in ("transmit", "simplex"):
        assert radio.do("mode " + mode) == "It transmits in LSB, USB, AM or FM only"
    for item, value in (("reflector", "a b"), ("reflector", "host:0"), ("reflector", "-x"), ("callsign", "../N0A"),
                        ("callsign", "ABC"), ("talkgroup", "0"), ("talkgroup", "8a"), ("talkgroup", "4294967296"),
                        ("password", "x" * 64)):
        assert radio.do(f"set {item} {value}") != "ok", f"{item} {value} taken"
    conf = os.path.join(radio.dir, "repeater", "repeater.conf")
    radio.ok("set password lab-secret-1")
    with open(conf) as f:
        assert f.read() == f"reflector=127.0.0.1:{refl.port}\ncallsign=N0CCC-1\ntalkgroup=8\npassword=lab-secret-1\n"
    assert stat.S_IMODE(os.stat(conf).st_mode) == 0o600 and stat.S_IMODE(os.stat(os.path.dirname(conf)).st_mode) == 0o700
    assert refl.connections == 0 and not radio.helpers()
    return [refl]


def leaves(radio, folder):
    """Tuned off the bands in the middle of a transmission: unkeyed at once, off, and it says why, in Settings until
    the next choice"""
    refl = reflector_for(radio, "transmit")
    threading.Thread(target=refl.replay, args=(REFLECTOR_OVER, 2), daemon=True).start()
    radio.wait("key on")
    time.sleep(0.5)
    radio.ok("par freq_a 14200000")
    t = time.monotonic() * 1000
    assert radio.wait("key off") < t + 400
    radio.wait("say Repeater off: " + OFF_BANDS)
    time.sleep(1)
    assert radio.do("status") == "off 0 Off: " + OFF_BANDS
    assert not refl.on.is_set() and len(radio.keyed()) == 1
    radio.ok("par freq_a 29600000")
    time.sleep(0.5)
    assert radio.do("status").startswith("off 0 "), "it came back on by itself"
    radio.ok("mode off")
    assert radio.do("status") == "off 0 "
    return [refl]


def operator(radio, folder):
    """The operator's PTT, by the key or CAT: unkeyed at once, the rest of the over not sent, nothing to the reflector"""
    refl = reflector_for(radio, "simplex")
    for i, key in enumerate(("ptt", "cat", "ptt", "cat")):
        threading.Thread(target=refl.replay, args=(REFLECTOR_OVER,), daemon=True).start()
        radio.wait("key on", i + 1)
        time.sleep(0.2 + 0.005 * i)
        radio.ok(key + " press")
        t = time.monotonic() * 1000
        assert radio.wait("key off", i + 1) < t + 400
        radio.ok("carrier 500")
        time.sleep(0.7)
        radio.ok(key + " release")              # the over is still on
        time.sleep(1.3)
        assert len(radio.keyed()) == i + 1, f"the rest of the over was keyed after the operator's ({key} {i})"
    assert not refl.audio(), "the operator's own transmission went to the reflector"
    radio.status("simplex 1 .*")
    return [refl]


def listen_only(radio, folder):
    """A receive-only window blocks the current over without disabling the next one"""
    refl = reflector_for(radio, "transmit")
    for window in ("practice", "sdr"):
        radio.ok(window + " on")
        refl.replay(REFLECTOR_OVER)
        time.sleep(0.5)
        radio.status("transmit 1 .*", 1)
        radio.ok(window + " off")
        time.sleep(0.5)
        assert not radio.keyed(), "a blocked over was keyed or replayed"
        assert "stopped the transmission" not in radio.log()
    # A hold appearing during TX preparation, already lifted when the worker checks the result.
    radio.ok("hold_at_key")
    refl.replay(REFLECTOR_OVER)
    radio.wait("held at key")
    time.sleep(0.5)
    radio.status("transmit 1 .*", 1)
    assert not radio.keyed()
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off")
    is_reflector_over(radio, 0)
    return [refl]


def practice_relay(radio, folder):
    """An unavailable Mic Shy window leaves the receiver and squelch with the active relay"""
    refl = reflector_for(radio, "simplex")
    radio.ok("hear receiver.s16")
    until(lambda: bool(refl.audio()), True)
    radio.ok("practice on")
    until(lambda: len(refl.messages("udp", FLUSH)), 1, 4)
    is_receiver_message(refl)
    radio.ok("practice off")
    radio.status("simplex 1 .*")
    assert not radio.keyed()
    return [refl]


def stopped(radio, folder):
    """The SWR protection stops a transmission: off, says why; turned on again, however soon, it stays on"""
    refl = reflector_for(radio, "transmit")
    for i, later in enumerate((0.01, 1)):       # its helper is still ending; it has ended
        threading.Thread(target=refl.replay, args=(REFLECTOR_OVER,), daemon=True).start()
        radio.wait("key on", i + 1)
        time.sleep(0.2)
        radio.ok("swr")
        radio.wait("say Repeater off: The radio stopped the transmission", i + 1)
        time.sleep(later)
        refl.on.clear()
        radio.ok("mode transmit")
        assert refl.on.wait(10)
        time.sleep(0.6)
        radio.status("transmit 1 .*", 1)
    return [refl]


def limit(radio, folder):
    """An over past the time limit is cut, and not keyed again before the next one"""
    radio.ok("par limit 2")
    refl = reflector_for(radio, "transmit")
    long = [x for x in REFLECTOR_OVER if x[1] == "udp" and number(x[2]) != FLUSH]
    refl.replay(REFLECTOR_OVER[:1])
    refl.replay(long, 3)
    refl.replay([(0, k, m) for _, k, m in REFLECTOR_OVER[-3:]])
    time.sleep(1.5)
    (on, end), = radio.keyed()
    assert 1900 < end - on < 2700, f"{end - on} ms on the air with a limit of 2 s"
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off", 2)
    return [refl]


def ident(radio, folder):
    """The CW ID ends the first transmission; a switch to Receive owes the frequency none"""
    radio.ok("par id_min 1")
    refl = reflector_for(radio, "transmit")
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off")
    pcm = radio.air(0)
    keying = share(pcm[-2 * RATE:], RATE, 800)          # a dot ends within a block: not all of one is the tone
    assert keying > 0.6 and share(pcm[-2 * RATE:], RATE, REFLECTOR_HZ) < 0.1, f"no ID at the end: {keying:.2f}"
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off", 2)
    is_reflector_over(radio, 1)
    radio.ok("mode receive")
    time.sleep(2)
    assert len(radio.keyed()) == 2, "an ID keyed in Receive"
    radio.status("receive 1 .*")
    assert refl.connections == 1, "the change of mode went to the reflector"
    return [refl]


def lost(radio, folder):
    """The line lost in the middle of an over: unkeyed, back by itself, the next over goes out"""
    refl = reflector_for(radio, "transmit")
    threading.Thread(target=refl.replay, args=(REFLECTOR_OVER,), daemon=True).start()
    radio.wait("key on")
    time.sleep(0.4)
    refl.drop()
    t = time.monotonic() * 1000
    assert radio.wait("key off") < t + 500
    assert refl.on.wait(10), "not back"
    radio.status("transmit 1 .*")
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off", 2)
    is_reflector_over(radio, 1)
    return [refl]


def password(radio, folder):
    """A wrong password: said, nothing keyed; the right one typed while it runs: on, and nobody else's audio keys it"""
    refl = Reflector()
    radio.set_up(refl.port, "wrong", ca=refl.sha256())
    radio.ok("mode simplex", "carrier 1000")
    radio.status("simplex 0 .*denied.*")
    until(lambda: refl.said, ["ca", "csr", "denied N0BBB"])
    assert not refl.audio() and not radio.keyed()
    args = " ".join(radio.helpers())
    assert "x6100-svxnode" in args and "wrong" not in args, args
    radio.ok("mode transmit", "set password lab-secret-1")
    assert refl.on.wait(10)
    radio.status("transmit 1 127.0.0.1, talkgroup 8")
    assert "conn connected" in radio.log()
    assert "wrong" not in radio.log() and "lab-secret-1" not in radio.log(), "a password in the log"

    # From the reflector's address, while a station talks by its word: an over as protocol 2 took it, in the clear with
    # the client's id, and one without the key
    refl.replay(REFLECTOR_OVER[:1])
    refl.forge([m[:2] + struct.pack(">HH", refl.client_id, n) + m[6:]
                for n, (_, k, m) in enumerate(IN_THE_CLEAR) if k == "udp"])
    refl.forge([bytes(4) + os.urandom(8) + m for _, k, m in REFLECTOR_OVER if k == "udp"])
    time.sleep(0.5)
    assert not radio.keyed(), "a stranger's audio went on the air"
    refl.replay(REFLECTOR_OVER)
    radio.wait("key off")
    is_reflector_over(radio, 0)
    refl.forge(list(refl.sealed))                   # the reflector's own, heard on the way and sent again
    time.sleep(0.7)
    assert len(radio.keyed()) == 1, "an over went on the air a second time"
    return [refl]


def login(radio, folder):
    """What it says to log in is, byte for byte, what the real reflector took"""
    refl = Reflector()
    radio.set_up(refl.port, ca=refl.sha256())
    radio.ok("mode receive")

    def same(m):
        """Without what is new in each login: the request's PEM, the audio's key"""
        if number(m) == NODE_INFO:
            m = m[:4] + bytes(6) + m[10:12] + bytes(16) + m[28:]
        return (m[:2] if number(m) == CSR else m).hex()

    real = [same(m) for _, k, m in recorded("password-26.05.txt", "to") if k == "tcp"]
    until(lambda: [same(m) for _, k, m in list(refl.got) if k == "tcp" and number(m) != HEARTBEAT], real)
    assert refl.on.wait(10) and refl.messages("udp", HEARTBEAT)
    return [refl]


def certificate(radio, folder):
    """No password: the request, the sysop's signature, the login; overs both ways under the UDP's cipher"""
    refl = Reflector(Authority(os.path.join(folder, "ca")))
    radio.set_up(refl.port, "", "localhost", refl.sha256())
    radio.ok("mode simplex")
    radio.status("simplex 0 waiting for the reflector's sysop to sign the certificate of N0BBB")
    until(lambda: refl.said, ["ca", "csr"])         # no password: the challenge that follows is not answered
    pki = glob.glob(os.path.join(radio.dir, "repeater", "pki", "*"))
    assert len(pki) == 1 and all(stat.S_IMODE(os.stat(f).st_mode) == 0o600 for f in glob.glob(pki[0] + "/*")), pki
    refl.signs = True
    radio.ok("mode off", "mode simplex")            # not the minute it waits between two tries
    assert refl.on.wait(15), f"{refl.said} {refl.bad} {radio.do('status')}"
    radio.status("simplex 1 localhost, talkgroup 8")
    assert refl.said[2:] == ["csr", "certificate N0BBB", "login"], refl.said
    message = over(recorded_26(), "N0BBB-1")
    refl.replay([(ms, k, m.replace(b"\0\x07N0BBB-1", b"\0\x07N0DDD-1")) for ms, k, m in message])
    radio.wait("key off")
    pcm = radio.air(0)
    assert share(pcm, RATE, 800) > 0.75 and 0.7 < loud_s(pcm, RATE) < 1.1, f"{share(pcm, RATE, 800)} {loud_s(pcm, RATE)}"
    time.sleep(0.8)                                 # the link's hold after a transmission
    radio.ok("hear receiver.s16")
    sent(refl, 1)
    is_receiver_message(refl)
    never_both(radio, refl)
    return [refl]


def nothing_given(refl):
    """A reflector whose CA nobody confirmed was told the protocol's version, and no more"""
    assert refl.types() == {("tcp", PROTO_VER)}, f"it was given {refl.types()}"


def other_ca(radio, folder):
    """A reflector gets nothing from us before the operator confirms its CA, nor does another one that comes after it"""
    refl = Reflector(Authority(os.path.join(folder, "ca")))
    refl.signs = True
    own, other = refl.authority, Authority(os.path.join(folder, "other"))
    mine, theirs = (hashlib.sha256(a.bundle).hexdigest() for a in (own, other))
    kept = os.path.join(radio.pki(refl.port, "localhost"), "ca-bundle.crt")
    with open(kept, "wb") as f:
        f.write(own.bundle)                         # by a build that asked nobody: it counts for nothing
    radio.set_up(refl.port, "", "localhost")
    radio.ok("carrier 1500")
    # TLS started, or a CA sent, without a word of what it is: neither gets past the operator
    for refl.unasked, why in ((struct.pack(">H", START_TLS), "the encrypted connection cannot be set up"),
                              (struct.pack(">HH", CA_BUNDLE, len(own.bundle)) + own.bundle, NOT_THIS_CA)):
        radio.ok("mode off", "mode receive")
        radio.status("receive 0 " + re.escape(why))
    refl.unasked = None
    assert radio.do("ca") == "- -"
    radio.ok("mode off", "mode receive")
    radio.status("receive 0 " + re.escape(NOT_CONFIRMED))
    assert radio.do("ca") == mine + " -"
    # The address set again and the repeater turned on again are not the operator's word for a CA
    for n, again in enumerate((f"set reflector localhost:{refl.port}", "mode off"), refl.connections + 1):
        radio.ok(again, "mode receive")
        until(lambda: refl.connections, n)
        until(lambda: radio.do("ca"), mine + " -")
    for wrong in ("", "0" * 63, "0" * 65, "g" * 64, mine.upper(), mine[:-1] + "\t"):
        assert radio.do("confirm " + wrong) != "ok", f"\"{wrong}\" taken for a SHA-256"
    assert radio.do("ca") == mine + " -"
    assert mine in radio.log(), "it is not in the log, to be copied from there"
    nothing_given(refl)
    radio.ok("confirm " + mine)
    assert refl.on.wait(15), f"{refl.said} {radio.do('status')}"
    radio.status("receive 1 .*")
    assert radio.do("ca") == "- " + mine

    def turn_on(authority, status, impostor=False, claim=None, bundle=None):
        radio.ok("mode off")
        until(refl.on.is_set, False)
        refl.authority, refl.impostor, refl.claim, refl.bundle = authority, impostor, claim, bundle
        refl.said.clear()
        refl.got.clear()
        radio.ok("mode receive")
        radio.status("receive " + status)

    def refused(why, **kw):
        turn_on(other, "0 " + re.escape(why), True, **kw)
        given = [m.hex()[:40] for what in (AUTH, CSR, NODE_INFO) for _, m in refl.messages("tcp", what)]
        assert not given and not refl.messages("udp", 1), f"it gave {given} to a reflector it does not know"

    refused(ANOTHER_CA)
    assert radio.do("ca") == f"{theirs} {mine}"
    turn_on(own, "1 .*")
    assert radio.do("ca") == "- " + mine, "the stranger's CA is still there, to be confirmed by accident"
    # It says that it has the confirmed CA, which anybody can ask the reflector for
    refused("the reflector's certificate is not from the CA it says it has", claim=own.bundle)
    os.unlink(kept)
    refused(NOT_THIS_CA, claim=own.bundle, bundle=other.bundle)
    turn_on(own, "1 .*")
    refused(ANOTHER_CA)
    radio.ok("carrier 1500", f"set reflector localhost:{refl.port}")        # the address again: no word for a CA
    until(lambda: radio.do("ca"), f"{theirs} {mine}")
    time.sleep(1)
    assert not refl.messages("tcp", CSR) and not refl.messages("udp", 1)
    refl.impostor = False                           # the sysop's own new one, after all
    radio.ok("confirm " + theirs)
    assert refl.on.wait(15), refl.said
    radio.status("receive 1 .*")
    assert radio.do("ca") == "- " + theirs
    # The sysop adds a certificate to the bundle: the reflector still proves the confirmed one, so nobody is asked
    turn_on(other, "1 .*", bundle=other.bundle + own.bundle)
    assert radio.do("ca") == "- " + theirs
    return [refl]


def old(radio, folder):
    """A reflector without encryption (24.02), or one that asks for the password before it: refused, no login"""
    for refl, said in ((Reflector(old=True), "downgrade"), (Reflector(), "unasked")):
        refl.unasked = LOGIN[CHALLENGE]
        for n, given in enumerate(("lab-secret-1", ""), 1):
            radio.ok("mode off")
            radio.set_up(refl.port, given, ca=refl.sha256())
            radio.ok("mode receive")
            until(lambda: refl.said, [said] * n)
            radio.status("receive 0 " + re.escape(TOO_OLD))
        nothing_given(refl)
        refl.close()
        assert not refl.bad, refl.bad
    return []


TESTS = [simplex, off, receive, ident, transmit, limit, certificate, lost, stopped, other_ca, operator, leaves, bands,
         asks, password, login, old, listen_only, practice_relay]


def run(test):
    folder = tempfile.mkdtemp(prefix="svxnode-")
    radio = Radio(folder)
    start = time.monotonic()
    try:
        refls = test(radio, folder)
        radio.end()
        for r in refls:
            r.close()
            assert not r.bad, f"not as a node of SvxLink's: {r.bad}"
        shutil.rmtree(folder)
        return test, time.monotonic() - start, None
    except Exception:                                   # noqa: BLE001  said with what the radio did
        radio.p.kill()
        log = "\n".join(f"    {ms} {t}" for ms, t in radio.lines[-30:])
        return test, time.monotonic() - start, f"{traceback.format_exc()}  {folder}\n{log}"


def main():
    names = {t.__name__: t for t in TESTS}
    tests = [names[n] for n in sys.argv[1:]] or TESTS
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for test, s, why in pool.map(run, tests):
            print(f"{'ok  ' if not why else 'FAIL'} {test.__name__:12} {s:5.1f} s  {test.__doc__}", flush=True)
            if why:
                failed += 1
                print(why)
    print(f"{len(tests) - failed} of {len(tests)} passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
