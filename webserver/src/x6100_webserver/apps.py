from datetime import datetime
try:
    import gzip
    import zlib
except ImportError:   # images built before python3-zlib was selected (gzip needs it)
    gzip = zlib = None
import base64
import binascii
import csv
import fcntl
import glob
import hashlib
import io
import ipaddress
import json
import mmap
import os
import re
import secrets
import shutil
import signal
import socket
import sqlite3
import subprocess
import tarfile
import tempfile
import threading
import time
import urllib.parse
import zipfile

import bottle

from . import ghostnet_web
from . import settings
from . import sites
from . import smartcw
from . import wireguard

app = bottle.Bottle()   # the configurator pages and their API

# Reads that hand out what is the owner's own, taken only by its own names as the changes are: the Files page serves
# /mnt (the Winlink mail, the logs; not the files with the keys and passwords, config_pages.secret_file), the Backup
# download can hold the WiFi passwords, and the Winlink logs your mail's subjects and gateways
HOST_ONLY_READS = ("/api/wfview", "/api/markers", "/api/station", "/files/", "/api/backup/download", "/api/winlink/logs",
                   "/api/field/wrl", "/api/field/activation", "/api/network/wifi", "/api/eqsl", "/api/field/gma", "/uploads")
# Reads sent as a POST (a form with the selection), with no secret in them: by any name, as the GET reads are (the
# QSOs and the pictures are on the pages by any name). The cross-site check still applies
POST_READS = ("/logs/export", "/api/gallery/zip")


def host_refused():
    msg = not_own_name("by another name a page from another site could do the same through your browser")
    if bottle.request.path.startswith("/api/"):   # the pages show the msg of an API's answer
        return bottle.HTTPResponse(json.dumps({"status": "error", "msg": msg}), 403,
                                   {"Content-Type": "application/json"})
    return bottle.HTTPError(403, msg)


def via_funnel():
    """The request came from the internet through Tailscale Funnel: tailscaled sets this header on every one of
    those and drops one a browser sent, so a request from the LAN or the tailnet never has it (#58)"""
    return bottle.request.get_header(sites.FUNNEL_HEADER) is not None


def funnel_refused():
    msg = ("The radio's web pages are not on the internet: open them on the radio's own network or over Tailscale. "
           "Tailscale Funnel only carries the Panel and the Screen page (Remote > Tailscale)")
    if bottle.request.path.startswith("/api/"):
        return bottle.HTTPResponse(json.dumps({"status": "error", "msg": msg}), 403,
                                   {"Content-Type": "application/json"})
    return bottle.HTTPError(403, msg)


@app.hook('before_request')
def refuse_other_sites():
    """A request that changes something, sent by a page from another site (a form a browser on the
    LAN was made to submit): refused. The radio's own pages send none of these headers, or their own
    host. Browsers mark the request with Sec-Fetch-Site, older ones only with Origin.
    A site that points a name of its own at the radio (DNS rebinding) sends that name as Host and Origin
    alike and passes this: a change, and a read of HOST_ONLY_READS, needs one of the radio's own names
    (local_host_ok) as well. Before, the Wavelog page sent the key and Files handed it out by any name (audit C08).
    A request from the internet through Tailscale Funnel is refused whatever it asks, also a page: these pages have
    no login, and a funnel made by hand (tailscale funnel 80) would hand anyone the settings, the Files page with
    the keys, Backup restore and the updates. A Funnel name is a *.ts.net name and passed the name check (#58).
    The page's port counts too (review of #105): Pat's mailbox is on port 8080 of the same names, opens a received
    message's attachments there and shows the names of its files as they came, so a script in a message could run
    on Pat's page. What such a page sends without asking first passed: a form's POST (an update bundle, an older
    signed one too, Go back to the previous version, Upgrade, the uploads). A change sent as JSON, a PUT or a DELETE
    the browser asks for first (CORS), which these pages never allow"""
    req = bottle.request
    if via_funnel():
        raise funnel_refused()
    write = req.method not in ("GET", "HEAD", "OPTIONS")
    change = write and req.path not in POST_READS
    if (change or req.path.startswith(HOST_ONLY_READS)) and not local_host_ok():
        raise host_refused()
    if not write:
        return
    if req.headers.get("Sec-Fetch-Site", "") == "cross-site":
        bottle.abort(403, "Cross-site request refused")
    origin = req.headers.get("Origin", "")
    if origin and not sites.origin_ok(origin, req.headers.get("Host", "")):   # "null" (a file:// page) too
        bottle.abort(403, "Cross-site request refused")


PACKAGE_DIR = os.path.dirname(os.path.abspath(__file__))
bottle.TEMPLATE_PATH.append(os.path.join(PACKAGE_DIR, "views"))


def read_param(name):
    """A text setting of the radio from params.db (callsign, qth), "" when missing."""
    try:
        con = sqlite3.connect(f"file:{settings.DB_PATH}?mode=ro", uri=True)
        try:
            row = con.execute("SELECT val FROM params WHERE name = ?", (name,)).fetchone()
        finally:
            con.close()
    except sqlite3.Error:
        return ""
    return str(row[0]) if row and row[0] else ""


def read_callsign():
    """Callsign from params.db for the page header, "" when missing."""
    return read_param("callsign")


def smartcw_link():
    """SmartCW's page (smartcw.py) for the menu, by the name this page was opened by: "" while it does not run or
    SmartCW is not plugged in (most radios never have one). Plain http on its own port, also from a page opened by
    https: a link in a new tab is no mixed content"""
    host = request_host()
    if not settings.SMARTCW_PORT or not host or not smartcw.smartcw_iface():
        return ""
    return f"http://{f'[{host}]' if ':' in host else host}:{settings.SMARTCW_PORT}/"


bottle.BaseTemplate.defaults.update(callsign=read_callsign, request=bottle.request, smartcw_link=smartcw_link)


# DX cluster routes
#
# Same file and format as the radio GUI (src/cluster/client.c): "host=..."
# and "port=..." lines are the server in use, "server=name|host|port" lines
# the saved ones. The GUI reloads the server when the file changes: it is always replaced whole
# (replace_file), so a save within the same 2 s of FAT's mtime is seen by its new inode.
# Filters and alerts are more lines: filter_modes=CW,SSB,DIG,AMFM, filter_bands=40,20,
# filter_activity=POTA,SOTA,WWBOTA,HOTA,WWFF, max_age=MIN, skip_spotters=A,B,
# filter_spotter_dxcc=PA,ON (spots heard in these countries: the GUI drops the others as they come in),
# alert=PATTERN|bands|mode, alert_popup=0|1, alert_beep=0|1.

CLUSTER_DEFAULT_HOST = "dxfun.com"
# Used while cluster.conf has no server= lines (keep in sync with src/cluster/client.c)
CLUSTER_DEFAULT_SERVERS = [
    ("DXFUN", "dxfun.com", 8000),
    ("VE7CC", "dxc.ve7cc.net", 23),
    ("W3LPL", "dxc.w3lpl.net", 7373),
    ("K1TTT", "k1ttt.net", 7373),
    ("NC7J", "dxc.nc7j.com", 7373),
    ("W1NR", "dxc.w1nr.net", 23),
    ("WA9PIE", "dxc.wa9pie.net", 8000),
    ("K4ZR", "k4zr.no-ip.org", 7300),
    ("DB0SUE", "db0sue.de", 8000),
    ("GB7DJK", "gb7djk.dxcluster.net", 7300),
    ("AE5E", "dxspots.com", 23),
    ("HamQTH", "hamqth.com", 7300),
    ("IZ7AUH", "dx.iz7auh.net", 8000),
    ("ON0DXK", "on0dxk.dyndns.org", 8000),
    ("N2WQ", "dxc.n2wq.com", 7300),
]
CLUSTER_DEFAULT_PORT = 8000
CLUSTER_MAX_SERVERS = 16
CLUSTER_MAX_ALERTS = 50
CLUSTER_MODES = ["CW", "SSB", "DIG", "AMFM"]
# The GUI's cluster bands (src/cluster/spots.c), as cluster.conf has them: the number in the name, 70 for 70 cm
CLUSTER_BANDS = [160, 80, 60, 40, 30, 20, 17, 15, 12, 10, 8, 6, 4, 2, 70]
CLUSTER_ACTIVITY = ["POTA", "SOTA", "WWBOTA", "HOTA", "WWFF"]   # the GUI's cluster_act_names
# Written by the radio GUI: pattern|freq_hz|HH:MM of the last spot that matched
CLUSTER_ALERTS_SEEN = "/tmp/cluster_alerts_seen"
# Written by the radio GUI (src/dialog_cluster.c link_write): state|host:port|text, its APP Cluster status line
CLUSTER_LINK = "/tmp/cluster_link"
CLUSTER_LINK_SETTLE_S = 6   # the GUI looks at cluster.conf every 2 s: a change older than this was seen
CLUSTER_LOGIN_RE = re.compile(r"[A-Za-z0-9/-]{1,15}")   # the GUI's cluster_config_login(): else the station's call
# filter_spotter_dxcc: up to 16 prefixes (the GUI's SPOTTER_DXCC_MAX), each standing for its country in cty.dat
CLUSTER_SPOTTER_DXCC_RE = re.compile(r"([A-Z0-9/]{1,6}(,[A-Z0-9/]{1,6}){0,15})?")


def read_cluster_conf():
    """Returns (host, port, servers): the server in use and [(name, host, port)]."""
    host, port, servers = CLUSTER_DEFAULT_HOST, CLUSTER_DEFAULT_PORT, []
    try:
        with open(settings.CLUSTER_CONF, errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        lines = []
    for line in lines:
        if line.startswith("host=") and line[5:]:
            host = line[5:]
        elif line.startswith("port="):
            m = re.match(r"\s*[+-]?\d+", line[5:])  # atoi()
            if m and 0 < int(m.group()) < 65536:
                port = int(m.group())
        elif line.startswith("server="):
            parts = line[7:].split("|")
            if len(parts) == 3 and parts[0] and parts[1] and parts[2].isdigit() and 0 < int(parts[2]) < 65536:
                servers.append((parts[0], parts[1], int(parts[2])))
    if not servers:
        servers = list(CLUSTER_DEFAULT_SERVERS)
    if (host, port) not in [(h, p) for _, h, p in servers]:
        servers.append((host, host, port))
    return host, port, servers


def read_cluster_options():
    """Filters and alerts of cluster.conf (same rules as the GUI: missing = no filter)."""
    opts = {"modes": list(CLUSTER_MODES), "bands": [], "activity": [], "max_age": 0, "skip": "", "spotter_dxcc": "", "alerts": [],
            "popup": False, "beep": False, "enabled": True, "login": ""}
    try:
        with open(settings.CLUSTER_CONF, errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        lines = []
    for line in lines:
        if line.startswith("filter_modes="):
            modes = [m.strip().upper() for m in line[13:].split(",")]
            modes = [m for m in CLUSTER_MODES if m in modes]
            opts["modes"] = modes or list(CLUSTER_MODES)
        elif line.startswith("filter_bands="):
            bands = {int(b) for b in re.findall(r"\d+", line[13:])}
            opts["bands"] = [b for b in CLUSTER_BANDS if b in bands]
        elif line.startswith("filter_activity="):
            act = [a.strip().upper() for a in line[16:].split(",")]
            opts["activity"] = [a for a in CLUSTER_ACTIVITY if a in act]
        elif line.startswith("max_age="):
            m = re.match(r"\s*[+-]?\d+", line[8:])  # atoi()
            opts["max_age"] = int(m.group()) if m and 0 < int(m.group()) < 1440 else 0
        elif line.startswith("skip_spotters="):
            opts["skip"] = line[14:]
        elif line.startswith("filter_spotter_dxcc="):
            opts["spotter_dxcc"] = line[20:]
        elif line.startswith("alert_popup="):
            opts["popup"] = line[12:].strip() not in ("", "0")
        elif line.startswith("alert_beep="):
            opts["beep"] = line[11:].strip() not in ("", "0")
        elif line.startswith("enabled="):   # the GUI: atoi() != 0, missing = on
            m = re.match(r"\s*[+-]?\d+", line[8:])
            opts["enabled"] = not m or int(m.group()) != 0
        elif line.startswith("login="):
            opts["login"] = line[6:].strip() if CLUSTER_LOGIN_RE.fullmatch(line[6:].strip()) else ""
        elif line.startswith("alert=") or line.startswith("alert_off="):   # alert_off: kept, not used
            on = line.startswith("alert=")
            parts = line[6 if on else 10:].split("|")
            if len(parts) == 3 and parts[0].strip() and len(opts["alerts"]) < CLUSTER_MAX_ALERTS:
                opts["alerts"].append({"pattern": parts[0].strip(), "bands": parts[1], "mode": parts[2].strip().upper(), "enabled": on})
    return opts


def cluster_option_lines(opts):
    lines = []
    if set(opts["modes"]) != set(CLUSTER_MODES):
        lines.append("filter_modes=" + ",".join(opts["modes"]))
    if opts["bands"] and set(opts["bands"]) != set(CLUSTER_BANDS):
        lines.append("filter_bands=" + ",".join(str(b) for b in opts["bands"]))
    if opts["activity"]:
        lines.append("filter_activity=" + ",".join(opts["activity"]))
    if opts["max_age"]:
        lines.append(f"max_age={opts['max_age']}")
    if opts["skip"]:
        lines.append("skip_spotters=" + opts["skip"])
    if opts["spotter_dxcc"]:
        lines.append("filter_spotter_dxcc=" + opts["spotter_dxcc"])
    for a in opts["alerts"]:
        lines.append(f"{'alert' if a.get('enabled', True) else 'alert_off'}={a['pattern']}|{a['bands']}|{a['mode']}")
    lines.append(f"alert_popup={int(opts['popup'])}")
    lines.append(f"alert_beep={int(opts['beep'])}")
    lines.append(f"enabled={int(opts['enabled'])}")
    if opts["login"]:
        lines.append("login=" + opts["login"])
    return lines


# One configuration file change at a time: two requests at once read the same list, wrote the
# same temporary name and one of the edits was lost (audit A12). Held around read, change and replace
config_lock = threading.RLock()   # cluster_update() holds it around write_cluster_conf()


def replace_file(path, write, mode=0o644, ready=None, **kw):
    """The file written whole through a unique temporary name next to it, then put in place in one step. ready():
    called with the new file on the card, just before that step, which it stops by raising"""
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path), prefix=os.path.basename(path) + ".", suffix=".tmp")
    try:
        os.chmod(tmp, mode)
        with os.fdopen(fd, "w", **kw) as f:
            write(f)
            f.flush()
            os.fsync(f.fileno())   # /mnt is FAT on the SD card, as the GUI does
        if ready:
            ready()
        os.replace(tmp, path)
    except BaseException:
        try:
            os.remove(tmp)
        except OSError:
            pass
        raise
    # The rename on the card too, as the GUI does for channels.json (channel_list.c): FAT writes the folder out
    # later, and a power cut in between could leave the old file after the page said Saved
    try:
        dfd = os.open(os.path.dirname(path) or ".", os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(dfd)
        finally:
            os.close(dfd)
    except OSError:
        pass


def write_cluster_conf(host, port, servers, opts=None):
    def write(f):
        f.write(f"host={host}\nport={port}\n")
        for name, h, p in servers:
            f.write(f"server={name}|{h}|{p}\n")
        for line in cluster_option_lines(opts):
            f.write(line + "\n")
    with config_lock:
        if opts is None:
            opts = read_cluster_options()  # keep the filters and alerts
        replace_file(settings.CLUSTER_CONF, write)


def cluster_alerts_seen():
    seen = {}
    try:
        with open(CLUSTER_ALERTS_SEEN, errors="replace") as f:
            for line in f.read().splitlines():
                parts = line.split("|")
                if len(parts) == 3 and parts[1].isdigit():
                    seen[parts[0]] = f"{int(parts[1]) / 1000:.1f} kHz {parts[2]}Z"
    except OSError:
        pass
    return seen


def cluster_state():
    host, port, servers = read_cluster_conf()
    opts = read_cluster_options()
    seen = cluster_alerts_seen()
    for a in opts["alerts"]:
        a["seen"] = seen.get(a["pattern"], "")
    return {"host": host, "port": port,
            "servers": [{"name": n, "host": h, "port": p} for n, h, p in servers],
            "filters": {"modes": opts["modes"], "bands": opts["bands"], "activity": opts["activity"], "max_age": opts["max_age"], "skip": opts["skip"],
                        "spotter_dxcc": opts["spotter_dxcc"]},
            "alerts": opts["alerts"], "popup": opts["popup"], "beep": opts["beep"],
            "enabled": opts["enabled"], "login": opts["login"],
            "options": {"modes": CLUSTER_MODES, "bands": CLUSTER_BANDS, "activity": CLUSTER_ACTIVITY}}  # what this firmware has


def cluster_error(status, msg):
    bottle.response.status = status
    return {"status": "error", "msg": msg}


def cluster_save(host, port, servers, opts=None):
    try:
        write_cluster_conf(host, port, servers, opts)
    except OSError as e:
        return cluster_error(500, f"Can't save: {e}")
    return cluster_state()


def cluster_update(change):
    """Reads the cluster configuration, lets change(host, port, servers, opts) alter servers and
    opts in place and writes it back, all under config_lock: two requests that read the same
    list and each wrote its own kept one of the two changes (audit B13). change() returns an
    error response, (host, port) to switch to, or None."""
    with config_lock:
        host, port, servers = read_cluster_conf()
        opts = read_cluster_options()
        r = change(host, port, servers, opts)
        if isinstance(r, dict):
            return r
        if isinstance(r, tuple):
            host, port = r
        return cluster_save(host, port, servers, opts)


# wfview LAN server. The password stays out of responses, Files and backups.
@app.route('/wfview')
def wfview():
    return bottle.template('wfview')


def wfview_config():
    try:
        with open(settings.WFVIEW_CONF, encoding="ascii") as f:
            values = dict(line.rstrip("\n").split("=", 1) for line in f)
    except (OSError, ValueError):
        return False, "", ""
    user = values.get("user", "")
    password = values.get("password", "")
    if not re.fullmatch(r"[!-~]{1,16}", user):
        user = ""
    if not re.fullmatch(r"[!-~]{8,16}", password):
        password = ""
    return bool(values.get("enabled") == "1" and user and password), user, password


@app.get('/api/wfview')
def get_wfview():
    enabled, user, password = wfview_config()
    return {"enabled": enabled, "user": user, "password_set": bool(password)}


@app.post('/api/wfview')
def set_wfview():
    data = bottle.request.json
    if not isinstance(data, dict) or not isinstance(data.get("enabled"), bool):
        bottle.response.status = 400
        return {"status": "error", "msg": "Choose whether to enable the server"}
    enabled = data["enabled"]
    user, password = data.get("user", ""), data.get("password", "")
    if (not isinstance(user, str) or not re.fullmatch(r"[!-~]{0,16}", user)
            or not isinstance(password, str) or (password and not re.fullmatch(r"[!-~]{8,16}", password))):
        bottle.response.status = 400
        return {"status": "error", "msg": "Use 1–16 characters for the user and 8–16 for the password, ASCII without spaces"}
    path = settings.WFVIEW_CONF
    try:
        with open(path + ".lock", "a") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            _, old_user, old_password = wfview_config()
            if "user" not in data:
                user = old_user
            password = password or old_password
            if enabled and not (user and password):
                bottle.response.status = 400
                return {"status": "error", "msg": "Set a user name and password before enabling wfview"}
            fd = os.open(path + ".tmp", os.O_WRONLY | os.O_CREAT | os.O_TRUNC | os.O_NOFOLLOW, 0o600)
            with os.fdopen(fd, "w", encoding="ascii") as f:
                f.write(f"enabled={int(enabled)}\nuser={user}\npassword={password}\n")
            os.replace(path + ".tmp", path)
    except OSError:
        bottle.response.status = 500
        return {"status": "error", "msg": "Could not save wfview settings"}
    return get_wfview()


# TCI server routes
# Same file and format as the radio GUI (src/tci_server.c): enabled=0|1, port=, trust=operate|view, tx_confirm=0|1
# (a client on the network asks on the radio's screen before it transmits; on in a file from before)
TCI_DEFAULTS = {"enabled": "1", "port": "50001", "trust": "operate", "tx_confirm": "1"}


def read_tci_conf():
    conf = dict(TCI_DEFAULTS)
    try:
        with open(settings.TCI_CONF, errors="replace") as f:
            for line in f:
                key, sep, val = line.rstrip("\r\n").partition("=")
                if sep and key in conf:
                    conf[key] = val
    except OSError:
        pass
    try:
        port = int(conf["port"])
    except ValueError:
        port = int(TCI_DEFAULTS["port"])
    return {"enabled": conf["enabled"] == "1", "port": port, "trust": "view" if conf["trust"] == "view" else "operate",
            "tx_confirm": conf["tx_confirm"].strip() != "0"}


@app.route('/tci')
def tci():
    return bottle.template('tci')


# Browser remote (src/remote_server.c): the page is views/remote.html, the radio serves the screen
# and takes the keys on its own WebSocket port; the conf file is shared like the TCI one
REMOTE_DEFAULTS = {"enabled": "1", "port": "50002"}


def read_remote_conf():
    conf = dict(REMOTE_DEFAULTS)
    try:
        with open(settings.REMOTE_CONF, errors="replace") as f:
            for line in f:
                key, sep, val = line.rstrip("\r\n").partition("=")
                if sep and key in conf:
                    conf[key] = val
    except OSError:
        pass
    try:
        port = int(conf["port"])
    except ValueError:
        port = int(REMOTE_DEFAULTS["port"])
    return {"enabled": conf["enabled"] == "1", "port": port}


def write_remote_conf(enabled, port):
    tmp = settings.REMOTE_CONF + ".tmp"
    with open(tmp, "w") as f:
        f.write("enabled=%d\nport=%d\n" % (1 if enabled else 0, port))
    os.replace(tmp, settings.REMOTE_CONF)


def remote_state():
    r = read_remote_conf()
    t = read_tci_conf()
    r.update({"tci_enabled": t["enabled"], "tci_port": t["port"]})
    if not local_host_ok():   # the radio takes a page's sockets by these names only (src/tci_ws.c): say so
        r["name_refused"] = not_own_name("by another name the radio does not take its connection, as a page from "
                                         "another site could make your browser connect the same way")
    ts = tailscale_status()   # Funnel on (#58): the Panel's address on the internet, for "Use away from home"
    if ts.get("state") == "running" and ts.get("funnel") == "on" and ts.get("public", "").startswith("https://"):
        r["funnel_url"] = ts["public"]
    return r


@app.route('/remote')
def remote():
    return bottle.template('remote')


# The Panel page (views/panel.html): the radio worked natively over the same WebSocket
@app.route('/panel')
def panel():
    return bottle.template('panel')


# The apps' pages (the Apps menu, from OlivLoze's fork): the radio's WeFax, FT8 and JS8 apps from the browser, over
# the Panel's socket (src/remote_server.c). The radio decodes, answers and saves on its own; a page shows and commands.
#
# The WeFax app's stations as src/wefax_window.c lists them (stations[]: tools/apps_web checks that these are the
# same), by their published frequency: the app tunes WEFAX_CENTER_HZ under it, in USB
WEFAX_CENTER_HZ = 1500
WEFAX_SAME_HZ = 50       # SAME_STATION_HZ: a channel this close to a station is that station
WEFAX_STATIONS = (
    ("DWD (DE)", (("DDH3", 3855000, "night"), ("DDK3", 7880000, "day and night"), ("DDK6", 13882500, "day"))),
    ("Northwood (UK)", (("GYA", 2618500, ""), ("GYA", 4610000, ""), ("GYA", 8040000, ""), ("GYA", 11086500, ""))),
    ("Athens (GR)", (("SVJ4", 4481000, ""), ("SVJ4", 8105000, ""))),
    ("Boston (US)", (("NMF", 4235000, "night"), ("NMF", 6340500, ""), ("NMF", 9110000, ""),
                     ("NMF", 12750000, "day"))),
    ("New Orleans (US)", (("NMG", 4317900, "night"), ("NMG", 8503900, ""), ("NMG", 12789900, ""),
                          ("NMG", 17146400, "day"))),
    ("Pt. Reyes (US)", (("NMC", 4346000, "night"), ("NMC", 8682000, ""), ("NMC", 12786000, ""),
                        ("NMC", 17151200, "day"), ("NMC", 22527000, "day"))),
    ("Kodiak (US)", (("NOJ", 2054000, "night"), ("NOJ", 4298000, ""), ("NOJ", 8459000, ""),
                     ("NOJ", 12412500, "day"))),
    ("Honolulu (US)", (("KVM70", 9982500, ""), ("KVM70", 11090000, ""), ("KVM70", 16135000, ""),
                       ("KVM70", 23331500, "day"))),
)


def wefax_channel_name(name):
    """A channel's name as the WeFax app lists it (channel_name in src/wefax_window.c): what follows WEFAX and its
    separators, all of it when nothing does, without '#'"""
    return (name[5:].lstrip(" -_:./#") or name).replace("#", "")


def wefax_stations():
    """What the app's Freq. list holds: its stations, then the channels whose name starts with WEFAX (APP >
    Channels, the Memories page) that are not one of them, under Channels. [[group, [[name, Hz, note]]]]"""
    groups = [[g, [list(s) for s in st]] for g, st in WEFAX_STATIONS]
    known = [s[1] for _, st in WEFAX_STATIONS for s in st]
    own = []
    for c in channels_state()["channels"]:
        f = c["frequency"] + WEFAX_CENTER_HZ
        if c["name"][:5].upper() != "WEFAX" or f > 0x7FFFFFFF or any(abs(k - f) <= WEFAX_SAME_HZ for k in known):
            continue
        own.append([wefax_channel_name(c["name"]), f, ""])
    if own:
        groups.append(["Channels", own])
    return groups


def js_value(v):
    """v as JavaScript in a page's script: JSON, "<" escaped, so a name with "</script>" in it stays text"""
    return json.dumps(v).replace("<", "\\u003c")


@app.route('/wefax')
def wefax_page():
    return bottle.template('wefax', stations=js_value(wefax_stations()))


# The FT8 page: the callsign and the locator for its map and its QSO's messages (the radio sends the rest)
@app.route('/ft8')
def ft8_page():
    return bottle.template('ft8', me=js_value(read_callsign() or ""), grid=js_value(read_param("qth") or ""))


# The JS8 page: the callsign and the locator, as FT8's
@app.route('/js8')
def js8_page():
    return bottle.template('js8', me=js_value(read_callsign() or ""), grid=js_value(read_param("qth") or ""))


# The country of a call for the apps' pages (their flags and distances): AD1C's cty.dat as the radio reads it
# (src/dxcc.c), /mnt/cty.dat first so a newer one put on the card counts here too, then the image's; the last is the
# source tree's (a server on a PC). Sent whole, compact, and looked up in the page as dxcc_lookup does (app_wall.js):
# {"e": [[name, primary prefix, lat, lon]], "p": {prefix: e}, "x": {whole call: e}}, lon east positive (cty.dat's is
# west). From OlivLoze's fork
CTY_PATHS = ("/mnt/cty.dat", "/usr/share/x6100/cty.dat",
             os.path.join(PACKAGE_DIR, "..", "..", "..", "third-party", "cty", "cty.dat"))
CTY_SHORT = {"Fed. Rep. of Germany": "Germany", "United States": "USA", "European Russia": "Russia",
             "Republic of Korea": "South Korea", "DPR of Korea": "North Korea", "United Arab Emirates": "UAE",
             "Slovak Republic": "Slovakia", "Czech Republic": "Czechia", "Bosnia-Herzegovina": "Bosnia",
             "Dem. Rep. of the Congo": "DR Congo", "Republic of the Congo": "Congo",
             "Republic of South Sudan": "South Sudan", "Antigua & Barbuda": "Antigua", "Trinidad & Tobago": "Trinidad",
             "Turks & Caicos Islands": "Turks & Caicos", "St. Kitts & Nevis": "St. Kitts",
             "Sov Mil Order of Malta": "SMOM", "UK Base Areas on Cyprus": "UK Cyprus"}   # short_name in src/dxcc.c
_cty = {"key": None, "json": None, "gz": None}


def cty_table(text):
    """parse() in src/dxcc.c: eight ':'-ended fields, then the prefixes up to ';' (split at commas and spaces),
    "=CALL" a whole call, what follows a ( [ < { ~ cut off. The primary prefix counts only where it is listed, as
    there. A whole call listed under two entities (4U1A and a few more of the UN's): the first here, either one
    there (its binary search)"""
    ents, pfx, exact = [], {}, {}
    for block in text.split(";"):
        f = block.split(":", 8)
        if len(f) < 9:
            break                   # a truncated file: what came before it
        try:
            lat, lon = float(f[4]), -float(f[5])
        except ValueError:
            lat = lon = 0.0
        e, name, prim = len(ents), f[0].strip(), f[7].strip()
        ents.append([CTY_SHORT.get(name, name), prim[1:] if prim.startswith("*") else prim, lat, lon])
        for a in re.split(r"[,\s]+", f[8]):
            whole = a.startswith("=")
            a = re.split(r"[(\[<{~]", a[whole:], maxsplit=1)[0]
            if a:
                (exact if whole else pfx).setdefault(a, e)
    return {"e": ents, "p": pfx, "x": exact}


@app.get('/api/dxcc')
def dxcc_table():
    path = next((p for p in CTY_PATHS if os.path.exists(p)), None)
    if not path:
        raise bottle.HTTPError(404, "No cty.dat on the radio")
    key = (path, os.path.getmtime(path))
    if _cty["key"] != key:
        with open(path, encoding="latin-1") as f:
            _cty["json"] = json.dumps(cty_table(f.read()), separators=(",", ":")).encode()
        _cty["gz"] = gzip.compress(_cty["json"]) if gzip else None
        _cty["key"] = key
    bottle.response.content_type = "application/json"
    bottle.response.set_header("Cache-Control", "max-age=3600")
    if _cty["gz"] and "gzip" in bottle.request.headers.get("Accept-Encoding", ""):
        bottle.response.set_header("Content-Encoding", "gzip")
        return _cty["gz"]
    return _cty["json"]


# Tailscale Funnel (#58): the Panel and the Screen page for the internet, written at the start into a folder in RAM
# (settings.FUNNEL_DIR) with the files they load. tailscaled serves them itself, path by path
# (rootfs/usr/sbin/x6100-tailscale, which lists the same files): no request from the internet reaches this server
FUNNEL_FILES = ("favicon.ico", "css/base.css", "css/siimple-icons.css", "js/jquery-3.7.1.min.js",
                "js/radio_link.js", "js/radio_session.js", "img/flags.png")


FUNNEL_NAME = re.compile(r"[a-z0-9]([a-z0-9-]*[a-z0-9])?(\.[a-z0-9]([a-z0-9-]*[a-z0-9])?)+")


def funnel_name():
    """The radio's name on the internet, <name>.<tailnet>.ts.net, as x6100-tailscale had it from tailscaled; "" while
    there is none (Tailscale off, or not up yet at boot)"""
    name = tailscale_status().get("name", "").rstrip(".").lower()
    return name if FUNNEL_NAME.fullmatch(name) else ""


def funnel_render(out_dir, name=""):
    """The two pages with funnel=True (funnel_base.html: no menu, no callsign, nothing of the configurator; their
    sockets at wss://<name>/ws/remote and /ws/tci, which their Content-Security-Policy names when name is known),
    and the files, written whole into a new folder that then takes out_dir's place: a page of an older start never
    mixes with files of this one. A page that loads a file tailscaled does not serve is said in the log.
    Each file's time is 0 (1970), which tailscaled's file server (Go's) takes for none: no Last-Modified, which told
    anyone on the internet, paired or not, when the radio last started (it writes them then), and no 304 for a page
    a browser kept from an older version (#58). So a browser loads them whole at each visit, over the radio's own
    connection. A time fixed per version would keep the 304s, but none comes with the package (the updater writes
    its files at the install), and with any fixed time a browser keeps a page unasked for a tenth of its age (its
    heuristic freshness), past an update too"""
    tmp = out_dir + ".new"
    shutil.rmtree(tmp, ignore_errors=True)
    for sub in ("css", "js", "img"):
        os.makedirs(os.path.join(tmp, "static", sub), mode=0o755)
    for view in ("panel", "remote"):
        html = bottle.template(view, funnel=True, funnel_host=name if FUNNEL_NAME.fullmatch(name) else "")
        loads = set(re.findall(r'(?:src|href)="/static/([^"?]+)', html))
        if loads - set(FUNNEL_FILES):
            raise ValueError(f"{view}.html loads {', '.join(sorted(loads - set(FUNNEL_FILES)))}, which Funnel does not "
                             "serve: add it to FUNNEL_FILES here and in x6100-tailscale")
        with open(os.path.join(tmp, view + ".html"), "w") as f:
            f.write(html)
    for name in FUNNEL_FILES:
        shutil.copyfile(os.path.join(PACKAGE_DIR, "static", name), os.path.join(tmp, "static", name))
    for dirpath, _, files in os.walk(tmp):
        os.chmod(dirpath, 0o755)
        for name in files:
            os.chmod(os.path.join(dirpath, name), 0o644)
            os.utime(os.path.join(dirpath, name), (0, 0))
    old = out_dir + ".old"
    shutil.rmtree(old, ignore_errors=True)
    if os.path.isdir(out_dir):
        os.replace(out_dir, old)
    os.replace(tmp, out_dir)
    shutil.rmtree(old, ignore_errors=True)


@app.get('/api/remote')
def remote_get():
    return remote_state()


@app.post('/api/remote')
def remote_set():
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    if not isinstance(data, dict):
        return api_error(400, "Invalid request")
    cur = read_remote_conf()
    enabled = data.get("enabled", cur["enabled"])
    port = data.get("port", cur["port"])
    if not isinstance(enabled, bool) or not isinstance(port, int) or isinstance(port, bool) or not 1024 <= port <= 65535:
        return api_error(400, "Invalid value")
    try:
        write_remote_conf(enabled, port)
    except OSError as e:
        return api_error(500, "Can't save: %s" % e)
    return remote_state()


# Firmware update: x6100-update on the radio does the work (check, download, verify, install,
# rollback); the page shows its status and starts a job in a thread

update_lock = threading.Lock()
update_job = {"running": False, "what": "", "result": ""}
UPDATE_CMD = "/usr/sbin/x6100-update"
UPDATE_MAX_BYTES = 64 * 1024 * 1024


def update_run(args, timeout=1800):
    try:
        r = subprocess.run([UPDATE_CMD] + args, capture_output=True, text=True, timeout=timeout)
        lines = r.stdout.strip().splitlines()
        return lines[-1] if lines else f"error exit code {r.returncode}"
    except (OSError, subprocess.SubprocessError) as e:
        return f"error {e}"


def update_json(args):
    out = update_run(args, timeout=60)
    try:
        return json.loads(out)
    except ValueError:
        return {"error": out[6:] if out.startswith("error ") else out}


def update_job_run(what, args):
    result = update_run(args)
    with update_lock:
        update_job.update(running=False, result=result)
    if what == "install" and len(args) > 1 and os.path.basename(args[1]).startswith("upload-"):
        try:
            os.remove(args[1])      # the uploaded bundle is staged and applied: not needed again
        except OSError:
            pass


def update_reserve(what):
    """The one job at a time, taken before anything is done for it; None, or the 409 response."""
    with update_lock:
        if update_job["running"]:
            return api_error(409, "An update is already running")
        update_job.update(running=True, what=what, result="")
    return None


def update_release():
    with update_lock:
        update_job["running"] = False


def update_launch(args):
    """Runs the reserved job in its thread"""
    threading.Thread(target=update_job_run, args=(update_job["what"], args), daemon=True).start()
    return get_update()


def update_start(what, args):
    return update_reserve(what) or update_launch(args)


@app.route('/update')
def update_page():
    return bottle.template('update')


@app.get('/api/update')
def get_update():
    st = update_json(["status"])
    with update_lock:
        st["job"] = dict(update_job)
    return st


@app.get('/api/update/check')
def check_update():
    return update_json(["check"])


@app.post('/api/update/upgrade')
def start_upgrade():
    return update_start("upgrade", ["upgrade"])


@app.post('/api/update/rollback')
def start_rollback():
    return update_start("rollback", ["rollback"])


@app.post('/api/update/upload')
def upload_update():
    """A bundle file (multipart field "file"): saved on the DATA partition and installed."""
    upload = bottle.request.files.get("file")
    if upload is None:
        return api_error(400, "No file")
    if not upload.raw_filename.endswith(".tar.gz"):
        return api_error(400, "Not an update bundle (.tar.gz)")
    # The job is taken before the file is written, and every upload has a file of its own: a
    # second upload wrote over the one shared path while the accepted job had not opened it yet,
    # was told "already running", and the job installed the second bundle (audit B08)
    err = update_reserve("install")
    if err:
        return err
    dest = "/mnt/update/upload-%s.tar.gz" % secrets.token_hex(4)
    try:
        os.makedirs("/mnt/update", exist_ok=True)
        size = 0
        with open(dest + ".part", "wb") as f:
            while True:
                chunk = upload.file.read(1 << 20)
                if not chunk:
                    break
                size += len(chunk)
                if size > UPDATE_MAX_BYTES:
                    raise ValueError("Larger than 64 MB")
                f.write(chunk)
        os.replace(dest + ".part", dest)
    except BaseException as e:
        update_release()
        try:
            os.remove(dest + ".part")
        except OSError:
            pass
        if isinstance(e, ValueError):
            return api_error(413, str(e))
        raise
    return update_launch(["install", dest])


# Tailscale (rootfs/usr/sbin/x6100-tailscale): its supervisor keeps a status file, the page reads it;
# the switch and Log out run the helper, which only starts or signals the supervisor and returns
TAILSCALE_CMD = "/usr/sbin/x6100-tailscale"
TAILSCALE_STATUS = "/run/tailscale/status"
TAILSCALE_CONF = "/mnt/tailscale.conf"


def tailscale_status():
    st = {"state": "off", "text": "Off"}
    try:
        with open(TAILSCALE_STATUS) as f:
            for line in f:
                k, sep, v = line.rstrip("\n").partition("=")
                if sep:
                    st[k] = v
    except OSError:
        pass
    try:
        with open(TAILSCALE_CONF) as f:
            lines = [line.strip() for line in f]
        st["enabled"] = "enabled=1" in lines
        st["funnel_wanted"] = "funnel=1" in lines   # Funnel (#58): the setting; "funnel" is what the supervisor made of it
    except OSError:
        st["enabled"] = st["funnel_wanted"] = False
    return st


@app.route('/tailscale')
def tailscale_page():
    return bottle.template('tailscale')


# The radio's own names (#105). Beyond its addresses, localhost, the hostname, <hostname>.local and its Tailscale
# names: <hostname>.<domain> for each domain its network gives it (the DHCP domain and search list, which
# NetworkManager writes to resolv.conf for the connections that are up), and the names the owner lists on the
# Network page (a name in the owner's own DNS, a reverse proxy's). A site that points a name of its own at the radio
# (DNS rebinding) has no page at either: the domain is the radio's own network's, the list the owner's. A domain
# that is a public suffix on its own (nl, co.uk: anyone may register x6100.nl) does not count. The radio's sockets
# (src/tci_ws.c) and Pat's mailbox (tools/pat, 0001) read the same two files and take the same names
RESOLV_CONF = "/etc/resolv.conf"        # on the radio a link to NetworkManager's /run/NetworkManager/resolv.conf
OWN_NAMES_CONF = "/mnt/own_names.conf"  # one name per line, written by the Network page
OWN_NAMES_MAX = 8
# Single names routers give their networks that stay out of the public DNS (lan, home and the others are never
# delegated, internal is ICANN's for private networks): <hostname>.lan counts. Any other single name has a top-level
# domain's shape (nl, box), and x6100.<it> could be anyone's
PRIVATE_DOMAINS = ("lan", "home", "localdomain", "internal", "intranet", "corp", "private")
# A country's second level, where anyone registers names (co.uk, com.au, or.jp): <one of these>.<two letters> is a
# public suffix alone. The Public Suffix List is not on the radio: these are its common shapes
REGISTRY_LABELS = ("ac", "co", "com", "edu", "go", "gob", "gouv", "gov", "gv", "ltd", "mil", "ne", "net", "nom", "or",
                   "org", "plc", "sch")
# A DNS name in lower case: labels of letters, digits and '-' (not first or last), the last one with a letter (so
# no address in any of its forms: 10.1, 0x7f.1)
DNS_NAME_RE = re.compile(r"(?=.{1,253}\Z)([a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?\.)*(?=[a-z0-9-]*[a-z])"
                         r"[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?")
NAMES_FILE_MAX = 4096   # the most read of resolv.conf and own_names.conf, in whole lines (as src/tci_ws.c)
file_cache = {}


def file_lines(path):
    """The whole lines of a small file, at most NAMES_FILE_MAX bytes (a line cut there is left out, so no word of it
    is taken cut short), read again only when the file changed (its inode, size or time: NetworkManager and
    replace_file put a new file in place); [] without it"""
    try:
        st = os.stat(path)
        key = (st.st_ino, st.st_size, st.st_mtime_ns)
        hit = file_cache.get(path)
        if hit and hit[0] == key:
            return hit[1]
        with open(path, "rb") as f:
            data = f.read(NAMES_FILE_MAX)
            if len(data) == NAMES_FILE_MAX and f.read(1):
                data = data[:data.rfind(b"\n") + 1]
    except OSError:
        return []
    lines = data.decode(errors="replace").split("\n")
    file_cache[path] = (key, lines)
    return lines


def public_suffix(name):
    """A name that is a public suffix on its own, under which anyone may register one: a top-level domain's shape
    (a single name) or a country's second level (co.uk)"""
    labels = name.split(".")
    return len(labels) == 1 or (len(labels) == 2 and len(labels[1]) == 2 and labels[0] in REGISTRY_LABELS)


def network_domains():
    """The domains the radio's network gives it, from resolv.conf's search and domain lines, lower case: those that
    are no public suffix alone, and the private single names (PRIVATE_DOMAINS)"""
    found = []
    for line in file_lines(RESOLV_CONF):
        words = line.split()
        if words and words[0] in ("search", "domain"):
            for d in words[1:]:
                d = d.lower().rstrip(".")
                if (d in PRIVATE_DOMAINS or (DNS_NAME_RE.fullmatch(d) and not public_suffix(d))) and d not in found:
                    found.append(d)
    return found


def listed_names():
    """The names the owner added on the Network page (OWN_NAMES_CONF: a name, the first word, on each line), lower
    case"""
    names = []
    for line in file_lines(OWN_NAMES_CONF):
        words = line.split()
        n = words[0].lower().rstrip(".") if words else ""
        if n and not n.startswith("#") and n not in names:
            names.append(n)
    return names


def own_names():
    """The radio's own DNS names but the hostname alone and the Tailscale ones, lower case: <hostname>.local,
    <hostname>.<domain> for the network's domains, and the listed names"""
    name = socket.gethostname().lower()
    names = [name + ".local"] + [f"{name}.{d}" for d in network_domains()]
    return names + [n for n in listed_names() if n not in names]


def request_host():
    """The name or address the page was opened by (the Host header's), lower case, without port and trailing dot"""
    return sites.host_name(bottle.request.get_header("Host"))


def local_host_ok():
    """The page opened by an address or by one of the radio's own names (own_names). A page from another site that
    points its own name at the radio (DNS rebinding) passes the cross-site guard: every change (refuse_other_sites),
    the Files page and the Backup download, Tailscale's login link (which would put the radio on that site's
    tailnet) and the list of SSH keys only by these names. Pat's mailbox on port 8080 takes the same names
    (tools/pat). MagicDNS's short name too, which is the tailnet's name for the radio: x6200-1 while the tailnet
    still has the machine of an earlier card image as x6200. Never a request from the internet through Tailscale
    Funnel: its name is a *.ts.net name too (#58)"""
    return not via_funnel() and name_ok(request_host())


def name_ok(host):
    """local_host_ok's names, host as request_host gives it: also for SmartCW's page on a port of its own
    (smartcw.py), which reads its requests without bottle"""
    try:
        ipaddress.ip_address(host)
        return True
    except ValueError:
        pass
    if host in ("localhost", socket.gethostname().lower()) or host.endswith(".ts.net") or host in own_names():
        return True
    tailnet = tailscale_status().get("name", "").lower()
    return bool(tailnet) and host == tailnet.split(".")[0]


def radio_address():
    """The radio's address on the network the request came from, "" when not known (a request through a proxy on
    the radio itself: Tailscale's, the https sockets')"""
    peer = bottle.request.environ.get("REMOTE_ADDR", "")
    try:
        ip = ipaddress.ip_address(peer)
        if ip.is_loopback:
            return ""
        with socket.socket(socket.AF_INET6 if ip.version == 6 else socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect((peer, 9))   # sends nothing: the route only, and the address it leaves from
            return s.getsockname()[0]
    except (ValueError, OSError):
        return ""


def own_name_error(name):
    """Why a name (lower case) can't be listed as one of the radio's own, "" when it can"""
    if "*" in name:
        return f"{name}: no wildcards, one whole name"
    try:
        ipaddress.ip_address(name)
        return f"{name}: an address, and the radio's addresses count already"
    except ValueError:
        pass
    if not DNS_NAME_RE.fullmatch(name):
        return f"{name}: not a DNS name (letters, digits, '-' and dots)"
    if public_suffix(name):
        return f"{name}: give the whole name with its domain, as x6100.example.nl"
    return ""


def not_own_name(why):
    """A refusal's text for a page opened by another name (#105): the name it was opened by, the names that work
    (the Tailscale name only while Tailscale runs) and where to add that name if it is the owner's own. Only then:
    a site that points a name of its own at the radio can open the radio's own pages by it, this text and all, and
    then ask the owner to add it"""
    host = request_host()
    addr = radio_address()
    works = [f"its address ({addr})" if addr else "its address"] + own_names()
    ts = tailscale_status()
    if ts.get("state") == "running":
        works.append(f"its Tailscale name ({ts['name'].lower()})" if ts.get("name") else "its Tailscale name")
    text = (f"This page was opened as {host}, which is not one of the radio's own names" if host else
            "This page was opened without a name") + f": {why}. Open it by {', '.join(works[:-1])} or {works[-1]}"
    if host and not own_name_error(host):
        text += (f". If {host} is a name your own DNS server or reverse proxy gives the radio, add it to Other "
                 "names on System > Network, opened by one of those: never a name a web site or a message asks for")
    return text


@app.get('/api/tailscale')
def get_tailscale():
    st = tailscale_status()
    if not local_host_ok():
        st.pop("url", None)
        st.pop("funnel_url", None)   # the admin console's link that allows Funnel: the login's kind of link
    return st


# The actions, as the helper's arguments: Funnel (#58) only writes its setting, the supervisor follows it
TAILSCALE_ACTIONS = {"on": ["on"], "off": ["off"], "logout": ["logout"], "funnel_on": ["funnel", "on"],
                     "funnel_off": ["funnel", "off"]}


@app.post('/api/tailscale')
def set_tailscale():
    action = (bottle.request.json or {}).get("action")
    if action not in TAILSCALE_ACTIONS:
        return api_error(400, "action: on, off, logout, funnel_on or funnel_off")
    try:
        r = subprocess.run([TAILSCALE_CMD] + TAILSCALE_ACTIONS[action], capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.SubprocessError) as e:
        return api_error(500, f"Tailscale: {e}")
    if r.returncode != 0:
        msg = (r.stderr.strip().splitlines() or [f"exit code {r.returncode}"])[-1]
        return api_error(500, "Tailscale: " + (msg[6:] if msg.startswith("error ") else msg))
    return tailscale_status()


@app.get('/wireguard')
def wireguard_page():
    return bottle.template('wireguard')


@app.get('/api/wireguard')
def get_wireguard():
    with wireguard.LOCK:
        return wireguard.status()


@app.post('/api/wireguard')
def set_wireguard():
    body = bottle.request.json
    action = body.get("action") if isinstance(body, dict) else None
    with wireguard.LOCK:
        try:
            if action in ("save", "forget"):
                if os.path.exists(settings.WG_ENABLED) or os.path.exists(settings.WG_FLAGS):
                    return api_error(409, "Turn WireGuard off before changing the configuration")
                if action == "save":
                    text = body.get("config")
                    wireguard.parse(text)
                    os.makedirs(os.path.dirname(settings.WG_CONF), mode=0o700, exist_ok=True)
                    replace_file(settings.WG_CONF, lambda f: f.write(text), mode=0o600, encoding="utf-8")
                elif os.path.isfile(settings.WG_CONF):
                    os.remove(settings.WG_CONF)
            elif action == "on":
                if not os.path.isfile(settings.WG_CONF):
                    return api_error(400, "Save a WireGuard configuration first")
                if not os.access(settings.WG_CMD, os.X_OK):
                    return api_error(409, "Install a card image with WireGuard support")
                if not os.path.exists(settings.WG_FLAGS):
                    wireguard.up()
                    try:
                        replace_file(settings.WG_ENABLED, lambda f: f.write("on\n"), mode=0o600)
                    except OSError:
                        wireguard.down()
                        raise
            elif action == "off":
                wireguard.down()
                if os.path.isfile(settings.WG_ENABLED):
                    os.remove(settings.WG_ENABLED)
            else:
                return api_error(400, "Choose save, on, off or forget")
        except wireguard.ConfigError as e:
            return api_error(400, str(e))
        except subprocess.SubprocessError:
            return api_error(500, "WireGuard could not change the tunnel. Check the endpoint, network and routes.")
        except (OSError, UnicodeError):
            return api_error(500, "Could not read or write the WireGuard settings or run the network tools")
        return wireguard.status()


# Winlink (rootfs/usr/sbin/x6100-winlink): Pat and the modem (ardopcf, Mercury's x6x00-mercury or XARA) under a
# supervisor that keeps a status file. The page writes the settings (/mnt/winlink.conf), hands a new password to the
# helper on stdin (it goes to the root filesystem, where these pages never read it back) and runs the helper to apply
# them and to turn it on or off
WINLINK_CMD = "/usr/sbin/x6100-winlink"
WINLINK_STATUS = "/run/winlink/status"
WINLINK_RADIO = "/run/winlink/radio"                  # the GUI's (src/winlink.c), while a modem is on its socket
WINLINK_RADIO_FRESH = 15                              # s: older is from a GUI that is gone
WINLINK_CONF = "/mnt/winlink.conf"
WINLINK_PASSWORD = "/var/lib/winlink/password"
WINLINK_PROGRAMS = ("/usr/bin/pat", "/usr/bin/ardopcf")
WINLINK_VERITYRF = "/usr/bin/verityrf"
WINLINK_XARA = "/usr/bin/xara"                        # not on a radio updated from before it
WINLINK_MERCURY_CURRENT = "/usr/bin/x6x00-mercury-current"   # Mercury Current (#432): not on a radio without it
# mercury_version= (#432, as x6100-winlink's MERCURY_VERSIONS): Legacy, the one the releases had and the default, or
# Current. Changed through the helper only (x6100-winlink mercury): it restarts Pat and Mercury for it under the
# session lock and puts it back when the new one does not start, which may take this long (WINLINK_MERCURY_WAIT, s)
WINLINK_MERCURY_VERSIONS = {"legacy": "1.9.25", "current": "1.9.27"}
WINLINK_MERCURY_WAIT = 200
WINLINK_PORT = 8080                                   # Pat's mailbox
WINLINK_CALL_RE = re.compile(r"[A-Z0-9]{3,12}(-[0-9]{1,2})?")   # as x6100-winlink checks them
WINLINK_LOCATOR_RE = re.compile(r"[A-Ra-r]{2}[0-9]{2}[A-Xa-x]{2}")
WINLINK_BANDWIDTHS = (200, 500, 1000, 2000)           # ARDOP's, the widest Pat may use (as x6100-winlink's)
WINLINK_SAVED_MODEMS = ("ardop", "mercury", "xara")         # the modem= choice (as x6100-winlink's), ardop the default
WINLINK_MODEMS = (*WINLINK_SAVED_MODEMS, "verityrf", "data2g")
WINLINK_VARA_MODEMS = ("mercury", "xara")             # remembered VARA HF choices (varahf_modem=)
WINLINK_MERCURY_BANDWIDTHS = (500, 2300, 2750)        # Mercury's, VARA's three (as x6100-winlink's), 2300 the default
WINLINK_XARA_BANDWIDTHS = (500, 2300, 2750)           # XARA's, VARA HF's own three, 2300 the default
# after_call= (#336): the radio after a connection from APP > Mail's gateway list, back where it was (the default, also
# with no such line) or left on the gateway's frequency. The GUI's to act on (x6100-winlink-mail status): no restart
WINLINK_AFTER_CALL = ("back", "stay")
winlink_lock = threading.Lock()                       # one change at a time: Off may take 20 s


def winlink_conf():
    conf = {"enabled": "0", "mycall": "", "locator": "", "bandwidth": "500", "modem": "ardop",
            "mercury_bandwidth": "2300", "xara_bandwidth": "2300", "vara_licence": "0"}
    try:
        with open(WINLINK_CONF) as f:
            for line in f:
                k, sep, v = line.strip().partition("=")
                if sep:
                    conf[k.strip()] = v.strip()
    except OSError:
        pass
    return conf


def verityrf_page(owner=None, leave=False):
    """Only the page that selected VerityRF may renew or end its choice.
    Touch the open file so a later choice in another tab cannot be overwritten."""
    try:
        with open(os.path.join(os.path.dirname(WINLINK_STATUS), "verityrf.page")) as f:
            if abs(time.time() - os.fstat(f.fileno()).st_mtime) >= 90:
                return False
            if owner is not None:
                if f.readline().strip() != "owner=" + owner:
                    return False
                os.utime(f.fileno(), (0, 0) if leave else None)
            return True
    except FileNotFoundError:
        return False


def winlink_state():
    """The settings, the supervisor's status and the defaults; where a password is set, never the password: on this
    page (password_set), in Pat's own Settings (the supervisor's password=pat, #80) or nowhere. The modem chosen is
    modem_choice: the status's modem is how the one that runs is doing. vara_licence: the user's own word that they
    hold a VARA HF licence (XARA's full speed), which nothing checks"""
    st = {"state": "off", "text": "Off", "pat": "off", **{m: "off" for m in WINLINK_MODEMS}}
    try:
        with open(WINLINK_STATUS) as f:
            for line in f:
                k, sep, v = line.rstrip("\n").partition("=")
                if sep:
                    st[k] = v
    except OSError:
        pass
    hide = secret_hider()       # the supervisor masks the page's password; a program's words could hold Pat's own
    st.update({k: hide(v) for k, v in st.items() if k not in ("state", "pat", *WINLINK_MODEMS, "password")})
    conf = winlink_conf()
    try:
        password_set = os.path.getsize(WINLINK_PASSWORD) > 0
    except OSError:
        password_set = False
    st.update(enabled=conf["enabled"] == "1", mycall=conf["mycall"], locator=conf["locator"],
              bandwidth=int(conf["bandwidth"]) if conf["bandwidth"] in [str(b) for b in WINLINK_BANDWIDTHS] else 500,
              modem_choice="verityrf" if verityrf_page() else
              conf["modem"] if conf["modem"] in WINLINK_SAVED_MODEMS else "ardop",
              verityrf_installed=os.access(WINLINK_VERITYRF, os.X_OK),
              mercury_bandwidth=int(conf["mercury_bandwidth"])
              if conf["mercury_bandwidth"] in [str(b) for b in WINLINK_MERCURY_BANDWIDTHS] else 2300,
              xara_bandwidth=int(conf["xara_bandwidth"])
              if conf["xara_bandwidth"] in [str(b) for b in WINLINK_XARA_BANDWIDTHS] else 2300,
              vara_licence=conf["vara_licence"] == "1", xara_installed=os.access(WINLINK_XARA, os.X_OK),
              after_call=conf.get("after_call") if conf.get("after_call") in WINLINK_AFTER_CALL else "back",
              mercury_version=winlink_mercury_version(conf), mercury_versions=WINLINK_MERCURY_VERSIONS,
              mercury_current=os.access(WINLINK_MERCURY_CURRENT, os.X_OK),
              mercury_running=st.get("mercury_running") or "off",
              password_set=password_set,
              password="page" if password_set else "pat" if st.get("password") == "pat" else "none",
              radio_mycall=max(read_callsign().upper().split("/"), key=len),   # ON6URE of ON6URE/P
              radio_locator=read_param("qth"), installed=all(os.access(p, os.X_OK) for p in WINLINK_PROGRAMS),
              host_ok=local_host_ok(), port=WINLINK_PORT, radio=winlink_radio())
    if not st["host_ok"]:   # the page's note: which names work, and where another one is added (#105)
        st["name_refused"] = not_own_name("by another name a page from another site could change Winlink through "
                                          "your browser, and the mailbox opens only by the radio's own names too")
    return st


def winlink_radio():
    """The radio's state as the GUI writes it for Winlink: frequencies, mode, the simplex check, filters, power, the
    app open, the SWR hold, the last refusal and QSY (with how many seconds ago); {} when not written lately"""
    try:
        with open(WINLINK_RADIO) as f:
            if time.time() - os.fstat(f.fileno()).st_mtime > WINLINK_RADIO_FRESH:
                return {}
            radio = dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
    except OSError:
        return {}
    for k, v in radio.items():
        if re.fullmatch(r"-?\d+", v):
            radio[k] = int(v)
        elif re.fullmatch(r"-?\d+\.\d+", v):
            radio[k] = float(v)
    now = int(time.time())
    for k in ("refused", "qsy"):
        at = radio.get(k + "_at")
        radio[k + "_age"] = now - at if isinstance(at, int) and at > 0 else None
    return radio


def winlink_mercury_version(conf):
    """Mercury's version chosen (#432): legacy unless current, as x6100-winlink reads it"""
    return "current" if conf.get("mercury_version") == "current" else "legacy"


def winlink_run(args, stdin=None):
    """The helper; its error line, None when it went well. One that answers in JSON (mercury) has its error there"""
    try:
        r = subprocess.run([WINLINK_CMD, *args], input=stdin, capture_output=True, text=True,
                           timeout=WINLINK_MERCURY_WAIT if args[:1] == ["mercury"] else 40)
    except (OSError, subprocess.SubprocessError) as e:
        return str(e)
    if r.returncode != 0:
        lines = r.stderr.strip().splitlines()
        if not lines:
            try:
                lines = [str(json.loads(r.stdout)["error"])]
            except (ValueError, KeyError, TypeError):
                lines = [f"exit code {r.returncode}"]
        msg = lines[-1]
        return hide_secrets(msg[6:] if msg.startswith("error ") else msg, stdin)
    return None


@app.route('/winlink')
def winlink_page():
    return bottle.template('winlink')


@app.get('/api/winlink')
def get_winlink():
    return winlink_state()


@app.get('/api/winlink/logs')
def winlink_logs():
    """Pat's, the modem's and the radio's logs as one text file for a bug report; the helper masks the passwords,
    and what it may not know as one (the other secrets the radio keeps) is hidden here"""
    try:
        r = subprocess.run([WINLINK_CMD, "logs"], capture_output=True, timeout=30)
    except (OSError, subprocess.SubprocessError) as e:
        return api_error(500, f"Winlink: {e}")
    if r.returncode != 0:
        msg = (r.stderr.decode(errors="replace").strip().splitlines() or [f"exit code {r.returncode}"])[-1]
        return api_error(500, "Winlink: " + (msg[6:] if msg.startswith("error ") else msg))
    bottle.response.content_type = "text/plain; charset=utf-8"
    bottle.response.set_header("Content-Disposition",
                               f'attachment; filename="winlink-logs-{time.strftime("%Y%m%d-%H%M")}.txt"')
    return hide_secrets(r.stdout.decode(errors="replace"))


@app.post('/api/winlink')
def set_winlink():
    """Any of enabled, mycall, locator, bandwidth, modem_choice (ardop, mercury, xara or temporary verityrf), mercury_bandwidth,
    xara_bandwidth, vara_licence, after_call (back or stay: saved, nothing restarts for it), mercury_version (legacy or
    current: changed by the helper, before the rest is saved) and password; what is not sent stays. An empty callsign or locator is the radio's own,
    an empty password keeps the one set. clear_password: true takes the password away, the page's and the one typed
    in Pat's own Settings"""
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    if not isinstance(data, dict):
        return api_error(400, "Invalid request")
    with winlink_lock:
        page = data.get("verityrf_page")
        if page is not None and (not isinstance(page, str) or not re.fullmatch("web-[a-z0-9]{1,48}", page)):
            return api_error(400, "Invalid Winlink page")
        if "verityrf_keep" in data:
            if not page or not isinstance(data["verityrf_keep"], bool):
                return api_error(400, "Invalid Winlink page")
            return {"active": verityrf_page(page, leave=not data["verityrf_keep"])}
        conf = winlink_conf()
        new = dict(conf)
        if "enabled" in data:
            if not isinstance(data["enabled"], bool):
                return api_error(400, "enabled: true or false")
            new["enabled"] = "1" if data["enabled"] else "0"
        if "mycall" in data:
            call = data["mycall"].strip().upper() if isinstance(data["mycall"], str) else None
            if call is None or call and not WINLINK_CALL_RE.fullmatch(call):
                return api_error(400, "Callsign: your Winlink account, letters and digits (an SSID like -5 may follow); "
                                      "empty for the radio's")
            new["mycall"] = call
        locator_error = None
        if "locator" in data:
            loc = data["locator"].strip() if isinstance(data["locator"], str) else None
            # The page submits the whole form. An unchanged legacy value must not prevent
            # the operator from changing the modem or password while finding their subsquare.
            if loc is None or (loc and loc != conf["locator"] and not WINLINK_LOCATOR_RE.fullmatch(loc)):
                locator_error = "Enter a six-character locator (for example JO20ab), or leave it empty for the radio's QTH"
            elif loc != conf["locator"]:
                new["locator"] = loc[:4].upper() + loc[4:].lower()
        if "bandwidth" in data:
            if data["bandwidth"] not in WINLINK_BANDWIDTHS or isinstance(data["bandwidth"], bool):
                return api_error(400, "Bandwidth: 200, 500, 1000 or 2000")
            new["bandwidth"] = str(data["bandwidth"])
        choice = data.get("modem_choice")
        if choice == "verityrf":
            if not os.access(WINLINK_VERITYRF, os.X_OK):
                return api_error(409, "VerityRF is not installed on this radio")
        elif "modem_choice" in data:
            if choice not in WINLINK_SAVED_MODEMS:
                return api_error(400, "Modem: ARDOP, Mercury, XARA or VerityRF")
            new["modem"] = data["modem_choice"]
            # The last of Mercury and XARA chosen: the one a VARA HF connection in Pat switches to from ARDOP (#296)
            for m in (new["modem"], conf["modem"]):
                if m in WINLINK_VARA_MODEMS:
                    new["varahf_modem"] = m
                    break
        if "mercury_bandwidth" in data:
            mbw = data["mercury_bandwidth"]
            if mbw not in WINLINK_MERCURY_BANDWIDTHS or isinstance(mbw, bool):
                return api_error(400, "Mercury bandwidth: 500, 2300 or 2750")
            new["mercury_bandwidth"] = str(mbw)
        if "xara_bandwidth" in data:
            xbw = data["xara_bandwidth"]
            if xbw not in WINLINK_XARA_BANDWIDTHS or isinstance(xbw, bool):
                return api_error(400, "XARA bandwidth: 500, 2300 or 2750")
            new["xara_bandwidth"] = str(xbw)
        if "vara_licence" in data:
            if not isinstance(data["vara_licence"], bool):
                return api_error(400, "VARA HF licence: true or false")
            new["vara_licence"] = "1" if data["vara_licence"] else "0"
        if "after_call" in data:
            if data["after_call"] not in WINLINK_AFTER_CALL or not isinstance(data["after_call"], str):
                return api_error(400, "After a call from the radio: back or stay")
            new["after_call"] = data["after_call"]
        mercury = data.get("mercury_version")
        if "mercury_version" in data and (not isinstance(mercury, str) or mercury not in WINLINK_MERCURY_VERSIONS):
            return api_error(400, "Mercury version: legacy (1.9.25) or current (1.9.27)")
        password = data.get("password", "")
        password = password.strip() if isinstance(password, str) else None
        if password is None or len(password) > 64 or any(ord(c) < 32 or ord(c) == 127 for c in password):
            return api_error(400, "Password: up to 64 characters")
        clear = data.get("clear_password") is True
        if password and clear:
            return api_error(400, "A new password or Clear, not both")
        if mercury and mercury != winlink_mercury_version(conf):
            # By the helper alone (#432): it writes the setting under its locks, restarts Pat and Mercury for it only
            # while no connection is under way, and puts it back when the new one does not start. On its own: the
            # rest of the same Save would come after it, with a restart of Pat of its own (apply) that does not wait
            # for a connection begun meanwhile, and would be saved or fail apart from the version. Refused whole,
            # nothing saved (varahf_modem follows the modem; after_call without its line is back)
            same = {**conf, "after_call": conf.get("after_call", "back")}
            if password or clear or locator_error or choice == "verityrf" or any(v != same.get(k) for k, v in new.items()
                                        if k not in ("mercury_version", "varahf_modem")):
                return api_error(409, "The Mercury version is saved on its own: put it back and Save the other "
                                      "changes first, then choose the version and Save again. Nothing was saved")
            err = winlink_run(["mercury", mercury])
            if err:
                return api_error(500, "Winlink: " + err)
            conf = winlink_conf()                 # as the helper left it: nothing more to write here
            new = dict(conf)
        if locator_error:
            return api_error(400, locator_error)
        if choice == "verityrf" or (choice and verityrf_page()):
            # The supervisor checks the session lock and keeps temporary choices off /mnt.
            args = ["modem", choice]
            if choice == "verityrf":
                args.append(page or "web-" + secrets.token_hex(12))
            err = winlink_run(args)
            if err:
                return api_error(409, "Winlink: " + err)
        if password:
            err = winlink_run(["set-password"], password)
            if err:
                return api_error(500, "Winlink: " + err)
        if clear:
            err = winlink_run(["clear-password"])
            if err:
                return api_error(500, "Winlink: " + err)
        keys = ["enabled", "mycall", "locator", "bandwidth", "modem", "mercury_bandwidth", "xara_bandwidth",
                "vara_licence"]
        if new != conf:
            try:
                replace_file(WINLINK_CONF, lambda f: f.write(
                    "".join(f"{k}={new[k]}\n" for k in keys + [k for k in new if k not in keys])))
            except OSError as e:
                return api_error(500, f"Can't save: {e}")
        err = None
        if new["enabled"] == "1":
            if password or clear or any(new[k] != conf[k] for k in keys[1:]):
                err = winlink_run(["apply"])          # Pat restarts with them, the modem when another is chosen
                                                      # and XARA when its own settings changed
            err = err or winlink_run(["on"])
        elif conf["enabled"] == "1" or "enabled" in data:
            err = winlink_run(["off"])
        if err:
            return api_error(500, "Winlink: " + err)
    return winlink_state()


# SSH takes keys only (rootfs/etc/ssh/sshd_config): root's keys in /root/.ssh/authorized_keys are listed, added and
# removed here. S04restore_backup_config keeps them on the DATA partition, after each change here and at every
# clean power-off, and puts them back on a new card image
SSH_DIR = "/root/.ssh"
SSH_AUTHORIZED_KEYS = os.path.join(SSH_DIR, "authorized_keys")
SSH_BACKUP = ["/etc/init.d/S04restore_backup_config", "stop"]
# sk-: a FIDO2 security key, ssh-keygen -t ed25519-sk / ecdsa-sk; sshd checks its signatures itself
SSH_SK_TYPES = ("sk-ssh-ed25519@openssh.com", "sk-ecdsa-sha2-nistp256@openssh.com")
SSH_KEY_TYPES = ("ssh-ed25519", "ecdsa-sha2-nistp256", "ecdsa-sha2-nistp384", "ecdsa-sha2-nistp521",
                 "ssh-rsa") + SSH_SK_TYPES
SSH_SK_OPTIONS = ("verify-required", "no-touch-required")   # the only options added before a key: sk- keys only
SSH_EC_CURVES = {"nistp256": (256, 65), "nistp384": (384, 97), "nistp521": (521, 133)}   # bits, point 04|x|y
SSH_RSA_MIN_BITS = 3072
SSH_MAX_KEYS = 32
SSH_TYPE_RE = re.compile(r"[a-z0-9][a-z0-9@.-]{2,63}")
ssh_lock = threading.Lock()


def ssh_blob_fields(blob):
    """The length-prefixed strings an SSH public key is made of, None when it is not made of them"""
    out, i = [], 0
    while i < len(blob):
        n = int.from_bytes(blob[i:i + 4], "big")
        if i + 4 + n > len(blob):
            return None
        out.append(blob[i + 4:i + 4 + n])
        i += 4 + n
    return out


def ssh_key(kind, b64):
    """{type, bits, fingerprint} of a public key as authorized_keys has it (type, base64), None when the base64 is
    not a key of that type. A type this page does not add (ssh-dss) is listed with bits None. An sk- key ends with
    its application, ssh: and maybe a name (ssh-keygen -O application=)"""
    try:
        blob = base64.b64decode(b64, validate=True)
    except ValueError:
        return None
    f = ssh_blob_fields(blob)
    if not f or f[0] != kind.encode():
        return None
    if kind in SSH_SK_TYPES:
        name = f.pop() if len(f) > 1 else b""
        if not name.startswith(b"ssh:") or len(name) > 256 or any(c < 33 or c > 126 for c in name):
            return None
    bits = None
    if kind in ("ssh-ed25519", "sk-ssh-ed25519@openssh.com"):
        if len(f) != 2 or len(f[1]) != 32:
            return None
        bits = 256
    elif kind == "sk-ecdsa-sha2-nistp256@openssh.com":
        if len(f) != 3 or f[1] != b"nistp256" or len(f[2]) != 65 or f[2][:1] != b"\x04":
            return None
        bits = 256
    elif kind.startswith("ecdsa-sha2-") and kind in SSH_KEY_TYPES:
        bits, point = SSH_EC_CURVES[kind[11:]]
        if len(f) != 3 or f[1] != kind[11:].encode() or len(f[2]) != point or f[2][:1] != b"\x04":
            return None
    elif kind == "ssh-rsa":
        if len(f) != 3:
            return None
        bits = int.from_bytes(f[2], "big").bit_length()
    fingerprint = "SHA256:" + base64.b64encode(hashlib.sha256(blob).digest()).decode().rstrip("=")
    return {"type": kind, "bits": bits, "fingerprint": fingerprint}


def ssh_parse_line(line):
    """The key of an authorized_keys line: {type, bits, fingerprint, comment, options, line (the key without its
    options)}; None for a blank line, a # comment or a line sshd would not take either. Options (from=...,
    command=...) come first, and a quoted value may hold spaces"""
    def key_of(text):
        parts = text.split(None, 2)
        key = ssh_key(parts[0], parts[1]) if len(parts) >= 2 and SSH_TYPE_RE.fullmatch(parts[0]) else None
        if key:
            key.update(comment=parts[2] if len(parts) > 2 else "", line=" ".join(parts))
        return key

    s = line.strip()
    if not s or s.startswith("#"):
        return None
    key = key_of(s)
    if key:
        key["options"] = ""
        return key
    quoted, i = False, 0
    while i < len(s) and (quoted or s[i] not in " \t"):
        if s[i] == "\\" and quoted:
            i += 1
        elif s[i] == '"':
            quoted = not quoted
        i += 1
    key = key_of(s[i:].strip())
    if key:
        key["options"] = s[:i]
    return key


def ssh_new_key(text):
    """(key, line to add) for a pasted public key; ValueError says what is wrong with it. Options before the key:
    only SSH_SK_OPTIONS, on a security key (sshd 8.4 or later; the radio's is 9.6)"""
    text = text.strip() if isinstance(text, str) else ""
    if not text:
        raise ValueError("Paste a public key: one line, ssh-ed25519 AAAA... you@computer")
    if "PRIVATE KEY" in text:
        raise ValueError("That is a private key, which stays on your computer: paste the line of the .pub file")
    if "\n" in text or "\r" in text:
        raise ValueError("One key at a time, on one line")
    if len(text) > 8192:
        raise ValueError("Too long for a public key")
    parts = text.split(None, 2)
    options = ""
    if parts[0] not in SSH_KEY_TYPES and len(parts) > 1 and parts[1] in SSH_KEY_TYPES:
        options, text = parts[0], text[len(parts[0]):].strip()
        parts = text.split(None, 2)
        names = options.split(",")
        if (parts[0] not in SSH_SK_TYPES or any(o not in SSH_SK_OPTIONS for o in names)
                or len(set(names)) != len(names)):
            raise ValueError("Before the key the page takes only verify-required and no-touch-required, and only "
                             "for a security key (sk-ssh-ed25519@openssh.com, sk-ecdsa-sha2-nistp256@openssh.com)")
    if parts[0] not in SSH_KEY_TYPES:
        raise ValueError("The line starts with the key type: ssh-ed25519, ecdsa-sha2-nistp256 (384, 521), ssh-rsa, "
                         "or a security key's sk-ssh-ed25519@openssh.com or sk-ecdsa-sha2-nistp256@openssh.com, with "
                         "nothing before it but a security key's verify-required or no-touch-required")
    key = ssh_key(parts[0], parts[1]) if len(parts) >= 2 else None
    if not key:
        raise ValueError(f"Not a whole {parts[0]} key: copy the line again")
    if key["type"] == "ssh-rsa" and key["bits"] < SSH_RSA_MIN_BITS:
        raise ValueError(f"An RSA key of {key['bits']} bits: {SSH_RSA_MIN_BITS} or more, or an ed25519 key "
                         "(ssh-keygen -t ed25519)")
    comment = parts[2] if len(parts) > 2 else ""
    if len(comment) > 200 or any(ord(c) < 32 or ord(c) == 127 for c in comment):
        raise ValueError("The comment after the key: up to 200 characters, no tabs or control characters")
    return key, (options + " " if options else "") + " ".join(parts)


def ssh_read():
    """The lines of root's authorized_keys, [] when it has none"""
    try:
        with open(SSH_AUTHORIZED_KEYS, errors="replace") as f:
            return f.read().splitlines()
    except FileNotFoundError:
        return []


def ssh_state():
    return {"keys": [k for k in map(ssh_parse_line, ssh_read()) if k], "max": SSH_MAX_KEYS,
            "rsa_min_bits": SSH_RSA_MIN_BITS}


def ssh_write(lines):
    """authorized_keys replaced whole (0600, in a 0700 .ssh), then the backup on the DATA partition at once: a
    power cut before the next clean power-off would leave a new card image without the change"""
    os.makedirs(SSH_DIR, mode=0o700, exist_ok=True)
    replace_file(SSH_AUTHORIZED_KEYS, lambda f: f.write("".join(line + "\n" for line in lines)), mode=0o600)
    if os.access(SSH_BACKUP[0], os.X_OK):
        try:
            subprocess.run(SSH_BACKUP, stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
        except (OSError, subprocess.SubprocessError):
            pass


def ssh_request():
    """The request's JSON object, or the error to answer with: also for a page opened by another site's name"""
    if not local_host_ok():
        return None, api_error(403, not_own_name("by another name a page from another site could add a key "
                                                 "through your browser, so the keys are not shown or changed"))
    try:
        data = bottle.request.json if bottle.request.method != "GET" else {}
    except ValueError:
        data = None
    if not isinstance(data, dict):
        return None, api_error(400, "Invalid request")
    return data, None


@app.route('/ssh')
def ssh_page():
    return bottle.template('ssh')


@app.get('/api/ssh')
def get_ssh():
    _, err = ssh_request()
    if err:
        return err
    try:
        return ssh_state()
    except OSError as e:
        return api_error(500, f"Can't read the keys: {e}")


@app.post('/api/ssh/keys')
def add_ssh_key():
    data, err = ssh_request()
    if err:
        return err
    try:
        key, line = ssh_new_key(data.get("key"))
    except ValueError as e:
        return api_error(400, str(e))
    with ssh_lock:
        try:
            lines = ssh_read()
            have = [k for k in map(ssh_parse_line, lines) if k]
            same = next((k for k in have if k["fingerprint"] == key["fingerprint"]), None)
            if same:
                return api_error(400, "This key is there already" + (f" ({same['comment']})" if same["comment"] else ""))
            if len(have) >= SSH_MAX_KEYS:
                return api_error(400, f"{SSH_MAX_KEYS} keys at most: remove one first")
            ssh_write(lines + [line])
            return ssh_state()
        except OSError as e:
            return api_error(500, f"Can't save the key: {e}")


@app.delete('/api/ssh/keys')
def delete_ssh_key():
    """Every line with that key goes (a key may be there twice, with options)"""
    data, err = ssh_request()
    if err:
        return err
    fingerprint = data.get("fingerprint")
    if not isinstance(fingerprint, str) or not fingerprint.startswith("SHA256:"):
        return api_error(400, "fingerprint: SHA256:...")
    with ssh_lock:
        try:
            lines = ssh_read()
            keep = [line for line in lines if (ssh_parse_line(line) or {}).get("fingerprint") != fingerprint]
            if len(keep) == len(lines):
                return api_error(404, "That key is not there any more: reload the page")
            ssh_write(keep)
            return ssh_state()
        except OSError as e:
            return api_error(500, f"Can't remove the key: {e}")


@app.get('/api/tci')
def get_tci():
    return read_tci_conf()


@app.post('/api/tci')
def set_tci():
    data = bottle.request.json or {}
    port = data.get("port", 50001)
    if isinstance(port, bool) or not isinstance(port, int) or not 1024 <= port <= 65535:
        bottle.response.status = 400
        return {"status": "error", "msg": "Invalid port: 1024-65535"}
    trust = data.get("trust", read_tci_conf()["trust"])   # kept when the page does not send it
    if trust not in ("operate", "view"):
        bottle.response.status = 400
        return {"status": "error", "msg": "trust is operate or view"}
    confirm = data.get("tx_confirm", read_tci_conf()["tx_confirm"])   # kept too
    if not isinstance(confirm, bool):
        bottle.response.status = 400
        return {"status": "error", "msg": "tx_confirm is true or false"}
    try:
        tmp = settings.TCI_CONF + ".tmp"
        with open(tmp, "w") as f:
            f.write(f"enabled={1 if data.get('enabled') else 0}\nport={port}\ntrust={trust}\n"
                    f"tx_confirm={1 if confirm else 0}\n")
        os.rename(tmp, settings.TCI_CONF)
    except OSError as e:
        bottle.response.status = 500
        return {"status": "error", "msg": f"Can't save: {e}"}
    return read_tci_conf()


# GhostNet (ghostnet_web.py): the nets' schedule, the settings the JS8 app's GhostNet popup shares
# (/mnt/ghostnet.conf, read again by the radio when it changes) and the messages the JS8 app wrote
@app.route('/ghostnet')
def ghostnet_page():
    return bottle.template('ghostnet')


@app.get('/api/ghostnet')
def ghostnet_get():
    return ghostnet_web.state()


@app.post('/api/ghostnet')
def ghostnet_set():
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    if not isinstance(data, dict):
        return api_error(400, "A JSON object of the settings")
    with config_lock:
        nets, _ = ghostnet_web.read_schedule()
        conf, err = ghostnet_web.change_conf(ghostnet_web.read_conf(), data, nets)
        if err:
            return api_error(400, err)
        try:
            replace_file(settings.GHOSTNET_CONF, lambda f: f.write(ghostnet_web.conf_text(conf)), encoding="utf-8")
        except OSError as e:
            return api_error(500, f"Can't save: {e}")
    return ghostnet_web.state()


# Field Ops routes: x6100-field (rootfs/usr/sbin) does the downloads, same files as the GUI:
# <FIELD_DIR>/refs.tsv, qrz.conf, hota.conf and wwff.conf ("key=..."), logs/*.adi

field_lock = threading.Lock()
field_update = {"running": False, "result": ""}
field_refs_counts = (None, {})   # (mtime, size), {"P": parks, "S": summits, "B": bunkers, "H": HOTA, "F": WWFF, "T": towers, "C": castles, "M": mills, "L": lights, "K": lakes, "A": GMA mountains}


def field_path(*names):
    return os.path.join(settings.FIELD_DIR, *names)


def key_set(name):
    try:
        with open(field_path(name), errors="replace") as f:
            return any(line.startswith("key=") and line[4:].strip() for line in f)
    except OSError:
        return False


QRZ_PROFILES = 3


def qrz_read():
    """qrz.conf: up to three QRZ Logbook profiles, call1/key1..call3/key3 and active=N (an old single
    key= is profile 1). The keys never go back to the browser, only whether one is set."""
    active, legacy, calls, keys = 1, "", [""] * QRZ_PROFILES, [""] * QRZ_PROFILES
    try:
        with open(field_path("qrz.conf"), errors="replace") as f:
            for line in f:
                k, sep, v = line.strip().partition("=")
                if not sep:
                    continue
                k, v = k.strip(), v.strip()
                if k == "active" and v.isdigit():
                    active = int(v)
                elif k == "key":
                    legacy = v
                elif k[:4] == "call" and k[4:].isdigit() and 1 <= int(k[4:]) <= QRZ_PROFILES:
                    calls[int(k[4:]) - 1] = v
                elif k[:3] == "key" and k[3:].isdigit() and 1 <= int(k[3:]) <= QRZ_PROFILES:
                    keys[int(k[3:]) - 1] = v
    except OSError:
        pass
    if not any(keys) and legacy:
        keys[0] = legacy
    if not 1 <= active <= QRZ_PROFILES:
        active = 1
    return active, calls, keys


def qrz_write(active, calls, keys):
    path = field_path("qrz.conf")
    os.makedirs(settings.FIELD_DIR, exist_ok=True)
    if not any(keys):
        if os.path.exists(path):
            os.remove(path)
        return
    tmp = path + ".tmp"
    with os.fdopen(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
        f.write(f"active={active}\n")
        for i in range(QRZ_PROFILES):
            if keys[i]:
                f.write(f"call{i + 1}={calls[i]}\nkey{i + 1}={keys[i]}\n")
    os.rename(tmp, path)


def qrz_auto_read():
    """qrz_auto.conf, the automatic upload of every QSO logged on the radio (rootfs/usr/sbin/x6100-qrz, #64):
    enabled=0|1 and gen=<token>, new at each switch on. The GUI writes gen into the upload note of each QSO it
    logs, and the helper sends only the notes of the gen that stands: nothing logged before a switch on ever goes.
    No secret in this file: the keys stay in qrz.conf"""
    enabled, gen = False, ""
    try:
        with open(field_path("qrz_auto.conf"), errors="replace") as f:
            for line in f:
                k, sep, v = line.strip().partition("=")
                if k == "enabled":
                    enabled = v == "1"
                elif k == "gen" and re.fullmatch(r"[0-9a-f]{1,32}", v):
                    gen = v
    except OSError:
        pass
    return enabled and bool(gen), gen


def qrz_auto_write(enabled):
    """Off, or on with a new gen: QSOs still waiting from the last time it was on are not sent"""
    path = field_path("qrz_auto.conf")
    os.makedirs(settings.FIELD_DIR, exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w") as f:
        f.write(f"enabled=1\ngen={secrets.token_hex(8)}\n" if enabled else "enabled=0\n")
        f.flush()
        os.fsync(f.fileno())
    os.rename(tmp, path)


def qrz_auto_ready(calls, keys):
    """A profile the automatic upload can use: a key with its callsign, which names the logbook"""
    return any(c and k for c, k in zip(calls, keys))


def qrz_unconfirmed():
    """The QSOs of qrz.unconfirmed.adi: sent once to QRZ.com with no answer back, never sent again by the radio
    (x6100-qrz). Their owner looks them up in the logbook; the page lists them, newest last, the last 200"""
    out = []
    for f, _ in uploads.records("qrz.unconfirmed.adi"):
        out.append({"call": f["call"], "date": f.get("qso_date", ""), "time": f.get("time_on", ""),
                    "band": f.get("band", ""), "mode": f.get("submode") or f.get("mode", ""),
                    "station": f.get("station_callsign", "")})
    return out[-200:]


def qrz_auto_state(calls, keys):
    enabled, _ = qrz_auto_read()
    last = wavelog_json("qrz.state", {})
    # "v": 2 is the helper that writes only its own wording. The line of one before could hold a server's text
    last = last.get("last") if isinstance(last, dict) and last.get("v") == 2 else None
    last = last if isinstance(last, dict) else {}
    queue = wavelog_json("qrz.queue", [])
    try:   # logged, not yet read by the helper
        with open(field_path("qrz.outbox"), "rb") as f:
            notes = sum(1 for line in f if line.strip())
    except OSError:
        notes = 0
    when = last.get("time")
    return {"enabled": enabled, "ready": qrz_auto_ready(calls, keys),
            "queue": (len(queue) if isinstance(queue, list) else 0) + notes,
            "unconfirmed": qrz_unconfirmed(),
            "failed": os.path.exists(field_path("qrz.failed.adi")),
            "last": {"result": hide_secrets(str(last.get("result", ""))),
                     "time": time.strftime("%Y-%m-%d %H:%M", time.localtime(when)) if isinstance(when, int) else ""}}


def qrz_state():
    active, calls, keys = qrz_read()
    return {"active": active, "profiles": [{"call": calls[i], "key": bool(keys[i])} for i in range(QRZ_PROFILES)],
            "auto": qrz_auto_state(calls, keys)}


# The secrets the radio keeps for its owner. None of them goes back to a browser, in a page or in an answer: each page
# says only Set or Not set, a new one is typed in its place and Clear takes it away. What a helper or a server said is
# passed on with them taken out: a server's error can quote the request, which carries the key (x6100-wavelog asks
# Wavelog for the station list as api/station_info/<key>), and a program's log line the password it was given. The
# Files page does not hand out the files that hold them (config_pages.secret_file). The SSH keys on the SSH page are
# the public ones. The Backup download holds the WiFi passwords, with WiFi ticked: that file is for its owner
SECRET_HIDDEN = "(hidden)"
WINLINK_PAT_CONFIG = "/var/lib/winlink/pat/config.json"   # Pat's own Settings page writes passwords into it
WIFI_SECRET_KEY = re.compile(r"psk|wep-key[0-3]|pin|([a-z0-9]+-)*password(-raw)?")   # NetworkManager's names


def field_key(name):
    """The key of hota.conf or wwff.conf, "" when none"""
    try:
        with open(field_path(name), errors="replace") as f:
            return next((line[4:].strip() for line in f if line.startswith("key=")), "")
    except OSError:
        return ""


def wifi_secrets():
    """The passwords of the saved networks (and the Ethernet setting's, if it has one)"""
    found = set()
    try:
        names = os.listdir(settings.WIFI_DIR)
    except OSError:
        return found
    for n in names:
        try:
            with open(os.path.join(settings.WIFI_DIR, n), errors="replace") as f:
                for line in f:
                    k, sep, v = line.strip().partition("=")
                    if sep and WIFI_SECRET_KEY.fullmatch(k.strip()):
                        found.add(v.strip())
        except OSError:
            pass
    return found


def winlink_secrets():
    """The Winlink page's password, and those typed in Pat's own Settings (the login's, an auxiliary address's
    "CALL:password", the telnet listener's), as x6100-winlink's secrets()"""
    found = set()
    try:
        with open(WINLINK_PASSWORD, errors="replace") as f:
            found.add(f.read().strip("\r\n"))
    except OSError:
        pass
    try:
        with open(WINLINK_PAT_CONFIG) as f:
            cfg = json.load(f)
    except (OSError, ValueError, UnicodeDecodeError):
        cfg = {}
    if isinstance(cfg, dict):
        found.add(cfg.get("secure_login_password"))
        aux = cfg.get("auxiliary_addresses") or []
        found.update(a.split(":", 1)[1] for a in aux if isinstance(a, str) and ":" in a)
        if isinstance(cfg.get("telnet"), dict):
            found.add(cfg["telnet"].get("password"))
    return {s for s in found if isinstance(s, str)}


def stored_secrets():
    """Every secret the radio keeps: the Wavelog key and its live link's secret path, the QRZ, HOTA and WWFF keys, the
    Winlink passwords, the WiFi passwords, the Zello password and developer key, SVXConnect's private and auth keys,
    the SvxLink repeater's password and private key, the DMR and EchoLink passwords and WireGuard keys"""
    wl = wavelog_read()
    found = {wl.get("key", ""), wl.get("cat_token", ""), field_key("hota.conf"), field_key("wwff.conf")}
    found.add(gma.read().get("password", ""))
    found.add(eqsl.read().get("password", ""))
    found.add(wrl_stored_key())
    found.update(qrz_read()[2])
    found.update(winlink_secrets())
    found.update(wifi_secrets())
    found.update(zello_secrets())
    found.update(svx_secrets())
    found.update(node_secrets())
    try:
        with open(os.path.join(settings.FILEBROWSER_PATH, "sdr", "receivers.conf"), encoding="utf-8", errors="replace") as f:
            for line in f.read(16384).splitlines():
                fields = line.split("\t")
                if len(fields) == 5:
                    found.add(fields[3])
    except OSError:
        pass
    found.update(dmr_secrets())
    try:
        with open(os.path.join(settings.ECHOLINK_DIR, "password"), encoding="utf-8", errors="replace") as f:
            found.add(f.readline(64).rstrip("\r\n"))
    except OSError:
        pass
    found.update(wireguard.secrets())
    return found


def node_secrets():
    """The SvxLink repeater's password and its private keys' lines. The GUI alone writes them (src/node_conf.h)"""
    found = set()
    for path in [os.path.join(settings.NODE_DIR, "repeater.conf"), *glob.glob(settings.NODE_DIR + "/pki/*/*.key")]:
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                lines = f.read(16384).splitlines()
        except OSError:
            continue
        found.update(line[9:] for line in lines if line.startswith("password="))
        if path.endswith(".key"):
            found.update(line for line in lines if len(line) >= 8 and "-----" not in line)
    return found


def secret_hider(*also):
    """A function that gives a text with every stored secret, and those of also (one typed on the page, not saved
    yet), as (hidden). The longest first: one secret inside another would leave the other's ends. Three characters
    or more: a shorter one would hide parts of words"""
    hidden = sorted({s for s in stored_secrets().union(also) if isinstance(s, str) and len(s) >= 3},
                    key=len, reverse=True)

    def hide(text):
        if isinstance(text, str):
            for secret in hidden:
                text = text.replace(secret, SECRET_HIDDEN)
        return text
    return hide


def hide_secrets(text, *also):
    return secret_hider(*also)(text) if isinstance(text, str) and text else text


def field_refs():
    global field_refs_counts
    try:
        st = os.stat(field_path("refs.tsv"))
    except OSError:
        return None
    stamp = (st.st_mtime, st.st_size)
    if field_refs_counts[0] != stamp:   # counted once per new file
        counts = {}
        with open(field_path("refs.tsv"), "rb") as f:
            for line in f:
                counts[line[:1]] = counts.get(line[:1], 0) + 1
        field_refs_counts = (stamp, counts)
    c = field_refs_counts[1]
    return {"date": time.strftime("%Y-%m-%d %H:%M", time.localtime(st.st_mtime)), "size": fmt_size(st.st_size),
            "parks": c.get(b"P", 0), "summits": c.get(b"S", 0), "bunkers": c.get(b"B", 0), "hota": c.get(b"H", 0),
            "wwff": c.get(b"F", 0), "towers": c.get(b"T", 0), "castles": c.get(b"C", 0), "mills": c.get(b"M", 0),
            "lights": c.get(b"L", 0), "lakes": c.get(b"K", 0),
            "mountains": c.get(b"A", 0)}


def field_logs():
    try:
        names = os.listdir(field_path("logs"))
    except OSError:
        return []
    logs = []
    for name in names:
        path = field_path("logs", name)
        if name.endswith(".adi") and os.path.isfile(path):
            st = os.stat(path)
            logs.append({"name": name, "size": fmt_size(st.st_size), "mtime": st.st_mtime,
                         "date": time.strftime("%Y-%m-%d %H:%M", time.localtime(st.st_mtime))})
    return sorted(logs, key=lambda x: x["mtime"], reverse=True)


def run_field_update():
    env = dict(os.environ, X6100_FIELD_DIR=settings.FIELD_DIR, X6100_CALL=read_callsign())
    try:
        # the helper gives up after 2700 s (its RUN_LIMIT): a little longer here, to hear why
        r = subprocess.run([settings.FIELD_CMD, "update"], capture_output=True, text=True, timeout=2760, env=env)
        lines = r.stdout.strip().splitlines()
        result = lines[-1] if lines else f"error exit code {r.returncode}"
    except (OSError, subprocess.SubprocessError) as e:
        result = f"error {e}"
    with field_lock:
        field_update.update(running=False, result=hide_secrets(result))


@app.route('/field')
def field():
    """Field Ops' settings are the Setup tab of the Field Ops page now (views/field_setup.html)"""
    bottle.redirect('/fieldops#setup')


def wrl_stored_key():
    try:
        with open(settings.WRL_KEY, encoding="ascii") as f:
            return f.read(513).strip()
    except (OSError, UnicodeError):
        return ""


def wrl_command(command, data):
    """Only these local routes can supply a command. The helper owns the key, WRL connection and queue."""
    bottle.response.set_header("Cache-Control", "private, no-store")
    keys = (data.get("key"), wrl_stored_key())
    try:
        result = subprocess.run([settings.WRL_CMD, command], input=json.dumps(data).encode("ascii"),
                                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=60,
                                env=dict(os.environ, X6100_FIELD_DIR=settings.FIELD_DIR))
        if len(result.stdout) > 256 * 1024:
            raise ValueError()
        answer = json.loads(result.stdout)
        if not isinstance(answer, dict) or type(answer.get("ok")) is not bool:
            raise ValueError()
        # Refuse the entire answer if even a logbook name or a diagnostic quotes a credential.
        encoded = json.dumps(answer)
        if any(key and json.dumps(key)[1:-1] in encoded for key in keys):
            raise ValueError()
        if not answer["ok"]:
            return api_error(400, answer["error"])
        if result.returncode:
            raise ValueError()
        return answer
    except (OSError, ValueError, KeyError, subprocess.SubprocessError):
        return api_error(503, "WRL helper unavailable. Refresh the status on this page.")


@app.get('/api/field/wrl')
def field_wrl_status():
    before = bottle.request.query.get("before", "")
    if before and (not re.fullmatch(r"[1-9][0-9]{0,18}", before) or int(before) > 2**63 - 1):
        return api_error(400, "Invalid page of WRL records")
    return wrl_command("status", {"before": int(before)} if before else {})


@app.post('/api/field/wrl/<command:re:discover|enable|disable|clear>')
def field_wrl_setup(command):
    req = bottle.request
    try:
        length = req.content_length
    except ValueError:
        length = 0
    if req.chunked or not 1 <= length <= 2048:
        return api_error(413, "A WRL settings request must fit in 2048 bytes")
    if req.content_type.split(";", 1)[0].strip().lower() != "application/json":
        return api_error(400, "Send WRL settings as JSON")
    try:
        data = json.loads(req.body.read(length))
    except (ValueError, RecursionError):
        data = None
    fields = {"key"} if command == "discover" else {"key", "uid", "logbookId"} if command == "enable" else set()
    if not isinstance(data, dict) or data.keys() - fields:
        return api_error(400, "Invalid WRL settings")
    key = data.get("key", "")
    if not isinstance(key, str) or not re.fullmatch(r"[!-~]{0,512}", key):
        return api_error(400, "Invalid WRL key")
    if command == "enable":
        for field in ("uid", "logbookId"):
            if not isinstance(data.get(field), str) or not re.fullmatch(
                    r"[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}", data[field]):
                return api_error(400, "Load the account and choose its logbook first")
    return wrl_command(command, data)


@app.get('/api/field')
def get_field():
    with field_lock:
        update = dict(field_update)
    if update["running"]:   # "<list n> <lists> <bytes> <total> <retry> <name>", written by x6100-field
        try:
            with open(field_path(".update.progress")) as f:
                n, lists, done, total, retry, name = f.read().split()
            update["progress"] = f"{name} ({n}/{lists}): {int(done) / 1e6:.1f}" + \
                (" MB, reading the list" if done == total != "0" else f" / {int(total) / 1e6:.1f} MB" if int(total) else " MB") + \
                (f", retry {retry} of 5" if retry != "0" else "")
        except (OSError, ValueError):
            pass
    return {"qrz": qrz_state(), "hota_key": key_set("hota.conf"), "wwff_key": key_set("wwff.conf"),
            "update": update, "refs": field_refs(),
            "logs": field_logs()}


@app.post('/api/field/qrz')
def set_field_qrz():
    """The QRZ Logbook profiles: {"active": N, "profiles": [{"call", "key"}, ...]} ("" key: the one
    stored stays), or {"remove": N}. The radio's log page picks the active one too."""
    body = bottle.request.json or {}
    active, calls, keys = qrz_read()
    if "remove" in body:
        n = body["remove"]
        if not (isinstance(n, int) and 1 <= n <= QRZ_PROFILES):
            return api_error(400, "No such profile")
        calls[n - 1] = keys[n - 1] = ""
    else:
        for i, prof in enumerate((body.get("profiles") or [])[:QRZ_PROFILES]):
            call = str(prof.get("call", "")).strip().upper()
            key = str(prof.get("key", "")).strip()
            if call and not re.fullmatch(r"[A-Z0-9/-]{1,16}", call):
                return api_error(400, f"Profile {i + 1}: the call is letters, digits, / and -")
            if key and not re.fullmatch(r"[!-~]{1,128}", key):
                return api_error(400, f"Profile {i + 1}: a key is 1-128 printable characters, no spaces")
            calls[i] = call
            if key:
                keys[i] = key
        if isinstance(body.get("active"), int):
            active = body["active"]
    if not 1 <= active <= QRZ_PROFILES or not keys[active - 1]:
        active = next((i + 1 for i in range(QRZ_PROFILES) if keys[i]), 1)
    try:
        qrz_write(active, calls, keys)
        if qrz_auto_read()[0] and not qrz_auto_ready(calls, keys):   # no logbook left to upload to
            qrz_auto_write(False)
    except OSError as e:
        return api_error(500, f"Can't save: {e}")
    return get_field()


@app.post('/api/field/qrz-auto')
def set_field_qrz_auto():
    """{"enabled": true|false}: the automatic upload of every QSO logged on the radio to QRZ Logbook (#64). Off
    until switched on here, and only with a profile that has its callsign and key. Switched on while on: nothing
    changes (the QSOs that wait stay)"""
    body = bottle.request.json or {}
    if not isinstance(body.get("enabled"), bool):
        return api_error(400, "enabled is true or false")
    _, calls, keys = qrz_read()
    if body["enabled"] and not qrz_auto_ready(calls, keys):
        return api_error(400, "Save a profile with its callsign and its key first")
    try:
        if body["enabled"] != qrz_auto_read()[0]:
            qrz_auto_write(body["enabled"])
    except OSError as e:
        return api_error(500, f"Can't save: {e}")
    return get_field()


@app.post('/api/field/qrz-unconfirmed')
def clear_field_qrz_unconfirmed():
    """{"clear": true}: the list of QSOs sent to QRZ.com with no answer back is taken away, once their owner has
    looked them up in the logbook. Nothing is sent by this, and the QSOs stay in the radio's logs. Under the
    helper's lock: not while it adds one"""
    if (bottle.request.json or {}).get("clear") is not True:
        return api_error(400, "clear is true")
    try:
        os.makedirs(settings.FIELD_DIR, exist_ok=True)
        with open(field_path(".qrz.lock"), "w") as lock:
            fcntl.flock(lock, fcntl.LOCK_EX)
            if os.path.exists(field_path("qrz.unconfirmed.adi")):
                os.remove(field_path("qrz.unconfirmed.adi"))
    except OSError as e:
        return api_error(500, f"Can't clear: {e}")
    return get_field()


@app.post('/api/field/<name:re:hota|wwff>')
def set_field_key(name):
    """cqhota.app integration key, WWFF Spotline key: <name>.conf, never shown back. {"key": K} stores
    a new one, {"remove": true} takes it away; an empty key changes nothing, as the QRZ page (U04)."""
    body = bottle.request.json or {}
    key = str(body.get("key", "")).strip()
    remove = body.get("remove") is True
    if key and not re.fullmatch(r"[!-~]{1,128}", key):
        return api_error(400, "Invalid key: 1-128 printable characters, no spaces")
    path = field_path(name + ".conf")
    try:
        os.makedirs(settings.FIELD_DIR, exist_ok=True)
        if key:
            tmp = path + ".tmp"
            with os.fdopen(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
                f.write(f"key={key}\n")
            os.rename(tmp, path)
        elif remove and os.path.exists(path):
            os.remove(path)
    except OSError as e:
        return api_error(500, f"Can't save: {e}")
    return get_field()


@app.post('/api/field/update')
def start_field_update():
    with field_lock:
        if field_update["running"]:
            return api_error(409, "An update is already running")
        field_update.update(running=True, result="")
    threading.Thread(target=run_field_update, daemon=True).start()
    return get_field()


@app.get('/field/logs/<name>')
def field_log_file(name):
    if not name.endswith(".adi"):
        raise bottle.HTTPError(404, "Not found")
    return bottle.static_file(name, root=field_path("logs"), download=True, mimetype="text/plain")


# Wavelog routes: x6100-wavelog (rootfs/usr/sbin) talks to the user's Wavelog; the GUI runs it after each QSO.
# <FIELD_DIR>/wavelog.conf: enabled, url, key, station_id, station_name, verify_tls, since; the live link's live,
# radio_name, cat, cat_url, cat_origin and cat_token (wavelog_live.py, #245). The key and the token never go back to
# the browser, only whether a key is set; wavelog.state and wavelog.queue are the helper's.

WAVELOG_KEYS = ("enabled", "url", "key", "station_id", "station_name", "verify_tls", "since",
                "live", "radio_name", "cat", "cat_url", "cat_origin", "cat_token")
WAVELOG_URL = r"https?://[^\s<>\"'=]{3,200}"
# Wavelog 3.1 and later make two kinds: API keys ("Legacy API Keys (API v1)", wl and 13 hex, cl... from Cloudlog)
# and API tokens ("API Tokens (API v2)", wl2_ and 40 hex). x6100-wavelog speaks API v1 (the key in the request),
# which answers a token "missing or invalid api key", 401: Test connection said only "key refused" (#73)
WAVELOG_V2_TOKEN = ("That is a Wavelog API token (wl2_..., API v2), which the radio can't use yet: on Wavelog's API "
                    "page, under Legacy API Keys (API v1), Create a read & write key, and type that key (wl...)")


def wavelog_read():
    conf = {}
    try:
        with open(field_path("wavelog.conf"), errors="replace") as f:
            for line in f:
                k, sep, v = line.strip().partition("=")
                if sep and k.strip() in WAVELOG_KEYS:
                    conf[k.strip()] = v.strip()
    except OSError:
        pass
    return conf


def wavelog_write(conf):
    path = field_path("wavelog.conf")
    os.makedirs(settings.FIELD_DIR, exist_ok=True)
    tmp = path + ".tmp"
    with os.fdopen(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
        for k in WAVELOG_KEYS:
            if conf.get(k, "") != "":
                f.write(f"{k}={conf[k]}\n")
    os.rename(tmp, path)


def wavelog_json(name, default):
    try:
        with open(field_path(name), errors="replace") as f:
            data = json.load(f)
    except (OSError, ValueError, RecursionError):
        return default
    return data if isinstance(data, type(default)) else default


def wavelog_state(result=None):
    conf = wavelog_read()
    last = wavelog_json("wavelog.state", {}).get("last") or {}
    since = int(conf.get("since") or 0) if (conf.get("since") or "").isdigit() else 0
    return {"enabled": conf.get("enabled") == "1", "url": conf.get("url", ""), "key": bool(conf.get("key")),
            "station_id": conf.get("station_id", ""), "station_name": conf.get("station_name", ""),
            "verify_tls": conf.get("verify_tls", "1") != "0",
            "since": time.strftime("%Y-%m-%d %H:%M", time.localtime(since)) if since else "",
            "queue": len(wavelog_json("wavelog.queue", [])), "result": result,
            "last": {"result": hide_secrets(last.get("result", "")),
                     "time": time.strftime("%Y-%m-%d %H:%M", time.localtime(last["time"])) if last.get("time") else ""},
            "live": wavelog_live.page_state(conf)}


def adif_record(data):
    """The fields of one ADIF record; a length counts bytes"""
    f, i = {}, 0
    for m in re.finditer(rb"<(\w+):(\d+)(?::\w)?>", data):
        if m.start() >= i:
            i = m.end() + int(m.group(2))
            f[m.group(1).decode().lower()] = data[m.end():i].decode("utf-8", "replace")
    return f


def wavelog_qsos():
    """The QSOs that wait for Wavelog and those it refused (#42), read only, the first 200 of each. A refused QSO
    edited since waits again: it is listed once, as waiting, with the reason it was refused for"""
    queue, state = wavelog_json("wavelog.queue", []), wavelog_json("wavelog.state", {})
    refused = state.get("refused") if isinstance(state, dict) else None
    refused = {k: r for k, r in refused.items() if isinstance(r, dict)} if isinstance(refused, dict) else {}
    queue = [q for q in queue if isinstance(q, dict)] if isinstance(queue, list) else []

    def row(what, get, why="", was=""):
        return {"state": what, "why": hide_secrets(str(why)), "was": hide_secrets(str(was)),
                **{k: str(get(k) or "") for k in ("call", "date", "time", "band", "mode", "station")}}

    waiting = []
    for q in queue[:200]:
        f = adif_record(str(q.get("adif", "")).encode())
        f.update(date=f.get("qso_date"), time=f.get("time_on"), mode=f.get("submode") or f.get("mode"),
                 station=f.get("station_callsign") or f.get("operator"))
        old = refused.get(q.get("key"))
        # A QSO refused more than a week ago goes again as it stands when its log is read again (KEEP_SENT)
        if old:
            what = "again" if old.get("rev") == q.get("rev") else "corrected"
        else:
            what = "edited" if q.get("fix") else "waiting"
        waiting.append(row(what, f.get, q.get("why", ""), old.get("why", "") if old else ""))
    keys = {q.get("key") for q in queue}
    kept = [row("refused", r.get, r.get("why", "")) for k, r in refused.items() if k not in keys]
    return {"waiting": waiting, "refused": kept[::-1][:200],
            "failed": os.path.exists(field_path("wavelog.failed.adi"))}


def wavelog_run(cmd, form=None, timeout=330):
    """x6100-wavelog's line; form: URL, key and certificate check typed on the page, not saved yet"""
    env = dict(os.environ, X6100_FIELD_DIR=settings.FIELD_DIR)
    if form:
        env.update(X6100_WAVELOG_URL=form["url"], X6100_WAVELOG_VERIFY="1" if form["verify_tls"] else "0")
        if form["key"]:
            env["X6100_WAVELOG_KEY"] = form["key"]
    try:   # the helper gives up after 300 s (its RUN_LIMIT): a little longer here, to hear why
        r = subprocess.run([settings.WAVELOG_CMD, cmd], capture_output=True, text=True, timeout=timeout, env=env)
        lines = r.stdout.strip().splitlines()
        return hide_secrets(lines[-1], form and form["key"]) if lines else f"error exit code {r.returncode}"
    except subprocess.TimeoutExpired:
        # The helper's own timeouts leave out the name lookup: a name the network's DNS never answers holds it
        # past them. The page said "Wavelog: Command '['/usr/sbin/x6100-wavelog', 'test']' timed out after 40
        # seconds" (#73)
        return f"error no answer in {timeout} s: check the URL, and that the radio can reach that address"
    except (OSError, subprocess.SubprocessError) as e:
        return hide_secrets(f"error {e}", form and form["key"])


def wavelog_origin(url):
    """Scheme, host and port of a URL: the server a key is sent to (x6100-wavelog's origin)"""
    try:
        u = urllib.parse.urlsplit(url.strip())
        scheme = u.scheme.lower()
        return scheme, (u.hostname or "").lower(), u.port or {"http": 80, "https": 443}.get(scheme)
    except ValueError:   # a port that is not one: equal only to the same text
        return url.strip()


def wavelog_form(body, saved=None):
    """URL, key and certificate check of the page's form, checked; None and the reason when wrong. An empty key
    is the saved one, for the saved URL's server only: Test or Save with another URL sent it there (audit C08).
    saved: wavelog.conf as the caller read it, the one its key comes from"""
    url = str(body.get("url", "")).strip()
    key = str(body.get("key", "")).strip()
    if url and not re.fullmatch(WAVELOG_URL, url):
        return None, "The URL starts with http:// or https://, no spaces"
    if key and not re.fullmatch(r"[!-~]{1,128}", key):
        return None, "A key is 1-128 printable characters, no spaces"
    if key.lower().startswith("wl2_"):
        return None, WAVELOG_V2_TOKEN
    saved = wavelog_read() if saved is None else saved
    if url and not key and saved.get("key") and wavelog_origin(url) != wavelog_origin(saved.get("url", "")):
        return None, "Another server: type its API key too (the saved key goes only to the server it was saved with)"
    return {"url": url, "key": key, "verify_tls": body.get("verify_tls", True) is not False}, None


@app.route('/wavelog')
def wavelog_page():
    return bottle.template('wavelog')


@app.get('/api/wavelog')
def get_wavelog():
    return wavelog_state()


@app.get('/api/wavelog/qsos')
def get_wavelog_qsos():
    return wavelog_qsos()


wavelog_lock = threading.Lock()


@app.post('/api/wavelog')
def set_wavelog():
    """{"enabled", "url", "key" ("": the one stored stays), "station_id", "station_name", "verify_tls"},
    or {"remove": true}: the key goes and the upload stops. Switched on, QSOs from now on are sent.
    One Save at a time, its URL checked against the wavelog.conf it keeps the key of: with a read for the check
    and one for the key, a Save of another server with its key between them gave this one's URL the old key"""
    with wavelog_lock:
        return wavelog_save(bottle.request.json or {})


def wavelog_save(body):
    """set_wavelog's work, under wavelog_lock"""
    conf = wavelog_read()
    if body.get("remove"):
        conf.pop("key", None)
        conf.pop("cat_token", None)   # the live link stops with the upload: it posts with the key
        conf.update(enabled="0", live="0", cat="0")
    else:
        form, why = wavelog_form(body, conf)
        if not form:
            return api_error(400, why)
        sid = str(body.get("station_id", "")).strip()
        if sid and not (sid.isdigit() or sid == "auto"):   # auto: the profile with the QSO's station callsign
            return api_error(400, "No such station profile")
        name = "" if sid == "auto" else re.sub(r"[\r\n=]", " ", str(body.get("station_name", "")))[:60].strip()
        enabled = bool(body.get("enabled"))
        key = form["key"] or conf.get("key", "")
        if enabled and not (form["url"] and key and sid):
            return api_error(400, "To switch it on: the URL, an API key and a station profile")
        if enabled and conf.get("enabled") != "1":
            conf["since"] = str(int(time.time()))   # from now on: the log from before is not sent
        conf.update(url=form["url"], station_id=sid, station_name=name, verify_tls="1" if form["verify_tls"] else "0",
                    enabled="1" if enabled else "0")
        if key:
            conf["key"] = key
    try:
        wavelog_write(conf)
    except OSError as e:
        return api_error(500, f"Can't save: {e}")
    if conf.get("enabled") == "1":   # what waits goes now, not at the next QSO
        threading.Thread(target=wavelog_run, args=("sync",), daemon=True).start()
    return wavelog_state()


@app.post('/api/wavelog/stations')
def wavelog_stations():
    form, why = wavelog_form(bottle.request.json or {})
    if not form:
        return api_error(400, why)
    line = wavelog_run("stations", form, timeout=40)
    if not line.startswith("ok "):
        return api_error(502, "Wavelog: " + line.partition(" ")[2])
    try:
        return {"stations": json.loads(line[3:])}
    except ValueError:
        return api_error(502, "Wavelog: an answer the page can't read")


@app.post('/api/wavelog/test')
def wavelog_test():
    form, why = wavelog_form(bottle.request.json or {})
    if not form:
        return api_error(400, why)
    line = wavelog_run("test", form, timeout=40)
    if not line.startswith("ok "):
        return api_error(502, "Wavelog: " + line.partition(" ")[2])
    return {"version": line[3:]}


@app.post('/api/wavelog/sync')
def wavelog_sync():
    return wavelog_state(wavelog_run("sync"))


# The live link, both ways (#245): its routes and the thread that posts the radio's frequency
from . import wavelog_live   # noqa: E402  (it takes app, the Wavelog settings and the GUI socket from here)
from . import gma    # noqa: E402  (Field Ops live logging)
from . import eqsl   # noqa: E402  (direct eQSL upload settings)
from . import uploads   # noqa: E402  (read-only status of the automatic uploads)


def field_state():
    try:
        with open(field_path("state"), errors="replace") as f:
            return dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
    except FileNotFoundError:
        return {}


def field_active_log():
    """The log of the activation running on the radio ("" when none), from the GUI's state file."""
    try:
        kv = field_state()
    except OSError:
        return ""
    return os.path.basename(kv.get("log", "")) if kv.get("active") == "1" else ""


# A log is handled as bytes from the file to the file: an ADIF length counts bytes, as the radio writes them
# (src/field/flog.c) and x6100-wavelog reads them, "Jürgen" is 7. Decoded first and counted in characters, a
# name with ü was read with the next tag's "<", an edit wrote 6 for it or took that "<" away, and the bytes of a
# log that is not UTF-8 were replaced in every record of the file (audit C10). Values are text only in and out.

def adif_split(data):
    """Header (up to <eoh>) and the parts between <eor>s; the last part is what follows the last record."""
    m = re.search(rb'<eoh>', data, re.I)
    head, body = (data[:m.end()], data[m.end():]) if m else (b"", data)
    return head, re.split(rb'(?i)<eor>', body)


def adif_tag(rec, name):
    """The tag <name:n> in rec and the end of its value, n bytes on (a slice there stops at the record's end)"""
    m = re.search(rb'<%s:(\d+)(?::\w)?>' % name.encode(), rec, re.I)
    return (m, m.end() + int(m.group(1))) if m else (None, 0)


def adif_set(rec, name, value):
    """rec with the field `name` set to value (added before the end when missing)."""
    v = value.encode()
    new = b"<%s:%d>%s" % (name.encode(), len(v), v)
    m, end = adif_tag(rec, name)
    if not m:
        return rec.rstrip() + b" " + new + b" "
    return rec[:m.start()] + new + rec[end:]


def adif_get(rec, name):
    """One field of rec, found by its own tag, as the radio finds it"""
    m, end = adif_tag(rec, name)
    return rec[m.end():end].decode(errors="replace") if m else ""


def adif_del(rec, name):
    """rec without the field `name`."""
    m, end = adif_tag(rec, name)
    return rec if not m else rec[:m.start()] + rec[end:]


SOTA_REF = r'[A-Z0-9]{1,4}/[A-Z]{2}-[0-9]{3}'     # I/LO-123 ([0-9]: \d takes any script's digits)
POTA_REF = r'[A-Z0-9]{1,4}-[0-9]{4,5}'            # IT-1234
# The ADIF SIG of each programme but SOTA (SOTA_REF), by the letter ref_prog gives
REF_SIG = {"P": "POTA", "B": "WWBOTA", "H": "HOTA", "F": "WWFF", "T": "TOTA", "C": "WCA", "M": "MOTA", "L": "ARLHS",
           "G": "TILES", "K": "LLOTA", "X": "XOTA", "A": "GMA"}
TILE = r'[A-R]{2}[0-9]{2}[A-X]{2}'                # a Tiles tile, JO20ab (the references come here in capitals)


def ref_prog(ref):
    """The programme of a reference by its shape, as the radio tells it (src/field/flog.c field_ref_prog): S SOTA,
    P POTA, B WWBOTA, H HOTA, F WWFF, T TOTA, C WCA, M MOTA, L a lighthouse (BEL 002), G a Tiles tile (JO20ab),
    K an LLOTA lake (LLPL-0001), X a place of your own (XOTA-W13ZWYH); "" when it is none of them"""
    if re.fullmatch(r'XOTA-[0-9A-Z]{2,10}', ref):                      # XOTA-W13ZWYH, before the parks
        return "X"
    if re.fullmatch(r'X[0-9]{5}', ref):                                # X42018
        return "M"
    if re.fullmatch(TILE, ref.upper()):                                # JO20ab
        return "G"
    if re.fullmatch(r'[A-Z]{3} [0-9]{3,4}[A-Z]?', ref):                # BEL 002, USA 1286, AUS 079H
        return "L"
    if not 5 <= len(ref) <= 15 or "-" not in ref or not re.fullmatch(r'[A-Z0-9/-]+', ref):
        return ""
    pre, num = ref.split("-", 1)
    if ref.startswith("B/"):                                           # B/G-0070
        return "B"
    if "/" in ref:                                                     # I/LO-123
        return "S" if re.fullmatch(SOTA_REF, ref) else ""
    if len(pre) == 2 and num[:1] == "H":                               # RO-H0390
        return "H"
    if len(pre) >= 3 and pre.endswith("FF"):                           # DLFF-0123
        return "F"
    if re.fullmatch(r'LL[A-Z]{2}-[0-9]{4,5}', ref):                    # LLPL-0001, before the towers (LLAR-0001)
        return "K"
    if 3 <= len(pre) <= 5 and pre.endswith("R") and re.fullmatch(r'[0-9]{4}', num):  # OKR-0150
        return "T"
    if 1 <= len(pre) <= 3 and re.fullmatch(r'[0-9]{5}', num) and (num[0] == "0" or pre == "I"):   # DL-01156
        return "C"
    if re.fullmatch(r'[A-Z]{3}', pre) and re.fullmatch(r'[0-9]{3,4}[A-Z]?', num):   # BEL-002 (written BEL 002)
        return "L"
    return "P" if re.fullmatch(POTA_REF, ref) else ""                 # US-1234


def gma_ref(ref):
    """Whether ref is one of GMA's mountains: only the list tells them from a SOTA summit (DA/NI-001), a lighthouse
    (CEM-001) or a park (UNM-SH001), as on the radio (src/dialog_field.c gma_ref)"""
    if "-" not in ref:
        return False
    try:
        with open(field_path("refs.tsv"), "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
            line = b"A\t" + ref.encode() + b"\t"
            return m[:len(line)] == line or m.find(b"\n" + line) >= 0
    except (OSError, ValueError):     # no list, or an empty one
        return False


def ref_norm(ref):
    """A lighthouse as the radio writes it (src/field/flog.c field_ref_lh): BEL-2, BEL002, ARLHS BEL 002, LH BEL 2 and
    SCO-0144 are BEL 002 and SCO 144; a tile as Tiles writes it (field_ref_tile): JO20AB is JO20ab; any other
    reference as it is"""
    if re.fullmatch(TILE, ref.upper()):
        return ref[:4].upper() + ref[4:].lower()
    m = re.fullmatch(r'(?:(?:ARLHS[ _-]?|LH[ -]))?([A-Z]{3})[ -]?([0-9]{1,4})([A-Z]?)', ref)
    if m and ref_prog(ref) in ("L", ""):
        return f"{m[1]} {int(m[2]):03d}{m[3]}"
    return ref


def set_ref(rec, ref):
    """The other station's reference (its programme by its form, ref_prog); "" removes it. Written as the
    radio writes it (src/field/flog.c): SOTA_REF; SIG and SIG_INFO, with POTA_REF for a park and GRIDSQUARE for a
    tile."""
    if ref and adif_get(rec, "SIG").upper() == "GMA" and adif_get(rec, "SIG_INFO").upper() == ref:
        return rec                                # the same mountain, whether the list is there or not
    if adif_get(rec, "SIG").upper() == "TILES" and adif_get(rec, "GRIDSQUARE").upper() == adif_get(rec, "SIG_INFO").upper():
        rec = adif_del(rec, "GRIDSQUARE")         # the tile they gave goes with it
    for name in ("SOTA_REF", "POTA_REF", "SIG", "SIG_INFO"):
        rec = adif_del(rec, name)
    if ref and gma_ref(ref):
        prog = "A"
    else:
        ref = ref_norm(ref) if ref else ""   # a lighthouse as GMA's list and the radio write it: BEL 002
        prog = ref_prog(ref) if ref else ""
    if prog == "S":
        return adif_set(rec, "SOTA_REF", ref)
    if prog in REF_SIG:
        rec = adif_set(adif_set(rec, "SIG", REF_SIG[prog]), "SIG_INFO", ref)
        if prog == "G":
            rec = adif_set(rec, "GRIDSQUARE", ref)    # tile to tile: where they are
        return adif_set(rec, "POTA_REF", ref) if prog == "P" else rec
    return rec


def rec_id(rec):
    """A QSO's identity on the pages: a digest of its record as it stands in the file. The row
    number alone named another QSO once one before it was deleted in another tab (audit B09)."""
    return hashlib.sha1(rec.strip()).hexdigest()[:12]


def edit_records(name, edits):
    """Applies each (n, rid, fn) of edits to the record with the identity rid (rec_id) in the log name, of which n is
    the row number the page knew (0 = the first QSO of the file; records without CALL do not count): fn returns the
    new record, or None to delete it. The file is written once. Returns (error response or None, the (old, new)
    records changed, new None for one deleted, the edits whose QSO the file no longer holds: the page is stale)."""
    if not name.endswith(".adi") or os.path.basename(name) != name:
        return api_error(400, "Not a log"), [], []
    path = field_path("logs", name)
    # The radio appends QSOs to the same file and takes this lock on the folder while it does
    # (src/field/flog.c): a QSO logged while the file is rewritten here would otherwise be lost
    # with the copy being replaced (audit A11)
    try:
        lock = os.open(os.path.dirname(path), os.O_RDONLY)
    except OSError:
        return api_error(404, "Not found"), [], []
    changed, stale = [], []
    try:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            with open(path, "rb") as f:
                raw = f.read()
        except FileNotFoundError:
            return api_error(404, "Not found"), [], []
        head, parts = adif_split(raw)
        recs = [i for i, p in enumerate(parts[:-1]) if re.search(rb'<call:\d+', p, re.I)]
        new, taken = list(parts), set()
        for n, rid, fn in edits:
            same = [i for i in recs if i not in taken and rec_id(parts[i]) == rid]
            if len(same) == 1:
                at = same[0]
            elif same and 0 <= n < len(recs) and recs[n] in same:
                at = recs[n]      # identical records: the row the page meant
            else:
                stale.append((n, rid, fn))
                continue
            taken.add(at)
            new[at] = fn(parts[at])
            changed.append((parts[at], new[at]))
        if changed:
            tmp = path + ".tmp"
            with open(tmp, "wb") as f:
                f.write(head + b"<eor>".join(p for p in new if p is not None))
                f.flush()
                os.fsync(f.fileno())
            os.replace(tmp, path)
    finally:
        os.close(lock)   # releases the lock
    return None, changed, stale


def edit_qso(name, n, fn, rid):
    """Applies fn to the record with the identity rid (rec_id), as edit_records does, and the change to the radio's
    other stores of the QSO (follow_qsos). A rid the file no longer holds is a 409: the page is stale. Returns an
    error response, or {"status": "OK"} with a "note" when another store could not follow."""
    if not rid:
        return api_error(400, "Which QSO: the id is missing (reload the page)")
    err, changed, stale = edit_records(name, [(n, rid, fn)])
    if err:
        return err
    if stale:
        return api_error(409, "This QSO is not in the log as the page shows it: reload the page")
    return ok_noted(follow_qsos(changed))


def ok_noted(notes, **more):
    return dict({"status": "OK"}, **more, **({"note": "; ".join(notes)} if notes else {}))


# An app's QSO in the radio's other stores (#284). The FT8, FT4, FT2 and JS8 apps log a QSO into the day's log or the
# activation's, the logs the Logs page and the Field Ops page show, and besides into the radio's QSO list
# qso_log.db, whose calls the FT8, FT4 and JS8 lists mark as worked, and into the app's own ADIF file, ft_log.adi or
# js8call_log.adi, whose QSOs the apps' maps draw (src/ft8_window.c save_qso, src/js8_window.c p3_log_save). The
# logs here are the operator's, the truth: a QSO deleted or changed here is deleted or changed in those too, found
# by its call, date and time (to the second; to the minute for a time given as hhmm). Up to v0.3.12 they kept it,
# and a call deleted here to start an activation from zero was still worked in FT8. The apps read qso_log.db at each
# decode and the files at each map: nothing to restart. A QSO in qso_log.db alone (imported from incoming_log.adi,
# or deleted here before) is in no log here: worked_extra() counts those, forget_worked() takes them out.

QSO_DB_MODES = {"SSB": 1, "AM": 2, "FM": 3, "CW": 4, "FT8": 5, "FT4": 6, "RTTY": 7, "JS8": 8, "FT2": 9,
                "PSK31": 10, "PSK63": 11}  # qso_log.h
# The bands as qso_log.db numbers them, edges in kHz (src/qso_log.c); 0 any other
QSO_DB_BANDS = ((1800, 2000, 160), (3500, 4000, 80), (5351, 5367, 60), (7000, 7300, 40), (10100, 10150, 30),
                (14000, 14350, 20), (18068, 18168, 17), (21000, 21450, 15), (24890, 24990, 12), (28000, 29700, 10),
                (50000, 54000, 6), (2300000, 2450000, 13))


def qso_key(rec):
    """(CALL, QSO_DATE, TIME_ON) of a record, the call in capitals and the time as hhmmss or hhmm; None for a record
    without them"""
    f = adif_fields(rec)
    call, date, tm = f.get("call", "").strip().upper(), f.get("qso_date", "").strip(), f.get("time_on", "").strip()
    if not call or not re.fullmatch(r'[0-9]{8}', date) or not re.fullmatch(r'[0-9]{4}([0-9]{2})?', tm):
        return None
    return call, date, tm


def same_qso(a, b):
    """Two qso_keys are one QSO: the call and the date, and the time to the second, or to the minute when one of
    them has no seconds (a time set on the Logs page)"""
    return a[:2] == b[:2] and (a[2] == b[2] or (min(len(a[2]), len(b[2])) == 4 and a[2][:4] == b[2][:4]))


def db_span(key):
    """The first and last ts in qso_log.db of a qso_key: the second, or the minute of an hhmm"""
    d, t = f"{key[1][:4]}-{key[1][4:6]}-{key[1][6:]}", key[2]
    if len(t) == 6:
        return (f"{d} {t[:2]}:{t[2:4]}:{t[4:]}",) * 2
    return f"{d} {t[:2]}:{t[2:4]}:00", f"{d} {t[:2]}:{t[2:4]}:59"


def canon_call(call):
    """The call qso_log.db looks the worked calls up by: the part with a digit in its first three characters and 4
    long or more, ON6URE of PA/ON6URE/P (src/util.cpp util_canonize_callsign)"""
    for part in call.split("/"):
        if len(part) >= 4 and re.search(r'[0-9]', part[:3]):
            return part
    return call


def db_values(rec):
    """ts, call, canonized call, band, mode and frequency of a record as qso_log.db has them; None for a band, mode
    or frequency the record does not give (the row keeps its own)"""
    f, key = adif_fields(rec), qso_key(rec)
    try:
        mhz = float(f.get("freq", ""))
    except ValueError:
        mhz = None
    mhz = mhz if mhz and mhz > 0 else None
    band = f.get("band", "").strip().lower()
    band = int(band[:-1]) if re.fullmatch(r'[0-9]{1,3}m', band) else None
    if band not in [b[2] for b in QSO_DB_BANDS]:
        khz = mhz * 1000 if mhz else -1
        # a band the log does not number (2m) is 0, as the radio saves it; none at all leaves the row's
        band = next((b[2] for b in QSO_DB_BANDS if b[0] <= khz <= b[1]), 0 if mhz or band is not None else None)
    mode = (f.get("submode") or f.get("mode") or "").strip().upper()
    return db_span(key)[0], key[0], canon_call(key[0]), band, QSO_DB_MODES.get(mode, 0) if mode else None, mhz


def rec_changes(old, new):
    """The fields that differ between two records: [(NAME, value, or None for a field gone)]"""
    a, b = adif_fields(old), adif_fields(new)
    return [(k.upper(), b.get(k)) for k in list(a) + [k for k in b if k not in a] if a.get(k) != b.get(k)]


DB_FIELDS = ("CALL", "QSO_DATE", "TIME_ON", "BAND", "FREQ", "MODE", "SUBMODE")


def follow_db(changes):
    """The changes [(old, new)] into qso_log.db: a QSO deleted, or its call, date, time, band, mode or frequency
    changed. The file is never made here: none on a PC. Returns the notes"""
    if not os.path.isfile(settings.QSO_LOG_DB):
        return []
    where = "remote_callsign = ? COLLATE NOCASE AND ts BETWEEN ? AND ?"
    try:
        # timeout: the GUI writes a QSO in a few ms
        con = sqlite3.connect(f"file:{settings.QSO_LOG_DB}?mode=rw", uri=True, timeout=10)
        try:
            with con:
                for old, new in changes:
                    key = qso_key(old)
                    if not key:
                        continue
                    if new is None:
                        con.execute(f"DELETE FROM qso_log WHERE {where}", (key[0], *db_span(key)))
                    elif qso_key(new) and any(k in DB_FIELDS for k, _ in rec_changes(old, new)):
                        # OR REPLACE: the same call at the same second is one QSO (its UNIQUE index)
                        con.execute("UPDATE OR REPLACE qso_log SET ts = ?, remote_callsign = ?, "
                                    "canonized_remote_callsign = ?, band = coalesce(?, band), "
                                    f"mode = coalesce(?, mode), freq = coalesce(?, freq) WHERE {where}",
                                    (*db_values(new), key[0], *db_span(key)))
        finally:
            con.close()
    except sqlite3.Error as ex:
        return [f"the worked-before list (qso_log.db) not changed: {ex}"]
    return []


def follow_app_log(path, changes):
    """The changes [(old, new)] into an app's own ADIF file (ft_log.adi, js8call_log.adi): the record of the same QSO
    deleted, or the fields that changed changed in it. The file is written once, under the lock on its folder the GUI
    takes to append (src/field/flog.c field_log_append, src/js8/qso_book.cpp). Returns the notes"""
    keyed = [(qso_key(old), old, new) for old, new in changes]
    keyed = [c for c in keyed if c[0] and (c[2] is None or rec_changes(c[1], c[2]))]
    if not keyed:
        return []
    try:
        lock = os.open(os.path.dirname(path) or ".", os.O_RDONLY)
    except OSError:
        return []
    try:
        fcntl.flock(lock, fcntl.LOCK_EX)
        try:
            with open(path, "rb") as f:
                raw = f.read()
        except FileNotFoundError:
            return []
        head, parts = adif_split(raw)
        out, hit = [], False
        for p in parts[:-1]:
            k = qso_key(p)
            c = next((c for c in keyed if same_qso(k, c[0])), None) if k else None
            if c:
                hit = True
                if c[2] is None:
                    continue
                for name, v in rec_changes(c[1], c[2]):
                    p = adif_set(p, name, v) if v is not None else adif_del(p, name)
            out.append(p)
        if hit:
            tmp = path + ".tmp"
            with open(tmp, "wb") as f:
                f.write(head + b"<eor>".join(out + parts[-1:]))
                f.flush()
                os.fsync(f.fileno())
            os.replace(tmp, path)
    except OSError as ex:
        return [f"{os.path.basename(path)} not changed: {ex.strerror}"]
    finally:
        os.close(lock)   # releases the lock
    return []


def follow_qsos(changes):
    """The QSOs deleted or changed in a log here, [(old, new)], deleted or changed in qso_log.db, ft_log.adi and
    js8call_log.adi too. Returns what could not be done, for the page"""
    if not changes:
        return []
    notes = follow_db(changes)
    for path in (settings.FT_LOG, settings.JS8_LOG):
        notes += follow_app_log(path, changes)
    return notes


def worked_rows():
    """The QSOs of qso_log.db, [(rowid, qso_key)], the key None for a ts that is no date and time; [] without it"""
    if not os.path.isfile(settings.QSO_LOG_DB):
        return []
    try:
        con = sqlite3.connect(f"file:{settings.QSO_LOG_DB}?mode=ro", uri=True, timeout=10)
        try:
            rows = con.execute("SELECT rowid, ts, remote_callsign FROM qso_log").fetchall()
        finally:
            con.close()
    except sqlite3.Error:
        return []
    out = []
    for rowid, ts, call in rows:
        m = re.fullmatch(r'([0-9]{4})-([0-9]{2})-([0-9]{2}) ([0-9]{2}):([0-9]{2}):([0-9]{2})', str(ts or ""))
        out.append((rowid, (str(call or "").upper(), "".join(m.groups()[:3]), "".join(m.groups()[3:])) if m else None))
    return out


def worked_extra(keys=None):
    """The rowids of the QSOs in qso_log.db that are in none of the logs here (imported, or deleted here before),
    and how many it holds. keys: the qso_keys of the logs' QSOs, when the caller has read them already"""
    if keys is None:
        keys = [qso_key(rec) for log in field_logs() for rec in log_records(log["name"])]
    exact = {k for k in keys if k and len(k[2]) == 6}
    minute = {k for k in keys if k and len(k[2]) == 4}
    rows = worked_rows()
    extra = [rowid for rowid, key in rows
             if not key or (key not in exact and (key[0], key[1], key[2][:4]) not in minute)]
    return extra, len(rows)


@app.delete('/api/field/logs/<name>/<n:int>')
def delete_qso(name, n):
    return edit_qso(name, n, lambda rec: None, bottle.request.query.get("id", ""))


@app.put('/api/field/logs/<name>/<n:int>')
def put_qso(name, n):
    """JSON {"call", "rst_sent", "rst_rcvd", "ref"?}: the QSO's call, reports and the other station's
    reference, of any programme ("" none; left as it is when missing)."""
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    if not isinstance(data, dict):
        return api_error(400, "Invalid QSO")
    call = str(data.get("call", "")).strip().upper()
    rs, rr = str(data.get("rst_sent", "")).strip(), str(data.get("rst_rcvd", "")).strip()
    rst = r'[+-]?\d{1,3}'     # 59, 599, FT8 dB (-10)
    if not re.fullmatch(r'[A-Z0-9/]{3,15}', call) or not re.fullmatch(rst, rs) or not re.fullmatch(rst, rr):
        return api_error(400, "Invalid QSO")
    ref = data.get("ref")
    if ref is not None:
        ref = str(ref).strip().upper()
        if ref and not ref_prog(ref_norm(ref)) and not gma_ref(ref):
            return api_error(400, "Invalid reference")

    def change(rec):
        rec = adif_set(adif_set(adif_set(rec, "CALL", call), "RST_SENT", rs), "RST_RCVD", rr)
        return rec if ref is None else set_ref(rec, ref)
    return edit_qso(name, n, change, bottle.request.query.get("id", ""))


@app.delete('/api/field/logs/<name>')
def delete_field_log(name):
    if not name.endswith(".adi") or os.path.basename(name) != name:
        return api_error(400, "Not a log")
    if name == field_active_log():
        return api_error(409, "This activation is still running: end it on the radio first")
    recs = log_records(name)
    try:
        os.remove(field_path("logs", name))
    except FileNotFoundError:
        return api_error(404, "Not found")
    notes = follow_qsos([(rec, None) for rec in recs])   # its QSOs no longer worked (#284)
    return dict(get_field(), **({"note": "; ".join(notes)} if notes else {}))


# Logs page: every QSO of every log in <FIELD_DIR>/logs (the day's logs YYYYMMDD.adi and the activations),
# to see, filter, edit, delete and export. QSOs are addressed as (file, n) as edit_qso() counts them.

def adif_fields(rec):
    """The fields of an ADIF record, names in lower case, values as text; lengths in bytes (adif_split)."""
    out, i = {}, 0
    for m in re.finditer(rb'<(\w+):(\d+)(?::\w)?>', rec):
        if m.start() < i:
            continue
        n = int(m.group(2))
        out[m.group(1).decode().lower()] = rec[m.end():m.end() + n].decode(errors="replace")
        i = m.end() + n
    return out


def log_records(name, strict=False):
    """The QSO records of a log, bytes (records without CALL do not count, as in edit_qso)."""
    try:
        with open(field_path("logs", name), "rb") as f:
            data = f.read()
    except OSError as ex:
        if strict and not isinstance(ex, FileNotFoundError):
            raise
        return []
    return [p for p in adif_split(data)[1][:-1] if re.search(rb'<call:\d+', p, re.I)]


def log_row(name, n, rec):
    q = adif_fields(rec)
    if q.get("submode"):   # MFSK with SUBMODE FT4, JS8, FT2, JTTY, PSK with PSK31: the submode names it
        q["mode"] = q["submode"]
    return dict(q, file=name, n=n, id=rec_id(rec))


@app.get('/api/field/activation')
def panel_activation():
    """The Panel's log destination and the last complete QSO in it, independent of browser receipts."""
    bottle.response.set_header("Cache-Control", "no-store")
    state = field_state()
    wl = wavelog_read()
    sid = wl.get("station_id", "")
    active, calls, keys = qrz_read()
    result = dict(context="", station=read_callsign(), grid=read_param("qth"),
                  profile="Automatic" if sid == "auto" else wl.get("station_name") or sid,
                  qrz_profile=calls[active - 1] if keys[active - 1] else "")
    if state.get("active") != "1":
        return result

    name = os.path.basename(state.get("log", ""))
    prog, _, rest = state.get("ref", "").partition("\t")
    ref = rest.partition("\t")[0]
    start = state.get("start", "")
    if not name.endswith(".adi") or not ref or not prog or not start.isdigit():
        return api_error(409, "Incomplete activation on the radio")
    programme = {"S": "SOTA", "L": "LH"}.get(prog, REF_SIG.get(prog, prog))
    result.update(context=f"{start}:{prog}:{ref}", ref=ref, programme=programme,
                  spot=state.get("spot", ""), upload=state.get("upload", ""), count=0, last=None)
    # Wait for the radio's fsync or the Logs editor's rename. A new activation has no file yet.
    lock = os.open(field_path("logs"), os.O_RDONLY)
    try:
        fcntl.flock(lock, fcntl.LOCK_SH)
        records = log_records(name, strict=True)
    finally:
        os.close(lock)
    if records:
        last = log_row(name, len(records) - 1, records[-1])
        key = uploads.qso(last)
        # QRZ's key omits the mode. Never take another contact's most recent upload result.
        qrz = next((v[0] for k, v in uploads.qrz_rows().items() if k[:4] + k[5:] == key[:4] + key[5:]), "")
        result.update(count=len(records), last=last, qrz=qrz, wavelog=uploads.wavelog_rows().get(key, ("", ""))[0])
    return result


@app.route('/logs')
def logs_page():
    return bottle.template('logs')


def ft_log_id():
    """Identify the copy shown on the Logs page without reading the whole file."""
    st = os.stat(settings.FT_LOG)
    return f"{st.st_ino}-{st.st_size}-{st.st_mtime_ns}"


@app.get('/api/logs')
def get_logs():
    """The QSOs; "worked": how many QSOs the FT8, FT4 and JS8 apps count as worked (qso_log.db), and how many of them
    are in none of these logs (worked_extra)"""
    qsos, keys = [], []
    for log in field_logs():
        for n, rec in enumerate(log_records(log["name"])):
            qsos.append(log_row(log["name"], n, rec))
            keys.append(qso_key(rec))
    extra, total = worked_extra(keys)
    try:
        ft_log = ft_log_id()
    except OSError:
        ft_log = None
    return {"qsos": qsos, "active": field_active_log(), "worked": {"total": total, "extra": len(extra)},
            "ft_log": ft_log}


@app.delete('/api/logs/ft')
def delete_ft_log():
    """Remove only the FT app's ADIF file. Confirm the same copy under field_log_append's directory lock."""
    confirmed = bottle.request.query.get("confirm")
    if not confirmed:
        return api_error(400, "Confirm deletion of ft_log.adi first.")
    try:
        lock = os.open(os.path.dirname(settings.FT_LOG) or ".", os.O_RDONLY)
        try:
            fcntl.flock(lock, fcntl.LOCK_EX)
            if confirmed != ft_log_id():
                return api_error(409, "ft_log.adi changed. Reload the page and check for new contacts before deleting.")
            os.remove(settings.FT_LOG)
        finally:
            os.close(lock)
    except FileNotFoundError:
        return api_error(404, "There is no ft_log.adi to delete.")
    except OSError as ex:
        return api_error(500, f"Could not delete ft_log.adi. {ex.strerror}")
    return {"status": "OK"}


@app.post('/api/logs/delete')
def delete_log_qsos():
    """JSON {"qsos": [{"file", "n", "id"}, ...]}: those QSOs deleted, each log written once, then from the radio's
    other stores (follow_qsos). Delete shown went a request a QSO, each rewriting ft_log.adi too. Not while one of
    them is in the activation running on the radio. A QSO the file no longer holds is counted as stale"""
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    items = data.get("qsos") if isinstance(data, dict) else None
    if not isinstance(items, list) or not all(isinstance(q, dict) for q in items):
        return api_error(400, "Which QSOs")
    by_file = {}
    for q in items:
        name, rid = str(q.get("file", "")), str(q.get("id", ""))
        try:
            n = int(q.get("n", -1))
        except (TypeError, ValueError):
            n = -1
        if not name.endswith(".adi") or os.path.basename(name) != name or not re.fullmatch(r'[0-9a-f]{12}', rid):
            return api_error(400, "Which QSOs")
        by_file.setdefault(name, []).append((n, rid, lambda rec: None))
    if field_active_log() in by_file:
        return api_error(409, "The activation running on the radio is in the list: end it first")
    changed, stale = [], 0
    for name, edits in sorted(by_file.items()):
        err, done, left = edit_records(name, edits)
        changed += done
        stale += len(edits) if err else len(left)
    return ok_noted(follow_qsos(changed), deleted=len(changed), stale=stale)


@app.post('/api/logs/worked/forget')
def forget_worked():
    """The QSOs the FT8, FT4 and JS8 apps count as worked that are in none of the logs here taken out of
    qso_log.db (worked_extra): those deleted here by an older firmware, and the ones imported from
    incoming_log.adi, which were never here"""
    extra, _ = worked_extra()
    if extra:
        try:
            con = sqlite3.connect(f"file:{settings.QSO_LOG_DB}?mode=rw", uri=True, timeout=10)
            try:
                with con:
                    con.executemany("DELETE FROM qso_log WHERE rowid = ?", [(r,) for r in extra])
            finally:
                con.close()
        except sqlite3.Error as ex:
            return api_error(500, f"Not done: {ex}")
    return {"status": "OK", "forgot": len(extra)}


# Editable fields and what they may hold (no < or >: they would break the ADIF tags)
LOG_FIELDS = {"call": r'[A-Z0-9/]{3,15}', "qso_date": r'\d{8}', "time_on": r'\d{4}(\d{2})?',
              "band": r'\d{1,4}(\.\d+)?C?M|', "freq": r'\d{1,4}(\.\d{1,6})?|', "mode": r'[A-Z0-9-]{1,12}|',
              "rst_sent": r'[+-]?\d{1,3}|', "rst_rcvd": r'[+-]?\d{1,3}|', "name": r'[^<>]{0,40}',
              "qth": r'[^<>]{0,40}', "gridsquare": r'([A-R]{2}\d{2}([A-X]{2})?)?', "comment": r'[^<>]{0,80}',
              "sota_ref": r'(%s)?' % SOTA_REF, "pota_ref": r'(%s)?' % POTA_REF,
              "ref": r'[A-Z0-9/ -]{0,15}'}   # the other station's reference, any programme (BEL 002): set_ref
# The modes ADIF files as a SUBMODE (the radio logs FT4, JS8, FT2 and JTTY under MFSK, PSK31 and PSK63 under PSK).
# MSK144 is a MODE of its own in ADIF, as FT8 is
SUBMODE_OF = {"FT4": "MFSK", "JS8": "MFSK", "FT2": "MFSK", "JTTY": "MFSK", "FST4": "MFSK", "FST4W": "MFSK",
              "Q65": "MFSK", "PSK31": "PSK", "PSK63": "PSK"}


def log_unchanged(q, k, v):
    """Whether v, put_log_qso's cleaned value of field k, is what the Logs page showed of the record (its fields q,
    as get_logs gives them). The page sends every column back: one not edited is left as it is, bytes and all.
    Written again, a NAME or COMMENT that is not UTF-8 (a log from elsewhere) went back as U+FFFD, and the time
    lost its seconds (the page shows hh:mm), which made the QSO another one for the Wavelog upload (its qso_key)"""
    if k == "ref":   # logs.html ref(): SOTA_REF, POTA_REF, or SIG_INFO but a park's
        sig_info = "" if q.get("sig", "").upper() == "POTA" else q.get("sig_info", "")
        old = q.get("sota_ref") or q.get("pota_ref") or sig_info
    elif k == "mode":   # the submode where there is one
        old = q.get("submode") or q.get("mode", "")
    else:
        old = q.get(k, "")
    old = old.strip() if k in ("name", "qth", "comment") else old.strip().upper()
    if k == "time_on" and len(v) == 4:   # hh:mm on the page
        old = old[:4]
    return v == old


@app.put('/api/logs/<name>/<n:int>')
def put_log_qso(name, n):
    """JSON {field: value} for any of LOG_FIELDS; an empty value removes the field (CALL and the date stay)."""
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    if not isinstance(data, dict) or not data:
        return api_error(400, "Invalid QSO")
    clean = {}
    for k, v in data.items():
        v = str(v).strip()
        v = v if k in ("name", "qth", "comment") else v.upper()
        if k not in LOG_FIELDS or not re.fullmatch(LOG_FIELDS[k], v) or (k in ("call", "qso_date", "time_on") and not v) \
                or (k in ("ref", "sota_ref", "pota_ref") and v and not ref_prog(ref_norm(v)) and not gma_ref(v)):
            return api_error(400, f"Invalid {k.upper()}: {v}")
        clean[k] = v
    # The other station's reference: "ref", or the sota_ref / pota_ref pair older pages send (one of
    # them, the other empty), written through set_ref so SIG and SIG_INFO follow
    if "ref" not in clean and ("sota_ref" in clean or "pota_ref" in clean):
        clean["ref"] = clean.get("sota_ref") or clean.get("pota_ref") or ""
    clean.pop("sota_ref", None)
    clean.pop("pota_ref", None)

    def change(rec):
        shown = adif_fields(rec)
        for k, v in clean.items():
            if log_unchanged(shown, k, v):
                continue
            if k == "ref":
                rec = set_ref(rec, v)
            elif k == "mode":
                # The page shows the submode where there is one (JS8, FT4) and sends that name
                # back: written as the MODE/SUBMODE pair ADIF defines, and a mode without a
                # submode takes the old SUBMODE with it (audit B17)
                if v in SUBMODE_OF:
                    rec = adif_set(adif_set(rec, "MODE", SUBMODE_OF[v]), "SUBMODE", v)
                else:
                    rec = adif_del(adif_set(rec, "MODE", v) if v else adif_del(rec, "MODE"), "SUBMODE")
            else:
                # A band as the radio writes it, 40m: the page sends it in capitals (#174)
                v = v.lower() if k == "band" else v
                rec = adif_set(rec, k.upper(), v) if v else adif_del(rec, k.upper())
        return rec
    return edit_qso(name, n, change, bottle.request.query.get("id", ""))


def adif_header(title):
    """The header of an ADIF file the radio writes, as the GUI's logs have it (src/field/flog.c field_adif_header):
    title as its first line, ADIF 3.1.8, the program and its version (left out when it can't be read)."""
    try:
        with open(settings.APP_VERSION) as f:
            ver = f.read().strip().encode()
    except OSError:
        ver = b""
    prog = b" <PROGRAMVERSION:%d>%s" % (len(ver), ver) if ver else b""
    return title.encode() + b"\n<ADIF_VER:5>3.1.8 <PROGRAMID:9>OpenX6X00" + prog + b" <eoh>\n"


@app.post('/logs/export')
def export_logs():
    """Form field sel = "file:id,file:id,...", fmt = adi | csv: those QSOs as one ADIF or CSV download."""
    want = {}
    for item in bottle.request.forms.get("sel", "").split(","):
        name, _, rid = item.rpartition(":")
        if name.endswith(".adi") and os.path.basename(name) == name and re.fullmatch(r'[0-9a-f]{12}', rid):
            want.setdefault(name, set()).add(rid)
    recs = [rec for name in sorted(want) for rec in log_records(name) if rec_id(rec) in want[name]]
    stamp = time.strftime("%Y%m%d-%H%M")
    if bottle.request.forms.get("fmt") == "csv":
        # SUBMODE beside MODE: PSK31 and PSK63 are both MODE PSK, FT4, JS8 and JTTY all MFSK
        cols = ["qso_date", "time_on", "call", "band", "freq", "mode", "submode", "rst_sent", "rst_rcvd", "name", "qth",
                "gridsquare", "sota_ref", "pota_ref", "sig", "sig_info", "my_sota_ref", "my_pota_ref", "my_sig",
                "my_sig_info", "comment"]
        out = io.StringIO()
        w = csv.writer(out)
        w.writerow([c.upper() for c in cols])
        for rec in recs:
            f = adif_fields(rec)
            w.writerow([f.get(c, "") for c in cols])
        body, ext, mime = out.getvalue(), "csv", "text/csv"
    else:
        # The records' bytes, their lengths hold: an FT8 QSO as ft_log.adi has it too (#174)
        body = adif_header("OpenX6X00 log export") + b"".join(rec.strip() + b" <eor>\n" for rec in recs)
        ext, mime = "adi", "text/plain"
    bottle.response.content_type = mime + "; charset=utf-8"
    bottle.response.set_header("Content-Disposition", f'attachment; filename="x6100-log-{stamp}.{ext}"')
    return body


# The keyboard modes' text log (src/digi_textlog.c, #55): <TEXTLOG_DIR>/YYYY-MM-DD.txt, a line for each line PSK31,
# PSK63, Olivia and JTTY received or sent and RTTY received, one file a UTC day; the GUI keeps the folder within the
# size limit of Settings > General > TEXT LOG. Listed on the Logs page, read in the browser, downloaded, deleted.
TEXTLOG_NAME = re.compile(r"\d{4}-\d{2}-\d{2}\.txt")


def textlog_files():
    try:
        names = os.listdir(settings.TEXTLOG_DIR)
    except OSError:
        return []
    files = []
    for name in names:
        path = os.path.join(settings.TEXTLOG_DIR, name)
        try:   # the GUI may delete the oldest day (the size limit) while the list is made
            if not TEXTLOG_NAME.fullmatch(name) or not os.path.isfile(path):
                continue
            n = os.stat(path).st_size
        except OSError:
            continue
        files.append({"name": name, "day": name[:10], "bytes": n, "size": fmt_size(n)})
    return sorted(files, key=lambda f: f["name"], reverse=True)


@app.get('/api/textlog')
def get_textlog():
    files = textlog_files()
    return {"files": files, "total": fmt_size(sum(f["bytes"] for f in files))}


@app.get('/textlog/<name>')
def textlog_file(name):
    """A day's text in the browser, or with ?dl=1 as a download. Plain text that is never sniffed into a page: the
    text is what came over the air, and anyone on the band can send "<script>". Never kept by the browser either
    (as Files and the Gallery): today's file grows, and a copy the browser took for fresh by its age (it has a
    Last-Modified and no Cache-Control) would be shown again without the lines that came since"""
    if not TEXTLOG_NAME.fullmatch(name):
        raise bottle.HTTPError(404, "Not found")
    r = bottle.static_file(name, root=settings.TEXTLOG_DIR, mimetype="text/plain",
                           download=name if bottle.request.query.get("dl") else False)
    r.set_header("X-Content-Type-Options", "nosniff")
    r.set_header("Cache-Control", "private, no-cache, no-store")
    return r


@app.delete('/api/textlog/<name>')
def delete_textlog(name):
    if not TEXTLOG_NAME.fullmatch(name):
        return api_error(400, "Not a day of the text log")
    try:
        os.remove(os.path.join(settings.TEXTLOG_DIR, name))
    except FileNotFoundError:
        return api_error(404, "Not found")
    except OSError as e:
        return api_error(500, f"Can't delete: {e}")
    return get_textlog()


# The GUI's local configurator socket (src/cfg_socket.cpp): one JSON object per line, one answer line


def cfg_connect(timeout):
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.settimeout(timeout)
    try:
        sock.connect(settings.CFG_SOCK)
    except OSError:
        sock.close()
        raise
    return sock


# Memories: MEM button slots (params.db, table `memory`) and named channels
# (channels.json, same format as the radio GUI, src/channel_list.c)
# Names and enum values are x6100_mode_t / x6100_agc_t from x6100_control
MODES = ["LSB", "LSB-D", "USB", "USB-D", "CW", "CWR", "AM", "NFM", "SAM", "WFM"]
AGCS = ["OFF", "SLOW", "FAST", "AUTO"]
MEM_SLOTS = range(1, 10)  # MEM_HKEY_MAX_ID in src/main_screen.h; 10 is the GUI's backup slot
CHANNELS_MAX = 100
CHANNEL_NAME_RE = re.compile(r"[ -~]{0,31}")
# The apps a channel may open when it is recalled on the radio (#346), as channels.json's "app" names them
# (app_ids in src/channel_list.c); no "app" key: the channel only tunes
CHANNEL_APPS = ("RTTY", "WEFAX", "NAVTEX", "SSTV")
CHANNEL_APP_MAX = 11   # bytes the GUI holds of one (CHANNEL_APP_MAX - 1): a longer one is no app to it
# Where the radio tunes a MEM slot or a channel, Hz: both go through cp_fg_freq, which takes any other frequency to
# the nearest edge (clamp_to_valid_hw_freq, src/cfg/settings_manager.h). HF, and 70-500 MHz through a transverter;
# the X6200 also FM broadcast and the airband and the WR12's 54 MHz-1 GHz, so all of 0.1-1000 MHz. The model's,
# whatever is on now: a slot or a channel for a transverter or the WR12 stays good while it is off
TUNE_RANGES = {"x6100": ((100_000, 55_000_000), (70_000_000, 500_000_000)),
               "x6200": ((100_000, 1_000_000_000),)}


def radio_model():
    """x6100 or x6200, from the device tree, as x6100-update tells them apart"""
    try:
        with open(settings.DEVICE_TREE, "rb") as f:
            return "x6200" if b"xiegu,x6200" in f.read() else "x6100"
    except OSError:
        return "x6100"


def tune_ranges():
    return TUNE_RANGES[radio_model()]


def parse_entry(data, named, shown=None):
    """Validated slot/channel dict from request JSON; ValueError with a message. shown: the channel as the page
    showed it; a field the request leaves as shown is not checked and not in the dict, so the entry keeps it as the
    file has it (a name or a frequency the page would not take, a fraction of a hertz). A channel's "app" (#346) is
    in the dict only when the request has one that is not as shown: one of CHANNEL_APPS, or "" for none, which
    channel_entry() takes out of the entry. A request without it (a page from before it) leaves the entry's"""
    if not isinstance(data, dict):
        raise ValueError("Invalid request")
    shown = shown or {}

    def same(key):
        return key in shown and type(data.get(key)) is type(shown[key]) and data.get(key) == shown[key]
    freq = data.get("frequency")
    ranges = tune_ranges()
    if not same("frequency") and (isinstance(freq, bool) or not isinstance(freq, int)
                                  or not any(lo <= freq <= hi for lo, hi in ranges)):
        raise ValueError("Frequency must be " + " or ".join(f"{lo / 1e6:g}-{hi / 1e6:g}" for lo, hi in ranges)
                         + " MHz")
    if data.get("mode") not in MODES:
        raise ValueError("Invalid mode")
    if data.get("agc") not in AGCS:
        raise ValueError("Invalid AGC")
    for key in ("pre", "att"):
        if not isinstance(data.get(key), bool):
            raise ValueError(f"Invalid {key.upper()}")
    entry = {"frequency": freq, "mode": data["mode"], "agc": data["agc"], "pre": data["pre"], "att": data["att"]}
    if named:
        name = data.get("name")
        if not same("name") and (not isinstance(name, str) or not CHANNEL_NAME_RE.fullmatch(name)):
            raise ValueError("Invalid name: up to 31 printable ASCII characters")
        entry = {"name": name, **entry}
        if "app" in data:
            app_id = data["app"]
            if not isinstance(app_id, str) or app_id != shown.get("app", "") and app_id not in ("",) + CHANNEL_APPS:
                raise ValueError("Invalid app: " + ", ".join(CHANNEL_APPS) + " or none")
            if app_id != shown.get("app", ""):
                entry["app"] = app_id
    return {k: v for k, v in entry.items() if not same(k)}


def api_error(status, msg):
    bottle.response.status = status
    return {"status": "error", "msg": msg}


@app.route('/memories')
def memories():
    ranges = tune_ranges()
    return bottle.template('memories', mhz=(ranges[0][0] / 1e6, ranges[-1][1] / 1e6))


def read_slots(dbcon):
    vals = {}
    for id_, name, val in dbcon.execute("SELECT id, name, val FROM memory"):
        vals.setdefault(id_, {})[name] = val
    slots = []
    for id_ in MEM_SLOTS:
        v = vals.get(id_, {})
        if "vfoa_freq" in v:  # the GUI treats a slot without vfoa_freq as empty
            slots.append({"id": id_, "frequency": v["vfoa_freq"],
                          "mode": MODES[v.get("vfoa_mode", 0) % len(MODES)],
                          "agc": AGCS[v.get("vfoa_agc", 0) % len(AGCS)],
                          "pre": bool(v.get("vfoa_pre", 0)), "att": bool(v.get("vfoa_att", 0))})
        else:
            slots.append({"id": id_, "frequency": None})
    return {"slots": slots}


@app.get('/api/memories')
def get_memories(dbcon):
    return read_slots(dbcon)


@app.put('/api/memories/<id:int>')
def set_memory(dbcon, id):
    if id not in MEM_SLOTS:
        return api_error(404, "No such slot")
    try:
        e = parse_entry(bottle.request.json, False)
    except ValueError as ex:
        return api_error(400, str(ex))
    vals = {"vfoa_freq": e["frequency"], "vfoa_mode": MODES.index(e["mode"]), "vfoa_agc": AGCS.index(e["agc"]),
            "vfoa_pre": int(e["pre"]), "vfoa_att": int(e["att"])}
    try:
        with dbcon:
            dbcon.executemany("INSERT OR REPLACE INTO memory(id, name, val) VALUES(?, ?, ?)",
                              [(id, k, v) for k, v in vals.items()])
    except sqlite3.Error as ex:
        return api_error(500, f"Can't save: {ex}")
    return read_slots(dbcon)


@app.delete('/api/memories/<id:int>')
def clear_memory(dbcon, id):
    if id not in MEM_SLOTS:
        return api_error(404, "No such slot")
    try:
        with dbcon:
            dbcon.execute("DELETE FROM memory WHERE id = ?", (id,))
    except sqlite3.Error as ex:
        return api_error(500, f"Can't save: {ex}")
    return read_slots(dbcon)


@app.route('/cw_messages')
def cw_messages():
    return bottle.template('cw_messages')


# Display: the screen options of Settings > Display, read and set live through the GUI socket
# (disp_get / disp_set, src/cfg_socket.cpp); the GUI checks names and ranges

def display_call(cmd):
    try:
        with cfg_connect(3) as sock, sock.makefile("rb") as f:
            sock.sendall(json.dumps(cmd).encode() + b"\n")
            return json.loads(f.readline() or b"{}")
    except (OSError, ValueError):
        return None


@app.route('/display')
def display():
    return bottle.template('display')


@app.get('/api/display')
def display_get():
    reply = display_call({"cmd": "disp_get"})
    if not reply or reply.get("t") != "disp":
        return api_error(503, "Radio GUI not reachable")
    reply.pop("t", None)
    return reply


@app.post('/api/display')
def display_set():
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    if not isinstance(data, dict) or not isinstance(data.get("name"), str) or len(data["name"]) > 23:
        return api_error(400, "Invalid option")
    cmd = {"cmd": "disp_set", "text": data["name"]}
    if data["name"] == "theme":
        if not isinstance(data.get("theme"), str) or len(data["theme"]) > 31:
            return api_error(400, "Invalid theme")
        cmd["theme"] = data["theme"]
    else:
        if data["name"] == "app_hide":      # an app out of the radio's APP menus or back (#351), by its name
            if not isinstance(data.get("app"), str) or not re.fullmatch(r"[a-z0-9]{1,23}", data["app"]):
                return api_error(400, "Invalid app")
            cmd["app"] = data["app"]
        val = data.get("val")
        if not isinstance(val, int) or isinstance(val, bool):
            return api_error(400, "Invalid value")
        cmd["val"] = val
    reply = display_call(cmd)
    if reply is None:
        return api_error(503, "Radio GUI not reachable")
    if reply.get("t") != "ok":
        return api_error(409, reply.get("err", "Rejected by the radio"))
    return {"status": "OK"}


def winlink_readiness(call, app, storage_ok):
    st = winlink_state()
    if st.get("data2g") == "running":
        return "Data2G · experimental in APP > Mail, receive unavailable"
    m, radio = st["modem_choice"], st["radio"]
    names = {"ardop": "ARDOP", "mercury": "Mercury", "xara": "XARA", "verityrf": "VerityRF"}
    account = st["mycall"] or max(call.upper().split("/"), key=len)
    checks = [account or "set a callsign"]
    for other in WINLINK_MODEMS:
        if other != m and st[other] == "running":
            checks.append(names[m] + " selected but " + names[other] + " still running")
    if not storage_ok:
        checks.append("check mail storage")
    if app:
        checks.append("close " + app)
    if not st["enabled"]:
        checks.append("Winlink off")
    elif st["state"] == "error":
        checks.append(st["text"])
    elif st["pat"] != "running":
        checks.append("Pat " + st["pat"])
    elif st[m] != "running":
        checks.append("modem " + st[m])
    elif st.get("service") != "running":
        checks.append("check Winlink service")
    elif st.get("modem") not in ("ready", "behind") or radio.get("modem") != "connected":
        checks.append("waiting for radio audio")
    else:
        checks.append("audio connected" if st["modem"] == "ready" else "audio fell behind")
        if radio.get("simplex"):
            checks.append(radio["simplex"])
        if radio.get("locked"):
            checks.append("unlock tuning")
        if radio.get("swr_hold") and radio.get("swr_hold_here", 1):
            checks.append("SWR hold")
    return names[m] + " · " + ", ".join(checks)


@app.get('/api/station/readiness')
def station_readiness():
    """Advisory only. Never start an app, set the clock or key the radio to test it."""
    bottle.response.set_header("Cache-Control", "no-store")
    r = display_call({"cmd": "readiness_get"})
    if not r or r.get("t") != "readiness":
        return api_error(503, "Station checks unavailable")

    clock = r["clock"] or "unknown accuracy"
    if r.get("last_sync"):
        clock += " · last set by " + r["last_by"] + time.strftime(" %Y-%m-%d %H:%M UTC", time.gmtime(r["last_sync"]))
    try:
        path = settings.FILEBROWSER_PATH
        fs = os.statvfs(path)
        free = fs.f_bavail * fs.f_frsize
        writable = not (fs.f_flag & os.ST_RDONLY) and os.access(path, os.W_OK | os.X_OK)
        space = f"{free / 1073741824:.1f} GB" if free >= 1073741824 else fmt_size(free)
        access = "read-only" if not writable else "writable" if free else "full"
        storage = access + " · " + space + " free"
        storage_ok = writable and free > 0
    except OSError:
        storage, storage_ok = "unknown", False

    app = r["app"]
    ft8, cw = [], []
    if not r["callsign"]:
        ft8.append("set a callsign to transmit")
    if not r["clock"]:
        ft8.append("check clock sync")
    if app != "FT8":
        ft8.append("switch from " + app + " to FT8" if app else "open FT8")
    if not storage_ok:
        ft8.append("check card for logging")
    if app:
        cw.append("close " + app)
    if r["mode"] not in ("CW", "CWR"):
        cw.append("select CW or CWR (now " + r["mode"] + ")")
    if r["train"]:
        cw.append("turn off KEY > Train")
    if r["refusal"]:
        cw.append(r["refusal"])
        if app == "FT8":
            ft8.append(r["refusal"])

    return dict(station=(r["callsign"] or "No callsign") + " · " + (r["grid"] or "no locator"),
                clock=clock, storage=storage, mic=r["mic"], app=app or "none",
                winlink=winlink_readiness(r["callsign"], app, storage_ok),
                ft8=", ".join(ft8) or "FT8 open", cw=", ".join(cw) or r["mode"] + " · Train off")


# Phone station API (martinoIU2IJW). The saved callsign and QTH are read-only here.
def station_reply(reply):
    if not reply:
        return api_error(503, "Radio GUI not reachable")
    if reply.get("t") != "station":
        err = reply.get("err", "Rejected by the radio")
        return api_error(409 if err == "The radio is transmitting" else 503 if err.startswith("Busy") else 400, err)
    reply.pop("t")
    return dict(reply, status="OK")


@app.get('/api/station')
def station_get():
    return station_reply(display_call({"cmd": "station_get"}))


@app.post('/api/station')
def station_set():
    def unique_fields(pairs):
        fields = dict(pairs)
        if len(fields) != len(pairs):
            raise ValueError("Duplicate station field")
        return fields

    req = bottle.request
    if req.content_type.split(";", 1)[0].strip().lower() != "application/json":
        return api_error(400, "Send the position as JSON")
    try:
        raw = req.body.read(1025)
        if len(raw) > 1024:
            return api_error(413, "Position request too large")
        data = json.loads(raw, object_pairs_hook=unique_fields)
    except (ValueError, RecursionError):
        return api_error(400, "Invalid position request")
    if not isinstance(data, dict) or not {"lat", "lon"} <= data.keys() <= {"lat", "lon", "acc"}:
        return api_error(400, "Send lat, lon and optional acc only. Callsign and locator are read-only")
    for key, low, high in (("lat", -90, 90), ("lon", -180, 180), ("acc", 0, 1000)):
        value = data.get(key, 0)
        if isinstance(value, bool) or not isinstance(value, (int, float)) or not low <= value <= high:
            return api_error(400, f"Invalid {key}")
    return station_reply(display_call(dict(data, cmd="station_pos")))


# The own TX list (#247): Settings > TX Cal > TX ranges > Own list, one "from-to" a line in MHz. The file is kept
# here as written; the GUI reads it (src/cfg/tx_ranges.c) and says what it took, the lines it could not read too

TX_RANGES_MAX = 8 * 1024    # 64 ranges with a comment each


@app.get('/api/tx_ranges')
def tx_ranges_get():
    try:
        with open(settings.TX_RANGES_FILE, encoding="utf-8", errors="replace") as f:
            return {"text": f.read(TX_RANGES_MAX), "missing": False}
    except FileNotFoundError:
        return {"text": "", "missing": True}
    except OSError as ex:
        return api_error(500, f"Can't read {settings.TX_RANGES_FILE}: {ex.strerror}")


@app.post('/api/tx_ranges')
def tx_ranges_set():
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    text = data.get("text") if isinstance(data, dict) else None
    if not isinstance(text, str) or len(text.encode()) > TX_RANGES_MAX:
        return api_error(400, "Invalid list")
    text = text.replace("\r\n", "\n")
    if text and not text.endswith("\n"):
        text += "\n"
    try:
        with config_lock:
            replace_file(settings.TX_RANGES_FILE, lambda f: f.write(text), encoding="utf-8")
    except OSError as ex:
        return api_error(500, f"Can't save: {ex.strerror}")
    reply = display_call({"cmd": "tx_ranges_read"})
    if not reply or reply.get("t") != "tx_ranges":
        return api_error(503, "Saved; the radio's GUI is not reachable, it reads the list at its next start")
    reply.pop("t", None)
    return reply


# Boot picture (#101): the owner's own picture for the start, on the Display page. Kept on the DATA partition
# (settings.BOOT_PICTURE), which updates leave as it is; bootanim/bootanim.c shows it in place of ours, and ours when
# it can't read it. Checked here before it is kept, so the start doesn't fall back to ours unexplained

BOOT_PICTURE_MAX = 2 * 1024 * 1024
BOOT_PICTURE_SIZE = (800, 480)   # the screen, landscape (W and H in bootanim.c)
PNG_DEPTHS = {0: (1, 2, 4, 8, 16), 2: (8, 16), 3: (1, 2, 4, 8), 4: (8, 16), 6: (8, 16)}   # colour type: bit depths
# The radio's libpng (1.6.39) reads the picture at boot as root, with its simplified API. A boot picture needs
# none of these, and each is a way to make that libpng write or read out of bounds, or allocate far past the file:
# an interlaced picture decoded to 8 bits a channel (a heap overflow before 1.6.51), a palette with transparency
# (an out-of-bounds read before 1.6.52), and the chunks that carry compressed text or a colour profile (a 2 MB
# file of them unpacks to more than a gigabyte). zTXt/iTXt/iCCP are kept to a handful: a photo has one or two
PNG_COMPRESSED_CHUNKS = (b"zTXt", b"iTXt", b"iCCP")
BOOT_PICTURE_MAX_COMPRESSED_CHUNKS = 4


def boot_picture_error(data):
    """Why data is no picture the radio can start with, None when it is one: a PNG of the screen's size, every
    chunk whole with its checksum up to IEND (an upload cut short, a damaged file), and none of the shapes that
    the radio's libpng mishandles at boot (interlaced, a palette with transparency, a wall of compressed chunks).
    The size cap is the caller's"""
    if len(data) < 33 or not data.startswith(b"\x89PNG\r\n\x1a\n"):
        return "Not a PNG picture"
    if data[8:16] != b"\0\0\0\x0dIHDR":
        return "Not a PNG picture: its header is missing"
    w, h = int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")
    if (w, h) != BOOT_PICTURE_SIZE:
        return f"The picture is {w}x{h} pixels: the radio needs 800x480, the screen's size"
    depth, colour, compression, filtering, interlace = data[24:29]
    if depth not in PNG_DEPTHS.get(colour, ()) or compression or filtering:
        return "Not a PNG picture the radio can read: an unknown kind of PNG"
    if interlace:
        return "The picture is interlaced: save it without interlacing (Adam7 off)"
    at, kinds, compressed = 8, set(), 0
    while b"IEND" not in kinds:
        n = int.from_bytes(data[at:at + 4], "big")
        if at + 12 + n > len(data):
            return "The file is cut short: upload it again"
        if binascii.crc32(data[at + 4:at + 8 + n]) != int.from_bytes(data[at + 8 + n:at + 12 + n], "big"):
            return "The file is damaged: a checksum in it is wrong"
        kind = data[at + 4:at + 8]
        kinds.add(kind)
        compressed += kind in PNG_COMPRESSED_CHUNKS
        at += 12 + n
    if b"IDAT" not in kinds:
        return "Not a PNG picture: it has no picture data"
    if compressed > BOOT_PICTURE_MAX_COMPRESSED_CHUNKS:
        return "The picture carries too much embedded text or colour-profile data: save a plain PNG"
    if colour == 3 and b"tRNS" in kinds:
        return "The picture is a palette with transparency: save it as a plain RGB or RGBA PNG"
    return None


def boot_picture_state():
    """own: a picture of the owner's is kept, with its size, date and why the radio can't show it ("": it can)"""
    try:
        with open(settings.BOOT_PICTURE, "rb") as f:
            data = f.read(BOOT_PICTURE_MAX + 1)
            when = os.fstat(f.fileno()).st_mtime
    except FileNotFoundError:
        return {"own": False}
    except OSError as e:
        return {"own": True, "size": "", "date": "", "error": f"It can't be read: {e.strerror}"}
    whole = len(data) <= BOOT_PICTURE_MAX   # one over 2 MB put there by hand is not checked
    return {"own": True, "size": fmt_size(len(data)) if whole else "over 2 MB",
            "date": datetime.fromtimestamp(when).strftime("%Y-%m-%d %H:%M"),
            "error": (boot_picture_error(data) or "") if whole else ""}


@app.get('/api/boot_picture')
def get_boot_picture():
    return boot_picture_state()


@app.get('/api/boot_picture/png')
def boot_picture_png():
    """The picture on the Display page: the owner's when there is one, else ours"""
    path = settings.BOOT_PICTURE if os.path.isfile(settings.BOOT_PICTURE) else settings.BOOT_PICTURE_BUILTIN
    response = bottle.static_file(os.path.basename(path), root=os.path.dirname(path), mimetype="image/png")
    response.set_header("Cache-Control", "private, no-cache, no-store")
    return response


@app.post('/api/boot_picture')
def set_boot_picture():
    """A PNG (multipart field "file") kept as the own boot picture, once boot_picture_error finds nothing"""
    if bottle.request.content_length > BOOT_PICTURE_MAX + 65536:
        return api_error(413, "Larger than 2 MB")
    upload = bottle.request.files.get("file")
    if upload is None:
        return api_error(400, "No file")
    data = upload.file.read(BOOT_PICTURE_MAX + 1)
    if len(data) > BOOT_PICTURE_MAX:
        return api_error(413, "Larger than 2 MB")
    err = boot_picture_error(data)
    if err:
        return api_error(400, err)
    try:
        replace_file(settings.BOOT_PICTURE, lambda f: f.buffer.write(data))   # bytes, through the text file's buffer
        os.sync()   # the radio is often switched off at once, to see the picture
    except OSError as e:
        return api_error(500, f"Can't save the picture: {e}")
    return dict(boot_picture_state(), status="OK")


@app.delete('/api/boot_picture')
def delete_boot_picture():
    """Default: the own picture removed, the radio starts with ours again"""
    try:
        os.remove(settings.BOOT_PICTURE)
        os.sync()
    except FileNotFoundError:
        pass
    except OSError as e:
        return api_error(500, f"Can't remove the picture: {e}")
    return dict(boot_picture_state(), status="OK")


# Ethernet and saved WiFi networks, as Settings > Wireless. The GUI checks the values as its own page does.

ETH_FIELDS = ("ip", "mask", "gw", "dns")


@app.route('/network')
def network():
    return bottle.template('network')


# The network name (rootfs/usr/sbin/x6100-hostname): hostname and mDNS, <name>.local
HOSTNAME_TOOL = "/usr/sbin/x6100-hostname"
HOSTNAME_RE = re.compile(r"^[A-Za-z0-9]([A-Za-z0-9-]{0,30}[A-Za-z0-9])?$")


def hostname_state():
    try:
        name = subprocess.run([HOSTNAME_TOOL, "get"], capture_output=True, text=True, timeout=10).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        name = ""
    return {"name": name or socket.gethostname(), "mdns": os.path.exists("/usr/sbin/avahi-daemon")}


@app.get('/api/hostname')
def hostname_get():
    return hostname_state()


@app.post('/api/hostname')
def hostname_set():
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    name = data.get("name") if isinstance(data, dict) else None
    if not isinstance(name, str) or not HOSTNAME_RE.match(name.strip()):
        return api_error(400, "Letters, digits and '-', 1 to 32 characters, not starting or ending with '-'")
    try:
        r = subprocess.run([HOSTNAME_TOOL, "set", name.strip()], capture_output=True, text=True, timeout=30)
    except (OSError, subprocess.SubprocessError) as e:
        return api_error(503, "Can't set the name: %s" % e)
    if r.returncode != 0:
        return api_error(409, r.stderr.strip() or "Name not set")
    return hostname_state()


# The radio's own names (#105, local_host_ok): the ones it has from its network, and the ones its owner adds. Not in
# the Backup, as the network name is not: they are this radio's names on this network, and a second radio that took
# them from a backup would answer to the first one's
OWN_NAMES_REFUSED = ("by another name a page from another site could add its own name here through your browser, so "
                     "this list changes only by one of the radio's own names")


def own_names_state():
    name = socket.gethostname().lower()
    st = {"names": [name + ".local"] + [f"{name}.{d}" for d in network_domains()], "listed": listed_names(),
          "max": OWN_NAMES_MAX, "host": request_host(), "host_ok": local_host_ok(), "address": radio_address()}
    ts = tailscale_status()
    if ts.get("state") == "running" and ts.get("name"):
        st["tailscale"] = ts["name"].lower()
    if not st["host_ok"]:
        st["refused"] = not_own_name(OWN_NAMES_REFUSED)
    return st


@app.get('/api/own_names')
def own_names_get():
    return own_names_state()


@app.post('/api/own_names')
def own_names_set():
    """The list replaced whole. Only by one of the radio's own names, which refuse_other_sites asks of every change
    already: a page from another site must never add the name it reached the radio by"""
    if not local_host_ok():
        return api_error(403, not_own_name(OWN_NAMES_REFUSED))
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    names = data.get("names") if isinstance(data, dict) else None
    if not isinstance(names, list) or len(names) > 4 * OWN_NAMES_MAX or not all(isinstance(n, str) for n in names):
        return api_error(400, "Invalid list")
    clean = []
    for n in names:
        n = n.strip().lower().rstrip(".")
        if n and n not in clean:
            err = own_name_error(n)
            if err:
                return api_error(400, err)
            clean.append(n)
    if len(clean) > OWN_NAMES_MAX:
        return api_error(400, f"Up to {OWN_NAMES_MAX} names")
    try:
        replace_file(OWN_NAMES_CONF, lambda f: f.write("".join(n + "\n" for n in clean)))
    except OSError as e:
        return api_error(503, f"Can't save the names: {e}")
    file_cache.pop(OWN_NAMES_CONF, None)   # FAT's times are 2 s apart: read anew whatever the file's
    return own_names_state()


@app.get('/api/network')
@app.get('/api/network/<kind:re:wifi|hotspot>')
def network_get(kind="eth"):
    reply = display_call({"cmd": kind + "_get"})
    if not reply or reply.get("t") != kind:
        return api_error(503, "Radio GUI not reachable")
    reply.pop("t", None)
    return reply


@app.post('/api/network/hotspot')
def hotspot_set():
    data = bottle.request.json
    if not isinstance(data, dict) or not isinstance(data.get("on"), bool):
        return api_error(400, "Invalid hotspot switch")
    reply = display_call({"cmd": "hotspot_set", "on": data["on"]})
    if reply is None:
        return api_error(503, "Radio GUI not reachable")
    if reply.get("t") != "ok":
        return api_error(409, reply.get("err", "Rejected by the radio"))
    return {"status": "OK"}


@app.post('/api/network')
@app.post('/api/network/<kind:re:wifi>')
def network_set(kind="eth"):
    try:
        data = bottle.request.json
    except ValueError:
        data = None
    if not isinstance(data, dict) or not isinstance(data.get("dhcp"), bool):
        return api_error(400, "Invalid mode")
    cmd = {"cmd": kind + "_set", "dhcp": data["dhcp"]}
    if kind == "wifi":
        uuid = data.get("uuid")
        if not isinstance(uuid, str) or not re.fullmatch(r"[0-9a-fA-F-]{36}", uuid):
            return api_error(400, "Select a saved WiFi network")
        cmd["uuid"] = uuid
    for k in ETH_FIELDS:
        v = data.get(k, "")
        if not isinstance(v, str) or len(v) > 15:
            return api_error(400, "Invalid value")
        cmd[k] = v.strip()
    reply = display_call(cmd)
    if reply is None:
        return api_error(503, "Radio GUI not reachable")
    if reply.get("t") != "ok":
        return api_error(409, reply.get("err", "Rejected by the radio"))
    return {"status": "OK"}


CW_MSG_MAX = 64     # as the radio's editor (textarea_window)


def read_cw_messages(dbcon):
    return {"messages": [{"id": i, "text": t} for i, t in dbcon.execute("SELECT id, val FROM msg_cw ORDER BY id")],
            "max": CW_MSG_MAX}


def cw_text():
    """The text of the request: printable ASCII, 1 to CW_MSG_MAX characters."""
    data = bottle.request.json
    text = str(data.get("text", "")).strip() if isinstance(data, dict) else ""
    if not text or len(text) > CW_MSG_MAX or not all(" " <= c <= "~" for c in text):
        raise ValueError("1 to %d characters, letters, digits and symbols only" % CW_MSG_MAX)
    return text


@app.get('/api/cw_messages')
def get_cw_messages(dbcon):
    return read_cw_messages(dbcon)


@app.post('/api/cw_messages')
def add_cw_message(dbcon):
    try:
        text = cw_text()
        with dbcon:
            dbcon.execute("INSERT INTO msg_cw (val) VALUES (?)", (text,))
    except ValueError as ex:
        return api_error(400, str(ex))
    except sqlite3.Error as ex:
        return api_error(500, f"Can't save: {ex}")
    return read_cw_messages(dbcon)


@app.put('/api/cw_messages/<id:int>')
def set_cw_message(dbcon, id):
    try:
        text = cw_text()
        with dbcon:
            dbcon.execute("UPDATE msg_cw SET val = ? WHERE id = ?", (text, id))
    except ValueError as ex:
        return api_error(400, str(ex))
    except sqlite3.Error as ex:
        return api_error(500, f"Can't save: {ex}")
    return read_cw_messages(dbcon)


@app.delete('/api/cw_messages/<id:int>')
def delete_cw_message(dbcon, id):
    try:
        with dbcon:
            dbcon.execute("DELETE FROM msg_cw WHERE id = ?", (id,))
    except sqlite3.Error as ex:
        return api_error(500, f"Can't save: {ex}")
    return read_cw_messages(dbcon)


# Macros of the PSK31, Olivia, JTTY and RTTY apps: one "name<TAB>text" line each, as src/psk_macro.c,
# olivia_macro.c, jtty_macro.c and rtty_macro.c read and write them. The GUI reads the file when the app opens.
# (count, name, text): PSK_MACRO_MAX, _NAME_LEN - 1, _TEXT_LEN - 1, the JTTY ones and RTTY_MACRO_*
MACRO_LIMITS = {"psk": (12, 23, 199), "olivia": (12, 23, 199), "jtty": (8, 23, 80), "rtty": (6, 23, 199)}


@app.route('/macros')
def macros_page():
    return bottle.template('macros')


def read_macros(mode):
    """The macros the GUI would load: lines without a tab skipped, at most the mode's count."""
    most, name_max, text_max = MACRO_LIMITS[mode]
    items = []
    try:
        with open(settings.MACRO_FILES[mode], encoding="latin-1") as f:
            for line in f:
                name, tab, text = line.rstrip("\r\n").partition("\t")
                if tab and len(items) < most:
                    items.append({"name": name[:name_max], "text": text[:text_max]})
    except FileNotFoundError:
        pass
    return items


def macros_state(mode):
    most, name_max, text_max = MACRO_LIMITS[mode]
    return {"macros": [dict(m, id=i) for i, m in enumerate(read_macros(mode))],
            "max": most, "name_max": name_max, "text_max": text_max}


def write_macros(mode, items):
    replace_file(settings.MACRO_FILES[mode],
                 lambda f: f.write("".join("%s\t%s\n" % (m["name"], m["text"]) for m in items)),
                 encoding="latin-1")


def macro_entry(mode):
    """Name and text of the request: printable ASCII, not empty, within the GUI's lengths."""
    _, name_max, text_max = MACRO_LIMITS[mode]
    data = bottle.request.json
    if not isinstance(data, dict):
        raise ValueError("Invalid request")
    name, text = str(data.get("name", "")).strip(), str(data.get("text", "")).strip()
    for what, value, most in (("Name", name, name_max), ("Text", text, text_max)):
        if not value or len(value) > most or not all(" " <= c <= "~" for c in value):
            raise ValueError("%s: 1 to %d characters, letters, digits and symbols only" % (what, most))
    return {"name": name, "text": text}


def change_macros(mode, fn):
    """Read the file, let fn change the list (ValueError: refused), write it back."""
    if mode not in settings.MACRO_FILES:
        return api_error(404, "No such mode")
    try:
        with config_lock:
            items = read_macros(mode)
            fn(items)
            write_macros(mode, items)
    except ValueError as ex:
        return api_error(400, str(ex))
    except OSError as ex:
        return api_error(500, f"Can't save: {ex}")
    return macros_state(mode)


def macro_index(items, id):
    if not 0 <= id < len(items):
        raise ValueError("That macro is gone, reload the page")
    return id


@app.get('/api/macros/<mode>')
def get_macros(mode):
    if mode not in settings.MACRO_FILES:
        return api_error(404, "No such mode")
    return macros_state(mode)


@app.post('/api/macros/<mode>')
def add_macro(mode):
    def add(items):
        if len(items) >= MACRO_LIMITS[mode][0]:
            raise ValueError("All %d macros are used, delete one first" % MACRO_LIMITS[mode][0])
        items.append(macro_entry(mode))
    return change_macros(mode, add)


@app.put('/api/macros/<mode>/<id:int>')
def set_macro(mode, id):
    def put(items):
        items[macro_index(items, id)] = macro_entry(mode)
    return change_macros(mode, put)


@app.delete('/api/macros/<mode>/<id:int>')
def delete_macro(mode, id):
    return change_macros(mode, lambda items: items.pop(macro_index(items, id)))


@app.post('/api/macros/<mode>/<id:int>/up')
def move_macro_up(mode, id):
    def up(items):
        i = macro_index(items, id)
        if i > 0:
            items[i - 1], items[i] = items[i], items[i - 1]
    return change_macros(mode, up)


# Shared with JS8 > Settings (src/js8_window.c). The Macros page only edits the two answers.
JS8_TEXT_MAX = 64
JS8_GROUPS_MAX = 95


def js8_groups(value, strict=False):
    """Match js8_groups_normalise. Reject an overflowing edit instead of silently dropping a group."""
    groups = []
    for word in value.upper().replace(",", " ").split(" "):
        group = word if word.startswith("@") else "@" + word
        if group == "@" or group in groups:
            continue
        if len(groups) == 10 or len(" ".join(groups + [group])) > JS8_GROUPS_MAX:
            if strict:
                raise ValueError("Up to 10 groups, 95 characters including @ and spaces")
            break
        groups.append(group)
    return " ".join(groups)


def read_js8_texts():
    texts = {"info": "", "status": "", "groups": ""}
    seen = False
    try:
        with open(settings.JS8_TEXTS_FILE, encoding="latin-1") as f:
            for line in f:
                key, eq, val = line.rstrip("\r\n").partition("=")
                if not eq:
                    continue
                if key in ("INFO", "STATUS"):
                    texts[key.lower()] = val[:JS8_TEXT_MAX]
                elif key == "GROUPS":
                    texts["groups"] = js8_groups(val)
                elif key == "X6100GROUP":
                    seen = True
    except FileNotFoundError:
        pass
    # The radio joins @X6100 once. An explicit empty list must stay empty.
    groups = texts["groups"]
    if not seen and "@X6100" not in groups.split() and len(groups) + 7 <= JS8_GROUPS_MAX:
        texts["groups"] = js8_groups("@X6100 " + groups)
    return dict(texts, max=JS8_TEXT_MAX)


@app.get('/api/js8_texts')
def get_js8_texts():
    return read_js8_texts()


@app.put('/api/js8_texts')
def set_js8_texts():
    data = bottle.request.json
    if not isinstance(data, dict):
        return api_error(400, "Invalid request")
    new = {}
    for key in ("info", "status", "groups"):
        if key not in data:
            continue
        val = data[key]
        limit = JS8_GROUPS_MAX if key == "groups" else JS8_TEXT_MAX
        if not isinstance(val, str) or len(val) > limit or not all(" " <= c <= "~" for c in val):
            return api_error(400, "%s: up to %d printable ASCII characters" % (key.upper(), limit))
        if key == "groups":
            try:
                new["GROUPS"] = js8_groups(val, strict=True)
            except ValueError as ex:
                return api_error(400, str(ex))
            new["X6100GROUP"] = "1"
        else:
            new[key.upper()] = val.strip()
    if not new:
        return api_error(400, "No JS8 settings supplied")
    path = settings.JS8_TEXTS_FILE
    try:
        # Match save_texts in js8_window.c. The file itself changes inode on each save.
        lock = os.open(os.path.dirname(path) or ".", os.O_RDONLY)
        try:
            fcntl.flock(lock, fcntl.LOCK_EX)
            try:
                with open(path, encoding="latin-1", newline="") as f:
                    keep = [ln for ln in f if ln.partition("=")[0] not in new]
            except FileNotFoundError:
                keep = []
            text = "".join(f"{key}={value}\n" for key, value in new.items()) + "".join(keep)
            if len(text) >= 2048:  # read_texts buffer
                return api_error(400, "JS8 settings file too large")
            replace_file(path, lambda f: f.write(text), encoding="latin-1", newline="")
        finally:
            os.close(lock)
    except OSError as ex:
        return api_error(500, f"Can't save: {ex}")
    return read_js8_texts()


# The JS8 app's saved messages (Query > Saved on the radio, which edits them): a line each, an empty line for an
# empty slot, read in capitals as the app reads them (load_saved in src/js8_window.c). The JS8 page offers them;
# their macros (<CALL> and the others) are filled in by the radio as it sends
JS8_SAVED_N = 10
JS8_SAVED_MAX = 500             # TX_TEXT_MAX there
JS8_SAVED_DEFAULT = "TNX 73 GL"  # the first slot's before anything was saved


def read_js8_saved():
    try:
        with open(settings.JS8_SAVED_FILE, "rb") as f:     # bytes: a line ends at \n alone, as for its fgets
            lines = [f.readline(JS8_SAVED_MAX + 7).decode("latin-1") for _ in range(JS8_SAVED_N)]
    except FileNotFoundError:
        lines = [JS8_SAVED_DEFAULT]
    except OSError:
        lines = []
    saved = []
    for slot, line in enumerate(lines):
        line = line.split("\n", 1)[0].split("\r", 1)[0]
        text = "".join(c.upper() if "a" <= c <= "z" else c for c in line)[:JS8_SAVED_MAX]
        if text:
            saved.append({"n": slot + 1, "text": text})
    return {"saved": saved}


@app.get('/api/js8_saved')
def get_js8_saved():
    return read_js8_saved()


# Internet radio (APP > Internet radio, src/dialog_iradio.c): its favourites, one station a line of IRADIO_FAV_FILE,
# name<TAB>address<TAB>codec<TAB>kbps<TAB>country<TAB>uuid as src/iradio_list.c reads and writes them; the window
# reads the file each time it shows the favourites. The uuid is radio-browser.info's, kept while the address stays
IRADIO_FAV_MAX = 150    # src/dialog_iradio.c MAX_ST
IRADIO_NAME_MAX = 63    # bytes of UTF-8: iradio_station_t
IRADIO_URL_MAX = 255
IRADIO_UUID_RE = re.compile(r"[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}")


@app.route('/iradio')
def iradio_page():
    return bottle.template('iradio')


def iradio_cut(text, most):
    """text in at most most bytes of UTF-8, cut on a whole character, as the GUI cuts it"""
    return text.encode("utf-8")[:most].decode("utf-8", "ignore")


def iradio_url_ok(url):
    return (url.lower().startswith(("http://", "https://")) and len(url.encode("utf-8")) <= IRADIO_URL_MAX
            and not any(c in url for c in " \t\"'") and all(" " < c for c in url))


def read_iradio():
    """The favourites the GUI would read: lines without a name or an http(s) address skipped"""
    items = []
    try:
        with open(settings.IRADIO_FAV_FILE, encoding="utf-8", errors="replace") as f:
            for line in f:
                p = line.rstrip("\r\n").split("\t")
                p += [""] * (6 - len(p))
                if p[0] and iradio_url_ok(p[1]) and len(items) < IRADIO_FAV_MAX:
                    items.append({"name": iradio_cut(p[0], IRADIO_NAME_MAX), "url": p[1], "codec": p[2].upper()[:8],
                                  "kbps": p[3] if p[3].isdigit() and len(p[3]) < 8 else "",
                                  "cc": p[4].upper() if re.fullmatch(r"[A-Za-z]{2}", p[4]) else "",
                                  "uuid": p[5] if IRADIO_UUID_RE.fullmatch(p[5]) else ""})
    except FileNotFoundError:
        pass
    return items


def iradio_state():
    return {"stations": [dict(s, id=i) for i, s in enumerate(read_iradio())], "max": IRADIO_FAV_MAX,
            "every": os.access(settings.FFMPEG, os.X_OK)}


def write_iradio(items):
    os.makedirs(os.path.dirname(settings.IRADIO_FAV_FILE), exist_ok=True)
    replace_file(settings.IRADIO_FAV_FILE,
                 lambda f: f.write("".join("\t".join([s["name"], s["url"], s["codec"], s["kbps"], s["cc"], s["uuid"]])
                                           + "\n" for s in items)), encoding="utf-8")


def iradio_entry(old=None):
    """The station of the request: a name, an http(s) address, and the codec, kbps and country when given. The uuid
    of old stays while the address does"""
    data = bottle.request.json
    if not isinstance(data, dict):
        raise ValueError("Invalid request")
    one = lambda k: " ".join(str(data.get(k) or "").split())
    s = {"name": one("name"), "url": one("url"), "codec": one("codec").upper(), "kbps": one("kbps"),
         "cc": one("cc").upper(), "uuid": ""}
    if not s["name"] or len(s["name"].encode("utf-8")) > IRADIO_NAME_MAX:
        raise ValueError("Name: 1 to %d bytes" % IRADIO_NAME_MAX)
    if not iradio_url_ok(s["url"]):
        raise ValueError("Address: http:// or https://, up to %d characters, no spaces or quotes" % IRADIO_URL_MAX)
    if not re.fullmatch(r"[A-Z0-9+]{0,8}", s["codec"]):
        raise ValueError("Format: up to 8 letters, MP3, AAC, OGG...")
    if not re.fullmatch(r"[0-9]{0,6}", s["kbps"]):
        raise ValueError("kbps: a number, 128")
    if not re.fullmatch(r"(?:[A-Z]{2})?", s["cc"]):
        raise ValueError("Country: its two letters (BE, UY) or empty")
    if old and old["url"] == s["url"]:
        s["uuid"] = old["uuid"]
    return s


def change_iradio(fn):
    """Read the file, let fn change the list (ValueError: refused), write it back"""
    try:
        with config_lock:
            items = read_iradio()
            fn(items)
            write_iradio(items)
    except ValueError as ex:
        return api_error(400, str(ex))
    except OSError as ex:
        return api_error(500, f"Can't save: {ex}")
    return iradio_state()


def iradio_index(items, id):
    if not 0 <= id < len(items):
        raise ValueError("That station is gone, reload the page")
    return id


def iradio_unique(items, s, but=-1):
    if any(x["url"] == s["url"] for i, x in enumerate(items) if i != but):
        raise ValueError("That address is in the list already")


@app.get('/api/iradio')
def get_iradio():
    return iradio_state()


@app.post('/api/iradio')
def add_iradio():
    def add(items):
        if len(items) >= IRADIO_FAV_MAX:
            raise ValueError("All %d places are used, delete a station first" % IRADIO_FAV_MAX)
        s = iradio_entry()
        iradio_unique(items, s)
        items.append(s)
    return change_iradio(add)


@app.put('/api/iradio/<id:int>')
def set_iradio(id):
    def put(items):
        i = iradio_index(items, id)
        s = iradio_entry(items[i])
        iradio_unique(items, s, i)
        items[i] = s
    return change_iradio(put)


@app.delete('/api/iradio/<id:int>')
def delete_iradio(id):
    return change_iradio(lambda items: items.pop(iradio_index(items, id)))


@app.post('/api/iradio/<id:int>/up')
def move_iradio_up(id):
    def up(items):
        i = iradio_index(items, id)
        if i > 0:
            items[i - 1], items[i] = items[i], items[i - 1]
    return change_iradio(up)


CJSON_NESTING_LIMIT = 1000   # src/cJSON.h: lists and objects within each other, at most
# A \u escape of half a UTF-16 pair (1: high, 2: the low after it, 3: a low alone), or any other escape
SURROGATE_ESCAPE_RE = re.compile(r"\\(?:u([dD][89abAB][0-9a-fA-F]{2})(?:\\u([dD][c-fC-F][0-9a-fA-F]{2}))?"
                                 r"|u[dD][c-fC-F][0-9a-fA-F]{2}()|.)", re.S)


def nesting(doc):
    deepest, todo = 0, [(doc, 1)]
    while todo:
        x, depth = todo.pop()
        if isinstance(x, (dict, list)):
            deepest = max(deepest, depth)
            todo.extend((v, depth + 1) for v in (x.values() if isinstance(x, dict) else x))
    return deepest


def cjson_loads(data, finite=True):
    """JSON bytes read as the GUI's cJSON_Parse reads them (src/cJSON.c): up to the first NUL byte (a C string), a
    UTF-8 BOM and bytes 1-32 before the value and anything after it ignored, control characters in a string taken
    and its bytes as they are (UTF-8 or not, kept by surrogateescape), the first value of a key given twice; no NaN
    or Infinity, no \\u escape of half a UTF-16 pair, at most 1000 lists and objects deep. ValueError for what it
    can't read, and with finite for a number too big for a double (1e400): cJSON takes it as infinite, which can't
    be written back as JSON"""
    def first(pairs):
        obj = {}
        for k, v in pairs:
            obj.setdefault(k, v)
        return obj

    def constant(name):
        raise ValueError(f"{name} is not JSON")

    def number(text):
        x = float(text)
        if finite and abs(x) == float("inf"):
            raise ValueError(f"{text} is too big a number")
        return x
    head, nul, _ = data.partition(b"\0")
    text = head.decode("utf-8", "surrogateescape")
    text = text[1:] if text.startswith("\ufeff") else text
    text = text.lstrip("".join(map(chr, range(1, 33))))
    dec = json.JSONDecoder(object_pairs_hook=first, parse_constant=constant, parse_float=number, strict=False)
    try:
        doc, end = dec.raw_decode(text)
    except RecursionError:
        raise ValueError("lists or objects nested too deep") from None
    except ValueError as ex:
        raise ValueError(f"{ex}; the radio reads up to the NUL byte at byte {len(head)}" if nul else str(ex)) \
            from None
    for m in SURROGATE_ESCAPE_RE.finditer(text, 0, end):
        if (m.group(1) and not m.group(2)) or m.group(3) is not None:
            raise ValueError(f"{m.group(0)[:6]} is half a UTF-16 pair")
    if nesting(doc) > CJSON_NESTING_LIMIT:
        raise ValueError(f"lists or objects more than {CJSON_NESTING_LIMIT} deep")
    return doc


def gui_channel(x):
    """The channel the GUI makes of an entry of channels.json (parse_entry in src/channel_list.c), None for one it
    leaves out: a name, a frequency of 1 Hz to 4294967295 Hz (a fraction cut off), a mode and an AGC it knows, PRE
    and ATT true or false, each string as the GUI holds it, up to a NUL; the name at most 31 bytes. "app" (#346),
    the app a recall opens, only for an entry that has one the GUI keeps: a string of 1 to 11 bytes, also one that
    is none of CHANNEL_APPS (a later version's: the GUI keeps it and opens nothing)"""
    if not isinstance(x, dict):
        return None
    name, freq, mode, agc, pre, att = (x.get(k).partition("\0")[0] if isinstance(x.get(k), str) else x.get(k)
                                       for k in ("name", "frequency", "mode", "agc", "pre", "att"))
    if not isinstance(name, str) or isinstance(freq, bool) or not isinstance(freq, (int, float)) \
            or not isinstance(pre, bool) or not isinstance(att, bool):
        return None
    if not 0 < freq <= 0xFFFFFFFF or mode not in MODES or agc not in AGCS:
        return None
    name = name.encode("utf-8", "surrogateescape")[:31].decode("utf-8", "surrogateescape")
    c = {"name": name, "frequency": int(freq), "mode": mode, "agc": agc, "pre": pre, "att": att}
    app_id = x.get("app").partition("\0")[0] if isinstance(x.get("app"), str) else ""
    if 0 < len(app_id.encode("utf-8", "surrogateescape")) <= CHANNEL_APP_MAX:
        c["app"] = app_id
    return c


def channel_entry(old, new):
    """An entry of the file with the page's change in it: every other key as it was, and no "app" key for no app"""
    entry = {**old, **new}
    if entry.get("app") == "":
        del entry["app"]
    return entry


# channel_list.c reads this same index of stable IDs to display names. Only APP > Channels
# writes active. A card from before named lists needs no conversion, even after a rename.
def channel_dir():
    return os.path.join(os.path.dirname(settings.CHANNELS_FILE), "channel-lists")


def channel_path(key):
    if key == "default":
        return settings.CHANNELS_FILE
    if not re.fullmatch(r"[a-f0-9]{16}", key):
        raise ValueError("Invalid channel list ID")
    return os.path.join(channel_dir(), key + ".json")


def channel_catalog():
    try:
        with open(os.path.join(channel_dir(), "index.json"), encoding="utf-8") as f:
            lists = json.load(f)
    except FileNotFoundError:
        lists = {"default": "Default"}
    if not isinstance(lists, dict):
        raise ValueError("Invalid channel list index")
    for key, name in lists.items():
        channel_path(key)
        if not isinstance(name, str) or not name.strip() or not CHANNEL_NAME_RE.fullmatch(name):
            raise ValueError("Invalid channel list name")
    try:
        with open(os.path.join(channel_dir(), "active"), encoding="ascii") as f:
            active = f.read().rstrip("\n")
    except FileNotFoundError:
        active = "default"
    if active not in lists:
        raise ValueError("Unknown active channel list")
    return lists, active


def channel_target():
    lists, active = channel_catalog()
    key = bottle.request.query.get("list", active)
    if key not in lists:
        raise ValueError("Channel list no longer available. Reload the page.")
    return channel_path(key), lists[key]


def channels_read(path):
    """Only the original file may be absent on a new card."""
    try:
        with open(path, "rb") as f:
            return f.read()
    except FileNotFoundError:
        if path != settings.CHANNELS_FILE:
            raise
        return None


def channels_load(data, finite=True):
    """channels.json as the GUI reads it (channels_load in src/channel_list.c), from its bytes: the file's object,
    and each entry of its "channels" list the GUI keeps, the first 100, as (its place in the list, the channel). An
    entry the GUI leaves out is left out alone. None, no file: no channels. ValueError for a file the GUI can't
    read either: the radio keeps the list it has then, and the page must not write over the file (and, with
    finite, for one with a number too big, which the page can't write back)"""
    if data is None:
        return {"version": 1, "channels": []}, []
    doc = cjson_loads(data, finite)
    if not isinstance(doc, dict) or not isinstance(doc.get("channels"), list):
        raise ValueError("no list of channels in it")
    kept = []
    for place, x in enumerate(doc["channels"]):
        c = gui_channel(x)
        if c and len(kept) < CHANNELS_MAX:
            kept.append((place, c))
    return doc, kept


def channels_unreadable(ex):
    return f"channels.json can't be read ({ex}): the page leaves it as it is. A change in APP → Channels on the " \
           "radio writes it anew"


def write_channels(path, doc, expected):
    """The file whole again, the bytes of each string as they were read: an entry left as it was means to the GUI
    what it meant (a name not in UTF-8 too). No NaN or Infinity, which the GUI can't read. expected: bytes we read before editing.
    The GUI sees a change of the file by its time (channels_reload_if_changed), which FAT keeps to 2 s: a second
    write within those left it the same, and the radio on the list before until APP > Channels was opened. So the
    new file's time is later than the one it replaces"""
    def write(f):
        json.dump(doc, f, indent="\t", ensure_ascii=False, allow_nan=False)
        f.write("\n")
    before = []

    def check():
        if expected is not None and channels_read(path) != expected:
            raise ChannelsWritten()
        if expected is None and os.path.exists(path):
            raise ChannelsWritten()
        try:
            before.append(os.stat(path).st_mtime_ns)
        except FileNotFoundError:
            pass
    replace_file(path, write, ready=check, encoding="utf-8", errors="surrogateescape")
    try:
        st = os.stat(path)
        if before and st.st_mtime_ns <= before[0]:
            os.utime(path, ns=(st.st_atime_ns, before[0] + 2_000_000_000))
    except OSError:
        pass   # saved all the same


def channels_state(path=None):
    try:
        if path is None:   # WeFax follows the radio, independent of any browser selection
            path = channel_path(channel_catalog()[1])
        return {"channels": [c for _, c in channels_load(channels_read(path))[1]], "max": CHANNELS_MAX}
    except (OSError, ValueError) as ex:
        return {"channels": [], "max": CHANNELS_MAX, "error": channels_unreadable(ex)}


class ChannelsChanged(Exception):
    """The channel a change names is not the one the page showed: the list changed since"""


CHANNELS_CHANGED = "The channel list changed since the page showed it, on the radio or in another tab: nothing was " \
                   "changed, and the page shows the radio's list now"


class ChannelsWritten(Exception):
    """channels.json is no longer what the page read: the GUI saved its list meanwhile"""


def channels_edit(change):
    """Read, change (raises ValueError or ChannelsChanged), write, return the new list and what change() returns.
    change(entries, kept) changes the file's "channels" list itself; kept[i] is (where channel i of the page is in
    it, the channel). Every other entry goes back into the file as it was, also one the GUI leaves out: the page
    never drops what it doesn't show. ChannelsChanged: 409 with the list as it is, and nothing written.
    A save of the GUI's that lands between the read and the write is not written over: the change is made again
    on the GUI's list, once; a second one is a 409 too"""
    with config_lock:
        try:
            path, _ = channel_target()
        except (OSError, ValueError) as ex:
            return api_error(400, str(ex))
        for last in (False, True):
            try:
                data = channels_read(path)
                doc, kept = channels_load(data)
            except (OSError, ValueError) as ex:
                return api_error(500, channels_unreadable(ex))
            try:
                more = change(doc["channels"], kept)
            except ChannelsChanged:
                return dict(api_error(409, CHANNELS_CHANGED), channels=[c for _, c in kept], max=CHANNELS_MAX)
            except ValueError as ex:
                return api_error(400, str(ex))
            try:
                write_channels(path, doc, data)
                break
            except ChannelsWritten:
                if last:
                    return dict(api_error(409, CHANNELS_CHANGED), **channels_state(path))
            except (OSError, ValueError) as ex:
                return api_error(500, f"Can't save: {ex}")
            except RecursionError:   # json.dump, on a file this Python reads but can't write back
                return api_error(500, "Can't save: channels.json is nested too deep for the page")
        return dict(channels_state(path), **(more or {}))


def shown_place(kept, i, was):
    """Where channel i of the page is in the file, when it is still the channel the page showed there (was, as
    GET gave it): else ChannelsChanged. By its place alone a change hit another channel once the list had changed
    under the page: one deleted or moved on the radio or in another tab. The page's own changes go one at a time,
    each made with the places the answer before gave"""
    if not 0 <= i < len(kept) or not isinstance(was, dict) or any(was.get(k) != v for k, v in kept[i][1].items()):
        raise ChannelsChanged()
    return kept[i][0]


def channel_request():
    data = bottle.request.json
    if not isinstance(data, dict):
        raise ValueError("Invalid request")
    return data


def channel_page(lists, active, key):
    if key not in lists:
        return api_error(404, "Channel list no longer available. Reload the page.")
    return dict(channels_state(channel_path(key)), lists=lists, active=active, selected=key)


@app.get('/api/channels')
def get_channels():
    with config_lock:
        try:
            lists, active = channel_catalog()
            return channel_page(lists, active, bottle.request.query.get("list", active))
        except (OSError, ValueError) as ex:
            return api_error(500, str(ex))


def update_channel_catalog(folder, method):
    lists, active = channel_catalog()
    key = bottle.request.query.get("list")
    if method != "POST" and key not in lists:
        return api_error(404, "Channel list no longer available. Reload the page.")
    if method == "DELETE":
        if key == active:
            return api_error(409, "Choose another active list in APP → Channels before deleting this one.")
        del lists[key]
    else:
        name = channel_request().get("name")
        if not isinstance(name, str) or not name.strip() or not CHANNEL_NAME_RE.fullmatch(name.strip()):
            raise ValueError("Use 1 to 31 printable ASCII characters for the list name")
        name = name.strip()
        if method == "POST":
            key = secrets.token_hex(8)
            while key in lists or os.path.exists(channel_path(key)):
                key = secrets.token_hex(8)
        if any(n.lower() == name.lower() for k, n in lists.items() if k != key):
            raise ValueError("A channel list already has that name")
        lists[key] = name
        lists = dict(sorted(lists.items(), key=lambda pair: pair[1].lower()))

    # Publish a new list only after its file is on the card. Remove the index entry
    # before unlinking, so a failed index write cannot lose a list.
    path = channel_path(key)
    if method == "POST":
        write_channels(path, {"version": 1, "channels": []}, None)
    try:
        replace_file(os.path.join(folder, "index.json"), lambda f: json.dump(lists, f, indent=2))
    except OSError:
        if method == "POST":
            os.unlink(path)
        raise
    if method == "DELETE":
        if os.path.exists(path):
            os.unlink(path)
        key = active
    return channel_page(lists, active, key)


@app.post('/api/channel-lists')
@app.put('/api/channel-lists')
@app.delete('/api/channel-lists')
def change_channel_lists():
    folder = channel_dir()
    with config_lock:
        try:
            os.makedirs(folder, exist_ok=True)
            lock = os.open(folder, os.O_RDONLY | os.O_DIRECTORY)
            try:
                # Match channels_select(): a list cannot become active between the check and Delete.
                fcntl.flock(lock, fcntl.LOCK_EX)
                return update_channel_catalog(folder, bottle.request.method)
            finally:
                os.close(lock)
        except ChannelsWritten:
            return api_error(409, CHANNELS_CHANGED)
        except ValueError as ex:
            return api_error(400, str(ex))
        except OSError as ex:
            return api_error(500, f"Can't change channel lists: {ex}")


@app.get('/api/channels/export')
def export_channels():
    with config_lock:
        try:
            path, name = channel_target()
            doc, _ = channels_load(channels_read(path))
        except (OSError, ValueError) as ex:
            return api_error(400, str(ex))
        filename = re.sub(r"[^a-zA-Z0-9_-]+", "-", name).strip("-") or "channels"
        bottle.response.set_header("Content-Disposition", f'attachment; filename="{filename}.json"')
        return doc


@app.post('/api/channels/import')
def import_channels():
    # A shared file must be a complete JSON document. The tolerant on-card reader
    # would silently skip bad rows, ignore trailing text or stop at the hundredth.
    limit = 1024 * 1024
    if bottle.request.content_length > limit:
        return api_error(413, "Channel list over 1 MiB")
    raw = bottle.request.body.read(limit + 1)
    if len(raw) > limit:
        return api_error(413, "Channel list over 1 MiB")
    try:
        json.loads(raw.decode("utf-8-sig"))
        doc, kept = channels_load(raw)
        version = doc.get("version", 1)
        if type(version) is not int or version != 1:
            raise ValueError("Unknown channel list version")
        if len(doc["channels"]) > CHANNELS_MAX:
            raise ValueError(f"At most {CHANNELS_MAX} channels")
        if len(kept) != len(doc["channels"]):
            raise ValueError("Invalid channel in file")
        for i, channel in kept:
            entry = doc["channels"][i]
            if any(entry[k] != v for k, v in channel.items()) or entry.get("app", "") != channel.get("app", ""):
                raise ValueError(f"Channel {i + 1} would be truncated or lose its app")
        with config_lock:
            path, _ = channel_target()
            write_channels(path, doc, channels_read(path))
            return channels_state(path)
    except ChannelsWritten:
        return api_error(409, CHANNELS_CHANGED)
    except (ValueError, RecursionError) as ex:
        return api_error(400, f"Can't import: {ex}")
    except OSError as ex:
        return api_error(500, f"Can't import: {ex}")


@app.post('/api/channels')
def add_channel():
    def change(entries, kept):
        if len(kept) >= CHANNELS_MAX:
            raise ValueError(f"At most {CHANNELS_MAX} channels")
        entries.append(channel_entry({}, parse_entry(bottle.request.json, True)))
    return channels_edit(change)


# A change to channel i says which channel it means: "was", the channel as the page showed it
@app.put('/api/channels/<i:int>')
def set_channel(i):
    def change(entries, kept):
        data = channel_request()
        place = shown_place(kept, i, data.get("was"))
        # Into the entry: what the page left as it showed it stays as the file has it, the entry's other keys too
        entries[place] = channel_entry(entries[place], parse_entry(data, True, kept[i][1]))
    return channels_edit(change)


@app.delete('/api/channels/<i:int>')
def delete_channel(i):
    def change(entries, kept):
        place = shown_place(kept, i, channel_request().get("was"))
        # For Undo: the entry as the file had it, as JSON text the page hands back as it is (/restore)
        return {"deleted": {"entry": json.dumps(entries.pop(place), ensure_ascii=False), "place": place}}
    return channels_edit(change)


# Undo of a delete: the entry its answer gave, put back at its place in the file as it was, a name or a frequency
# the page would not take too, and its other keys. Any entry the GUI keeps, as there is room for 100
@app.post('/api/channels/restore')
def restore_channel():
    def change(entries, kept):
        data = channel_request()
        place, text = data.get("place"), data.get("entry")
        try:
            entry = cjson_loads(text.encode("utf-8", "surrogateescape"))
        except (AttributeError, ValueError):
            entry = None
        if gui_channel(entry) is None or isinstance(place, bool) or not isinstance(place, int):
            raise ValueError("Invalid request")
        if len(kept) >= CHANNELS_MAX:
            raise ValueError(f"At most {CHANNELS_MAX} channels")
        entries.insert(min(max(place, 0), len(entries)), entry)
    return channels_edit(change)


# The body: to, the place it goes to; was; past, the channel the page showed at place to
@app.post('/api/channels/<i:int>/move')
def move_channel(i):
    def change(entries, kept):
        data = channel_request()
        to = data.get("to")
        if isinstance(to, bool) or not isinstance(to, int):
            raise ValueError("Invalid position")
        shown_place(kept, i, data.get("was"))
        shown_place(kept, to, data.get("past"))
        # The channels change places among themselves; an entry the GUI leaves out stays where it is
        places = [p for p, _ in kept]
        moved = [entries[p] for p in places]
        moved.insert(to, moved.pop(i))
        for p, x in zip(places, moved):
            entries[p] = x
    return channels_edit(change)


@app.route('/cluster')
def cluster():
    return bottle.template('cluster', activities=CLUSTER_ACTIVITY)


@app.get('/api/cluster')
def get_cluster():
    return cluster_state()


@app.post('/api/cluster/servers')
def add_cluster_server():
    data = bottle.request.json or {}
    name = str(data.get("name", "")).strip()
    host = str(data.get("host", "")).strip()
    if not name or len(name) > 31 or "|" in name or "\r" in name or "\n" in name:
        return cluster_error(400, "Invalid name: 1-31 characters, no '|'")
    # Hosts the GUI accepts (cluster_parse_server): letters, digits, '.', '-'
    if not re.fullmatch(r"[A-Za-z0-9.-]{1,127}", host):
        return cluster_error(400, "Invalid host: use letters, digits, '.' and '-'")
    try:
        port = int(str(data.get("port", "")).strip())
    except ValueError:
        port = 0
    if not 0 < port < 65536:
        return cluster_error(400, "Invalid port: 1-65535")

    def change(cur_host, cur_port, servers, opts):
        if len(servers) >= CLUSTER_MAX_SERVERS:
            return cluster_error(400, f"At most {CLUSTER_MAX_SERVERS} servers")
        if any(h == host and p == port for _, h, p in servers):
            return cluster_error(400, "This server is already in the list")
        servers.append((name, host, port))
    return cluster_update(change)


def cluster_text_ok(text, max_len):
    return len(text) <= max_len and not any(c in text for c in "|\r\n")


@app.post('/api/cluster/filters')
def set_cluster_filters():
    data = bottle.request.json or {}
    modes = data.get("modes", [])
    if not isinstance(modes, list) or any(m not in CLUSTER_MODES for m in modes):
        return cluster_error(400, "Invalid modes")
    if not modes:
        return cluster_error(400, "Select at least one mode")
    try:
        max_age = int(data.get("max_age", 0))
    except (TypeError, ValueError):
        max_age = -1
    if not 0 <= max_age < 1440:
        return cluster_error(400, "Invalid max age")
    skip = ",".join(w.strip() for w in str(data.get("skip", "")).split(",") if w.strip())
    if not cluster_text_ok(skip, 120) or not re.fullmatch(r"[A-Za-z0-9/*#@,-]*", skip):
        return cluster_error(400, "Invalid spotters: letters, digits, '*', '#', '-', '/' separated by commas")
    # "PA, on" or "PA ON" -> "PA,ON"
    spotter_dxcc = ",".join(w.upper() for w in re.split(r"[,\s]+", str(data.get("spotter_dxcc", ""))) if w)
    if not CLUSTER_SPOTTER_DXCC_RE.fullmatch(spotter_dxcc):
        return cluster_error(400, "Heard in: up to 16 prefixes (letters, digits, '/') separated by commas, e.g. PA, ON")
    bands = data.get("bands", [])
    activity = data.get("activity", [])
    if not isinstance(bands, list) or any(not isinstance(b, int) or b not in CLUSTER_BANDS for b in bands):
        return cluster_error(400, "Invalid bands")
    if not isinstance(activity, list) or any(a not in CLUSTER_ACTIVITY for a in activity):
        return cluster_error(400, "Invalid activity")

    def change(host, port, servers, opts):
        opts.update(modes=[m for m in CLUSTER_MODES if m in modes], max_age=max_age, skip=skip, spotter_dxcc=spotter_dxcc,
                    bands=[b for b in CLUSTER_BANDS if b in bands], activity=[a for a in CLUSTER_ACTIVITY if a in activity])
    return cluster_update(change)


def cluster_alert_input(data):
    """(alert, None) from a request, or (None, error response)."""
    pattern = str(data.get("pattern", "")).strip().upper()
    if not pattern or len(pattern) > 31 or not re.fullmatch(r"[A-Z0-9/*]+", pattern):
        return None, cluster_error(400, "Invalid pattern: 1-31 characters, letters, digits, '/' and '*'")
    bands = data.get("bands", [])
    if not isinstance(bands, list):
        return None, cluster_error(400, "Invalid bands")
    try:
        bands = {int(b) for b in bands}
    except (TypeError, ValueError):
        return None, cluster_error(400, "Invalid bands")
    if any(b not in CLUSTER_BANDS for b in bands):
        return None, cluster_error(400, "Invalid bands")
    bands = [b for b in CLUSTER_BANDS if b in bands]   # 20,17 as before; 2,70 (70 cm) after 6
    mode = str(data.get("mode", "")).strip().upper()
    if mode not in ("", "CW", "SSB", "DIG"):
        return None, cluster_error(400, "Invalid mode")
    return {"pattern": pattern, "bands": ",".join(str(b) for b in bands), "mode": mode,
            "enabled": data.get("enabled", True) is not False}, None


def cluster_alert_dup(alerts, a):
    return any(x["pattern"].upper() == a["pattern"] and x["bands"] == a["bands"] and x["mode"] == a["mode"] for x in alerts)


@app.post('/api/cluster/alerts')
def add_cluster_alert():
    a, err = cluster_alert_input(bottle.request.json or {})
    if err:
        return err

    def change(host, port, servers, opts):
        if len(opts["alerts"]) >= CLUSTER_MAX_ALERTS:
            return cluster_error(400, f"At most {CLUSTER_MAX_ALERTS} alerts")
        if cluster_alert_dup(opts["alerts"], a):
            return cluster_error(400, "This alert is already in the list")
        opts["alerts"].append(a)
    return cluster_update(change)


# Edit an alert, or turn it off and on ("enabled"; an alert off stays in the list as alert_off=)
@app.put('/api/cluster/alerts/<index:int>')
def edit_cluster_alert(index):
    a, err = cluster_alert_input(bottle.request.json or {})
    if err:
        return err

    def change(host, port, servers, opts):
        if not 0 <= index < len(opts["alerts"]):
            return cluster_error(404, "No such alert")
        if cluster_alert_dup(opts["alerts"][:index] + opts["alerts"][index + 1:], a):
            return cluster_error(400, "This alert is already in the list")
        opts["alerts"][index] = a
    return cluster_update(change)


@app.delete('/api/cluster/alerts/<index:int>')
def delete_cluster_alert(index):
    def change(host, port, servers, opts):
        if not 0 <= index < len(opts["alerts"]):
            return cluster_error(404, "No such alert")
        del opts["alerts"][index]
    return cluster_update(change)


@app.post('/api/cluster/alert-options')
def set_cluster_alert_options():
    data = bottle.request.json or {}

    def change(host, port, servers, opts):
        opts.update(popup=bool(data.get("popup")), beep=bool(data.get("beep")))
    return cluster_update(change)


@app.post('/api/cluster/link')
def set_cluster_link():
    """The cluster login on or off, and the call it logs in with (empty: the station's call)"""
    data = bottle.request.json or {}
    login = str(data.get("login", "")).strip().upper()
    if login and not CLUSTER_LOGIN_RE.fullmatch(login):
        return cluster_error(400, "Login: up to 15 letters, digits, / or -, e.g. ON6URE-2")

    def change(host, port, servers, opts):
        opts.update(enabled=bool(data.get("enabled", True)), login=login)
    return cluster_update(change)


@app.get('/api/cluster/link')
def get_cluster_link():
    """What the radio's cluster link is doing, as APP Cluster's status line says it (issue #23). "stale": the
    radio has not taken up what cluster.conf says (another server, the link on or off) a while after the change"""
    try:
        with open(CLUSTER_LINK, errors="replace") as f:
            state, server, text = (f.readline().rstrip("\n").split("|", 2) + ["", ""])[:3]
    except OSError:
        return {"state": "", "server": "", "text": "", "stale": False}   # the GUI has not written it (yet)
    host, port, _ = read_cluster_conf()
    enabled = read_cluster_options()["enabled"]
    try:
        settled = time.time() - os.stat(settings.CLUSTER_CONF).st_mtime > CLUSTER_LINK_SETTLE_S
    except OSError:
        settled = True
    if state == "off":
        behind = enabled
    elif state == "nocall":   # no callsign: the radio holds no link whatever the file says
        behind = False
    else:
        behind = not enabled or server != f"{host}:{port}"
    return {"state": state, "server": server, "text": text, "stale": behind and settled}


@app.post('/api/cluster/use/<index:int>')
def use_cluster_server(index):
    def change(host, port, servers, opts):
        if not 0 <= index < len(servers):
            return cluster_error(404, "No such server")
        return servers[index][1:]
    return cluster_update(change)


@app.delete('/api/cluster/servers/<index:int>')
def delete_cluster_server(index):
    def change(host, port, servers, opts):
        if not 0 <= index < len(servers):
            return cluster_error(404, "No such server")
        if servers[index][1:] == (host, port):
            return cluster_error(400, "This server is in use: choose another one first")
        del servers[index]
    return cluster_update(change)


# Gallery: screen recordings, audio recordings and screenshots

GALLERY_DIRS = {"screenrec": ("screenrec", (".avi", ".mp4")), "rec": ("rec", (".mp3", ".wav")), "shots": ("", (".png",)),
                "sstv": ("sstv", (".png",)), "sstv_tx": ("sstv/tx_pics", (".png",)),
                "wefax": ("wefax", (".png",)), "wefax_tx": ("wefax/tx_pics", (".png",))}
GALLERY_NAME = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._ -]*$')


def gallery_path(kind, name):
    """Real path of a gallery file, 404 for anything else (no separators, no dot dirs)."""
    sub, exts = GALLERY_DIRS.get(kind, (None, ()))
    if sub is None or not GALLERY_NAME.match(name) or not name.lower().endswith(exts):
        raise bottle.HTTPError(404, "Not found")
    root = os.path.realpath(os.path.join(settings.FILEBROWSER_PATH, sub))
    path = os.path.realpath(os.path.join(root, name))
    if os.path.dirname(path) != root or not os.path.isfile(path):
        raise bottle.HTTPError(404, "Not found")
    return root, path


def avi_first_frame(path):
    """First 00dc (JPEG) chunk of an AVI, or None."""
    with open(path, 'rb') as f:
        head = f.read(12)
        if head[:4] != b'RIFF' or head[8:12] != b'AVI ':
            return None
        while True:
            head = f.read(8)
            if len(head) < 8:
                return None
            fourcc, size = head[:4], int.from_bytes(head[4:], 'little')
            if fourcc == b'LIST':
                if f.read(4) != b'movi':    # go into movi, skip hdrl
                    f.seek(size - 4, os.SEEK_CUR)
            elif fourcc == b'00dc':
                return f.read(size)
            else:
                f.seek(size + (size & 1), os.SEEK_CUR)


@app.route('/gallery')
def gallery():
    return bottle.template('gallery')


@app.get('/api/gallery')
def get_gallery():
    items = []
    for kind, (sub, exts) in GALLERY_DIRS.items():
        if bottle.request.query.get("kind", kind) != kind:
            continue
        folder = os.path.join(settings.FILEBROWSER_PATH, sub)
        try:
            names = os.listdir(folder)
        except OSError:
            continue
        for name in names:
            if not GALLERY_NAME.match(name) or not name.lower().endswith(exts):
                continue
            try:
                st = os.stat(os.path.join(folder, name))
            except OSError:
                continue
            items.append({"kind": kind, "name": name, "size": st.st_size, "mtime": int(st.st_mtime)})
    items.sort(key=lambda x: (x["mtime"], x["name"]), reverse=True)   # same second: sstv-X_dn.png above sstv-X.png
    bottle.response.content_type = 'application/json'
    return json.dumps(items)


@app.get('/gallery/file/<kind>/<name>')
def gallery_file(kind, name):
    root, path = gallery_path(kind, name)
    os.sync()
    response = bottle.static_file(name, root=root, download=bool(bottle.request.query.get('dl')))
    response.set_header("Cache-Control", "private, no-cache, no-store")
    return response


@app.get('/gallery/thumb/<kind>/<name>')
def gallery_thumb(kind, name):
    root, path = gallery_path(kind, name)
    if kind in ("shots", "sstv", "sstv_tx", "wefax", "wefax_tx"):
        return bottle.static_file(name, root=root)
    jpeg = avi_first_frame(path) if kind == "screenrec" else None
    if not jpeg:
        raise bottle.HTTPError(404, "No frame")
    bottle.response.content_type = 'image/jpeg'
    bottle.response.set_header("Cache-Control", "private, max-age=3600")
    return jpeg


@app.delete('/api/gallery/<kind>/<name>')
def delete_gallery_file(kind, name):
    root, path = gallery_path(kind, name)
    os.remove(path)
    return {"status": "OK"}


GALLERY_BULK_MAX = 1000


def gallery_selection(kind, names, items):
    """[(kind, name)] from kind + names and/or items ("kind/name"); ValueError when malformed.
    Names themselves are checked by gallery_path."""
    if not isinstance(names, list) or not isinstance(items, list) or not all(isinstance(x, str) for x in names + items):
        raise ValueError("Invalid request")
    if names and kind not in GALLERY_DIRS:
        raise ValueError("Invalid kind")
    if any("/" not in x for x in items):
        raise ValueError("Invalid item")
    pairs = list(dict.fromkeys([(kind, n) for n in names] + [tuple(x.split("/", 1)) for x in items]))
    if not 0 < len(pairs) <= GALLERY_BULK_MAX:
        raise ValueError(f"Select 1 to {GALLERY_BULK_MAX} files")
    return pairs


@app.post('/api/gallery/delete')
def delete_gallery_files():
    """JSON {"kind", "names": [...]} or {"items": ["kind/name", ...]}; results per file."""
    try:
        data = bottle.request.json
        if not isinstance(data, dict):
            raise ValueError("Invalid request")
        pairs = gallery_selection(data.get("kind"), data.get("names", []), data.get("items", []))
    except ValueError as e:
        return api_error(400, str(e))
    deleted, failed = [], []
    for kind, name in pairs:
        try:
            os.remove(gallery_path(kind, name)[1])
            deleted.append({"kind": kind, "name": name})
        except bottle.HTTPError:
            failed.append({"kind": kind, "name": name, "msg": "Not found"})
        except OSError as e:
            failed.append({"kind": kind, "name": name, "msg": e.strerror or str(e)})
    return {"status": "OK", "deleted": deleted, "failed": failed}


class ZipSink:
    """Write-only file for zipfile: no seek, so it writes data descriptors and the
    zip can be sent while it's made (nothing in RAM or on the SD card)."""

    def __init__(self):
        self.parts = []

    def write(self, data):
        self.parts.append(bytes(data))
        return len(data)

    def flush(self):
        pass

    def take(self):
        data, self.parts = b"".join(self.parts), []
        return data


def zip_stream(files):
    """Stored (the files are already compressed) zip of [(name in the zip, path)], in pieces."""
    sink = ZipSink()
    with zipfile.ZipFile(sink, "w") as zf:
        for arcname, path in files:
            info = zipfile.ZipInfo.from_file(path, arcname, strict_timestamps=False)   # radio clock may be 1970
            with open(path, "rb") as src, zf.open(info, "w") as dst:
                for chunk in iter(lambda: src.read(65536), b""):
                    dst.write(chunk)
                    yield sink.take()
    yield sink.take()


@app.route('/api/gallery/zip', method=['GET', 'POST'])
def zip_gallery_files():
    """Fields kind + names (repeated) and/or items ("kind/name", repeated); files gone meanwhile are skipped."""
    params = bottle.request.params
    try:
        pairs = gallery_selection(params.get("kind"), params.getall("names"), params.getall("items"))
    except ValueError as e:
        return api_error(400, str(e))
    files = []
    for kind, name in pairs:
        try:
            files.append((kind, name, gallery_path(kind, name)[1]))
        except bottle.HTTPError:
            pass
    if not files:
        return api_error(404, "Not found")
    one = len({k for k, _, _ in files}) == 1
    os.sync()
    zip_name = f"x6100-{files[0][0] if one else 'all'}-{datetime.now().strftime('%Y%m%d-%H%M%S')}.zip"
    bottle.response.content_type = "application/zip"
    bottle.response.set_header("Content-Disposition", f'attachment; filename="{zip_name}"')
    bottle.response.set_header("Cache-Control", "private, no-cache, no-store")
    return zip_stream([(name if one else f"{kind}/{name}", path) for kind, name, path in files])


SSTV_TX_MAX = 4 * 1024 * 1024


@app.post('/api/sstv/tx_pics')
def upload_sstv_tx_pic():
    """A PNG for the radio's SSTV TX pictures (multipart field "file")"""
    return upload_tx_pic("sstv_tx")


@app.post('/api/wefax/tx_pics')
def upload_wefax_tx_pic():
    """A PNG for the radio's WeFax TX pictures (multipart field "file")"""
    return upload_tx_pic("wefax_tx")


def upload_tx_pic(kind):
    upload = bottle.request.files.get("file")
    if upload is None:
        return api_error(400, "No file")
    name = upload.raw_filename
    if not GALLERY_NAME.match(name) or not name.endswith(".png"):
        return api_error(400, "Invalid file name")
    data = upload.file.read(SSTV_TX_MAX + 1)
    if len(data) > SSTV_TX_MAX:
        return api_error(413, "Larger than 4 MB")
    if not data.startswith(b"\x89PNG"):
        return api_error(400, "Not a PNG")
    folder = os.path.join(settings.FILEBROWSER_PATH, GALLERY_DIRS[kind][0])
    os.makedirs(folder, exist_ok=True)
    if bottle.request.query.get("unique"):   # the gallery page: keep an existing file, name-1.png, name-2.png...
        # ponytail: check then replace, two uploads of the same name at the same moment can still clash
        stem, n = name[:-4], 1
        while os.path.exists(os.path.join(folder, name)):
            name, n = f"{stem}-{n}.png", n + 1
    tmp = os.path.join(folder, "." + name + ".tmp")   # hidden: the radio and the gallery skip it
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, os.path.join(folder, name))
    return {"status": "OK", "name": name}


# Backup / restore routes
# A backup is a tar(.gz) with manifest.json and a fixed set of member names. An uploaded
# archive is never extracted by tarfile: only whitelisted names are copied, to a work dir.

BACKUP_MAX_BYTES = 50 * 1024 * 1024   # upload size and total unpacked size
BACKUP_MAX_MEMBERS = 200
BACKUP_TEXT_MAX = 1024 * 1024         # any member that is not a .db, an .mp3 or the boot picture (BOOT_PICTURE_MAX)
BACKUP_NAME = r"[A-Za-z0-9][A-Za-z0-9 ._-]{0,59}"
BACKUP_DIRS = (("voice", "msg/", re.compile("msg/" + BACKUP_NAME + r"\.mp3")),
               ("wifi", "wifi/", re.compile("wifi/" + BACKUP_NAME + r"\.nmconnection")))
BACKUP_GUI_PARTS = ("settings", "memories", "qso", "cw")   # files the GUI owns: restore with it stopped
# NetworkManager reads its profile files again, the restored WiFi networks among them: the D-Bus call that
# `nmcli connection reload` makes. The radios have no nmcli, and no D-Bus module for Python; dbus-send comes with D-Bus
NM_RELOAD = ["dbus-send", "--system", "--print-reply", "--dest=org.freedesktop.NetworkManager",
             "/org/freedesktop/NetworkManager/Settings", "org.freedesktop.NetworkManager.Settings.ReloadConnections"]
NM_RELOAD_DELAY = 2   # s after the restore's answer, see nm_reload_later
TAR_ERRORS = (tarfile.TarError, EOFError, OSError) + ((zlib.error,) if zlib else ())

backup_lock = threading.Lock()


class BackupError(Exception):
    pass


def backup_files():
    """Fixed members: name -> (part, path on the radio). memory_slots.json is made from params.db."""
    return {"params.db": ("settings", settings.DB_PATH),
            "channels.json": ("memories", settings.CHANNELS_FILE),
            "memory_slots.json": ("memories", settings.DB_PATH),
            "cluster.conf": ("cluster", settings.CLUSTER_CONF),
            "tci.conf": ("tci", settings.TCI_CONF),
            "qso_log.db": ("qso", settings.QSO_LOG_DB),
            "cw_trainer.json": ("cw", settings.CW_TRAINER_FILE),
            "bootlogo.png": ("bootpic", settings.BOOT_PICTURE),
            # The apps' own lists and settings, none of their accounts or keys (Zello's account.conf and
            # private_key.pem, SVXConnect's pki/, the SvxLink repeater's folder, the DMR hotspot password stay out): the
            # GUI reads each again when its app opens, GhostNet's when it changes
            "ghostnet.conf": ("apps", settings.GHOSTNET_CONF),
            "ghostnet_nets.txt": ("apps", settings.GHOSTNET_NETS_USER),
            "iradio/favorites.tsv": ("apps", settings.IRADIO_FAV_FILE),
            "iradio/country": ("apps", settings.IRADIO_COUNTRY_FILE),
            "zello/channels.txt": ("apps", os.path.join(settings.ZELLO_DIR, "channels.txt")),
            **{"svxconnect/" + os.path.basename(svx_conf(n)): ("apps", svx_conf(n)) for n in range(1, SVX_PROFILES + 1)},
            "dmr/dmr.conf": ("apps", os.path.join(settings.DMR_DIR, "dmr.conf"))}


def backup_member(name):
    """(part, path on the radio) of a member name, None when it isn't a known one."""
    if name in backup_files():
        return backup_files()[name]
    for part, prefix, pattern in BACKUP_DIRS:
        if pattern.fullmatch(name):
            return part, os.path.join(settings.VOICE_DIR if part == "voice" else settings.WIFI_DIR, name[len(prefix):])
    return None


def backup_current():
    """member -> path of everything the radio has now."""
    files = {n: p for n, (_, p) in backup_files().items() if os.path.isfile(p)}
    for part, prefix, pattern in BACKUP_DIRS:
        d = settings.VOICE_DIR if part == "voice" else settings.WIFI_DIR
        try:
            names = sorted(os.listdir(d))
        except OSError:
            continue
        files.update({prefix + n: os.path.join(d, n) for n in names if pattern.fullmatch(prefix + n)})
    return files


KEYFILE_ESCAPES = {b"s": b" ", b"n": b"\n", b"t": b"\t", b"r": b"\r", b"\\": b"\\", b";": b";"}


def keyfile_bytes(value):
    """A NetworkManager keyfile's byte value (the SSID): a list of numbers ("72;111;109;101;"), or else the text
    with its escapes"""
    parts = value.rstrip(b";").split(b";")
    if value and all(p.isdigit() and int(p) < 256 for p in parts):
        return bytes(int(p) for p in parts)
    out, i = bytearray(), 0
    while i < len(value):
        if value[i:i + 1] == b"\\" and value[i + 1:i + 2] in KEYFILE_ESCAPES:
            out += KEYFILE_ESCAPES[value[i + 1:i + 2]]
            i += 2
        else:
            out += value[i:i + 1]
            i += 1
    return bytes(out)


def wifi_profile(path):
    """(SSID, time last used) of a NetworkManager profile file of a network the radio joins, None for any other
    (Ethernet, a hotspot) or a file that can't be read"""
    try:
        with open(path, "rb") as f:
            lines = f.read(BACKUP_TEXT_MAX).split(b"\n")
    except OSError:
        return None
    keys, section = {}, b""
    for line in lines:
        line = line.strip(b"\r").lstrip()
        if line.startswith(b"[") and line.rstrip().endswith(b"]"):
            section = line.strip()[1:-1]
        elif line and not line.startswith((b"#", b";")) and b"=" in line:
            k, _, v = line.partition(b"=")
            keys[(section, k.strip())] = v.lstrip()
    wifi = b"wifi" if (b"wifi", b"ssid") in keys else b"802-11-wireless"
    if keys.get((b"connection", b"type")) not in (b"wifi", b"802-11-wireless") or (wifi, b"ssid") not in keys \
            or keys.get((wifi, b"mode"), b"infrastructure") != b"infrastructure":
        return None
    stamp = keys.get((b"connection", b"timestamp"), b"0")
    return keyfile_bytes(keys[(wifi, b"ssid")]), int(stamp) if stamp.isdigit() else 0


def wifi_in_place(todo, files):
    """The WiFi networks of a restore go onto the radio's own profile of the same network (SSID), when it has one
    under another file name: NetworkManager names a file after the profile, the GUI's after the SSID, another
    system's after whatever it was called there, and the radio had two profiles of one network then, the old
    password tried as well. Several of one network in the backup: the latest used is the one left. todo: member ->
    file on the radio, as restore_backup makes it; changed in place, the networks last"""
    have = {}   # SSID -> (time last used, file on the radio)
    try:
        names = sorted(os.listdir(settings.WIFI_DIR))
    except OSError:
        names = []
    for n in names:
        path = os.path.join(settings.WIFI_DIR, n)
        info = wifi_profile(path) if n.endswith(".nmconnection") and os.path.isfile(path) else None
        if info and (info[0] not in have or info[1] > have[info[0]][0]):
            have[info[0]] = info[1], path
    nets = []
    for name in [n for n in todo if backup_member(n)[0] == "wifi"]:
        info = wifi_profile(files[name])
        nets.append((info[1] if info else 0, name, info[0] if info else None, todo.pop(name)))
    for _, name, ssid, dst in sorted(nets):
        if ssid is not None:
            dst = have.setdefault(ssid, (0, dst))[1]
        todo[name] = dst


def plural(n, word):
    return f"{n} {word}" + ("" if n == 1 else "s")


def fmt_size(n):
    return f"{n / 1048576:.1f} MB" if n >= 1048576 else f"{max(n // 1024, 1)} kB" if n else "0 kB"


def read_text(path):
    with open(path, errors="replace") as f:
        return f.read(BACKUP_TEXT_MAX)


def memory_rows(path):
    """[[id, name, val]] of the MEM slots, from memory_slots.json or from a params.db. The table can have other rows
    too: older firmware kept the FT8 and FT4 dial frequencies there, with a text label (#462)"""
    if path.endswith(".json"):
        with open(path) as f:
            return [r for r in json.load(f)["rows"] if r[0] in MEM_SLOTS]
    con = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
    try:
        return [list(r) for r in con.execute("SELECT id, name, val FROM memory WHERE id BETWEEN ? AND ?",
                                             (MEM_SLOTS[0], MEM_SLOTS[-1]))]
    finally:
        con.close()


def describe_backup(files, date=None):
    """part -> one line summary of the members in files (member -> path); date overrides the file time."""
    def when(member):
        return date or datetime.fromtimestamp(os.path.getmtime(files[member])).strftime("%Y-%m-%d %H:%M")

    def count(member, sql):
        con = sqlite3.connect(f"file:{files[member]}?mode=ro", uri=True)
        try:
            return con.execute(sql).fetchone()[0]
        finally:
            con.close()

    out = {}
    try:
        if "params.db" in files:
            out["settings"] = when("params.db")
        if "channels.json" in files or "memory_slots.json" in files:
            slots = len({r[0] for r in memory_rows(files["memory_slots.json"]) if r[1] == "vfoa_freq"}) \
                if "memory_slots.json" in files else 0
            try:   # the channels the radio takes from it, as the Memories page lists them
                with open(files["channels.json"], "rb") as f:
                    chans = len(channels_load(f.read(), finite=False)[1])
            except (KeyError, OSError, ValueError, TypeError):
                chans = 0
            out["memories"] = f"{plural(slots, 'slot')}, {plural(chans, 'channel')}"
        if "cluster.conf" in files:
            lines = read_text(files["cluster.conf"]).splitlines()
            servers = sum(1 for x in lines if x.startswith("server="))
            alerts = sum(1 for x in lines if x.startswith("alert"))
            out["cluster"] = plural(servers, "server") + (f", {plural(alerts, 'alert')}" if alerts else "")
        if "tci.conf" in files:
            on = "enabled=1" in read_text(files["tci.conf"]).splitlines()
            out["tci"] = "server enabled" if on else "server disabled"
        if "qso_log.db" in files:
            out["qso"] = plural(count("qso_log.db", "SELECT count(*) FROM qso_log"), "QSO")
        voice = [n for n in files if n.startswith("msg/")]
        if voice:
            size = sum(os.path.getsize(files[n]) for n in voice)
            out["voice"] = f"{plural(len(voice), 'message')}, {fmt_size(size)}"
        if "cw_trainer.json" in files:
            out["cw"] = when("cw_trainer.json")
        wifi = [n for n in files if n.startswith("wifi/")]
        if wifi:
            out["wifi"] = plural(len(wifi), "network")
        if "bootlogo.png" in files:
            out["bootpic"] = "your own, " + fmt_size(os.path.getsize(files["bootlogo.png"]))
        apps_in = []
        if "ghostnet.conf" in files or "ghostnet_nets.txt" in files:
            apps_in.append("GhostNet " + " and ".join(w for n, w in (("ghostnet.conf", "settings"),
                                                                     ("ghostnet_nets.txt", "nets")) if n in files))
        if "iradio/favorites.tsv" in files:
            favs = sum(1 for x in read_text(files["iradio/favorites.tsv"]).splitlines()
                       if x.split("\t")[0] and iradio_url_ok((x.split("\t") + [""])[1]))
            apps_in.append(plural(favs, "favourite station"))
        elif "iradio/country" in files:
            apps_in.append("Internet radio country")
        if "zello/channels.txt" in files:
            chans = {" ".join(x.split()) for x in read_text(files["zello/channels.txt"]).splitlines()} - {""}
            apps_in.append(plural(len(chans), "Zello channel"))
        svx = sum(1 for n in files if n.startswith("svxconnect/"))
        if svx:
            apps_in.append("SVXConnect settings" if svx == 1 else f"SVXConnect settings of {svx} reflectors")
        if apps_in:
            out["apps"] = ", ".join(apps_in)
    except (OSError, ValueError, KeyError, TypeError, sqlite3.Error):
        pass   # a part that can't be read just has no summary
    return out


def check_sqlite(path, table):
    try:
        con = sqlite3.connect(f"file:{path}?mode=ro", uri=True)
        try:
            ok = con.execute("PRAGMA integrity_check").fetchall() == [("ok",)]
            ok = ok and con.execute("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?", (table,)).fetchone()
        finally:
            con.close()
    except sqlite3.Error:
        ok = False
    if not ok:
        raise BackupError(f"{os.path.basename(path)} in the file is not a valid database")


def check_member(name, path):
    """Content check of one unpacked member; raises BackupError."""
    try:
        if name == "params.db":
            check_sqlite(path, "params")
        elif name == "qso_log.db":
            check_sqlite(path, "qso_log")
        elif name == "memory_slots.json":
            with open(path) as f:
                rows = json.load(f)["rows"]
            if not isinstance(rows, list) or not all(isinstance(r, list) and len(r) == 3 and isinstance(r[0], int)
                                                     for r in rows):
                raise ValueError
            # Only the slots are restored: a backup made up to v0.3.15 can have older firmware's rows too (memory_rows)
            rows = [r for r in rows if r[0] in MEM_SLOTS]
            if len(rows) > 1000 or not all(isinstance(r[1], str) and len(r[1]) <= 32 and isinstance(r[2], (int, float))
                                           and not isinstance(r[2], bool) for r in rows):
                raise ValueError
        elif name == "channels.json":   # one the radio reads, as the Memories page reads it
            with open(path, "rb") as f:
                channels_load(f.read(), finite=False)
        elif name == "cw_trainer.json":
            with open(path) as f:
                json.load(f)
        elif name == "bootlogo.png":   # as the Display page takes one: else the radio would start with ours
            with open(path, "rb") as f:
                why = boot_picture_error(f.read(BOOT_PICTURE_MAX + 1))
            if why:
                raise BackupError(f"The boot picture in the file: {why}")
        elif name.endswith((".conf", ".nmconnection")):
            with open(path, "rb") as f:
                data = f.read()
            if b"\0" in data or (name.endswith(".nmconnection") and b"[connection]" not in data):
                raise ValueError
        elif backup_member(name)[0] == "apps":   # the apps' lists: lines of text
            with open(path, "rb") as f:
                data = f.read()
            if b"\0" in data:
                raise ValueError
            data.decode("utf-8")
    except (OSError, ValueError, KeyError, TypeError):
        raise BackupError(f"{name} in the file is not valid")


def unpack_backup(archive, stage):
    """Checks a backup and copies its members into stage. Returns the manifest."""
    with open(archive, "rb") as f:
        gz = f.read(2) == b"\x1f\x8b"
    if gz and not zlib:
        raise BackupError("This radio image can't read .tar.gz backups: upload a plain .tar")
    try:
        with tarfile.open(archive, "r:gz" if gz else "r:") as tf:
            seen, total = set(), 0
            for m in tf:
                if len(seen) >= BACKUP_MAX_MEMBERS:
                    raise BackupError("Too many items in the file")
                if m.name != "manifest.json" and not backup_member(m.name):
                    raise BackupError(f"Unexpected item in the file: {m.name[:60]!r}")
                if m.type not in (tarfile.REGTYPE, tarfile.AREGTYPE) or m.name in seen:
                    raise BackupError(f"Unexpected item in the file: {m.name[:60]!r}")
                total += m.size
                limit = BOOT_PICTURE_MAX if m.name == "bootlogo.png" else BACKUP_TEXT_MAX
                if total > BACKUP_MAX_BYTES or (m.size > limit and not m.name.endswith((".db", ".mp3"))):
                    raise BackupError("The file is too large")
                seen.add(m.name)
                dst = os.path.join(stage, m.name)
                os.makedirs(os.path.dirname(dst), mode=0o700, exist_ok=True)
                with tf.extractfile(m) as src, open(dst, "wb") as out:
                    shutil.copyfileobj(src, out)
                    out.flush()
                    os.fsync(out.fileno())
    except TAR_ERRORS as e:
        raise BackupError(f"Not a valid backup file ({e.__class__.__name__})")
    try:
        with open(os.path.join(stage, "manifest.json")) as f:
            manifest = json.load(f)
        if manifest["version"] != 1 or not isinstance(manifest["date"], str):
            raise ValueError
    except (OSError, ValueError, KeyError, TypeError):
        raise BackupError("Not an X6100 backup: manifest.json is missing or has an unknown version")
    for name in seen - {"manifest.json"}:
        check_member(name, os.path.join(stage, name))
    return manifest


def backup_error(status, msg):
    bottle.response.status = status
    return {"status": "error", "msg": msg}


@app.route('/backup')
def backup():
    return bottle.template('backup')


@app.get('/api/backup')
def get_backup():
    return {"parts": describe_backup(backup_current())}


@app.get('/api/backup/download')
def download_backup():
    parts = [p for p in bottle.request.query.get("parts", "").split(",") if p]
    files = {n: p for n, p in backup_current().items() if backup_member(n)[0] in parts}
    if not files:
        return backup_error(400, "Nothing to back up")
    now = datetime.now()
    os.makedirs(settings.BACKUP_WORK, mode=0o700, exist_ok=True)
    out = tempfile.TemporaryFile(dir=settings.BACKUP_WORK)
    try:
        with tempfile.TemporaryDirectory(dir=settings.BACKUP_WORK) as tmp:
            for name, path in list(files.items()):
                copy = os.path.join(tmp, name.replace("/", "_"))
                if name == "memory_slots.json":
                    with open(copy, "w") as f:
                        json.dump({"rows": memory_rows(path)}, f)
                elif name.endswith(".db"):   # consistent copy while the GUI has it open
                    src, dst = sqlite3.connect(f"file:{path}?mode=ro", uri=True), sqlite3.connect(copy)
                    src.backup(dst)
                    src.close()
                    dst.close()
                else:
                    shutil.copyfile(path, copy)
                files[name] = copy
            callsign = read_callsign()
            call = re.sub(r"[^A-Za-z0-9_-]", "-", callsign)
            manifest = {"version": 1, "date": now.strftime("%Y-%m-%d %H:%M"), "callsign": callsign,
                        "parts": describe_backup(files, now.strftime("%Y-%m-%d %H:%M"))}
            with tarfile.open(fileobj=out, mode="w:gz" if zlib else "w") as tf:
                data = json.dumps(manifest, indent=1).encode()
                info = tarfile.TarInfo("manifest.json")
                info.size, info.mtime = len(data), int(now.timestamp())
                tf.addfile(info, io.BytesIO(data))
                for name, copy in files.items():
                    info = tf.gettarinfo(copy, name)
                    info.uid = info.gid = 0
                    info.uname = info.gname = ""
                    info.mode = 0o600
                    with open(copy, "rb") as f:
                        tf.addfile(info, f)
    except (OSError, sqlite3.Error, ValueError) as e:
        out.close()
        return backup_error(500, f"Can't make the backup: {e}")
    out.seek(0, os.SEEK_END)
    size = out.tell()
    out.seek(0)
    ext = "tar.gz" if zlib else "tar"
    name = f"x6100-backup-{call + '-' if call else ''}{now.strftime('%Y-%m-%d')}.{ext}"
    bottle.response.content_type = "application/gzip" if zlib else "application/x-tar"
    bottle.response.set_header("Content-Disposition", f'attachment; filename="{name}"')
    bottle.response.set_header("Content-Length", str(size))
    return out


def backup_stage():
    return os.path.join(settings.BACKUP_WORK, "stage")


@app.post('/api/backup/upload')
def upload_backup():
    length = bottle.request.content_length
    if length <= 0 or length > BACKUP_MAX_BYTES:
        return backup_error(413, "The file is empty or larger than 50 MB")
    if not backup_lock.acquire(blocking=False):
        return backup_error(409, "Another backup operation is running")
    try:
        stage = backup_stage()
        stage_clear()
        os.makedirs(stage, mode=0o700)
        archive = os.path.join(settings.BACKUP_WORK, "upload.tar")
        try:
            with open(archive, "wb") as f:
                left, src = length, bottle.request.environ["wsgi.input"]
                while left > 0:
                    chunk = src.read(min(left, 65536))
                    if not chunk:
                        raise BackupError("Upload interrupted")
                    f.write(chunk)
                    left -= len(chunk)
            manifest = unpack_backup(archive, stage)
        except (BackupError, OSError) as e:
            shutil.rmtree(stage, ignore_errors=True)
            return backup_error(400, str(e))
        finally:
            try:
                os.remove(archive)
            except OSError:
                pass
        in_file = describe_backup(stage_files(), manifest["date"][:32])
        token = stage_token_new()
        return {"date": manifest["date"][:32], "callsign": str(manifest.get("callsign", ""))[:16], "token": token,
                "parts": {p: {"file": s, "now": describe_backup(backup_current()).get(p, "")} for p, s in in_file.items()}}
    finally:
        backup_lock.release()


def stage_token_path():
    return os.path.join(settings.BACKUP_WORK, "stage.token")


def stage_token_new():
    """The identity of the upload just staged: the restore must name it, so a backup uploaded
    from another tab in between is never restored under this one's preview (audit A10)."""
    token = secrets.token_hex(8)
    with open(stage_token_path(), "w") as f:
        f.write(token)
    return token


def stage_token():
    try:
        with open(stage_token_path()) as f:
            return f.read().strip()
    except OSError:
        return ""


def stage_clear():
    shutil.rmtree(backup_stage(), ignore_errors=True)
    try:
        os.remove(stage_token_path())
    except OSError:
        pass


def stage_files():
    """member -> path of what the last upload unpacked."""
    files = {}
    for root, _, names in os.walk(backup_stage()):
        for n in names:
            path = os.path.join(root, n)
            member = os.path.relpath(path, backup_stage()).replace(os.sep, "/")
            if member != "manifest.json":
                files[member] = path
    return files


def install_file(src, dst, mode):
    """Atomic copy: tmp file in the target directory, fsync, rename."""
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = dst + ".tmp"
    with open(src, "rb") as i, open(tmp, "wb") as o:
        shutil.copyfileobj(i, o)
        o.flush()
        os.fsync(o.fileno())
    os.chmod(tmp, mode)
    os.replace(tmp, dst)


def save_safety_copy(member, path):
    if not os.path.isfile(path):
        return
    dst = os.path.join(settings.BACKUP_SAFETY, member)
    os.makedirs(os.path.dirname(dst), mode=0o700, exist_ok=True)
    if member.endswith(".db"):
        try:
            src, out = sqlite3.connect(path), sqlite3.connect(dst)
            src.backup(out)
            src.close()
            out.close()
            return
        except sqlite3.Error:
            pass   # not a database (corrupt): plain copy
    shutil.copyfile(path, dst)


def apply_memory_slots(path):
    rows = memory_rows(path)
    con = sqlite3.connect(settings.DB_PATH)
    try:
        with con:
            con.execute("DELETE FROM memory WHERE id BETWEEN ? AND ?", (MEM_SLOTS[0], MEM_SLOTS[-1]))
            con.executemany("INSERT OR REPLACE INTO memory(id, name, val) VALUES(?, ?, ?)", rows)
    finally:
        con.close()


def gui_service(action):
    """The GUI's init script; its exit status (audit A22)."""
    return subprocess.run([settings.GUI_INIT, action], capture_output=True, timeout=60).returncode


def gui_running():
    """The GUI or its start loop is alive: a writer of the settings and the log."""
    for name in ("x6100_gui", "x6100_daemon"):
        if subprocess.run(["pidof", name], capture_output=True).returncode == 0:
            return True
    return False


def gui_stop_for_restore():
    """Stops the GUI and waits for it and its start loop to be gone: a restore over a live
    writer would be undone or corrupt the database. The error text if they stay (audit A22)."""
    rc = gui_service("stop")
    for _ in range(20):
        if not gui_running():
            return None
        time.sleep(0.5)
    gui_service("start")    # whatever stopped comes back; nothing was replaced
    return f"The radio screen did not stop (exit {rc}): nothing was replaced"


def nm_reload_later():
    """NetworkManager reads the restored networks a moment after the restore's answer has gone out. A restored
    file that replaces the network the radio is on with another profile (another radio's, a new UUID) makes it
    leave that network and join the restored one: the browser's link drops meanwhile, and with another radio's
    static Ethernet address the radio moves to that address. A reload that fails leaves them to the next start"""
    def reload():
        try:
            subprocess.run(NM_RELOAD, capture_output=True, timeout=20)
        except (OSError, subprocess.SubprocessError):
            pass

    t = threading.Timer(NM_RELOAD_DELAY, reload)
    t.daemon = True
    t.start()


@app.post('/api/backup/restore')
def restore_backup():
    body = bottle.request.json or {}
    parts = body.get("parts")
    if not isinstance(parts, list) or not parts:
        return backup_error(400, "Nothing selected")
    if not backup_lock.acquire(blocking=False):
        return backup_error(409, "Another backup operation is running")
    try:
        token = stage_token()
        if not token or str(body.get("token", "")) != token:
            return backup_error(409, "The backup shown is not the one on the radio any more: choose the file again")
        files = stage_files()
        todo = {}   # member -> path on the radio, in the order of params.db first
        for name, path in sorted(files.items(), key=lambda x: x[0] != "params.db"):
            member = backup_member(name)
            if member and member[0] in parts:
                todo[name] = member[1]
        if not todo:
            return backup_error(409, "No uploaded backup: choose the file again")
        if any(backup_member(n)[0] == "wifi" for n in todo):
            wifi_in_place(todo, files)
        gui = any(backup_member(n)[0] in BACKUP_GUI_PARTS for n in todo)
        gui_up = False
        if gui:
            try:
                err = gui_stop_for_restore()
            except (OSError, subprocess.SubprocessError) as e:
                return backup_error(500, f"Can't stop the radio screen: {e}")
            if err:
                return backup_error(500, err)
        failed, restored, saved = {}, [], set()
        try:
            for name, dst in todo.items():
                part = backup_member(name)[0]
                try:
                    if name == "memory_slots.json":
                        if "params.db" not in todo:   # else already saved, and dst is the new file
                            save_safety_copy("params.db", dst)
                        apply_memory_slots(files[name])
                    else:
                        # A WiFi network under the name of the radio's file it goes onto (wifi_in_place), and the
                        # radio's own once: a second of the network in the backup goes onto the first
                        keep = "wifi/" + os.path.basename(dst) if part == "wifi" else name
                        if dst not in saved:
                            save_safety_copy(keep, dst)
                            saved.add(dst)
                        install_file(files[name], dst, 0o600 if part == "wifi" else 0o644)
                        if name.endswith(".db"):
                            for ext in ("-wal", "-shm"):   # stale journal of the replaced file
                                try:
                                    os.remove(dst + ext)
                                except OSError:
                                    pass
                    if part not in restored:
                        restored.append(part)
                except (OSError, sqlite3.Error, ValueError, KeyError) as e:
                    failed[part] = str(e)
            os.sync()
        finally:
            if gui:
                try:
                    rc = gui_service("start")
                    gui_up = rc == 0
                    if rc:
                        failed["gui"] = f"The radio screen did not start (exit {rc}): switch the radio off and on"
                except (OSError, subprocess.SubprocessError) as e:
                    failed["gui"] = f"Can't start the radio screen: {e}"
            stage_clear()
        if "wifi" in restored:
            nm_reload_later()
        restored = [p for p in restored if p not in failed]
        return {"restored": restored, "failed": failed, "gui_restarted": gui_up}
    finally:
        backup_lock.release()


# Flights: the aircraft around the radio, as APP > Flights shows them (src/dialog_flights.c), from the same helper
# (rootfs/usr/sbin/x6100-flights). The helper sends the position rounded to 0.1 degree to adsb.lol. Asked only
# while the page is open and seen: its script asks again when the helper says, nothing runs here between.

FLIGHTS_RANGES = (25, 50, 100, 200, 400)


def locator_center(grid):
    """The centre of a Maidenhead locator of 4, 6 or 8 characters as (lat, lon); None when it is not one. The Flights
    and the Weather pages"""
    g = (grid or "").strip().upper()
    if len(g) not in (4, 6, 8) or not re.fullmatch(r"[A-R]{2}[0-9]{2}([A-X]{2}([0-9]{2})?)?", g):
        return None
    lon = (ord(g[0]) - 65) * 20 - 180 + int(g[2]) * 2
    lat = (ord(g[1]) - 65) * 10 - 90 + int(g[3])
    w, h = 2.0, 1.0
    if len(g) >= 6:
        w, h = w / 24, h / 24
        lon += (ord(g[4]) - 65) * w
        lat += (ord(g[5]) - 65) * h
    if len(g) == 8:
        w, h = w / 10, h / 10
        lon += int(g[6]) * w
        lat += int(g[7]) * h
    return lat + h / 2, lon + w / 2


def flights_position(grid):
    """(lat, lon, where) for the page: the locator typed on it, else where the radio is as the GUI says (its GPS, the
    phone's, the QTH locator: station_position; not the place of its country, which the Weather page takes), else the
    QTH locator of params.db while the GUI does not answer. None without any"""
    if grid:
        c = locator_center(grid)
        return (c[0], c[1], grid.strip().upper()) if c else None
    reply = display_call({"cmd": "pos_get"}) or {}
    if reply.get("t") == "pos" and reply.get("src") != "Country" and isinstance(reply.get("lat"), (int, float)) \
            and isinstance(reply.get("lon"), (int, float)):
        src = str(reply.get("src") or "")
        return reply["lat"], reply["lon"], f"Locator {read_param('qth')}" if src == "Locator" else src
    qth = read_param("qth")
    c = locator_center(qth)
    return (c[0], c[1], f"Locator {qth}") if c else None


@app.route('/flights')
def flights_page():
    return bottle.template('flights', ranges=FLIGHTS_RANGES)


@app.get('/api/flights')
def flights_get():
    q = bottle.request.query
    try:
        km = int(q.get("km", "100"))
    except ValueError:
        km = 0
    if km not in FLIGHTS_RANGES:
        return api_error(400, "Range: one of " + ", ".join(map(str, FLIGHTS_RANGES)) + " km")
    grid = q.get("grid", "").strip()
    pos = flights_position(grid)
    if not pos:
        return api_error(400 if grid else 409, "Not a locator: 4, 6 or 8 characters (JO20, JO20ab)" if grid else
                         "No position: set the QTH locator on the radio (Settings > General), or plug in a GPS")
    try:
        with open(settings.APP_VERSION) as f:
            ver = f.read().strip()
    except OSError:
        ver = ""
    env = dict(os.environ, X6100_FW=ver) if ver else dict(os.environ)
    try:
        # Allow time for the helper to wait for the GUI's request and then make its own.
        r = subprocess.run([settings.FLIGHTS_CMD, "update", "%.5f" % pos[0], "%.5f" % pos[1], str(km),
                            settings.FLIGHTS_FILE], capture_output=True, text=True, timeout=45, env=env)
        line = (r.stdout or "").strip().splitlines()[-1:] or [""]
    except (OSError, subprocess.SubprocessError) as e:
        line = [f"error {e}"]
    if not line[0].startswith("ok "):
        return api_error(502, line[0][6:] if line[0].startswith("error ") else "No answer from x6100-flights")
    try:
        with open(settings.FLIGHTS_FILE, encoding="utf-8") as f:
            doc = json.load(f)
    except (OSError, ValueError) as e:
        return api_error(502, f"Can't read the answer: {e}")
    doc["where"] = pos[2]
    return doc


# Weather: as APP > Weather shows it (src/dialog_meteo.c), from the same helper (rootfs/usr/sbin/x6100-meteo: Open-Meteo,
# OpenStreetMap's Nominatim for the place's name, the country's weather service for its warnings; the position sent
# rounded to 0.1 degree). Asked only while the page is open and seen: its script asks again every 15 minutes, and
# only the first ask and Update let the helper look up a place's name (Nominatim's policy). The country, the QTH
# locator and where the weather is for (Weather from, Weather place) are set on the radio, Settings > General >
# STATION: this page only reads them. Weather units (#315) its Units choice sets too (/api/display, meteo_units): the
# answer stays metric, the page's script shows it in the radio's units.


def units_global(v):
    """Settings > General > STATION > Units (#442) from the GUI's answer or params.db: 1 Metric, 2 US, else 0 (Per app:
    each app its own, Weather units here)"""
    try:
        v = int(v)
    except (TypeError, ValueError):
        return 0
    return v if v in (1, 2) else 0


def meteo_position(grid):
    """{lat, lon, src, where, cc, lang, notices, us} for the page: the locator typed on it, else what the radio asks
    for (its GPS, the phone's, the QTH locator, else the country's capital, or the locator alone or a place typed as
    its Weather from says: pos_get on the GUI's socket, as the Flights page asks), else the QTH locator of params.db
    while the GUI does not answer. None without any. notices: APP > Weather > Notices is on; us: Weather units is US"""
    reply = display_call({"cmd": "pos_get"}) or {}
    ok = reply.get("t") == "pos"
    cc = str(reply.get("cc") or "") if ok else read_param("country")
    lang = str(reply.get("lang") or "") if ok else read_param("language")
    pos = {"cc": cc if re.fullmatch(r"[A-Z]{2}", cc or "") else "-", "lang": lang or "en",
           "notices": bool(reply.get("notices")) if ok else read_param("meteo_alerts") == "1",
           "units_global": units_global(reply.get("units_global") if ok else read_param("units"))}
    pos["us"] = (pos["units_global"] == 2 if pos["units_global"] else
                 reply.get("units") == 1 if ok else read_param("meteo_units") == "1")
    if grid:
        c = locator_center(grid)
        return dict(pos, lat=c[0], lon=c[1], src="Locator", where=grid.strip().upper()) if c else None
    if ok and isinstance(reply.get("lat"), (int, float)) and isinstance(reply.get("lon"), (int, float)):
        src = str(reply.get("src") or "")
        where = {"Locator": f"Locator {read_param('qth')}",
                 "Typed": f"Place {reply.get('place') or ''}".strip(),
                 "Country": f"Country {reply.get('country') or cc}"}.get(src, src)
        return dict(pos, lat=reply["lat"], lon=reply["lon"], src=src, where=where)
    qth = read_param("qth")
    c = locator_center(qth)
    return dict(pos, lat=c[0], lon=c[1], src="Locator", where=f"Locator {qth}") if c else None


@app.route('/meteo')
def meteo_page():
    return bottle.template('meteo')


@app.get('/api/meteo')
def meteo_get():
    q = bottle.request.query
    grid = q.get("grid", "").strip()
    pos = meteo_position(grid)
    if not pos:
        return api_error(400 if grid else 409, "Not a locator: 4, 6 or 8 characters (JO20, JO20ab)" if grid else
                         "No position: plug in a GPS, or set the QTH locator or the country on the radio "
                         "(Settings > General > STATION)")
    out = settings.METEO_WEB_FILE if grid else settings.METEO_FILE
    try:
        with open(settings.APP_VERSION) as f:
            ver = f.read().strip()
    except OSError:
        ver = ""
    env = dict(os.environ, X6100_FW=ver) if ver else dict(os.environ)
    cmd = [settings.METEO_CMD, "update"] + (["--asked"] if q.get("asked") == "1" else []) + \
        ["%.5f" % pos["lat"], "%.5f" % pos["lon"], pos["cc"], pos["src"] or "-", pos["lang"], out]
    try:
        # its services at 20 s each and a country's warnings: a run of the GUI's before it at most
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=150, env=env)
        line = (r.stdout or "").strip().splitlines()[-1:] or [""]
    except (OSError, subprocess.SubprocessError) as e:
        line = [f"error {e}"]
    if line[0] != "ok":
        return api_error(502, line[0][6:] if line[0].startswith("error ") else "No answer from x6100-meteo")
    try:
        with open(out, encoding="utf-8") as f:
            doc = json.load(f)
    except (OSError, ValueError) as e:
        return api_error(502, f"Can't read the answer: {e}")
    doc["where"] = pos["where"]
    doc["notices"] = pos["notices"]
    doc["us"] = pos["us"]
    doc["units_global"] = pos["units_global"]
    return doc


# Zello routes: the Zello app (APP > Zello, src/dialog_zello.c) and its helper x6100-zello (rootfs/usr/sbin), the
# only one that talks to zello.io, and only while the app is on a channel. In ZELLO_DIR: account.conf (user, password,
# issuer: the Zello developer key's Issuer) and private_key.pem (its Private Key), the radio's own secrets, written
# for root alone and never handed back (the page says Set or Not set, the user name as its first two characters), not
# in a backup (backup_files) and not on the Files page (config_pages.secret_places); channels.txt, a channel a line,
# which the app lists. The account goes to zello.io and nowhere else: the Test here runs the helper.

ZELLO_ACCOUNT_KEYS = ("user", "password", "issuer")
ZELLO_CHANNELS_MAX = 20
ZELLO_KEY_MAX = 8192        # bytes of a pasted Private Key: a 4096-bit one is about 3300
ZELLO_PEM = re.compile(r"-----BEGIN (RSA )?PRIVATE KEY-----\s+([A-Za-z0-9+/=\s]+?)\s*-----END (RSA )?PRIVATE KEY-----")
zello_lock = threading.Lock()


def zello_path(name):
    return os.path.join(settings.ZELLO_DIR, name)


def zello_read():
    """account.conf as the helper reads it: "" for what is missing"""
    acc = dict.fromkeys(ZELLO_ACCOUNT_KEYS, "")
    try:
        with open(zello_path("account.conf"), encoding="utf-8", errors="replace") as f:
            for line in f:
                k, sep, v = line.rstrip("\r\n").partition("=")
                if sep and k.strip() in acc:
                    acc[k.strip()] = v if k.strip() == "password" else v.strip()
    except OSError:
        pass
    return acc


def zello_key_text():
    try:
        with open(zello_path("private_key.pem"), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def zello_secrets():
    """The password, the Issuer and the Private Key's lines: hidden in whatever a helper or a server says. Not the
    user name, often the callsign, which the other pages show: the Zello page never shows it whole"""
    acc = zello_read()
    found = {acc["password"], acc["issuer"]}
    found.update(line.strip() for line in zello_key_text().splitlines()
                 if len(line.strip()) >= 8 and "-----" not in line)
    return found


def zello_channels():
    out = []
    try:
        with open(zello_path("channels.txt"), encoding="utf-8", errors="replace") as f:
            for line in f:
                name = " ".join(line.split())
                if name and name not in out:
                    out.append(name)
    except OSError:
        pass
    return out[:ZELLO_CHANNELS_MAX]


def zello_write_file(name, text, mode):
    os.makedirs(settings.ZELLO_DIR, exist_ok=True)
    path = zello_path(name)
    tmp = path + ".tmp"
    with os.fdopen(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, mode), "w", encoding="utf-8") as f:
        f.write(text)
    os.replace(tmp, path)


def zello_user_shown(user):
    """The first two characters and an ellipsis: enough to tell which account, not the name"""
    return user[:2] + "\u2026" if len(user) > 2 else "\u2026" if user else ""


def zello_state(result=None):
    acc = zello_read()
    return {"user": zello_user_shown(acc["user"]), "user_set": bool(acc["user"]),
            "password_set": bool(acc["password"]), "issuer_set": bool(acc["issuer"]),
            "key_set": bool(ZELLO_PEM.search(zello_key_text())), "channels": zello_channels(), "result": result}


def zello_text(value, limit, what):
    """A typed value: str, no control characters, at most limit characters; "" when not sent"""
    if value is None:
        return ""
    if not isinstance(value, str) or len(value) > limit or any(ord(c) < 32 or ord(c) == 127 for c in value):
        raise ValueError(f"{what}: at most {limit} characters, on one line")
    return value


@app.route('/zello')
def zello_page():
    return bottle.template('zello')


@app.get('/api/zello')
def get_zello():
    return zello_state()


@app.post('/api/zello')
def set_zello():
    """{"user", "password", "issuer", "private_key", "channels": [...]}: an empty or missing account field keeps the
    one stored, channels replace the list when sent. {"clear": true} takes the account and the key away"""
    try:
        body = bottle.request.json
    except ValueError:
        body = None
    if not isinstance(body, dict):
        return api_error(400, "Send the settings as JSON")
    try:
        with zello_lock:
            if body.get("clear") is True:
                for name in ("account.conf", "private_key.pem"):
                    if os.path.exists(zello_path(name)):
                        os.remove(zello_path(name))
                return zello_state("Account and key cleared")
            acc = zello_read()
            user = zello_text(body.get("user"), 64, "User name").strip()
            password = zello_text(body.get("password"), 128, "Password")
            issuer = zello_text(body.get("issuer"), 300, "Issuer").strip()
            if issuer and not re.fullmatch(r"[!-~]+", issuer):
                raise ValueError("Issuer: printable characters, no spaces")
            pem = body.get("private_key") or ""
            if not isinstance(pem, str) or len(pem) > ZELLO_KEY_MAX:
                raise ValueError("Private Key: too long")
            pem = pem.replace("\\n", "\n").replace("\r\n", "\n").strip()
            if pem and not ZELLO_PEM.fullmatch(pem):
                raise ValueError("Private Key: paste all of it, from -----BEGIN PRIVATE KEY----- to "
                                 "-----END PRIVATE KEY-----")
            channels = None
            if "channels" in body:
                if not isinstance(body["channels"], list):
                    raise ValueError("Channels: a list")
                channels = []
                for c in body["channels"]:
                    c = " ".join(zello_text(c, 64, "A channel's name").split())
                    if c and c not in channels:
                        channels.append(c)
                if len(channels) > ZELLO_CHANNELS_MAX:
                    raise ValueError(f"Channels: {ZELLO_CHANNELS_MAX} at most")
            for k, v in (("user", user), ("password", password), ("issuer", issuer)):
                if v:
                    acc[k] = v
            if user or password or issuer:
                zello_write_file("account.conf", "".join(f"{k}={acc[k]}\n" for k in ZELLO_ACCOUNT_KEYS if acc[k]),
                                 0o600)
            if pem:
                zello_write_file("private_key.pem", pem + "\n", 0o600)
            if channels is not None:
                zello_write_file("channels.txt", "".join(c + "\n" for c in channels), 0o644)
    except ValueError as e:
        return api_error(400, str(e))
    except OSError as e:
        return api_error(500, f"Can't save: {e}")
    return zello_state("Saved. On the radio: APP > Zello, Reload channels")


@app.post('/api/zello/test')
def test_zello():
    """x6100-zello test with the account saved: it logs on to zello.io and off again. Its line, the secrets hidden"""
    if not zello_lock.acquire(blocking=False):
        return api_error(409, "A test is running")
    try:
        acc = zello_read()
        env = dict(os.environ, X6100_ZELLO_DIR=settings.ZELLO_DIR)
        try:
            r = subprocess.run([settings.ZELLO_CMD, "test"], capture_output=True, text=True, timeout=40, env=env)
            lines = r.stdout.strip().splitlines()
            line = lines[-1] if lines else f"error exit code {r.returncode}"
        except subprocess.TimeoutExpired:
            line = "error no answer in 40 s: check the radio's network"
        except (OSError, subprocess.SubprocessError) as e:
            line = f"error {e}"
        line = hide_secrets(line, acc["user"])
    finally:
        zello_lock.release()
    ok = line.startswith("ok ")
    return {"ok": ok, "msg": line[3:] if ok else line[6:] if line.startswith("error ") else line}


# SVXConnect routes: the SVXConnect app (APP > SVXConnect, src/dialog_svx.c) and its helper /usr/bin/svxconnect
# (SVXConnect-CLI, tools/svxconnect), which talks to an SvxLink reflector set here, and only while the app is
# connected. Each reflector is a profile, SVX_PROFILES at most, and the app chooses among them (#773). In SVX_DIR, as
# src/svx_profiles.h has it: svxconnect.conf, the first profile's settings, which this page writes whole (the reflector,
# the callsign, the talkgroups; the paths the radio needs), svxconnect-2.conf and so on the others'; and pki/, what they
# log in with: the first profile's files in it, each other's in a folder of its own there (pki/2/).
#   Protocol 3 (SvxLink 25.05 and later) wants a certificate: the private key, the signing request, the certificate the
# reflector's sysop signed and the reflector's CA, written by svxconnect itself. Protocol 2, the reflectors before it,
# wants an auth key: auth-key, written here, the reflector it is for in its first line, as svxconnect answers no other
# one with it.
#   pki/ is the radio's own: for root alone, never handed back (the page says what the certificate is, from svxconnect
# --cert-status, and whether an auth key is set), not in a backup (backup_files) and not on the Files page
# (config_pages.secret_places); the keys are hidden in whatever a helper says. The enrolment, for protocol 3: svxconnect
# --enroll in the background, which sends the request and waits for the sysop (minutes or days, asking again every
# 30 s), or with a certificate asks the reflector whether it still takes it; one for each profile that wants it.

SVX_PROFILES = 8                # src/svx_profiles.h's SVX_PROFILES_MAX
SVX_TGS_MAX = 32                # talkgroups in the two lists together: the app's table holds as many
SVX_AUTH_KEY_MAX = 128          # bytes, svxconnect's AUTHKEY_MAX
SVX_CALL = re.compile(r"[A-Z0-9]{3,10}(-[A-Z0-9]{1,4})?")    # also the key's file name: no '/'
SVX_CALL_V2 = re.compile(r"[A-Z0-9][A-Z0-9/-]{1,14}[A-Z0-9]")    # a user's name on the reflector: no file has it
SVX_HOST = re.compile(r"(?=.{1,253}$)[A-Za-z0-9]([A-Za-z0-9-]{0,62})(\.[A-Za-z0-9]([A-Za-z0-9-]{0,62}))*\.?")
SVX_EMAIL = re.compile(r"[^\s@#;\"'\\]{1,64}@[^\s@#;\"'\\]+\.[^\s@#;\"'\\]+")
SVX_TG = re.compile(r"([1-9][0-9]{0,9})(\+{0,3})")
SVX_TEXT_BAD = re.compile(r"[#;\"'\\\x00-\x1f\x7f]")       # svxconnect.conf's comments and quotes
# What the page sets: name -> (default, the type: "int" lo hi, "bool", "tgs", "text")
SVX_FIELDS = {
    "name": ("", "text"), "protocol": (3, "protocol"),
    "callsign": ("", "call"), "email": ("", "email"), "reflector": ("", "host"), "port": (5300, "int", 1, 65535),
    "switchable": ("", "tgs"), "monitored": ("", "tgs"), "default_tg": (0, "int", 0, 4294967295),
    "lock_on_start": (False, "bool"), "linger_seconds": (30, "int", 10, 300), "idle_seconds": (0, "int", 0, 3600),
    "tx_timeout_sec": (120, "int", 30, 600), "roger_beep": (True, "bool"), "location": ("", "text"),
}
svx_lock = threading.Lock()
svx_enrolls = {}                # profile -> {"proc": its svxconnect --enroll while it runs, "rc": how the last ended}


def svx_path(*names):
    return os.path.join(settings.SVX_DIR, *names)


def svx_conf(n):
    """Profile n's settings. 0 is one that is not saved yet: none of its files are there"""
    return svx_path("svxconnect.conf" if n == 1 else f"svxconnect-{n}.conf")


def svx_pki(n, *names):
    """The folder of what profile n logs in with, or a file in it"""
    return svx_path("pki", *([] if n == 1 else [str(n)]), *names)


def svx_enroll_log_path(n):
    base, ext = os.path.splitext(settings.SVX_ENROLL_LOG)
    return base + ("" if n == 1 else f"-{n}") + ext


def svx_profiles():
    """The numbers of the profiles there are"""
    return [n for n in range(1, SVX_PROFILES + 1) if os.path.exists(svx_conf(n))]


def svx_which(value):
    """The profile a request is about: its number, 0 for a new one. Without one the first there is, 1 when there is
    none. ValueError: there is no such profile"""
    have = svx_profiles()
    if value is None:
        return (have or [1])[0]
    if not re.fullmatch("[0-9]", str(value)) or int(value) > SVX_PROFILES:
        raise ValueError("No such profile")
    if int(value) and have and int(value) not in have:
        raise ValueError("This reflector has been removed: load the page again")
    return int(value)


def svx_read(n):
    """Profile n's settings as this page wrote them: the defaults for what is missing"""
    out = {k: v[0] for k, v in SVX_FIELDS.items()}
    try:
        with open(svx_conf(n), encoding="utf-8", errors="replace") as f:
            for line in f:
                k, sep, v = line.split("#", 1)[0].partition("=")
                k, v = k.strip().lower(), v.strip()
                if not sep or k not in SVX_FIELDS:
                    continue
                kind = SVX_FIELDS[k][1]
                if kind == "int":
                    try:
                        out[k] = int(v)
                    except ValueError:
                        pass
                elif kind == "bool":
                    out[k] = v.lower() in ("on", "yes", "true", "1")
                elif kind == "protocol":
                    out[k] = 2 if v == "2" else 3       # as the app and svxconnect read it
                else:
                    out[k] = v
    except OSError:
        pass
    return out


def svx_tg_list(value, what):
    """"8, 1745+, 9990" or a list: [(id, '+'s)], checked as svxconnect reads it"""
    if isinstance(value, list):
        items = value
    elif isinstance(value, str):
        items = value.replace(",", " ").split()
    else:
        raise ValueError(f"{what}: talkgroups as 8, 1745+, 9990")
    out = []
    for it in items:
        m = SVX_TG.fullmatch(str(it).strip())
        if not m or int(m.group(1)) > 4294967295:
            raise ValueError(f"{what}: {str(it)[:20]!r} is not a talkgroup (a number, up to three + for priority)")
        if all(t != m.group(1) for t, _ in out):
            out.append((m.group(1), m.group(2)))
    return out


def svx_conf_text(n, c):
    """The whole file: what the page sets, and the paths the radio needs (no FIFO, status file or log file of its own:
    the app reads its lines and keeps its log in /mnt/app_logs). Without a protocol it is 3"""
    lines = ["# Written by the radio's web page (SVXConnect): edit it there, it is written whole at each Save"]
    if c["name"]:
        lines.append(f"name = {c['name']}")
    lines += [f"callsign = {c['callsign']}", f"email = {c['email']}", f"reflector = {c['reflector']}",
              f"port = {c['port']}", f"pki_dir = {svx_pki(n)}"]
    if c["protocol"] == 2:
        lines += ["protocol = 2", f"auth_key_file = {svx_pki(n, 'auth-key')}"]
    if c["location"]:
        lines.append(f"location = {c['location']}")
    lines += [f"switchable = {c['switchable']}", f"monitored = {c['monitored']}", f"default_tg = {c['default_tg']}",
              f"lock_on_start = {'on' if c['lock_on_start'] else 'off'}", f"linger_seconds = {c['linger_seconds']}",
              f"idle_seconds = {c['idle_seconds']}", f"tx_timeout_sec = {c['tx_timeout_sec']}",
              f"roger_beep = {'on' if c['roger_beep'] else 'off'}",
              "ctl_fifo =", "status_file =", "log_file =", "lock_file = /tmp/svxconnect.lock", "log_level = info"]
    return "\n".join(lines) + "\n"


def svx_auth_key(n):
    """(the reflector it is for, the auth key) of profile n, two empty ones without"""
    try:
        with open(svx_pki(n, "auth-key"), encoding="utf-8", errors="replace") as f:
            return tuple((f.read(1024).split("\n") + ["", ""])[:2])
    except OSError:
        return "", ""


def svx_secrets():
    """The private keys' lines and the auth keys of all profiles: hidden in whatever svxconnect says"""
    found = {svx_auth_key(n)[1] for n in range(1, SVX_PROFILES + 1)}
    for path in glob.glob(svx_path("pki", "**", "*.key"), recursive=True):
        try:
            with open(path, encoding="utf-8", errors="replace") as f:
                lines = f.read(16384).splitlines()
        except OSError:
            continue
        found.update(line.strip() for line in lines if len(line.strip()) >= 8 and "-----" not in line)
    return found


def svx_login_files(n):
    """The files profile n logs in with: the first one's lie in pki/ itself, where the others have their folders"""
    try:
        return [e.path for e in os.scandir(svx_pki(n)) if not e.is_dir()]
    except OSError:
        return []


def svx_forget(n, keep=None):
    """What profile n logs in with removed, but the file named keep, and no other profile's. First what its enrolment
    said: a key in that could not be told, and hidden, without the key's file"""
    for path in [svx_enroll_log_path(n), *svx_login_files(n)]:
        if os.path.basename(path) != keep and os.path.exists(path):
            os.remove(path)
    try:
        os.rmdir(svx_pki(n))
    except OSError:     # there is something left in it
        pass


def svx_enroll_running(n):
    """Profile n's svxconnect --enroll still running; when it has ended, its exit code kept"""
    e = svx_enrolls.setdefault(n, {"proc": None, "rc": None})
    if e["proc"] is not None and e["proc"].poll() is not None:
        e["rc"], e["proc"] = e["proc"].returncode, None
    return e["proc"] is not None


def svx_enroll_log(n, most=12):
    """The last lines of profile n's enrolment, the secrets hidden"""
    try:
        with open(svx_enroll_log_path(n), "rb") as f:
            f.seek(0, os.SEEK_END)
            f.seek(max(0, f.tell() - 6000))
            text = f.read().decode("utf-8", "replace")
    except OSError:
        return []
    hide = secret_hider()
    return [hide(line[:300]) for line in text.splitlines()[-most:] if line.strip()]


def svx_cert(n):
    """svxconnect --cert-status with profile n's saved settings: {"status", "usable", "request", "not_after",
    "renew_at", "days"}, or {"status": "unknown", "why": ...} when it cannot tell"""
    if not os.path.exists(svx_conf(n)):
        return {"status": "unknown", "why": "Save the settings first"}
    try:
        r = subprocess.run([settings.SVX_CMD, "--cert-status", "-c", svx_conf(n)], capture_output=True,
                           text=True, timeout=15, stdin=subprocess.DEVNULL)
    except FileNotFoundError:
        return {"status": "unknown", "why": "svxconnect is not on this radio: install the update"}
    except (OSError, subprocess.SubprocessError) as e:
        return {"status": "unknown", "why": hide_secrets(str(e))}
    out = {}
    for item in r.stdout.split():
        k, sep, v = item.partition("=")
        if sep:
            out[k] = v
    if "status" not in out:
        return {"status": "unknown", "why": "the callsign, e-mail and reflector are needed"}
    num = lambda k: int(out[k]) if out.get(k, "").lstrip("-").isdigit() else 0   # noqa: E731
    return {"status": out["status"].replace("_", " "), "usable": out.get("usable") == "1",
            "request": out.get("request") == "1", "not_after": num("not_after"), "renew_at": num("renew_at"),
            "days": num("days")}


def svx_state(n, result=None):
    """What the page shows of profile n, and the list of them. Of the auth key only whether this reflector's is set"""
    c = svx_read(n)
    host, key = svx_auth_key(n)
    running = svx_enroll_running(n)
    listed = [(i, svx_read(i)) for i in svx_profiles()]
    return {"profile": n, "conf": c, "saved": any(i == n for i, _ in listed), "most": SVX_PROFILES,
            "profiles": [{"n": i, "name": p["name"] or p["reflector"] or f"Reflector {i}", "protocol": p["protocol"]}
                         for i, p in listed],
            "auth_key": bool(key) and host.lower() == c["reflector"].lower(),
            "cert": svx_cert(n) if c["protocol"] == 3 else None,
            "enroll": {"running": running, "rc": None if running else svx_enrolls[n]["rc"], "log": svx_enroll_log(n)},
            "result": result}


def svx_text(value, limit, what):
    if value is None:
        return ""
    if not isinstance(value, str) or len(value) > limit or SVX_TEXT_BAD.search(value):
        raise ValueError(f"{what}: at most {limit} characters, on one line, without # ; quotes or backslashes")
    return value.strip()


def svx_int(value, lo, hi, what):
    try:
        v = int(value)
    except (TypeError, ValueError):
        raise ValueError(f"{what}: a whole number")
    if not lo <= v <= hi:
        raise ValueError(f"{what}: {lo} to {hi}")
    return v


def svx_settings(body, c):
    """The settings a request wants: what is not in it stays as in c"""
    protocol = svx_int(body.get("protocol", c["protocol"]), 2, 3, "Protocol")
    call = svx_text(body.get("callsign", c["callsign"]), 16, "Callsign").upper()
    if call and protocol == 3 and not SVX_CALL.fullmatch(call):
        raise ValueError("Callsign: letters and digits, as ON6URE (a -suffix may follow; no /P)")
    if call and protocol == 2 and not SVX_CALL_V2.fullmatch(call):
        raise ValueError("Callsign: as the reflector's sysop has it, letters, digits, - and /")
    email = svx_text(body.get("email", c["email"]), 100, "E-mail")
    if email and not SVX_EMAIL.fullmatch(email):
        raise ValueError("E-mail: an address the reflector's sysop can write to")
    host = svx_text(body.get("reflector", c["reflector"]), 253, "Reflector")
    if host and not SVX_HOST.fullmatch(host):
        raise ValueError("Reflector: a host name or address, as reflector.example.org")
    sw = svx_tg_list(body.get("switchable", c["switchable"]), "Switchable")
    mon = svx_tg_list(body.get("monitored", c["monitored"]), "Monitored")
    if len({t for t, _ in sw} | {t for t, _ in mon}) > SVX_TGS_MAX:
        raise ValueError(f"Talkgroups: {SVX_TGS_MAX} at most in the two lists together")
    if call and host and not sw and not mon:
        raise ValueError("Talkgroups: at least one, switchable or monitored")
    new = {"name": svx_text(body.get("name", c["name"]), 24, "Name"), "protocol": protocol,
           "callsign": call, "email": email, "reflector": host.rstrip("."),
           "port": svx_int(body.get("port", c["port"]), 1, 65535, "Port"),
           "switchable": ", ".join(t + p for t, p in sw), "monitored": ", ".join(t + p for t, p in mon),
           "default_tg": svx_int(body.get("default_tg", c["default_tg"]), 0, 4294967295, "Start on"),
           "lock_on_start": bool(body.get("lock_on_start", c["lock_on_start"])),
           "linger_seconds": svx_int(body.get("linger_seconds", c["linger_seconds"]), 10, 300, "Linger"),
           "idle_seconds": svx_int(body.get("idle_seconds", c["idle_seconds"]), 0, 3600, "Idle"),
           "tx_timeout_sec": svx_int(body.get("tx_timeout_sec", c["tx_timeout_sec"]), 30, 600, "TX time-out"),
           "roger_beep": bool(body.get("roger_beep", c["roger_beep"])),
           "location": svx_text(body.get("location", c["location"]), 60, "Location")}
    if new["default_tg"] and all(t != str(new["default_tg"]) for t, _ in sw):
        raise ValueError("Start on: one of the switchable talkgroups, or 0 for the first of them")
    return new


def svx_typed_key(body, c):
    """The auth key typed on the page for the settings c, "" when none was. What is wrong with it is said without it"""
    key = body.get("auth_key", "")
    if not isinstance(key, str) or any(ord(ch) < 32 or ord(ch) == 127 for ch in key) or \
            len(key.encode("utf-8", "replace")) > SVX_AUTH_KEY_MAX:
        raise ValueError(f"Auth key: up to {SVX_AUTH_KEY_MAX} characters, on one line")
    if key and c["protocol"] != 2:
        raise ValueError("Auth key: for a reflector of protocol V2")
    if key and not c["reflector"]:
        raise ValueError("Auth key: it is kept for one reflector, type that first")
    return key


def svx_write_conf(n, c):
    os.makedirs(settings.SVX_DIR, exist_ok=True)
    path = svx_conf(n)
    tmp = path + ".tmp"
    with os.fdopen(os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o644), "w", encoding="utf-8") as f:
        f.write(svx_conf_text(n, c))
    os.replace(tmp, path)


def svx_write_auth_key(n, host, key):
    """"" takes the one there is away"""
    if key:
        os.makedirs(svx_pki(n), mode=0o700, exist_ok=True)
        replace_file(svx_pki(n, "auth-key"), lambda f: f.write(f"{host}\n{key}\n"), mode=0o600, encoding="utf-8")
    elif os.path.exists(svx_pki(n, "auth-key")):
        os.remove(svx_pki(n, "auth-key"))


def svx_new():
    """The number of a new profile: a free one, and rather one without anything left of a profile that was there"""
    free = [n for n in range(1, SVX_PROFILES + 1) if not os.path.exists(svx_conf(n))]
    if not free:
        raise ValueError(f"{SVX_PROFILES} reflectors at most: remove one first")
    return min(free, key=lambda n: (bool(svx_login_files(n)), n))


@app.route('/svxconnect')
def svx_page():
    return bottle.template('svxconnect')


@app.get('/api/svxconnect')
def get_svx():
    """One profile, ?profile=<its number>: without it the first there is, 0 an empty one to fill in"""
    with svx_lock:
        try:
            return svx_state(svx_which(bottle.request.query.get("profile")))
        except ValueError as e:
            return api_error(404, str(e))


@app.post('/api/svxconnect')
def set_svx():
    """{"profile": its number, or 0 to add one (without it the first there is), the settings}: the file is written
    whole, what is not sent stays. "auth_key": a new one, for protocol 2; an empty one keeps the one set, unless the
    reflector is another one now. {"profile", "clear_auth_key": true} and {"profile", "remove": true}, the profile
    with its key and certificate, do that alone. Not while its enrolment runs: it reads them"""
    try:
        body = bottle.request.json
    except ValueError:
        body = None
    if not isinstance(body, dict):
        return api_error(400, "Send the settings as JSON")
    try:
        with svx_lock:
            n = svx_which(body.get("profile"))
            if svx_enroll_running(n):
                raise ValueError("A certificate request is running: Stop it first")
            if body.get("remove") is True:
                svx_forget(n)
                if os.path.exists(svx_conf(n)):
                    os.remove(svx_conf(n))
                svx_enrolls.pop(n)
                return svx_state(svx_which(None), "Removed, with its key")
            if body.get("clear_auth_key") is True:
                svx_write_auth_key(n, "", "")
                return svx_state(n, "Auth key cleared")
            new = svx_settings(body, svx_read(n))
            key = svx_typed_key(body, new)
            if not n:
                n = svx_new()
                svx_forget(n)
            was = svx_auth_key(n)[0]
            svx_write_conf(n, new)
            if key or was.lower() != new["reflector"].lower():
                svx_write_auth_key(n, new["reflector"], key)
            if new["protocol"] == 2 and not svx_auth_key(n)[1]:
                return svx_state(n, "Saved. It needs this reflector's auth key too" + (f": the one of {was} is removed"
                                                                                       if was else ""))
            return svx_state(n, "Saved. On the radio: APP > SVXConnect, " +
                             ("Connect" if len(svx_profiles()) == 1 else "Profile, Connect"))
    except ValueError as e:
        return api_error(400, str(e))
    except OSError as e:
        return api_error(500, f"Can't save: {e}")


@app.post('/api/svxconnect/enroll')
def svx_enroll_cmd():
    """{"profile": its number (without it the first there is), "action"}. "start": svxconnect --enroll in the
    background (a request to the sysop, or the check of the certificate there is). "stop": it ends; the key and the
    request stay, a new start carries on. "remove": the key, the request and the certificate gone (a new callsign,
    another reflector), not the auth key"""
    try:
        body = bottle.request.json
    except ValueError:
        body = None
    action = body.get("action") if isinstance(body, dict) else None
    if action not in ("start", "stop", "remove"):
        return api_error(400, "action: start, stop or remove")
    with svx_lock:
        try:
            n = svx_which(body.get("profile"))
        except ValueError as e:
            return api_error(404, str(e))
        running = svx_enroll_running(n)
        if action == "start":
            if running:
                return api_error(409, "A request is running already")
            c = svx_read(n)
            if not (os.path.exists(svx_conf(n)) and c["callsign"] and c["reflector"] and
                    (c["email"] or c["protocol"] == 2)):
                return api_error(400, "Save the callsign, the e-mail and the reflector first")
            if c["protocol"] == 2:
                return api_error(400, "A reflector of protocol V2 takes an auth key, not a certificate")
            try:
                os.makedirs(os.path.dirname(settings.SVX_ENROLL_LOG), exist_ok=True)
                with open(svx_enroll_log_path(n), "w") as log:
                    svx_enrolls[n] = {"rc": None, "proc": subprocess.Popen(
                        [settings.SVX_CMD, "--enroll", "-c", svx_conf(n)], stdin=subprocess.DEVNULL,
                        stdout=log, stderr=log, start_new_session=True, close_fds=True)}
            except OSError as e:
                return api_error(500, hide_secrets(f"svxconnect did not start: {e}"))
            return svx_state(n, "Request started")
        if action == "stop":
            p = svx_enrolls[n]["proc"]
            if running:
                try:
                    os.killpg(p.pid, signal.SIGTERM)
                    p.wait(10)
                except (OSError, subprocess.TimeoutExpired):
                    try:
                        os.killpg(p.pid, signal.SIGKILL)
                    except OSError:
                        pass
                svx_enroll_running(n)
            return svx_state(n, "Stopped: the key and the request are kept")
        if running:
            return api_error(409, "A request is running: Stop it first")
        try:
            svx_forget(n, keep="auth-key")
        except OSError as e:
            return api_error(500, f"Can't remove: {e}")
        return svx_state(n, "Key, request and certificate removed")


# DMR routes: the DMR app (APP > DMR, src/dialog_dmr.c) and its helper x6100-dmr (rootfs/usr/sbin), which logs in to
# the network's master set here as a hotspot that only listens, and only while the app listens to a talkgroup. In
# DMR_DIR: dmr.conf, the settings this page writes (the network, the master, the DMR ID, the talkgroups), and password,
# the hotspot password: given to the helper on its stdin (set-password), which writes it for root alone; never handed
# back (the page says Set or Not set), not in a backup (backup_files) and not on the Files page
# (config_pages.secret_places), hidden in whatever a helper says. The master gets SHA-256 of it with its salt, never
# the password. BrandMeister's masters are refused here and in the helper: BrandMeister keeps its hotspot protocol for
# hotspots with a radio module (the manual, DMR).

DMR_NETWORKS = ("freedmr", "other")
DMR_TGS_MAX = 32                # the app's table holds as many
DMR_ID = re.compile(r"[1-9][0-9]{6}")
DMR_SSID = re.compile(r"0[1-9]|[1-9][0-9]")
DMR_REFUSED = ("brandmeister.network",)
DMR_NAME_BAD = re.compile(r"[|\x00-\x1f\x7f]")
dmr_lock = threading.Lock()


def dmr_path(name):
    return os.path.join(settings.DMR_DIR, name)


def dmr_read():
    """dmr.conf as the helper reads it: the defaults for what is missing"""
    c = {"NETWORK": "freedmr", "HOST": "", "PORT": "62031", "DMR_ID": "", "SSID": "01", "OPTIONS": "",
         "TALKGROUPS": ""}
    try:
        with open(dmr_path("dmr.conf"), encoding="utf-8", errors="replace") as f:
            for line in f:
                k, sep, v = line.rstrip("\r\n").partition("=")
                if sep and k.strip() in c:
                    c[k.strip()] = v.strip()
    except OSError:
        pass
    return c


def dmr_password():
    try:
        with open(dmr_path("password"), encoding="utf-8", errors="replace") as f:
            return f.read().rstrip("\r\n")
    except OSError:
        return ""


def dmr_secrets():
    """The hotspot password"""
    return {dmr_password()}


def dmr_talkgroups(text):
    """"91 World|2062 Belgium" as [{"tg": 91, "name": "World"}]"""
    out = []
    for item in text.split("|"):
        m = re.match(r"\s*([0-9]{1,8})\s*(.*)$", item)
        if m and 0 < int(m.group(1)) <= 16777215:
            out.append({"tg": int(m.group(1)), "name": m.group(2).strip()})
    return out


def dmr_on_air():
    """The helper's state while the app listens (its file is fresh: it writes it at least every 10 s), else None"""
    try:
        if time.time() - os.path.getmtime(settings.DMR_STATUS) > 60:
            return None
        with open(settings.DMR_STATUS, encoding="utf-8") as f:
            st = json.load(f)
    except (OSError, ValueError):
        return None
    return json.loads(hide_secrets(json.dumps(st))) if isinstance(st, dict) else None


def dmr_state(result=None):
    c = dmr_read()
    call = max(read_callsign().upper().split("/"), key=len)     # ON6URE of ON6URE/P, as the helper sends it
    return {"network": c["NETWORK"] if c["NETWORK"] in DMR_NETWORKS else "other", "host": c["HOST"],
            "port": int(c["PORT"]) if c["PORT"].isdigit() else 62031, "dmr_id": c["DMR_ID"], "ssid": c["SSID"],
            "options": c["OPTIONS"], "talkgroups": dmr_talkgroups(c["TALKGROUPS"]),
            "password_set": bool(dmr_password()), "radio_callsign": call,
            "hotspot": c["DMR_ID"] + c["SSID"] if c["DMR_ID"] else "", "on_air": dmr_on_air(), "result": result}


def dmr_run(args, stdin=None, timeout=40):
    """The helper with this page's folder; (exit code, its last line), the secrets hidden"""
    env = dict(os.environ, X6100_DMR_DIR=settings.DMR_DIR)
    try:
        r = subprocess.run([settings.DMR_CMD, *args], input=stdin, capture_output=True, text=True, timeout=timeout,
                           env=env)
    except subprocess.TimeoutExpired:
        return 1, f"error no answer in {timeout} s: check the radio's network"
    except (OSError, subprocess.SubprocessError) as e:
        return 1, f"error {e}"
    lines = (r.stdout.strip() or r.stderr.strip()).splitlines()
    return r.returncode, hide_secrets(lines[-1] if lines else f"error exit code {r.returncode}", stdin)


@app.route('/dmr')
def dmr_page():
    return bottle.template('dmr')


@app.get('/api/dmr')
def get_dmr():
    return dmr_state()


@app.post('/api/dmr')
def set_dmr():
    """{"network", "host", "port", "dmr_id", "ssid", "options", "talkgroups": [{"tg", "name"}], "password"}: what is
    not sent stays, an empty password keeps the one set. {"clear_password": true} takes the password away"""
    try:
        body = bottle.request.json
    except ValueError:
        body = None
    if not isinstance(body, dict):
        return api_error(400, "Send the settings as JSON")
    try:
        with dmr_lock:
            c = dmr_read()
            new = dict(c)
            if "network" in body:
                if body["network"] not in DMR_NETWORKS:
                    raise ValueError("Network: FreeDMR or Other")
                new["NETWORK"] = body["network"]
            if "host" in body:
                host = svx_text(body["host"], 253, "Server").rstrip(".").lower()
                if host and not SVX_HOST.fullmatch(host):
                    raise ValueError("Server: a host name or address, as the network lists its servers")
                if any(host == h or host.endswith("." + h) for h in DMR_REFUSED):
                    raise ValueError("Server: BrandMeister keeps its hotspot protocol for hotspots with a radio "
                                     "module, which this listener is not (see the manual, DMR)")
                new["HOST"] = host
            if "port" in body:
                new["PORT"] = str(svx_int(body["port"], 1, 65535, "Port"))
            if "dmr_id" in body:
                dmr_id = body["dmr_id"].strip() if isinstance(body["dmr_id"], str) else None
                if dmr_id is None or dmr_id and not DMR_ID.fullmatch(dmr_id):
                    raise ValueError("DMR ID: your own, the 7 digits radioid.net gave your callsign")
                new["DMR_ID"] = dmr_id
            if "ssid" in body:
                ssid = body["ssid"].strip() if isinstance(body["ssid"], str) else None
                if ssid is None or not DMR_SSID.fullmatch(ssid):
                    raise ValueError("Hotspot digits: two, 01 to 99")
                new["SSID"] = ssid
            if "options" in body:
                opts = body["options"] if isinstance(body["options"], str) else None
                if opts is None or len(opts) > 255 or not all(" " <= ch <= "~" for ch in opts):
                    raise ValueError("Options: up to 255 plain characters (letters, digits, = ; and the like)")
                new["OPTIONS"] = opts.strip()
            if "talkgroups" in body:
                tgs = body["talkgroups"]
                if not isinstance(tgs, list) or len(tgs) > DMR_TGS_MAX:
                    raise ValueError(f"Talkgroups: a list of {DMR_TGS_MAX} at most")
                items, seen = [], set()
                for t in tgs:
                    tg = t.get("tg") if isinstance(t, dict) else None
                    name = t.get("name", "") if isinstance(t, dict) else None
                    if isinstance(tg, str) and tg.strip().isdigit():
                        tg = int(tg)
                    if not isinstance(tg, int) or isinstance(tg, bool) or not 0 < tg <= 16777215:
                        raise ValueError("Talkgroups: a number from 1 to 16777215 on each line, then its name")
                    if not isinstance(name, str) or len(name) > 30 or DMR_NAME_BAD.search(name):
                        raise ValueError(f"TG {tg}: a name of at most 30 characters, without |")
                    if tg not in seen:
                        seen.add(tg)
                        items.append(f"{tg} {' '.join(name.split())}".strip())
                new["TALKGROUPS"] = "|".join(items)
            password = body.get("password", "")
            if not isinstance(password, str) or len(password) > 64 or \
                    any(ord(ch) < 32 or ord(ch) == 127 for ch in password):
                raise ValueError("Hotspot password: up to 64 characters, on one line")
            clear = body.get("clear_password") is True
            if password and clear:
                raise ValueError("A new password or Clear, not both")
            if new != c:
                os.makedirs(settings.DMR_DIR, exist_ok=True)
                replace_file(dmr_path("dmr.conf"), lambda f: f.write("".join(f"{k}={v}\n" for k, v in new.items())))
            if password:
                rc, line = dmr_run(["set-password"], password + "\n")
                if rc:
                    return api_error(500, "DMR: " + (line[6:] if line.startswith("error ") else line))
            if clear:
                rc, line = dmr_run(["clear-password"])
                if rc:
                    return api_error(500, "DMR: " + (line[6:] if line.startswith("error ") else line))
    except ValueError as e:
        return api_error(400, str(e))
    except OSError as e:
        return api_error(500, f"Can't save: {e}")
    return dmr_state("Saved. On the radio: APP > DMR, choose a talkgroup")


@app.post('/api/dmr/test')
def test_dmr():
    """x6100-dmr test with what is saved: it logs in to the master as the hotspot and out again. Its line"""
    if not dmr_lock.acquire(blocking=False):
        return api_error(409, "A test is running")
    try:
        rc, line = dmr_run(["test"], timeout=70)    # a master that answers slowly: four steps of up to 16 s
    finally:
        dmr_lock.release()
    ok = rc == 0 and line.startswith("ok ")
    return {"ok": ok, "msg": line[3:] if ok else line[6:] if line.startswith("error ") else line}


# The DMR listening log: every call the app heard of half a second or more, which x6100-dmr adds to DMR_DIR/heard.tsv
# (and heard.tsv.1, the file before it): the start, the DMR ID, the name radioid.net had, the talkgroup, the seconds,
# the network, group|private. The page lists the newest, searched by callsign or name, talkgroup and day; the same
# search downloads as ADIF and as CSV. The ADIF's records are listening reports, not QSOs: SWL Y, MODE DIGITALVOICE
# with SUBMODE DMR, PROP_MODE INTERNET, no band and no frequency (nothing was on the air), in the form of the radio's
# other logs (adif_header, lengths in bytes). After the CX8ANM edition's listening log (condoruy/OpenX6X00-CX8ANM
# 7841ea61).

DMR_LOG_SHOWN = 500             # rows the page shows; the downloads have them all
DMR_DAY = re.compile(r"\d{4}-\d{2}-\d{2}")
DMR_CALL = re.compile(r"(?=[A-Z0-9/]*[A-Z])(?=[A-Z0-9/]*[0-9])[A-Z0-9/]{3,15}")


def dmr_names():
    """names.json's name for each DMR ID heard ({ID: [name, when asked]}, or the name alone from before)"""
    try:
        with open(dmr_path("names.json"), encoding="utf-8") as f:
            db = json.load(f)
    except (OSError, ValueError):
        return {}
    out = {}
    for k, v in db.items() if isinstance(db, dict) else ():
        name = v[0] if isinstance(v, list) and v else v
        if isinstance(name, str) and name:
            out[k] = name
    return out


def dmr_log(q="", tg="", day_from="", day_to="", limit=None):
    """The calls heard, the newest first. q: part of a callsign or a name, or a DMR ID; tg: a talkgroup's number;
    day_from, day_to: YYYY-MM-DD, the radio's local days. A line that is not a call's is left out"""
    lines = []
    for name in ("heard.tsv.1", "heard.tsv"):
        try:
            with open(dmr_path(name), encoding="utf-8", errors="replace") as f:
                lines += f.read().splitlines()
        except OSError:
            pass
    names = None
    q = q.strip().upper()
    tg = tg.strip()
    out = []
    for line in reversed(lines):
        p = line.split("\t")
        if len(p) < 5 or not p[1].isdigit():
            continue
        try:
            start, dst, secs = int(p[0]), int(p[3]), int(p[4])
        except ValueError:
            continue
        who = p[2]
        if not who:             # heard before radioid.net answered: the name it has by now
            if names is None:
                names = dmr_names()
            who = names.get(p[1], "")
        call, _, name = who.partition(" ")
        if not DMR_CALL.fullmatch(call.upper()):    # radioid.net has no callsign for the ID: the name alone
            call, name = "", who
        local = time.localtime(start)
        day = time.strftime("%Y-%m-%d", local)
        if tg and str(dst) != tg:
            continue
        if (day_from and day < day_from) or (day_to and day > day_to):
            continue
        if q and q not in who.upper() and q != p[1]:
            continue
        out.append({"start": start, "local": time.strftime("%Y-%m-%d %H:%M:%S", local), "id": int(p[1]),
                    "call": call.upper(), "name": name.strip(), "tg": dst, "secs": secs,
                    "network": p[5] if len(p) > 5 else "", "private": len(p) > 6 and p[6] == "private"})
        if limit and len(out) >= limit:
            break
    return out


def dmr_log_search():
    """The search of a request: q, tg, from, to. ValueError says which one is not what it should be"""
    g = bottle.request.query
    q, tg = g.getunicode("q", "") or "", g.getunicode("tg", "") or ""
    days = [g.getunicode(k, "") or "" for k in ("from", "to")]
    if len(q) > 40:
        raise ValueError("Search: up to 40 characters")
    if tg.strip() and not re.fullmatch(r"\d{1,8}", tg.strip()):
        raise ValueError("TG: a talkgroup's number")
    if any(d and not DMR_DAY.fullmatch(d) for d in days):
        raise ValueError("From, To: a day as 2026-11-21")
    return {"q": q, "tg": tg, "day_from": days[0], "day_to": days[1]}


@app.get('/api/dmr/log')
def get_dmr_log():
    try:
        rows = dmr_log(limit=DMR_LOG_SHOWN + 1, **dmr_log_search())
    except ValueError as e:
        return api_error(400, str(e))
    return {"rows": rows[:DMR_LOG_SHOWN], "more": len(rows) > DMR_LOG_SHOWN}


def dmr_adif_record(r, station):
    """A call heard as an ADIF listening report"""
    def field(name, value):
        v = str(value).encode()
        return b"<%s:%d>%s " % (name.encode(), len(v), v) if v else b""

    on, off = time.gmtime(r["start"]), time.gmtime(r["start"] + r["secs"])
    where = "private call" if r["private"] else "TG %d" % r["tg"]
    comment = "Heard on DMR over the internet: %s%s, %d s, DMR ID %d" % (
        where, ", " + r["network"] if r["network"] else "", r["secs"], r["id"])
    return (field("CALL", r["call"]) + field("QSO_DATE", time.strftime("%Y%m%d", on))
            + field("TIME_ON", time.strftime("%H%M%S", on)) + field("QSO_DATE_OFF", time.strftime("%Y%m%d", off))
            + field("TIME_OFF", time.strftime("%H%M%S", off)) + field("MODE", "DIGITALVOICE")
            + field("SUBMODE", "DMR") + field("SWL", "Y") + field("PROP_MODE", "INTERNET")
            + field("NAME", r["name"]) + field("COMMENT", comment) + field("STATION_CALLSIGN", station)
            + b"<eor>\n")


def dmr_log_file(ext):
    return f'attachment; filename="x6100-dmr-heard-{time.strftime("%Y%m%d-%H%M")}.{ext}"'


@app.get('/api/dmr/log.adi')
def get_dmr_log_adif():
    """The search as ADIF, the oldest first. A call of an ID without a callsign is no report: left out"""
    try:
        rows = dmr_log(**dmr_log_search())
    except ValueError as e:
        return api_error(400, str(e))
    station = read_callsign().strip().upper()
    body = adif_header("OpenX6X00 DMR listening log: stations heard over the internet (SWL reports, not QSOs)")
    body += b"".join(dmr_adif_record(r, station) for r in reversed(rows) if r["call"])
    bottle.response.content_type = "text/plain; charset=utf-8"
    bottle.response.set_header("Content-Disposition", dmr_log_file("adi"))
    return body


def dmr_csv_text(text):
    """A name from elsewhere in a CSV cell: a spreadsheet takes a cell that starts with = + - or @ for a formula"""
    return "'" + text if text[:1] in ("=", "+", "-", "@") else text


@app.get('/api/dmr/log.csv')
def get_dmr_log_csv():
    """The search as CSV, the newest first, the calls without a callsign too. Times in UTC, as the ADIF's"""
    try:
        rows = dmr_log(**dmr_log_search())
    except ValueError as e:
        return api_error(400, str(e))
    out = io.StringIO()
    w = csv.writer(out)
    w.writerow(["UTC", "CALL", "NAME", "DMR_ID", "TALKGROUP", "PRIVATE", "SECONDS", "NETWORK"])
    for r in rows:
        w.writerow([time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime(r["start"])), r["call"],
                    dmr_csv_text(r["name"]), r["id"], r["tg"], "Y" if r["private"] else "", r["secs"],
                    dmr_csv_text(r["network"])])
    bottle.response.content_type = "text/csv; charset=utf-8"
    bottle.response.set_header("Content-Disposition", dmr_log_file("csv"))
    return out.getvalue()


# The DMR page's Map: the stations the radio heard in the last 24 hours, each in the country of its callsign, and the
# one talking now in the city of its radioid.net record, as APP > DMR > Map shows them (the helper's header). While
# the page's map is open it touches DMR_MAP_WANT, and a helper that listens writes DMR_MAP every 2 s (and looks up
# the talker's city); with no helper listening, its "map" gives the stations kept, asked for at most every 20 s.

DMR_MAP_FRESH = 10              # s: DMR_MAP older than this is not written now
DMR_MAP_KEPT = 20               # s: the stations kept, asked of the helper again after this
dmr_map_kept = {"at": 0.0, "map": None}
dmr_map_lock = threading.Lock()
DMR_MAP_EMPTY = {"t": 0, "hours": 24, "stations": [], "talker": None}


@app.get('/api/dmr/map')
def get_dmr_map():
    try:
        with open(settings.DMR_MAP_WANT, "a"):
            os.utime(settings.DMR_MAP_WANT, None)
    except OSError:
        pass
    try:
        if time.time() - os.path.getmtime(settings.DMR_MAP) < DMR_MAP_FRESH:
            with open(settings.DMR_MAP, encoding="utf-8") as f:
                d = json.load(f)
            if isinstance(d, dict):
                return dict(d, live=True)
    except (OSError, ValueError):
        pass
    with dmr_map_lock:
        if time.monotonic() - dmr_map_kept["at"] >= DMR_MAP_KEPT or dmr_map_kept["map"] is None:
            rc, line = dmr_run(["map"], timeout=20)
            try:
                d = json.loads(line) if rc == 0 else None
            except ValueError:
                d = None
            dmr_map_kept.update(at=time.monotonic(), map=d if isinstance(d, dict) else DMR_MAP_EMPTY)
        return dict(dmr_map_kept["map"], talker=None, live=False)


# The Bands, Digital modes, Time and Files pages, static files: config_pages.py adds their routes to app
from . import config_pages   # noqa: E402,F401  (last: it imports app and api_error from here)
# The Field Operations app (fieldops.py, from OlivLoze's fork): the places around the phone, the map tiles
from . import fieldops   # noqa: E402,F401
