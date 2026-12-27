#!/usr/bin/env python3
"""The QRZ Logbook automatic upload (#64): rootfs/usr/sbin/x6100-qrz on what the GUI's writer logged.

    make -C tools/qrz_auto test            (or: python3 -I -B tools/qrz_auto/qrz_auto_test.py [-v])

Each case has a new folder as /mnt/field, QSOs logged into it by qrz_note_tool (src/field/flog.c: the upload note,
then the QSO, as the GUI does it) and a stand-in for QRZ's API on 127.0.0.1: a logbook per made-up key that serves one
callsign, inserts a QSO once, refuses its duplicate, and can be told to lose an answer, to answer nothing, to refuse.
Nothing talks to QRZ.com and no key here is a real one.

What is shown:
- off until switched on; the logs from before, an imported log and a log copied in are never sent
- each QSO goes to the logbook of its station callsign, with that profile's key only
- no network: no request left, the QSOs wait and go later, in order; the timer's run leaves the wait alone
- a QSO gets one INSERT at most. An answer lost, an HTTP status, a page, a text that is not QRZ's documented answer:
  the QSO is set aside in qrz.unconfirmed.adi for its owner and never sent again, also to a stand-in that would take
  a duplicate as a new QSO (takes_duplicates), where a second request shows as a second copy
- the helper ended at each point of an upload (before the connection, before and after the mark, during the
  request, after QRZ's OK and before it is written, after it is written), the GUI dead between note and QSO, a note
  read twice: no QSO twice
- QRZ's own answers: OK with a LOGID, a duplicate refused, a refused QSO, a refused key, a profile held
- the id of the inserted record under LOGID or LOGIDS, one id; everything else that looks like an OK is not one
- a server's own words (a REASON, a page) and a key it quotes are in no line and no file, also from a state file
  of the helper before
- writers and runs at once; which code writes a note
- the keys are in no line, no file and no URL
- a card from the version before: nothing sent, nothing of Wavelog's touched

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import hashlib
import http.server
import json
import os
import secrets
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
# QRZ_HELPER: another copy of the helper, to see the cases fail on one that is wrong
SCRIPT = os.environ.get("QRZ_HELPER") or os.path.join(HERE, "..", "..", "rootfs", "usr", "sbin", "x6100-qrz")
TOOL = os.path.join(HERE, "qrz_note_tool")
# Made up at each run, in the shape of a Logbook API key: no key, real or not, is written in this file
KEY_A, KEY_B, KEY_C = ("-".join(secrets.token_hex(2).upper() for _ in range(4)) for _ in range(3))
KEYS = (KEY_A, KEY_B, KEY_C)
GEN = "0123456789abcdef"
T0 = 1796560000   # 2026-12-06 12:26:40 UTC
DAY = "20261206.adi"


def fields(adif):
    out, i, b = {}, 0, adif.encode()
    while True:
        a = b.find(b"<", i)
        e = b.find(b">", a)
        if a < 0 or e < 0:
            return out
        tag = b[a + 1:e].decode().split(":")
        i = e + 1
        if len(tag) >= 2 and tag[1].isdigit():
            out[tag[0].lower()] = b[i:i + int(tag[1])].decode("utf-8", "replace")
            i += int(tag[1])


class Qrz(http.server.ThreadingHTTPServer):
    """QRZ's API as its Developer Guide has it: name=value pairs in, name=value pairs out. books: key -> the one
    callsign its logbook serves. script: what to do with the next requests instead of answering as QRZ would"""
    daemon_threads = True

    def __init__(self, books):
        super().__init__(("127.0.0.1", 0), Handler)
        self.books = {k: {"call": c, "qsos": {}} for k, c in books.items()}
        self.script, self.seen, self.logid = [], [], 1000
        self.takes_duplicates = False   # a logbook that inserts the same QSO again: nothing in the guide rules it out
        self.release = threading.Event()
        self.in_flight = threading.Event()
        threading.Thread(target=self.serve_forever, daemon=True).start()

    @property
    def url(self):
        return f"http://127.0.0.1:{self.server_address[1]}/api"

    def qsos(self, key):
        return sorted(q["call"] for q in self.books[key]["qsos"].values())

    def answer(self, key, adif):
        book = self.books.get(key)
        if not book:
            return "RESULT=AUTH"
        f = fields(adif)
        if f.get("station_callsign", "").upper() != book["call"]:
            return "RESULT=FAIL&REASON=wrong station_callsign for this logbook&EXTENDED="
        k = (f.get("call"), f.get("qso_date"), f.get("time_on"), f.get("band"), f.get("submode") or f.get("mode"))
        if any(x[0] == k for x in book["qsos"]) and not self.takes_duplicates:
            return "RESULT=FAIL&REASON=Unable to add QSO to database: duplicate&EXTENDED="
        self.logid += 1
        book["qsos"][(k, self.logid)] = f
        return f"RESULT=OK&LOGID={self.logid}&COUNT=1"


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):   # nothing on stderr: a request's line could be taken for a key's
        pass

    def do_POST(self):
        s = self.server
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        form = dict(urllib.parse.parse_qsl(body, keep_blank_values=True))
        key = form.get("KEY", "")
        s.seen.append({"key": KEYS.index(key) if key in KEYS else -1, "names": sorted(form), "path": self.path,
                       "action": form.get("ACTION"), "call": fields(form.get("ADIF", "")).get("call"),
                       "adif": form.get("ADIF", ""), "ua": self.headers.get("User-Agent", ""),
                       "type": self.headers.get("Content-Type", "")})
        what = s.script.pop(0) if s.script else "qrz"
        code, text = 200, ""
        if isinstance(what, tuple):   # (HTTP status, QRZ takes the QSO?, the text sent back)
            code, takes, text = what
            if takes:
                s.answer(key, form.get("ADIF", ""))
            text = text.replace("{id}", str(s.logid)).replace("{key}", key)   # the record's id, the request's key
        elif what == "qrz":
            text = s.answer(key, form.get("ADIF", ""))
        elif what in ("lost", "hang"):   # taken by QRZ, and the answer never arrives
            s.answer(key, form.get("ADIF", ""))
            if what == "hang":
                s.in_flight.set()
                s.release.wait(30)
            self.close_connection = True
            return
        elif what == "void":   # not taken, and no answer either
            self.close_connection = True
            return
        elif what == "500":
            code, text = 500, "Internal Server Error"
        elif what in ("500 ok", "502 fail", "200 ok no logid", "200 ok count 0", "200 replace", "200 OK"):
            # QRZ took it, and what comes back is not one of its documented answers to an INSERT
            real = s.answer(key, form.get("ADIF", ""))
            code = int(what[:3])
            text = {"500 ok": real, "502 fail": "RESULT=FAIL&REASON=upstream timed out",
                    "200 ok no logid": "RESULT=OK", "200 ok count 0": "RESULT=OK&LOGID=5&COUNT=0",
                    "200 replace": "RESULT=REPLACE&LOGID=5&COUNT=1", "200 OK": "OK"}[what]
        elif what == "html":
            text = "<html><body>Sign in to the WiFi</body></html>"
        elif what == "auth":
            text = "RESULT=AUTH"
        elif what == "badkey":
            text = f"RESULT=FAIL&REASON=invalid api key {key}"
        elif what == "refuse":
            text = "RESULT=FAIL&REASON=QSO date outside of the logbook date range"
        data = text.encode()
        self.send_response(code)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(data)


def closed_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Case(unittest.TestCase):
    books = {KEY_A: "ON6URE", KEY_B: "ON6URE/P"}
    profiles = "active=1\ncall1=ON6URE\nkey1=%s\ncall2=ON6URE/P\nkey2=%s\n" % (KEY_A, KEY_B)

    def setUp(self):
        self.mnt = tempfile.mkdtemp(prefix="qrz-auto-")     # the card's DATA partition, /mnt
        self.dir = os.path.join(self.mnt, "field")
        os.makedirs(os.path.join(self.dir, "logs"))
        self.qrz = Qrz(self.books)
        self.said = []
        self.n = 0
        self.write("qrz.conf", self.profiles)

    def tearDown(self):
        self.no_key_anywhere()
        self.qrz.release.set()
        self.qrz.shutdown()
        self.qrz.server_close()
        shutil.rmtree(self.mnt)

    # the card

    def path(self, name):
        return os.path.join(self.dir, name)

    def write(self, name, text):
        with open(self.path(name), "w") as f:
            f.write(text)

    def read(self, name, default=None):
        try:
            with open(self.path(name), errors="replace") as f:
                return f.read()
        except OSError:
            return default

    def json(self, name, default=None):
        text = self.read(name)
        return json.loads(text) if text else default

    def switch_on(self, gen=GEN):
        self.write("qrz_auto.conf", f"enabled=1\ngen={gen}\n")

    def log(self, call, mode="FT8", me="ON6URE", gen="auto", name=DAY, crash=False, t=None):
        """One QSO as the GUI logs it: with its upload note when qrz_auto.conf says the upload is on (gen "auto",
        the GUI's own reading of the file); gen None: never a note"""
        self.n += 1
        r = subprocess.run([TOOL, self.dir, gen or "-", name, call, str(t or T0 + 60 * self.n), mode, me] +
                           (["crash"] if crash else []))
        self.assertEqual(r.returncode, 9 if crash else 0)

    # the helper

    def env(self, url=None):
        return {"PATH": os.environ.get("PATH", ""), "X6100_FIELD_DIR": self.dir, "X6100_FW": "0.0-test",
                "X6100_QRZ_API": url or self.qrz.url}

    def sync(self, *more, url=None):
        r = subprocess.run([sys.executable, "-I", "-B", SCRIPT, "sync", *more], env=self.env(url),
                           capture_output=True, text=True, timeout=120)
        self.assertEqual(r.stderr, "")
        self.said.append(r.stdout)
        self.assertEqual(r.stdout.count("\n"), 1, r.stdout)
        return r.stdout.strip()

    def sent(self, call=None):
        return [r for r in self.qrz.seen if call in (None, r["call"])]

    def no_key_anywhere(self):
        """The keys are in qrz.conf and nowhere else: no line of the helper, no file it wrote, no URL"""
        for key in KEYS:   # assertFalse with the place: a failure here must not print the key either
            self.assertFalse(key in "".join(self.said), "a key in a line of the helper")
            for r in self.qrz.seen:
                self.assertFalse(key in r["path"], "a key in a URL")
                self.assertFalse(key in r["ua"], "a key in the User-Agent")
            for root, _, names in os.walk(self.dir):
                for name in names:
                    if name != "qrz.conf":
                        with open(os.path.join(root, name), "rb") as f:
                            self.assertFalse(key.encode() in f.read(), "a key in " + name)


class OptIn(Case):
    def test_off_until_switched_on(self):
        self.log("DL1ABC")                                   # no qrz_auto.conf: a card that never had it
        self.assertEqual(self.sync(), "off")
        # what is not the web page's switch on is off, to the GUI's writer (no note) and to the helper
        for conf in ("enabled=0\ngen=%s\n" % GEN, "enabled=1\n", "gen=%s\n" % GEN, "enabled=1\ngen=\n",
                     "enabled=1\ngen=../x y\n", "enabled=1\ngen=%s\nenabled=0\n" % GEN, "enabled=10\ngen=ab\n", "",
                     "enabled=1\ngen=%s\n" % ("a" * 40)):
            self.write("qrz_auto.conf", conf)
            self.log("DL2DEF")
            self.assertEqual(self.sync(), "off", conf)
            self.assertEqual(self.read("qrz.outbox"), None, conf)
        self.assertEqual(self.sent(), [])
        self.assertEqual(sorted(os.listdir(self.dir)), ["logs", "qrz.conf", "qrz_auto.conf"])

    def test_no_profile_with_callsign_and_key(self):
        self.write("qrz.conf", f"key={KEY_A}\n")             # the old single key: whose logbook is not known
        self.switch_on()
        self.log("DL1ABC")
        self.assertEqual(self.sync(), "off")
        self.write("qrz.conf", f"active=1\ncall1=\nkey1={KEY_A}\ncall2=ON6URE\nkey2=\n")
        self.assertEqual(self.sync(), "off")
        self.assertEqual(self.sent(), [])

    def test_only_qsos_logged_while_on(self):
        """The logs from before, an imported log, a log copied onto the card: none has a note, none is sent"""
        for call in ("DL1OLD", "DL2OLD", "DL3OLD"):
            self.log(call, gen=None)                          # the day's log, before the switch on
        self.log("F4OLD", gen=None, name="2026-12-01-ONFF-0001.adi")
        imported = ("OpenX6X00\n<EOH>\n<CALL:5>W1IMP <QSO_DATE:8>20261206 <TIME_ON:6>120000 <BAND:3>20m <MODE:3>FT8 "
                    "<STATION_CALLSIGN:6>ON6URE <EOR>\n")
        for name in ("incoming_log.adi", "ft_log.adi", "js8call_log.adi"):   # /mnt's own logs, next to field/
            with open(os.path.join(self.mnt, name), "w") as f:
                f.write(imported)
        self.write("logs/copied.adi", "x\n<EOH>\n<CALL:5>W1CPY <QSO_DATE:8>20261206 <TIME_ON:6>130000 <BAND:3>20m "
                                      "<MODE:3>FT8 <STATION_CALLSIGN:6>ON6URE <EOR>\n")
        self.switch_on()
        self.assertEqual(self.sync(), "ok")
        self.log("DL4NEW")                                   # into the same day's log as the old ones
        self.assertEqual(self.sync(), "ok 1 QRZ: DL4NEW uploaded")
        self.assertEqual([r["call"] for r in self.sent()], ["DL4NEW"])
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL4NEW"])
        for name in ("incoming_log.adi", "ft_log.adi", "js8call_log.adi"):
            with open(os.path.join(self.mnt, name)) as f:
                self.assertEqual(f.read(), imported)

    def test_switched_off_and_on_again(self):
        """A QSO that waited when the upload was switched off is not sent after the next switch on"""
        self.switch_on()
        self.log("DL1ABC")
        self.assertRegex(self.sync(url=f"http://127.0.0.1:{closed_port()}/api"), "^retry 1 QRZ: no connection")
        self.write("qrz_auto.conf", "enabled=0\n")
        self.log("DL2OFF")
        self.assertEqual(self.sync(), "off")
        self.switch_on("fedcba9876543210")
        self.log("DL3NEW")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL3NEW uploaded")
        self.assertEqual([r["call"] for r in self.sent()], ["DL3NEW"])
        self.assertEqual(self.json("qrz.queue"), [])
        self.assertEqual(self.json("qrz.state")["last"]["dropped"]["gen"], 1)


class Target(Case):
    def test_each_qso_to_the_logbook_of_its_callsign(self):
        self.switch_on()
        self.log("DL1ABC", me="ON6URE")
        self.log("DL2DEF", me="ON6URE/P", mode="FT4")
        self.log("DL3GHI", me="ON6URE", mode="SSB")
        self.assertEqual(self.sync(), "ok 3 QRZ: 3 QSOs uploaded")
        self.assertEqual([(r["call"], r["key"]) for r in self.sent()], [("DL1ABC", 0), ("DL2DEF", 1), ("DL3GHI", 0)])
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL1ABC", "DL3GHI"])
        self.assertEqual(self.qrz.qsos(KEY_B), ["DL2DEF"])
        for r in self.sent():   # the request QRZ documents, and nothing more: no OPTION=REPLACE
            self.assertEqual(r["names"], ["ACTION", "ADIF", "KEY"])
            self.assertEqual((r["action"], r["path"], r["ua"]), ("INSERT", "/api", "OpenX6X00/0.0-test"))
            self.assertEqual(r["type"], "application/x-www-form-urlencoded")
        f = fields(self.sent("DL2DEF")[0]["adif"])   # the record as logged, nothing rewritten
        self.assertEqual((f["station_callsign"], f["mode"], f["submode"], f["name"]),
                         ("ON6URE/P", "MFSK", "FT4", 'Jürgen "Jo" \\ M'))
        self.assertTrue(self.sent("DL2DEF")[0]["adif"].endswith("<eor>"))
        self.assertEqual(self.sync(), "ok")
        self.assertEqual(len(self.sent()), 3)

    def test_no_profile_for_a_callsign(self):
        """It waits, and goes with no other profile's key; the others go"""
        self.switch_on()
        self.log("DL1ABC", me="OO9X")
        self.log("DL2DEF", me="ON6URE")
        self.assertEqual(self.sync(), "error QRZ: DL2DEF uploaded, no profile for OO9X, 1 QSO waiting")
        self.assertEqual([r["call"] for r in self.sent()], ["DL2DEF"])
        self.qrz.books[KEY_C] = {"call": "OO9X", "qsos": {}}
        self.write("qrz.conf", self.profiles + f"call3=OO9X\nkey3={KEY_C}\n")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")
        self.assertEqual(self.sent("DL1ABC")[0]["key"], 2)

    def test_two_profiles_with_one_callsign(self):
        """The active one takes it; with neither active, it waits"""
        self.qrz.books[KEY_C] = {"call": "ON6URE", "qsos": {}}
        self.write("qrz.conf", f"active=3\ncall1=ON6URE\nkey1={KEY_A}\ncall3=ON6URE\nkey3={KEY_C}\n")
        self.switch_on()
        self.log("DL1ABC")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")
        self.assertEqual(self.sent()[0]["key"], 2)
        self.write("qrz.conf", f"active=2\ncall1=ON6URE\nkey1={KEY_A}\ncall2=ON6URE/P\nkey2={KEY_B}\n"
                               f"call3=ON6URE\nkey3={KEY_C}\n")
        self.log("DL2DEF")
        self.assertEqual(self.sync(), "error QRZ: no profile for ON6URE, 1 QSO waiting")
        self.assertEqual(len(self.sent()), 1)

    def test_only_qrz_or_loopback(self):
        """X6100_QRZ_API is for these tests: an address that is not loopback gets no request and no key"""
        self.switch_on()
        self.log("DL1ABC")
        for url in ("http://192.0.2.1/api", "https://logbook.example.org/api", "http://localhost.example.org/api",
                    "https://logbook.qrz.com/api?x=1", "https://logbook.qrz.com.example.org/api",
                    f"http://user@127.0.0.1:{self.qrz.server_address[1]}/api", "ftp://127.0.0.1/api"):
            self.assertEqual(self.sync(url=url), "error QRZ: X6100_QRZ_API is for tests on a loopback address only")
        self.assertEqual(self.sent(), [])
        self.assertEqual(self.json("qrz.queue"), None)      # stopped before a note was read
        self.assertIn("DL1ABC", self.read("qrz.outbox"))

    def test_cb_and_no_mode(self):
        """A CB QSO never goes (#286); one logged without a mode waits for it (#92)"""
        self.switch_on()
        self.log("26AT101")
        self.log("DL1ABC", mode="")
        self.assertEqual(self.sync(), "ok")
        self.assertEqual(self.sent(), [])
        self.assertEqual([q["call"] for q in self.json("qrz.queue")], ["DL1ABC"])
        text = self.read("logs/" + DAY)   # the Logs page gives it its mode
        self.assertIn("<FREQ:9>14.074000 <RST_SENT:2>59 <RST_RCVD:2>57 <NAME", text)
        self.write("logs/" + DAY, text.replace("<FREQ:9>14.074000 <RST_SENT:2>59 <RST_RCVD:2>57 <NAME",
                                               "<FREQ:9>14.074000 <MODE:3>SSB <RST_SENT:2>59 <RST_RCVD:2>57 <NAME"))
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")
        self.assertEqual(fields(self.sent()[0]["adif"])["mode"], "SSB")
        self.assertEqual(self.json("qrz.state")["last"]["dropped"]["cb"], 0)


NOT_CONFIRMED = " was sent but not confirmed, and is not sent again: check your QRZ logbook (web page, Field Ops)"

# The helper with one function stood in for, so that it dies (as SIGKILL or a power cut would end it) at a named
# point of one upload: argv is the helper's path and the point
RUNNER = r'''
import importlib.machinery, importlib.util, os, sys
loader = importlib.machinery.SourceFileLoader("x6100_qrz", sys.argv[1])
m = importlib.util.module_from_spec(importlib.util.spec_from_loader("x6100_qrz", loader))
loader.exec_module(m)
point, real_insert, real_save, answered = sys.argv[2], m.insert, m.save_json, []

def insert(key, adif, before_send):
    if point == "before the connection":
        os._exit(9)
    def mark():
        if point == "connected, before the mark":
            os._exit(9)
        before_send()
        if point == "marked, before the request":
            os._exit(9)
    res = real_insert(key, adif, mark)
    answered.append(1)
    if point == "answered OK, before that is written":
        os._exit(9)
    return res

def save_json(path, data):
    real_save(path, data)
    if point == "written as done, still in the queue" and answered and path == m.STATE:
        os._exit(9)

m.insert, m.save_json = insert, save_json
sys.exit(m.main(["sync"]))
'''


class Network(Case):
    def test_offline_then_online(self):
        """No connection: no request left, so the QSOs wait as long as it takes and go once the network is back"""
        self.switch_on()
        down = f"http://127.0.0.1:{closed_port()}/api"
        for call in ("DL1ABC", "DL2DEF"):
            self.log(call)
            for _ in range(3):
                self.assertRegex(self.sync(url=down), "^retry [12] QRZ: no connection, [12] QSOs? waiting$")
        q = self.json("qrz.queue")
        self.assertEqual([(x["call"], x["tried"]) for x in q], [("DL1ABC", 0), ("DL2DEF", 0)])   # no mark
        self.assertEqual(self.read("qrz.outbox"), "")
        self.assertEqual(self.read("qrz.unconfirmed.adi"), None)
        wait = self.json("qrz.state")["wait"]
        self.assertEqual(wait["n"], 6)
        self.assertTrue(3000 < wait["until"] - time.time() <= 3600)              # 5 minutes, doubling to an hour
        # The timer's run inside the wait: not one connection
        self.assertEqual(self.sync("retry"), "retry 2 QRZ: 2 QSOs waiting")
        self.assertEqual(self.sent(), [])
        # A QSO just logged is tried at once, and takes those that waited with it, in the order they were logged
        self.log("DL3GHI")
        self.assertEqual(self.sync(), "ok 3 QRZ: 3 QSOs uploaded")
        self.assertEqual([r["call"] for r in self.sent()], ["DL1ABC", "DL2DEF", "DL3GHI"])
        self.assertEqual(self.json("qrz.state")["wait"], {"n": 0, "until": 0})
        self.assertEqual(self.sync("retry"), "ok")
        self.assertEqual(len(self.sent()), 3)

    def test_positive_answer(self):
        """RESULT=OK with the record's LOGID, HTTP 200: done, with QRZ's logid kept, and never sent again"""
        self.switch_on()
        self.log("DL1ABC")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")
        (done,) = self.json("qrz.state")["done"].values()
        self.assertEqual((done["how"], done["logid"]), ("ok", "1001"))
        for _ in range(3):
            self.assertEqual(self.sync(), "ok")
        self.assertEqual(len(self.sent()), 1)

    def lost(self, what, takes_duplicates):
        self.qrz.takes_duplicates = takes_duplicates
        self.switch_on()
        self.log("DL1ABC")
        self.log("DL2DEF")
        self.qrz.script = [what]
        self.assertEqual(self.sync(), "alert 1 QRZ: DL1ABC" + NOT_CONFIRMED + ", 1 QSO waiting")
        self.assertEqual(len(self.sent()), 1)                                  # DL2DEF was not tried after it
        self.assertEqual([(x["call"], x["tried"]) for x in self.json("qrz.queue")], [("DL2DEF", 0)])
        kept = self.read("qrz.unconfirmed.adi")
        self.assertEqual(kept.count("<CALL:6>DL1ABC "), 1)
        self.assertIn("sent once, not confirmed", kept)
        for _ in range(4):                                                     # the timer, a restart, the next QSOs
            self.sync()
        self.assertEqual(len(self.sent("DL1ABC")), 1)                          # one INSERT, ever
        self.assertEqual(len(self.sent("DL2DEF")), 1)
        self.assertEqual(self.read("qrz.unconfirmed.adi"), kept)
        self.assertEqual(self.json("qrz.queue"), [])
        return self.qrz.qsos(KEY_A)

    def test_answer_lost_after_qrz_took_it(self):
        """The hold of the first candidate: the request arrives, QRZ inserts, the answer is lost. One INSERT, one
        copy, with a logbook that refuses a duplicate and with one that would take it again"""
        self.assertEqual(self.lost("lost", False), ["DL1ABC", "DL2DEF"])

    def test_answer_lost_and_qrz_takes_duplicates(self):
        self.assertEqual(self.lost("lost", True), ["DL1ABC", "DL2DEF"])

    def test_no_answer_and_qrz_did_not_take_it(self):
        """Not in the logbook, and not sent again either: the owner is told and has the record"""
        self.assertEqual(self.lost("void", True), ["DL2DEF"])

    def test_what_is_not_an_answer(self):
        """An HTTP status, a page, a text that looks like QRZ's: none settles whether the QSO is in the logbook
        (here it is, each time), so none ends in "uploaded" and none is followed by a second request"""
        for what in ("500", "500 ok", "502 fail", "html", "200 ok no logid", "200 ok count 0", "200 replace", "200 OK"):
            with self.subTest(what):
                copies = self.lost(what, True)
                self.assertIn(copies, (["DL1ABC", "DL2DEF"], ["DL2DEF"]), what)
                self.assertNotIn("uploaded", "".join(line for line in self.said if "DL1ABC" in line))
                self.tearDown()
                self.setUp()

    def test_duplicate_refused_by_qrz(self):
        """A QSO QRZ already has (uploaded from the LOG tile, or by Wavelog): RESULT=FAIL, not inserted, told as
        already there, not sent again"""
        self.switch_on()
        self.log("DL1ABC")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")
        # the same QSO as another program would send it
        self.qrz.answer(KEY_A, self.sent()[0]["adif"].replace("DL1ABC", "DL9DUP"))
        self.log("DL9DUP", t=T0 + 60)                                           # the time of the QSO above
        self.assertEqual(self.sync(), "ok 1 QRZ: DL9DUP was already there")
        self.assertEqual(self.sync(), "ok")
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL1ABC", "DL9DUP"])
        self.assertEqual(self.read("qrz.unconfirmed.adi"), None)


class Restart(Case):
    """The helper ended at each point of an upload, then started again (the GUI's daemon, a power on). The logbook
    takes duplicates here: a second request would show as a second copy"""

    def die_at(self, point):
        self.qrz.takes_duplicates = True
        self.switch_on()
        self.log("DL1ABC")
        r = subprocess.run([sys.executable, "-I", "-B", "-c", RUNNER, SCRIPT, point], env=self.env(),
                           capture_output=True, text=True, timeout=60)
        self.assertEqual((r.returncode, r.stdout, r.stderr), (9, "", ""), point)

    def after(self, first, requests, copies, unconfirmed):
        self.assertEqual(self.sync(), first)
        for _ in range(3):
            self.assertEqual(self.sync(), "ok")
        self.assertEqual(len(self.sent()), requests)
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL1ABC"] * copies)
        self.assertEqual((self.read("qrz.unconfirmed.adi") or "").count("<CALL:6>DL1ABC "), unconfirmed)
        self.assertEqual(self.json("qrz.queue"), [])

    def test_killed_before_the_connection(self):
        """Nothing left: sent after the restart, once"""
        self.die_at("before the connection")
        self.assertEqual([x["tried"] for x in self.json("qrz.queue")], [0])
        self.after("ok 1 QRZ: DL1ABC uploaded", 1, 1, 0)

    def test_killed_connected_before_the_mark(self):
        """A connection and no request on it: still nothing left, sent after the restart, once"""
        self.die_at("connected, before the mark")
        self.assertEqual([x["tried"] for x in self.json("qrz.queue")], [0])
        self.after("ok 1 QRZ: DL1ABC uploaded", 1, 1, 0)

    def test_killed_marked_before_the_request(self):
        """The mark is on the card and the request never left. The helper cannot tell that from a request that
        left: not sent, the owner is told. The cost of the rule, in its narrowest window"""
        self.die_at("marked, before the request")
        self.assertEqual([x["tried"] for x in self.json("qrz.queue")], [1])
        self.after("alert 0 QRZ: DL1ABC" + NOT_CONFIRMED, 0, 0, 1)

    def test_killed_during_the_request(self):
        """SIGKILL while QRZ has the request and has inserted the QSO"""
        self.qrz.takes_duplicates = True
        self.switch_on()
        self.log("DL1ABC")
        self.qrz.script = ["hang"]
        p = subprocess.Popen([sys.executable, "-I", "-B", SCRIPT, "sync"], env=self.env(), stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE)
        self.assertTrue(self.qrz.in_flight.wait(30))
        p.send_signal(signal.SIGKILL)
        p.communicate()
        self.assertEqual(p.returncode, -signal.SIGKILL)
        self.qrz.release.set()
        self.assertEqual([x["tried"] for x in self.json("qrz.queue")], [1])
        self.after("alert 0 QRZ: DL1ABC" + NOT_CONFIRMED, 1, 1, 1)

    def test_killed_after_ok_before_it_is_written(self):
        """QRZ said OK, and the helper died before that was on the card: in the logbook once, told as not
        confirmed, never sent again"""
        self.die_at("answered OK, before that is written")
        self.assertEqual(self.json("qrz.state", {}).get("done", {}), {})
        self.after("alert 0 QRZ: DL1ABC" + NOT_CONFIRMED, 1, 1, 1)

    def test_killed_after_done_is_written(self):
        """Written as done, and still in the queue: it is done"""
        self.die_at("written as done, still in the queue")
        self.assertEqual([x["tried"] for x in self.json("qrz.queue")], [1])
        self.after("ok", 1, 1, 0)

    def test_marked_qso_survives_the_switch_and_an_edit(self):
        """A QSO with the mark is the owner's to check whatever happened since: the upload switched off and on,
        the QSO deleted from its log"""
        self.die_at("answered OK, before that is written")
        self.write("qrz_auto.conf", "enabled=0\n")
        self.assertEqual(self.sync(), "off")
        self.switch_on("fedcba9876543210")
        text = self.read("logs/" + DAY)
        self.write("logs/" + DAY, "".join(line for line in text.splitlines(True) if "DL1ABC" not in line))
        self.after("alert 0 QRZ: DL1ABC" + NOT_CONFIRMED, 1, 1, 1)

    def test_set_aside_twice(self):
        """Died between the unconfirmed file and the queue: set aside again at the restart, in the file once"""
        self.die_at("answered OK, before that is written")
        q = self.json("qrz.queue")
        self.assertEqual(self.sync(), "alert 0 QRZ: DL1ABC" + NOT_CONFIRMED)
        state = self.json("qrz.state")
        state["done"], state["ids"] = {}, []
        self.write("qrz.state", json.dumps(state))
        self.write("qrz.queue", json.dumps(q))
        self.after("alert 0 QRZ: DL1ABC" + NOT_CONFIRMED, 1, 1, 1)

    def test_gui_died_between_note_and_qso(self):
        """The note is on the card first. A power cut after it leaves a note with no QSO: dropped, nothing sent.
        (The other order would leave a QSO with no note, which would never be uploaded)"""
        self.switch_on()
        self.log("DL1ABC")
        self.log("DL2DEF", crash=True)
        self.assertIn("DL2DEF", self.read("qrz.outbox"))
        self.assertNotIn("DL2DEF", self.read("logs/" + DAY))
        self.log("DL3GHI")
        self.assertEqual(self.sync(), "ok 2 QRZ: 2 QSOs uploaded")
        self.assertEqual([r["call"] for r in self.sent()], ["DL1ABC", "DL3GHI"])
        self.assertEqual(self.json("qrz.state")["last"]["dropped"]["gone"], 1)

    def test_note_cut_short(self):
        """A power cut during the note: half a line. The next note starts on a line of its own and goes"""
        self.switch_on()
        self.log("DL1ABC")
        with open(self.path("qrz.outbox"), "a") as f:
            f.write('\n{"v":1,"id":"6b15a86c00","gen":"0123456789abcdef","log":"20261206.adi","adif":"<CALL:6>DL2D')
        self.log("DL3GHI")
        self.assertEqual(self.sync(), "ok 2 QRZ: 2 QSOs uploaded")
        self.assertEqual(self.json("qrz.state")["last"]["torn"], 1)

    def test_note_read_twice_and_qso_logged_twice(self):
        """A power cut after the queue was written and before the outbox was emptied: the notes are read again. And
        the same QSO logged twice. Neither is sent twice, to a logbook that would take it twice"""
        self.qrz.takes_duplicates = True
        self.switch_on()
        self.log("DL1ABC")
        self.log("DL2DEF")
        notes = self.read("qrz.outbox")
        self.assertRegex(self.sync(url=f"http://127.0.0.1:{closed_port()}/api"), "^retry 2")
        self.write("qrz.outbox", notes)                      # still there, with both in the queue
        self.assertEqual(self.sync(), "ok 2 QRZ: 2 QSOs uploaded")
        self.write("qrz.outbox", notes)                      # and once more, after both were sent
        self.assertEqual(self.sync(), "ok")
        self.log("DL3GHI", t=T0 + 3600)
        self.log("DL3GHI", t=T0 + 3600)
        self.assertEqual(self.sync(), "ok 1 QRZ: DL3GHI uploaded")
        self.assertEqual([r["call"] for r in self.sent()], ["DL1ABC", "DL2DEF", "DL3GHI"])
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL1ABC", "DL2DEF", "DL3GHI"])
        self.assertEqual(self.json("qrz.state")["last"]["dropped"]["twice"], 1)

    def test_state_lost_or_broken(self):
        """qrz.state and qrz.queue unreadable (a card error): the helper starts over with nothing to send. What
        waited is not uploaded; nothing is sent twice"""
        self.qrz.takes_duplicates = True
        self.switch_on()
        self.log("DL1ABC")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")
        self.log("DL2DEF")
        self.assertRegex(self.sync(url=f"http://127.0.0.1:{closed_port()}/api"), "^retry 1")
        for state, queue in (('{"done": {', "[1, 2"), ("[]", "{}"), ("", "")):
            self.write("qrz.state", state)
            self.write("qrz.queue", queue)
            self.assertEqual(self.sync(), "ok")
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL1ABC"])
        self.assertEqual(len(self.sent()), 1)


class Scope(Case):
    def test_writers_and_runs_at_once(self):
        """Four writers logging at once (the GUI's own writer, each QSO under the lock on the logs' folder) while
        the helper runs again and again, two runs at a time: every QSO in the log once and at QRZ once"""
        self.qrz.takes_duplicates = True
        self.switch_on()
        calls = [f"DL{w}S{n:02d}" for w in range(4) for n in range(15)]
        stop = threading.Event()

        def write(w):
            for n in range(15):
                subprocess.run([TOOL, self.dir, "auto", DAY, f"DL{w}S{n:02d}", str(T0 + 100 * w + n), "FT8", "ON6URE"],
                               check=True)

        def run():
            while not stop.is_set():
                subprocess.run([sys.executable, "-I", "-B", SCRIPT, "sync"], env=self.env(), capture_output=True)

        writers = [threading.Thread(target=write, args=(w,)) for w in range(4)]
        runs = [threading.Thread(target=run) for _ in range(2)]
        for th in writers + runs:
            th.start()
        for th in writers:
            th.join()
        stop.set()
        for th in runs:
            th.join()
        self.sync()
        self.assertEqual(self.sync(), "ok")
        self.assertEqual(sorted(r["call"] for r in self.sent()), sorted(calls))
        self.assertEqual(self.qrz.qsos(KEY_A), sorted(calls))
        self.assertEqual(self.read("logs/" + DAY).count("<eor>"), 60)
        self.assertEqual((self.json("qrz.queue"), self.read("qrz.outbox")), ([], ""))
        self.assertEqual(self.read("qrz.unconfirmed.adi"), None)

    def test_the_log_is_the_same_with_and_without(self):
        """The day's log and an activation's log hold the same bytes whether the upload is off, on, or was never
        there: the note goes into qrz.outbox, nothing into the log that Wavelog's upload, the Logs page and Field
        Ops' Upload QRZ read"""
        logs = {}
        for how in ("never", "off", "on"):
            if how == "off":
                self.write("qrz_auto.conf", "enabled=0\n")
            elif how == "on":
                self.switch_on()
            for name in (how + "-day.adi", how + "-2026-12-06-ONFF-0001.adi"):
                for n, (call, mode) in enumerate((("DL1ABC", "FT8"), ("F4XYZ", "SSB"), ("26AT101", "FM"))):
                    self.log(call, mode=mode, name=name, gen="-" if how == "never" else "auto", t=T0 + n)
                logs.setdefault(name.partition("-")[2], set()).add(self.read("logs/" + name))
        self.assertEqual([len(v) for v in logs.values()], [1, 1])
        self.assertEqual(self.read("qrz.outbox").count('"adif"'), 6)

    def test_who_writes_a_note(self):
        """The call scope, read from the sources: the note is written by one function, called from one place in
        the GUI, the one both the day's log and the activation's log go through. ft_log.adi's writer (adif.c), the
        QSO database (qso_log.c) and its import of incoming_log.adi write none"""
        src = os.path.join(HERE, "..", "..", "src")
        found = {}
        for root, _, names in os.walk(src):
            for name in names:
                if name.endswith((".c", ".cpp")):
                    with open(os.path.join(root, name), errors="replace") as f:
                        text = f.read()
                    for word in ("field_log_add_upload(", "qso_file_add(", "QRZ_OUTBOX", "qso_log_import_adif("):
                        if word in text:
                            found.setdefault(word, {})[os.path.relpath(os.path.join(root, name), src)] = \
                                text.count(word)
        self.assertEqual(found["field_log_add_upload("], {"dialog_field.c": 1, "field/flog.c": 1})
        self.assertEqual(found["QRZ_OUTBOX"], {"dialog_field.c": 2})          # its #define and that one call
        self.assertEqual(found["qso_file_add("], {"dialog_field.c": 3})        # itself, day_log_add, activation_log_add
        with open(os.path.join(src, "dialog_field.c")) as f:
            text = f.read()
        for fn in ("static bool day_log_add(", "static bool activation_log_add(const field_qso_t *q, bool udp) {"):
            body = text[text.index(fn):]
            body = body[:body.index("\n}\n")]
            self.assertEqual((body.count("qso_file_add("), body.count("field_log_add(")), (1, 0), fn)
        with open(os.path.join(src, "qso_log.c")) as f:
            self.assertNotIn("field_log", f.read())


class Refused(Case):
    def test_qso_refused(self):
        """A record QRZ does not take: kept for the owner with QRZ's reason, not sent again; the others go"""
        self.switch_on()
        self.log("DL1ABC")
        self.log("DL2DEF")
        self.qrz.script = ["refuse"]
        self.assertEqual(self.sync(), "error QRZ: refused DL1ABC: the date is outside the logbook's range")
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL2DEF"])
        kept = self.read("qrz.failed.adi")
        self.assertIn("<CALL:6>DL1ABC ", kept)
        self.assertIn("QRZ refused it: the date is outside the logbook's range\n", kept)
        self.assertNotIn("QSO date outside of the logbook date range", kept)                # QRZ's own text
        self.assertEqual(self.sync(), "ok")
        self.assertEqual(len(self.sent()), 2)

    def test_key_refused(self):
        """RESULT=AUTH, or a FAIL that names the key: the QSOs wait, none is thrown away, and the key is not in
        the line even when QRZ's answer quotes it"""
        self.switch_on()
        self.log("DL1ABC")
        self.log("DL2DEF", me="ON6URE/P")
        self.qrz.script = ["auth"]
        self.assertEqual(self.sync(), "error QRZ: key refused for ON6URE, 1 QSO waiting")
        self.assertEqual(self.qrz.qsos(KEY_B), ["DL2DEF"])                     # the other logbook is not held up
        self.qrz.script = ["badkey"]
        self.assertEqual(self.sync(), "error QRZ: key refused for ON6URE, 1 QSO waiting")
        self.assertEqual(self.json("qrz.queue")[0]["tried"], 0)
        self.assertEqual(self.read("qrz.failed.adi"), None)
        self.assertEqual(self.read("qrz.unconfirmed.adi"), None)
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")

    def test_profile_held_after_three_refusals(self):
        """A key of another callsign's logbook: every QSO would be refused. After three in a row the profile is
        held and the rest wait, until its profile is saved again"""
        self.write("qrz.conf", f"active=1\ncall1=ON6URE\nkey1={KEY_B}\n")       # ON6URE/P's key
        self.switch_on()
        for n in range(5):
            self.log(f"DL{n}ABC")
        self.assertEqual(self.sync(), "error QRZ: refused DL0ABC: the station callsign is not this logbook's "
                                      "(+2 more), 2 QSOs waiting")
        self.assertEqual(self.json("qrz.state")["hold"]["ON6URE"]["why"], "station")
        self.assertEqual(sorted(self.json("qrz.state")["hold"]["ON6URE"]), ["at", "why"])
        self.assertEqual(len(self.sent()), 3)
        self.assertEqual(self.sync(), "error QRZ: ON6URE is held after refusals: save its profile again, "
                                      "2 QSOs waiting")
        self.assertEqual(len(self.sent()), 3)
        os.rename(self.path("qrz.conf"), self.path("qrz.old"))
        self.write("qrz.conf", f"active=1\ncall1=ON6URE\nkey1={KEY_A}\n")       # the page's Save: a new file
        os.remove(self.path("qrz.old"))
        self.assertEqual(self.sync(), "ok 2 QRZ: 2 QSOs uploaded")
        self.assertEqual(self.qrz.qsos(KEY_A), ["DL3ABC", "DL4ABC"])
        self.assertEqual(self.qrz.qsos(KEY_B), [])


class Answers(Case):
    """What counts as QRZ's "inserted". The guide's table of answers names the record's id LOGID, its example of an
    INSERT's answer LOGIDS. One id under either name is the answer; nothing else that looks like one is"""

    def one(self, answer, code=200, takes=True):
        """DL1ABC gets this answer, DL2DEF QRZ's usual one; then the timer, a restart, the next QSOs"""
        self.qrz.takes_duplicates = True   # a second request for a QSO would show as a second copy
        self.switch_on()
        self.log("DL1ABC")
        self.log("DL2DEF")
        self.qrz.script = [(code, takes, answer)]
        line = self.sync()
        for _ in range(3):
            self.sync()
        self.assertEqual(len(self.sent("DL1ABC")), 1)   # one INSERT, ever, whatever came back
        self.assertEqual(len(self.sent("DL2DEF")), 1)
        self.assertEqual(self.json("qrz.queue"), [])
        return line

    def again(self):   # a new card and a new stand-in for the next case, also after one that failed
        try:
            self.tearDown()
        finally:
            self.setUp()

    def test_one_id_under_either_name(self):
        for answer in ("RESULT=OK&LOGID={id}&COUNT=1",                 # the guide's table of answers
                       "RESULT=OK&LOGIDS={id}&COUNT=1",                # the guide's example
                       "RESULT=OK&LOGID={id}&LOGIDS={id}&COUNT=1",     # both, the same id
                       "RESULT=OK&LOGIDS={id}",
                       "COUNT=1&LOGIDS={id}&RESULT=OK&ACTION=INSERT&EXTENDED=",
                       "RESULT=OK&LOGID=999999999999999999&COUNT=1"):  # 18 digits
            with self.subTest(answer):
                try:
                    self.assertEqual(self.one(answer), "ok 2 QRZ: 2 QSOs uploaded")
                    self.assertEqual(self.qrz.qsos(KEY_A), ["DL1ABC", "DL2DEF"])
                    logids = sorted(d["logid"] for d in self.json("qrz.state")["done"].values())
                    self.assertEqual(logids, sorted(["999999999999999999" if "9999" in answer else "1001", "1002"]))
                    self.assertEqual(self.read("qrz.unconfirmed.adi"), None)
                finally:
                    self.again()

    def test_what_is_not_an_ok(self):
        """QRZ took the QSO each time, and none of these says so: the QSO is set aside, never called uploaded and
        never sent again"""
        for answer in ("RESULT=OK&LOGID=5&LOGIDS=6&COUNT=1",                   # two ids that differ
                       "RESULT=OK&LOGID={id}&LOGID={id}&COUNT=1",              # a field twice
                       "RESULT=OK&LOGIDS={id}&LOGIDS={id}&COUNT=1",
                       "RESULT=OK&LOGID=5&LOGID=6&COUNT=1",
                       "RESULT=OK&LOGIDS=5,6&COUNT=1",                         # a list
                       "RESULT=OK&LOGIDS={id},&COUNT=1",
                       "RESULT=OK&LOGIDS=5+6&COUNT=1",
                       "RESULT=OK&LOGID=0&COUNT=1",                            # not a positive number
                       "RESULT=OK&LOGID=-5&COUNT=1",
                       "RESULT=OK&LOGID=+5&COUNT=1",
                       "RESULT=OK&LOGID=05&COUNT=1",
                       "RESULT=OK&LOGID=5.0&COUNT=1",
                       "RESULT=OK&LOGID=0x5&COUNT=1",
                       "RESULT=OK&LOGID= 5&COUNT=1",
                       "RESULT=OK&LOGID=5 &COUNT=1",
                       "RESULT=OK&LOGID=%35&COUNT=1",                          # "5", %-coded
                       "RESULT=OK&LOGID=\uff15&COUNT=1",                       # a digit that is not ASCII
                       "RESULT=OK&LOGID=\u0665&COUNT=1",
                       "RESULT=OK&LOGID=1234567890123456789&COUNT=1",          # 19 digits
                       "RESULT=OK&LOGID=&COUNT=1",
                       "RESULT=OK&LOGIDS=&COUNT=1",
                       "RESULT=OK&LOGID=&LOGIDS={id}&COUNT=1",
                       "RESULT=OK&COUNT=1",                                    # no id
                       "RESULT=OK&LOGID={id}&COUNT=2",                         # the count
                       "RESULT=OK&LOGID={id}&COUNT=0",
                       "RESULT=OK&LOGID={id}&COUNT=01",
                       "RESULT=OK&LOGID={id}&COUNT=",
                       "RESULT=OK&LOGID={id}&COUNT=1&COUNT=1",
                       "RESULT=OK&RESULT=OK&LOGID={id}&COUNT=1",               # the result twice
                       "RESULT=OK&RESULT=FAIL&LOGID={id}&COUNT=1",
                       "RESULT=FAIL&RESULT=OK&LOGID={id}&COUNT=1",
                       "RESULT=OKAY&LOGID={id}&COUNT=1",                       # another result
                       "RESULT=REPLACE&LOGID={id}&COUNT=1",
                       "RESULT=PARTIAL&LOGIDS={id}&COUNT=1",
                       "RESULT=&LOGID={id}&COUNT=1",
                       "STATUS=OK&LOGID={id}&COUNT=1",
                       "LOGID={id}&COUNT=1",
                       "RESULT=OK&LOGID={id}&COUNT=1&ACTION=DELETE",           # another action
                       "RESULT=OK&LOGID={id}&COUNT=1&ACTION=INSERT&ACTION=INSERT",
                       "RESULT=OK&LOGID={id}&COUNT=1&junk",                    # not name=value pairs
                       "RESULT=OK&&LOGID={id}&COUNT=1",
                       "RESULT=OK&=5&LOGID={id}&COUNT=1",
                       "RESULT=OK;LOGID={id};COUNT=1",
                       "RESULT=OK&LOGID={id}&COUNT=1\nRESULT=FAIL",
                       "<html>RESULT=OK&LOGID={id}&COUNT=1</html>",
                       "RESULT=FAIL&COUNT=1&REASON=inserted",                  # a refusal that counts one
                       "RESULT=AUTH&COUNT=1"):
            with self.subTest(answer):
                try:
                    self.assertEqual(self.one(answer), "alert 1 QRZ: DL1ABC" + NOT_CONFIRMED + ", 1 QSO waiting")
                    self.assertNotIn("uploaded", "".join(line for line in self.said if "DL1ABC" in line))
                    self.assertEqual((self.read("qrz.unconfirmed.adi") or "").count("<CALL:6>DL1ABC "), 1)
                    self.assertEqual(self.read("qrz.failed.adi"), None)
                    self.assertEqual(self.qrz.qsos(KEY_A), ["DL1ABC", "DL2DEF"])   # one copy each at QRZ
                finally:
                    self.again()

    def test_a_good_answer_with_another_status(self):
        for code in (201, 202, 500):
            with self.subTest(code):
                try:
                    self.assertEqual(self.one("RESULT=OK&LOGID={id}&COUNT=1", code),
                                     "alert 1 QRZ: DL1ABC" + NOT_CONFIRMED + ", 1 QSO waiting")
                finally:
                    self.again()

    def test_refusals_stay_refusals(self):
        """FAIL and AUTH, with no COUNT or COUNT=0: not inserted, so the QSO is not set aside as unconfirmed"""
        for answer, line in (("RESULT=FAIL&REASON=Unable to add QSO to database: duplicate&EXTENDED=",
                              "ok 2 QRZ: 1 QSO uploaded, 1 QSO already there"),
                             ("RESULT=FAIL&COUNT=0&REASON=Unable to add QSO to database: duplicate",
                              "ok 2 QRZ: 1 QSO uploaded, 1 QSO already there"),
                             ("RESULT=FAIL&COUNT=0&REASON=QSO date outside of the logbook date range",
                              "error QRZ: refused DL1ABC: the date is outside the logbook's range"),
                             ("RESULT=FAIL", "error QRZ: refused DL1ABC")):
            with self.subTest(answer):
                try:
                    self.assertEqual(self.one(answer, takes=False), line)
                    self.assertEqual(self.read("qrz.unconfirmed.adi"), None)
                finally:
                    self.again()


class ServersWords(Case):
    """A server's own words (a REASON, a page) can quote the key or hold anything else. They are read for what
    they mean and go nowhere: no line of the helper, no file. The stand-in quotes the request's key and a text made
    up at each run in every answer here; a failure names the place, never the text"""

    def setUp(self):
        super().setUp()
        self.mark = "Zq" + secrets.token_hex(8)
        self.echo = " {key} " + self.mark

    def tearDown(self):
        try:
            self.nowhere()
        finally:
            super().tearDown()

    def again(self):
        try:
            self.tearDown()
        finally:
            self.setUp()

    def nowhere(self):
        texts = {"a line of the helper": "".join(self.said)}
        for root, _, names in os.walk(self.dir):
            for name in names:
                if name != "qrz.conf":
                    with open(os.path.join(root, name), errors="replace") as f:
                        texts[name] = f.read()
        for where, text in texts.items():
            for secret, what in [(key, "a key") for key in KEYS] + [(self.mark, "the server's text")]:
                self.assertFalse(secret in text, f"{what} in {where}")

    def fail(self, reason, *calls):
        self.switch_on()
        for call in calls or ("DL1ABC",):
            self.log(call)
        self.qrz.script = [(200, False, "RESULT=FAIL&REASON=" + reason + self.echo + "&EXTENDED=" + self.echo)]
        return self.sync()

    def test_a_refusal_with_no_reason_we_know(self):
        """Otherwise generic: refused, kept for the owner, in the helper's words only"""
        self.assertEqual(self.fail("rejected"), "error QRZ: refused DL1ABC")
        kept = self.read("qrz.failed.adi") or ""
        self.assertTrue("<CALL:6>DL1ABC " in kept, "the QSO is not in qrz.failed.adi")
        self.assertTrue(any(line.startswith("# ") and line.endswith("Z QRZ refused it") for line in kept.splitlines()),
                        "qrz.failed.adi's reason line is not the helper's own wording")
        self.assertEqual(self.json("qrz.state")["last"]["result"], "error QRZ: refused DL1ABC")
        self.assertEqual(self.sync(), "ok")
        self.assertEqual(len(self.sent()), 1)

    def test_what_it_was_about(self):
        for reason, line in (("QSO date outside of the logbook date range",
                              "error QRZ: refused DL1ABC: the date is outside the logbook's range"),
                             ("wrong station_callsign for this logbook",
                              "error QRZ: refused DL1ABC: the station callsign is not this logbook's"),
                             ("Unable to add QSO to database: duplicate", "ok 1 QRZ: DL1ABC was already there"),
                             ("invalid api key", "error QRZ: key refused for ON6URE, 1 QSO waiting"),
                             ("user does not have a valid QRZ subscription",
                              "error QRZ: key refused for ON6URE, 1 QSO waiting")):
            with self.subTest(reason):
                try:
                    self.assertEqual(self.fail(reason), line)
                finally:
                    self.again()

    def test_auth(self):
        self.switch_on()
        self.log("DL1ABC")
        self.qrz.script = [(200, False, "RESULT=AUTH&REASON=" + self.echo)]
        self.assertEqual(self.sync(), "error QRZ: key refused for ON6URE, 1 QSO waiting")
        self.assertEqual(self.json("qrz.queue")[0]["tried"], 0)                # it waits, as before
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")

    def test_key_after_another_refusal(self):
        self.switch_on()
        self.log("DL1ABC")
        self.log("DL2DEF")
        self.qrz.script = ["refuse", (200, False, "RESULT=FAIL&REASON=bad key" + self.echo)]
        self.assertIn("refused DL1ABC", self.sync())
        waiting, = self.json("qrz.queue")
        self.assertEqual((waiting["call"], waiting["tried"], waiting["why"]), ("DL2DEF", 0, "key"))
        self.assertEqual(self.sync(), "ok 1 QRZ: DL2DEF uploaded")

    def test_held_after_three(self):
        """The hold and the wait after it as before; what is kept of the hold is when and a word of the helper's"""
        self.switch_on()
        for n in range(5):
            self.log(f"DL{n}ABC")
        self.qrz.script = [(200, False, "RESULT=FAIL&REASON=rejected" + self.echo)] * 3
        self.assertEqual(self.sync(), "error QRZ: refused DL0ABC (+2 more), 2 QSOs waiting")
        hold = self.json("qrz.state")["hold"]
        self.assertEqual((list(hold), sorted(hold["ON6URE"]), hold["ON6URE"]["why"]), (["ON6URE"], ["at", "why"], "other"))
        self.assertEqual(self.sync(), "error QRZ: ON6URE is held after refusals: save its profile again, "
                                      "2 QSOs waiting")
        self.assertEqual(len(self.sent()), 3)

    def test_no_answer_of_qrz(self):
        """A status or a page that quotes the key: set aside as unconfirmed, with the helper's reason only"""
        for code, text in ((500, "Internal Server Error" + self.echo), (200, "<html>Sign in" + self.echo + "</html>"),
                           (200, "RESULT=OK&LOGID=" + self.echo), (200, self.echo.strip())):
            with self.subTest(text[:12]):
                self.switch_on()
                self.log("DL1ABC")
                self.qrz.script = [(code, True, text)]
                try:
                    self.assertEqual(self.sync(), "alert 0 QRZ: DL1ABC" + NOT_CONFIRMED)
                    self.assertTrue("<CALL:6>DL1ABC " in (self.read("qrz.unconfirmed.adi") or ""), "not set aside")
                    self.assertEqual(self.sync(), "ok")
                    self.assertEqual(len(self.sent()), 1)
                finally:
                    self.again()

    def test_state_of_the_helper_before(self):
        """A qrz.state written by the helper before this one could hold a server's text in its last line and in a
        hold's reason: gone at the first run, also a run that only waits"""
        self.switch_on()
        stale = {"v": 1, "done": {}, "ids": [], "wait": {"n": 1, "until": int(time.time()) + 200},
                 "hold": {"ON6URE": {"at": 5, "reason": "rejected " + self.mark}},
                 "last": {"time": 5, "result": "error QRZ: refused DL9XYZ: " + self.mark, "queue": 1}}
        self.write("qrz.state", json.dumps(stale))
        self.write("qrz.queue", json.dumps([{"id": "0a", "gen": GEN, "log": DAY, "key": "K", "call": "DL9XYZ",
                                             "adif": "<CALL:6>DL9XYZ <eor>", "tried": 0}]))
        self.assertEqual(self.sync("retry"), "retry 1 QRZ: 1 QSO waiting")       # the wait is kept, nothing is sent
        self.assertEqual(self.sent(), [])
        state = self.json("qrz.state")
        self.assertEqual((state["v"], "last" in state, state["wait"]["n"]), (2, False, 1))
        self.assertEqual(state["hold"], {"ON6URE": {"at": 5, "why": "other"}})
        self.nowhere()
        self.sync()
        self.assertEqual(self.json("qrz.state")["v"], 2)


class Edited(Case):
    def rewrite(self, old, new):
        text = self.read("logs/" + DAY)
        self.assertIn(old, text)
        self.write("logs/" + DAY, text.replace(old, new))

    def test_edited_or_deleted_while_waiting(self):
        """What goes is the QSO as its log holds it when it is sent; one deleted since does not go"""
        self.switch_on()
        down = f"http://127.0.0.1:{closed_port()}/api"
        self.log("DL1ABC")
        self.log("DL2DEF")
        self.log("DL3GHI", mode="")
        self.assertRegex(self.sync(url=down), "^retry 3")
        self.rewrite("<CALL:6>DL1ABC <QSO_DATE:8>20261206 <TIME_ON:6>122740 <BAND:3>20m <FREQ:9>14.074000 "
                     "<MODE:3>FT8 <RST_SENT:2>59", "<CALL:6>DL1ABC <QSO_DATE:8>20261206 <TIME_ON:6>122740 "
                     "<BAND:3>20m <FREQ:9>14.074000 <MODE:3>FT8 <RST_SENT:2>44")
        text = self.read("logs/" + DAY)
        self.write("logs/" + DAY, "".join(line for line in text.splitlines(True) if "DL2DEF" not in line))
        self.assertEqual(self.sync(), "ok 1 QRZ: DL1ABC uploaded")
        self.assertEqual(fields(self.sent("DL1ABC")[0]["adif"])["rst_sent"], "44")
        self.assertEqual([q["call"] for q in self.json("qrz.queue")], ["DL3GHI"])   # waits for its mode
        self.assertEqual(self.json("qrz.state")["last"]["dropped"]["gone"], 1)        # DL2DEF
        self.rewrite("<TIME_ON:6>122940 <BAND:3>20m <FREQ:9>14.074000 <RST", "<TIME_ON:6>122940 <BAND:3>20m "
                     "<FREQ:9>14.074000 <MODE:2>CW <RST")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL3GHI uploaded")
        self.assertEqual([r["call"] for r in self.sent()], ["DL1ABC", "DL3GHI"])
        # a call corrected while it waits is another QSO to the note: not sent. Stated in the manual
        self.log("DL4TYP")
        self.assertRegex(self.sync(url=down), "^retry 1")
        self.rewrite("<CALL:6>DL4TYP ", "<CALL:6>DL4TYQ ")
        self.assertEqual(self.sync(), "ok")
        self.assertEqual(self.json("qrz.state")["last"]["dropped"]["gone"], 1)
        self.assertEqual(len(self.sent()), 2)


class Upgrade(Case):
    def digest(self):
        out = {}
        for root, _, names in os.walk(self.dir):
            for name in names:
                with open(os.path.join(root, name), "rb") as f:
                    out[os.path.relpath(os.path.join(root, name), self.dir)] = hashlib.sha256(f.read()).hexdigest()
        return out

    def test_card_of_the_version_before(self):
        """A card as v0.3.x leaves it: QRZ profiles for Field Ops' Upload QRZ, Wavelog set up with QSOs waiting,
        logs. After the update nothing is sent and not a file changes; switched on, still none of those logs goes,
        and Wavelog's files and the logs stay as they were"""
        for n in range(4):
            self.log(f"DL{n}OLD", gen=None)
        self.log("F4OLD", gen=None, name="2026-11-30-ONFF-0001.adi")
        self.write("wavelog.conf", "enabled=1\nurl=http://127.0.0.1:9/\nkey=wl-made-up\nstation_id=1\nsince=1\n")
        self.write("wavelog.queue", json.dumps([{"key": "K", "rev": "r", "call": "DL0OLD", "t": T0, "adif": "x"}]))
        self.write("wavelog.state", json.dumps({"sent": {}, "revs": {}, "files": {}}))
        self.write("hota.conf", "key=made-up\n")
        before = self.digest()
        self.assertEqual(self.sync(), "off")
        self.assertEqual(self.sync("retry"), "off")
        self.assertEqual(self.digest(), before)
        self.switch_on()
        self.assertEqual(self.sync(), "ok")
        self.log("DL9NEW")
        self.assertEqual(self.sync(), "ok 1 QRZ: DL9NEW uploaded")
        self.assertEqual([r["call"] for r in self.sent()], ["DL9NEW"])
        after = self.digest()
        for name in before:
            if name not in ("logs/" + DAY,):
                self.assertEqual(after[name], before[name], name)
        self.assertEqual(sorted(set(after) - set(before)),
                         [".qrz.lock", "qrz.outbox", "qrz.queue", "qrz.state", "qrz_auto.conf"])
        # the QSO in the log is the plain record, as any other: Wavelog's upload and Field Ops' export read the same
        self.assertNotIn(GEN, self.read("logs/" + DAY))
        self.assertEqual(self.read("logs/" + DAY).count("<eor>"), 5)

    def test_usage(self):
        r = subprocess.run([sys.executable, "-I", "-B", SCRIPT, "upload-all"], env=self.env(), capture_output=True,
                           text=True)
        self.assertEqual((r.returncode, r.stdout), (1, "error usage: x6100-qrz sync [retry]\n"))


if __name__ == "__main__":
    if not os.path.exists(TOOL):
        sys.exit("qrz_note_tool not built: make -C tools/qrz_auto")
    unittest.main()
