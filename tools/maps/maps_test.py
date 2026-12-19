#!/usr/bin/env python3
"""Field Ops' offline maps (rootfs/usr/sbin/x6100-maps) download only from a source whose provider's terms are on record
as allowing bulk downloads of its tiles, and never from one for non-commercial use only (#506). See the Makefile:

    make          (python3 -I -B maps_test.py [-v])

x6100-maps' own code runs in this process (its main()), on a field folder of its own under build/tmp. Its requests go
through http.client, replaced here by a guard: one to anything but the loopback fails the test at once. The tiles come
from a server of the test's own on 127.0.0.1, and x6100-tilemix is a stand-in that copies the picture.

1. The shipped sources (maps_sources.json): none may be downloaded from, the world's (EOX) is non-commercial, and
   gen_sources.py's BULK and WORLD say the same. At places in France, Switzerland, the Netherlands, Austria, Spain and
   the open sea (the default source by area, and the world's as the fallback) plan says the downloads are off and why,
   counts no tile, and get refuses: an error progress with that reason, no zone, no request.
2. A sources file given explicitly (X6100_MAPS_SOURCES) with a source on record ("bulk", an https URL): get downloads
   from it, and only from it, also where its area meets one not on record.
3. Sources not on record, non-commercial, with an http:// or no URL for their record, and the world's (non-commercial):
   plan says off, get refuses, nothing is requested.
4. A zone made before (by an earlier version) on a source not on record: update refuses and leaves it as it was.
5. The maps on the card: tiles copied by hand show as a zone (zones), stay through the refusals, overview runs on them,
   and the zone can be deleted.
"""
import http.client
import http.server
import io
import json
import os
import runpy
import shutil
import sys
import tempfile
import threading
import unittest
import warnings
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(HERE, "..", "..", "rootfs", "usr", "sbin", "x6100-maps")
SHIPPED = os.path.join(HERE, "..", "..", "rootfs", "usr", "share", "x6100", "field", "maps_sources.json")
GEN = os.path.join(HERE, "gen_sources.py")
BODY = b"\xff\xd8\xff\xe0" + bytes(range(256)) + b"\xff\xd9"      # a picture's bytes, more than x6100-maps' 100
TILEMIX = """import shutil, sys
for line in sys.stdin:
    p = line.rstrip("\\n").split("\\t")
    if p[0] == "mix" and len(p) == 4:
        shutil.copyfile(p[1], p[3])
        print("ok", flush=True)
    elif p[0] == "shrink":
        print("blank", flush=True)
    else:
        print("error command", flush=True)
"""


class Server:
    """The tiles of the test, on the loopback: every path asked is kept"""

    def __init__(self):
        asked = self.asked = []

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(self):
                asked.append(self.path)
                self.send_response(200)
                self.send_header("Content-Type", "image/jpeg")
                self.send_header("Content-Length", str(len(BODY)))
                self.end_headers()
                self.wfile.write(BODY)

            def log_message(self, *a):
                pass
        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.port = self.httpd.server_address[1]
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()


class Guard:
    """http.client's connections: the loopback only, every host asked for kept"""

    def __init__(self):
        self.hosts = []
        self.saved = (http.client.HTTPConnection, http.client.HTTPSConnection)
        real, hosts = http.client.HTTPConnection, self.hosts

        class Plain(real):
            def __init__(self, host, *a, **k):
                hosts.append(host)
                if not host.startswith("127.0.0.1:"):
                    raise AssertionError("a request outside the loopback: " + host)
                super().__init__(host, *a, **k)

        class Tls:
            def __init__(self, host, *a, **k):
                hosts.append(host)
                raise AssertionError("a request outside the loopback: " + host)
        http.client.HTTPConnection, http.client.HTTPSConnection = Plain, Tls

    def remove(self):
        http.client.HTTPConnection, http.client.HTTPSConnection = self.saved


def square(lon0, lat0, lon1, lat1):
    return [[lon0, lat0], [lon1, lat0], [lon1, lat1], [lon0, lat1], [lon0, lat0]]


class Maps(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="maps-", dir=os.environ.get("TMPDIR"))
        self.field = os.path.join(self.tmp, "field")
        os.makedirs(self.field)
        mix = os.path.join(self.tmp, "tilemix")
        with open(mix, "w") as f:
            f.write("#!%s -I\n%s" % (sys.executable, TILEMIX))
        os.chmod(mix, 0o755)
        self.env = {"X6100_FIELD_DIR": self.field, "X6100_TILEMIX": mix, "X6100_MAPS_SOURCES": SHIPPED, "X6100_FW": "test"}
        self.server = Server()
        self.guard = Guard()

    def tearDown(self):
        self.guard.remove()
        self.server.close()
        shutil.rmtree(self.tmp, ignore_errors=True)

    def maps(self, *argv, sources=None):
        """x6100-maps' main() as the radio runs it: (exit code, its lines). Loaded again each time: it reads its folders
        from the environment when it starts"""
        env = dict(self.env)
        if sources:
            env["X6100_MAPS_SOURCES"] = sources
        saved = {k: os.environ.get(k) for k in env}
        os.environ.update(env)
        try:
            g = runpy.run_path(MAPS, run_name="x6100_maps")
            out = io.StringIO()
            with redirect_stdout(out):
                rc = g["main"](list(argv))
        finally:
            for k, v in saved.items():
                if v is None:
                    os.environ.pop(k, None)
                else:
                    os.environ[k] = v
        return rc, out.getvalue().splitlines()

    def plan(self, lat, lon, sources=None):
        rc, lines = self.maps("plan", "%.5f" % lat, "%.5f" % lon, "--km", "10", "--detail", "light", sources=sources)
        self.assertEqual(rc, 0, lines)
        self.assertEqual(lines[-1], "ok")
        src = json.loads([x for x in lines if x.startswith("src ")][0][4:])
        rows = [json.loads(x[4:]) for x in lines if x.startswith("row ")]
        self.assertEqual(len(rows), 1)
        return src, rows[0]

    def progress(self):
        with open(os.path.join(self.field, ".maps.progress")) as f:
            return json.loads(f.readline())

    def zones_on_card(self):
        d = os.path.join(self.field, "tiles", "zones")
        return sorted(os.listdir(d)) if os.path.isdir(d) else None

    def refused(self, lat, lon, sources=None, nc=False):
        zones = self.zones_on_card()
        src, row = self.plan(lat, lon, sources)
        self.assertIs(src["download"], False, src)
        self.assertTrue(src["why"].startswith("Downloads off: "), src)
        self.assertEqual("non-commercial" in src["why"], nc, src["why"])
        self.assertEqual((row["tiles"], row["missing"], row["dl_mb"]), (0, 0, 0))
        rc, lines = self.maps("get", "%.5f" % lat, "%.5f" % lon, "--km", "10", "--detail", "light", sources=sources)
        self.assertEqual(rc, 1)
        self.assertEqual(lines, ["error " + src["why"]])
        p = self.progress()
        self.assertEqual((p["state"], p["why"]), ("error", src["why"]))
        self.assertEqual(self.zones_on_card(), zones, "a zone was made")
        self.assertEqual(self.guard.hosts, [])
        self.assertEqual(self.server.asked, [])
        return src

    def synthetic(self):
        """A sources file of the test's own: one source on record, the others not, their tiles on the loopback"""
        url = "http://127.0.0.1:%d/%%s/{z}/{x}/{y}.jpg" % self.server.port
        doc = "https://example.invalid/terms-allowing-bulk-downloads"

        def src(sid, ring, **more):
            return dict({"id": sid, "name": sid.replace("-", " "), "credit": "(c) " + sid, "url": url % sid.lower(),
                         "levels": [13, 15, 17], "kb": 25, "areas": [ring]}, **more)
        d = {"sources": [src("ZZ-OK", square(4.0, 50.0, 4.5, 50.5), bulk=doc),
                         src("ZZ-NOT", square(4.5, 50.0, 5.0, 50.5)),
                         src("ZZ-NC", square(6.0, 50.0, 6.5, 50.5), bulk=doc, nc=True),
                         src("ZZ-HTTP", square(7.0, 50.0, 7.5, 50.5), bulk="http://example.invalid/terms"),
                         src("ZZ-WORD", square(8.0, 50.0, 8.5, 50.5), bulk="yes")],
             "world": {"id": "ZZ-WORLD", "name": "ZZ WORLD", "credit": "(c) ZZ-WORLD", "url": url % "zz-world",
                       "levels": [13], "nc": True}}
        path = os.path.join(self.tmp, "sources.json")
        with open(path, "w") as f:
            json.dump(d, f)
        return path

    def test_shipped_sources_fail_closed(self):
        g = runpy.run_path(MAPS, run_name="x6100_maps")
        with open(SHIPPED) as f:
            shipped = json.load(f)
        self.assertEqual(len(shipped["sources"]), 25)
        self.assertEqual([s["id"] for s in shipped["sources"] if g["bulk_ok"](s)], [])
        self.assertIs(shipped["world"].get("nc"), True)
        self.assertFalse(g["bulk_ok"](shipped["world"]))
        gen = runpy.run_path(GEN, run_name="gen_sources")
        self.assertEqual(gen["BULK"], {})
        self.assertEqual(gen["WORLD"], shipped["world"])
        self.assertEqual({s["id"]: s["bulk"] for s in shipped["sources"] if "bulk" in s}, gen["BULK"])
        # the default source by area, and the world's where none covers
        for lat, lon, sid in ((48.85, 2.35, "FR"), (46.95, 7.45, "CH"), (52.37, 4.9, "NL"), (48.2, 16.37, "AT"),
                              (40.4, -3.7, "ES"), (30.0, -40.0, "EOX")):
            with self.subTest(at=sid):
                src = self.refused(lat, lon, nc=sid == "EOX")
                self.assertEqual(src["source"]["id"], sid)

    def test_source_on_record_only(self):
        sources = self.synthetic()
        src, row = self.plan(50.25, 4.45, sources)          # in ZZ-OK, 4 km from ZZ-NOT
        self.assertIs(src["download"], True)
        self.assertEqual((src["source"]["id"], src["why"]), ("ZZ-OK", ""))
        self.assertGreater(row["missing"], 0)
        rc, lines = self.maps("get", "50.25000", "4.45000", "--km", "10", "--detail", "light", sources=sources)
        self.assertEqual(rc, 0, lines)
        self.assertTrue(lines[0].startswith("ok done "), lines)
        self.assertTrue(self.server.asked)
        self.assertEqual([p for p in self.server.asked if not p.startswith("/zz-ok/13/")], [])
        self.assertEqual(set(self.guard.hosts), {"127.0.0.1:%d" % self.server.port})
        zones = [n for n in os.listdir(os.path.join(self.field, "tiles", "zones")) if n.endswith(".json")]
        self.assertEqual(len(zones), 1)
        with open(os.path.join(self.field, "tiles", "zones", zones[0])) as f:
            z = json.load(f)
        self.assertEqual((z["state"], z["source"], z["tiles"]), ("done", "ZZ OK", len(self.server.asked)))
        self.assertEqual(self.progress()["state"], "done")

    def test_not_on_record_refused(self):
        sources = self.synthetic()
        for lat, lon, nc in ((50.25, 4.75, False), (50.25, 6.25, True), (50.25, 7.25, False), (50.25, 8.25, False),
                             (10.0, 10.0, True)):
            with self.subTest(lon=lon):
                self.refused(lat, lon, sources, nc=nc)

    def test_update_of_earlier_zone_refused(self):
        sources = self.synthetic()
        zones = os.path.join(self.field, "tiles", "zones")
        os.makedirs(zones)
        zid = "+50.2500+004.7500_10_l"
        z = {"id": zid, "name": "Earlier", "lat": 50.25, "lon": 4.75, "km": 10, "detail": "light", "tiles": 1,
             "bytes": len(BODY), "date": "2026-12-01", "source": "ZZ NOT", "state": "done"}
        with open(os.path.join(zones, zid + ".json"), "w") as f:
            json.dump(z, f)
        before = open(os.path.join(zones, zid + ".json"), "rb").read()
        rc, lines = self.maps("update", zid, sources=sources)
        self.assertEqual(rc, 1)
        self.assertEqual(lines, ["error Downloads off: no permission on record for bulk downloads from ZZ NOT"])
        self.assertEqual(open(os.path.join(zones, zid + ".json"), "rb").read(), before)
        self.assertEqual(self.progress()["state"], "error")
        self.assertEqual(self.server.asked, [])
        self.assertEqual(self.guard.hosts, [])

    def test_maps_on_the_card_stay(self):
        tiles = []
        for x, y in ((4189, 2766), (4190, 2766)):           # two z13 tiles copied by hand
            d = os.path.join(self.field, "tiles", "13", str(x))
            os.makedirs(d, exist_ok=True)
            tiles.append(os.path.join(d, "%d.jpg" % y))
            with open(tiles[-1], "wb") as f:
                f.write(BODY)
        rc, lines = self.maps("zones")
        self.assertEqual(rc, 0, lines)
        zs = json.loads(lines[0][3:])
        self.assertEqual([(z["id"], z["tiles"]) for z in zs], [("before", 2)])
        self.refused(48.85, 2.35)                                # the shipped sources: downloads off
        self.assertTrue(all(os.path.exists(t) for t in tiles))
        self.assertEqual(self.maps("overview"), (0, ["ok 0"]))   # the stand-in shrinks to nothing
        self.assertEqual(self.maps("delete", "before"), (0, ["ok 2 0"]))
        self.assertFalse(any(os.path.exists(t) for t in tiles))
        self.assertEqual(self.server.asked, [])


if __name__ == "__main__":
    warnings.simplefilter("ignore", ResourceWarning)    # x6100-maps' lock, a command's: its process ends after it
    unittest.main()
