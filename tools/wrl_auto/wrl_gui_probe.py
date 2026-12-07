#!/usr/bin/env python3
"""The host GUI imports a synthetic ADIF and logs contacts through its normal phone logger.
A test wrapper supplies an HTTPConnection to the WRL helper inside an isolated loopback network.
Run: python3 -I -B tools/wrl_auto/wrl_gui_probe.py /path/to/private/host-build
Requires the dependencies of tools/screenshots/host_shots.py, ip and unshare.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import hashlib
import http.client
import http.server
import json
import os
from pathlib import Path
import runpy
import secrets
import shlex
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
import uuid

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
HELPER = ROOT / "rootfs/usr/sbin/x6100-wrl"
HOST_SHOTS = ROOT / "tools/screenshots/host_shots.py"
sys.path.insert(0, str(ROOT / "tools/qrz_auto"))
from qrz_gui_probe import Ws

PORT = 18065


def helper_main(secret_dir, args):
    entry = runpy.run_path(str(secret_dir / "candidate-helper"))["main"]
    entry.__globals__.update(connection=lambda: http.client.HTTPConnection("127.0.0.1", PORT, timeout=3),
                             SECRET=secret_dir / "key")
    return entry(args)


def standin(scratch, key):
    ids = json.loads((scratch / "ids").read_text())
    received = []

    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def reply(self, status, data):
            body = json.dumps({"data": data, "meta": None, "error": None}).encode()
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.headers.get("Authorization") != "Bearer " + key:
                return self.reply(401, None)
            if self.path == "/v1/me":
                return self.reply(200, {"uid": ids["uid"], "defaultLogbook": {
                    "logbookId": ids["logbookId"], "resolution": "configured"}})
            if self.path == "/v1/logbooks/" + ids["logbookId"]:
                return self.reply(200, {"id": ids["logbookId"], "name": "Probe", "isLocked": False})
            self.reply(404, None)

        def do_POST(self):
            if self.path != "/v1/contacts" or self.headers.get("Authorization") != "Bearer " + key:
                return self.reply(403, None)
            record = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            received.append(record)
            self.reply(201, {"id": str(uuid.uuid4()), "call": record["call"], "logbookId": record["logbookId"]})

    server = http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return received


def helper(scratch, action, data):
    return subprocess.run([sys.executable, "-I", "-B", __file__, "helper", str(scratch), action],
                          input=json.dumps(data).encode(), stdout=subprocess.DEVNULL).returncode


def prepare(field, scratch):
    # This runs inside a private net namespace. The key only crosses a loopback socket and stdin.
    subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
    os.environ["X6100_FIELD_DIR"] = str(field)
    key = secrets.token_hex(32)
    standin(scratch, key)
    ids = json.loads((scratch / "ids").read_text())
    assert helper(scratch, "enable", {**ids, "key": key}) == 0


def inside():
    field = Path(os.environ["X6100_FIELD_DIR"])
    scratch = Path("/tmp")
    checks = []
    failed_at = "initializing the stand-in"
    try:
        posted = standin(scratch, (scratch / "key").read_text().strip())
        # Wait until the GUI has really executed the boot import (the switch is already on).
        failed_at = "boot import"
        until = time.monotonic() + 40
        while not (field.parent / "incoming_log.adi.bak").exists() and time.monotonic() < until:
            time.sleep(.15)
        with sqlite3.connect(field.parent / "qso_log.db") as db:
            assert db.execute("SELECT COUNT(*) FROM qso_log WHERE remote_callsign='T3STII'").fetchone()[0] == 1
        checks.append("incoming_log.adi imported by the GUI into SQLite with WRL enabled")
        failed_at = "host remote session"
        ws = Ws(50002)
        ws.listen()
        ws.send("auth " + (scratch / "session").read_text())
        assert ws.wait("role operate")
        ws.send("panel 1")

        failed_at = "day-log write or background POST"
        ws.send("log T3STCC|59|57|Sample")
        assert ws.wait("logged ") == "logged ok"
        found = False
        for _ in range(150):
            with sqlite3.connect(field / "wrl-private/queue.sqlite") as db:
                rows = db.execute("SELECT call,state FROM contacts").fetchall()
            if rows == [("T3STCC", "confirmed")]:
                found = True
                break
            time.sleep(.1)
        assert found
        assert [p["call"] for p in posted] == ["T3STCC"]
        assert posted[0]["logbookId"] == json.loads((scratch / "ids").read_text())["logbookId"]
        assert posted[0]["stationCallsign"] == "T3STBB" and posted[0]["rstRcvd"] == "57"
        checks.append("phone log -> day log -> durable intent and receipt -> background POST -> confirmed row")
        failed_at = "disable and save"
        assert helper(scratch, "disable", {}) == 0
        ws.send("log T3STDD|57|59")
        assert ws.wait("logged ") == "logged ok"
        time.sleep(1)
        logs = b"".join(p.read_bytes() for p in (field / "logs").glob("*.adi"))
        assert all(call in logs for call in (b"T3STHH", b"T3STCC", b"T3STDD"))
        assert b"T3STII" not in logs and not (field / "wrl.outbox").exists()
        with sqlite3.connect(field / "wrl-private/queue.sqlite") as db:
            assert db.execute("SELECT call,state FROM contacts").fetchall() == [("T3STCC", "confirmed")]
        assert [p["call"] for p in posted] == ["T3STCC"]
        assert not list(field.glob("qrz*")) and not list(field.glob("wavelog*"))
        checks.append("historical ADIF, startup import and QSO logged after disable produced zero POSTs")
        checks.append("QRZ and Wavelog stayed unconfigured and created no queue or settings")
        failed_at = ""
    finally:
        # Only these fixed labels leave the sandbox. Never retain device data, headers or logs.
        Path("/tmp/result.json").write_text(json.dumps({"checks": checks, "failed": failed_at}))


def main(build):
    cache = (build / "CMakeCache.txt").read_text().splitlines()
    data_dir = next(line.split("=", 1)[1] for line in cache if line.startswith("HOST_DATA_DIR:"))
    with tempfile.TemporaryDirectory() as work:
        base = Path(work)
        field = base / "card/field"
        (field / "logs").mkdir(parents=True)
        scratch = base / "tmp"
        scratch.mkdir(parents=True, mode=0o700)
        shutil.copyfile(HELPER, scratch / "candidate-helper")
        ids = {"uid": str(uuid.uuid4()), "logbookId": str(uuid.uuid4())}
        (scratch / "ids").write_text(json.dumps(ids))
        token = secrets.token_hex(16)
        (scratch / "session").write_text(token)
        (field.parent / "remote_sessions.conf").write_text(hashlib.sha256(token.encode()).hexdigest() +
                                                          "\tWRL probe\t1\t0\t0\t0\t-\t0\t-\n")
        adif = ("Synthetic\n<eoh>\n<CALL:6>T3STII <QSO_DATE:8>20260805 <TIME_ON:6>112233 "
                "<FREQ:6>14.074 <BAND:3>20m <MODE:3>FT8 <STATION_CALLSIGN:6>T3STBB <eor>\n")
        (field.parent / "incoming_log.adi").write_text(adif)
        (field / "logs/20260804.adi").write_text(adif.replace("T3STII", "T3STHH"))
        script = str(Path(__file__).resolve())
        subprocess.run(["unshare", "-rn", sys.executable, "-I", "-B", script, "prepare", str(field), str(scratch)],
                       check=True)
        wrapper = base / "tmp/x6100-wrl"
        wrapper.write_text("#!/bin/sh\nexec " + shlex.join([sys.executable, "-I", "-B", script, "helper",
                                                           "/tmp"]) + ' "$@"\n')
        wrapper.chmod(0o700)
        env = dict(os.environ, X6100_FIELD_DIR=data_dir + "/field", PATH="/tmp:" + os.environ["PATH"])
        proc = subprocess.run([sys.executable, str(HOST_SHOTS), str(build), "sleep 30", str(base / "out"), "--keep",
                               "--data", str(field.parent), "--tmp", str(scratch), "--set", "callsign=T3STBB",
                               "--serve", shlex.join([sys.executable, "-I", "-B", script, "inside"])],
                              env=env, capture_output=True, text=True)
        run = next((Path(s.removeprefix("run folder: ")) for s in proc.stdout.splitlines()
                    if s.startswith("run folder: ")), None)
        if not run:
            raise RuntimeError("Host GUI sandbox did not start.")
        try:
            if proc.returncode:
                raise RuntimeError("Host GUI sandbox failed.")
            result = json.loads((run / "tmp/result.json").read_text())
            for check in result["checks"]:
                print("OK", check)
            if result["failed"]:
                raise RuntimeError("Failed at " + result["failed"])
        finally:
            shutil.rmtree(run)


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "helper":
        sys.exit(helper_main(Path(sys.argv[2]), sys.argv[3:]))
    elif len(sys.argv) == 4 and sys.argv[1] == "prepare":
        prepare(Path(sys.argv[2]), Path(sys.argv[3]))
    elif sys.argv[1:] == ["inside"]:
        inside()
    elif len(sys.argv) == 2:
        main(Path(sys.argv[1]).resolve())
    else:
        sys.exit(__doc__)
