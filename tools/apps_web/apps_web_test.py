#!/usr/bin/env python3
"""Host test of the apps' pages of the web configurator (webserver/src/x6100_webserver/apps.py, views/wefax.html).
See the Makefile:

    BOTTLE=<a directory with bottle.py> python3 -I -B tools/apps_web/apps_web_test.py [-v]

1. WeFax: the page's stations are the app's (src/wefax_window.c stations[], read from the source), a channel's
   name as the app lists it (channel_name there), the channels named WEFAX after the stations as the app's Freq.
   list has them (none within 50 Hz of a station, none past INT32_MAX).
2. Through bottle's WSGI app (skipped without BOTTLE): each app's page, in the menu and on General, what it puts
   into its script as JavaScript that a name cannot break out of, and every file it loads from /static there.
3. Countries and flags: /api/dxcc reads cty.dat as src/dxcc.c does, and the pages' lookup (app_wall.js, run
   under node when there is one) says what dxcc_lookup says (build/dxcc_calls, the Makefile's) for every prefix and
   whole call of cty.dat and for the hard ones (/P, DL/..., <...>, /MM); flags.json and flags.png are src/flags.h's.
4. src/remote_server.c: a page's "watching" words ("wefax rows 1", "ft8 wf 1", "js8 wf 1") are taken before the
   app's own branch, which wants operate and control: after it, a viewer's "ft8 wf 1" was refused as an unknown
   command. "js8 send TEXT" is taken before the words are split (its text has spaces), a text message of 500
   characters fits TEXT_MAX, and the JS8 page's ring and lines are as the page reads them.
5. JS8 and WeFax call RadioSession.autoOpen once. auto_open.js tests the shared helper under Node with a simulated
   clock. FT8 waits for the operator to press Open, including when another app is already running.
Its files go in build/ (the Makefile empties it first).
"""
import io
import json
import os
import gzip
import re
import shutil
import sqlite3
import subprocess
import sys
import types
import unittest
from unittest.mock import patch
from wsgiref.util import setup_testing_defaults

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.join(HERE, "..", "..")
SRC = os.path.join(TOP, "src")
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
    from x6100_webserver import apps, config_pages, settings  # noqa: E402
except ImportError:
    bottle = apps = config_pages = settings = None

BUILD = os.path.join(HERE, "build")
APPS = ("ft8", "js8", "wefax")       # the Apps menu's pages
runs = 0


def fresh_dir():
    """A folder of its own for the next case, under build/"""
    global runs
    runs += 1
    path = os.path.join(BUILD, f"case-{os.getpid()}-{runs}")
    os.makedirs(path, exist_ok=True)
    return path


def source(name):
    with open(os.path.join(SRC, name), encoding="utf-8") as f:
        return f.read()


def c_stations():
    """stations[] of src/wefax_window.c as [(group, [(name, Hz, note)])]"""
    body = re.search(r"static const freq_list_item_t stations\[\] = \{(.*?)\n\};", source("wefax_window.c"), re.S)
    groups = []
    for line in body.group(1).splitlines():
        g = re.search(r'\{\.group = "([^"]+)"\}', line)
        s = re.search(r'\{\.freq_hz = (\d+), \.name = "([^"]+)"(?:, \.note = "([^"]*)")?\}', line)
        if g:
            groups.append((g.group(1), []))
        elif s:
            groups[-1][1].append((s.group(2), int(s.group(1)), s.group(3) or ""))
    return groups


def write_channels(path, channels):
    with open(path, "w") as f:
        json.dump({"version": 1, "channels": [dict({"mode": "USB", "agc": "SLOW", "pre": False, "att": False}, **c)
                                              for c in channels]}, f)


def wsgi_request(path, headers=None, data=None, method="POST"):
    """GET or JSON POST/PUT through Bottle's WSGI app: (status, body, headers)."""
    env = {"REQUEST_METHOD": "GET", "PATH_INFO": path, "HTTP_HOST": "127.0.0.1"}
    env.update(headers or {})
    if data is not None:
        payload = json.dumps(data).encode()
        env.update(REQUEST_METHOD=method, CONTENT_TYPE="application/json", CONTENT_LENGTH=str(len(payload)))
        env["wsgi.input"] = io.BytesIO(payload)
    setup_testing_defaults(env)
    got = {}

    def start(status, hdrs, exc=None):
        got["status"] = int(status.split()[0])
        got["headers"] = dict(hdrs)

    out = b"".join(apps.app(env, start))
    return got["status"], out, got["headers"]


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class KeysPage(unittest.TestCase):
    def test_assignments(self):
        calls = []

        def gui(cmd):
            calls.append(cmd)
            if cmd["cmd"] == "keys_get":
                return dict(t="keys", rows=[dict(name="main_f1", label="F1", section="main", val=17)])
            return dict(t="ok")

        with patch.object(config_pages, "display_call", gui):
            page = wsgi_request("/keys")[1]
            self.assertIn(b'href="/keys"', page)
            self.assertIn(b'id="reset-keys"', page)
            url = "/api/keys"
            self.assertEqual(json.loads(wsgi_request(url)[1])["rows"][0]["val"], 17)
            for bad in [{"name": "tap_fst", "val": True}, {"name": "tap_ab", "val": 256}, {"reset": 1},
                        {"reset": False}, {"reset": True, "name": "tap_fst"}, {"cmd": "keys_reset"}]:
                self.assertEqual(wsgi_request(url, data=bad)[0], 400)
            self.assertEqual(calls, [{"cmd": "keys_get"}])
            self.assertEqual(wsgi_request(url, data={"name": "tap_fst", "val": 17})[0], 200)
            self.assertEqual(calls[-1], {"cmd": "keys_set", "name": "tap_fst", "val": 17})
            self.assertEqual(wsgi_request(url, data={"reset": True})[0], 200)
            self.assertEqual(calls[-1], {"cmd": "keys_reset"})
        with patch.object(config_pages, "display_call", return_value=dict(t="err", err="Invalid key or action")):
            self.assertEqual(wsgi_request(url, data={"name": "tap_ptt", "val": 17})[0], 409)


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class NetworkPage(unittest.TestCase):
    def test_hotspot(self):
        calls = []

        def gui(cmd):
            calls.append(cmd)
            if cmd["cmd"] == "hotspot_get":
                return dict(t="hotspot", state="off", reason="")
            return dict(t="ok")

        self.addCleanup(setattr, apps, "display_call", apps.display_call)
        apps.display_call = gui
        self.assertIn(b'id="hotspot"', wsgi_request("/network")[1])
        url = "/api/network/hotspot"
        self.assertEqual(json.loads(wsgi_request(url)[1]), dict(state="off", reason=""))
        self.assertEqual(wsgi_request(url, {"HTTP_HOST": "other.invalid"}, {"on": True})[0], 403)
        for invalid in [None, 1, "false"]:
            self.assertEqual(wsgi_request(url, data={"on": invalid})[0], 400)
        self.assertEqual(calls, [{"cmd": "hotspot_get"}])
        for on in (True, False):
            self.assertEqual(wsgi_request(url, data={"on": on})[0], 200)
            self.assertEqual(calls[-1], {"cmd": "hotspot_set", "on": on})
        apps.display_call = lambda cmd: dict(t="err", err="AP unsupported")
        self.assertEqual(wsgi_request(url, data={"on": True})[0], 409)

    def test_wifi_profile(self):
        uuid = "11111111-2222-3333-4444-555555555555"
        profile = dict(uuid=uuid, name="Home", dhcp=True, active=True)
        calls = []

        def gui(cmd):
            calls.append(cmd)
            if cmd["cmd"] == "wifi_get":
                return dict(t="wifi", profiles=[profile])
            return dict(t="ok")

        self.addCleanup(setattr, apps, "display_call", apps.display_call)
        apps.display_call = gui
        page = wsgi_request("/network")[1]
        self.assertIn(b'id="wifi-mode"', page)
        self.assertIn(b'id="mode"', page)
        url = "/api/network/wifi"
        self.assertEqual(wsgi_request(url, {"HTTP_HOST": "other.invalid"})[0], 403)
        self.assertEqual(json.loads(wsgi_request(url)[1]), dict(profiles=[profile]))
        static = dict(uuid=uuid, dhcp=False, ip="192.168.3.22", mask="/24", gw="192.168.3.1", dns="1.1.1.1")
        self.assertEqual(wsgi_request(url, data=static)[0], 200)
        self.assertEqual(calls[-1], dict(static, cmd="wifi_set"))
        self.assertEqual(wsgi_request(url, data=dict(uuid=uuid, dhcp=True))[0], 200)
        self.assertEqual(calls[-1], dict(cmd="wifi_set", uuid=uuid, dhcp=True, ip="", mask="", gw="", dns=""))
        self.assertEqual(wsgi_request(url, data=dict(dhcp=True))[0], 400)
        self.assertEqual(wsgi_request(url, data=dict(static, mask="x" * 16))[0], 400)
        self.assertEqual(len(calls), 3)
        self.assertEqual(wsgi_request("/api/network", data=dict(dhcp=True))[0], 200)
        self.assertEqual(calls[-1]["cmd"], "eth_set")


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class MarkerPage(unittest.TestCase):
    def setUp(self):
        self.addCleanup(setattr, config_pages, "display_call", config_pages.display_call)
        config_pages.display_call = self.gui
        self.region = 1
        self.east = [14285000, "East", 1, 0]
        self.west = [14285000, "West", 2, 1]
        self.shared = [7090000, "Shared", 0, 2]
        self.rows = [self.east, self.west, self.shared]
        self.writes = 0

    def gui(self, cmd):
        if cmd["cmd"] == "calling_marks_get":
            return dict(t="calling_marks", plan="Region 1", region=1, enabled=True, custom_enabled=True,
                        rows=[dict(hz=14285000, label="14.285 SSB QRP")])
        if cmd["cmd"] == "markers_set":
            self.writes += 1
            if cmd["before"] != self.rows or cmd["region"] != self.region:
                return dict(t="err", err="Markers changed. Reload before saving")
            self.rows = cmd["rows"]
        else:
            self.assertEqual(cmd["cmd"], "markers_get")
        return dict(t="markers", region=self.region, rows=self.rows)

    def test_references_are_read_only(self):
        url = "/api/markers/calling"
        self.assertIn(b"14.285 SSB QRP", wsgi_request(url)[1])
        self.assertEqual(wsgi_request(url, data={}, method="PUT")[0], 405)
        backup = wsgi_request("/api/markers.csv")[1]
        self.assertIn(b"West", backup)
        self.assertNotIn(b"SSB QRP", backup)
        self.assertEqual(self.writes, 0)

    def test_regional_snapshot(self):
        url = "/api/markers"
        first = json.loads(wsgi_request(url)[1])
        self.assertEqual(first["rows"], [self.east, self.shared])
        self.assertEqual(first["hidden"], 1)
        change = dict(before=first["rows"], region=first["region"], rows=[])
        self.region = 2
        self.assertEqual(json.loads(wsgi_request(url)[1])["rows"], [self.west, self.shared])
        self.assertEqual(wsgi_request(url, data=change, method="PUT")[0], 409)
        self.region = 1
        self.assertEqual(wsgi_request(url, data=dict(change, rows=[self.west]), method="PUT")[0], 400)
        self.assertEqual(wsgi_request(url, data=change, method="PUT")[0], 200)
        self.assertEqual(self.rows, [self.west])
        self.assertEqual(wsgi_request(url, data=change, method="PUT")[0], 409)
        self.assertEqual(self.writes, 1)


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class WefaxStations(unittest.TestCase):
    def setUp(self):
        self.addCleanup(setattr, settings, "CHANNELS_FILE", settings.CHANNELS_FILE)
        settings.CHANNELS_FILE = os.path.join(fresh_dir(), "channels.json")

    def test_the_apps_list(self):
        theirs = c_stations()
        self.assertEqual(len(theirs), 8)                  # DWD, Northwood, Athens and NOAA's five
        self.assertEqual([(g, [tuple(s) for s in st]) for g, st in apps.WEFAX_STATIONS], theirs)
        self.assertIn("#define WEFAX_CENTER_HZ     %d " % apps.WEFAX_CENTER_HZ, source("wefax/decoder.h"))
        self.assertIn("#define SAME_STATION_HZ %d" % apps.WEFAX_SAME_HZ, source("wefax_window.c"))

    def test_channel_name(self):
        """channel_name in src/wefax_window.c: its separators skipped, '#' dropped, the whole name when nothing
        follows (so "WEFAX #" is not listed with an empty name)"""
        for name, shown in (("WEFAX DWD DDK3", "DWD DDK3"), ("WEFAX-Kyodo #1", "Kyodo 1"), ("wefax_:./ JMH", "JMH"),
                            ("WEFAX", "WEFAX"), ("WEFAX #", "WEFAX "), ("WEFAX##", "WEFAX"), ("WEFAXJMH", "JMH")):
            self.assertEqual(apps.wefax_channel_name(name), shown, name)

    def test_with_the_channels(self):
        self.assertEqual(apps.wefax_stations()[-1][0], "Honolulu (US)")      # no channels.json: the stations alone
        write_channels(settings.CHANNELS_FILE, [
            {"name": "WEFAX DWD DDK3", "frequency": 7880000 - 1500 + 30},    # the station itself, 30 Hz off
            {"name": "WEFAX Kyodo", "frequency": 12745500},
            {"name": "wefax JMH #2", "frequency": 7795000},
            {"name": "Club net", "frequency": 3650000},                      # not WEFAX
            {"name": "WEFAX far", "frequency": 0x7FFFFFFF - 1000},           # past INT32_MAX once centred
        ])
        groups = apps.wefax_stations()
        self.assertEqual(groups[-1], ["Channels", [["Kyodo", 12747000, ""], ["JMH 2", 7796500, ""]]])
        self.assertEqual(len(groups), 9)


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class ClusterActivity(unittest.TestCase):
    def setUp(self):
        directory = fresh_dir()
        self.addCleanup(setattr, settings, "CLUSTER_CONF", settings.CLUSTER_CONF)
        self.addCleanup(setattr, apps, "CLUSTER_ALERTS_SEEN", apps.CLUSTER_ALERTS_SEEN)
        settings.CLUSTER_CONF = os.path.join(directory, "cluster.conf")
        apps.CLUSTER_ALERTS_SEEN = os.path.join(directory, "seen")
        with open(settings.CLUSTER_CONF, "w") as f:
            f.write("host=127.0.0.1\nserver=Local|127.0.0.1|8000\nfilter_activity=POTA,SOTA,WWBOTA,HOTA\n"
                    "alert=TEST1||\nalert_beep=1\n")

    def test_controls(self):
        code, page, _ = wsgi_request("/cluster")
        self.assertEqual(code, 200)
        chips = re.search(rb'<div class="chips" id="activity">(.*?)</div>', page, re.S).group(1)
        names = ["POTA", "SOTA", "WWBOTA", "HOTA", "WWFF"]
        self.assertEqual(re.findall(r'type="checkbox" value="([A-Z]+)"', chips.decode()), names)
        code, body, _ = wsgi_request("/api/cluster")
        self.assertEqual(code, 200)
        state = json.loads(body)
        self.assertEqual(state["options"]["activity"], names)
        self.assertEqual(state["filters"]["activity"], names[:-1])

    def test_save_reload(self):
        for selected in (["SOTA", "WWFF"], ["WWFF"], []):
            filters = {"modes": ["CW"], "bands": [20], "activity": selected}
            code, _, _ = wsgi_request("/api/cluster/filters", data=filters)
            self.assertEqual(code, 200)
            code, body, _ = wsgi_request("/api/cluster")
            state = json.loads(body)
            self.assertEqual(code, 200)
            self.assertEqual(state["filters"]["activity"], selected)
            self.assertEqual(state["filters"]["bands"], [20])
            self.assertEqual(state["alerts"][0]["pattern"], "TEST1")
            self.assertTrue(state["beep"])
            with open(settings.CLUSTER_CONF) as f:
                saved = [line.strip() for line in f if line.startswith("filter_activity=")]
            self.assertEqual(saved, ["filter_activity=" + ",".join(selected)] if selected else [])


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class Readiness(unittest.TestCase):
    def setUp(self):
        d = fresh_dir()
        for module, name, value in [(settings, "FILEBROWSER_PATH", d), (apps, "WINLINK_CONF", d + "/conf"),
                                    (apps, "WINLINK_STATUS", d + "/status"), (apps, "WINLINK_RADIO", d + "/radio"),
                                    (apps, "display_call", lambda cmd: self.radio.copy() if cmd == {"cmd": "readiness_get"} else None)]:
            self.addCleanup(setattr, module, name, getattr(module, name))
            setattr(module, name, value)
        self.radio = dict(t="readiness", callsign="", grid="", clock="", mic="Hand", app="JS8", mode="USB-D",
                          train=True, refusal="")

    def read(self):
        code, body, _ = wsgi_request("/api/station/readiness")
        self.assertEqual(code, 200)
        return json.loads(body)

    def test_winlink_needs_live_modem_audio(self):
        self.assertIn("off", self.read()["winlink"])
        with open(apps.WINLINK_CONF, "w") as f:
            f.write("enabled=1\nmycall=ON6URE\nmodem=xara\n")
        with open(apps.WINLINK_STATUS, "w") as f:
            f.write("state=running\npat=running\nxara=running\nmodem=ready\nservice=running\n")
        self.assertIn("waiting for radio audio", self.read()["winlink"])
        with open(apps.WINLINK_RADIO, "w") as f:
            f.write("modem=connected\nsimplex=turn off split\n")
        wl = self.read()["winlink"]
        self.assertIn("XARA", wl)
        self.assertIn("ON6URE", wl)
        self.assertIn("JS8", wl)
        self.assertIn("audio connected", wl)
        self.assertIn("split", wl)
        self.assertNotIn("callsign", wl)  # Winlink has its own
        os.utime(apps.WINLINK_RADIO, (1, 1))
        self.assertIn("waiting for radio audio", self.read()["winlink"])
        with open(apps.WINLINK_CONF, "w") as f:
            f.write("enabled=1\nmodem=ardop\n")
        wl = self.read()["winlink"]
        self.assertIn("XARA", wl)
        self.assertIn("ARDOP", wl)

    def test_last_sync_and_card(self):
        self.radio.update(last_sync=1767225600, last_by="FT8", mode="CWR", train=False, app="")
        fs = types.SimpleNamespace(f_flag=os.ST_RDONLY, f_bavail=256, f_frsize=4096)
        with patch("os.statvfs", return_value=fs):
            s = self.read()
            self.assertIn("FT8", s["clock"])
            self.assertIn("2026-01-01 00:00 UTC", s["clock"])
            self.assertIn("read-only", s["storage"])
            self.assertIn("1.0 MB free", s["storage"])
            self.assertIn("logging", s["ft8"])
            self.assertIn("storage", s["winlink"])
            self.assertEqual(s["cw"], "CWR · Train off")
            fs.f_flag = fs.f_bavail = 0
            self.assertIn("full", self.read()["storage"])

    def test_unavailable(self):
        self.radio = {}
        self.assertEqual(wsgi_request("/api/station/readiness")[0], 503)
        self.assertNotIn('id="readiness"', bottle.template("remote", funnel=True, funnel_host=""))

    def test_station(self):
        s = self.read()
        self.assertIn("callsign", s["ft8"])
        self.assertIn("unknown accuracy", s["clock"])
        self.assertIn("sync", s["ft8"])
        self.assertIn("JS8", s["ft8"])
        self.assertIn("Train", s["cw"])
        self.assertIn("USB-D", s["cw"])
        self.assertEqual(s["mic"], "Hand")
        self.assertIn("writable", s["storage"])
        self.assertIn("free", s["storage"])

        self.radio.update(callsign="ON6URE", grid="JO20", clock="GPS", app="FT8", train=False)
        s = self.read()
        self.assertEqual(s["station"], "ON6URE · JO20")
        self.assertEqual(s["clock"], "GPS")
        self.assertNotIn("sync", s["ft8"])
        self.assertIn("FT8", s["cw"])
        self.radio.update(refusal="receive only")
        self.assertIn("receive only", self.read()["ft8"])


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class Pages(unittest.TestCase):
    def setUp(self):
        d = fresh_dir()
        for name in ("CHANNELS_FILE", "DB_PATH"):
            self.addCleanup(setattr, settings, name, getattr(settings, name))
        settings.CHANNELS_FILE = os.path.join(d, "channels.json")
        settings.DB_PATH = os.path.join(d, "params.db")

    def req(self, path, headers=None):
        return wsgi_request(path, headers)

    def test_wefax_page(self):
        write_channels(settings.CHANNELS_FILE, [{"name": "WEFAX </script><b>x", "frequency": 9000000}])
        code, page, _ = self.req("/wefax")
        self.assertEqual(code, 200)
        self.assertIn(b'<a href="/wefax"', page)                   # in the menu, under Apps
        self.assertIn(b"Apps", page)
        listed = re.search(rb"const STATIONS = (.*?);   /\*", page).group(1)
        self.assertNotIn(b"</", listed)                             # no way out of the script
        self.assertEqual(json.loads(listed), apps.wefax_stations())
        self.assertEqual(json.loads(listed)[-1], ["Channels", [["</script><b>x", 9001500, ""]]])
        self.assertIn(b'"wefax rows 1"', page)

    def test_ft8_and_js8_pages(self):
        con = sqlite3.connect(settings.DB_PATH)
        con.execute("CREATE TABLE params (name TEXT PRIMARY KEY, val TEXT)")
        con.executemany("INSERT INTO params VALUES (?, ?)", [("callsign", 'ON0X"</script>'), ("qth", "JO20sv")])
        con.commit()
        con.close()
        for name in ("ft8", "js8"):
            code, page, _ = self.req("/" + name)
            self.assertEqual(code, 200)
            self.assertIn(b'<a href="/%s"' % name.encode(), page)
            if name == "ft8":
                m = re.search(rb"startFt8Mobile\((.*?), (.*?)\);", page)
                self.assertIn(b'src="/static/js/ft8_mobile.js?', page)
                code, client, _ = self.req("/static/js/ft8_mobile.js")
                self.assertEqual(code, 200)
            else:
                m = re.search(rb"const MYCALL = (.*?)\.toUpperCase\(\), MYGRID = (.*?)\.toUpperCase\(\);", page)
                client = page
            self.assertIsNotNone(m, name)
            self.assertEqual((json.loads(m.group(1)), json.loads(m.group(2))), ('ON0X"</script>', "JO20sv"), name)
            self.assertNotIn(b"</", m.group(0))
            self.assertIn(b'"%s wf 1"' % name.encode(), client)

    def test_js8_page_room(self):
        """The box takes what the radio sends (TX_TEXT_MAX in js8_window.c), and no more; the chat's the room left
        after the call"""
        tx_max = int(re.search(r"#define TX_TEXT_MAX +(\d+)", source("js8_window.c")).group(1))
        code, page, _ = self.req("/js8")
        self.assertIn(b'id="msg" maxlength="%d"' % tx_max, page)
        self.assertIn(b"const MAXTX = %d;" % tx_max, page)
        self.assertEqual(apps.JS8_SAVED_MAX, tx_max)

    def test_js8_settings(self):
        path = os.path.join(fresh_dir(), "js8_texts.txt")
        self.addCleanup(setattr, settings, "JS8_TEXTS_FILE", settings.JS8_TEXTS_FILE)
        settings.JS8_TEXTS_FILE = path
        api = "/api/js8_texts"

        def save(**fields):
            return wsgi_request(api, data=fields, method="PUT")[0]

        page = self.req("/js8")[1]
        for field in ("groups", "info", "status"):
            self.assertIn(b'id="js8-%s"' % field.encode(), page)
        self.assertIn(api.encode(), page)
        self.assertEqual(json.loads(self.req(api)[1])["groups"], "@X6100")
        self.assertFalse(os.path.exists(path))
        keep = b"ALERTS=TEST\r\nSPOTNOTE=HELLO=THERE\n# other settings\n"
        with open(path, "wb") as f:
            f.write(b"GROUPS=net, @net,abc\nINFO=FIRST\nINFO=LAST\n" + keep)
        initial = json.loads(self.req(api)[1])
        self.assertEqual(initial["groups"], "@X6100 @NET @ABC")
        self.assertEqual(initial["info"], "LAST")
        self.assertEqual(save(groups="one,@TWO @ one", info="<MYCALL>", status="A=B"), 200)
        self.assertEqual(json.loads(self.req(api)[1]), dict(groups="@ONE @TWO", info="<MYCALL>", status="A=B", max=64))
        self.assertEqual(save(info="NEW", status=""), 200)  # old Macros client
        with open(path, "rb") as f:
            before = f.read()
        self.assertIn(keep, before)
        self.assertIn(b"GROUPS=@ONE @TWO\nX6100GROUP=1\n", before)
        for bad in (dict(info="a\nGROUPS=@Z"), dict(status="x" * 65), dict(groups="@\x00"), dict(groups=None),
                    dict(groups="a" * 95), dict(groups="a b c d e f g h i j k")):
            self.assertEqual(save(**bad), 400)
        with open(path, "rb") as f:
            self.assertEqual(f.read(), before)
        self.assertEqual(save(groups=""), 200)
        self.assertEqual(json.loads(self.req(api)[1]), dict(groups="", info="NEW", status="", max=64))

    def test_js8_inbox_download(self):
        self.addCleanup(setattr, settings, "FILEBROWSER_PATH", settings.FILEBROWSER_PATH)
        settings.FILEBROWSER_PATH = fresh_dir()
        path = os.path.join(settings.FILEBROWSER_PATH, "js8_inbox.txt")
        url = "/files/js8_inbox.txt"
        self.assertIn(url.encode(), self.req("/js8")[1])
        self.assertEqual(self.req(url)[0], 404)
        msg = b"1\t1000\tU\tW1ABC\t@NET\tW1ABC\tHELLO\n"
        with open(path, "wb") as f:
            f.write(msg)
        code, data, headers = self.req(url)
        self.assertEqual((code, data), (200, msg))
        self.assertIn("attachment", headers["Content-Disposition"])
        with open(path, "rb") as f:
            self.assertEqual(f.read(), msg)

    def test_js8_saved(self):
        """The radio's saved messages as its load_saved reads them: ten lines at most, in capitals, an empty line
        an empty slot, a line cut at TX_TEXT_MAX; none saved yet: its first slot's default"""
        self.addCleanup(setattr, settings, "JS8_SAVED_FILE", settings.JS8_SAVED_FILE)
        settings.JS8_SAVED_FILE = os.path.join(fresh_dir(), "js8_saved.txt")
        self.assertEqual(self.req("/api/js8_saved")[1], b'{"saved": [{"n": 1, "text": "TNX 73 GL"}]}')
        with open(settings.JS8_SAVED_FILE, "wb") as f:
            f.write(b"<call> tnx fer the qso 73\n\nqrz? de <mycall>\r\nwith\ra cr\n" + b"x" * 600 + b"\n"
                    + b"\n" * 5 + b"eleventh\n")
        code, body, _ = self.req("/api/js8_saved")
        saved = json.loads(body)["saved"]
        self.assertEqual([m["n"] for m in saved], [1, 3, 4, 5, 6])
        self.assertEqual(saved[0]["text"], "<CALL> TNX FER THE QSO 73")
        self.assertEqual(saved[1]["text"], "QRZ? DE <MYCALL>")
        self.assertEqual(saved[2]["text"], "WITH")                       # strcspn: up to the first \r
        self.assertEqual(saved[3]["text"], "X" * 500)                    # the first 507 bytes, cut at 500
        self.assertEqual(saved[4]["text"], "X" * 93)                     # the rest of the line: the next slot

    def test_general_has_the_tiles(self):
        code, page, _ = self.req("/")
        self.assertEqual(code, 200)
        for name in APPS:
            self.assertIn(b'class="tile" href="/%s"' % name.encode(), page)

    def test_static_files(self):
        """What the apps' pages load from /static is there, served (the map's land and the satellite picture,
        which app_wall.js asks for, too)"""
        for name in APPS:
            code, page, _ = self.req("/" + name)
            loads = set(re.findall(rb'(?:src|href)="/static/([^"?]+)', page)) | {b"img/world.svg", b"img/world_sat.jpg"}
            for f in loads:
                code, body, _ = self.req("/static/" + f.decode())
                self.assertEqual(code, 200, (name, f))
                self.assertTrue(body, (name, f))

    def test_satellite_picture(self):
        """Its cost on the radio's root file system stays small, and it goes out as it is: gzip would gain
        nothing on a JPEG (a script still goes gzipped)"""
        path = os.path.join(apps.PACKAGE_DIR, "static", "img", "world_sat.jpg")
        self.assertLess(os.path.getsize(path), 300_000)
        code, body, hdrs = self.req("/static/img/world_sat.jpg", {"HTTP_ACCEPT_ENCODING": "gzip, deflate"})
        self.assertEqual((code, body[:3], hdrs.get("Content-Encoding")), (200, b"\xff\xd8\xff", None))
        code, body, hdrs = self.req("/static/js/app_wall.js", {"HTTP_ACCEPT_ENCODING": "gzip"})
        self.assertEqual(hdrs.get("Content-Encoding"), "gzip" if config_pages.gzip else None)


CTY = os.path.join(TOP, "third-party", "cty", "cty.dat")
STATIC = os.path.join(TOP, "webserver", "src", "x6100_webserver", "static")


@unittest.skipIf(apps is None, "no bottle: give BOTTLE=<a folder with bottle.py>")
class Countries(unittest.TestCase):
    def test_short_names(self):
        """short_name in src/dxcc.c, those that change a name"""
        body = source("dxcc.c")
        body = body[body.index("static const char *short_name("):]
        pairs = re.findall(r'\{ "([^"]+)", +"([^"]+)" \}', body[:body.index("NULL, NULL")])
        self.assertEqual(apps.CTY_SHORT, {a: b for a, b in pairs if a != b})

    def test_flags(self):
        """flags.json is src/flags.h's list, flags.png has a 40 x 30 cell for each of its flags"""
        src = source("flags.h")
        iso = re.findall(r'"([a-z]{2})"', src[src.index("flag_iso"):src.index("flag_of")])
        of = {p: int(i) for p, i in re.findall(r'\{"([^"]+)", (\d+)\}', src[src.index("flag_of"):])}
        with open(os.path.join(STATIC, "img", "flags.json")) as f:
            got = json.load(f)
        self.assertEqual(got["of"], of)
        with open(os.path.join(STATIC, "img", "flags.png"), "rb") as f:
            head = f.read(24)
        n = got["n"]
        self.assertEqual((head[:8], int.from_bytes(head[16:20], "big"), int.from_bytes(head[20:24], "big")),
                         (b"\x89PNG\r\n\x1a\n", n * 40, (len(iso) + n - 1) // n * 30))

    def test_table(self):
        with open(CTY, encoding="latin-1") as f:
            t = apps.cty_table(f.read())
        e = t["e"][t["p"]["ON"]]
        self.assertEqual(e[:2], ["Belgium", "ON"])
        self.assertAlmostEqual(e[3], 4.0, delta=1)          # east positive
        # a primary prefix not among the entity's own prefixes is not one of its (1S: Spratly; CE9: Antarctica,
        # whose CE9 is another's): as on the radio
        for i in (t["e"].index(e) for e in t["e"] if e[0] in ("Spratly Islands", "Antarctica")):
            self.assertNotEqual(t["p"].get(t["e"][i][1]), i, t["e"][i])
        self.assertEqual(t["e"][t["p"]["DL"]][0], "Germany")

    def test_api(self):
        """The table whole, gzipped where the radio's Python has zlib and the browser takes it, plain otherwise"""
        self.addCleanup(setattr, apps, "CTY_PATHS", apps.CTY_PATHS)
        apps.CTY_PATHS = ("/nonexistent/cty.dat", CTY)
        with open(CTY, encoding="latin-1") as f:
            table = apps.cty_table(f.read())
        code, body, hdrs = wsgi_request("/api/dxcc")
        self.assertEqual((code, hdrs.get("Content-Encoding"), json.loads(body)), (200, None, table))
        code, body, hdrs = wsgi_request("/api/dxcc", {"HTTP_ACCEPT_ENCODING": "gzip, deflate"})
        if apps.gzip:
            self.assertEqual(hdrs.get("Content-Encoding"), "gzip")
            body = gzip.decompress(body)
        self.assertEqual(json.loads(body), table)
        apps.CTY_PATHS = ("/nonexistent/cty.dat",)
        self.assertEqual(wsgi_request("/api/dxcc")[0], 404)

    @unittest.skipUnless(shutil.which("node") and os.path.exists(os.path.join(BUILD, "dxcc_calls")),
                         "no node, or no build/dxcc_calls (make builds it)")
    def test_lookup_as_the_radio(self):
        with open(CTY, encoding="latin-1") as f:
            t = apps.cty_table(f.read())
        table = os.path.join(BUILD, "dxcc.json")
        with open(table, "w") as f:
            json.dump(t, f)
        # whole calls listed under two entities: the radio's binary search finds either
        counts = {}
        with open(CTY, encoding="latin-1") as f:
            for c in re.findall(r"=([^,;(\[<{~\s]+)", f.read()):
                counts[c] = counts.get(c, 0) + 1
        twice = {c for c, n in counts.items() if n > 1}
        calls = ["ON6URE", "EA8/ON6URE", "ON6URE/P", "ON6URE/QRP", "F/ON6URE/P", "W1AW/7", "W1AW/MM", "W1AW/AM",
                 "<...>", "<ON6URE>", "on6ure", "K", "4X/G4ABC", "KH6/W1AW", "W1AW/KH6", "VP2E/W1AW", "R0AA",
                 "UA9ABC", "TA1AA", "IT9ABC", "3D2AG", "BY1AA", "JA1QRZ", "VK2DEF", "PY2AAA", "SP5XX/QRP", "OH2BBB",
                 "DL/SP2KMO", "SP2KMO/DL", "CE9AA", "1S1A", "A/B/C/D", "ON6URE/1/P", "WAYTOOLONGCALLSIGN12345/P", "W1AW/LGT"]
        calls += [p + "9XZ" for p in sorted(t["p"])] + [x for x in sorted(t["x"]) if x not in twice]
        stdin = "\n".join(calls) + "\n"
        radio = subprocess.run([os.path.join(BUILD, "dxcc_calls")], input=stdin, capture_output=True, text=True,
                               encoding="latin-1", check=True).stdout.splitlines()
        page = subprocess.run(["node", os.path.join(HERE, "country_js.js"), os.path.join(STATIC, "js", "app_wall.js"),
                               table, os.path.join(STATIC, "img", "flags.json")], input=stdin, capture_output=True,
                              text=True, check=True).stdout.splitlines()
        self.assertEqual((len(radio), len(page)), (len(calls), len(calls)))
        diff = [(a, b) for a, b in zip(radio, page) if a != b]
        self.assertEqual(diff[:10], [], "%d of %d differ" % (len(diff), len(radio)))


class RemoteReadiness(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_listen_offline(self):
        r = subprocess.run(["node", os.path.join(HERE, "readiness.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class BrowserOutcomes(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_outcomes(self):
        r = subprocess.run(["node", os.path.join(HERE, "outcomes.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class PanelKeyboard(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_frequency_and_filters(self):
        r = subprocess.run(["node", os.path.join(HERE, "panel_tuning.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_radio_shortcuts(self):
        r = subprocess.run(["node", os.path.join(HERE, "for_radio.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_front_keys_and_tabs(self):
        r = subprocess.run(["node", os.path.join(HERE, "panel_keys.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_remote_page_keys(self):
        r = subprocess.run(["node", os.path.join(HERE, "remote_keys.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class PanelToggles(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_ft8_and_setting_commands(self):
        r = subprocess.run(["node", os.path.join(HERE, "panel_toggles.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class PanelLog(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_activation_and_receipts(self):
        r = subprocess.run(["node", os.path.join(HERE, "panel_log.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class PanelFlags(unittest.TestCase):
    """The Panel page's FT8 rows (PR #335): the radio sends the number of the sender's flag in flags.h, which is its
    cell in flags.png; the page turns it into the sprite's offset itself"""

    def setUp(self):
        with open(os.path.join(TOP, "webserver", "src", "x6100_webserver", "views", "panel.html")) as f:
            self.page = f.read()
        with open(os.path.join(STATIC, "img", "flags.json")) as f:
            self.n = json.load(f)["n"]

    def test_the_radio_sends_the_flags_number(self):
        src = source("remote_server.c")
        self.assertIn('",\\"flag\\":%d", cd->country[0] ? cd->flag : -1', src, "none for a row without a country")
        self.assertIn("row->flag = (int16_t)flag_of[i].flag;", source("ft8_window.c"),
                      "the flag's number (flag_px, flag_iso), not the prefix's place in flag_of")

    def test_the_sprite_as_the_other_pages(self):
        self.assertIn("const FLAG_COLS = %d;" % self.n, self.page)
        css = re.search(r"^\.ft li \.k \.flag \{([^}]*)\}", self.page, re.M).group(1)
        self.assertIn("background:url(/static/img/flags.png?v=1) no-repeat", css)
        self.assertIn("background-size:%dpx auto" % (self.n * 20), css)
        self.assertIn("width:20px; height:15px", css)
        self.assertNotIn("\U0001F1FA\U0001F1F8", self.page, "no table of the page's own to drift from flags.h")

    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_the_cell_of_each_flag(self):
        src = source("flags.h")
        flags = len(re.findall(r'"([a-z]{2})"', src[src.index("flag_iso"):src.index("flag_of")]))
        fn = re.search(r"  const FLAG_COLS = \d+;\n  function flagCell\(k\) \{\n(?:.*\n){2}  \}\n", self.page).group(0)
        js = fn + "process.stdout.write(JSON.stringify([%s].map(flagCell)));" % ", ".join(
            [str(k) for k in range(flags)] + ["-1", "undefined", "null", "1.5", '"3"'])
        got = json.loads(subprocess.run(["node", "-e", js], capture_output=True, text=True, check=True).stdout)
        self.assertEqual(got[:flags], [{"x": -(k % self.n) * 20, "y": -(k // self.n) * 15} for k in range(flags)])
        self.assertEqual(got[flags:], [None] * 5, "no flag, or a GUI that sends none")
        self.assertEqual(got[133], {"x": -100, "y": -120}, "K's: column 5, row 8")


class AutoOpen(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_the_rules(self):
        js = os.path.join(STATIC, "js", "radio_session.js")
        r = subprocess.run(["node", os.path.join(HERE, "auto_open.js"), js], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("auto_open: 16 checks, 0 failed", r.stdout)

    def test_js8_and_wefax_auto_open(self):
        """Check automatic opening on the app message and the radio state for JS8 and WeFax."""
        views = os.path.join(TOP, "webserver", "src", "x6100_webserver", "views")
        names = {"js8": '["JS8"]', "wefax": '["WeFax"]'}
        for app in names:
            with open(os.path.join(views, app + ".html")) as f:
                page = f.read()
            self.assertIn('RadioSession.autoOpen({cmd: "%s", names: %s' % (app, names[app]), page, app)
            msg = "fax" if app == "wefax" else app
            self.assertTrue(re.search(r'head === "%s"\) \{ %s = JSON.parse\(body\);[^\n]*autoOpen\(\); \}' % (app, msg), page),
                            app)
            self.assertTrue(re.search(r'head === "state"\)(?:[^\n]*\n){0,2}[^\n]*autoOpen\(\)', page), app)
            self.assertIn("/static/js/radio_session.js?v=9", page, app)
        self.assertIn("autoOpen: autoOpen", open(os.path.join(STATIC, "js", "radio_session.js")).read())

    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_js8_band_line(self):
        r = subprocess.run(["node", os.path.join(HERE, "js8_band.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    @unittest.skipUnless(shutil.which("node"), "no node")
    def test_js8_settings_refresh(self):
        r = subprocess.run(["node", os.path.join(HERE, "js8_settings.js")], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_ft8_waits_for_open(self):
        """FT8 has one explicit Open action and leaves other running apps alone."""
        with open(os.path.join(TOP, "webserver", "src", "x6100_webserver", "views", "ft8.html")) as f:
            page = f.read()
        with open(os.path.join(STATIC, "js", "ft8_mobile.js")) as f:
            client = f.read()
        with open(os.path.join(STATIC, "js", "ft8_desk.js")) as f:
            desk = f.read()
        self.assertIn("/static/js/radio_session.js?v=9", page)
        self.assertIn("/static/js/ft8_desk.js?", page)
        self.assertIn('PROTOS = ["FT4", "FT8", "FT2"]', desk)
        self.assertNotIn("autoOpen(", page + client + desk)
        self.assertIn('id="b-open"', page)
        self.assertEqual(client.count('"ft8 open"'), 1)
        action = client.split('control("b-open",', 1)[1].split("\n  });", 1)[0]
        self.assertIn("otherApp()", action)
        self.assertIn('request(open ? "ft8 open" : "ft8 close"', action)


class DisplayPage(unittest.TestCase):
    def test_vol_marker_help(self):
        """A hold opens a draft. Both knob descriptions must mention the shortcut."""
        with open(os.path.join(TOP, "webserver", "src", "x6100_webserver", "views", "display.html")) as f:
            rows = dict(re.findall(r'\["(marker_hold|knob_press_next)", "[^"]+", "([^"]+)"', f.read()))
        self.assertIn("open the marker prompt", rows["marker_hold"])
        self.assertIn("Confirm the name to save", rows["marker_hold"])
        self.assertIn("without saving", rows["marker_hold"])
        self.assertIn("Hold VOL to mark takes priority", rows["knob_press_next"])

        with open(os.path.join(TOP, "docs", "MANUAL.md")) as f:
            manual = f.read()
        self.assertRegex(manual, r"(?m)^#+ Controls$")
        entries = [p for p in manual.split("\n- ") if p.startswith(("A press of VOL", "Knob press: next control"))]
        self.assertEqual(len(entries), 3)
        for paragraph in entries:
            self.assertIn("[Hold VOL to mark](#waterfall)", paragraph)
            self.assertIn("marker prompt", " ".join(paragraph.split()))
        self.assertIn("[Controls](#controls)", entries[-1])

    def test_each_row_is_an_option_of_the_radio(self):
        """Every row of the Display page's cards is an option the GUI's socket knows by that name (cfg_socket.cpp:
        disp_get reports it, disp_set takes it); a row it does not report is never shown. The walkie screen's mini
        waterfall (#302) is one of them, with the waterfall's"""
        page = open(os.path.join(TOP, "webserver", "src", "x6100_webserver", "views", "display.html")).read()
        cards = page[page.index("const CARDS = ["):page.index("let D = {};")]
        rows = re.findall(r'^    \["([a-z0-9_]+)", "', cards, re.M)
        sock = source("cfg_socket.cpp")
        self.assertGreater(len(rows), 60)
        self.assertEqual(len(rows), len(set(rows)))
        for name in rows:
            self.assertIn('"%s"' % name, sock, name)
        self.assertIn('{"walkie_wf", &cfg_sm.p_walkie_wf, 0, 1}', sock)
        wf = cards[cards.index('["wf", "Spectrum and waterfall"'):cards.index('["layers", ')]
        self.assertIn('["walkie_wf", "Walkie mini waterfall", ', wf)

    def test_apps_card_and_the_radio_agree(self):
        """The Apps card (#351) is made from the radio's own list (disp_get's "apps": no list of apps in the page),
        and what its switches and Show all send are options the GUI's socket takes; the web server passes the app's
        name on"""
        page = open(os.path.join(TOP, "webserver", "src", "x6100_webserver", "views", "display.html")).read()
        sock = source("cfg_socket.cpp")
        server = open(os.path.join(TOP, "webserver", "src", "x6100_webserver", "apps.py")).read()
        self.assertIn('send({name: "app_hide", app: a[0], val: hide}', page)
        self.assertIn('send({name: "apps_show_all", val: 1}', page)
        self.assertIn("D.apps.forEach(", page)
        self.assertNotIn('"zello"', page)
        for name in ("app_hide", "apps_show_all"):
            self.assertIn('!strcmp(d->name, "%s")' % name, sock[sock.index("static void disp_apply("):], name)
            self.assertIn('!strcmp(d->name, "%s")' % name, sock[sock.index("static const char *disp_set("):], name)
        self.assertIn('",\\"apps\\":["', sock)
        self.assertIn('cJSON_GetObjectItemCaseSensitive(req, "app")', sock)
        self.assertIn('cmd["app"] = data["app"]', server)


class RemoteWords(unittest.TestCase):
    def test_watching_before_the_apps_commands(self):
        src = source("remote_server.c")
        body = src[src.index("static void handle_text(client_t *c, char *text)"):]
        for app, watch in (("wefax", '!strcmp(a[0], "wefax") && n >= 3 && !strcmp(a[1], "rows")'),
                           ("ft8", '!strcmp(a[0], "ft8") || !strcmp(a[0], "js8")) && n >= 3 && !strcmp(a[1], "wf")'),
                           ("js8", '!strcmp(a[0], "ft8") || !strcmp(a[0], "js8")) && n >= 3 && !strcmp(a[1], "wf")')):
            self.assertLess(body.index(watch), body.index('!strcmp(a[0], "%s") && n >= 2)' % app), app)
        self.assertLess(body.index('!strncmp(text, "js8 send ", 9)'), body.index("strtok(text,"))

    def test_each_app_its_words(self):
        """FT8's and WeFax's commands are looked up in their own tables, JS8's words in js8_words only"""
        src = source("remote_server.c")
        others = src[src.index("static bool app_ft8_cmd("):src.index("static bool app_js8_cmd(")]
        self.assertNotIn("js8_words", others)
        self.assertIn('{"send", REMOTE_JS8_SEND}', src[src.index("} js8_words[] = "):])

    def test_text_room(self):
        """"js8 send " and the page's 500 characters (TX_TEXT_MAX in js8_window.c, the page's maxlength) fit a
        text message and the command's queue"""
        src = source("remote_server.c")
        text_max = int(re.search(r"#define TEXT_MAX +(\d+)", src).group(1))
        tx_max = int(re.search(r"#define TX_TEXT_MAX +(\d+)", source("js8_window.c")).group(1))
        acmd_text = int(re.search(r"char +text\[(\d+)\]; +/\* A_LOG's QSO", src).group(1))
        self.assertGreater(text_max, len("js8 send ") + tx_max)
        self.assertGreater(acmd_text, tx_max)


if __name__ == "__main__":
    os.makedirs(BUILD, exist_ok=True)
    out = io.StringIO()
    result = unittest.TextTestRunner(stream=out, verbosity=2 if "-v" in sys.argv else 1).run(
        unittest.defaultTestLoader.loadTestsFromModule(sys.modules[__name__]))
    if not result.wasSuccessful() or "-v" in sys.argv:
        sys.stderr.write(out.getvalue())
    skipped = f", {len(result.skipped)} skipped" if result.skipped else ""
    print(f"apps_web_test: {result.testsRun} tests, {len(result.failures) + len(result.errors)} failed{skipped}")
    sys.exit(0 if result.wasSuccessful() else 1)
