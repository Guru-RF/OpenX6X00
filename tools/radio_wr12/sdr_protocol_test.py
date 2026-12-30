# SPDX-License-Identifier: LGPL-2.1-or-later
"""The real receiver helper and five loopback servers. No DNS, directories or tunnels."""
from contextlib import contextmanager
import json
from pathlib import Path
import socket
import struct
import subprocess
import sys
import unittest
from urllib.parse import parse_qs, urlsplit

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS / "freedv_report"))
from fdvr_test import Server

HELPER = TOOLS.parent / "rootfs/usr/sbin/x6100-sdr"
SECRET = "test #42"


@contextmanager
def receiver(kind):
    server = Server()
    gui, child = socket.socketpair(socket.AF_UNIX, socket.SOCK_SEQPACKET)
    gui.settimeout(4)
    proc = subprocess.Popen([sys.executable, "-B", HELPER], stdin=child, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    child.close()
    try:
        gui.send(f"{kind}\thttp://127.0.0.1:{server.port}/rx/\t{SECRET}\tON6URE/P\t7100000\tUSB".encode())
        yield server, gui
    finally:
        gui.close()
        server.close()
        try:
            out, err = proc.communicate(timeout=2)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            raise
        assert not out and not err, "receiver helper wrote unexpected output"


def http(server, path, body):
    c = server.accept(answer=False)
    assert c.request.split()[1] == "/rx/" + path
    c.sock.settimeout(2)
    while len(c.buf) < int(c.headers.get("content-length", 0)):
        c.buf += c.sock.recv(4096)
    c.sock.sendall(b"HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n" + body)
    c.close()
    return c.buf


class Receivers(unittest.TestCase):
    def test_kiwi(self):
        for kind in ("KiwiSDR", "Web-888"):
            with self.subTest(kind=kind), receiver(kind) as (server, gui):
                ws = server.accept()
                self.addCleanup(ws.close)
                self.assertRegex(ws.request, r"GET /rx/\d+/SND ")
                self.assertEqual(ws.recv(), "SET auth t=prot p=test%20%2342")
                ws.frame(2, b"MSG badp=0 audio_rate=12000 sample_rate=12000")
                setup = [ws.recv() for _ in range(6)]
                self.assertIn("SET ident_user=ON6URE%2FP", setup)
                self.assertIn("SET mod=usb low_cut=300 high_cut=2700 freq=7100.000", setup)
                ws.frame(2, b"SND" + bytes(7) + struct.pack(">hh", 123, -456))
                self.assertEqual(gui.recv(64), struct.pack("<Hhh", 12000, 123, -456))
                gui.send(b"7100100 LSB")
                self.assertEqual(ws.recv(), "SET mod=lsb low_cut=-2700 high_cut=-300 freq=7100.100")

    def test_refused(self):
        with receiver("KiwiSDR") as (server, gui):
            ws = server.accept()
            self.addCleanup(ws.close)
            ws.recv()
            ws.frame(2, b"MSG badp=1")
            self.assertEqual(gui.recv(64), b"P")

    def test_uber(self):
        with receiver("UberSDR") as (server, gui):
            login = json.loads(http(server, "connection", b'{"allowed":true}'))
            self.assertEqual(login["password"], SECRET)
            ws = server.accept()
            self.addCleanup(ws.close)
            url = urlsplit(ws.request.split()[1])
            self.assertEqual(url.path, "/rx/ws")
            fields = parse_qs(url.query)
            self.assertEqual(fields["user_session_id"], [login["user_session_id"]])
            self.assertEqual(fields["frequency"], ["7100000"])
            self.assertEqual(fields["format"], ["opus"])
            # One Opus silence frame, 20 ms at 24 kHz.
            ws.frame(2, struct.pack("<QIB", 1, 12000, 1) + b"\xf8\xff\xfe")
            self.assertEqual(gui.recv(2048), struct.pack("<H", 24000) + bytes(960))
            gui.send(b"7101200 USB")
            self.assertEqual(json.loads(ws.recv()), {"type": "tune", "mode": "usb", "frequency": 7101200})

    def test_openwebrx(self):
        with receiver("OpenWebRX") as (server, gui):
            ws = server.accept()
            self.addCleanup(ws.close)
            self.assertIn("/rx/ws/", ws.request)
            self.assertIn("SERVER DE CLIENT", ws.recv())
            self.assertEqual(json.loads(ws.recv())["type"], "connectionproperties")
            ws.send('{"type":"config","value":{"center_freq":7050000,"samp_rate":200000}}')
            self.assertEqual(json.loads(ws.recv())["params"]["offset_freq"], 50000)
            self.assertEqual(json.loads(ws.recv())["action"], "start")
            ws.frame(2, b"\x02SY")
            ws.frame(2, b"\x02NC" + struct.pack("<hhB", 0, 100, 0x11))
            self.assertEqual(gui.recv(64), struct.pack("<Hhh", 12000, 101, 102))
            gui.send(b"7100100 USB")
            self.assertEqual(json.loads(ws.recv())["params"]["offset_freq"], 50100)

    def test_websdr(self):
        with receiver("WebSDR") as (server, gui):
            http(server, "tmp/bandinfo.js", b"[{centerfreq:3500,samplerate:500},{centerfreq:7100,samplerate:200}]")
            ws = server.accept()
            self.addCleanup(ws.close)
            self.assertIn("/rx/~~stream", ws.request)
            self.assertIn("f=7100.000&band=1", ws.recv())
            self.assertIn("mute=0", ws.recv())
            ws.frame(2, b"\x81\x1f\x40\x80" + b"\xd5" * 128)
            self.assertEqual(gui.recv(512), struct.pack("<H", 8000) + b"\x08\x00" * 128)
            # Width one, step 8, 128 zero residuals and no integrator.
            ws.frame(2, b"\x82\x00\x08\x83\x10\xda" + b"\xaa" * 31 + b"\xa0")
            self.assertEqual(gui.recv(512), struct.pack("<H", 8000) + b"\x04\x00" * 128)
            gui.send(b"7100500 LSB")
            self.assertIn("f=7100.500&band=1&lo=-2.7", ws.recv())


if __name__ == "__main__":
    unittest.main()
