#!/usr/bin/env python3
"""The Wavelog page's list of QSOs waiting and refused (#42).

    BOTTLE=<a folder with bottle.py> python3 -I -B tools/wavelog_queue/wavelog_queue_test.py [-v]

x6100-wavelog sync runs as it is on logs in a new folder, against a stand-in Wavelog on 127.0.0.1; then the list is
asked of the web server through bottle's WSGI app. Shown: a QSO with no server waits; a refused one is listed with
Wavelog's whole reason, without the key; corrected, it waits as "corrected" and leaves the list once taken; deleted or
its call corrected, it leaves too; no station profile is said; a state file of the version before, or a damaged one,
gives an empty list.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import http.server
import io
import json
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import types
import unittest
from wsgiref.util import setup_testing_defaults

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.join(HERE, "..", "..")
SCRIPT = os.path.join(TOP, "rootfs", "usr", "sbin", "x6100-wavelog")
sys.path[:0] = [p for p in (os.environ.get("BOTTLE"),) if p] + [os.path.join(TOP, "webserver", "src")]
sys.dont_write_bytecode = True
try:
    import cgi  # noqa: F401
except ImportError:     # gone in Python 3.13; bottle 0.12, the radio's, imports it, for forms only
    cgi = types.ModuleType("cgi")
    cgi.FieldStorage = object
    sys.modules["cgi"] = cgi
try:
    import bottle  # noqa: F401
except ImportError:
    sys.exit("bottle not found: give BOTTLE=<a folder with bottle.py>, to make or in the environment")
from x6100_webserver import apps, settings, uploads  # noqa: E402

KEY = "wl" + secrets.token_hex(7)   # made up at each run
TODAY = time.strftime("%Y%m%d", time.gmtime())   # a QSO sent is remembered a week
LONG = "The QSO has no valid gridsquare and Wavelog cannot take it before the operator has corrected it"


class Wavelog(http.server.BaseHTTPRequestHandler):
    refuse = {}   # call: reason

    def answer(self, code, body):
        data = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        self.answer(200, [{"station_id": "1", "station_profile_name": "Home", "station_callsign": "ON6URE",
                           "station_gridsquare": "JO20", "station_active": "1"}])

    def do_POST(self):
        adif = json.loads(self.rfile.read(int(self.headers["Content-Length"])))["string"]
        why = next((w for c, w in self.refuse.items() if f">{c}<" in adif and ">BAD<" in adif), None)
        if why is None:
            self.answer(201, {"status": "created", "messages": []})
        else:
            self.answer(400, {"status": "abort", "messages": [why]})

    def log_message(self, *args):
        pass


def qso(call, time_on, comment="BAD", me="ON6URE", date=TODAY):
    f = dict(call=call, qso_date=date, time_on=time_on, band="20m", mode="MFSK", submode="FT4",
             station_callsign=me, comment=comment)
    return "".join(f"<{k.upper()}:{len(v.encode())}>{v}" for k, v in f.items()) + "<EOR>\n"


class QueueTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="wavelog-queue-")
        self.addCleanup(shutil.rmtree, self.dir)
        self.saved = settings.FIELD_DIR
        settings.FIELD_DIR = self.dir
        self.addCleanup(setattr, settings, "FIELD_DIR", self.saved)
        os.makedirs(os.path.join(self.dir, "logs"))
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Wavelog)
        threading.Thread(target=self.server.serve_forever, args=(0.02,), daemon=True).start()
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)
        Wavelog.refuse = {"DL1ABC": f"{LONG}, key {KEY}", "G4ABC": "Bad band"}
        self.conf()

    def conf(self, station="1", port=None):
        self.write("wavelog.conf", f"enabled=1\nurl=http://127.0.0.1:{port or self.server.server_port}\nkey={KEY}\n"
                                   f"station_id={station}\nsince=1\n")

    def write(self, name, text):
        with open(os.path.join(self.dir, name), "w") as f:
            f.write(text)

    def log(self, *records, name="logs/2026-11-16.adi"):
        self.write(name, "OpenX6X00 log\n<EOH>\n" + "".join(records))

    def sync(self):
        env = {k: v for k, v in os.environ.items() if not k.lower().endswith("_proxy")}
        return subprocess.run([sys.executable, "-I", "-B", SCRIPT, "sync"], capture_output=True, text=True, timeout=30,
                              env=dict(env, X6100_FIELD_DIR=self.dir)).stdout.strip()

    def get(self, path="/api/wavelog/qsos"):
        env = {"REQUEST_METHOD": "GET", "PATH_INFO": path, "HTTP_HOST": "192.168.1.10", "wsgi.input": io.BytesIO()}
        setup_testing_defaults(env)
        got = {}
        data = b"".join(apps.app(env, lambda status, hdrs, exc=None: got.update(status=status)))
        self.assertTrue(got["status"].startswith("200"), got)
        self.assertNotIn(KEY.encode(), data)
        return json.loads(data)

    def listed(self):
        d = self.get()
        return [(q["call"], q["state"]) for q in d["waiting"] + d["refused"]]

    def test_waiting(self):
        self.assertEqual(self.get(), {"waiting": [], "refused": [], "failed": False})
        port = self.server.server_port
        self.server.shutdown()
        self.server.server_close()
        self.conf(port=port)
        self.log(qso("ON4ABC", "120000", "Jürgen"))
        self.assertTrue(self.sync().startswith("retry 1 "))
        self.assertEqual(self.get()["waiting"], [{"state": "waiting", "why": "", "was": "", "call": "ON4ABC",
                                                  "date": TODAY, "time": "120000", "band": "20m", "mode": "FT4",
                                                  "station": "ON6URE"}])

    def test_refused_then_corrected(self):
        self.log(qso("DL1ABC", "120000"), qso("ON4ABC", "120100"), qso("G4ABC", "120200"))
        line = self.sync()
        self.assertTrue(line.startswith("error Wavelog refused DL1ABC: "), line)
        self.assertLess(len(line), 110)   # the display's line stays short
        d = self.get()
        self.assertEqual([(q["call"], q["why"]) for q in d["refused"]],
                         [("G4ABC", "Bad band"), ("DL1ABC", f"{LONG}, key (hidden)")])
        self.assertEqual((d["waiting"], d["failed"]), ([], True))
        self.assertEqual((d["refused"][1]["mode"], d["refused"][1]["station"]), ("FT4", "ON6URE"))
        with open(os.path.join(self.dir, "wavelog.state")) as f:
            self.assertNotIn(KEY, f.read())
        self.assertEqual(self.sync(), "ok")   # not sent again as it stands, and still listed
        self.assertEqual(len(self.get()["refused"]), 2)
        # corrected on the Logs page with no server there: waiting, once in the list, with the old reason
        self.log(qso("DL1ABC", "120000", "fixed"), qso("ON4ABC", "120100"), qso("G4ABC", "120200"))
        self.conf(port=1)
        self.sync()
        d = self.get()
        self.assertEqual([(q["call"], q["state"], q["was"]) for q in d["waiting"]],
                         [("DL1ABC", "corrected", f"{LONG}, key (hidden)")])
        self.assertEqual([q["call"] for q in d["refused"]], ["G4ABC"])
        self.conf()
        self.assertTrue(self.sync().startswith("ok 1 "))
        self.assertEqual(self.listed(), [("G4ABC", "refused")])

    def test_uploads_page_after_a_week(self):
        """Refused, corrected and taken: the QSO uploads page must not say Refused once the week of "sent" is over"""
        def rows():
            return {parts[0]: state for parts, (state, _) in uploads.wavelog_rows().items()}

        old = time.strftime("%Y%m%d", time.gmtime(time.time() - 8 * 86400))
        self.log(qso("DL1ABC", "120000", date=old), qso("G4ABC", "120200", date=old))
        self.sync()
        self.assertEqual(rows(), {"DL1ABC": "Refused", "G4ABC": "Refused"})
        self.log(qso("DL1ABC", "120000", "fixed", date=old), qso("G4ABC", "120200", date=old))
        self.sync()
        self.sync()
        self.assertEqual(rows(), {"G4ABC": "Refused"})
        Wavelog.refuse = {"DL1ABC": "no", "G4ABC": "Bad band"}
        self.log(qso("DL1ABC", "120000", "BAD", date=old), qso("G4ABC", "120200", date=old))
        self.sync()   # changed once more, and refused again
        self.assertEqual(rows(), {"DL1ABC": "Refused", "G4ABC": "Refused"})
        self.write("wavelog.state", '{"taken": 3}')   # damaged
        self.assertEqual(rows(), {"DL1ABC": "Refused", "G4ABC": "Refused"})

    def test_edited_after_sent(self):
        self.log(qso("ON4ABC", "120000", "ok"))
        self.assertTrue(self.sync().startswith("ok 1 "))
        self.log(qso("ON4ABC", "120000", "edited"))
        self.conf(port=1)
        self.sync()
        self.assertEqual(self.listed(), [("ON4ABC", "edited")])

    def test_refused_a_week_ago(self):
        self.log(qso("DL1ABC", "120000", date="20261116"))
        self.sync()
        self.log(qso("DL1ABC", "120000", date="20261116"), qso("ON4ABC", "120100", "ok"))
        self.conf(port=1)
        self.sync()   # goes again as it stands: not said to be corrected
        self.assertEqual(self.listed(), [("DL1ABC", "again"), ("ON4ABC", "waiting")])

    def test_gone_from_the_log(self):
        self.log(qso("DL1ABC", "120000"), qso("G4ABC", "120200"))
        self.sync()
        self.log(qso("DL1ABX", "120000"), qso("G4ABC", "120200"))   # its call corrected
        self.sync()
        self.assertEqual(self.listed(), [("G4ABC", "refused")])
        os.remove(os.path.join(self.dir, "logs", "2026-11-16.adi"))
        self.sync()
        self.assertEqual(self.listed(), [])

    def test_in_two_logs(self):
        self.log(qso("DL1ABC", "120000"))
        self.log(qso("DL1ABC", "120000"), name="logs/activation.adi")
        self.sync()
        os.remove(os.path.join(self.dir, "logs", "activation.adi"))
        self.sync()
        self.assertEqual(self.listed(), [("DL1ABC", "refused")])

    def test_no_profile(self):
        self.conf("auto")
        self.log(qso("ON4ABC", "120000", "ok", me="ON6URE/P"), qso("ON5ABC", "120100", "ok"))
        self.sync()
        d = self.get()
        self.assertEqual([(q["call"], q["why"]) for q in d["waiting"]], [("ON4ABC", "no station profile for ON6URE/P")])
        self.conf("1")
        self.sync()
        self.assertEqual(self.listed(), [])

    def test_newest_kept(self):
        Wavelog.refuse = {f"DL{n}ABC": "no" for n in range(105)}
        self.log(*(qso(f"DL{n}ABC", f"12{n // 60:02d}{n % 60:02d}") for n in range(105)))
        self.sync()
        calls = [q["call"] for q in self.get()["refused"]]
        self.assertEqual((len(calls), calls[0], calls[-1]), (100, "DL104ABC", "DL5ABC"))

    def test_old_or_damaged_files(self):
        self.write("wavelog.state", json.dumps({"sent": {}, "revs": {}, "files": {}}))
        self.log(qso("DL1ABC", "120000"))
        self.sync()
        self.assertEqual(self.listed(), [("DL1ABC", "refused")])
        for text in ("", "[]", "{", '{"refused": []}', '{"refused": {"K": 1}}'):
            self.write("wavelog.state", text)
            self.write("wavelog.queue", '["x", 3]' if text else "{}")
            self.assertEqual(self.listed(), [], text)


if __name__ == "__main__":
    unittest.main(verbosity=2 if "-v" in sys.argv else 1, argv=sys.argv[:1])
