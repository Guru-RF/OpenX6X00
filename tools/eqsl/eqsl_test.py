#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Exercise the radio helper on temporary SD card data. Replace HTTPS before loading any helper."""
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import secrets
import tempfile
import unittest
from unittest import mock

SCRIPT = Path(__file__).resolve().parents[2] / "rootfs/usr/sbin/x6100-eqsl"
OK = b"<HTML>Information: Received 200 bytes<BR>Result: 1 out of 1 records added<BR></HTML>"
DUPE = b"Warning: Y=2026 M=12 D=06 Bad record: Duplicate<BR>Result: 0 out of 1 records added"
AUTH = b"Error: No match on eQSL_User/eQSL_Pswd"


def qso(call="DL1ABC", me="ON6URE", when="121201", **extra):
    fields = dict(call=call, qso_date="20261206", time_on=when, mode="FT8", band="20m", station_callsign=me)
    fields.update(extra)
    return "".join(f"<{k.upper()}:{len(v.encode())}>{v}" for k, v in fields.items()) + "<EOR>\n"


class EqslTest(unittest.TestCase):
    def setUp(self):
        self.field = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.enterContext(mock.patch.dict(os.environ, X6100_FIELD_DIR=str(self.field)))
        self.https = self.enterContext(mock.patch("http.client.HTTPSConnection"))
        self.conn = self.https.return_value
        self.reply(OK)
        self.worker = self.load()
        self.password = secrets.token_hex(16) + "= &?"
        (self.field / "logs").mkdir()
        self.day = self.field / "logs/20261206.adi"
        self.day.write_text("Day log\n<EOH>\n" + qso())
        self.config()

    def load(self):
        loader = importlib.machinery.SourceFileLoader("eqsl", str(SCRIPT))
        mod = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
        loader.exec_module(mod)
        return mod

    def config(self, settings="", enabled=1):
        (self.field / "eqsl.conf").write_text(f"enabled={enabled}\nsince=1577836800\nusername=ON6URE\n"
                                             f"password={self.password}\n" + settings)

    def reply(self, body, status=200):
        self.conn.getresponse.return_value.status = status
        self.conn.getresponse.return_value.read.return_value = body

    def queue(self):
        return json.loads((self.field / "eqsl.queue").read_text())

    def tearDown(self):
        for path in self.field.rglob("*"):
            if path.is_file() and path.name != "eqsl.conf":
                self.assertNotIn(self.password.encode(), path.read_bytes(), path)

    def test_direct_multipart_and_single_nickname(self):
        self.config("nickname=My Qth\n")
        self.assertEqual(self.worker.sync(), "ok 1 eQSL: DL1ABC uploaded")
        self.assertEqual(self.https.call_args.args[0], "www.eqsl.cc")
        method, path, body, headers = self.conn.request.call_args.args
        self.assertEqual((method, path), ("POST", "/qslcard/ImportADIF.cfm"))
        self.assertTrue(headers["Content-Type"].startswith("multipart/form-data; boundary="))
        boundary = b"--" + headers["Content-Type"].split("=")[1].encode()
        _, user, password, file, end = body.split(boundary)
        self.assertEqual(end, b"--\r\n")
        self.assertIn(b'name="EQSL_USER"\r\n\r\nON6URE\r\n', user)
        self.assertIn(b'name="EQSL_PSWD"\r\n\r\n' + self.password.encode() + b"\r\n", password)
        self.assertIn(b'name="Filename"; filename="qso.adi"', file)
        self.assertIn(b"<EOH>\r\n<APP_EQSL_QTH_NICKNAME:6>My Qth<CALL:6>DL1ABC", file)
        self.assertEqual(file.lower().count(b"<eor>"), 1)
        self.assertNotIn(self.password.encode(), file)
        self.assertNotIn("NICKNAME", self.day.read_text())

    def test_duplicate_and_repeated_log(self):
        self.reply(DUPE)
        (self.field / "logs/activation.adi").write_text(qso())
        self.assertEqual(self.worker.sync(), "ok 1 eQSL: DL1ABC was already there")
        self.assertNotIn(b"NICKNAME", self.conn.request.call_args.args[2])
        self.assertEqual(self.queue(), [])
        self.day.write_text(qso(comment="corrected"))
        self.assertEqual(self.load().sync(), "ok")
        self.conn.request.assert_called_once()

    def test_offline_restart_edit_and_recovery(self):
        self.conn.request.side_effect = OSError(self.password)
        self.assertEqual(self.worker.sync(), "retry 1 eQSL: no connection, 1 QSO waiting")
        self.assertEqual(len(self.queue()), 1)
        pending = (self.field / "eqsl.queue").read_bytes()
        self.day.write_text(qso(name="Jürgen"))
        self.conn.request.side_effect = None
        self.assertEqual(self.load().sync(), "ok 1 eQSL: DL1ABC uploaded")
        self.assertIn("<NAME:7>Jürgen".encode(), self.conn.request.call_args.args[2])
        # Power lost after saving the acceptance, before removing the waiting copy.
        (self.field / "eqsl.queue").write_bytes(pending)
        self.assertEqual(self.load().sync(), "ok")
        self.assertEqual(self.queue(), [])
        self.assertEqual(self.conn.request.call_count, 2)

    def test_login_and_unrecognized_answers_wait(self):
        self.reply(AUTH + b" " + self.password.encode())
        self.assertEqual(self.worker.sync(), "error eQSL: username or password refused, 1 QSO waiting")
        for status, body in ((200, b"WiFi login"), (503, OK), (302, OK), (200, b"Result: 1 out of 2 records added")):
            self.reply(body, status)
            self.assertTrue(self.worker.sync().startswith("retry 1 eQSL:"))
            self.assertEqual(len(self.queue()), 1)
        self.reply(OK)
        self.assertEqual(self.worker.sync(), "ok 1 eQSL: DL1ABC uploaded")
        self.assertEqual(self.queue(), [])

    def test_station_selection_and_missing_mapping(self):
        self.day.write_text(qso(me="ON6URE/P") + qso() + qso(when="121202"))
        self.config("auto=1\nqth.ON6URE=hOMe\n")
        self.assertIn("no QTH nickname for ON6URE/P", self.worker.sync())
        self.assertEqual(self.conn.request.call_count, 2)
        self.assertIn(b"<APP_EQSL_QTH_NICKNAME:4>hOMe", self.conn.request.call_args.args[2])
        self.assertEqual(len(self.queue()), 1)
        self.config("auto=1\nqth.ON6URE=hOMe\nqth.ON6URE/P=Field Day\n")
        self.assertEqual(self.worker.sync(), "ok 1 eQSL: DL1ABC uploaded")
        self.assertIn(b"<APP_EQSL_QTH_NICKNAME:9>Field Day", self.conn.request.call_args.args[2])
        self.assertEqual(self.queue(), [])

    def test_login_refusal_stops_the_queue(self):
        self.day.write_text(qso() + qso(call="G4ABC", when="121202"))
        self.reply(AUTH + b" for date")
        self.assertIn("username or password refused, 2 QSOs waiting", self.worker.sync())
        self.conn.request.assert_called_once()

    def test_refused_nickname_waits_while_another_station_uploads(self):
        self.day.write_text(qso(me="ON6URE/P") + qso(call="G4ABC", when="121202"))
        self.config("auto=1\nqth.ON6URE=Home\nqth.ON6URE/P=Wrong\n")
        refused = b"Error: QTH nickname not valid for date"
        self.conn.getresponse.return_value.read.side_effect = [refused, OK, OK]
        self.assertIn("G4ABC uploaded", self.worker.sync())
        self.assertEqual([(q["call"], q["why"]) for q in self.queue()],
                         [("DL1ABC", "check QTH nickname and account dates")])
        self.config("auto=1\nqth.ON6URE=Home\nqth.ON6URE/P=Field Day\n")
        self.assertEqual(self.load().sync(), "ok 1 eQSL: DL1ABC uploaded")
        self.assertIn(b"Field Day", self.conn.request.call_args.args[2])
        self.assertEqual(self.queue(), [])

    def test_off_old_cb_modeless_and_deleted(self):
        self.config(enabled=0)
        self.assertEqual(self.worker.sync(), "off")
        self.config()
        self.day.write_text(qso(qso_date="20190101") + qso(call="26AT101") + qso(mode=""))
        self.assertEqual(self.worker.sync(), "ok")
        self.https.assert_not_called()
        self.day.write_text(qso())
        self.reply(b"offline")
        self.assertTrue(self.worker.sync().startswith("retry 1 "))
        self.day.unlink()
        self.assertEqual(self.worker.sync(), "ok")
        self.conn.request.assert_called_once()
        self.assertFalse(any(self.field.glob("wavelog*")))

    def test_disable_during_a_run(self):
        self.day.write_text(qso() + qso(call="G4ABC", when="121202"))
        self.conn.request.side_effect = lambda *args: self.config(enabled=0)
        self.assertIn("settings changed, 1 QSO waiting", self.worker.sync())
        self.assertEqual(self.queue()[0]["call"], "G4ABC")
        self.assertEqual(self.worker.sync(), "off")
        self.conn.request.assert_called_once()

    def test_refused_then_corrected(self):
        self.reply(b"Warning: Bad Mode: ???<BR>Result: 0 out of 1 records added")
        self.assertIn("refused DL1ABC", self.worker.sync())
        self.assertEqual(self.worker.sync(), "ok")
        self.day.write_text(qso(name="edited"))
        self.reply(OK)
        self.assertEqual(self.worker.sync(), "ok 1 eQSL: DL1ABC uploaded")
        self.assertEqual(self.conn.request.call_count, 2)

    def test_connection_cannot_log_a_contact(self):
        auth = dict(username="ON6URE", password=self.password)
        self.reply(b"Warning: Bad Callsign: <BR>Result: 0 out of 1 records added")
        self.assertTrue(self.worker.test(auth).startswith("ok "))
        body = self.conn.request.call_args.args[2].lower()
        self.assertIn(b"<eor>", body)
        self.assertNotIn(b"<call:", body)
        self.reply(AUTH)
        with self.assertRaisesRegex(self.worker.logs.Fail, "username or password refused"):
            self.worker.test(auth)
        self.reply(b"Error: Multiple accounts for date")
        with self.assertRaisesRegex(self.worker.logs.Fail, "check QTH nickname"):
            self.worker.test(auth)
        self.assertFalse((self.field / "eqsl.queue").exists())


if __name__ == "__main__":
    unittest.main()
