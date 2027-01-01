"""Routes of the Bands, Digital modes, Time and Files pages, of the plain pages and of the static files.
They join the app of apps.py, which imports this module at its end."""

from datetime import datetime, timezone
try:
    import gzip
except ImportError:   # images built before python3-zlib was selected
    gzip = None
import functools
import json
import os
import re
import subprocess
import urllib.parse

import bottle

from . import freq_lists
from . import markers
from . import settings
from .apps import PACKAGE_DIR, api_error, app, display_call

STATIC_PATH = os.path.join(PACKAGE_DIR, "static")


# Bands and digital mode frequencies (Bands and Digital modes pages; freq_lists.py does the checks)

def json_list(items):
    """A JSON array: bottle makes JSON of dicts only."""
    bottle.response.content_type = 'application/json'
    return json.dumps(items)


def freq_list_change(change, *args, created=False):
    """Runs change(dbcon, ..., request JSON): {"status": "OK"} (201 for a new entry) or 400 with the reason."""
    try:
        data = bottle.request.json
    except ValueError:   # not JSON at all
        data = None
    try:
        found = change(*args, data)
    except freq_lists.Invalid as e:
        return api_error(400, str(e))
    if found is False:
        return api_error(404, "No such frequency")
    if created:
        bottle.response.status = 201
    return {"status": "OK"}


def band_tx(lo, hi):
    """Whether the radio transmits somewhere in [lo, hi] Hz, as the GUI's band_use has it (src/cfg_socket.cpp: HF, the
    transverters that are on); HF alone when the GUI does not answer. For the TX shift on the Bands page."""
    reply = display_call({"cmd": "band_use", "lo": lo, "hi": hi})
    if reply and reply.get("t") == "band_use":
        return reply.get("use") == 2
    return freq_lists.hf_tx(lo, hi)


@app.get('/api/markers/calling')
def calling_marks():
    """Only the GUI knows the resolved plan and the licence and location filters."""
    bottle.response.set_header('Cache-Control', 'no-store')
    reply = display_call({"cmd": "calling_marks_get"})
    if not isinstance(reply, dict) or reply.get("t") != "calling_marks":
        return api_error(503, "Calling marks unavailable")
    reply.pop("t")
    return reply


# The editor stages changes locally. A single save compares both snapshots
# on the GUI thread. CSV preview has no write path to the radio.
@app.post('/api/markers/preview')
def preview_markers():
    try:
        return {"rows": markers.from_csv(bottle.request.json)}
    except ValueError as exc:
        return api_error(400, str(exc))


def marker_snapshot(cmd):
    reply = display_call(cmd)
    if not isinstance(reply, dict):
        return api_error(503, "Radio GUI not reachable")
    if reply.get("t") != "markers":
        message = reply.get("err", "Could not read markers")
        return api_error(409 if message.startswith("Markers changed") else 503, message)
    try:
        markers.check(reply.get("rows"))
    except ValueError:
        return api_error(502, "Invalid marker list from radio")
    if type(reply.get("region")) is not int or reply["region"] not in (1, 2, 3):
        return api_error(502, "Invalid region from radio")
    return reply


@app.get('/api/markers.csv')
@app.get('/api/markers')
@app.put('/api/markers')
def marker_list():
    bottle.response.set_header('Cache-Control', 'no-store')
    snapshot = marker_snapshot({"cmd": "markers_get"})
    if snapshot.get("t") != "markers":
        return snapshot
    rows, region = snapshot["rows"], snapshot["region"]
    if bottle.request.path.endswith(".csv"):
        bottle.response.content_type = 'text/csv; charset=UTF-8'
        bottle.response.set_header('Content-Disposition', 'attachment; filename="markers.csv"')
        return markers.to_csv(rows)
    if bottle.request.method == 'PUT':
        # Compare the editor's visible snapshot first, then have the GUI
        # compare the full list and region atomically before committing.
        try:
            data = bottle.request.json
            if not isinstance(data, dict) or type(data.get("region")) is not int:
                raise ValueError("Reload the marker editor before saving")
            if data["region"] != region or markers.check(data.get("before")) != markers.visible(rows, region):
                return api_error(409, "Markers changed. Reload before saving")
            merged = markers.replace_visible(rows, region, data.get("rows"))
        except ValueError as exc:
            return api_error(400, str(exc))
        saved = marker_snapshot({"cmd": "markers_set", "region": region, "before": rows, "rows": merged})
        if saved.get("t") != "markers":
            return saved
        rows = saved["rows"]
    visible = markers.visible(rows, region)
    return {"rows": visible, "region": region, "hidden": len(rows) - len(visible),
            "limit": markers.LIMIT, "colours": markers.COLOURS}


@app.get('/api/bands')
def bands_get(dbcon):
    return json_list(freq_lists.bands(dbcon))


@app.put('/api/bands')
def bands_add(dbcon):
    return freq_list_change(functools.partial(freq_lists.add_band, band_tx=band_tx), dbcon, created=True)


@app.post('/api/bands/<band_id:int>')
def bands_set(band_id, dbcon):
    return freq_list_change(functools.partial(freq_lists.update_band, band_tx=band_tx), dbcon, band_id)


@app.delete('/api/bands/<band_id:int>')
def bands_remove(band_id, dbcon):
    freq_lists.delete_band(dbcon, band_id)
    return {"status": "OK"}


@app.get('/api/digital_modes')
def freqs_get(dbcon):
    return json_list(freq_lists.digital_modes(dbcon))


@app.get('/api/digital_modes/lists')
def freqs_keyboard():
    """What the band keys of PSK, Olivia and JTTY step through, as the GUI has it (src/digi_freqs.c): the band plan in
    use ("plan", "region") and "lists", by type, of [Hz, 1 for the user's own]. Only the GUI knows its region and its
    built-in lists"""
    reply = display_call({"cmd": "digi_lists"})
    if not reply or reply.get("t") != "digi_lists":
        return api_error(503, "Radio GUI not reachable")
    reply.pop("t", None)
    return reply


@app.put('/api/digital_modes')
def freqs_add(dbcon):
    return freq_list_change(freq_lists.add_digital_mode, dbcon, created=True)


@app.post('/api/digital_modes/<mode_id:int>')
def freqs_set(mode_id, dbcon):
    return freq_list_change(freq_lists.update_digital_mode, dbcon, mode_id)


@app.delete('/api/digital_modes/<mode_id:int>')
def freqs_remove(mode_id, dbcon):
    freq_lists.delete_digital_mode(dbcon, mode_id)
    return {"status": "OK"}


# Static files, plain pages and the file browser

@app.get('/static/<filepath:path>')
def static_files(filepath):
    # The radio's WiFi is slow: send static files gzipped and let the browser keep them
    response = bottle.static_file(filepath, root=STATIC_PATH)
    if isinstance(response, bottle.HTTPError) or response.status_code != 200:
        return response
    response.set_header('Cache-Control', 'max-age=86400')
    # A JPEG or a PNG is compressed already: gzip would only cost the radio its time and a copy in memory
    if gzip and 'gzip' in bottle.request.headers.get('Accept-Encoding', '') \
            and not filepath.lower().endswith(('.jpg', '.jpeg', '.png')):
        if filepath not in _gzip_cache:
            with open(os.path.join(STATIC_PATH, filepath), 'rb') as f:
                _gzip_cache[filepath] = gzip.compress(f.read())
        response.body.close()
        response.body = _gzip_cache[filepath]
        response.set_header('Content-Encoding', 'gzip')
        response.set_header('Content-Length', str(len(response.body)))
    return response


_gzip_cache = {}


@app.get('/')
@app.get('/<view:re:bands|digital_modes|markers|time>')
def plain_page(view='index'):
    """Pages that are only their template: the data comes from the API."""
    return bottle.template(view)


def secret_places():
    """The files and folders of the DATA partition that hold secrets (apps.py, SECRET_HIDDEN): the keys of the
    Wavelog, eQSL, GMA and Field pages, the Zello account and developer key, SVXConnect's keys and certificates (all of its
    pki/ folder), the SvxLink repeater's folder, the DMR and EchoLink passwords, the copy of the WiFi passwords, the SSH host keys
    and root's SSH files made at each power-off and the Bluetooth link keys (backups/: backup.tgz, bluetooth.tgz), an
    uploaded backup while it waits for Restore (its WiFi passwords) and the WiFi networks a restore replaced"""
    private = ("wavelog.conf", "eqsl.conf", "eqsl.state", "gma.conf", "gma.state", "qrz.conf", "hota.conf", "wwff.conf")
    files = [os.path.join(settings.FIELD_DIR, n + tmp) for n in private for tmp in ("", ".tmp")]
    files += [settings.WFVIEW_CONF + tmp for tmp in ("", ".tmp")]
    files += [os.path.join(settings.ZELLO_DIR, n + tmp) for n in ("account.conf", "private_key.pem")
              for tmp in ("", ".tmp")]
    files += [os.path.join(settings.DMR_DIR, "password" + tmp) for tmp in ("", ".tmp")]
    folders = [os.path.dirname(settings.WRL_KEY), os.path.join(settings.FIELD_DIR, "wrl-private"),
               os.path.join(settings.FILEBROWSER_PATH, "backups"), settings.BACKUP_WORK,
               os.path.join(settings.BACKUP_SAFETY, "wifi"), os.path.join(settings.SVX_DIR, "pki"), settings.NODE_DIR, os.path.join(settings.FILEBROWSER_PATH, "sdr"),
               settings.ECHOLINK_DIR]
    return files, folders


def same(a, b):
    try:
        return os.path.samefile(a, b)
    except OSError:
        return False


def secret_file(path, places=None):
    """path is one of secret_places, or in one of its folders. Told by the file itself, not by its name: the DATA
    partition is FAT, where WAVELOG.CONF and the short name WAVELO~1.CON open wavelog.conf too"""
    files, folders = places or secret_places()
    if any(same(path, f) for f in files):
        return True
    d = path
    while True:
        if any(same(d, f) for f in folders):
            return True
        up = os.path.dirname(d)
        if up == d:
            return False
        d = up


@app.get('/files/')
@app.get('/files/<filepath:path>')
@app.get('/files/<filepath:path>/')   # kept for old links: the route above takes the slash too
def file_browser(filepath=''):
    """The DATA partition (FILEBROWSER_PATH): a folder lists its entries, a file is downloaded.
    Nothing outside it: no '..' above it, no absolute path. A file that holds a secret (secret_file) is listed
    without a link and never sent."""
    root = os.path.abspath(settings.FILEBROWSER_PATH)
    target = os.path.abspath(os.path.join(root, filepath.lstrip('/')))
    if os.path.commonpath([root, target]) != root or filepath.startswith('/'):
        raise bottle.HTTPError(403, 'Access denied.')
    places = secret_places()
    if os.path.isfile(target) and secret_file(target, places):
        raise bottle.HTTPError(403, 'This file holds passwords or keys the radio keeps to itself: it is not '
                                    'downloaded here. The pages that use them say only whether one is set.')
    if os.path.isfile(target):
        os.sync()   # what the GUI has just written, complete
        response = bottle.static_file(os.path.relpath(target, root), root=root, download=True)
        response.set_header('Cache-Control', 'private, no-cache, no-store')
        return response
    try:
        names = sorted(os.listdir(target))
    except OSError:
        raise bottle.HTTPError(404, 'Not found')
    folders = {n for n in names if os.path.isdir(os.path.join(target, n))}
    files = [n for n in names if n not in folders]
    return bottle.template('files', dirs=[n for n in names if n in folders], files=files, href=urllib.parse.quote,
                           locked={n for n in files if secret_file(os.path.join(target, n), places)})


# Time page: the radio clock (set by hand or by NTP) and its timezone (/etc/localtime)

ZONE_NAME = re.compile(r'[A-Za-z0-9_+-]+(/[A-Za-z0-9_+-]+)*')    # Europe/Rome, Etc/GMT+1: no '..', no '/' first
NTP_SERVER = re.compile(r'[A-Za-z0-9][A-Za-z0-9.:-]{0,252}')     # name or address, never an ntpdate option


def time_request():
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    return data if isinstance(data, dict) else {}


@app.get('/api/get_time')
def clock_get():
    return {"server_time": datetime.now(timezone.utc).isoformat()}


def clock_from_ntp(server):
    if not isinstance(server, str) or not NTP_SERVER.fullmatch(server):
        return api_error(400, "Invalid NTP server address")
    try:
        r = subprocess.run(["ntpdate", "-u", server], capture_output=True, timeout=20)
    except subprocess.TimeoutExpired:
        return api_error(500, "NTP update timeout")
    except OSError as e:
        return api_error(500, f"NTP update failed: {e}")
    if r.returncode != 0:
        return api_error(500, "NTP update failed: " + r.stderr.decode(errors="replace"))
    return {"status": "success", "msg": "NTP update successful"}


@app.post('/api/update_time')
def clock_set():
    """update_mode "ntp" with server_address, or "manual" with manual_time "YYYY-MM-DD HH:MM:SS" (radio local time)."""
    data = time_request()
    how = data.get("update_mode")
    if not how:
        return api_error(400, "update_mode is required")
    if how == "ntp":
        return clock_from_ntp(data.get("server_address"))
    if how != "manual":
        return api_error(400, f"unknown update_mode: {how}")
    when = data.get("manual_time")
    if not when:
        return api_error(400, "manual_time is required")
    try:
        when = datetime.strptime(when, "%Y-%m-%d %H:%M:%S")
        subprocess.run(["date", "-s", when.strftime("%Y-%m-%d %H:%M:%S")], check=True)
    except (TypeError, ValueError, OSError, subprocess.SubprocessError) as e:
        return api_error(500, f"Failed to set manual time: {e}")
    return {"status": "success", "msg": "Server time updated manually"}


@app.get('/api/get_timezone')
def zone_get():
    """The zone name of the /etc/localtime link ("Etc/UTC", "Europe/Rome")."""
    path = os.path.realpath(settings.LOCALTIME)
    if not os.path.exists(path):
        return api_error(500, f"Failed to fetch timezone: {settings.LOCALTIME} is missing")
    marker = "/posix/" if "/posix/" in path else "/zoneinfo/"
    return {"timezone": path.rpartition(marker)[2]}


@app.post('/api/set_timezone')
def zone_set():
    zone = time_request().get("timezone")
    if not zone:
        return api_error(400, "Timezone is required")
    target = os.path.join(settings.ZONEINFO, str(zone))
    if not (isinstance(zone, str) and ZONE_NAME.fullmatch(zone) and os.path.isfile(target)):
        return api_error(400, f"Invalid timezone: {zone}")
    tmp = settings.LOCALTIME + ".new"
    try:   # a new link renamed over the old one: never a moment without /etc/localtime
        if os.path.lexists(tmp):
            os.remove(tmp)
        os.symlink(target, tmp)
        os.replace(tmp, settings.LOCALTIME)
    except OSError as e:
        return api_error(500, f"Failed to set timezone: {e}")
    return {"status": "success", "msg": "Timezone updated successfully"}


@app.get('/keys')
def keys_page():
    return bottle.template('keys')


@app.get('/api/keys')
@app.post('/api/keys')
def key_assignments():
    bottle.response.set_header('Cache-Control', 'no-store')
    read = bottle.request.method == 'GET'
    cmd = {"cmd": "keys_get"}
    if not read:
        try:
            data = bottle.request.json
        except ValueError:
            data = None
        if isinstance(data, dict) and set(data) == {"reset"} and data["reset"] is True:
            cmd = {"cmd": "keys_reset"}
        elif (isinstance(data, dict) and set(data) == {"name", "val"} and
              isinstance(data["name"], str) and re.fullmatch(r"[a-z0-9_]{1,24}", data["name"]) and
              type(data["val"]) is int and 0 <= data["val"] <= 255):
            cmd = dict(data, cmd="keys_set")
        else:
            return api_error(400, "Invalid key assignment")
    reply = display_call(cmd)
    if not isinstance(reply, dict) or not reply:
        return api_error(503, "Radio GUI not reachable")
    if reply.pop("t", None) != ("keys" if read else "ok"):
        return api_error(409, reply.get("err", "Rejected by the radio"))
    return reply if read else {"status": "OK"}
