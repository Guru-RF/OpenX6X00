"""Run with python3 tools/apps_web/ft8_mobile_test.py (Bottle required).
Uses a temporary station and WSGI requests in memory, without a radio or listener.
SPDX-License-Identifier: LGPL-2.1-or-later
"""
import gzip
import io
import json
from pathlib import Path
import re
import sqlite3
import sys
import tempfile
import unittest
from unittest.mock import patch
from urllib.parse import urlencode
from wsgiref.util import setup_testing_defaults

import bottle

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "webserver/src"))
from x6100_webserver import apps, settings, config_pages  # noqa: E402


def request(path, method="GET", **headers):
    env = dict(PATH_INFO=path, REQUEST_METHOD=method, HTTP_HOST="127.0.0.1", **headers)
    setup_testing_defaults(env)
    reply = []

    def start(status, pairs, exc_info=None):
        reply.extend([int(status.split()[0]), dict(pairs)])

    result = apps.app(env, start)
    try:
        return (*reply, b"".join(result))
    finally:
        if hasattr(result, "close"):
            result.close()


def get(path, **headers):
    return request(path, **headers)


class Mobile(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        home = self.home = Path(tmp.name)
        (home / "logs").mkdir()
        db = home / "params.db"
        with sqlite3.connect(db) as con:
            con.execute("CREATE TABLE params (name TEXT PRIMARY KEY, val TEXT)")
            con.executemany("INSERT INTO params VALUES (?, ?)", [("callsign", "W1ABC/P"), ("qth", "FN31")])
        con.close()
        changes = patch.multiple(settings, DB_PATH=str(db), SMARTCW_PORT=0, FIELD_DIR=str(home),
                                 QSO_LOG_DB=str(home / "missing.db"))
        changes.start()
        self.addCleanup(changes.stop)
        bottle.TEMPLATES.clear()
        self.addCleanup(bottle.TEMPLATES.clear)

    def test_apps_menu(self):
        for path in ("/ft8", "/js8", "/ft8"):
            code, _, body = get(path)
            self.assertEqual(code, 200, path)
            html = body.decode()
            self.assertNotIn('href="/ft8-mobile"', html)
            for item in ("/ft8", "/js8"):
                self.assertEqual(html.count('href="' + item + '"'), 1)
                self.assertEqual('href="' + item + '" aria-current="page"' in html, item == path)
            self.assertEqual("startFt8Mobile(" in html, path == "/ft8")
            self.assertEqual("ft8_mobile.css" in html, path == "/ft8")

    def test_station(self):
        code, _, page = get("/ft8")
        self.assertEqual(code, 200)
        self.assertIn(b'startFt8Mobile("W1ABC/P", "FN31")', page)
        with patch.object(apps, "read_param", side_effect=lambda name: "W2XYZ" if name == "callsign" else "FN20"):
            _, _, fresh = get("/ft8")
        self.assertIn(b'startFt8Mobile("W2XYZ", "FN20")', fresh)
        self.assertNotIn(b"W1ABC/P", fresh)
        bad = '</script><img src=x onerror=alert(1)>'
        with patch.object(apps, "read_param", return_value=bad):
            code, _, html = get("/ft8")
        self.assertEqual(code, 200)
        self.assertNotIn(bad.encode(), html)
        self.assertIn(br"\u003c/script>", html)

    def test_assets(self):
        _, _, page = get("/ft8")
        paths = re.findall(rb'(?:src|href)="(/static/(?:js|css)/(?:ft8_[^"?]+|app_wall.js))', page)
        self.assertEqual(len(set(paths)), 5)
        self.assertIn(b"/static/js/ft8_control.js", paths)
        for name in (b"auto-control", b"b-stop", b"ft8-sound", b"field-next"):
            self.assertEqual(page.count(b'id="' + name + b'"'), 1)
        for path in paths:
            code, _, body = get(path.decode())
            self.assertEqual(code, 200)
            self.assertIn(b"SPDX-License-Identifier", body)
            if config_pages.gzip:
                code, headers, packed = get(path.decode(), HTTP_ACCEPT_ENCODING="gzip")
                self.assertEqual(code, 200)
                self.assertEqual(headers.get("Content-Encoding"), "gzip")
                self.assertEqual(gzip.decompress(packed), body)

    def test_pending_reply_layout(self):
        # Slots, countdown, message and tone must still share the first row
        # when Next appears. The three-column grid displaced the message.
        code, _, page = get("/ft8")
        self.assertEqual(code, 200)
        row = page.split(b'class="queue"', 1)[1].split(b'class="actions-ft"', 1)[0]
        for part in (b'id="slots"', b'class="tick"', b'id="queue-info"', b'id="field-next"', b'id="b-tone"'):
            self.assertEqual(row.count(part), 1, part)
        self.assertRegex(row, rb'<button[^>]+id="field-next"[^>]*\bhidden\b')
        code, _, css = get("/static/css/ft8_mobile.css")
        self.assertEqual(code, 200)
        narrow = re.search(rb"@media\s*\(max-width:\s*1180px\)\s*\{([^@]*#field-next[^@]*)", css)
        self.assertIsNotNone(narrow)
        self.assertRegex(narrow[1], rb"\.queue:has\(#field-next:not\(\[hidden\]\)\)\s*\{[^}]*flex-wrap:\s*wrap")
        rule = re.search(rb"\.queue\s+#field-next\s*\{([^}]+)\}", narrow[1])
        self.assertIsNotNone(rule)
        self.assertRegex(rule[1], rb"order:\s*1\b")
        self.assertRegex(rule[1], rb"flex:\s*0\s+0\s+100%")

    def test_logged_contact_without_qsl(self):
        path = self.home / "logs/20260605.adi"
        body = b"<EOH><CALL:5>W1ABC<QSO_DATE:8>20260605<TIME_ON:6>102825<BAND:3>40M<MODE:3>FT8<EOR>"
        path.write_bytes(body)
        code, _, data = get("/api/logs")
        self.assertEqual(code, 200)
        record, = json.loads(data)["qsos"]
        self.assertEqual((record["call"], record["qso_date"], record["time_on"]), ("W1ABC", "20260605", "102825"))
        self.assertEqual(path.read_bytes(), body)

    def test_daily_export_preserves_original_records(self):
        # A QSO in the day file and another in an activation. Keep the
        # byte count for a UTF-8 comment, even though it has four characters.
        first = b"<CALL:5>W1ABC<QSO_DATE:8>20261226<TIME_ON:6>000000<MODE:3>FT8<BAND:3>40M<COMMENT:5>caf\xc3\xa9"
        second = b"<CALL:5>W1ABC<QSO_DATE:8>20261226<TIME_ON:6>235959<MODE:3>FT8<BAND:3>20M"
        previous = first.replace(b"20261226", b"20261225")
        other = second.replace(b"<MODE:3>FT8", b"<MODE:4>MFSK<SUBMODE:3>FT4")
        files = {"20261226.adi": [first, other], "POTA-001.adi": [second, previous]}
        before = {}
        for name, records in files.items():
            path = self.home / "logs" / name
            before[path] = b"<EOH>\n" + b"".join(rec + b"<EOR>\n" for rec in records)
            path.write_bytes(before[path])
        code, _, data = get("/api/logs")
        self.assertEqual(code, 200)
        rows = json.loads(data)["qsos"]
        refs = [q["file"] + ":" + q["id"] for q in rows if q["qso_date"] == "20261226" and q["mode"] == "FT8"]
        self.assertEqual(len(refs), 2)
        body = urlencode({"sel": ",".join(refs), "fmt": "adi"}).encode()
        code, headers, raw = request("/logs/export", "POST", CONTENT_TYPE="application/x-www-form-urlencoded",
                                     CONTENT_LENGTH=str(len(body)), **{"wsgi.input": io.BytesIO(body)})
        self.assertEqual(code, 200)
        self.assertIn(".adi", headers["Content-Disposition"])
        self.assertCountEqual([r.strip() for r in apps.adif_split(raw)[1][:-1]], [first, second])
        for path, data in before.items():
            self.assertEqual(path.read_bytes(), data)


if __name__ == "__main__":
    unittest.main()
