"""The Field Operations app (views/fieldops.html), from OlivLoze's fork: the phone finds the places of Field Ops' lists
around it, on the radio's own map tiles, and goes there. It joins the app of apps.py, which imports it at its end.

The places are the GUI's (src/dialog_field.c): FIELD_DIR/refs.tsv, the programmes' lists x6100-field downloads
("P\tFR-0001\tName\t48.1\t2.3\t[alt]\t[...]"), and xota.tsv, our own (same lines, 'X'). refs.tsv holds the world, some
half a million lines: it is read once into a grid of half-degree cells, the byte offsets of the lines in each, and a
request reads only the lines of the cells it covers. A reference is activated when the GUI wrote its activation log,
FIELD_DIR/logs/YYYYMMDD-HHMM_<ref>.adi, '/' and ' ' as '_' (done_load there).
The map tiles are the ones Field Ops' map draws: FIELD_DIR/tiles/<z>/<x>/<y>.jpg, web mercator, levels 13, 15, 17.
SPDX-License-Identifier: LGPL-2.1-or-later"""

from array import array
import math
import os
import threading

import bottle

from . import settings
from .apps import api_error, app

CELL = 2                    # cells per degree
NEAR_KM_MAX = 100           # the farthest a "near" request looks
BOX_MAX = 3000              # places sent for one map view at most: the page groups them, a wider view asks again
TILE_LEVELS = (13, 15, 17)  # the levels tuiles_carte.py and the MAPS tile write
OV_LEVELS = (5, 6, 7, 8, 9, 10, 11, 12)  # x6100-maps' overview of the 13s: the photo far out (not in a pack, made again from it)

_lock = threading.Lock()
_index = {"stamp": None, "cells": {}, "building": False, "error": ""}


def _path(*names):
    return os.path.join(settings.FIELD_DIR, *names)


def _stamp(path):
    try:
        st = os.stat(path)
        return (st.st_mtime, st.st_size, st.st_ino)
    except OSError:
        return None


def _build(stamp):
    """The grid of refs.tsv: {(lat cell, lon cell): array of line offsets}; on a thread, it takes the radio seconds"""
    cells = {}
    err = ""
    try:
        with open(_path("refs.tsv"), "rb") as f:
            off = 0
            for line in f:
                p = line.split(b"\t", 5)
                if len(p) >= 5:
                    try:
                        key = (math.floor(float(p[3]) * CELL), math.floor(float(p[4]) * CELL))
                    except ValueError:
                        key = None
                    if key:
                        a = cells.get(key)
                        if a is None:
                            a = cells[key] = array("L")
                        a.append(off)
                off += len(line)
    except OSError as e:
        err = str(e)
    with _lock:
        _index.update(stamp=stamp, cells=cells, building=False, error=err)


def _ready():
    """True when the grid is that of the refs.tsv there now; else it is (re)built and False"""
    stamp = _stamp(_path("refs.tsv"))
    with _lock:
        if stamp is None:
            _index.update(stamp=None, cells={}, error="no refs.tsv")
            return True
        if _index["stamp"] == stamp:
            return True
        if not _index["building"]:
            _index["building"] = True
            threading.Thread(target=_build, args=(stamp,), daemon=True).start()
        return False


def _parse(raw):
    """A list line -> (prog, ref, name, lat, lon, alt), None when malformed"""
    p = raw.rstrip(b"\r\n").decode("utf-8", "replace").split("\t")
    if len(p) < 5 or len(p[0]) != 1:
        return None
    try:
        lat, lon = float(p[3]), float(p[4])
    except ValueError:
        return None
    if not (-90 <= lat <= 90 and -180 <= lon <= 180):
        return None
    alt = p[5] if len(p) > 5 and p[5].strip().lstrip("-").isdigit() else ""
    return (p[0], p[1], p[2], lat, lon, alt)


_xota = {"stamp": None, "rows": []}


def _xota_rows():
    """xota.tsv, small: kept whole, read again when it changes"""
    stamp = _stamp(_path("xota.tsv"))
    if stamp != _xota["stamp"]:
        rows = []
        try:
            with open(_path("xota.tsv"), "rb") as f:
                rows = [r for r in (_parse(line) for line in f) if r]
        except OSError:
            pass
        _xota.update(stamp=stamp, rows=rows)
    return _xota["rows"]


def _done():
    """The references with an activation log, as their log names write them"""
    try:
        names = os.listdir(_path("logs"))
    except OSError:
        return set()
    out = set()
    for n in names:
        u, dot = n.find("_"), n.rfind(".")
        if u > 0 and dot > u + 1 and n.endswith(".adi"):
            out.add(n[u + 1:dot])
    return out


def _done_name(ref):
    return ref.replace("/", "_").replace(" ", "_")


def _in_box(s, w, n, e):
    """The places of refs.tsv and xota.tsv in the box, unsorted"""
    out = []
    with _lock:
        cells = _index["cells"]
        offs = []
        for cy in range(math.floor(s * CELL), math.floor(n * CELL) + 1):
            for cx in range(math.floor(w * CELL), math.floor(e * CELL) + 1):
                a = cells.get((cy, cx))
                if a:
                    offs.extend(a)
    if offs:
        offs.sort()
        with open(_path("refs.tsv"), "rb") as f:
            for off in offs:
                f.seek(off)
                r = _parse(f.readline())
                if r and s <= r[3] <= n and w <= r[4] <= e:
                    out.append(r)
    out.extend(r for r in _xota_rows() if s <= r[3] <= n and w <= r[4] <= e)
    out.extend(r for r in _perso_rows() if s <= r[3] <= n and w <= r[4] <= e)
    return out


def _km(a, b, c, d):
    r = math.radians
    h = math.sin(r(c - a) / 2) ** 2 + math.cos(r(a)) * math.cos(r(c)) * math.sin(r(d - b) / 2) ** 2
    return 6371 * 2 * math.asin(min(1, math.sqrt(h)))


def _num(name, lo, hi, default=None):
    try:
        v = float(bottle.request.query.get(name, ""))
    except ValueError:
        if default is None:
            raise
        return default
    if not (lo <= v <= hi):
        raise ValueError(name)
    return v


def _row(r, done):
    return [r[0], r[1], r[2], round(r[3], 5), round(r[4], 5), r[5], 1 if _done_name(r[1]) in done else 0]


@app.route('/fieldops')
def fieldops():
    return bottle.template('fieldops')


@app.get('/api/fieldops/box')
def fieldops_box():
    """The places in a map view: ?s=&w=&n=&e= (degrees). {state: "ready"|"building", refs: [[prog, ref, name, lat,
    lon, alt, done]], more: true when there were more than BOX_MAX (the nearest to the middle are sent)}"""
    try:
        s, n = _num("s", -90, 90), _num("n", -90, 90)
        w, e = _num("w", -180, 180), _num("e", -180, 180)
    except ValueError:
        return api_error(400, "s, w, n, e: the view in degrees")
    if n < s or e < w or n - s > 4 or e - w > 6:
        return api_error(400, "The view is too wide: zoom in")
    if not _ready():
        return {"state": "building", "refs": [], "more": False}
    rows = _in_box(s, w, n, e)
    more = len(rows) > BOX_MAX
    if more:
        mlat, mlon = (s + n) / 2, (w + e) / 2
        rows.sort(key=lambda r: (r[3] - mlat) ** 2 + ((r[4] - mlon) * math.cos(math.radians(mlat))) ** 2)
        rows = rows[:BOX_MAX]
    done = _done()
    return {"state": "ready", "refs": [_row(r, done) for r in rows], "more": more, "error": _index["error"]}


@app.get('/api/fieldops/near')
def fieldops_near():
    """The places nearest a position: ?lat=&lon=[&km=20][&n=60][&prog=SP...]. {state, refs: [[..., km]] nearest
    first}"""
    try:
        lat, lon = _num("lat", -90, 90), _num("lon", -180, 180)
        km = _num("km", 0.1, NEAR_KM_MAX, 20)
        n = int(_num("n", 1, 500, 60))
    except ValueError:
        return api_error(400, "lat, lon: the position in degrees")
    progs = set(bottle.request.query.get("prog", ""))
    if not _ready():
        return {"state": "building", "refs": []}
    dlat = km / 110.574
    dlon = km / (111.320 * max(0.01, math.cos(math.radians(lat))))
    rows = []
    for r in _in_box(max(-90, lat - dlat), max(-180, lon - dlon), min(90, lat + dlat), min(180, lon + dlon)):
        if progs and r[0] not in progs:
            continue
        d = _km(lat, lon, r[3], r[4])
        if d <= km:
            rows.append((d, r))
    rows.sort(key=lambda x: x[0])
    done = _done()
    return {"state": "ready", "refs": [_row(r, done) + [round(d, 3)] for d, r in rows[:n]]}


_home = {"stamp": None, "home": None}


def _tiles_home():
    """Where most of the card's maps are: the median z13 tile, [lat, lon], None with none. Listed again when the z13
    folder changes (a download adds its x folders)"""
    d = _path("tiles", "13")
    stamp = _stamp(d)
    if stamp != _home["stamp"]:
        xs, ys = [], []
        try:
            for x in os.listdir(d):
                if x.isdigit():
                    for n in os.listdir(os.path.join(d, x)):
                        if n.endswith(".jpg") and n[:-4].isdigit():
                            xs.append(int(x))
                            ys.append(int(n[:-4]))
        except OSError:
            pass
        home = None
        if xs:
            xs.sort()
            ys.sort()
            x, y = xs[len(xs) // 2] + 0.5, ys[len(ys) // 2] + 0.5
            lat = math.degrees(math.atan(math.sinh(math.pi * (1 - 2 * y / 8192))))
            home = [round(lat, 5), round(x / 8192 * 360 - 180, 5)]
        _home.update(stamp=stamp, home=home)
    return _home["home"]


@app.get('/api/fieldops/tiles')
def fieldops_tiles():
    """The levels of map tiles on the card and where most of them are: {levels: [13, 15, 17], home: [lat, lon] | null}"""
    return {"levels": [z for z in OV_LEVELS + TILE_LEVELS if os.path.isdir(_path("tiles", str(z)))], "home": _tiles_home()}


@app.get('/fieldops/tiles/<z:int>/<x:int>/<y:int>.jpg')
def fieldops_tile(z, x, y):
    if z not in TILE_LEVELS and z not in OV_LEVELS:
        return bottle.HTTPError(404, "No such level")
    r = bottle.static_file(f"{y}.jpg", root=_path("tiles", str(z), str(x)), mimetype="image/jpeg")
    if isinstance(r, bottle.HTTPResponse) and r.status_code == 200:
        r.set_header("Cache-Control", "max-age=604800")
    return r


# ---- Our own places (the XOTA tab): FIELD_DIR/xota_perso.json, the reference, its copy xota_perso.tsv for the GUI (the
# same lines as xota.tsv: "X\tXOTA-P...\tType: name\tlat\tlon\t\t"), the photos in xota_photos/<ref>.jpg. A place keeps
# who made it and when, when it changed and by whom, and "base": the "changed" of the version last taken from another
# radio (an import). An import takes a place by itself when only one side changed it since; when both did it asks.
# A deletion stays as {"ref", "deleted"}, so that the next exchange deletes it on the other radio too.

from . import apps   # noqa: E402  (read_callsign)
import base64        # noqa: E402
import hashlib       # noqa: E402
import json          # noqa: E402
import re            # noqa: E402
import time          # noqa: E402

TYPES = ("Bunker", "Ruine", "Vestige", "Memoire", "Abandonne", "Point haut", "Autre")   # xota.tsv's words, and two more
NAME_MAX, NOTE_MAX = 60, 500
PHOTO_MAX = 400 * 1024      # the phone sends ~50 kB (640 px); a bigger one is refused
IMPORT_MAX = 64 * 1024 * 1024
REF_RE = re.compile(r"XOTA-P[0-9A-Z]{4,10}")
_plock = threading.Lock()


def _paired_role(token):
    """The role of the browser paired with token (src/remote_server.c's sessions: 0 view, 1 operate, 2 admin), -1 none.
    The file keeps the sha256 of each token, or a token from before as it is"""
    if not re.fullmatch(r"[0-9a-f]{32}", token or ""):
        return -1
    h = hashlib.sha256(token.encode()).hexdigest()
    try:
        with open(settings.REMOTE_SESSIONS, errors="replace") as f:
            for line in f:
                p = line.rstrip("\r\n").split("\t")
                if len(p) >= 3 and p[0] in (h, token):
                    try:
                        return int(p[2])
                    except ValueError:
                        return -1
    except OSError:
        pass
    return -1


def _anyone_paired():
    try:
        with open(settings.REMOTE_SESSIONS, errors="replace") as f:
            return any(len(line.split("\t")) >= 3 for line in f)
    except OSError:
        return False


def paired_only(fn):
    """A change to our places comes from a browser paired to operate (the page sends its token, X-X6100-Session), as
    the remote asks for the radio's own controls. While the remote is off or no browser was ever paired anyone on the
    radio's network may, as on the other pages"""
    def wrapped(*a, **k):
        if (apps.read_remote_conf().get("enabled") and _anyone_paired()
                and _paired_role(bottle.request.get_header("X-X6100-Session", "")) < 1):
            return api_error(403, "Pair this browser to the radio first (Remote), then change our places")
        return fn(*a, **k)
    wrapped.__name__ = fn.__name__
    return wrapped


def _now():
    """UTC to the millisecond: two changes in one second still tell which came first"""
    t = time.time()
    return time.strftime("%Y-%m-%dT%H:%M:%S", time.gmtime(t)) + ".%03dZ" % (int(t * 1000) % 1000)


def _call():
    return (apps.read_callsign() or "").upper() or "?"


def _load():
    try:
        with open(_path("xota_perso.json")) as f:
            d = json.load(f)
        spots = d.get("spots", {})
        return spots if isinstance(spots, dict) else {}
    except (OSError, ValueError):
        return {}


def _atomic(path, data):
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)


def _save(spots):
    """The JSON, then the GUI's copy: each written whole and renamed, never half a file for the radio to read"""
    os.makedirs(settings.FIELD_DIR, exist_ok=True)
    _atomic(_path("xota_perso.json"), json.dumps({"format": "xota-perso", "v": 1, "spots": spots},
                                                 ensure_ascii=False, indent=0).encode())
    lines = []
    for s in sorted(spots.values(), key=lambda s: s["ref"]):
        if s.get("deleted"):
            continue
        name = re.sub(r"[\t\r\n]", " ", s["name"])
        lines.append(f"X\t{s['ref']}\t{s['type']}: {name}\t{s['lat']:.5f}\t{s['lon']:.5f}\t\t\n")
    _atomic(_path("xota_perso.tsv"), "".join(lines).encode())


def _new_ref(spots):
    while True:
        h = int(hashlib.sha1(f"{_call()} {time.time_ns()}".encode()).hexdigest(), 16)
        s = ""
        for _ in range(7):
            h, r = divmod(h, 36)
            s += "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[r]
        ref = "XOTA-P" + s
        if ref not in spots:
            return ref


def _clean(d):
    """A place as a page or a file gives it -> its fields checked, ValueError naming the wrong one"""
    name = str(d.get("name", "")).strip()[:NAME_MAX]
    if not name:
        raise ValueError("A name")
    typ = str(d.get("type", ""))
    if typ not in TYPES:
        raise ValueError("The type: " + ", ".join(TYPES))
    try:
        lat, lon = float(d["lat"]), float(d["lon"])
    except (KeyError, TypeError, ValueError):
        raise ValueError("The position")
    if not (-90 <= lat <= 90 and -180 <= lon <= 180):
        raise ValueError("The position")
    return {"name": name, "type": typ, "lat": round(lat, 6), "lon": round(lon, 6),
            "note": str(d.get("note", "")).strip()[:NOTE_MAX]}


def _photo_path(ref):
    return _path("xota_photos", ref + ".jpg")


def _public(s):
    out = {k: s[k] for k in s if k != "photo_data"}
    out["photo"] = os.path.exists(_photo_path(s["ref"])) if not s.get("deleted") else False
    return out


def _perso_rows():
    """Our places for the map and Near, as list lines; the 8th field 1: ours (the page may edit it)"""
    return [("X", s["ref"], f"{s['type']}: {s['name']}", s["lat"], s["lon"], "")
            for s in _load().values() if not s.get("deleted")]


@app.get('/api/fieldops/perso')
def perso_list():
    return {"call": _call(), "types": TYPES,
            "spots": [_public(s) for s in _load().values() if not s.get("deleted")]}


@app.post('/api/fieldops/perso')
@paired_only
def perso_put():
    """A place made or changed: JSON {ref (none: a new one), name, type, lat, lon, note}"""
    try:
        d = json.loads(bottle.request.body.read(65536) or b"{}")
        f = _clean(d)
    except ValueError as e:
        return api_error(400, str(e))
    with _plock:
        spots = _load()
        ref, now, me = d.get("ref"), _now(), _call()
        if ref:
            s = spots.get(ref)
            if not s or s.get("deleted"):
                return api_error(404, "No such place")
            s.update(f, changed=now, changed_by=me)
        else:
            ref = _new_ref(spots)
            s = spots[ref] = dict(f, ref=ref, by=me, made=now, changed=now, changed_by=me, base="")
        _save(spots)
    return {"status": "ok", "spot": _public(s)}


@app.delete('/api/fieldops/perso/<ref>')
@paired_only
def perso_delete(ref):
    with _plock:
        spots = _load()
        if ref not in spots or spots[ref].get("deleted"):
            return api_error(404, "No such place")
        spots[ref] = {"ref": ref, "deleted": _now(), "changed": _now(), "changed_by": _call(), "base": spots[ref].get("base", "")}
        _save(spots)
        try:
            os.remove(_photo_path(ref))
        except OSError:
            pass
    return {"status": "ok"}


@app.post('/api/fieldops/perso/<ref>/photo')
@paired_only
def perso_photo(ref):
    """The place's photo: the JPEG as the body (the page makes it 640 px)"""
    if bottle.request.content_length > PHOTO_MAX:
        return api_error(413, "The photo is too big")
    data = bottle.request.body.read(PHOTO_MAX + 1)
    if len(data) > PHOTO_MAX or not data.startswith(b"\xff\xd8"):
        return api_error(400, "A JPEG photo, up to 400 kB")
    with _plock:
        spots = _load()
        if ref not in spots or spots[ref].get("deleted"):
            return api_error(404, "No such place")
        os.makedirs(_path("xota_photos"), exist_ok=True)
        _atomic(_photo_path(ref), data)
        spots[ref].update(changed=_now(), changed_by=_call())
        _save(spots)
    return {"status": "ok"}


@app.get('/fieldops/photo/<ref>.jpg')
def perso_photo_get(ref):
    if not REF_RE.fullmatch(ref):
        return bottle.HTTPError(404)
    r = bottle.static_file(ref + ".jpg", root=_path("xota_photos"), mimetype="image/jpeg")
    if isinstance(r, bottle.HTTPResponse):
        r.set_header("Cache-Control", "no-cache")
    return r


def _export_spots(refs):
    spots = _load()
    keep = [s for s in spots.values() if not refs or s["ref"] in refs]
    out = []
    for s in keep:
        e = dict(s)
        if not s.get("deleted"):
            try:
                with open(_photo_path(s["ref"]), "rb") as f:
                    e["photo"] = "data:image/jpeg;base64," + base64.b64encode(f.read()).decode()
            except OSError:
                e.pop("photo", None)
        out.append(e)
    return out


def _xml(text):
    """Escaped for XML (the radios with an older card image have no xml module)"""
    return str(text).replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")


def _gpx(spots):
    escape = _xml
    w = ['<?xml version="1.0" encoding="UTF-8"?>',
         '<gpx version="1.1" creator="OpenX6X00 Field Operations" xmlns="http://www.topografix.com/GPX/1/1">']
    for s in spots:
        if s.get("deleted"):
            continue
        desc = s["ref"] + (" - " + s["note"] if s.get("note") else "")
        w.append(f'<wpt lat="{s["lat"]:.6f}" lon="{s["lon"]:.6f}"><name>{escape(s["name"])}</name>'
                 f'<desc>{escape(desc)}</desc><type>{escape(s["type"])}</type><sym>Flag, Red</sym></wpt>')
    w.append("</gpx>\n")
    return "\n".join(w)


@app.get('/api/fieldops/perso/export')
def perso_export():
    """?fmt=xota|gpx[&refs=A,B]: our places as a file, the .xota with their photos and deletions"""
    refs = set(filter(None, bottle.request.query.get("refs", "").split(",")))
    fmt = bottle.request.query.get("fmt", "xota")
    spots = _export_spots(refs)
    day, call = time.strftime("%Y-%m-%d"), re.sub(r"[^A-Z0-9]", "", _call()) or "radio"
    if fmt == "gpx":
        body, name, mime = _gpx(spots), f"xota_{call}_{day}.gpx", "application/gpx+xml"
    else:
        body = json.dumps({"format": "xota-perso", "v": 1, "from": _call(), "made": _now(), "spots": spots},
                          ensure_ascii=False)
        name, mime = f"xota_{call}_{day}.xota", "application/json"
    bottle.response.content_type = mime
    bottle.response.set_header("Content-Disposition", f'attachment; filename="{name}"')
    return body


def _same(a, b):
    keys = ("name", "type", "lat", "lon", "note", "deleted")
    return all(a.get(k) == b.get(k) for k in keys)


def _plan(spots, incoming):
    """What an import does: [(action, theirs, mine)], action new | same | theirs | mine | conflict"""
    plan = []
    for t in incoming:
        ref = t.get("ref", "")
        m = spots.get(ref)
        if m is None:
            plan.append(("same" if t.get("deleted") else "new", t, None))
        elif _same(m, t) and bool(t.get("photo")) == os.path.exists(_photo_path(ref)):
            plan.append(("same", t, m))
        elif t.get("base") and t.get("base") == m.get("changed"):    # theirs was made from ours as it is: theirs
            plan.append(("theirs", t, m))
        elif m.get("base") and m.get("base") == t.get("changed"):    # ours was made from theirs as it is: ours
            plan.append(("mine", t, m))
        else:
            mine_dirty = m.get("changed", "") != m.get("base", "")
            if not mine_dirty:
                plan.append(("theirs" if t.get("changed", "") > m.get("changed", "") else "mine", t, m))
            elif t.get("changed", "") <= m.get("base", ""):
                plan.append(("mine", t, m))
            else:
                plan.append(("conflict", t, m))
    return plan


def _brief(s):
    if not s:
        return None
    return {k: s.get(k) for k in ("ref", "name", "type", "lat", "lon", "note", "changed", "changed_by", "deleted")}


@app.post('/api/fieldops/perso/import')
@paired_only
def perso_import():
    """The body: {"file": a .xota's JSON, "apply": false|true, "choices": {ref: "mine"|"theirs"|"both"}}. Without
    apply, the plan only (nothing written); with it, the places written, conflicts as chosen (mine when not)"""
    if bottle.request.content_length > IMPORT_MAX:
        return api_error(413, "The file is too big")
    try:
        req = json.loads(bottle.request.body.read(IMPORT_MAX + 1))
        f = req.get("file") or {}
        if f.get("format") != "xota-perso" or not isinstance(f.get("spots"), list):
            raise ValueError
        incoming = []
        for t in f["spots"]:
            if not REF_RE.fullmatch(str(t.get("ref", ""))):
                raise ValueError
            if not t.get("deleted"):
                t = dict(t, **_clean(t))
            incoming.append(t)
    except (ValueError, TypeError, AttributeError):
        return api_error(400, "Not a .xota file of this app")
    with _plock:
        spots = _load()
        plan = _plan(spots, incoming)
        if not req.get("apply"):
            return {"status": "ok", "from": f.get("from", ""), "made": f.get("made", ""),
                    "plan": [{"action": a, "theirs": _brief(t), "mine": _brief(m)} for a, t, m in plan]}
        choices = req.get("choices") or {}
        n = 0
        for a, t, m in plan:
            ref = t["ref"]
            if a == "conflict":
                c = choices.get(ref, "mine")
                if c == "both" and not t.get("deleted"):
                    t = dict(t, ref=_new_ref(spots), name=(t["name"] + " (" + (t.get("changed_by") or "?") + ")")[:NAME_MAX])
                    ref = t["ref"]
                elif c != "theirs":
                    continue
            elif a not in ("new", "theirs"):
                continue
            photo = t.pop("photo", None)
            t["base"] = t.get("changed", "")
            spots[ref] = t
            if t.get("deleted"):
                try:
                    os.remove(_photo_path(ref))
                except OSError:
                    pass
            elif photo and str(photo).startswith("data:image/jpeg;base64,"):
                try:
                    data = base64.b64decode(photo.split(",", 1)[1])
                    if len(data) <= PHOTO_MAX and data.startswith(b"\xff\xd8"):
                        os.makedirs(_path("xota_photos"), exist_ok=True)
                        _atomic(_photo_path(ref), data)
                except ValueError:
                    pass
            n += 1
        _save(spots)
    return {"status": "ok", "written": n}


# ---- The radio pack (.zip): all of XOTA from one radio for another with the same firmware. manifest.json says the
# firmware, the date, the callsign, and each file's size and SHA-256; an import checks them all before it writes, saves
# what was there first (FIELD_DIR/.xota_before_import.zip, one step back), takes the generated list only when newer,
# merges our places as a .xota does, and adds the photos and the XOTA activation logs it lacks. The map tiles go in only
# when asked: hundreds of MB, stored as they are (JPEG does not shrink).

import zipfile   # noqa: E402
try:
    import zlib  # noqa: E402,F401  (zipfile's deflate: images before level 3 have no zlib, apps.py)
    DEFLATE = zipfile.ZIP_DEFLATED
except ImportError:
    DEFLATE = zipfile.ZIP_STORED

PACK_TMP = ".xota_pack.zip"
BEFORE = ".xota_before_import.zip"
PACK_MAX = 4 * 1024 * 1024 * 1024


def _version():
    try:
        with open(settings.APP_VERSION) as f:
            return f.read().strip()
    except OSError:
        return ""


def _sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def _pack_files(parts):
    """[(name in the zip, path on the card)] of the parts asked: list, perso, photos, logs, tiles"""
    out = []
    if "list" in parts and os.path.isfile(_path("xota.tsv")):
        out.append(("xota.tsv", _path("xota.tsv")))
    if "perso" in parts and os.path.isfile(_path("xota_perso.json")):
        out.append(("xota_perso.json", _path("xota_perso.json")))
    if "photos" in parts and os.path.isdir(_path("xota_photos")):
        out += [("xota_photos/" + n, _path("xota_photos", n)) for n in sorted(os.listdir(_path("xota_photos")))
                if REF_RE.fullmatch(n[:-4]) and n.endswith(".jpg")]
    if "logs" in parts and os.path.isdir(_path("logs")):
        out += [("logs/" + n, _path("logs", n)) for n in sorted(os.listdir(_path("logs"))) if "_XOTA-" in n and n.endswith(".adi")]
    if "tiles" in parts and os.path.isdir(_path("tiles")):
        for z in TILE_LEVELS:
            for root, _, names in os.walk(_path("tiles", str(z))):
                rel = os.path.relpath(root, settings.FIELD_DIR).replace(os.sep, "/")
                out += [(rel + "/" + n, os.path.join(root, n)) for n in names if n.endswith(".jpg")]
    return out


@app.get('/api/fieldops/pack/sizes')
def pack_sizes():
    """What each part weighs: {part: [files, bytes]} (the tiles counted on demand: ?tiles=1)"""
    parts = ["list", "perso", "photos", "logs"] + (["tiles"] if bottle.request.query.get("tiles") else [])
    out = {}
    for p in parts:
        fs = _pack_files({p})
        out[p] = [len(fs), sum(os.path.getsize(x[1]) for x in fs)]
    out["perso_places"] = len([s for s in _load().values() if not s.get("deleted")])
    out["list_places"] = len(_xota_rows())
    return out


@app.get('/api/fieldops/pack')
def pack_export():
    """?parts=list,perso,photos,logs[,tiles]: the zip, made on the card then sent"""
    parts = set(bottle.request.query.get("parts", "list,perso,photos,logs").split(","))
    files = _pack_files(parts)
    manifest = {"format": "xota-pack", "v": 1, "firmware": _version(), "from": _call(), "made": _now(),
                "list_date": _stamp(_path("xota.tsv"))[0] if "list" in parts and _stamp(_path("xota.tsv")) else None,
                "files": {}}
    tmp = _path(PACK_TMP)
    try:
        with zipfile.ZipFile(tmp, "w") as z:
            for name, path in files:
                manifest["files"][name] = {"size": os.path.getsize(path), "sha256": _sha(path)}
                z.write(path, name, compress_type=zipfile.ZIP_STORED if name.endswith(".jpg") else DEFLATE)
            z.writestr("manifest.json", json.dumps(manifest, ensure_ascii=False, indent=1))
    except (OSError, RuntimeError) as e:
        try:
            os.remove(tmp)      # nothing half made left on the card
        except OSError:
            pass
        return api_error(500, "Can't make the pack: %s" % e)
    call = re.sub(r"[^A-Z0-9]", "", _call()) or "radio"
    r = bottle.static_file(PACK_TMP, root=settings.FIELD_DIR, download=f"xota_pack_{call}_{time.strftime('%Y-%m-%d')}.zip",
                           mimetype="application/zip")
    try:
        os.remove(tmp)   # open already: sent all the same, and no copy of the tiles left on the card
    except OSError:
        pass
    return r


NO_ZLIB = ("This pack is compressed and this radio's card image can't open it (no zlib): make the pack on a radio "
           "with the same card image, or write the newer image")


def _read_pack(path):
    """The zip checked: (zipfile, manifest), ValueError saying what is wrong"""
    try:
        z = zipfile.ZipFile(path)
        m = json.loads(z.read("manifest.json"))
    except (RuntimeError, NotImplementedError):
        raise ValueError(NO_ZLIB)
    except (zipfile.BadZipFile, KeyError, ValueError, OSError):
        raise ValueError("Not a pack of this app (no manifest)")
    if m.get("format") != "xota-pack":
        raise ValueError("Not a pack of this app")
    names = set(z.namelist()) - {"manifest.json"}
    if names != set(m.get("files", {})):
        raise ValueError("The pack is incomplete or has more than it says")
    for n, info in m["files"].items():
        if n.startswith("/") or ".." in n.split("/"):
            raise ValueError("A file out of place in the pack: " + n)
        h = hashlib.sha256()
        try:
            with z.open(n) as f:
                for b in iter(lambda: f.read(1 << 20), b""):
                    h.update(b)
        except (RuntimeError, NotImplementedError):
            raise ValueError(NO_ZLIB)
        if h.hexdigest() != info.get("sha256"):
            raise ValueError("Damaged in the pack: " + n)
    return z, m


def _pack_plan(z, m):
    files = m["files"]
    plan = {"from": m.get("from", ""), "made": m.get("made", ""), "firmware": m.get("firmware", ""),
            "same_firmware": m.get("firmware", "") == _version()}
    if "xota.tsv" in files:
        mine = _stamp(_path("xota.tsv"))
        plan["list"] = "replace" if not mine or (m.get("list_date") or 0) > mine[0] else "keep"
    if "xota_perso.json" in files:
        theirs = json.loads(z.read("xota_perso.json")).get("spots", {})
        incoming = [dict(s, photo=("xota_photos/" + r + ".jpg") in files) for r, s in theirs.items()]
        plan["perso"] = [{"action": a, "theirs": _brief(t), "mine": _brief(mm)} for a, t, mm in _plan(_load(), incoming)]
    plan["photos"] = len([n for n in files if n.startswith("xota_photos/")])
    plan["logs"] = len([n for n in files if n.startswith("logs/") and not os.path.exists(_path(*n.split("/")))])
    plan["tiles"] = len([n for n in files if n.startswith("tiles/")])
    return plan


@app.post('/api/fieldops/pack/import')
@paired_only
def pack_import():
    """A pack sent (multipart "file"): checked, its plan; ?apply=1 with "choices" (JSON, as a .xota's) writes it"""
    if bottle.request.content_length > PACK_MAX:
        return api_error(413, "The pack is too big")
    up = bottle.request.files.get("file")
    tmp = _path(".xota_pack_in.zip")
    if up is not None:
        up.save(tmp, overwrite=True)
    elif not os.path.exists(tmp):
        return api_error(400, "No pack sent")
    try:
        z, m = _read_pack(tmp)
    except ValueError as e:
        return api_error(400, str(e))
    with z:
        if not bottle.request.query.get("apply"):
            return dict(status="ok", **_pack_plan(z, m))
        if m.get("firmware", "") != _version() and not bottle.request.query.get("anyway"):
            return api_error(409, f"The pack comes from firmware {m.get('firmware') or '?'}, this radio has {_version() or '?'}")
        try:
            choices = json.loads(bottle.request.forms.get("choices") or "{}")
        except ValueError:
            choices = {}
        plan = _pack_plan(z, m)
        with _plock:
            # one step back: what is here now
            with zipfile.ZipFile(_path(BEFORE), "w") as b:
                for name, path in _pack_files({"list", "photos"}):
                    b.write(path, name)
                b.writestr("xota_perso.json", json.dumps({"format": "xota-perso", "v": 1, "spots": _load()}))
            files = m["files"]
            if plan.get("list") == "replace":
                _atomic(_path("xota.tsv"), z.read("xota.tsv"))
            spots, n = _load(), 0
            if "xota_perso.json" in files:
                theirs = json.loads(z.read("xota_perso.json")).get("spots", {})
                for a, t, mm in _plan(spots, [dict(s) for s in theirs.values()]):
                    ref = t["ref"]
                    if a == "conflict":
                        c = choices.get(ref, "mine")
                        if c == "both" and not t.get("deleted"):
                            new = _new_ref(spots)
                            t = dict(t, ref=new, name=(t["name"] + " (" + (t.get("changed_by") or "?") + ")")[:NAME_MAX])
                            pz = "xota_photos/" + ref + ".jpg"
                            if pz in files:
                                os.makedirs(_path("xota_photos"), exist_ok=True)
                                _atomic(_photo_path(new), z.read(pz))
                            ref = new
                        elif c != "theirs":
                            continue
                    elif a not in ("new", "theirs"):
                        continue
                    t["base"] = t.get("changed", "")
                    spots[ref] = t
                    pz = "xota_photos/" + t["ref"] + ".jpg"
                    if t.get("deleted"):
                        try:
                            os.remove(_photo_path(ref))
                        except OSError:
                            pass
                    elif pz in files:
                        os.makedirs(_path("xota_photos"), exist_ok=True)
                        _atomic(_photo_path(ref), z.read(pz))
                    n += 1
                _save(spots)
            for name in files:
                if name.startswith("logs/") or name.startswith("tiles/"):
                    dest = _path(*name.split("/"))
                    if not os.path.exists(dest):
                        os.makedirs(os.path.dirname(dest), exist_ok=True)
                        _atomic(dest, z.read(name))
        try:
            os.remove(tmp)
        except OSError:
            pass
    if plan["tiles"]:
        # the overview of the tiles come in (a download running makes it at its end); not _maps_spawn: a pause stays
        subprocess.Popen([settings.MAPS_CMD, "overview"], env=_maps_env(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL, start_new_session=True, close_fds=True)
    return {"status": "ok", "places": n, "list": plan.get("list", ""), "logs": plan["logs"], "tiles": plan["tiles"]}


@app.post('/api/fieldops/pack/undo')
@paired_only
def pack_undo():
    """The state before the last pack import, back"""
    if not os.path.exists(_path(BEFORE)):
        return api_error(404, "No import to undo")
    with _plock, zipfile.ZipFile(_path(BEFORE)) as b:
        names = b.namelist()
        if "xota.tsv" in names:
            _atomic(_path("xota.tsv"), b.read("xota.tsv"))
        if "xota_perso.json" in names:
            spots = json.loads(b.read("xota_perso.json")).get("spots", {})
            _save(spots)
        for n in names:
            if n.startswith("xota_photos/"):
                os.makedirs(_path("xota_photos"), exist_ok=True)
                _atomic(_path(*n.split("/")), b.read(n))
    os.remove(_path(BEFORE))
    return {"status": "ok"}


# ---- The Maps tab: the radio's offline maps, as its MAPS tile (x6100-maps, which the radio runs itself; the phone
# chooses the zone and follows it). The download runs on its own, whatever the page does; while the radio transmits
# it pauses (the GUI's .maps.tx).

import fcntl         # noqa: E402
import signal        # noqa: E402
import subprocess    # noqa: E402

MAPS_RADII = (10, 25, 50, 100, 200, 500)
MAPS_DETAILS = ("light", "normal", "fine")
ZONE_RE = re.compile(r"[0-9a-z+._-]{1,48}")


def _maps_env():
    return dict(os.environ, X6100_FIELD_DIR=settings.FIELD_DIR)


def _maps_running():
    try:
        with open(_path(".maps.lock")) as f:
            try:
                fcntl.flock(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
                return False
            except OSError:
                return True
    except OSError:
        return False


def _maps_progress():
    try:
        with open(_path(".maps.progress")) as f:
            d = json.loads(f.readline())
    except (OSError, ValueError):
        d = {}
    d["running"] = _maps_running()
    if not d["running"] and d.get("state") in ("run", "pause", "wait"):
        d["state"] = "stopped"          # a run that died (power off) left its last state
    d["paused"] = os.path.exists(_path(".maps.pause"))
    return d


def _maps_spawn(*args):
    """x6100-maps on its own: a session of its own, the web server not waiting for it"""
    for name in (".maps.pause", ".maps.tx"):
        try:
            os.remove(_path(name))
        except OSError:
            pass
    subprocess.Popen([settings.MAPS_CMD, *args], env=_maps_env(), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                     stderr=subprocess.DEVNULL, start_new_session=True, close_fds=True)


def _maps_num(name, lo, hi):
    try:
        v = float(bottle.request.params.get(name, ""))
    except ValueError:
        raise ValueError("no " + name)
    if not lo <= v <= hi:
        raise ValueError(name + " out of range")
    return v


@app.get('/api/fieldops/maps/plan')
def maps_plan():
    """What one radius takes round a point: {source, light_only, detail, free_mb, row}"""
    try:
        lat, lon = _maps_num("lat", -85, 85), _maps_num("lon", -180, 180)
        km = int(bottle.request.params.get("km", "25"))
        detail = bottle.request.params.get("detail", "normal")
        if km not in MAPS_RADII or detail not in MAPS_DETAILS:
            raise ValueError("radius or detail")
    except ValueError as e:
        return api_error(400, str(e))
    try:
        out = subprocess.run([settings.MAPS_CMD, "plan", "%.5f" % lat, "%.5f" % lon, "--km", str(km), "--detail", detail],
                             env=_maps_env(), capture_output=True, text=True, timeout=300).stdout
    except (OSError, subprocess.TimeoutExpired) as e:
        return api_error(500, "x6100-maps: %s" % e)
    res = {}
    for line in out.splitlines():
        head, _, body = line.partition(" ")
        if head == "src":
            res.update(json.loads(body))
        elif head == "row":
            res["row"] = json.loads(body)
        elif head == "error":
            return api_error(500, body)
    if "row" not in res:
        return api_error(500, "x6100-maps gave no answer")
    return res


@app.get('/api/fieldops/maps/progress')
def maps_progress():
    return _maps_progress()


@app.post('/api/fieldops/maps/get')
@paired_only
def maps_get():
    try:
        d = json.loads(bottle.request.body.read(4096) or b"{}")
        lat, lon, km, detail = float(d["lat"]), float(d["lon"]), int(d["km"]), str(d.get("detail", "normal"))
        if not (-85 <= lat <= 85 and -180 <= lon <= 180) or km not in MAPS_RADII or detail not in MAPS_DETAILS:
            raise ValueError
    except (ValueError, KeyError, TypeError):
        return api_error(400, "lat, lon, km and detail")
    if _maps_running():
        return api_error(409, "A download runs already")
    _maps_spawn("get", "%.5f" % lat, "%.5f" % lon, "--km", str(km), "--detail", detail)
    return {"status": "ok"}


@app.post('/api/fieldops/maps/pause')
@paired_only
def maps_pause():
    on = bool((bottle.request.json or {}).get("on"))
    if on and _maps_running():
        open(_path(".maps.pause"), "w").close()
    elif not on:
        try:
            os.remove(_path(".maps.pause"))
        except OSError:
            pass
    return _maps_progress()


@app.post('/api/fieldops/maps/stop')
@paired_only
def maps_stop():
    p = _maps_progress()
    if p["running"] and isinstance(p.get("pid"), int) and p["pid"] > 1:
        try:
            os.kill(p["pid"], signal.SIGTERM)
        except OSError:
            pass
    return {"status": "ok"}


@app.get('/api/fieldops/maps/zones')
def maps_zones():
    try:
        out = subprocess.run([settings.MAPS_CMD, "zones"], env=_maps_env(), capture_output=True, text=True, timeout=120).stdout
    except (OSError, subprocess.TimeoutExpired) as e:
        return api_error(500, "x6100-maps: %s" % e)
    if not out.startswith("ok "):
        return api_error(500, out.strip()[6:] or "x6100-maps gave no answer")
    return {"zones": json.loads(out[3:])}


@app.post('/api/fieldops/maps/zones/<zone>/update')
@paired_only
def maps_zone_update(zone):
    if not ZONE_RE.fullmatch(zone) or zone == "before":
        return api_error(400, "No such zone, or one made elsewhere")
    if _maps_running():
        return api_error(409, "A download runs already")
    _maps_spawn("update", zone)
    return {"status": "ok"}


@app.delete('/api/fieldops/maps/zones/<zone>')
@paired_only
def maps_zone_delete(zone):
    if not ZONE_RE.fullmatch(zone):
        return api_error(400, "No such zone")
    if _maps_running():
        return api_error(409, "Not while a download runs")
    out = subprocess.run([settings.MAPS_CMD, "delete", zone], env=_maps_env(), capture_output=True, text=True,
                         timeout=600).stdout.strip()
    if not out.startswith("ok "):
        return api_error(500, out[6:] or "x6100-maps gave no answer")
    files, mb = out[3:].split()
    return {"status": "ok", "files": int(files), "mb": int(mb)}
