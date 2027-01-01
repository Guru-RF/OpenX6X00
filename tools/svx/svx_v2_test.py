#!/usr/bin/env python3
"""SVXConnect on a reflector of protocol 2 (#773): an auth key instead of a certificate, nothing encrypted. The helper as
the app runs it (svx_helper_test.py has the harness), against a stand-in for SvxLink's reflector 24.02 that says what the
real one was recorded saying (reflector_v2.py). Everything is on 127.0.0.1 and 127.0.0.2; the auth keys are made up.

  - the login byte for byte as the recorded one: the version, the answer to the challenge, the first datagram;
  - listening and talking: the recorded over's 1100 Hz comes out, our 800 Hz goes in, every datagram numbered;
  - a wrong key, no key, a damaged file, another reflector's key: said as what it is, the last three without connecting;
  - nobody changes the protocol: a certificate's login never answers with the key, nor the other way round;
  - a reflector that does not do the login in its order gets no second answer;
  - datagrams of a stranger, of another login, repeated or late: not played;
  - the key is in nothing the helper says, logs, prints, sends or has in its command line and environment.

    SVX_BIN=<a native svxconnect> python3 -I -B svx_v2_test.py    (default: build.sh's native build)
"""
import ctypes
import ctypes.util
import math
import os
import socket
import struct
import subprocess
import sys
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import svx_helper_test as base                                                       # noqa: E402
from reflector_v2 import (ANSWER, AUDIO, CHALLENGE, CLIENT_CERT, ERROR, FLUSH, HEARTBEAT, NODE_INFO, OVER,  # noqa: E402
                          PROTO_VER, SAID, SELECT_TG, TG_MONITOR, Reflector, number, recorded, string)

KEY = "made up: kettle-4711"


def tone(pcm, hz, rate=16000):
    """How much of a sound is one tone: 1.0 all of it (Goertzel)"""
    x = struct.unpack(f"<{len(pcm) // 2}h", pcm)
    k, a, b = 2 * math.cos(2 * math.pi * hz / rate), 0.0, 0.0
    for v in x:
        a, b = v + k * a - b, a
    power = sum(v * v for v in x)
    return 2 * (a * a + b * b - k * a * b) / (len(x) * power) if power else 0.0


def sine(hz, ms, rate=16000, level=8000):
    return struct.pack(f"<{rate * ms // 1000}h",
                       *[int(level * math.sin(2 * math.pi * hz * i / rate)) for i in range(rate * ms // 1000)])


def decoded(packets):
    """Opus packets as 16 kHz sound, by this PC's libopus"""
    lib = ctypes.CDLL(ctypes.util.find_library("opus"))
    lib.opus_decoder_create.restype = ctypes.c_void_p
    d, out = ctypes.c_void_p(lib.opus_decoder_create(16000, 1, None)), b""
    for p in packets:
        buf = (ctypes.c_int16 * 1920)()
        n = lib.opus_decode(d, p, len(p), buf, 1920, 0)
        if n < 0:
            raise ValueError(f"not Opus: {p.hex()}")
        out += bytes(buf)[:2 * n]
    lib.opus_decoder_destroy(d)
    return out


class V2(base.Session):
    def reflector(self, users=None, **kw):
        r = Reflector({"TEST": KEY} if users is None else users, **kw)
        self.addCleanup(r.close)
        return r

    def key_file(self, key=KEY, host="127.0.0.1", raw=None):
        path = os.path.join(self.pki, "auth-key")
        with open(path, "wb") as f:
            f.write(f"{host}\n{key}\n".encode() if raw is None else raw)
        return path

    def login(self, r, **extra):
        """The helper on r with the key, until it is connected"""
        self.start(**{"protocol": 2, "port": r.port, "auth_key_file": self.key_file(), **extra})
        self.assertTrue(self.pump(10, lambda: self.state.get("conn") == "2" and self.state.get("host")), self.said())

    def said(self):
        with open(self.err) as f:
            return f"{self.state}\n{f.read()}"

    def refused(self, want, code=4):
        """The helper says why in an error line and ends"""
        self.pump(5, lambda: self.p.poll() is not None and bool(self.events))
        self.assertEqual(self.events, [("error", want)])
        self.assertEqual(self.p.wait(5), code)

    def tries(self, r, n, sec=12):
        self.assertTrue(self.pump(sec, lambda: r.connections >= n), self.said())

    def quiet(self, *texts):
        """None of texts, nor their digits in hex, in what the helper said or logged"""
        with open(self.err, "rb") as f:
            log = f.read() + "\n".join(self.lines).encode()
        for t in texts:
            self.assertNotIn(t.encode(), log)
            self.assertNotIn(t.encode().hex().encode(), log.lower())

    # ---- the login

    def test_login_as_recorded(self):
        """24.02's own challenge, callsign and password of the lab: the answer is the recorded one"""
        sent = recorded("to")
        r = self.reflector({"N0CCC-1": "lab-secret-1"}, challenge=SAID[CHALLENGE][4:])
        self.start(protocol=2, port=r.port, auth_key_file=self.key_file("lab-secret-1"), callsign="N0CCC-1",
                   switchable="8", monitored="8, 9990")
        listens = "006b0001" + f"{9990:08x}"
        self.assertTrue(self.pump(10, lambda: self.state.get("conn") == "2" and self.state.get("host") and
                                  any(m.hex() == listens for m in r.messages(TG_MONITOR))), self.said())
        for what in (PROTO_VER, ANSWER, SELECT_TG):
            self.assertEqual([m.hex() for m in r.messages(what)][:1],
                             [m.hex() for _, kind, m in sent if kind == "tcp" and number(m) == what], what)
        self.assertEqual([number(m) for m in r.tcp_in if number(m) != HEARTBEAT][:3], [PROTO_VER, ANSWER, NODE_INFO])
        self.assertTrue(r.raw.find(next(m for _, kind, m in sent if kind == "udp")) >= 0)     # 0001d6f90000
        self.assertEqual(r.udp_in[0][:2], (55033, 0))
        s = self.state
        self.assertEqual((s["host"], s["tg"], s["cert"], self.events), ("127.0.0.1", "8", "unused", []))
        self.assertIn(f"server 127.0.0.1 {r.port} 55033 3", self.lines)
        self.assertEqual(r.bad, [])
        self.quiet("lab-secret-1")

    def test_listen_and_talk(self):
        r = self.reflector()
        self.login(r)
        r.over()
        self.assertTrue(self.pump(5, lambda: self.state.get("recent", "").startswith("8:N0AAA-1:")), self.said())
        self.assertGreater(self.audio_in, 50)
        self.assertGreater(tone(self.pcm[6400:25600], 1100), 0.9)

        self.frame, self.feeding = sine(800, 20), True
        self.send("ptt on")
        self.assertTrue(self.pump(3, lambda: self.state.get("tx") == "1"), self.said())
        self.pump(2)
        self.send("ptt off")
        self.assertTrue(self.pump(3, lambda: self.state.get("tx") == "0"), self.said())
        self.feeding = False
        self.assertTrue(self.pump(3, lambda: r.udp_in and any(number(m) == FLUSH for _, _, m in r.udp_in)))
        self.assertGreater(len(r.audio()), 70)
        self.assertGreater(tone(decoded(r.audio())[16000:48000], 800), 0.9)
        self.assertEqual(r.bad, [])      # the numbers without a hole, the client id, the audio's length
        self.assertEqual(self.state["conn"], "2")

    def test_a_lost_connection_comes_back(self):
        """A new challenge, a new answer, a new client id, the numbers from 0 again"""
        r = self.reflector()
        self.login(r)
        r.drop()
        self.assertTrue(self.pump(3, lambda: self.state.get("conn") == "3"), self.said())
        self.assertIn("TCP close", " ".join(self.lines))
        self.assertTrue(self.pump(8, lambda: self.state.get("conn") == "2" and r.udp_in[-1][0] == 55034), self.said())
        self.assertEqual([ok for *_, ok in r.logins], [True, True])
        self.assertNotEqual(r.logins[0][2], r.logins[1][2])
        self.assertEqual(next(seq for client, seq, _ in r.udp_in if client == 55034), 0)
        self.assertEqual(r.bad, [])

    # ---- the key

    def test_wrong_key(self):
        r = self.reflector({"TEST": "another key"})
        self.start(protocol=2, port=r.port, auth_key_file=self.key_file())
        self.assertTrue(self.pump(5, lambda: self.state.get("conn") == "3"), self.said())
        self.assertIn("conn reconnecting Access denied: wrong callsign or auth key, or still logged in", self.lines)
        self.assertTrue(self.pump(12, lambda: len(r.logins) == 2), self.said())     # it may have been the old login
        self.assertEqual([(call, ok) for call, _, _, ok in r.logins], [("TEST", False)] * 2)
        self.assertEqual(r.udp_in, [])
        self.quiet(KEY)

    def test_no_key(self):
        r = self.reflector()
        self.start(protocol=2, port=r.port, auth_key_file=os.path.join(self.pki, "auth-key"))
        self.refused("no auth key yet")
        self.assertEqual(r.connections, 0)

    def test_damaged_key_file(self):
        r = self.reflector()
        for raw in (b"just the key\n", b"127.0.0.1\n\n", b"\nkey\n", b"127.0.0.1\n" + b"k" * 129 + b"\n",
                    b"\xff" * 5000, b"127.0.0.1\n"):
            with self.subTest(raw=raw[:20]):
                self.start(protocol=2, port=r.port, auth_key_file=self.key_file(raw=raw))
                self.refused("the auth key file is damaged: set the key again")
        self.assertEqual(r.connections, 0)

    def test_key_of_another_reflector(self):
        """The settings name another host than the key was set for: it is not tried there"""
        r = self.reflector(host="127.0.0.2")
        self.start(protocol=2, port=r.port, reflector="127.0.0.2", auth_key_file=self.key_file(host="127.0.0.1"))
        self.refused("the auth key is another reflector's: set the one for 127.0.0.2")
        self.assertEqual((r.connections, r.raw), (0, b""))
        self.quiet(KEY)

    def test_key_characters(self):
        """Spaces round it, quotes, a hash and letters beyond ASCII are the key's; so is the last of 128 bytes"""
        for key in (" spaces round ", "\"quoted\" # not a comment; = \\", "zażółć gęślą", "k" * 128):
            with self.subTest(key=key[:20]):
                r = self.reflector({"TEST": key})
                self.start(protocol=2, port=r.port, auth_key_file=self.key_file(key))
                self.assertTrue(self.pump(5, lambda: self.state.get("conn") == "2"), self.said())
                self.assertEqual([ok for *_, ok in r.logins], [True])

    def test_the_key_stays_inside(self):
        """Not in --dump-config, a debug log, the command line, the environment, nor on the wire; the log of a wrong
        setting does not quote it either"""
        r = self.reflector()
        conf = self.conf(protocol=2, port=r.port, auth_key_file=self.key_file())
        out = subprocess.run([base.BIN, "--dump-config", "-v", "-c", conf], capture_output=True, text=True, timeout=10)
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertRegex(out.stdout, r"(?m)^protocol\s+= 2$")
        self.assertNotIn(KEY, out.stdout + out.stderr)
        self.start_argv([base.BIN, "--stdio", "-v", "-c", conf])
        self.assertTrue(self.pump(10, lambda: self.state.get("conn") == "2"), self.said())
        for name in ("cmdline", "environ"):
            with open(f"/proc/{self.p.pid}/{name}", "rb") as f:
                self.assertNotIn(KEY.encode(), f.read())
        self.send("status")
        r.over()
        self.pump(1)
        self.quiet(KEY, r.logins[0][2].hex())
        self.assertNotIn(KEY.encode(), r.raw)

    # ---- the protocol is the user's choice

    def test_a_certificate_login_never_uses_the_key(self):
        """A reflector (or somebody on the way) that wants 2.0 gets nothing from a login of protocol 3"""
        fr = subprocess.Popen([base.FAKEREFL, self.pki, "TEST"], stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        fr.stdout.readline()                            # it has made TEST's certificate by now
        fr.communicate(b"quit\n", 5)
        self.assertTrue(os.path.exists(os.path.join(self.pki, "TEST.crt")))
        r = self.reflector(does="downgrade")
        for protocol in ("3", "", "V2", "20"):          # no value but 2 is 2
            with self.subTest(protocol=protocol):
                n = r.connections
                self.start(protocol=protocol, port=r.port, auth_key_file=self.key_file())
                self.assertTrue(self.pump(5, lambda: self.state.get("conn") == "3"), self.said())
                self.assertIn("conn reconnecting the reflector wants protocol 2.0, with an auth key, not a certificate",
                              self.lines)
                self.tries(r, n + 2)
        self.assertEqual({m.hex() for m in r.tcp_in}, {"000500030000"})
        self.assertEqual((r.logins, r.udp_in), ([], []))

    def test_a_key_login_never_uses_the_certificate(self):
        """Told that it is 3.0, or sent a certificate once it is logged in: nothing of pki/ is used or written"""
        with open(os.path.join(self.pki, "TEST.crt"), "w") as f:
            f.write("not to be touched\n")
        r = self.reflector()
        self.login(r)
        before = {n: os.stat(os.path.join(self.pki, n)).st_mtime_ns for n in os.listdir(self.pki)}
        r.tell(struct.pack(">H", CLIENT_CERT) + string("-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n"))
        self.pump(1)
        self.assertEqual((self.state["conn"], r.connections), ("2", 1))
        self.assertEqual(before, {n: os.stat(os.path.join(self.pki, n)).st_mtime_ns for n in os.listdir(self.pki)})
        r.tell(bytes.fromhex("000600030000"))
        self.assertTrue(self.pump(3, lambda: self.state.get("conn") == "3"), self.said())
        self.assertIn("reflector wants protocol 3.0, this login is 2.0", " ".join(self.lines))
        self.tries(r, 2)
        self.assertEqual({m.hex() for m in r.messages(PROTO_VER)}, {"000500020000"})

    def test_enroll_refuses(self):
        out = subprocess.run([base.BIN, "--enroll", "-c", self.conf(protocol=2, auth_key_file=self.key_file())],
                             capture_output=True, text=True, timeout=10)
        self.assertEqual(out.returncode, 2)
        self.assertIn("no certificate to ask for", out.stderr)
        self.assertEqual(os.listdir(self.pki), ["auth-key"])

    # ---- a reflector that is none

    def test_login_out_of_order(self):
        for does, why, answers in (("no key", "127.0.0.1 let us in without asking for the auth key", 0),
                                   ("asks twice", "127.0.0.1 asked for the auth key twice", 1)):
            with self.subTest(does=does):
                r = self.reflector(does=does)
                self.start(protocol=2, port=r.port, auth_key_file=self.key_file())
                self.assertTrue(self.pump(5, lambda: self.state.get("conn") == "3"), self.said())
                self.assertIn(f"conn reconnecting {why}", self.lines)
                self.assertEqual((len(r.messages(ANSWER)), r.udp_in), (answers, []))

    def test_silent_server(self):
        """It takes the connection, its heart beats, and it never asks: given up after 20 s"""
        r = self.reflector(does="silent")
        self.start(protocol=2, port=r.port, auth_key_file=self.key_file())
        self.pump(15)
        self.assertEqual(self.state.get("conn"), "1")
        self.assertTrue(self.pump(8, lambda: self.state.get("conn") == "3"), self.said())
        self.assertIn("127.0.0.1 does not answer the login", " ".join(self.lines))

    def test_stop_while_it_connects(self):
        """The app lets go of a login that hangs: the helper ends at once"""
        r = self.reflector(does="silent")
        self.start(protocol=2, port=r.port, auth_key_file=self.key_file())
        self.assertTrue(self.pump(5, lambda: r.connections == 1))
        t = time.monotonic()
        self.sock.close()
        self.assertEqual(self.p.wait(5), 0)
        self.assertLess(time.monotonic() - t, 2)

    # ---- the datagrams

    def test_strangers(self):
        """Audio from another port, for another login, a repeat and an old number: none of it is played"""
        r = self.reflector()
        self.login(r)
        self.assertTrue(self.pump(3, lambda: r.node is not None))
        r.datagram(HEARTBEAT)
        r.talker(True)
        packets = [m[6:] for _, m in OVER]
        other = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.addCleanup(other.close)
        for i, p in enumerate(packets[:20]):
            r.datagram(AUDIO, p, seq=2 + i, sock=other)               # the right number, another port
            r.datagram(AUDIO, p, seq=2 + i, client=r.client_id + 1)   # another login's
            r.datagram(AUDIO, p, seq=0)                               # the first number again
            r.datagram(AUDIO, p, seq=0x9000 + i)                      # nearer behind the next than before it
            r.datagram(AUDIO, struct.pack(">H", 4000) + p[2:], seq=2 + i)    # longer than it is
            self.pump(0.02)
        self.pump(1)
        self.assertEqual(self.audio_in, 0, self.said())
        for p in packets:                                             # and the real one still is
            r.datagram(AUDIO, p)
            self.pump(0.02)
        self.assertTrue(self.pump(2, lambda: self.audio_in > 50), self.audio_in)
        self.assertEqual((self.state["conn"], r.connections), ("2", 1))

    def test_numbers_wrap_and_gaps(self):
        """Past 65535 to 0, and a hole in the numbers: the sound goes on"""
        r = self.reflector()
        self.login(r)
        self.assertTrue(self.pump(3, lambda: r.node is not None))
        r.talker(True)
        r.datagram(HEARTBEAT, seq=0x7000)
        r.datagram(HEARTBEAT, seq=0xe000)
        r.seq = 0xffe0
        for i, (_, m) in enumerate(OVER):
            if i not in (20, 21, 40):
                r.datagram(AUDIO, m[6:])
            else:
                r.seq = (r.seq + 1) & 0xffff                          # lost on the way
            self.pump(0.02)
        self.assertLess(r.seq, 100)
        self.assertTrue(self.pump(2, lambda: self.audio_in >= 58), self.audio_in)

    def test_what_it_writes_stays_on_its_line(self):
        """A callsign or an error with line breaks in it is no second line to the app"""
        r = self.reflector()
        self.login(r)
        r.talker(True, call="N0AAA\ntx on 8\ncert valid 1 1")
        r.tell(struct.pack(">H", ERROR) + string("no\ntg 1745 1\r\x1b[2J"))
        self.pump(1)
        self.assertEqual(self.state["tx"], "0")
        self.assertEqual((self.state["tg"], self.state["cert"]), ("8", "unused"))
        with open(self.err) as f:
            self.assertNotRegex(f.read(), r"[\x00-\x09\x0b-\x1f]")


if __name__ == "__main__":
    unittest.main()
