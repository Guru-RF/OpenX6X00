#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Run the installed helper's CLI with real SQLite, fresh processes, a private clock and a loopback WRL."""
import hashlib
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import runpy
import secrets
import signal
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import types
import unittest
import uuid

HERE = Path(__file__).resolve().parent
HELPER = HERE.parents[1] / "rootfs/usr/sbin/x6100-wrl"
NOW = 1800000000


def child():
    # The production helper has a fixed TLS origin. Replace only the connection factory in this process.
    folder, port, now, action, crash = sys.argv[2:]
    ns = runpy.run_path(str(HELPER))["main"].__globals__
    ns.update(FIELD=Path(folder) / "field", SECRET=Path(folder) / "private/key",
              time=types.SimpleNamespace(time=lambda: int(now)))
    class Loopback(http.client.HTTPConnection):
        def connect(self):
            if crash == "before-connect":
                os._exit(73)
            super().connect()
            if crash == "after-connect":
                os._exit(73)

        def request(self, *args, **kwargs):
            if crash == "after-mark":
                os._exit(73)
            return super().request(*args, **kwargs)
    ns["connection"] = lambda: Loopback("127.0.0.1", int(port), timeout=3)
    return ns["main"]([action])


def envelope(data=None, error=None):
    return {"data": data, "meta": None, "error": error}


def problem(code, **extra):
    return envelope(error=dict(code=code, message="Stand-in", **extra))


class Provider(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, code, obj, headers=None, content_type="application/json"):
        body = obj if isinstance(obj, bytes) else json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def authenticated(self):
        token = self.headers.get("Authorization", "").removeprefix("Bearer ")
        # Record only a digest. The stand-in never logs request headers.
        return hashlib.sha256(token.encode()).digest()

    def do_GET(self):
        lab = self.server.lab
        lab.reads.append(self.path)
        if self.authenticated() not in lab.allowed:
            return self.send(401, problem("INVALID_KEY"))
        if lab.read_reply:
            return self.send(*lab.read_reply)
        if self.path == "/v1/me":
            return self.send(200, envelope({"uid": lab.uid, "defaultLogbook": {
                "logbookId": lab.default, "resolution": "configured" if lab.default else "ambiguous"}}))
        if self.path == "/v1/logbooks?limit=100":
            return self.send(200, envelope(lab.books))
        for book in lab.books:
            if self.path == "/v1/logbooks/" + book["id"]:
                return self.send(200, envelope(book))
        return self.send(404, problem("NOT_FOUND"))

    def do_POST(self):
        lab = self.server.lab
        raw = self.rfile.read(int(self.headers["Content-Length"]))
        lab.posts.append((self.path, self.authenticated(), raw))
        if self.path != "/v1/contacts":
            return self.send(404, problem("NOT_FOUND"))
        body = json.loads(raw)
        if lab.reply == "lost":
            lab.accepted.append(body)
            return  # Connection closes without any reply.
        if lab.reply == "hang":
            lab.accepted.append(body)
            lab.started.set()
            lab.release.wait(10)
            return
        if lab.reply:
            return self.send(*lab.reply)
        lab.accepted.append(body)
        self.send(201, envelope({"id": lab.cid, "call": body["call"], "logbookId": body["logbookId"],
                                 "enrichment": "pending"}))


class Worker(unittest.TestCase):
    def setUp(self):
        self.home = Path(self.enterContext(tempfile.TemporaryDirectory(prefix="wrl-worker-")))
        self.field = self.home / "field"
        (self.field / "logs").mkdir(parents=True)
        self.key = secrets.token_urlsafe(32)
        self.keys = [self.key]
        self.allowed = {hashlib.sha256(self.key.encode()).digest()}
        self.uid, self.book, self.cid = [str(uuid.uuid4()) for _ in range(3)]
        self.default = self.book
        self.books = [{"id": self.book, "name": "Practice log", "isLocked": False}]
        self.reads, self.posts, self.accepted = [], [], []
        self.reply = self.read_reply = None
        self.started, self.release = threading.Event(), threading.Event()
        self.http = ThreadingHTTPServer(("127.0.0.1", 0), Provider)
        self.http.lab = self
        thread = threading.Thread(target=lambda: self.http.serve_forever(0.01), daemon=True)
        thread.start()
        self.addCleanup(self.http.server_close)
        self.addCleanup(self.http.shutdown)
        self.addCleanup(self.release.set)
        self.port = self.http.server_port
        self.now = NOW

    def invoke(self, action, args=None, crash="", expected=0, port=None):
        cmd = [sys.executable, "-I", "-B", __file__, "--child", str(self.home),
               str(port or self.port), str(self.now), action, crash]
        job = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                               env=dict(os.environ, TZ="Pacific/Honolulu"))
        stdout, stderr = job.communicate(json.dumps(args or {}).encode(), timeout=12)
        for key in self.keys:
            self.assertFalse(key.encode() in stdout + stderr, "Credential in process output")
        self.assertEqual(stderr, b"")
        self.assertEqual(job.returncode, expected)
        return json.loads(stdout) if stdout else None

    def enable(self, **args):
        result = self.invoke("enable", dict(key=self.key, uid=self.uid, logbookId=self.book) | args)
        self.assertTrue(result["ok"])
        self.gen = (self.field / "wrl_auto.conf").read_text().split("gen=")[1].strip()

    def note(self, call="N0TEST", *, commit=True, gen=None, fields=None):
        tags = dict(qso_date="20261205", time_on="235959", call=call, band="20m", freq="14.074000",
                    mode="MFSK", submode="FT4", station_callsign="W0TEST", operator="W0TEST",
                    rst_sent="-05", rst_rcvd="-02", gridsquare="AA00", my_gridsquare="AA01",
                    name="Zoë", qth="Test", comment="Trial", my_pota_ref="US-0001", sig="WWFF",
                    sig_info="KFF-0001")
        tags.update(fields or {})
        adif = "".join(f"<{k}:{len(v.encode())}>{v}" for k, v in tags.items()) + "<eor>"
        nid = uuid.uuid4().hex
        line = {"v": 1, "id": nid, "gen": gen or self.gen, "log": "20261205.adi", "adif": adif}
        with (self.field / "wrl.outbox").open("a") as out:
            print(json.dumps(line), file=out)
            if commit:
                print(json.dumps({"commit": nid}), file=out)
        return line

    def state(self):
        return self.invoke("status")

    def only(self, kind):
        state = self.state()
        self.assertEqual(state["counts"][kind], 1)
        self.assertEqual(sum(state["counts"].values()), 1)
        return state

    def test_setup_unknown_default_locked_and_wrong_owner(self):
        self.default = None
        self.books[0]["isLocked"] = True
        found = self.invoke("discover", {"key": self.key})
        self.assertFalse(self.state()["enabled"])
        self.assertFalse(found["defaultLogbookId"])
        self.assertTrue(found["books"][0]["locked"])
        for uid, book in [(self.uid, None), (self.uid, self.book), (str(uuid.uuid4()), self.book),
                          (self.uid, str(uuid.uuid4()))]:
            self.assertFalse(self.invoke("enable", {"key": self.key, "uid": uid, "logbookId": book},
                                         expected=1)["ok"])
        self.books[0]["isLocked"] = False
        self.enable()
        self.assertTrue(self.state()["enabled"])
        self.assertEqual(self.posts, [])

    def test_exact_single_contact_and_confirmed_receipt(self):
        self.enable()
        self.note()
        spool = (self.field / "wrl.outbox").read_bytes()
        self.invoke("sync")
        self.assertEqual(len(self.accepted), 1)
        self.assertEqual(self.accepted[0], {
            "call":"N0TEST", "band":"20m", "freq":14.074, "logbookId":self.book, "programId":"OpenX6X00",
            "mode":"FT4", "timestamp":"2026-12-05T23:59:59Z", "stationCallsign":"W0TEST", "operator":"W0TEST",
            "rstSent":"-05", "rstRcvd":"-02", "gridsquare":"AA00", "myGridsquare":"AA01",
            "name":"Zoë", "qth":"Test", "notes":"Trial",
            "myActivities":[{"type":"POTA","ref":"US-0001"}], "theirActivities":[{"type":"WWFF","ref":"KFF-0001"}]})
        self.assertEqual(self.only("confirmed")["recent"][0]["contactId"], self.cid)
        # Replay an already committed spool. Its durable note identity suppresses another request.
        (self.field / "wrl.inbox").write_bytes(spool)
        self.invoke("sync")
        self.assertEqual(len(self.posts), 1)
        self.assertEqual(self.posts[0][:2], ("/v1/contacts", hashlib.sha256(self.key.encode()).digest()))

    def test_preconnect_crash_and_connect_before_mark(self):
        self.enable()
        self.note()
        for phase in ("before-connect", "after-connect"):
            self.invoke("sync", crash=phase, expected=73)
            self.only("pending")
            self.assertEqual(self.posts, [])
        self.invoke("sync")
        self.only("confirmed")
        self.assertEqual(len(self.posts), 1)

    def test_crash_after_durable_mark_before_request(self):
        self.enable()
        self.note()
        self.invoke("sync", crash="after-mark", expected=73)
        self.invoke("sync")
        self.only("unconfirmed")
        self.assertEqual(self.posts, [])

    def test_killed_after_provider_accepts(self):
        self.enable()
        self.note()
        self.reply = "hang"
        cmd = [sys.executable, "-I", "-B", __file__, "--child", str(self.home), str(self.port),
               str(self.now), "sync", ""]
        with subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE) as p:
            try:
                self.assertTrue(self.started.wait(6))
                self.assertFalse(self.invoke("disable", expected=1)["ok"])
                self.assertEqual(self.only("unconfirmed")["recent"][0]["logbookId"], self.book)
            finally:
                p.kill()
                self.assertEqual(p.communicate(timeout=3), (b"", b""))
                self.release.set()
        self.assertEqual(p.returncode, -signal.SIGKILL)
        self.invoke("sync")
        self.only("unconfirmed")
        self.assertEqual((len(self.accepted), len(self.posts)), (1, 1))

    def test_lost_reply(self):
        self.enable()
        self.note()
        self.reply = "lost"
        self.invoke("sync")
        self.now += 3 * 86400
        self.invoke("sync")
        self.only("unconfirmed")
        self.assertEqual((len(self.posts), len(self.accepted)), (1, 1))

    def test_offline_restart_and_bounded_backoff(self):
        self.enable()
        self.note()
        # A local bound socket with no listener is a deterministic ECONNREFUSED.
        with socket.socket() as down:
            down.bind(("127.0.0.1", 0))
            for delay in (60, 120, 240, 480, 960, 1920, 3600, 3600):
                self.invoke("sync", port=down.getsockname()[1])
                self.assertEqual(self.only("pending")["nextAttempt"], self.now + delay)
                self.now += delay - 1
                self.invoke("sync")
                self.assertEqual(len(self.posts), 0)
                self.now += 1
        self.invoke("sync")
        self.only("confirmed")
        self.assertEqual(len(self.posts), 1)

    def test_matching_duplicate_with_documented_existing_id(self):
        self.enable()
        self.note()
        self.reply = 409, problem("DUPLICATE_CONTACT", existingContactId=self.cid)
        self.invoke("sync")
        self.assertEqual(self.only("duplicate")["recent"][0]["contactId"], self.cid)
        self.invoke("sync")
        self.assertEqual(len(self.posts), 1)

    def test_other_conflicts_and_malformed_accepted_response(self):
        self.enable()
        for code, obj, *headers in (
            (409, problem("DUPLICATE_CONTACT", existingContactId=self.cid) | {"meta":{"page":1}}),
            (409, problem("DUPLICATE_CONTACT")), (409, problem("DUPLICATE_CONTACT", existingContactId=42)),
            (409, problem("DUPLICATE_CONTACT", id=self.cid)), (409, problem("ANY_OTHER", existingContactId=self.cid)),
            (200, problem("DUPLICATE_CONTACT", existingContactId=self.cid)),
            (201, envelope({"id":self.cid, "logbookId":str(uuid.uuid4()), "call":"N0TEST"})),
            (201, envelope({"id":self.cid, "logbookId":self.book, "call":"WRONG"})),
            (201, {}), (201, b"{"), (201, b" " * (128*1024+1)),
            (307, b"", {"Location": f"http://127.0.0.1:{self.port}/redirect"}),
            (500, problem("INTERNAL_ERROR")),
        ):
            self.enable()
            self.note()
            self.reply = (code, obj, *headers)
            before = len(self.posts)
            self.invoke("sync")
            self.assertEqual(self.state()["recent"][0]["state"], "unconfirmed", code)
            self.now += 86401
            self.invoke("sync")
            self.assertEqual(len(self.posts), before + 1)
        self.assertTrue(all(path == "/v1/contacts" for path, _, _ in self.posts))
        self.assertNotIn("/redirect", self.reads)

    def test_rejections_and_provider_holds(self):
        self.enable()
        for http_code, code in ((422, "VALIDATION_ERROR"), (422, "UNKNOWN_ACTIVITY_REFERENCE"),
                                (413, "BATCH_TOO_LARGE"), (400, "VALIDATION_ERROR")):
            self.note()
            self.reply = http_code, problem(code)
            self.invoke("sync")
            self.assertEqual(self.state()["recent"][0]["state"], "rejected")
        self.note()
        for http_code, code in ((401, "KEY_REVOKED"), (403, "MEMBERSHIP_REQUIRED"), (403, "INSUFFICIENT_SCOPE"),
                                (404, "NOT_FOUND"), (422, "LOGBOOK_REQUIRED"), (409, "CONFLICT")):
            self.enable()
            self.reply = http_code, problem(code)
            before = len(self.posts)
            self.invoke("sync")
            state = self.state()
            self.assertTrue(state["hold"])
            self.assertEqual(state["counts"]["pending"], 1)
            self.assertEqual(state["counts"]["duplicate"], 0)
            self.now += 86401
            self.invoke("sync")
            self.assertEqual(len(self.posts), before + 1)
        self.reply = None
        self.enable()
        self.invoke("sync")
        self.assertEqual(self.state()["counts"]["confirmed"], 1)

    def test_per_minute_and_daily_write_delay(self):
        self.enable()
        self.note()
        for delay in (17, 50400):
            self.reply = 429, problem("RATE_LIMITED"), {"Retry-After": str(delay)}
            self.invoke("sync")
            self.assertEqual(self.only("pending")["nextAttempt"], self.now + delay)
            self.enable()
            before = len(self.posts)
            self.now += delay - 1
            self.invoke("sync")
            self.assertEqual(len(self.posts), before)
            self.now += 1
        self.reply = None
        self.invoke("sync")
        self.only("confirmed")
        self.assertEqual(len(self.posts), 3)
        self.assertEqual(len(set(self.posts)), 1, "Retry changed method/path, original credential or canonical bytes")

    def test_malformed_rate_envelope_never_resends(self):
        self.enable()
        self.note()
        for index, body in enumerate((b"{}", problem("RATE_LIMITED") | {"meta":{"page":1}}), 1):
            self.reply = 429, body, {"Retry-After":"86400"}
            self.invoke("sync")
            st = self.state()
            self.assertTrue(st["hold"])
            self.assertEqual(st["counts"]["unconfirmed"], index)
            self.enable()
            self.now += 86401
            self.invoke("sync")
            self.assertEqual(len(self.posts), index)
            if index == 1:
                self.note()

    def test_oversized_and_missing_retry_after_need_operator(self):
        self.enable()
        self.note()
        for header in ("not-a-delay", "999999999", None):
            self.reply = 429, problem("RATE_LIMITED"), {} if header is None else {"Retry-After":header}
            self.invoke("sync")
            state = self.only("pending")
            self.assertTrue(state["hold"])
            self.assertGreater(state["nextAttempt"], self.now)
            before = len(self.posts)
            self.now = state["nextAttempt"] + 1
            self.invoke("sync")
            self.assertEqual(len(self.posts), before)
            self.enable()

    def test_unrepresentably_long_quota_never_shortened_by_settings(self):
        self.enable()
        self.note()
        self.reply = 429, problem("RATE_LIMITED"), {"Retry-After": "9" * 80}
        self.invoke("sync")
        self.assertTrue(self.only("pending")["hold"])
        self.enable()
        self.now += 366 * 86400
        self.invoke("sync")
        self.assertEqual(len(self.posts), 1)
        self.assertGreater(self.state()["nextAttempt"], self.now)

    def test_explicit_reenable_after_disable_retires_offline_queue(self):
        self.enable()
        self.note()
        with socket.socket() as down:
            down.bind(("127.0.0.1", 0))
            self.invoke("sync", port=down.getsockname()[1])
        self.only("pending")
        old_gen = self.gen
        self.invoke("disable")
        self.enable()
        self.assertNotEqual(self.gen, old_gen)
        self.now += 3600
        self.invoke("sync")
        self.assertEqual(self.posts, [])
        retired = self.only("retired")["recent"][0]
        self.assertEqual((retired["uid"], retired["logbookId"]), (self.uid, self.book))
        self.note(fields={"submode":"", "mode":"CW", "time_on":"0037"})
        self.invoke("sync")
        self.assertEqual(len(self.accepted), 1)
        self.assertEqual(self.accepted[0]["timestamp"], "2026-12-05T00:37:00Z")
        self.assertEqual(self.accepted[0]["mode"], "CW")

    def test_read_quota_independent(self):
        self.enable()
        self.read_reply = 429, problem("RATE_LIMITED"), {"Retry-After":"120"}
        self.assertFalse(self.invoke("discover", expected=1)["ok"])
        before = len(self.reads)
        self.now += 119
        self.assertFalse(self.invoke("discover", expected=1)["ok"])
        self.assertEqual(len(self.reads), before)
        self.note()
        self.invoke("sync")
        self.only("confirmed")
        self.read_reply = None
        self.now += 1
        self.assertTrue(self.invoke("discover")["ok"])

    def test_destination_change_and_replaced_credential(self):
        self.enable()
        for change in ("rotate-same-account", "logbook", "account"):
            old_uid, old_book, old_gen = self.uid, self.book, self.gen
            self.note()
            if change != "logbook":
                self.key = secrets.token_urlsafe(32)
                self.keys.append(self.key)
                self.allowed.add(hashlib.sha256(self.key.encode()).digest())
            if change == "account":
                self.uid = str(uuid.uuid4())
            if change != "rotate-same-account":
                self.book = str(uuid.uuid4())
                self.books = [{"id":self.book, "name":"Other book", "isLocked":False}]
            self.enable()
            self.assertNotEqual(self.gen, old_gen)
            self.invoke("sync")
            q = self.state()["recent"][0]
            self.assertEqual((q["state"], q["uid"], q["logbookId"]), ("retired", old_uid, old_book))
        self.assertEqual(self.posts, [])
        self.note()
        (self.home / "private/key").write_text(secrets.token_urlsafe(32) + "\n")
        self.invoke("sync")
        self.assertTrue(self.state()["hold"])
        self.assertEqual(self.posts, [])

    def test_reconciliation_on_disable_and_missing_receipt(self):
        self.enable()
        self.note(commit=False)
        self.invoke("sync")
        self.only("unconfirmed")
        self.assertEqual(self.posts, [])
        self.note()
        self.invoke("clear")
        self.invoke("sync")
        self.assertFalse(self.state()["keySet"])
        self.assertFalse((self.home / "private/key").exists())
        self.enable()
        self.invoke("sync")
        self.assertEqual(self.state()["counts"]["retired"], 1)
        self.assertEqual(self.posts, [])

    def test_no_backfill_no_cross_provider_even_with_existing_logs(self):
        self.assertFalse(self.state()["enabled"])
        paths = ["incoming_log.adi", "logs/20261205.adi", "ft_log.adi", "qrz.outbox", "qrz.queue",
                 "qrz_auto.conf", "wavelog.conf", "wavelog.queue", "qso_log.db"]
        before = {}
        for name in paths:
            p = self.field / name
            p.write_bytes(b"<call:6>N0TEST<eor>\n")
            before[name] = p.read_bytes()
        self.invoke("sync")
        self.enable()
        self.invoke("sync")
        self.assertEqual(self.posts, [])
        self.assertEqual({name:(self.field / name).read_bytes() for name in paths}, before)
        self.assertEqual(sum(self.state()["counts"].values()), 0)

    def test_invalid_mode_date_and_cb_never_leave(self):
        self.enable()
        for fields in ({"mode":"","submode":""}, {"time_on":"250100"}, {"qso_date":"20260231"},
                       {"station_callsign":"14AT123"}, {"freq":"NaN"}):
            self.note(fields=fields)
        self.invoke("sync")
        self.assertEqual(self.posts, [])
        self.assertEqual(self.state()["counts"]["rejected"], 5)

    def test_secret_boundaries_and_server_echo(self):
        self.books[0]["name"] = self.key
        found = self.invoke("discover", {"key": self.key})
        self.assertFalse(self.key in json.dumps(found))
        self.enable()
        self.note()
        self.reply = 403, envelope(error={"code":"INSUFFICIENT_SCOPE","message":self.key,"hint":self.key})
        self.invoke("sync")
        self.state()
        for file in self.home.rglob("*"):
            if file.is_file() and file != self.home / "private/key":
                self.assertFalse(self.key.encode() in file.read_bytes(), "Credential outside private key file")
        self.assertEqual((self.home / "private/key").stat().st_mode & 0o077, 0)

    def test_production_origin_and_tls(self):
        ns = runpy.run_path(str(HELPER))["main"].__globals__
        conn = ns["connection"]()
        self.assertIsInstance(conn, http.client.HTTPSConnection)
        self.assertEqual((conn.host, conn.port), ("api.worldradioleague.com",443))
        self.assertEqual(conn._context.verify_mode, ssl.CERT_REQUIRED)
        self.assertTrue(conn._context.check_hostname)
        self.assertGreater(conn.timeout, 0)
        self.assertLessEqual(conn.timeout, 30)
        conn.close()


if __name__ == "__main__":
    if sys.argv[1:2] == ["--child"]:
        sys.exit(child())
    unittest.main()
