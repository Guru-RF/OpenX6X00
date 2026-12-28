#!/usr/bin/env python3
"""Exercise /api/station against the host GUI with no external GPS (adapted from martinoIU2IJW).

Start host/build.sh run, then run python3 tools/station_api/station_api_test.py with Bottle 0.12.
The test sends phone fixes and presses PTT on the host stub's keypad FIFO.
"""
import json
import os
import struct
import sys
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path
from wsgiref.simple_server import make_server, WSGIRequestHandler

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "webserver" / "src"))
try:
    import cgi  # noqa: F401
except ImportError:     # gone in Python 3.13; bottle 0.12, the radio's, imports it for forms only
    import types
    cgi = types.ModuleType("cgi")
    cgi.FieldStorage = object
    sys.modules["cgi"] = cgi

from x6100_webserver import apps, settings

DATA = Path(os.environ.get("HOST_BUILD_DIR", ROOT / "build-host")) / "data"
settings.DB_PATH = str(DATA / "params.db")
KEYPAD = DATA / "run" / "keypad"
if not KEYPAD.is_fifo():
    sys.exit("Start the host GUI with host/build.sh run first")


class QuietHandler(WSGIRequestHandler):
    def log_message(self, *args):
        pass


def phone_app(environ, start_response):
    # Present a LAN client to the app while keeping the test server on loopback.
    environ["REMOTE_ADDR"] = "192.168.1.23"
    return apps.app(environ, start_response)


srv = make_server("127.0.0.1", 0, phone_app, handler_class=QuietHandler)
threading.Thread(target=srv.serve_forever, daemon=True).start()
URL = "http://127.0.0.1:%d/api/station" % srv.server_port
bad = 0


def call(body=None, headers=None, raw=None):
    data = json.dumps(body).encode() if body is not None else raw
    req = urllib.request.Request(URL, data, {"Content-Type": "application/json", **(headers or {})})
    try:
        with urllib.request.urlopen(req, timeout=8) as f:
            return f.status, json.load(f)
    except urllib.error.HTTPError as e:
        try:
            return e.code, json.load(e)
        except ValueError:
            return e.code, {"msg": "(html)"}


def check(what, got, code, **want):
    global bad
    ok = got[0] == code and all(got[1].get(k) == v for k, v in want.items())
    bad += not ok
    print("ok  " if ok else "FAIL", what, "->", got[0], json.dumps(got[1]))


def identity():
    return {key: apps.read_param(key) for key in ("callsign", "qth")}


def band_plan():
    display = apps.display_call({"cmd": "disp_get"})
    return {key: display[key] for key in ("band_region_now", "band_region_auto", "band_region_how", "band_region_at")}


def ptt(fd, down):
    # host_panel.c sends BTN_TRIGGER_HAPPY4 followed by SYN_REPORT to this FIFO.
    event = struct.pack("llHHi", 0, 0, 1, 0x2c3, down)
    os.write(fd, event + bytes(len(event)))
    for _ in range(40):
        time.sleep(0.05)
        if call()[1].get("tx") == down:
            return
    raise RuntimeError("Host stub did not change transmit state")


saved = identity()
plan = band_plan()
check("read", call(), 200, status="OK", tx=0, **saved)
fix = {"lat": 45.4642, "lon": 9.19, "acc": 12}
check("phone position", call(fix), 200, qth_used="JN45ol", src="Phone", **saved)
check("read back", call(), 200, qth_used="JN45ol", src="Phone", **saved)
check("optional accuracy", call({"lat": 41.9028, "lon": 12.4964}), 200, qth_used="JN61fv", **saved)
check("southern, western", call({"lat": -33.45, "lon": -70.66, "acc": 1000}), 200, qth_used="FF46qn", **saved)
if band_plan() != plan:
    sys.exit("Phone position changed automatic band-plan selection")

check("remote callsign refused", call({"callsign": "IU1ABC"}), 400)
check("saved locator refused", call({"qth": "JN45"}), 400)
check("unchanged identity refused", call(saved), 400)
for what, body in {
    "portable": {"callsign": "IU1ABC/P"}, "empty callsign": {"callsign": ""}, "word": {"callsign": "HELLO"},
    "symbols": {"callsign": "IU1<b>"}, "too long": {"callsign": "IU1ABCDEFGHIJ"},
    "bad locator": {"qth": "ZZ99"}, "empty locator": {"qth": ""}, "lat only": {"lat": 45},
    "lat 91": {"lat": 91, "lon": 9}, "lon -181": {"lat": 45, "lon": -181},
    "coarse": dict(fix, acc=5000), "negative acc": dict(fix, acc=-1), "boolean acc": dict(fix, acc=True),
    "text lat": dict(fix, lat="45"), "both": dict(fix, qth="JN45"), "unknown key": {"freq": 1},
    "extra key": dict(fix, freq=1), "nothing": {}, "list": [1],
    "good callsign, bad position": {"callsign": "IK1XYZ", "lat": 95, "lon": 9},
    "good callsign, bad locator": {"callsign": "IK1XYZ", "qth": "ZZ99"},
    "callsign and position": dict(fix, callsign="iu1abc"),
}.items():
    check("refused: " + what, call(body), 400)
check("refused: NaN", call(raw=b'{"lat": NaN, "lon": 9}'), 400)
check("refused: duplicate", call(raw=b'{"lat": 91, "lat": 45, "lon": 9}'), 400)
check("refused: trailing data", call(raw=b'{"lat": 45, "lon": 9} {}'), 400)
check("refused: too large", call(raw=b'{"lat": 45, "lon": 9}' + b' ' * 1024), 413)
check("refused: no JSON", call(raw=b"hello"), 400)
check("refused: another web site", call({"callsign": "IK1XYZ"}, {"Origin": "https://evil.example"}), 403)
check("refused: cross-origin fix", call(fix, {"Origin": "https://evil.example"}), 403)

# The GUI must enforce the same limits even when the web checks are bypassed.
for body in ({"callsign": "IK1XYZ"}, dict(fix, qth="JN45"), dict(fix, callsign="IK1XYZ"),
             dict(fix, acc=1000.1), dict(fix, lat=95), dict(fix, freq=1)):
    reply = apps.display_call(dict(body, cmd="station_pos"))
    if not reply or reply.get("t") != "err":
        sys.exit(f"Socket accepted {body} or failed to reply: {reply}")
with apps.cfg_connect(3) as sock, sock.makefile("rb") as stream:
    sock.sendall(b'{"cmd":"station_pos","lat":45,"lon":9} {}\n')
    if json.loads(stream.readline())["t"] != "err":
        sys.exit("Socket accepted trailing data")
check("nothing changed by refusals", call(), 200, qth_used="FF46qn", src="Phone", **saved)

fd = os.open(KEYPAD, os.O_WRONLY | os.O_NONBLOCK)
try:
    ptt(fd, 1)
    check("read during TX", call(), 200, tx=1, **saved)
    check("refused during TX", call(fix), 409)
finally:
    ptt(fd, 0)
    os.close(fd)
check("fix unchanged after TX", call(), 200, tx=0, qth_used="FF46qn", src="Phone", **saved)
check("position after TX", call(fix), 200, qth_used="JN45ol", **saved)
if identity() != saved or band_plan() != plan:
    sys.exit("Saved identity or band plan changed")
print("FAILED: %d" % bad if bad else "all passed")
sys.exit(bool(bad))
