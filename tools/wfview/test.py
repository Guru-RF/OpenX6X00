# SPDX-License-Identifier: GPL-3.0-or-later
"""Loopback wfview wire test. Login vectors and offsets from the OpenX6X00
wfbridge client test (d6b43590, Joeri Van Dooren ON6URE)."""
import math
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time

PORT = int(sys.argv[1])
MODEL = sys.argv[2].encode()
USER = bytes.fromhex("2b3f283f24")  # bench
PASS = bytes.fromhex("693b283124253b28777c3b24475d6e")  # synthetic-pass1
OTHER = bytes.fromhex("386a53312425363137515f")  # anotherpass
KEY, RELEASE = b"\x1c\x00\x01", b"\x1c\x00\x00"
OK, NG = b"\xfb", b"\xfa"


class Stream:
    def __init__(self, port, address="127.0.0.1"):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind((address, 0))
        self.port = self.sock.getsockname()[1]
        self.peer = ("127.0.0.1", port)
        self.remote = 0
        self.seq = 1

    def send(self, body=b"", kind=0, seq=None):
        if seq is None:
            seq = self.seq
            self.seq = (seq + 1) & 65535
        packet = struct.pack("<IHHII", len(body) + 16, kind, seq, self.port, self.remote) + body
        self.sock.sendto(packet, self.peer)
        return packet

    def ping(self):
        self.send(bytes(5), 7, 1)

    def take(self, kind=0, size=None, timeout=1, pinged=False):
        """The next packet of this kind and size. pinged: None as soon as the answer to our ping comes before it"""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            self.sock.settimeout(max(.001, end - time.monotonic()))
            try:
                p, sender = self.sock.recvfrom(2048)
            except TimeoutError:
                return None
            n, typ, seq, source, dest = struct.unpack_from("<IHHII", p)
            assert sender == self.peer and n == len(p) and dest == self.port
            if typ == 7 and p[16] == 0:
                self.send(b"\1" + p[17:], 7, seq)
            elif typ == 7 and pinged:
                return None
            if typ == kind and (size is None or size == n) and (typ or n > 16):
                return p

    def start(self):
        self.send(kind=3, seq=0)
        self.remote = struct.unpack_from("<I", self.take(4), 8)[0]
        self.send(kind=6, seq=1)
        assert self.take(6)

    def cat(self, data):
        frame = b"\xfe\xfe\xa4\xe1" + data + b"\xfd"
        packet = self.send(struct.pack("<BHH", 0xc1, len(frame), 0) + frame)
        reply = self.take()
        assert reply and reply[21:25] == b"\xfe\xfe\xe1\xa4" and reply[-1] == 0xfd
        self.reply_seq = struct.unpack_from("<H", reply, 6)[0]
        self.packet = packet
        return reply[25:-1]

    def audio(self, seq, samples):
        pcm = struct.pack("<%dh" % len(samples), *samples)
        return self.send(struct.pack(">HHHH", 0x8000, seq, 0, len(pcm)) + pcm)


def auth(size, req, token=0):
    p = bytearray(size - 16)
    struct.pack_into(">IBBH", p, 0, len(p), 1, req, 0x30)
    struct.pack_into("<HI", p, 10, 123, token)
    return p


def ask(c, password=PASS, user=USER):
    """The login on a stream that has said hello. The token, 0 when refused, None when nothing comes back"""
    p = auth(128, 0)
    struct.pack_into("16s16s16s", p, 48, user, password, b"host")
    c.send(p)
    c.ping()
    r = c.take(size=96, pinged=True)
    if not r:
        return None
    assert struct.unpack_from("<H", r, 26)[0] == 123
    c.token = struct.unpack_from("<I", r, 28)[0]
    assert bool(c.token) == (r[48:52] == bytes(4))
    return c.token


def login(password=PASS, user=USER):
    c = Stream(PORT)
    c.start()
    assert ask(c, password, user) is not None
    return c


def connect(rate, tx=True, password=PASS):
    ctl = login(password)
    assert ctl.token
    ctl.send(auth(64, 2, ctl.token))
    caps = ctl.take(size=168)[66:]
    assert caps[82] == 0xa4 and struct.unpack_from("<H", caps, 85)[0] > 1
    assert caps[16:21] == MODEL
    assert ctl.take(size=144)
    civ, audio = Stream(PORT + 1), Stream(PORT + 2)
    p = auth(144, 3, ctl.token)
    p[16:32] = caps[:16]
    struct.pack_into(">4B5I", p, 96, 1, int(tx), 4, 4, rate, rate, civ.port, audio.port, 150)
    ctl.send(p)
    reply = ctl.take(size=80)
    assert reply[48:52] == bytes(4) and struct.unpack_from(">II", reply, 64) == (PORT + 1, PORT + 2)
    civ.start()
    audio.start()
    civ.send(bytes.fromhex("c00100000004"))
    return ctl, civ, audio


def disconnect(*streams):
    for s in streams:
        s.send(kind=5, seq=0)
        s.sock.close()


def tone(rate, freq):
    return [int(12000 * math.sin(2 * math.pi * freq * i / rate)) for i in range(rate // 50)]


def level(samples, rate, freq):
    # Both quadratures, independent of phase and the resampler's delay.
    w = 2 * math.pi * freq / rate
    return 2 * abs(sum(x * complex(math.cos(i*w), math.sin(i*w)) for i, x in enumerate(samples))) / len(samples)


def commands(proc):
    def radio(command, ok=True):
        proc.stdin.write(command + "\n")
        proc.stdin.flush()
        result = proc.stdout.readline().strip()
        assert result and (result == "ok") == ok, (command, result)

    return radio


def strangers(proc, directory):
    """Hosts on the network without the login: in nobody's way, and no better at guessing it with more addresses"""
    radio = commands(proc)
    radio("user bench")
    radio("pass synthetic-pass1")
    radio("on")
    time.sleep(.65)

    def hello(address, answers=True):
        s = Stream(PORT, address)
        if answers:
            s.start()
        else:                           # as with a made-up sender: it does not hear what comes back
            s.send(kind=3, seq=0)
        return s

    def alive(s):
        """The server still knows this client: it answers a ping"""
        while s.take(7, timeout=.01):
            pass
        s.ping()
        p = s.take(7, timeout=.2)
        while p and p[16] == 0:         # one of the server's own
            p = s.take(7, timeout=.2)
        return bool(p)

    def usable(c):
        c.send(auth(64, 2, c.token))
        return bool(c.take(size=168))

    # Four places, all taken by one host, then by four: the owner logs in at once, and nobody puts the owner out
    crowd = [hello("127.0.0.2") for _ in range(4)]
    assert [alive(s) for s in crowd] == [False, False, True, True], "one host has more than two of the four places"
    owner = hello("127.0.0.1")
    assert ask(owner), "one host keeps the owner out"
    crowd += [hello(f"127.0.0.{n}") for n in range(3, 23)]
    assert usable(owner), "a client that is logged in was put out"
    second = hello("127.0.0.1")
    crowd += [hello(f"127.0.1.{n}", False) for n in range(1, 21)]
    assert ask(second) and usable(second) and usable(owner), "made-up senders put out a client that answers"
    disconnect(second)
    print("Without a login: one host, twenty, and as many made-up senders keep nobody out")

    late = hello("127.0.0.2")
    radio("skip 3000")
    time.sleep(.1)
    assert alive(late) and usable(owner)
    radio("skip 2500")
    time.sleep(.1)
    assert not alive(late), "without a login, and still there after 5 s"
    assert usable(owner)
    print("Without a login in 5 s: gone, though it goes on sending")

    # Guesses: 5 from one address, then a wait; 16 from all, and none of them starts anew when another one comes
    def guess(address, password=OTHER):
        s = hello(address)
        token = ask(s, password)
        disconnect(s)
        return token

    assert [guess("127.0.0.2") for _ in range(6)] == [0] * 5 + [None]
    assert guess("127.0.0.2", PASS) is None
    answers = [guess(f"127.0.2.{n}") for n in range(1, 31)] + [guess(f"127.0.2.{n}") for n in range(1, 31)]
    assert answers.count(0) == 11, f"{answers.count(0) + 5} guesses a minute with more addresses"
    assert guess("127.0.0.9", PASS) is None, "a new address guesses on while the others wait"
    assert guess("127.0.0.1", PASS), "others' wrong logins keep out a PC that has logged in before"
    assert [guess("127.0.0.1") for _ in range(6)] == [0] * 5 + [None], "a PC that logged in once may guess at will"
    radio("skip 61000")
    time.sleep(.1)
    assert guess("127.0.0.9", PASS) and guess("127.0.0.2", PASS)
    print("Wrong logins: 5 from one address, 16 from all in a minute, a known PC held to its own")
    for s in crowd + [owner, late]:
        s.sock.close()


def test(proc, directory):
    radio = commands(proc)

    def silent():
        s = Stream(PORT)
        s.send(kind=3, seq=0)
        assert not s.take(4, timeout=.2)
        s.sock.close()

    played = directory / "played.raw"
    log = directory / "radio.log"
    silent()
    radio("on", False)
    radio("user bench")
    radio("pass short", False)
    radio("pass synthetic-pass1")
    silent()
    radio("on")
    time.sleep(.65)
    for c in (login(OTHER), login(user=b"unknown")):
        assert not c.token
        c.send(auth(64, 2))
        assert not c.take(size=168, timeout=.1)
        disconnect(c)
    print("Default off, radio switch, required credentials, bad logins refused")

    for rate in (8000, 48000, 16000):
        ctl, civ, audio = connect(rate)
        assert civ.cat(b"\x19\0") == b"\x19\0\xa4"
        assert civ.cat(b"\x05\x00\x40\x07\x14\x00") == OK
        assert civ.cat(b"\x03") == b"\x03\x00\x40\x07\x14\x00"
        data = audio.take()[24:]
        assert len(data) == rate // 100 * 2
        assert level(struct.unpack("<%dh" % (len(data)//2), data), rate, 1000) > 7900
        print("CI-V identity, frequency set/read and 1 kHz RX at", rate)
        if rate != 16000:
            disconnect(ctl, civ, audio)

    other = login()
    other.send(auth(64, 2, other.token ^ 1))
    assert not other.take(size=168, timeout=.1)
    p = auth(144, 3, other.token)
    struct.pack_into(">4B5I", p, 96, 1, 1, 4, 4, 16000, 16000, civ.port, audio.port, 150)
    other.send(p)
    assert other.take(size=80)[48:52] == b"\xff" * 4
    disconnect(other)
    print("Bad token and a second client refused")
    for cmd in (b"\x1a", b"\x25", b"\x26", KEY + b"\x01"):
        assert civ.cat(cmd) == NG
    # Ask for the last CAT answer a second time.
    civ.send(kind=1, seq=civ.reply_seq)
    assert civ.take()[25:-1] == NG
    # A missing release is requested again and works even after a later poll.
    assert civ.cat(KEY) == OK
    missed = civ.seq
    civ.seq += 1
    assert civ.cat(KEY[:2])[-1] == 1
    assert struct.unpack_from("<H", civ.take(1), 6)[0] == missed
    civ.send(bytes.fromhex("c108000000fefea4e11c0000fd"), seq=missed)
    assert civ.take()[25:-1] == OK
    assert civ.cat(KEY[:2])[-1] == 0
    print("Malformed commands refused, CI-V resend and recovered release")
    assert civ.cat(b"\x05\x00\x00\x00\x14\x00") == OK
    radio("xit")
    assert civ.cat(KEY) == NG
    radio("zero")
    for block, unblock in (("claim", "release"), ("split", "simplex"), ("refuse", "allow")):
        radio(block)
        assert civ.cat(KEY) == NG
        radio(unblock)
    assert civ.cat(b"\x06\x03") == OK and civ.cat(KEY) == NG  # CW
    assert civ.cat(b"\x06\x01") == OK  # USB
    assert civ.cat(b"\x05\x00\x00\x00\x27\x00") == OK and civ.cat(KEY) == NG
    assert civ.cat(b"\x05\x00\x40\x07\x14\x00") == OK
    radio("other")
    assert civ.cat(b"\x05\x00\x00\x00\x27\x00") == NG
    assert civ.cat(KEY) == NG and civ.cat(RELEASE) == OK
    assert civ.cat(KEY[:2])[-1] == 1
    radio("end")
    print("CW, off-band, split, modem refusal and competing player/network TX handled")

    audio.audio(0, tone(16000, 600))
    assert civ.cat(b"\x1a\x06\x01") == OK  # USB-D
    assert civ.cat(KEY) == OK
    old_key = civ.packet
    radio("other", False)
    radio("claim", False)
    rogue = Stream(PORT + 2)
    rogue.remote = audio.remote
    rogue.audio(1, tone(16000, 700))
    rogue.sock.close()
    for i in range(1, 11):
        p = audio.audio(i, tone(16000, 1500))
        audio.sock.sendto(p, audio.peer)  # duplicates must be silent
        time.sleep(.02)
    assert civ.cat(RELEASE) == OK
    civ.sock.sendto(old_key, civ.peer)
    assert civ.cat(KEY[:2])[-1] == 0
    data = played.read_bytes()
    samples = struct.unpack("<%dh" % (len(data)//2), data)
    assert abs(len(samples) - 8820) <= 1, len(samples)
    assert level(samples, 44100, 1500) > 11000
    print("16 kHz PCM16 mono to shared TX playback, 1500 Hz in", len(samples), "samples at 44100 Hz")

    assert civ.cat(KEY) == OK
    time.sleep(.65)
    assert civ.cat(KEY[:2])[-1] == 0
    assert civ.cat(KEY) == OK
    disconnect(ctl, civ, audio)
    time.sleep(.1)
    radio("claim")
    radio("release")
    ctl, civ, audio = connect(16000, tx=False)
    assert civ.cat(KEY) == NG
    disconnect(ctl, civ, audio)
    radio("pass anotherpass")
    time.sleep(.65)
    c = login()
    assert not c.token
    disconnect(c)
    ctl, civ, audio = connect(16000, password=OTHER)
    assert civ.cat(KEY) == OK
    radio("off")
    time.sleep(.65)
    silent()
    radio("claim")
    text = log.read_text()
    assert "[stub] ptt" not in text and text.count("modem 1") == text.count("modem 0") >= 5, text
    print("No microphone PTT, silence timeout, disconnect, RX-only, password change and switch off")


for part in (test, strangers):
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        with (directory / "radio.log").open("w") as log, subprocess.Popen(
                [Path("build", sys.argv[2]).resolve()], cwd=tmp, text=True, stdin=subprocess.PIPE,
                stdout=subprocess.PIPE, stderr=log, env=dict(os.environ, TCI_TEST_PLAYED="played.raw")) as proc:
            try:
                part(proc, directory)
            except Exception:
                print((directory / "radio.log").read_text())
                raise
            finally:
                proc.stdin.close()
                assert proc.wait(timeout=3) == 0
        assert "runtime error:" not in (directory / "radio.log").read_text()
