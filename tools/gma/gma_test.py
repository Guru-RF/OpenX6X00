#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Run the real queue and helper on a temporary card. Replace HTTPS before loading either."""
import importlib.machinery
import importlib.util
import json
import os
from pathlib import Path
import secrets
import subprocess
import tempfile
import unittest
from unittest import mock

HERE = Path(__file__).resolve().parent
SCRIPT = HERE.parents[1] / "rootfs/usr/sbin/x6100-gma"
T = 1796559121
OK = {"CHECKLOG": "all fine", "EXIT_ERROR": "NONE", "ACTQSOINS": "1", "CHSQSOINS": "0"}


class GmaTest(unittest.TestCase):
    def setUp(self):
        self.card = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.enterContext(mock.patch.dict(os.environ, X6100_FIELD_DIR=str(self.card)))
        self.https = self.enterContext(mock.patch("http.client.HTTPSConnection"))
        self.conn = self.https.return_value
        self.response = self.conn.getresponse.return_value
        self.response.status = 200
        self.response.read.return_value = json.dumps(OK).encode()
        self.password = secrets.token_hex(16) + "= &?"
        (self.card / "gma.conf").write_text(f"username=ON6URE\npassword={self.password}\n")
        self.live = self.card / "run/gma.live"
        self.live.parent.mkdir()
        (self.card / "logs").mkdir()
        self.log = self.card / "logs/activation.adi"
        self.queue = self.card / "gma.queue"
        self.worker = self.load()

    def load(self):
        loader = importlib.machinery.SourceFileLoader("gma", str(SCRIPT))
        worker = importlib.util.module_from_spec(importlib.util.spec_from_loader(loader.name, loader))
        loader.exec_module(worker)
        worker.LIVE = self.live
        return worker

    def tearDown(self):
        for path in self.card.rglob("*"):
            if path.is_file() and path.name != "gma.conf":
                self.assertFalse(self.password.encode() in path.read_bytes(), str(path))

    def enable(self, since=T):
        self.live.write_text(f"enabled=1\nsince={since}\nlogc=9876\n")

    def log_qso(self, when=T):
        subprocess.run([HERE / "build/log_qso", self.log, str(when)], check=True)
        os.utime(self.log, (when, when))

    def test_on_and_once(self):
        self.enable()
        self.log_qso()
        self.assertEqual(self.worker.sync(), "ok 1 GMA: DL1ABC uploaded")
        self.assertEqual(self.https.call_args.args[0], "www.gma.rocks")
        method, path, body, headers = self.conn.request.call_args.args
        self.assertEqual((method, path, headers["Content-Type"]), ("POST", "/api/log/", "application/json"))
        payload = json.loads(body)
        self.assertTrue(payload.pop("PSWD") == self.password)
        self.assertEqual(payload, {"USER": "ON6URE", "DUMP": 0, "LIVE": 1, "LOGC": 9876, "QSO": [
            {"ACTION": "A", "ID": str(T), "DATE": "20261206", "UTC": "1212", "WKDCALL": "DL1ABC",
             "MYCALL": "ON6URE/P", "OPERATOR": "ON6URE/P", "MYLOC": "JO20AB", "MAINREF": "OL/US-001",
             "WKDREF": "DA/NI-001", "BAND": "20M", "MODE": "FT4", "RSTS": "-07", "RSTR": "+02"}]})
        (self.log.parent / "day.adi").write_text(self.log.read_text().replace("-07", "-05"))
        self.assertEqual(self.load().sync(), "ok")
        self.assertEqual(self.conn.request.call_count, 1)

    def test_offline_restart_and_replay(self):
        self.enable()
        self.log_qso()
        self.conn.request.side_effect = OSError(self.password)
        self.assertEqual(self.worker.sync(), "retry 1 GMA: no connection, 1 QSO waiting")
        pending = self.queue.read_bytes()
        self.assertEqual(len(json.loads(pending)), 1)
        self.conn.request.side_effect = None
        self.live.unlink()
        self.log_qso(T + 1)
        self.assertEqual(self.load().sync(), "off")
        self.assertEqual(self.conn.request.call_count, 1)
        self.enable(T + 2)
        self.log_qso(T + 2)
        self.assertTrue(self.load().sync().startswith("ok 2 "))
        sent = [json.loads(c.args[2])["QSO"][0]["ID"] for c in self.conn.request.call_args_list]
        self.assertEqual(sent, [str(T), str(T), str(T + 2)])
        self.assertEqual(json.loads(self.queue.read_text()), [])
        self.queue.write_bytes(pending)   # power loss after saving acceptance but before dequeue
        self.assertEqual(self.load().sync(), "ok")
        self.assertEqual(self.conn.request.call_count, 3)

    def test_login_refusal_stops_the_queue(self):
        self.enable()
        self.log_qso()
        self.log_qso(T + 1)
        self.response.status = 401
        self.assertIn("login refused, 2 QSOs waiting", self.worker.sync())
        self.conn.request.assert_called_once()

    def test_refused_qso_waits_while_next_uploads(self):
        self.enable()
        self.log_qso()
        self.log_qso(T + 1)
        self.response.read.side_effect = [json.dumps(reply).encode() for reply in
                                          (dict(OK, CHECKLOG="bad reference"), OK, OK)]
        self.assertIn("1 QSO waiting", self.worker.sync())
        self.assertEqual([q["t"] for q in json.loads(self.queue.read_text())], [T])
        self.assertEqual(self.load().sync(), "ok 1 GMA: DL1ABC uploaded")
        sent = [json.loads(c.args[2])["QSO"][0]["ID"] for c in self.conn.request.call_args_list]
        self.assertEqual(sent, [str(T), str(T + 1), str(T)])

    def test_off_and_missing_software_id(self):
        self.log_qso()
        self.assertEqual(self.worker.sync(), "off")
        self.live.write_text(f"enabled=1\nsince={T}\n")
        with self.assertRaises(self.worker.logs.Fail):
            self.worker.sync()
        self.enable(T + 1)
        self.assertEqual(self.worker.sync(), "ok")
        self.assertFalse(self.https.called)

    def test_switch_off_during_run(self):
        self.enable()
        self.log_qso()
        self.log_qso(T + 1)
        self.conn.request.side_effect = lambda *args: self.live.unlink()
        self.assertIn("settings changed", self.worker.sync())
        self.assertEqual(len(json.loads(self.queue.read_text())), 1)
        self.assertEqual(self.worker.sync(), "off")
        self.assertEqual(self.conn.request.call_count, 1)

    def test_chaser_and_unreferenced(self):
        self.enable()
        self.log_qso()
        chase = self.log.read_text().replace("<MY_SIG_INFO:9>OL/US-001", "")
        self.log.write_text(chase + chase.replace("<SIG_INFO:9>DA/NI-001", "").replace("DL1ABC", "G4TEST"))
        self.response.read.return_value = json.dumps(dict(OK, ACTQSOINS="0", CHSQSOINS="1")).encode()
        self.assertEqual(self.worker.sync(), "ok 1 GMA: DL1ABC uploaded")
        record = json.loads(self.conn.request.call_args.args[2])["QSO"][0]
        self.assertNotIn("MAINREF", record)
        self.assertEqual(record["WKDREF"], "DA/NI-001")
        self.assertEqual(self.conn.request.call_count, 1)
        self.assertEqual(json.loads(self.queue.read_text()), [])

    def test_unconfirmed_responses_never_echo_or_mark_sent(self):
        self.enable()
        self.log_qso()
        for status, reply in [(503, OK), (302, OK), (200, None), (200, dict(OK, EXIT_ERROR=self.password)),
                              (200, dict(OK, ACTQSOINS="0"))]:
            self.response.status = status
            self.response.read.return_value = json.dumps(reply).encode()
            result = self.worker.sync()
            self.assertFalse(self.password in result)
            self.assertTrue(result.startswith(("retry ", "error ")))
            self.assertEqual(len(json.loads(self.queue.read_text())), 1)


if __name__ == "__main__":
    unittest.main()
