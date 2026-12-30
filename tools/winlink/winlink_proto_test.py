#!/usr/bin/env python3
"""Host test of the Winlink modem socket (src/winlink.c), protocol versions 1 and 2.

Starts winlink_host (src/winlink.c on the stubs, its receiver a 1 kHz tone) and speaks to it as a modem does:
ardopcf's version 1 (12000 Hz, keys of 30 s) and version 2 (the rate and the longest key in the hello). For each:
the receiver's R messages (their size, how many a second, the tone in them: the GUI records at the session's
rate), a transmission of a 1 kHz tone (what the player got: as long as what was sent and still 1 kHz, so it
was resampled from the session's rate), the key limit, the hellos refused (rate, version), messages before
the hello (ignored) and a second hello (ignored). XARA's way of sending (its x6x00 backend, tools/xara): the audio
in 10 ms T messages on the wall clock, none ahead of it, the first right after P 1, silence to the end of its PTT
tail, then P 0: played whole. A digital app opened during a key: stopped, the next key
refused. An SWR trip during a key: the hold on that band and near its frequency, another band keys (#147); one
counted as a key ends is that key's, one counted seconds later another transmission's, no hold. And the radio
file the Winlink page reads: the digital cap and the supply and transverter limits. APP > Mail's Connect, step
by step (#322), and its Listen (#357): the listen file Pat reads, kept fresh while the app looks each second, gone
when listening ends, what ends it and what refuses it, a call answered only where it listens, none as it ends, and
a file a GUI before left behind gone as the GUI starts. And the mode a connection leaves the radio in (#466): the one
from before it, not the USB-D it was made in, however it began and ended.
Prints PROTO OK at the end; exits 1 at the first failure.
Run from `make` (make test).
"""

import array
import atexit
import json
import os
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
HDR = struct.Struct("=BBH")
PLAY_RATE = 44100
RADIO_FILE = os.path.join(HERE, "build", "radio")     # WINLINK_RADIO_FILE in stub_env.h, from HERE
LISTEN_FILE = os.path.join(HERE, "build", "listen")   # WINLINK_LISTEN_FILE


def fail(msg):
    print("FAIL:", msg)
    sys.exit(1)


def check(cond, msg):
    if not cond:
        fail(msg)
    print("  ok:", msg)


def tone_hz(samples, rate):
    """The tone's frequency from its zero crossings, the first and last 50 ms left out."""
    cut = rate // 20
    s = samples[cut:len(samples) - cut]
    if len(s) < rate // 10:
        return 0.0
    crossings = sum(1 for a, b in zip(s, s[1:]) if (a < 0) != (b < 0))
    return crossings / 2 / (len(s) / rate)


class Host:
    """winlink_host on its own socket, its log and what it played in a temporary directory."""

    def __init__(self, tmp, name="a", rig_port=14532, env=None):
        self.sock = os.path.join(tmp, name + ".sock")
        self.played = os.path.join(tmp, name + ".played")
        self.log = os.path.join(tmp, name + ".log")
        self.app = os.path.join(tmp, name + ".app")
        self.swr = os.path.join(tmp, name + ".swr")
        self.swr_late = os.path.join(tmp, name + ".swr_late")
        self.rig_port = rig_port
        env = dict(os.environ, WL_SOCK=self.sock, WL_RIG_PORT=str(rig_port), WL_PLAYED=self.played, WL_TONE="1000",
                   WL_APP=self.app, WL_SWR=self.swr, WL_SWR_LATE=self.swr_late, **(env or {}))
        # here: the radio file is build/radio (stub_env.h)
        self.p = subprocess.Popen([os.path.join(HERE, "winlink_host")], env=env, stderr=open(self.log, "w"), cwd=HERE)
        for _ in range(100):
            if os.path.exists(self.sock):
                return
            time.sleep(0.05)
        fail("winlink_host made no socket")

    def text(self):
        with open(self.log) as f:
            return f.read()

    def wait_log(self, text, count=1, timeout=5.0):
        end = time.time() + timeout
        while time.time() < end:
            if self.text().count(text) >= count:
                return True
            time.sleep(0.05)
        return False

    def open_app(self, name):
        """The digital app the GUI has open (main_screen_digital_app), None for none"""
        if name is None:
            os.remove(self.app)
            return
        with open(self.app + ".tmp", "w") as f:
            f.write(name)
        os.rename(self.app + ".tmp", self.app)

    def swr_trip(self):
        """The SWR protection stops the key on the air now, or the next one (WL_SWR)"""
        open(self.swr, "w").close()

    def swr_trip_late(self):
        """A trip the GUI counts at its next look, outside any key (WL_SWR_LATE)"""
        open(self.swr_late, "w").close()

    def tune(self, hz):
        """Pat's QSY through the rigctld: its answer, "RPRT 0" once the radio is there"""
        with socket.create_connection(("127.0.0.1", self.rig_port), timeout=3) as s:
            s.sendall(f"F {hz}\n".encode())
            return s.recv(64).decode().strip()

    @staticmethod
    def radio():
        """The radio file's lines, {} while there is none"""
        try:
            with open(RADIO_FILE) as f:
                return dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
        except FileNotFoundError:
            return {}

    def wait_radio(self, want, timeout=5.0):
        """Whether the radio file (the Winlink page's) came to have the values in want, a dict of its lines, and
        those lines as last read"""
        end, radio = time.time() + timeout, {}
        while time.time() < end:
            radio = self.radio()
            if all(radio.get(k) == v for k, v in want.items()):
                break
            time.sleep(0.1)
        got = {k: radio.get(k) for k in want}
        return got == want, got

    def played_count(self):
        try:
            with open(self.played + ".log") as f:
                return len(f.readlines())
        except FileNotFoundError:
            return 0

    def wait_played(self, count, timeout=15.0):
        """The transmission number count once it ended: its samples and whether it was stopped."""
        end = time.time() + timeout
        while time.time() < end:
            if self.played_count() >= count:
                with open(self.played + ".log") as f:
                    stopped = f.readlines()[count - 1].split()[3] == "1"
                a = array.array("h")
                with open(self.played, "rb") as f:
                    a.frombytes(f.read())
                return a, stopped
            time.sleep(0.05)
        fail(f"no transmission number {count} within {timeout} s")

    def stop(self):
        self.p.kill()
        self.p.wait()


class Modem:
    """A modem's end of the socket."""

    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET)
        self.s.connect(path)

    def send(self, kind, arg=0, samples=()):
        self.s.send(HDR.pack(ord(kind), arg, len(samples)) + array.array("h", samples).tobytes())

    def recv(self, timeout):
        """One message (kind, arg, samples), None when nothing came, b'' when the GUI closed."""
        self.s.settimeout(timeout)
        try:
            m = self.s.recv(65536)
        except socket.timeout:
            return None
        if not m:
            return b""
        kind, arg, n = HDR.unpack_from(m)
        a = array.array("h")
        a.frombytes(m[HDR.size:])
        return chr(kind), arg, a

    def closed(self, timeout):
        """True when the GUI closes the connection within timeout, what it sent before read and dropped."""
        end = time.time() + timeout
        while time.time() < end:
            m = self.recv(max(0.01, end - time.time()))
            if m == b"":
                return True
            if m is None:
                return False
        return False

    def receiver(self, seconds):
        """The R messages of `seconds`: how many, the sizes seen, all their samples."""
        sizes, samples, msgs = set(), array.array("h"), 0
        end = time.time() + seconds
        while time.time() < end:
            m = self.recv(0.2)
            if m == b"":
                fail("the GUI closed the connection")
            if m and m[0] == "R":
                msgs += 1
                sizes.add(len(m[2]))
                samples.extend(m[2])
        return msgs, sizes, samples

    def transmit(self, rate, seconds, hz=1000.0, amplitude=10000):
        """P 1, a tone in 20 ms T messages on the wall clock and 100 ms ahead of it (as ardopcf), P 0."""
        import math
        block = rate // 50
        total = int(rate * seconds)
        tone = [int(amplitude * math.sin(2 * math.pi * hz * i / rate)) for i in range(total)]
        self.send("P", 1)
        t0, sent = time.time(), 0
        while sent < total:
            if sent < (time.time() - t0) * rate + rate // 10:
                self.send("T", 0, tone[sent:sent + block])
                sent += block
            else:
                time.sleep(0.005)
        self.send("P", 0)

    def transmit_xara(self, seconds, tail=0.02, hz=1000.0, amplitude=10000):
        """As XARA's --audio x6x00 sends at 12000 Hz: P 1, then its audio loop's 10 ms blocks as T messages of 120
        samples when they are due and not before (its first block was held for the P 1 and comes with it),
        silence for its PTT tail, P 0"""
        import math
        rate, block = 12000, 120
        total, quiet = int(rate * seconds), int(rate * tail)
        audio = [int(amplitude * math.sin(2 * math.pi * hz * i / rate)) for i in range(total)] + [0] * quiet
        self.send("P", 1)
        t0, sent = time.time(), 0
        while sent < len(audio):
            if sent <= (time.time() - t0) * rate:
                self.send("T", 0, audio[sent:sent + block])
                sent += block
            else:
                time.sleep(0.002)
        self.send("P", 0)

    def close(self):
        self.s.close()


def session(host, gone):
    """Waits until the GUI has seen `gone` clients leave."""
    if not host.wait_log("the modem gone", gone):
        fail("the GUI did not see the modem go")


def preset_steps(tmp):
    """winlink_host with WL_PRESET: winlink_preset(), winlink_preset_at() and winlink_preset_back() as APP > Mail
    calls them, from 14.105 MHz in CW; a line a step (stubs.c, preset_steps)"""
    env = dict(os.environ, WL_PRESET="1", WL_SOCK=os.path.join(tmp, "p.sock"), WL_RIG_PORT="14539",
               WL_APP=os.path.join(tmp, "p.app"))
    p = subprocess.run([os.path.join(HERE, "winlink_host")], env=env, cwd=HERE, stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, text=True, timeout=60)
    step = {}
    for line in p.stdout.splitlines():
        name, _, rest = line.partition(" ")
        kv, _, why = rest.partition(" why=")
        step[name] = dict(f.split("=", 1) for f in kv.split())
        step[name]["why"] = why
    check(p.returncode == 0 and len(step) == 24, f"every step ran ({len(step)} lines)")

    def at(name, ok, freq, there, **more):
        s = step.get(name, {})
        want = {"ok": ok, "freq": str(freq), "at": there, **{k: str(v) for k, v in more.items()}}
        return {k: s.get(k) for k in want} == want

    check(at("first", "1", 7101500, "1", mode="USB-D", keyed=0, busy=0),
          f"the first press: on the gateway's 7.101.5 MHz in USB-D, nothing keyed, no connection for TUNE to wait "
          f"for ({step.get('first')})")
    check(at("other", "1", 10145000, "1") and at("other-first", "1", 10145000, "0"),
          "another gateway: tuned there, the first one's press does not count for it")
    check(at("back", "1", 14105000, "0"), "no call after all: back on 14.105 MHz, where the radio was at first")
    check(at("turned", "1", 7050000, "0") and at("turned-back", "1", 7050000, "0"),
          "the dial turned after the first press: the next press tunes again, and leaving keeps the dial")
    check(at("app", "0", 7050000, "0", why="FT8 is open, close it"), "an app open: not tuned, and why")
    check(at("far", "0", 7050000, "0", why="not a frequency the radio can tune"), "99 MHz: not tuned, and why")
    check(at("air", "1", 7101500, "1", keyed=1) and at("air-over", "1", 14105000, "0", keyed=0),
          "the way back asked during the modem's last frame: made once the radio is off the air")
    check(at("again", "1", 7101500, "1") and at("pat-qsy", "1", 7101500, "1", why="RPRT 0")
          and at("pat-back", "1", 7101500, "1", why="RPRT 0") and at("over", "1", 14105000, "0"),
          "the second press: Pat's QSY finds the radio there, its tune back leaves it there, then back on "
          "14.105 MHz")
    soon = "Pat just tuned the radio for a connection, try again in a moment"
    check(at("pat-soon", "0", 14105000, "0", why=soon),
          "a first press within 4 s of a tune of Pat's (a connection begins, Pat not dialing yet): the radio stays")
    check(at("web-press", "0", 7101500, "0", why=soon),
          "a first press for another gateway as the web mailbox's connection begins: the radio is not moved under it")
    check(at("retry", "1", 14105000, "0"),
          "the same gateway again 4 s later: Pat's tune of the last connection does not keep the way back")
    check(at("web", "1", 7101500, "0", why="RPRT 0"),
          "a connection from the web mailbox on that frequency after the first press: the radio is left to it")
    check(at("air-first", "0", 14105000, "0", why="the radio is on the air"), "on the air: no first press")
    check(at("stay", "1", 7101500, "0", mode="USB-D", keyed=0) and at("stay-back", "1", 7101500, "0", mode="USB-D"),
          f"After call: Stay (#336): the radio is left on the gateway's 7.101.5 MHz in USB-D, and a way back asked "
          f"later moves nothing ({step.get('stay')}, {step.get('stay-back')})")
    check(at("stay-again", "1", 7101500, "1") and at("stay-home", "1", 7101500, "0"),
          "Stay: a press there is a first one again, and going back from it is to that frequency")
    check(at("stay-air", "1", 7101500, "0", keyed=0),
          "Stay as the modem's last frame is on the air: still there once it is over")


def monitor_steps(tmp):
    """The same Mercury report with Mail Listen's saved switch off, then on."""
    switch = os.path.join(tmp, "monitor")
    host = Host(tmp, "monitor", rig_port=14546, env={"WL_MONITOR": switch})
    try:
        m = Modem(host.sock)
        m.send("H", 2, [8000, 40])

        def request(on):
            end = time.time() + 3
            while time.time() < end:
                msg = m.recv(0.2)
                if msg and msg[0] == "R" and bool(msg[1]) == on:
                    return msg[1]
            fail(f"no receiver packet with Monitor on={on}")

        def report(tag, frame):
            line = f"MONITOR DATAC16 {frame} SNR=-3.0\r".encode()
            m.send("M", tag, struct.unpack("=64h", line.ljust(128, b"\0")))

        call = "CALL FROM=PA3AKC BW=2300 SID=5"
        request(False)
        report(1, call)
        check(not host.wait_log("Heard:", timeout=0.3), "Monitor defaults off, a report leaves Listen unchanged")
        open(switch, "w").close()
        tag = request(True)
        report(tag, call)
        check(host.wait_log("Heard: PA3AKC CALL\n"), "Monitor on, Listen shows the caller")
        report(tag, "CQ FROM=N0AAA-1 BW=500")
        check(host.wait_log("Heard: N0AAA-1 CQ    PA3AKC CALL\n"), "a CQ beside the last caller")
        report(tag, "ACCEPT BW=500 SID=5 START=2")
        report(tag, "CALL FROM=?")
        report(tag, "CALL FROM=FOO#123 BW=500")
        check(not host.wait_log("Heard:", count=3, timeout=0.3), "no station inferred or markup displayed")
        os.remove(switch)
        request(False)
        check(host.wait_log("Heard: \n"), "Monitor off clears Listen")
        open(switch, "w").close()
        check(request(True) != tag, "a fresh monitor id")
        report(tag, call)
        check(not host.wait_log("Heard:", count=4, timeout=0.3) and host.played_count() == 0,
              "late reports ignored, nothing keyed")
        m.close()
    finally:
        host.stop()


def listen_steps(tmp):
    """winlink_host with WL_LISTEN: winlink_listen_start(), _keep() and _stop() as APP > Mail's Listen calls them, and a
    modem of its own on the socket keying as calls come in; a line a step (stubs.c, listen_steps)"""
    env = dict(os.environ, WL_LISTEN="1", WL_SOCK=os.path.join(tmp, "l.sock"), WL_RIG_PORT="14542",
               WL_APP=os.path.join(tmp, "l.app"))
    env.pop("WL_TX_NO", None)
    p = subprocess.run([os.path.join(HERE, "winlink_host")], env=env, cwd=HERE, stdout=subprocess.PIPE,
                       stderr=subprocess.DEVNULL, text=True, timeout=120)
    step = {}
    for line in p.stdout.splitlines():
        name, _, rest = line.partition(" ")
        kv, _, why = rest.partition(" why=")
        step[name] = dict(f.split("=", 1) for f in kv.split())
        step[name]["why"] = why
    check(p.returncode == 0 and len(step) == 25, f"every step ran ({len(step)} lines)")

    def at(name, ok, hz, file, **more):
        s = step.get(name, {})
        want = {"ok": ok, "hz": str(hz), "file": file, **{k: str(v) for k, v in more.items()}}
        return {k: s.get(k) for k in want} == want

    check(at("start", "1", 7101500, "ardop", fresh=1, mode="USB-D"),
          f"Listen in CW on 7.101.5 MHz: USB-D, and the file says ardop to Pat ({step.get('start')})")
    check(at("keep", "1", 7101500, "ardop", fresh=1), "each second's look keeps it fresh")
    check(at("stale", "1", 7101500, "ardop", fresh=0) and at("kept", "1", 7101500, "ardop", fresh=1),
          "no look for 3.6 s (the GUI hangs): stale, which Pat takes for none; the next look stamps it again")
    check(at("xit", "0", 0, "none", why="XIT is set (+50 Hz)"), "XIT set while listening: it stops, the file gone")
    check(at("dial", "0", 0, "none", why="the radio left 7.101.500 MHz"), "the dial turned: it stops")
    check(at("mode", "0", 0, "none", why="the radio is in CW, not USB-D"), "another mode: it stops")
    check(at("dark", "0", 0, "none", why="the screen is dark") and at("dark-start", "0", 0, "none"),
          "the screen dark (Screen off, POWER): it stops, and does not start")
    check(at("stop", "1", 0, "none"), "Listen off: the file gone at once")
    check(at("rit", "0", 0, "none", why="RIT is set (+100 Hz)"), "RIT set: not started")
    check(at("app", "0", 0, "none", why="FT8 is open, close it"), "an app holds the radio: not started")
    check(at("tx-no", "0", 0, "none", why="7.102.000 MHz: outside the band plan"),
          "where the radio may not transmit: not started")
    check(at("locked", "0", 0, "none", mode="CW", why="the radio is in CW and an app holds the mode"),
          "CW held by an app: not started, the mode kept")
    check(at("telnet", "0", 0, "none", why="no modem Pat listens with"), "a transport of no modem here: not started")
    check(at("air", "0", 0, "none", why="the radio is on the air"), "on the air: not started")
    check(at("pat-soon", "0", 0, "none", why="Pat just tuned the radio for a connection, try again in a moment"),
          "Pat tuned the radio a moment ago (a connection begins): not started")
    check(at("answer", "1", 7101500, "ardop", key=1), "a call answered: the key goes out where it listens")
    check(at("moved", "1", 7101500, "ardop", freq=7102000, key=0,
             why="the radio left the listening frequency 7.101.500 MHz"),
          "the dial turned before the app's next look: no key there")
    check(at("session", "1", 0, "none", key=1), "Listen off during a session that came in: its keys go on")
    check(at("ended", "1", 0, "none", key=0, why="P2P listening was just turned off")
          and at("ended-again", "1", 0, "none", key=0, why="P2P listening was just turned off"),
          "a call the modem took as listening ended, before Pat told it: its keys refused, each try again")
    check(at("quiet", "1", 0, "none", key=1), "the modem quiet for 10 s: keys go out again")
    check(at("pat-key", "1", 7101500, "ardop", freq=10145000, key=1)
          and at("pat-keep", "0", 0, "none", why="Pat tuned the radio for a connection"),
          "Pat's QSY for a connection from the web mailbox while listening: its key goes out there, and listening "
          "stops at the app's next look")


def mode_start(tmp, shm, steps, name, rig_port):
    """winlink_host with WL_MODE_BACK=steps, its lines on its stdout (stubs.c), beside the other tests: in a folder of
    its own, so its radio and listen files (stub_env.h) are not theirs. Pat's session lock in shm, a tmpfs"""
    cwd = os.path.join(tmp, name)
    os.makedirs(os.path.join(cwd, "build"))
    env = dict(os.environ, WL_MODE_BACK=steps, WL_SOCK=os.path.join(tmp, name + ".sock"), WL_RIG_PORT=str(rig_port),
               WL_APP=os.path.join(tmp, name + ".app"), WL_LOCK=os.path.join(shm, name + ".lock"))
    p = subprocess.Popen([os.path.join(HERE, "winlink_host")], env=env, cwd=cwd, stdout=subprocess.PIPE,
                         stderr=subprocess.DEVNULL, text=True)
    atexit.register(p.kill)     # a check that fails ends the test before it
    return p


def mode_checks(p, count):
    """Its lines once it ended, count of them; the check of one: the dial and its mode after that step, and more of
    the line (the modes kept for the bands, b80, b40 and b20, and the last key's)"""
    out = p.communicate(timeout=240)[0]
    step = {}
    for line in out.splitlines():
        name, _, rest = line.partition(" ")
        step[name] = dict(f.split("=", 1) for f in rest.split())

    def at(name, freq, mode, msg, **more):
        want = {"freq": str(freq), "mode": mode, **more}
        got = {k: step.get(name, {}).get(k) for k in want}
        check(got == want, f"{msg} ({got})")

    check(p.returncode == 0 and len(step) == count, f"every step ran ({len(step)} lines)")
    return at


def mode_steps(p, chosen):
    """The mode from before Winlink back once a connection is over (#466), from 7.100 MHz in LSB with the gateway on
    80 m unless said; a line a step (stubs.c, mode_steps and mode_chosen)"""
    at = mode_checks(p, 39)

    at("web", 3598500, "USB-D", "a connection from the web mailbox, in LSB before it: USB-D on the gateway's 80 m")
    at("web-over", 7100000, "LSB", "it is over, Pat tuned back: LSB, as before it, and 80 m in its own LSB", b80="LSB")
    at("own-usb-d", 14060000, "CW", "from CW on 20 m, 80 m in USB-D before: CW again, and 80 m still in USB-D",
       b80="USB-D")
    at("usb", 14110000, "USB-D", "from USB on 20 m: USB-D during the call")
    at("usb-over", 14105000, "USB", "back on 20 m in USB after the call")
    at("usb-d-over", 14105000, "USB-D", "from USB-D: USB-D it stays")
    at("dialog", 3598500, "USB-D", "the gateway chosen in the mailbox's dialog first, which tunes there")
    at("dialog-over", 3598500, "LSB", "Pat tunes back to where that put the radio: there, in 80 m's LSB")

    at("band-key", 14105000, "USB", "a band key during the connection: 20 m as it was, 80 m left in its LSB", b80="LSB")
    at("vfo-key", 3598500, "CW", "VFO B, in CW, during the connection: CW, and VFO A left in its LSB", b80="LSB")
    at("cw-key", 3598500, "CW", "CW chosen during the connection: it stays")
    at("ssb-key", 3598500, "LSB", "the SSB key during the connection, USB-D to LSB-D: LSB after it, no data mode")
    at("app", 3598500, "USB-D", "FT8 opened as the connection ends: its mode is left alone")
    at("app-closed", 3598500, "LSB", "FT8 closed: LSB")
    at("locked", 3598500, "USB-D", "an app that holds the mode: left alone too")
    at("unlocked", 3598500, "LSB", "and LSB once it lets go")

    at("set-freq", 7101500, "USB-D", "APP > Mail's Set freq from CW on 20 m: USB-D as long as it stands")
    at("set-other", 3598500, "USB-D", "another gateway, on 80 m: 40 m left in its LSB", b40="LSB")
    at("set-back", 14060000, "CW", "no call after all: back on 20 m in CW, 80 m in its LSB", b80="LSB", b40="LSB")
    at("lsb-d", 7101500, "USB-D", "Set freq from LSB-D: USB-D")
    at("lsb-d-back", 7100000, "LSB-D", "and LSB-D again, the mode from before")
    at("turned", 7050000, "LSB", "the dial turned away after Set freq: LSB")
    at("listen", 7101500, "USB-D", "Listen from LSB: USB-D while it is on")
    at("listen-off", 7101500, "LSB", "Listen off: LSB")
    at("scanner", 7101500, "USB-D", "the Scanner opened while it listens: the mode left to it, which it noted")
    at("scanner-closed", 7101500, "LSB", "the Scanner closed, the mode it noted set again: then LSB")
    at("scanner-call", 7100000, "USB-D", "the Scanner opened during a call, Pat tunes back under it: left to it too")
    at("scanner-call-closed", 3598500, "LSB", "closed, it puts the radio back on 80 m in USB-D: then LSB, on 40 m too",
       b40="LSB")
    at("power-off", 7101500, "LSB", "the radio switched off while it listens: LSB for the next start")
    at("go-back", 7100000, "LSB", "a call from the app, After call on Go back: the frequency and the mode from before")
    at("stay", 7101500, "LSB", "After call on Stay, from CW on 20 m: on the gateway's frequency, in 40 m's LSB",
       b20="CW")

    at("typed", 7101500, "USB-D", "a call with no frequency: USB-D from the modem's first key on", key="USB-D")
    at("typed-over", 7101500, "LSB", "and LSB after it")
    at("late-key", 7101500, "LSB", "a key of the modem's just after the connection: in USB-D, then LSB again",
       key="USB-D")
    at("typed-usb", 7101500, "USB-D", "from USB on 40 m without a QSY: USB-D from the first key", key="USB-D")
    at("typed-usb-over", 7101500, "USB", "USB again on 40 m after the call")
    at("air", 3598500, "USB-D", "Pat tunes back and ends during the modem's last frame: that goes out whole",
       key="USB-D")
    at("air-over", 7100000, "LSB", "then back on 40 m in LSB, 80 m in its LSB", b80="LSB")
    at("other-program", 7100000, "USB-D", "a key with no connection of Pat's, another program's: USB-D stays for it",
       key="USB-D")

    at = mode_checks(chosen, 3)
    at("chosen", 3598500, "USB-D", "a gateway chosen in the web mailbox's dialog, no connection yet: USB-D there")
    at("chosen-57s", 3598500, "USB-D", "for a minute, in which the connection may begin")
    at("chosen-over", 3598500, "LSB", "none began: 80 m's LSB")


def mail_modem(tmp):
    """The actual page lifetime and supervisor, with Winlink off and no radio."""
    supervisor = os.path.join(HERE, "../../rootfs/usr/sbin/x6100-winlink")
    env = dict(os.environ, X6100_WINLINK_ROOT=tmp, WL_MAIL_PAGE=os.path.join(tmp, "run/winlink/mail-modem"))
    for sub in ("run", "usr/bin", "mnt"):
        os.makedirs(os.path.join(tmp, sub), exist_ok=True)
    os.symlink("/bin/false", os.path.join(tmp, "usr/bin/x6x00-data2g"))

    def choice(*args):
        return json.loads(subprocess.check_output([supervisor, "modem", *args], env=env))["modem"]

    with subprocess.Popen([os.path.join(HERE, "winlink_host")], env=env, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as page:
        check(page.stdout.readline() == b"open\n" and choice() == "ardop", "Mail defaults to ARDOP")
        check(choice("data2g") == "data2g" and choice() == "data2g", "Mail selected Data2G")
        status = json.loads(subprocess.check_output([supervisor + "-mail", "status"], env=env))
        check(status["modem_name"] == "Data2G" and status["transport"] == "varahf", "Pat uses VARA HF")
        page.communicate(b"leave\n", timeout=5)
    check(choice() == "ardop" and not os.path.exists(env["WL_MAIL_PAGE"]), "leaving Mail restores ARDOP")
    check(not os.path.exists(os.path.join(tmp, "mnt/winlink.conf")), "no persistent choice")


def main():
    with tempfile.TemporaryDirectory(prefix="winlink-test-") as tmp, \
         tempfile.TemporaryDirectory(prefix="winlink-test-", dir="/dev/shm") as shm:
        modes = mode_start(tmp, shm, "steps", "m", 14544)       # a minute each: beside the rest
        chosen = mode_start(tmp, shm, "chosen", "n", 14545)
        host = Host(tmp)
        tx = 0      # transmissions so far
        gone = 0    # clients gone so far
        try:
            print("version 1, as ardopcf")
            m = Modem(host.sock)
            m.send("H", 1)
            check(host.wait_log("the modem connected, protocol 1, 12000 Hz, keys of 30 s at most"),
                  "the hello: 12000 Hz, keys of 30 s")
            msgs, sizes, rx = m.receiver(2.0)
            check(sizes == {240}, f"R messages of 240 samples ({sizes})")
            check(90 <= msgs <= 110, f"about 50 a second ({msgs} in 2 s)")
            hz = tone_hz(rx, 12000)
            check(abs(hz - 1000) < 20, f"the receiver's 1 kHz tone at 12000 Hz ({hz:.0f} Hz)")
            m.transmit(12000, 1.0)
            tx += 1
            played, stopped = host.wait_played(tx)
            n = len(played)
            check(not stopped and 0.97 * PLAY_RATE <= n <= 1.03 * PLAY_RATE,
                  f"1 s sent, 1 s played ({n} samples at 44.1 kHz)")
            hz = tone_hz(played, PLAY_RATE)
            check(abs(hz - 1000) < 15, f"the 1 kHz tone played at 1 kHz ({hz:.0f} Hz)")
            ok, radio = host.wait_radio({"modem": "connected", "pwr": "5.0", "cap": "7.0", "cap_battery": "0"})
            check(ok, f"the radio file: PWR 5 W, Winlink's cap 7 W, not the battery's ({radio})")
            m.close()
            gone += 1
            session(host, gone)

            print("version 2, 8000 Hz, keys of 40 s (x6x00-mercury)")
            m = Modem(host.sock)
            m.send("H", 2, [8000, 40])
            check(host.wait_log("the modem connected, protocol 2, 8000 Hz, keys of 40 s at most"),
                  "the hello: 8000 Hz, keys of 40 s")
            msgs, sizes, rx = m.receiver(2.0)
            check(sizes == {160}, f"R messages of 160 samples ({sizes})")
            check(90 <= msgs <= 110, f"about 50 a second ({msgs} in 2 s)")
            hz = tone_hz(rx, 8000)
            check(abs(hz - 1000) < 20, f"the receiver's 1 kHz tone at 8000 Hz ({hz:.0f} Hz)")
            m.transmit(8000, 1.0)
            tx += 1
            played, stopped = host.wait_played(tx)
            n = len(played)
            check(not stopped and 0.97 * PLAY_RATE <= n <= 1.03 * PLAY_RATE,
                  f"1 s sent, 1 s played ({n} samples at 44.1 kHz)")
            hz = tone_hz(played, PLAY_RATE)
            check(abs(hz - 1000) < 15, f"the 1 kHz tone played at 1 kHz ({hz:.0f} Hz)")
            m.close()
            gone += 1
            session(host, gone)

            print("version 2, 12000 Hz, keys of 35 s")
            m = Modem(host.sock)
            m.send("H", 2, [12000, 35])
            check(host.wait_log("protocol 2, 12000 Hz, keys of 35 s at most"), "the hello: 12000 Hz, keys of 35 s")
            msgs, sizes, rx = m.receiver(1.0)
            check(sizes == {240}, f"R messages of 240 samples ({sizes})")
            m.close()
            gone += 1
            session(host, gone)

            print("version 2, 12000 Hz, keys of 30 s (xara), its audio just in time")
            m = Modem(host.sock)
            m.send("H", 2, [12000, 30])
            check(host.wait_log("the modem connected, protocol 2, 12000 Hz, keys of 30 s at most"),
                  "the hello: 12000 Hz, keys of 30 s")
            m.transmit_xara(1.5)
            tx += 1
            played, stopped = host.wait_played(tx)
            n = len(played)
            check(not stopped and 0.97 * 1.52 * PLAY_RATE <= n <= 1.03 * 1.52 * PLAY_RATE,
                  f"1.5 s and the 20 ms tail sent, as much played ({n} samples at 44.1 kHz)")
            hz = tone_hz(played, PLAY_RATE)
            check(abs(hz - 1000) < 15, f"the 1 kHz tone played at 1 kHz ({hz:.0f} Hz)")
            check("no audio from the modem" not in host.text(), "never unkeyed for want of audio")
            m.close()
            gone += 1
            session(host, gone)

            print("version 2: the key limit is the hello's")
            m = Modem(host.sock)
            m.send("H", 2, [8000, 2])
            check(host.wait_log("protocol 2, 8000 Hz, keys of 2 s at most"), "the hello: keys of 2 s")
            m.transmit(8000, 3.0)
            tx += 1
            played, stopped = host.wait_played(tx)
            n = len(played)
            check(stopped and 1.9 * PLAY_RATE <= n <= 2.2 * PLAY_RATE, f"3 s sent, stopped after 2 s ({n} samples)")
            check(host.wait_log("Winlink: TX stopped after 2 s"), "the message: TX stopped after 2 s")
            m.close()
            gone += 1
            session(host, gone)

            print("version 2: a longer key than the GUI allows")
            m = Modem(host.sock)
            m.send("H", 2, [8000, 99])
            check(host.wait_log("the modem may key for 99 s, the GUI stops a key after 40"), "said in the log")
            check(host.wait_log("protocol 2, 8000 Hz, keys of 40 s at most", 2), "keys of 40 s, the GUI's most")
            m.close()
            gone += 1
            session(host, gone)

            print("hellos refused")
            for hello, said in (([8000 * 2, 40], "asks for 16000 Hz and keys of 40 s, not spoken here"),
                                ([8000, 0], "asks for 8000 Hz and keys of 0 s, not spoken here"),
                                (None, "the modem speaks protocol 3, the GUI 1 and 2")):
                m = Modem(host.sock)
                if hello is None:
                    m.send("H", 3)
                else:
                    m.send("H", 2, hello)
                check(m.closed(3.0), f"connection closed: {said}")
                check(host.wait_log(said), "said in the log")
                m.close()

            print("before the hello")
            m = Modem(host.sock)
            m.send("P", 1)
            m.send("T", 0, [1000] * 1200)
            m.send("P", 0)
            msgs, sizes, rx = m.receiver(1.5)
            check(msgs == 0 and host.played_count() == tx, "no receiver, nothing keyed")
            m.send("H", 1)
            check(host.wait_log("protocol 1, 12000 Hz, keys of 30 s at most", 2), "then the hello")
            msgs, sizes, rx = m.receiver(0.5)
            check(msgs > 10, f"and the receiver ({msgs} R)")
            m.send("H", 2, [8000, 40])
            check(host.wait_log("a second hello from the modem, ignored"), "a second hello: ignored")
            msgs, sizes, rx = m.receiver(0.5)
            check(sizes == {240}, "the session's rate kept")

            print("a new connection replaces the old one")
            m2 = Modem(host.sock)
            m2.send("H", 2, [8000, 40])
            check(host.wait_log("a new modem connection replaces the old one"), "said in the log")
            check(m.closed(3.0), "the old one closed")
            msgs, sizes, rx = m2.receiver(0.5)
            check(sizes == {160}, "the new one at its own rate")
            m2.close()
            m.close()

            print("a digital app opened during a key")
            m = Modem(host.sock)
            m.send("H", 2, [12000, 30])
            check(host.wait_log("protocol 2, 12000 Hz, keys of 30 s at most"), "the hello")
            opens = threading.Timer(1.0, host.open_app, ("FT4",))
            opens.start()
            m.transmit(12000, 3.0)
            opens.join()
            tx += 1
            played, stopped = host.wait_played(tx)
            n = len(played)
            check(stopped and 0.8 * PLAY_RATE <= n <= 1.5 * PLAY_RATE, f"3 s sent, FT4 opened after 1 s: stopped there "
                  f"({n} samples)")
            check(host.wait_log("Winlink: TX stopped, FT4 is open"), "the message: TX stopped, FT4 is open")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, FT4 is open, close it"), "the next key refused")
            check(host.played_count() == tx, "and not keyed")
            host.open_app(None)
            m.transmit(12000, 0.5)
            tx += 1
            played, stopped = host.wait_played(tx)
            check(not stopped, f"FT4 closed: the next key goes out ({len(played)} samples)")
            gone = host.text().count("the modem gone")
            m.close()
            session(host, gone + 1)

            print("an SWR trip on 30 m: no TX on 30 m for 5 minutes, 40 m keys at once (#147)")
            m = Modem(host.sock)
            m.send("H", 1)
            check(host.wait_log("protocol 1, 12000 Hz, keys of 30 s at most", 3), "the hello")
            check(host.tune(10145000) == "RPRT 0", "Pat's QSY to 10.145.000 MHz, on 30 m")
            trips = threading.Timer(0.5, host.swr_trip)
            trips.start()
            m.transmit(12000, 2.0)
            trips.join()
            tx += 1
            played, stopped = host.wait_played(tx)
            n = len(played)
            check(stopped and n < 1.5 * PLAY_RATE, f"2 s sent, high SWR after 0.5 s: stopped there ({n} samples)")
            check(host.wait_log("winlink: SWR trip"), "the trip counted for Winlink")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, high SWR"), "the next key on 10.145.000 MHz: refused")
            check(host.played_count() == tx, "and not keyed")
            check(host.tune(10120000) == "RPRT 0", "Pat's QSY to 10.120.000 MHz, 30 m still")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, high SWR", 2), "refused there too")
            check(host.played_count() == tx, "and not keyed")
            check(host.tune(7102000) == "RPRT 0", "Pat's QSY to 7.102.000 MHz, on 40 m")
            m.transmit(12000, 0.5)
            tx += 1
            played, stopped = host.wait_played(tx)
            check(not stopped, f"40 m keys during the 30 m hold ({len(played)} samples)")
            check(host.wait_log("Winlink: no TX on 30m for 5 minutes, check the antenna"), "the hold said with its band")
            check(host.wait_log("winlink: not keyed, high SWR on 30m, the hold ends in 5 min", 2),
                  "each refusal names the band and the minutes left")
            ok, radio = host.wait_radio({"swr_hold_where": "on 30m", "swr_hold_here": "0"})
            check(ok and 240 < int(host.radio().get("swr_hold", 0)) <= 300,
                  f"the radio file: the hold on 30 m with its seconds left, not where the radio is ({radio})")
            check(host.tune(10145000) == "RPRT 0", "back to 10.145.000 MHz")
            ok, radio = host.wait_radio({"swr_hold_where": "on 30m", "swr_hold_here": "1"})
            check(ok, f"the radio file: the hold where the radio is ({radio})")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, high SWR on 30m", 3), "the hold is still on 30 m: refused")
            check(host.played_count() == tx, "and not keyed")

            print("an SWR trip on 7.250 MHz, outside the band table: the hold within 100 kHz of it")
            check(host.tune(7250000) == "RPRT 0", "Pat's QSY to 7.250.000 MHz")
            trips = threading.Timer(0.5, host.swr_trip)
            trips.start()
            m.transmit(12000, 2.0)
            trips.join()
            tx += 1
            played, stopped = host.wait_played(tx)
            check(stopped, f"stopped by the SWR protection ({len(played)} samples)")
            check(host.wait_log("Winlink: no TX near 7.250.000 MHz for 5 minutes, check the antenna"),
                  "the hold said with its frequency")
            check(host.tune(7300000) == "RPRT 0", "Pat's QSY to 7.300.000 MHz, 50 kHz from the trip")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, high SWR near 7.250.000 MHz, the hold ends in 5 min"),
                  "refused, near the trip")
            check(host.played_count() == tx, "and not keyed")
            check(host.tune(7400000) == "RPRT 0", "Pat's QSY to 7.400.000 MHz, 150 kHz from it")
            m.transmit(12000, 0.5)
            tx += 1
            played, stopped = host.wait_played(tx)
            check(not stopped, f"keys there ({len(played)} samples)")

            print("a trip counted as a key ends is that key's, one 2.5 s later another transmission's (#147)")
            host.swr_trip_late()
            m.transmit(12000, 0.5)
            check(host.wait_log("Winlink: no TX near 7.400.000 MHz for 5 minutes, check the antenna"),
                  "counted at once after the key on 7.400.000 MHz: the hold there")
            check(host.wait_log("winlink: not keyed, high SWR near 7.400.000 MHz", 1, 3), "and that key refused")
            check(host.played_count() == tx, "not keyed")
            check(host.tune(7102000) == "RPRT 0", "Pat's QSY to 7.102.000 MHz, 40 m")
            m.transmit(12000, 0.5)
            tx += 1
            played, stopped = host.wait_played(tx)
            check(not stopped, f"keys there ({len(played)} samples)")
            time.sleep(2.5)
            host.swr_trip_late()
            m.transmit(12000, 0.5)
            tx += 1
            played, stopped = host.wait_played(tx)
            check(not stopped, f"a trip 2.5 s after that key: not Winlink's, the next one keys ({len(played)} samples)")
            check(host.wait_log("another transmission's: no hold"), "the GUI's log says why")
            check("no TX on 40m" not in host.text(), "and no hold on 40 m said")
            m.close()
        finally:
            host.stop()

        for digi, top, expected in (("5", "10", "5.0"), ("10", "10", "10.0"), ("10", "8", "8.0")):
            host = Host(tmp, f"cap-{digi}-{top}", rig_port=14533, env={"WL_DIGI_CAP": digi, "WL_PWR_MAX": top})
            try:
                m = Modem(host.sock)
                m.send("H", 1)
                ok, radio = host.wait_radio({"modem": "connected", "cap": expected, "cap_battery": "0"})
                check(ok, f"Winlink with a {digi} W digital cap on a {top} W supply ({radio})")
                m.close()
            finally:
                host.stop()

        print("the X6200 on its battery: PWR no higher than 5 W")
        host = Host(tmp, "b", rig_port=14533, env={"WL_PWR_MAX": "5"})
        try:
            m = Modem(host.sock)
            m.send("H", 1)
            ok, radio = host.wait_radio({"modem": "connected", "cap": "5.0", "cap_battery": "1"})
            check(ok, f"the radio file: Winlink's cap 5 W, the battery's ({radio})")
            m.close()
        finally:
            host.stop()

        print("a frequency the radio may not transmit on (#121): the key refused, the page told why")
        host = Host(tmp, "d", rig_port=14535, env={"WL_TX_NO": "outside the amateur bands (Settings > TX Cal)"})
        try:
            m = Modem(host.sock)
            m.send("H", 2, [12000, 30])
            check(host.wait_log("protocol 2, 12000 Hz"), "the hello")
            why = "14.105.000 MHz: outside the amateur bands (Settings > TX Cal)"
            ok, radio = host.wait_radio({"modem": "connected", "simplex": why})
            check(ok, f"the radio file before a key says why ({radio})")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, " + why), "the key refused, the log says why")
            ok, radio = host.wait_radio({"refused": why})
            check(ok and host.played_count() == 0, f"the page's refused line says it, nothing played ({radio})")
            m.close()
        finally:
            host.stop()

        print("no data from the base (#152): the key refused, the page told why")
        host = Host(tmp, "e", rig_port=14536, env={"WL_NO_DATA": "1"})
        try:
            m = Modem(host.sock)
            m.send("H", 2, [12000, 30])
            check(host.wait_log("protocol 2, 12000 Hz"), "the hello")
            why = "no data from the base"
            ok, radio = host.wait_radio({"modem": "connected", "simplex": why})
            check(ok, f"the radio file before a key says why ({radio})")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, " + why), "the key refused, the log says why")
            ok, radio = host.wait_radio({"refused": why})
            check(ok and host.played_count() == 0, f"the page's refused line says it, nothing played ({radio})")
            m.close()
        finally:
            host.stop()

        print("a key in CW with no QSY before it: USB-D set for it, then keyed")
        host = Host(tmp, "f", rig_port=14537, env={"WL_MODE": "4"})
        try:
            m = Modem(host.sock)
            m.send("H", 2, [12000, 30])
            check(host.wait_log("protocol 2, 12000 Hz"), "the hello")
            ok, radio = host.wait_radio({"modem": "connected", "mode": "CW"})
            check(ok, f"the radio file says CW before the key ({radio})")
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: CW to USB-D for the modem's key"), "USB-D set for the key, the log says so")
            ok, radio = host.wait_radio({"mode": "USB-D"})
            check(ok, f"the radio file says USB-D after it ({radio})")
            check(host.wait_played(1) and "not keyed" not in host.text(), "the key went out")
            m.close()
        finally:
            host.stop()

        print("a key in CW while an app holds the mode: refused, the page told why")
        host = Host(tmp, "g", rig_port=14538, env={"WL_MODE": "4", "WL_MODE_LOCKED": "1"})
        try:
            m = Modem(host.sock)
            m.send("H", 2, [12000, 30])
            check(host.wait_log("protocol 2, 12000 Hz"), "the hello")
            why = "the radio is in CW, not USB-D (an app holds the mode)"
            m.transmit(12000, 0.5)
            check(host.wait_log("winlink: not keyed, " + why), "the key refused, the log says why")
            ok, radio = host.wait_radio({"refused": why, "mode": "CW"})
            check(ok and host.played_count() == 0, f"the page's refused line says it, CW kept, nothing played ({radio})")
            m.close()
        finally:
            host.stop()

        print("a transverter's TX power limit of 0.5 W: PWR no higher, and said as the transverter's (#104)")
        host = Host(tmp, "c", rig_port=14534, env={"WL_PWR_MAX": "0.5", "WL_PWR_XVTR": "0.5"})
        try:
            m = Modem(host.sock)
            m.send("H", 1)
            ok, radio = host.wait_radio({"modem": "connected", "cap": "0.5", "cap_battery": "0",
                                         "cap_transverter": "1"})
            check(ok, f"the radio file: Winlink's cap 0.5 W, the transverter's, not the battery's ({radio})")
            m.close()
        finally:
            host.stop()

        print("APP > Mail's Connect: the first press tunes and sends nothing, the second calls (#322)")
        preset_steps(tmp)

        print("APP > Mail's Listen: Pat answers P2P calls only while the app listens (#357)")
        listen_steps(tmp)
        monitor_steps(tmp)
        os.makedirs(os.path.dirname(LISTEN_FILE), exist_ok=True)
        with open(LISTEN_FILE, "w") as f:
            f.write("transport=ardop\nhz=7101500\ncall=N0BBB\nup_ms=1\n")
        host = Host(tmp, "h", rig_port=14543)
        try:
            check(not os.path.exists(LISTEN_FILE), "a listen file a GUI before left behind: gone as the GUI starts")
        finally:
            host.stop()

        print("the mode from before Winlink, once a connection is over (#466)")
        mode_steps(modes, chosen)
    with tempfile.TemporaryDirectory() as tmp:
        mail_modem(tmp)
    print("PROTO OK")


if __name__ == "__main__":
    main()
