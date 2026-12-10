#!/usr/bin/env python3
"""Exercise the WRL Field Ops routes, local access rules and write-only key entry.

BOTTLE=<directory containing bottle.py> python3 -I -B tools/wrl_auto/wrl_web_test.py
SPDX-License-Identifier: LGPL-2.1-or-later
"""
import io
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile
import threading
import types
import unittest
from unittest import mock
import uuid
from wsgiref.util import setup_testing_defaults

TOP = Path(__file__).resolve().parents[2]
sys.path[:0] = ([os.environ["BOTTLE"]] if os.getenv("BOTTLE") else []) + [str(TOP / "webserver/src")]
try:
    import cgi
except ImportError:  # Python 3.13+; Bottle 0.12 imports cgi for the form API
    sys.modules["cgi"] = types.SimpleNamespace(FieldStorage=object)

from x6100_webserver import apps, settings


class Web(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        self.data = self.root / "mnt"
        self.field = self.data / "field"
        self.field.mkdir(parents=True)
        self.key_path = self.root / "var/lib/wrl/key"
        self.key_path.parent.mkdir(parents=True)
        self.enterContext(mock.patch.multiple(settings, FIELD_DIR=str(self.field), WRL_KEY=str(self.key_path),
                                              FILEBROWSER_PATH=str(self.data), WIFI_DIR=str(self.root / "wifi"),
                                              ZELLO_DIR=str(self.root / "zello"), DMR_DIR=str(self.root / "dmr"),
                                              SVX_DIR=str(self.root / "svx")))
        self.enterContext(mock.patch.multiple(apps, WINLINK_PASSWORD=str(self.root / "winlink/pw"),
                                              WINLINK_PAT_CONFIG=str(self.root / "winlink/config.json"),
                                              RESOLV_CONF=str(self.root / "resolv.conf"),
                                              OWN_NAMES_CONF=str(self.root / "names.conf")))
        self.saved, self.typed = secrets.token_urlsafe(27), secrets.token_urlsafe(27)
        self.key_path.write_text(self.saved + "\n")
        self.uid, self.book = str(uuid.uuid4()), str(uuid.uuid4())
        self.commands = []

    def req(self, method, path, body=None, **headers):
        path, _, query = path.partition("?")
        data = body if isinstance(body, bytes) else json.dumps(body).encode() if body is not None else b""
        env = dict(REQUEST_METHOD=method, PATH_INFO=path, QUERY_STRING=query, HTTP_HOST="127.0.0.1",
                   REMOTE_ADDR="127.0.0.1", CONTENT_TYPE="application/json", CONTENT_LENGTH=str(len(data)))
        env.update(headers)
        env["wsgi.input"] = io.BytesIO(data)
        env["wsgi.errors"] = io.StringIO()
        setup_testing_defaults(env)
        got = {}
        out = apps.app(env, lambda st, hdr, exc=None: got.update(status=int(st.split()[0]), headers=dict(hdr)))
        try:
            result = b"".join(out)
        finally:
            if hasattr(out, "close"):
                out.close()
        for key in (self.saved, self.typed):
            self.assertFalse(key.encode() in result, "The WRL route returned a key")
            self.assertFalse(key in env["wsgi.errors"].getvalue(), "The WRL route logged a key")
        return got["status"], got["headers"], result

    def fake_command(self, command, **kwargs):
        self.assertEqual(len(command), 2)
        self.assertEqual(command[0], settings.WRL_CMD)
        self.assertTrue(command[1] in ("status", "discover", "enable", "disable", "clear"))
        self.assertFalse(any(k in str(command) or k in str(kwargs["env"]) for k in (self.saved, self.typed)))
        self.assertIs(kwargs["stderr"], subprocess.DEVNULL)
        self.assertEqual(kwargs["env"]["X6100_FIELD_DIR"], str(self.field))
        body = json.loads(kwargs["input"])
        self.commands.append((command[1], body))
        reply = {"ok": True}
        if command[1] == "discover":
            reply.update(uid=self.uid, books=[{"id": self.book, "name": "Field", "locked": False}],
                         defaultLogbookId="", more=False)
        elif command[1] == "status":
            reply.update(enabled=False, keySet=True, uid="", logbookId="", hold="", nextAttempt=0,
                         counts={}, recent=[], nextBefore=0)
        return subprocess.CompletedProcess(command, 0, json.dumps(reply).encode())

    def test_setup_and_paging(self):
        for name in ("qrz_auto.conf", "qrz.queue", "wavelog.conf", "wavelog.queue"):
            (self.field / name).write_bytes(os.urandom(16))
        original = {p.name: p.read_bytes() for p in self.field.iterdir()}
        with mock.patch.object(apps.subprocess, "run", self.fake_command):
            st, headers, result = self.req("POST", "/api/field/wrl/discover", {"key": self.typed})
            self.assertEqual(st, 200)
            self.assertIn("no-store", headers["Cache-Control"])
            self.assertEqual(json.loads(result)["defaultLogbookId"], "")
            self.assertTrue(self.commands[-1][1]["key"] == self.typed)
            self.assertEqual(self.req("POST", "/api/field/wrl/enable",
                                      {"uid": self.uid, "logbookId": self.book, "key": self.typed})[0], 200)
            self.assertEqual(self.req("GET", "/api/field/wrl?before=51")[0], 200)
            self.assertEqual(self.commands[-1], ("status", {"before": 51}))
            self.assertEqual(self.req("POST", "/api/field/wrl/disable", {})[0], 200)
            self.assertEqual(self.req("POST", "/api/field/wrl/clear", {})[0], 200)
        self.assertEqual([cmd for cmd, _ in self.commands], ["discover", "enable", "status", "disable", "clear"])
        self.assertTrue(original == {p.name: p.read_bytes() for p in self.field.iterdir()})

    def test_only_local_settings_and_bounded_input(self):
        with mock.patch.object(apps, "wrl_command") as runner:
            for body, headers, status in [
                ({"key": self.typed}, {"HTTP_SEC_FETCH_SITE": "cross-site"}, 403),
                ({"key": self.typed}, {"HTTP_ORIGIN": "http://127.0.0.1:8080"}, 403),
                ({"key": self.typed}, {"HTTP_TAILSCALE_FUNNEL_REQUEST": "1"}, 403),
                ({"key": self.typed}, {"CONTENT_TYPE": "text/plain"}, 400),
                ({"endpoint": "localhost"}, {}, 400), ([], {}, 400), (b"{", {}, 400),
                ({"key": ["wrong type"]}, {}, 400), ({"key": "x" * 2048}, {}, 413)
            ]:
                self.assertEqual(self.req("POST", "/api/field/wrl/discover", body, **headers)[0], status)
            for path, body in [("enable", {}), ("enable", {"logbookId": self.book}), ("clear", {"key": self.typed})]:
                self.assertEqual(self.req("POST", "/api/field/wrl/" + path, body)[0], 400)
            for query in ("before=-1", "before=9999999999999999999", "before=text"):
                self.assertEqual(self.req("GET", "/api/field/wrl?" + query)[0], 400)
            with mock.patch.object(apps, "tailscale_status", return_value={}):
                self.assertEqual(self.req("GET", "/api/field/wrl", HTTP_HOST="unknown.invalid")[0], 403)
            runner.assert_not_called()

    def test_helper_errors_and_key_redaction(self):
        for result, status in [
            (b"{}", 503), (b"?", 503), (b"x" * (256 * 1024 + 1), 503),
            (json.dumps({"ok": False, "error": "One unlocked logbook is required"}).encode(), 400),
            (json.dumps({"ok": False, "error": self.typed}).encode(), 503),
            (json.dumps({"ok": True, "books": [{"name": self.saved}]}).encode(), 503)
        ]:
            with mock.patch.object(apps.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, result)):
                self.assertEqual(self.req("POST", "/api/field/wrl/discover", {"key": self.typed})[0], status)
        self.assertTrue(apps.hide_secrets(self.saved) == apps.SECRET_HIDDEN)

    def test_private_files_and_backup(self):
        private = self.field / "wrl-private"
        private.mkdir()
        (private / "queue").write_text("private test data")
        self.assertEqual(self.req("GET", "/files/field/wrl-private/queue")[0], 403)
        # Even if the Files page is set up with a broader root, the private key directory is protected.
        with mock.patch.object(settings, "FILEBROWSER_PATH", str(self.root)):
            self.assertEqual(self.req("GET", "/files/var/lib/wrl/key")[0], 403)
        self.assertIsNone(apps.backup_member("var/lib/wrl/key"))
        self.assertFalse(any(Path(p) == self.key_path for _, p in apps.backup_files().values()))

    def test_setup_with_real_helper(self):
        test = self
        self.key_path.unlink()
        routes = []

        class Provider(BaseHTTPRequestHandler):
            def log_message(self, *_):
                pass

            def do_GET(self):
                routes.append(self.path)
                code = 200
                if self.headers.get("Authorization") != "Bearer " + test.typed:
                    code, data = 401, None
                elif self.path == "/v1/me":
                    data = {"uid": test.uid, "defaultLogbook": {"logbookId": None, "resolution": "ambiguous"}}
                elif self.path == "/v1/logbooks?limit=100":
                    data = [{"id": test.book, "isLocked": False, "name": "Field", "description": test.typed}]
                elif self.path == "/v1/logbooks/" + test.book:
                    data = {"id": test.book, "isLocked": False}
                else:
                    code, data = 404, None
                body = json.dumps({"data": data, "meta": {"echo": test.typed}, "error": None}).encode()
                self.send_response(code)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        server = self.enterContext(HTTPServer(("127.0.0.1", 0), Provider))
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(thread.join)
        self.addCleanup(server.shutdown)
        # Replace just the connection factory and device key path in a test-only process.
        # Production has no endpoint override. Every invocation is a fresh real helper process.
        wrapper = self.root / "test-helper"
        wrapper.write_text(f"""#!{sys.executable} -I
import http.client, runpy, sys
from pathlib import Path
main = runpy.run_path({str(TOP / 'rootfs/usr/sbin/x6100-wrl')!r})['main']
main.__globals__['SECRET'] = Path({str(self.key_path)!r})
main.__globals__['connection'] = lambda: http.client.HTTPConnection('127.0.0.1', {server.server_port}, timeout=2)
sys.exit(main(sys.argv[1:]))
""")
        wrapper.chmod(0o700)
        with mock.patch.object(settings, "WRL_CMD", str(wrapper)):
            self.assertFalse(json.loads(self.req("GET", "/api/field/wrl")[2])["enabled"])
            st, _, result = self.req("POST", "/api/field/wrl/discover", {"key": self.typed})
            self.assertEqual(st, 200)
            discovery = json.loads(result)
            self.assertEqual(discovery["defaultLogbookId"], "")
            self.assertEqual(discovery["books"], [{"id": self.book, "name": "Field", "locked": False}])
            self.assertFalse(self.key_path.exists())
            st, _, _ = self.req("POST", "/api/field/wrl/enable",
                                {"uid": discovery["uid"], "logbookId": self.book, "key": self.typed})
            self.assertEqual(st, 200)
            self.assertEqual(self.key_path.stat().st_mode & 0o777, 0o600)
            current = json.loads(self.req("GET", "/api/field/wrl")[2])
            self.assertTrue(current["enabled"] and current["keySet"])
            self.assertEqual((current["uid"], current["logbookId"]), (self.uid, self.book))
            self.assertEqual(self.req("POST", "/api/field/wrl/disable", {})[0], 200)
            self.assertFalse(json.loads(self.req("GET", "/api/field/wrl")[2])["enabled"])
            self.assertEqual(self.req("POST", "/api/field/wrl/clear", {})[0], 200)
            self.assertFalse(self.key_path.exists())
            self.assertFalse(json.loads(self.req("GET", "/api/field/wrl")[2])["keySet"])
        self.assertEqual(routes, ["/v1/me", "/v1/logbooks?limit=100", "/v1/me", "/v1/logbooks/" + self.book])


if __name__ == "__main__":
    unittest.main()
