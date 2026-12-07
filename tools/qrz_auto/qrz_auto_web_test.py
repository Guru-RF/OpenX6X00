#!/usr/bin/env python3
"""The Field Ops page's switch for the QRZ Logbook automatic upload (#64): webserver apps.py through bottle's WSGI app.

    BOTTLE=<a folder with bottle.py> python3 -I -B tools/qrz_auto/qrz_auto_web_test.py [-v]

/mnt/field is a new folder and the keys are made up. Shown: off on a card that never had it; not switched on without
a profile that has its callsign and key; each switch on has a new gen (so QSOs that waited are not sent later) and a
second "on" changes nothing; clearing the last usable profile switches it off; qrz.conf, where the keys are, is
written as before and no answer holds a key.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import io
import json
import os
import secrets
import shutil
import sys
import tempfile
import types
import unittest
from wsgiref.util import setup_testing_defaults

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.join(HERE, "..", "..")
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
from x6100_webserver import apps, settings  # noqa: E402

# Made up at each run, in the shape of a Logbook API key: no key, real or not, is written in this file
KEY_A, KEY_B = ("-".join(secrets.token_hex(2).upper() for _ in range(4)) for _ in range(2))


class Web(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="qrz-auto-web-")
        self.saved = settings.FIELD_DIR
        settings.FIELD_DIR = os.path.join(self.root, "field")
        os.makedirs(settings.FIELD_DIR)

    def tearDown(self):
        settings.FIELD_DIR = self.saved
        shutil.rmtree(self.root)

    def req(self, method, path, body=None):
        data = b"" if body is None else json.dumps(body).encode()
        env = {"REQUEST_METHOD": method, "PATH_INFO": path, "HTTP_HOST": "192.168.1.10",
               "CONTENT_TYPE": "application/json", "CONTENT_LENGTH": str(len(data)), "wsgi.input": io.BytesIO(data)}
        setup_testing_defaults(env)
        got = {}
        out = apps.app(env, lambda status, hdrs, exc=None: got.update(status=int(status.split()[0])))
        data = b"".join(out)
        for key in (KEY_A, KEY_B):
            self.assertNotIn(key.encode(), data)
        return got["status"], json.loads(data)

    def conf(self, name="qrz_auto.conf"):
        try:
            with open(os.path.join(settings.FIELD_DIR, name)) as f:
                return f.read()
        except OSError:
            return None

    def auto(self):
        st, data = self.req("GET", "/api/field")
        self.assertEqual(st, 200)
        return data["qrz"]["auto"]

    def profiles(self, *pairs):
        st, _ = self.req("POST", "/api/field/qrz", {"active": 1, "profiles": [{"call": c, "key": k} for c, k in pairs]})
        self.assertEqual(st, 200)

    def test_switch(self):
        blank = {"enabled": False, "ready": False, "queue": 0, "unconfirmed": [], "failed": False,
                 "last": {"result": "", "time": ""}}
        self.assertEqual(self.auto(), blank)
        self.assertEqual(self.conf(), None)
        # no profile, or a key with no callsign: not switched on
        st, data = self.req("POST", "/api/field/qrz-auto", {"enabled": True})
        self.assertEqual((st, data["msg"]), (400, "Save a profile with its callsign and its key first"))
        self.profiles(("", KEY_A))
        self.assertEqual(self.req("POST", "/api/field/qrz-auto", {"enabled": True})[0], 400)
        self.assertEqual(self.req("POST", "/api/field/qrz-auto", {"enabled": "1"})[0], 400)
        self.assertEqual(self.req("POST", "/api/field/qrz-auto", {})[0], 400)
        self.assertEqual(self.conf(), None)
        # the profiles are saved as before: nothing of the switch in the file with the keys
        self.profiles(("ON6URE", ""), ("ON6URE/P", KEY_B))
        self.assertEqual(self.conf("qrz.conf"), f"active=1\ncall1=ON6URE\nkey1={KEY_A}\ncall2=ON6URE/P\nkey2={KEY_B}\n")
        self.assertEqual(self.auto(), dict(blank, ready=True))
        # on: a gen; on again: the same gen
        st, data = self.req("POST", "/api/field/qrz-auto", {"enabled": True})
        self.assertEqual((st, data["qrz"]["auto"]["enabled"]), (200, True))
        first = self.conf()
        self.assertRegex(first, r"^enabled=1\ngen=[0-9a-f]{16}\n$")
        self.req("POST", "/api/field/qrz-auto", {"enabled": True})
        self.assertEqual(self.conf(), first)
        self.profiles(("ON6URE", ""), ("ON6URE/P", ""))      # a Save of the profiles leaves it on
        self.assertEqual(self.conf(), first)
        # off, and on again: another gen
        self.req("POST", "/api/field/qrz-auto", {"enabled": False})
        self.assertEqual(self.conf(), "enabled=0\n")
        self.assertFalse(self.auto()["enabled"])
        self.req("POST", "/api/field/qrz-auto", {"enabled": True})
        self.assertRegex(self.conf(), r"^enabled=1\ngen=[0-9a-f]{16}\n$")
        self.assertNotEqual(self.conf(), first)
        # the last profile with a callsign and a key cleared: off
        self.req("POST", "/api/field/qrz", {"remove": 1})
        self.assertTrue(self.auto()["enabled"])
        self.req("POST", "/api/field/qrz", {"remove": 2})
        self.assertEqual(self.conf(), "enabled=0\n")
        self.assertEqual(self.auto(), blank)

    def test_state(self):
        """What waits and the last run's line, with a key a server quoted taken out"""
        self.profiles(("ON6URE", KEY_A))
        self.req("POST", "/api/field/qrz-auto", {"enabled": True})
        d = settings.FIELD_DIR
        with open(d + "/qrz.queue", "w") as f:
            json.dump([{"id": "a"}, {"id": "b"}], f)
        with open(d + "/qrz.outbox", "w") as f:
            f.write('\n{"v":1}\n\n{"v":1}\n{"v":1}\n')
        with open(d + "/qrz.state", "w") as f:
            json.dump({"v": 2, "last": {"time": 1796560000, "result": f"error QRZ: key refused for ON6URE ({KEY_A})"}}, f)
        auto = self.auto()
        self.assertEqual((auto["queue"], auto["unconfirmed"], auto["failed"]), (5, [], False))
        self.assertEqual(auto["last"]["result"], "error QRZ: key refused for ON6URE ((hidden))")
        self.assertRegex(auto["last"]["time"], r"^2026-12-0[67] \d\d:\d\d$")
        for old in ({}, {"v": 1}, {"v": "2"}):   # the state of a helper before: its line could hold a server's text
            with open(d + "/qrz.state", "w") as f:
                json.dump(dict(old, last={"time": 1796560000, "result": "error QRZ: refused DL1ABC: a server's text"}), f)
            self.assertEqual(self.auto()["last"], {"result": "", "time": ""})
        for name, text in (("qrz.state", "[1]"), ("qrz.queue", '{"a": 1}'), ("qrz.state", "{"), ("qrz.queue", "")):
            with open(d + "/" + name, "w") as f:      # a broken file is not a broken page
                f.write(text)
            self.assertEqual(self.req("GET", "/api/field")[0], 200)


    def test_unconfirmed(self):
        """The QSOs sent with no answer back: listed for their owner, and cleared by them alone. Clearing sends
        nothing and touches no log"""
        d = settings.FIELD_DIR
        os.makedirs(d + "/logs")
        log = "x\n<eoh>\n<CALL:6>DL1ABC <QSO_DATE:8>20261206 <TIME_ON:6>122740 <BAND:3>20m <MODE:3>FT8 <eor>\n"
        with open(d + "/logs/20261206.adi", "w") as f:
            f.write(log)
        with open(d + "/qrz.unconfirmed.adi", "w") as f:
            f.write("OpenX6X00 QRZ upload: QSOs not uploaded\n<ADIF_VER:5>3.1.8 <PROGRAMID:9>OpenX6X00 <eoh>\n"
                    "# 2026-12-06 12:30:00Z sent once, not confirmed (no answer, TimeoutError): check the QRZ logbook\n"
                    "<CALL:6>DL1ABC <QSO_DATE:8>20261206 <TIME_ON:6>122740 <BAND:3>20m <FREQ:9>14.074000 <MODE:3>FT8 "
                    "<NAME:7>J\u00fcrgen <STATION_CALLSIGN:6>ON6URE <eor>\n"
                    "# 2026-12-06 12:31:00Z sent once, not confirmed (HTTP 502): check the QRZ logbook\n"
                    "<CALL:5>F4XYZ <QSO_DATE:8>20261206 <TIME_ON:6>122840 <BAND:3>40m <MODE:4>MFSK <SUBMODE:3>FT4 "
                    "<STATION_CALLSIGN:8>ON6URE/P <eor>\nhalf a record <CALL:6>DL9")
        self.assertEqual(self.auto()["unconfirmed"], [
            {"call": "DL1ABC", "date": "20261206", "time": "122740", "band": "20m", "mode": "FT8", "station": "ON6URE"},
            {"call": "F4XYZ", "date": "20261206", "time": "122840", "band": "40m", "mode": "FT4",
             "station": "ON6URE/P"}])
        self.assertEqual(self.req("POST", "/api/field/qrz-unconfirmed", {})[0], 400)
        self.assertEqual(self.req("POST", "/api/field/qrz-unconfirmed", {"clear": "yes"})[0], 400)
        self.assertTrue(os.path.exists(d + "/qrz.unconfirmed.adi"))
        st, data = self.req("POST", "/api/field/qrz-unconfirmed", {"clear": True})
        self.assertEqual((st, data["qrz"]["auto"]["unconfirmed"]), (200, []))
        self.assertFalse(os.path.exists(d + "/qrz.unconfirmed.adi"))
        self.assertEqual(self.req("POST", "/api/field/qrz-unconfirmed", {"clear": True})[0], 200)   # nothing to clear
        with open(d + "/logs/20261206.adi") as f:
            self.assertEqual(f.read(), log)
        self.assertEqual(sorted(os.listdir(d)), [".qrz.lock", "logs"])


if __name__ == "__main__":
    unittest.main()
