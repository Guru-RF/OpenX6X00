#!/usr/bin/env python3
"""The PC build's GUI and the QRZ Logbook automatic upload (#64), in host_shots.py's sandbox (no network but its own
loopback), with a stand-in for QRZ's API on 127.0.0.1 that takes a duplicate as a new QSO. Not part of `make test`:
it needs a host build, bwrap, PipeWire, Pillow and tesseract.

    python3 -I -B tools/qrz_auto/qrz_gui_probe.py <host build dir> <out dir>

What runs is the GUI itself, logging through its own save path (dialog_field_qso_log -> day_log_add ->
qso_file_add -> field_log_add_upload), not the test's writer:

1. Start. The card has the upload switched on and one QSO that waited at the last switch off (DL0OLD). A little
   after its start the GUI runs x6100-qrz, which sends it.
2. The probe pairs with the GUI's remote server as a browser does (the code the radio shows on its screen, read
   from a screen dump) and logs three QSOs with its "log" command, the phone logger's:
   DL1ABC: the stand-in answers; DL2DEF: the stand-in takes it and loses the answer; DL3GHI: answered again.

<out dir> gets probe.json (the stand-in's requests: callsigns and the number of the made-up key, never the key; the
remote server's answers without the pairing token; the lines read off the screen), the screens as PNG and the
card's field/ folder after the run, without qrz.conf. Exit 0 when each of the four QSOs got one INSERT, DL2DEF is in
qrz.unconfirmed.adi and nowhere twice, the day's log holds the three QSOs and the screen said so.

    python3 -I -B tools/qrz_auto/qrz_gui_probe.py serve      (inside the sandbox: the stand-in and the browser)

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import base64
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path[:0] = [HERE, os.path.join(TOP, "tools", "screenshots")]
sys.dont_write_bytecode = True
import qrz_auto_test as t  # noqa: E402

PORT = 18064
OUT = "/tmp/probe"   # in the sandbox


class Ws:
    """A WebSocket client for the GUI's remote server: text frames out (masked), text frames in"""

    def __init__(self, port):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=10)
        key = base64.b64encode(os.urandom(16)).decode()
        self.s.sendall((f"GET / HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                        f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
        self.buf = b""
        while b"\r\n\r\n" not in self.buf:
            self.buf += self.s.recv(4096)
        head, _, self.buf = self.buf.partition(b"\r\n\r\n")
        if b" 101 " not in head.split(b"\r\n")[0]:
            raise OSError("no WebSocket: " + head.split(b"\r\n")[0].decode())

    def send(self, text):
        data, mask = text.encode(), os.urandom(4)
        head = bytes([0x81, 0x80 | len(data)]) if len(data) < 126 else bytes([0x81, 0xFE]) + struct.pack(">H", len(data))
        self.s.sendall(head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(data)))

    def need(self, n):
        while len(self.buf) < n:
            chunk = self.s.recv(65536)
            if not chunk:
                raise OSError("closed")
            self.buf += chunk

    def text(self, timeout):
        """The next text frame, None at the timeout; binary frames are passed over"""
        end = time.time() + timeout
        while time.time() < end:
            self.s.settimeout(max(0.05, end - time.time()))
            try:
                self.need(2)
                op, n, at = self.buf[0] & 15, self.buf[1] & 127, 2
                if n == 126:
                    self.need(4)
                    n, at = struct.unpack(">H", self.buf[2:4])[0], 4
                elif n == 127:
                    self.need(10)
                    n, at = struct.unpack(">Q", self.buf[2:10])[0], 10
                self.need(at + n)
            except socket.timeout:
                return None
            data, self.buf = self.buf[at:at + n], self.buf[at + n:]
            if op == 1:
                return data.decode("utf-8", "replace")
        return None

    def listen(self):
        """Every frame read as it comes (a client that does not read is dropped); the answers kept"""
        self.got = []

        def run():
            try:
                while True:
                    text = self.text(3600)
                    if text and text.split()[0] in ("paired", "logged", "err", "role"):
                        self.got.append(text)
            except OSError:
                self.got.append("closed")
        t.threading.Thread(target=run, daemon=True).start()

    def wait(self, start, timeout=20):
        """The first answer that starts with start, taken off the list"""
        end = time.time() + timeout
        while time.time() < end:
            for text in list(self.got):
                if text.startswith(start):
                    self.got.remove(text)
                    return text
            time.sleep(0.1)
        return None


def gui_pid():
    """The GUI this process was started by (inside.sh, which becomes the GUI): never another x6100_gui of this PC"""
    pid = os.getppid()
    for _ in range(6):
        with open(f"/proc/{pid}/comm") as f:
            if f.read().strip() == "x6100_gui":
                return pid
        with open(f"/proc/{pid}/stat") as f:
            pid = int(f.read().rsplit(")", 1)[1].split()[1])
    raise OSError("the GUI is not a parent of this process")


def screen(name):
    """The GUI's screen as OUT/name.png (its SIGUSR1 dump), and the line in its message box as tesseract reads it"""
    from PIL import Image, ImageOps
    from raw2png import raw_image
    raw = "/tmp/screen.raw"
    if os.path.exists(raw):
        os.remove(raw)
    os.kill(gui_pid(), 10)
    for _ in range(50):
        if os.path.exists(raw) and os.path.getsize(raw) == 480 * 800 * 4:
            break
        time.sleep(0.1)
    with open(raw, "rb") as f:
        im = raw_image(f.read())
    im.save(os.path.join(OUT, name + ".png"))
    box = ImageOps.autocontrast(ImageOps.invert(im.crop((100, 272, 700, 346)).convert("L")))
    box = box.resize((box.width * 3, box.height * 3), Image.LANCZOS)
    box.save("/tmp/box.png")
    r = subprocess.run(["tesseract", "/tmp/box.png", "-", "--psm", "7"], capture_output=True, text=True)
    return " ".join(r.stdout.split())


def serve():
    os.makedirs(OUT, exist_ok=True)
    out = {"ws": [], "screens": {}, "error": ""}
    with open(os.path.join(os.environ["X6100_FIELD_DIR"], "qrz.conf")) as f:   # the made-up key of this run
        key = dict(line.strip().split("=", 1) for line in f if "=" in line)["key1"]

    class Fixed(t.Qrz):
        def __init__(self):
            t.http.server.ThreadingHTTPServer.__init__(self, ("127.0.0.1", PORT), t.Handler)
            self.books = {key: {"call": "ON6URE", "qsos": {}}}
            self.script, self.seen, self.logid = [], [], 1000
            self.takes_duplicates = True
            self.release, self.in_flight = t.threading.Event(), t.threading.Event()
    t.KEYS = (key,)
    qrz = Fixed()
    t.threading.Thread(target=qrz.serve_forever, daemon=True).start()

    def save():
        out["seen"] = [{k: r[k] for k in ("key", "call", "action", "names", "path")} for r in qrz.seen]
        out["logbook"] = sorted(q["call"] for q in qrz.books[key]["qsos"].values())
        with open(OUT + "/probe.json.tmp", "w") as f:
            json.dump(out, f, indent=1)
        os.rename(OUT + "/probe.json.tmp", OUT + "/probe.json")

    def requests(n, timeout):
        end = time.time() + timeout
        while len(qrz.seen) < n and time.time() < end:
            time.sleep(0.2)
        return len(qrz.seen) >= n

    def said(name, word, timeout=12):
        """The screen once its message box has word"""
        end = time.time() + timeout
        line = ""
        while time.time() < end:
            line = screen(name)
            if word in line:
                break
            time.sleep(0.7)
        out["screens"][name] = line
        save()

    try:
        save()
        # 1. the start: the QSO that waited goes by itself
        if not requests(1, 150):
            raise OSError("the GUI did not run the helper after its start")
        said("1-start", "uploaded")
        # 2. paired as a browser is: the code on the radio's screen
        ws = Ws(50002)
        ws.listen()
        ws.send("pair?")
        code = None
        for _ in range(12):
            m = re.search(r"(?<!\d)(\d{6})(?!\d)", screen("2-pair").replace(" ", "")[-12:])
            if m:
                code = m.group(1)
                break
            time.sleep(0.7)
        if not code:
            raise OSError("no pair code read off the screen")
        ws.send(f"pair {code} qrz-probe")
        paired = ws.wait("paired ") or ""
        out["ws"].append(" ".join(["paired", "(token)"] + paired.split()[2:]))
        if not paired:
            raise OSError("not paired: " + "; ".join(x for x in ws.got if x.startswith("err")))
        ws.send("panel 1")   # the answer to a log goes to the session's panel pages
        for n, (call, script, word) in enumerate((("DL1ABC", [], "uploaded"), ("DL2DEF", ["lost"], "confirmed"),
                                                   ("DL3GHI", [], "uploaded")), 2):
            qrz.script = list(script)
            ws.send(f"log {call}|59|57|Probe")
            out["ws"].append(f"log {call}: " + (ws.wait("logged ") or "no answer"))
            if not requests(n, 30):
                raise OSError(f"no request for {call}")
            said(f"{n + 1}-{call}", word)
            time.sleep(3)
    except Exception as e:   # told in probe.json: this process has no other way out
        out["error"] = f"{type(e).__name__}: {e}"
    out["done"] = True
    save()
    while True:
        time.sleep(1)


def main(build, out):
    os.makedirs(out, exist_ok=True)
    data = tempfile.mkdtemp(prefix="qrz-gui-probe-")
    field = os.path.join(data, "field")
    os.makedirs(os.path.join(field, "logs"))
    with open(os.path.join(field, "qrz.conf"), "w") as f:
        f.write(f"active=1\ncall1=ON6URE\nkey1={t.KEY_A}\n")
    with open(os.path.join(field, "qrz_auto.conf"), "w") as f:
        f.write(f"enabled=1\ngen={t.GEN}\n")
    for call, when, gen in (("DL9PRE", t.T0 - 86400, "-"), ("DL0OLD", t.T0, "auto")):   # one from before the switch on
        subprocess.run([t.TOOL, field, gen, "20261205.adi" if gen == "-" else t.DAY, call, str(when), "FT8", "ON6URE"],
                       check=True)
    with open(os.path.join(build, "CMakeCache.txt")) as f:   # the PC build's /mnt: the helper is told, as on a PC
        mnt = next(line.split("=", 1)[1].strip() for line in f if line.startswith("HOST_DATA_DIR:"))
    env = dict(os.environ, X6100_FIELD_DIR=os.path.join(mnt, "field"),
               PATH=os.path.join(TOP, "rootfs", "usr", "sbin") + ":" + os.environ.get("PATH", ""),
               X6100_QRZ_API=f"http://127.0.0.1:{PORT}/api")
    r = subprocess.run([sys.executable, os.path.join(TOP, "tools", "screenshots", "host_shots.py"), build, "sleep 170",
                        out, "--data", data, "--keep", "--set", "callsign=ON6URE", "--serve",
                        f"{sys.executable} -I -B {os.path.abspath(__file__)} serve"],
                       env=env, capture_output=True, text=True)
    run = next((line.split(": ", 1)[1] for line in r.stdout.splitlines() if line.startswith("run folder: ")), None)
    if r.returncode or not run:
        sys.exit(f"host_shots failed ({r.returncode}): {r.stderr[-400:]}")
    try:
        probe = os.path.join(run, "tmp", "probe")
        with open(os.path.join(probe, "probe.json")) as f:
            got = json.load(f)
        for name in os.listdir(probe):
            shutil.copy(os.path.join(probe, name), os.path.join(out, name))
        shutil.rmtree(os.path.join(out, "field"), ignore_errors=True)
        shutil.copytree(os.path.join(run, "data", "field"), os.path.join(out, "field"),
                        ignore=shutil.ignore_patterns("qrz.conf", ".qrz.lock"))     # not the file with the key
    finally:
        shutil.rmtree(run, ignore_errors=True)
        shutil.rmtree(data, ignore_errors=True)

    def read(name):
        try:
            with open(os.path.join(out, "field", name), errors="replace") as f:
                return f.read()
        except OSError:
            return ""
    day = "".join(read("logs/" + n) for n in sorted(os.listdir(os.path.join(out, "field", "logs"))))
    checks = {
        "no error in the sandbox": not got["error"] and got.get("done") is True,
        "one INSERT each, in order, with the profile's key": [(r["call"], r["key"], r["action"]) for r in got["seen"]]
        == [(c, 0, "INSERT") for c in ("DL0OLD", "DL1ABC", "DL2DEF", "DL3GHI")],
        "one copy each in a logbook that takes duplicates": got["logbook"] == ["DL0OLD", "DL1ABC", "DL2DEF", "DL3GHI"],
        "the QSO from before the switch on was not sent": "DL9PRE" in day and "DL9PRE" not in json.dumps(got["seen"]),
        "the GUI logged the three QSOs": all(got["ws"][n + 1].endswith("logged ok") for n in range(3))
        and all(day.count(f"<CALL:6>{c} ") == 1 for c in ("DL1ABC", "DL2DEF", "DL3GHI")),
        "its notes were all read": read("qrz.outbox") == "" and json.loads(read("qrz.queue")) == [],
        "DL2DEF set aside, once": read("qrz.unconfirmed.adi").count("<CALL:6>DL2DEF ") == 1
        and read("qrz.unconfirmed.adi").count("<eor>") == 1,
        "the screen said uploaded": all("uploaded" in got["screens"].get(k, "")
                                        for k in ("1-start", "3-DL1ABC", "5-DL3GHI")),
        "the screen said not confirmed": "confirmed" in got["screens"].get("4-DL2DEF", ""),
        "no key in what is kept": t.KEY_A not in json.dumps(got) + day + read("qrz.queue") + read("qrz.state")
        + read("qrz.unconfirmed.adi"),
    }
    for what, ok in checks.items():
        print(("ok    " if ok else "FAIL  ") + what)
    print(json.dumps({"ws": got["ws"], "screens": got["screens"], "error": got["error"],
                      "last": json.loads(read("qrz.state") or "{}").get("last", {}).get("result")}, indent=1))
    print("GUI PROBE OK" if all(checks.values()) else "GUI PROBE FAILED")
    return 0 if all(checks.values()) else 1


if __name__ == "__main__":
    if sys.argv[1:] == ["serve"]:
        serve()
    elif len(sys.argv) == 3:
        sys.exit(main(os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])))
    else:
        sys.exit(__doc__)
