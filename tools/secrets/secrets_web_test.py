#!/usr/bin/env python3
"""The web configurator never sends a stored secret to the browser, on a PC: the web server's own code through
bottle's WSGI app, every path of the radio it uses moved into a new temporary folder first. See the Makefile:

    BOTTLE=<a directory with bottle.py> python3 -I -B tools/secrets/secrets_web_test.py [-v]

The secrets stored: the Wavelog key and the live link's token (the path Wavelog's page tunes the radio by, #245),
three QRZ Logbook keys, the HOTA and WWFF keys, the Winlink page's password and
one typed in Pat's own Settings, two WiFi passwords, the Zello account (its user name, password, Issuer and the
developer key's Private Key), SVXConnect's private keys and a reflector's auth key (#773), the DMR hotspot password, the SvxLink repeater's password and
private key. On the DATA partition the files
that hold them: field/*.conf, zello/account.conf and zello/private_key.pem, svxconnect/pki/ (the key, the request, the
certificate, and the other reflectors' in their folders there), dmr/password, repeater/ (repeater.conf, pki/),
backups/ (backup.tgz, bluetooth.tgz), an uploaded backup waiting in backup_work, the WiFi networks a restore replaced
in backup_before_restore/wifi, and a second name for the Wavelog key's file (a hard link here; on the radio's FAT,
WAVELOG.CONF or the short name WAVELO~1.CON).

1. Every page and every GET answer (each route of the app, with its parameters filled in), none holding a secret.
   A GET route the test does not know fails it: add it to ROUTES.
2. The Files page, followed link by link from /files/: no secret in any page or file, the files that hold them
   listed without a link and refused when asked for by name, the others still downloaded.
3. The answers after a Save with the secret fields empty, and Clear (Wavelog, QRZ, HOTA, WWFF, Winlink, Zello, DMR);
   Zello's files written for root alone. SVXConnect's settings checked as svxconnect reads them; its reflectors side
   by side: none of them touches another one's settings, auth key or certificate. The DMR hotspot
   password handed to its helper on stdin, never on its command line; a BrandMeister server refused.
4. The answers that pass on what a helper or a server said, with stand-in helpers that say the secrets: Wavelog's
   Test, Load and Sync (with the stored key, and with one typed and not saved), the reference list update, Winlink's
   errors, its status and its logs download, Zello's Test, SVXConnect's certificate request and its log, DMR's
   Test and its "On the air".
5. The Backup download, which is the owner's own file: without its WiFi part no secret; with it the WiFi passwords,
   as before (said, not changed).
6. WireGuard's private and preshared keys on the system partition, the interface switch and the boot path with
   synthetic keys and stand-ins for ip and wg (make wireguard).

WEBSERVER=<a webserver/src> tests another web server (make v0310: v0.3.10's, which has to fail).
"""
import base64
import gzip
import http.server
import inspect
import io
import json
import os
import re
import secrets
import shutil
import sqlite3
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import types
import unittest
import urllib.parse
import zipfile
from unittest import mock
from wsgiref.util import setup_testing_defaults

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.join(HERE, "..", "..")
sys.path[:0] = [p for p in (os.environ.get("BOTTLE"),) if p] + \
    [os.environ.get("WEBSERVER") or os.path.join(TOP, "webserver", "src")]
sys.dont_write_bytecode = True
try:
    import cgi  # noqa: F401
except ImportError:     # gone in Python 3.13; bottle 0.12, the radio's, imports it, for forms only
    cgi = types.ModuleType("cgi")

    class FieldStorage:
        def __init__(self, **kw):
            raise NotImplementedError("no cgi module on this Python")
    cgi.FieldStorage = FieldStorage
    sys.modules["cgi"] = cgi
try:
    import bottle  # noqa: F401
except ImportError:
    sys.exit("bottle not found: give BOTTLE=<a folder with bottle.py>, to make or in the environment")
from x6100_webserver import apps, config_pages, settings  # noqa: E402

EQSL_PW = secrets.token_hex(16)
GMA_PW = secrets.token_hex(16)
WAVELOG_KEY = "wl4f1c2e9a7b3d5"
QRZ_KEYS = ("QRZ1-AAAA-1111-AAAA", "QRZ2-BBBB-2222-BBBB", "QRZ3-CCCC-3333-CCCC")
HOTA_KEY = "hota-5e1f-44aa-9c0d"
WWFF_KEY = "wwff-7a2b-11cc-8e4f"
WINLINK_PW = "Wl1nk-page-pw"
PAT_PW = "Pat-own-settings-pw"
WIFI_PSKS = ("home-wifi-psk-1234", "club-wifi-psk-5678")
BT_KEY = "B1E2C3D4E5F60718293A4B5C6D7E8F90"      # a Bluetooth link key in bluetooth.tgz
TYPED_KEY = "wlTYPEDnotsaved1"                   # typed on the Wavelog page, not saved
CAT_TOKEN = "cAtT0ken-live-link-245x"            # in the cat_url the radio gives Wavelog (wavelog_live.py)
ZELLO_USER = "zellofan42"                        # the Zello page shows its first two characters only
ZELLO_PW = "Zello-acct-pw-77"
ZELLO_ISSUER = "WyJNVFl4TWpNME5UWTNPRGt3IiwiZGV2In0="
ZELLO_KEY_LINES = ("MIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQC7", "ZeLLoPrIvAtEkEyLiNeTwOaaaabbbbccccddddeeeeffff0000")
ZELLO_PEM = "-----BEGIN PRIVATE KEY-----\n" + "\n".join(ZELLO_KEY_LINES) + "\n-----END PRIVATE KEY-----\n"
SVX_KEY_LINES = ("MIIEowIBAAKCAQEAsvxSVXconnectKEYline1aaaabbbbccccdddd", "SvXcOnNeCtPrIvAtEkEyLiNeTwOeeeeffff00001111")
SVX_KEY = "-----BEGIN RSA PRIVATE KEY-----\n" + "\n".join(SVX_KEY_LINES) + "\n-----END RSA PRIVATE KEY-----\n"
SVX_KEY3_LINE = "MIIEvQIBADANBgkqhkiG9w0svxThirdReflectorKeyLine1aaaabbbb773"     # the third reflector's certificate
SVX_AUTH_KEY = "Refl-two auth key #773"          # the second one's, of protocol V2
SVX_TYPED_KEYS = ("typed auth key; \"773-a\"", "typed-auth-key-773-b", "zażółć-773-c")
DMR_PW = "dmr-Hotspot-pw-42"
SDR_PW = "Receiver-test-password"
ECHO_PW = "EchoLink-test-password"
NODE_PW = "Repeater-refl-pw-193"                 # the SvxLink repeater's (src/node_conf.h)
NODE_KEY_LINE = "MIIEvQIBADANBgkqhkiG9w0svxNodeKeyLine1aaaabbbbccccddddeeeeffff193"
WG_PRIVATE, WG_PUBLIC, WG_PSK = (base64.b64encode(bytes([n]) * 32).decode() for n in (1, 2, 3))
WG_CONFIG = (f"[Interface]\nPrivateKey = {WG_PRIVATE}\nAddress = 10.77.0.2/32\n"
             f"[Peer]\nPublicKey = {WG_PUBLIC}\nPresharedKey = {WG_PSK}\n"
             "Endpoint = vpn.example.org:51820\nAllowedIPs = 10.77.0.0/24\nPersistentKeepalive = 25\n")
SECRETS = (SDR_PW, NODE_PW, NODE_KEY_LINE, EQSL_PW, GMA_PW, WAVELOG_KEY, *QRZ_KEYS, HOTA_KEY, WWFF_KEY, WINLINK_PW, PAT_PW, *WIFI_PSKS, BT_KEY, TYPED_KEY, CAT_TOKEN,
           ZELLO_USER, ZELLO_PW, ZELLO_ISSUER, *ZELLO_KEY_LINES, *SVX_KEY_LINES, SVX_KEY3_LINE, SVX_AUTH_KEY, *SVX_TYPED_KEYS,
           DMR_PW, ECHO_PW, WG_PRIVATE, WG_PSK)
HOST = "192.168.1.10"     # an address: one of the radio's own names, by which every page and answer is given
# Field Ops (fieldops.py, #506): a place of our own with its photo, and a map tile, synthetic
FIELD_PLACE = "XOTA-PZZ00001"
FIELD_TILE = "/fieldops/tiles/13/4189/2776.jpg"
JPEG = b"\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00" + bytes(32) + b"\xff\xd9"
# x6100-maps stood in for: each call with its X6100_FIELD_DIR in maps.calls beside it, a radio's answers with one zone
MAPS_ZONE = {"id": "zz-test", "name": "Test zone", "lat": 50.1, "lon": 4.1, "km": 10, "detail": "light",
             "date": "2026-12-01", "tiles": 1, "mb": 0, "state": "partial", "source": "EOX"}
MAPS_SRC = {"source": {"id": "EOX", "name": "EOX Sentinel-2", "credit": "test credit"}, "light_only": True,
            "detail": "light", "free_mb": 1000}
MAPS_ROW = {"km": 10, "tiles": 40, "missing": 39, "dl_mb": 1, "sd_mb": 1, "min": 1, "places": 3}
MAPS_STUB = ('echo "$* $X6100_FIELD_DIR" >> "$(dirname "$0")/maps.calls"\ncase "$1" in\n'
             f"zones) echo 'ok {json.dumps([MAPS_ZONE])}';;\n"
             f"plan) echo 'src {json.dumps(MAPS_SRC)}'; echo 'row {json.dumps(MAPS_ROW)}';;\n"
             '*) echo "error not stood in for: $1";;\nesac\n')

# The GET routes with parameters, filled in; None: asked for elsewhere (the Files page, the Backup download)
ROUTES = {
    "/<view:re:bands|digital_modes|markers|time>": ["/bands", "/digital_modes", "/markers", "/time"],
    "/<view:re:bands|digital_modes|time>": ["/bands", "/digital_modes", "/time"],
    "/static/<filepath:path>": ["/static/css/base.css"],
    "/files/": None, "/files/<filepath:path>": None, "/files/<filepath:path>/": None,
    "/field/logs/<name>": ["/field/logs/2026-11-13-ONFF-0001.adi"],
    "/textlog/<name>": ["/textlog/2026-11-13.txt"],
    "/api/network/<kind:re:wifi|hotspot>": ["/api/network/wifi", "/api/network/hotspot"],
    "/api/macros/<mode>": ["/api/macros/psk", "/api/macros/olivia", "/api/macros/jtty", "/api/macros/rtty"],
    "/gallery/file/<kind>/<name>": ["/gallery/file/shots/shot.png"],
    "/gallery/thumb/<kind>/<name>": ["/gallery/thumb/shots/shot.png"],
    "/api/backup/download": None,
    "/cat/<token>/<freq>/<mode>": [f"/cat/{CAT_TOKEN}/7074000/usb", "/cat/x/7074000/usb"],
    "/fieldops/tiles/<z:int>/<x:int>/<y:int>.jpg": [FIELD_TILE, "/fieldops/tiles/13/4189/2777.jpg"],
    "/fieldops/photo/<ref>.jpg": [f"/fieldops/photo/{FIELD_PLACE}.jpg", "/fieldops/photo/XOTA-PZZ00009.jpg"],
}
KEEP = {"PACKAGE_DIR", "STATIC_PATH", "TOP"}     # paths of the web server's own files, not the radio's


class DbPlugin:
    """params.db for the routes that take dbcon (bottle-sqlite in __main__)"""
    name, api = "test_db", 2

    def __init__(self):
        self.path = None

    def apply(self, callback, route):
        try:
            takes = "dbcon" in inspect.signature(route.callback).parameters
        except (TypeError, ValueError):
            takes = False
        if not takes:
            return callback

        def wrapper(*a, **kw):
            con = sqlite3.connect(self.path)
            try:
                out = callback(*a, dbcon=con, **kw)
                con.commit()
                return out
            finally:
                con.close()
        return wrapper


DB = DbPlugin()
apps.app.install(DB)


def write(path, data, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data.encode() if isinstance(data, str) else data)
    os.chmod(path, mode)


def profile(name, psk):
    return (f"[connection]\nid={name}\nuuid=6a1d3c1e-0b7e-4b55-9d0e-2f3a4b5c6d0{len(name) % 10}\ntype=wifi\n\n"
            f"[wifi]\nmode=infrastructure\nssid={name}Net\n\n[wifi-security]\nkey-mgmt=wpa-psk\npsk={psk}\n\n"
            "[ipv4]\nmethod=auto\n")


def tgz(members):
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode="w:gz") as tf:
        for name, data in members.items():
            data = data.encode()
            info = tarfile.TarInfo(name)
            info.size = len(data)
            tf.addfile(info, io.BytesIO(data))
    return buf.getvalue()


def stub(path, body):
    """A helper stood in for by a shell script"""
    write(path, "#!/bin/sh\n" + body, 0o755)


def unpacked(data):
    """The bytes of an answer, and those of a gzip, tar(.gz) or zip in it: a secret could be inside"""
    out = [data]
    if data[:2] == b"\x1f\x8b":
        try:
            out.append(gzip.decompress(data))
        except (OSError, EOFError):
            pass
    for d in list(out):
        try:
            with tarfile.open(fileobj=io.BytesIO(d)) as tf:
                out += [tf.extractfile(m).read() for m in tf.getmembers() if m.isfile()]
        except (tarfile.TarError, EOFError, OSError):
            pass
    for d in list(out):
        try:
            with zipfile.ZipFile(io.BytesIO(d)) as zf:
                out += [zf.read(i) for i in zf.infolist() if not i.is_dir()]
        except (zipfile.BadZipFile, EOFError, OSError, RuntimeError, NotImplementedError):
            pass
    return b"\n".join(out)


class Secrets(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.root = tempfile.mkdtemp(prefix="x6100-secrets.")
        cls.saved = []
        # Every path of the radio, into the test's folder: settings', apps' and config_pages' own
        for mod in (settings, apps, config_pages):
            for name, val in list(vars(mod).items()):
                if name.isupper() and name not in KEEP and isinstance(val, str) and val.startswith("/"):
                    cls.saved.append((mod, name, val))
                    setattr(mod, name, cls.root + val)
                elif name == "MACRO_FILES" and isinstance(val, dict):
                    cls.saved.append((mod, name, val))
                    setattr(mod, name, {k: cls.root + v for k, v in val.items()})
        r = cls.root
        settings.FILEBROWSER_PATH = r + "/mnt"
        settings.DB_PATH = DB.path = r + "/mnt/params.db"
        settings.WAVELOG_CMD = r + "/bin/x6100-wavelog"
        settings.FIELD_CMD = r + "/bin/x6100-field"
        settings.ZELLO_CMD = r + "/bin/x6100-zello"
        if hasattr(settings, "SVX_CMD"):
            settings.SVX_CMD = r + "/bin/svxconnect"
        if hasattr(settings, "DMR_CMD"):
            settings.DMR_CMD = r + "/bin/x6100-dmr"
        if hasattr(settings, "MAPS_CMD"):
            cls.saved.append((settings, "MAPS_CMD", settings.MAPS_CMD))
            settings.MAPS_CMD = r + "/bin/x6100-maps"
            stub(settings.MAPS_CMD, MAPS_STUB)
        os.makedirs(r + "/mnt")
        con = sqlite3.connect(DB.path)
        with open(os.path.join(TOP, "sql", "params.sql")) as f:
            con.executescript(f.read())
        con.execute("INSERT OR REPLACE INTO params (name, val) VALUES ('callsign', 'ON6URE')")
        con.commit()
        con.close()

        f = settings.FIELD_DIR
        write(f + "/gma.conf", f"username=ON6URE\npassword={GMA_PW}\n", 0o600)
        write(f + "/gma.conf.tmp", f"password={GMA_PW}\n", 0o600)
        write(f + "/gma.state", json.dumps({"last": {"result": "error " + GMA_PW}}))
        write(f + "/eqsl.conf", f"enabled=0\nusername=ON6URE\npassword={EQSL_PW}\n", 0o600)
        write(f + "/eqsl.conf.tmp", f"password={EQSL_PW}\n", 0o600)
        write(f + "/eqsl.state", json.dumps({"last": {"result": "error " + EQSL_PW}}))
        write(f + "/wavelog.conf", f"enabled=0\nurl=https://log.example.org\nkey={WAVELOG_KEY}\nstation_id=1\n"
                                   f"cat=1\ncat_token={CAT_TOKEN}\n", 0o600)
        write(f + "/wavelog.state", json.dumps({"last": {"result": "ok 2 QSOs sent", "time": 1762000000}}))
        write(f + "/qrz.conf", "active=1\n" + "".join(f"call{i + 1}=ON6URE\nkey{i + 1}={k}\n"
                                                       for i, k in enumerate(QRZ_KEYS)), 0o600)
        write(f + "/hota.conf", f"key={HOTA_KEY}\n", 0o600)
        write(f + "/wwff.conf", f"key={WWFF_KEY}\n", 0o600)
        write(f + "/logs/2026-11-13-ONFF-0001.adi", "<call:6>ON4ABC <eor>\n")
        # Field Ops (fieldops.py): a programme's list and ours, a place of our own with its photo, an activation log,
        # a map tile and a download's last progress, all synthetic
        write(f + "/refs.tsv", "P\tZZ-0001\tTest Park\t50.10000\t4.10000\t120\n"
                               "W\tZZFF-0002\tTest Reserve\t50.20000\t4.20000\t\n")
        write(f + "/xota.tsv", "X\tXOTA-01234\tBunker: Test bunker\t50.15000\t4.15000\t\t\n")
        write(f + "/xota_perso.json", json.dumps({"format": "xota-perso", "v": 1, "spots": {FIELD_PLACE: {
            "ref": FIELD_PLACE, "name": "Test place", "type": "Bunker", "lat": 50.12, "lon": 4.12, "note": "synthetic",
            "updated": "2026-12-01T10:00:00.000Z"}}}))
        write(f + "/xota_photos/" + FIELD_PLACE + ".jpg", JPEG)
        write(f + "/logs/20261201-1000_XOTA-01234.adi", "<call:6>ON4ABC <eor>\n")
        write(f + FIELD_TILE[len("/fieldops"):], JPEG)
        write(f + "/.maps.progress", json.dumps({"state": "run", "zone": "zz-test", "done": 10, "total": 40}) + "\n")
        os.link(f + "/wavelog.conf", f + "/copy-of-wavelog.conf")      # another name for the key's file
        write(apps.WINLINK_PASSWORD, WINLINK_PW + "\n", 0o600)
        pat_config = getattr(apps, "WINLINK_PAT_CONFIG", r + "/var/lib/winlink/pat/config.json")   # (v0.3.10: none)
        write(pat_config, json.dumps({"mycall": "ON6URE", "secure_login_password": PAT_PW}), 0o600)
        write(apps.WINLINK_STATUS, f"state=error\ntext=Pat stopped: login {PAT_PW} refused\npat=off\nardop=off\n"
                                   "mercury=off\nxara=off\npassword=page\n")
        write(settings.WIFI_DIR + "/Home.nmconnection", profile("Home", WIFI_PSKS[0]), 0o600)
        write(settings.WIFI_DIR + "/Club.nmconnection", profile("Club", WIFI_PSKS[1]), 0o600)
        m = settings.FILEBROWSER_PATH
        write(m + "/sdr/receivers.conf", f"KiwiSDR\tClub\thttp://club.invalid/\t{SDR_PW}\tON6URE\n", 0o600)
        write(m + "/backups/backup.tgz", tgz({"etc/NetworkManager/system-connections/Home.nmconnection":
                                              profile("Home", WIFI_PSKS[0])}))
        write(m + "/backups/bluetooth.tgz", tgz({"var/lib/bluetooth/00:11:22:33:44:55/66:77:88:99:AA:BB/info":
                                                 f"[LinkKey]\nKey={BT_KEY}\n"}))
        write(settings.BACKUP_WORK + "/stage/wifi/Home.nmconnection", profile("Home", WIFI_PSKS[0]))
        write(settings.BACKUP_SAFETY + "/wifi/Club.nmconnection", profile("Club", WIFI_PSKS[1]))
        write(settings.BACKUP_SAFETY + "/channels.json", '{"version": 1, "channels": []}')
        cls.write_zello()
        write(settings.ZELLO_DIR + "/channels.txt", "Test channel\n")
        cls.write_svx()
        dmr = getattr(settings, "DMR_DIR", r + "/mnt/dmr")
        write(dmr + "/dmr.conf", "NETWORK=freedmr\nHOST=master.example.org\nPORT=62031\nDMR_ID=9990001\nSSID=01\n"
                                 "OPTIONS=\nTALKGROUPS=91 World|2062 Belgium\n")
        cls.write_dmr_password()
        write(settings.FILEBROWSER_PATH + "/echolink/password", ECHO_PW + "\n", 0o600)
        node = getattr(settings, "NODE_DIR", r + "/mnt/repeater")
        write(node + "/repeater.conf", f"reflector=refl.example.org\ncallsign=\ntalkgroup=8\npassword={NODE_PW}\n", 0o600)
        write(node + "/pki/refl.example.org/ON6URE.key",
              f"-----BEGIN PRIVATE KEY-----\n{NODE_KEY_LINE}\n-----END PRIVATE KEY-----\n", 0o600)
        if hasattr(settings, "WG_CONF"):
            write(settings.WG_CONF, WG_CONFIG, 0o600)
            stub(settings.WG_CMD, "exit 1\n")
        # the helper's state while the app listens, a master's words in it with the password
        write(getattr(settings, "DMR_STATUS", r + "/tmp/x6100-dmr.json"),
              json.dumps({"state": "retry", "why": f"the master said {DMR_PW}", "network": "FreeDMR",
                          "master": "master.example.org", "hotspot": 999000101, "tg": 91, "talker": None,
                          "heard": [], "updated": 1}))
        write(m + "/ft_log.adi", "<call:6>ON4ABC <eor>\n")
        write(m + "/shot.png", b"\x89PNG\r\n\x1a\n")
        write(m + "/digi_text/2026-11-13.txt", "12:00 RX CQ ON4ABC\n")
        settings.TEXTLOG_DIR = m + "/digi_text"

        # The helpers, saying the secrets they were given or that they read: the web server is to hide them
        b = r + "/bin"
        cls.calls = b + "/calls"
        stub(settings.WAVELOG_CMD, f'echo "error HTTP 404 /index.php/api/station_info/${{X6100_WAVELOG_KEY:-'
                                   f'{WAVELOG_KEY}}} not found"\n')
        stub(settings.FIELD_CMD, f'echo "error the list server refused {HOTA_KEY} and {WWFF_KEY}"\n')
        stub(settings.ZELLO_CMD, f'echo "error logon of {ZELLO_USER} with {ZELLO_PW}, {ZELLO_ISSUER}, '
                                 f'{ZELLO_KEY_LINES[0]} refused"\n')
        # svxconnect: --cert-status as it prints it; --enroll a log line with the key's lines in it, then it waits. On
        # the third reflector's settings it says that one's key and the second one's auth key
        stub(r + "/bin/svxconnect", f'case "$1" in\n'
                                    f'  --cert-status) echo "status=valid usable=1 request=0 not_after=1790000000 '
                                    f'renew_at=1780000000 days=300"; exit 0 ;;\n'
                                    f'  --enroll) echo "svx $*" >> {cls.calls}\n'
                                    f'    case "$3" in\n'
                                    f'      *-3.conf) echo "12:00:00 [info] {SVX_KEY3_LINE}, {SVX_AUTH_KEY}" >&2 ;;\n'
                                    f'      *) echo "12:00:00 [info] key {SVX_KEY_LINES[0]} {SVX_KEY_LINES[1]}" >&2 ;;\n'
                                    f'    esac\n'
                                    f'    exec sleep 30 ;;\n'
                                    f'esac\n')
        # x6100-dmr: its command line kept (never the password), set-password's stdin kept; Test says the password
        stub(r + "/bin/x6100-dmr", f'echo "dmr $*" >> {cls.calls}\n'
                                   f'case "$1" in\n'
                                   f'  set-password) cat > {r}/bin/dmr-stdin ;;\n'
                                   f'  test) echo "error the master refused {DMR_PW}"; exit 1 ;;\n'
                                   f'esac\n')
        stub(apps.WINLINK_CMD, f'echo "$*" >> {cls.calls}\n'
                               f'case "$1" in\n'
                               f'  logs) echo "Pat: login {WINLINK_PW} / {PAT_PW}; wifi {WIFI_PSKS[0]}; "'
                               f'"{NODE_PW} {NODE_KEY_LINE}" ;;\n'
                               f'  set-password) cat > /dev/null ;;\n'
                               f'  on) echo "error login {WINLINK_PW} refused" >&2; exit 1 ;;\n'
                               f'esac\n')

    @classmethod
    def write_svx(cls):
        """SVXConnect's folder with three reflectors: a certificate, an auth key, another certificate"""
        svx = getattr(settings, "SVX_DIR", cls.root + "/mnt/svxconnect")
        shutil.rmtree(svx, ignore_errors=True)
        write(svx + "/svxconnect.conf", "callsign = ON6URE\nemail = on6ure@example.org\nreflector = refl.example.org\n"
                                        "port = 5300\nswitchable = 8, 1745\nmonitored = 8++, 9990\ndefault_tg = 8\n")
        write(svx + "/svxconnect-2.conf", "name = Two\ncallsign = ON6URE\nreflector = two.example.org\nprotocol = 2\n"
                                          f"auth_key_file = {svx}/pki/2/auth-key\nmonitored = 8\n")
        write(svx + "/svxconnect-3.conf", "callsign = ON6URE\nemail = on6ure@example.org\nreflector = three.example.org\n"
                                          f"pki_dir = {svx}/pki/3\nmonitored = 8\n")
        write(svx + "/pki/2/auth-key", f"two.example.org\n{SVX_AUTH_KEY}\n", 0o600)
        for d, key in (("/pki/", SVX_KEY), ("/pki/3/", SVX_KEY.replace(SVX_KEY_LINES[0], SVX_KEY3_LINE)
                                            .replace(SVX_KEY_LINES[1] + "\n", ""))):
            for name in ("ON6URE.key", "ON6URE.csr", "ON6URE.crt", "ca-bundle.crt"):
                write(svx + d + name, key if name.endswith(".key") else "-----BEGIN CERTIFICATE-----\n", 0o600)

    @staticmethod
    def write_dmr_password():
        write(getattr(settings, "DMR_DIR", "/nonexistent") + "/password", DMR_PW + "\n", 0o600)

    @staticmethod
    def write_zello():
        write(settings.ZELLO_DIR + "/account.conf", f"user={ZELLO_USER}\npassword={ZELLO_PW}\nissuer={ZELLO_ISSUER}\n",
              0o600)
        write(settings.ZELLO_DIR + "/private_key.pem", ZELLO_PEM, 0o600)

    @classmethod
    def tearDownClass(cls):
        for mod, name, val in reversed(cls.saved):
            setattr(mod, name, val)
        shutil.rmtree(cls.root, ignore_errors=True)

    def req(self, method, path, body=None):
        """(status, answer bytes) of a request by one of the radio's own names"""
        path, _, query = path.partition("?")
        data = b"" if body is None else json.dumps(body).encode()
        env = {"REQUEST_METHOD": method, "PATH_INFO": urllib.parse.unquote(path), "QUERY_STRING": query,
               "HTTP_HOST": HOST, "CONTENT_TYPE": "application/json", "CONTENT_LENGTH": str(len(data)),
               "wsgi.input": io.BytesIO(data)}
        setup_testing_defaults(env)
        got = {}

        def start(status, hdrs, exc=None):
            got["status"] = int(status.split()[0])
            self.headers = dict(hdrs)

        out = apps.app(env, start)
        try:
            data = b"".join(out)
        finally:
            if hasattr(out, "close"):
                out.close()
        return got["status"], data

    def assertNoSecret(self, what, data):
        found = [s for s in SECRETS if s.encode() in unpacked(data)]
        self.assertEqual(found, [], f"{what} holds {found}")

    def get(self, path, status=None):
        st, data = self.req("GET", path)
        if status is not None:
            self.assertEqual(st, status, f"GET {path}: {data[:300]!r}")
        self.assertNoSecret(f"GET {path} ({st})", data)
        return st, data

    def test_every_page_and_answer(self):
        seen = 0
        for route in apps.app.routes:
            if route.method != "GET":
                continue
            if "<" in route.rule or route.rule in ROUTES:
                self.assertIn(route.rule, ROUTES, "a GET route the test does not know: add it to ROUTES")
                paths = ROUTES[route.rule] or []
            else:
                paths = [route.rule]
            for path in paths:
                with self.subTest(path=path):
                    self.get(path)
                    seen += 1
        self.assertGreater(seen, 50)
        for path in ("/eqsl", "/api/eqsl", "/wavelog", "/uploads", "/fieldops", "/winlink", "/backup",
                     "/cluster", "/tailscale", "/ssh", "/zello",
                     "/api/wavelog", "/api/field", "/api/winlink", "/api/backup", "/api/cluster", "/api/tailscale",
                     "/api/zello", "/svxconnect", "/api/svxconnect"):
            self.get(path, 200)
        # Field Ops' settings are the Field Ops page's Setup tab now: the old page sends there (#506)
        st, _ = self.get("/field")
        self.assertIn(st, (302, 303), "GET /field: sent to the Field Ops page's Setup tab")
        self.assertTrue(self.headers.get("Location", "").endswith("/fieldops#setup"), self.headers.get("Location"))
        if hasattr(settings, "DMR_DIR"):
            for path in ("/dmr", "/api/dmr"):
                self.get(path, 200)

    def json_get(self, path):
        return json.loads(self.get(path, 200)[1])

    def test_field_ops(self):
        """The Field Operations app's GET answers (fieldops.py, #506) on the card of setUpClass: each as it should be,
        x6100-maps called as it should be, and none with a secret (the pack's zip opened too, unpacked)"""
        field = settings.FIELD_DIR
        calls = os.path.join(self.root, "bin", "maps.calls")
        if os.path.exists(calls):
            os.unlink(calls)
        self.assertIn(b"Field Ops", self.get("/fieldops", 200)[1])
        self.assertEqual(self.get("/api/fieldops/box")[0], 400)
        for _ in range(200):        # the grid of refs.tsv is made on a thread: "building" until it is there
            box = self.json_get("/api/fieldops/box?s=50&w=4&n=50.5&e=4.5")
            if box["state"] == "ready":
                break
            time.sleep(0.05)
        self.assertEqual((box["state"], box["more"]), ("ready", False))
        self.assertEqual({r[1]: r[6] for r in box["refs"]}, {"ZZ-0001": 0, "ZZFF-0002": 0, "XOTA-01234": 1,
                                                            FIELD_PLACE: 0})
        near = self.json_get("/api/fieldops/near?lat=50.1&lon=4.1&km=20")
        self.assertEqual((near["state"], [r[1] for r in near["refs"]]),
                         ("ready", ["ZZ-0001", FIELD_PLACE, "XOTA-01234", "ZZFF-0002"]))
        self.assertEqual(near["refs"][0][-1], 0.0)
        self.assertEqual(self.json_get("/api/fieldops/tiles")["levels"], [13])
        self.assertEqual((self.get(FIELD_TILE, 200)[1], self.headers.get("Content-Type")), (JPEG, "image/jpeg"))
        self.assertEqual(self.get("/fieldops/tiles/13/4189/2777.jpg")[0], 404)
        self.assertEqual(self.get("/fieldops/tiles/14/8378/5552.jpg")[0], 404)
        perso = self.json_get("/api/fieldops/perso")
        self.assertEqual((perso["call"], [(s["ref"], s["photo"]) for s in perso["spots"]]),
                         ("ON6URE", [(FIELD_PLACE, True)]))
        self.assertEqual(self.get(f"/fieldops/photo/{FIELD_PLACE}.jpg", 200)[1], JPEG)
        self.assertEqual(self.get("/fieldops/photo/XOTA-PZZ00009.jpg")[0], 404)
        xota = self.json_get("/api/fieldops/perso/export")
        self.assertEqual((xota["format"], xota["from"], [s["ref"] for s in xota["spots"]]),
                         ("xota-perso", "ON6URE", [FIELD_PLACE]))
        self.assertTrue(xota["spots"][0]["photo"].startswith("data:image/jpeg;base64,"))
        self.assertIn('filename="xota_ON6URE_', self.headers.get("Content-Disposition", ""))
        self.assertIn(b"<name>Test place</name>", self.get("/api/fieldops/perso/export?fmt=gpx", 200)[1])
        sizes = self.json_get("/api/fieldops/pack/sizes")
        self.assertEqual([sizes[k][0] for k in ("list", "perso", "photos", "logs")], [1, 1, 1, 1])
        self.assertEqual((sizes["perso_places"], sizes["list_places"]), (1, 1))
        pack = self.get("/api/fieldops/pack?parts=list,perso,photos,logs,tiles", 200)[1]
        self.assertEqual(self.headers.get("Content-Type"), "application/zip")
        with zipfile.ZipFile(io.BytesIO(pack)) as z:
            names, manifest = set(z.namelist()), json.loads(z.read("manifest.json"))
        self.assertEqual(names, {"manifest.json", "xota.tsv", "xota_perso.json", f"xota_photos/{FIELD_PLACE}.jpg",
                                 "logs/20261201-1000_XOTA-01234.adi", "tiles/13/4189/2776.jpg"})
        self.assertEqual((manifest["format"], manifest["from"], set(manifest["files"])),
                         ("xota-pack", "ON6URE", names - {"manifest.json"}))
        self.assertFalse(os.path.exists(os.path.join(field, ".xota_pack.zip")), "no copy of the pack left on the card")
        self.assertEqual(self.get("/api/fieldops/maps/plan")[0], 400)
        self.assertEqual(self.get("/api/fieldops/maps/plan?lat=50.1&lon=4.1&km=11&detail=light")[0], 400)
        plan = self.json_get("/api/fieldops/maps/plan?lat=50.1&lon=4.1&km=10&detail=light")
        self.assertEqual((plan["source"], plan["row"]), (MAPS_SRC["source"], MAPS_ROW))
        prog = self.json_get("/api/fieldops/maps/progress")
        self.assertEqual((prog["state"], prog["running"], prog["paused"], prog["done"], prog["total"]),
                         ("stopped", False, False, 10, 40))
        self.assertEqual(self.json_get("/api/fieldops/maps/zones")["zones"], [MAPS_ZONE])
        with open(calls) as f:
            self.assertEqual(f.read().splitlines(),
                             [f"plan 50.10000 4.10000 --km 10 --detail light {field}", f"zones {field}"])

    def test_says_only_whether_one_is_set(self):
        st, data = self.get("/api/wavelog", 200)
        self.assertIs(json.loads(data)["key"], True)
        field = json.loads(self.get("/api/field", 200)[1])
        self.assertEqual([p["key"] for p in field["qrz"]["profiles"]], [True, True, True])
        self.assertEqual((field["hota_key"], field["wwff_key"]), (True, True))
        wl = json.loads(self.get("/api/winlink", 200)[1])
        self.assertEqual((wl["password"], wl["password_set"]), ("page", True))
        self.assertEqual(wl["text"], "Pat stopped: login (hidden) refused")
        z = json.loads(self.get("/api/zello", 200)[1])
        self.assertEqual((z["user"], z["user_set"], z["password_set"], z["issuer_set"], z["key_set"]),
                         ("ze\u2026", True, True, True, True))

    def test_files_page(self):
        todo, seen, files = ["/files/"], set(), set()
        while todo:
            path = todo.pop()
            if path in seen:
                continue
            seen.add(path)
            st, data = self.get(path, 200)
            if path.endswith("/"):      # the list's links, not the menu's
                block = data.split(b'class="dp-body tbl files">', 1)[1].split(b"</div>", 1)[0]
                for href in re.findall(rb'<a href="([^"]+)"', block):
                    href = href.decode()
                    if href != "..":
                        todo.append(path + href)
            else:
                files.add(path)
        for path in ("/files/ft_log.adi", "/files/shot.png", "/files/backup_before_restore/channels.json",
                     "/files/field/logs/2026-11-13-ONFF-0001.adi", "/files/zello/channels.txt",
                     "/files/svxconnect/svxconnect.conf", "/files/svxconnect/svxconnect-2.conf",
                     "/files/svxconnect/svxconnect-3.conf"):
            self.assertIn(path, files)       # the others are still downloaded
        for path in ("/files/field/gma.conf", "/files/field/gma.conf.tmp", "/files/field/gma.state",
                     "/files/field/eqsl.conf", "/files/field/eqsl.conf.tmp",
                     "/files/field/wavelog.conf", "/files/field/qrz.conf", "/files/field/hota.conf",
                     "/files/field/wwff.conf", "/files/field/copy-of-wavelog.conf", "/files/backups/backup.tgz",
                     "/files/backups/bluetooth.tgz", "/files/backup_work/stage/wifi/Home.nmconnection",
                     "/files/backup_before_restore/wifi/Club.nmconnection", "/files/zello/account.conf",
                     "/files/zello/private_key.pem", "/files/svxconnect/pki/ON6URE.key",
                     "/files/svxconnect/pki/ON6URE.csr", "/files/svxconnect/pki/ON6URE.crt",
                     "/files/svxconnect/pki/ca-bundle.crt", "/files/svxconnect/pki/2/auth-key",
                     "/files/svxconnect/pki/3/ON6URE.key", "/files/repeater/repeater.conf",
                     "/files/repeater/pki/refl.example.org/ON6URE.key", "/files/echolink/password"):
            self.assertNotIn(path, files)
            self.get(path, 403)              # asked for by name
        self.assertNotIn(SDR_PW, apps.hide_secrets(SDR_PW))
        self.assertNotIn(ECHO_PW, apps.hide_secrets(ECHO_PW))
        if hasattr(settings, "DMR_DIR"):
            self.assertIn("/files/dmr/dmr.conf", files)
            self.assertNotIn("/files/dmr/password", files)
            self.get("/files/dmr/password", 403)
        st, data = self.get("/files/field/", 200)
        self.assertIn(b"wavelog.conf", data)     # listed, without a link
        self.assertNotIn(b'href="wavelog.conf"', data)

    def test_gma(self):
        path = "/api/field/gma"
        for name in ("gma.conf", "gma.conf.tmp"):
            file = apps.field_path(name)
            with open(file) as f:
                self.addCleanup(write, file, f.read(), 0o600)
        self.assertIn(b"GMA live logging", self.get("/fieldops", 200)[1])
        state = self.json_get(path)
        self.assertFalse(state["enabled"])
        self.assertIs(state["password"], True)
        self.assertEqual(state["last"], "error (hidden)")
        form = {"username": "ON6URE", "password": "", "enabled": True}
        self.assertEqual(self.req("POST", path, form)[0], 400)    # no assigned LOGC
        write(settings.GMA_LOGC, "9876\n")
        self.addCleanup(os.remove, settings.GMA_LOGC)
        for change in ({"username": "OTHER"}, {"password": GMA_PW + "\nenabled=1"}):
            self.assertEqual(self.req("POST", path, dict(form, **change))[0], 400)
        st, data = self.req("POST", path, form)
        self.assertEqual(st, 200)
        self.assertNoSecret(path, data)
        self.assertTrue(json.loads(data)["enabled"])
        self.assertTrue(apps.gma.read()["password"] == GMA_PW)
        self.assertNotIn("enabled", apps.gma.read())
        with open(settings.GMA_LIVE) as f:
            live = f.read()
        self.assertIn("logc=9876", live)
        self.assertFalse(GMA_PW in live)
        os.unlink(settings.GMA_LIVE)    # reboot
        self.assertFalse(self.json_get(path)["enabled"])
        self.assertTrue(self.json_get(path)["password"])
        self.assertEqual(self.req("POST", path, form)[0], 200)
        st, data = self.req("POST", path, {"remove": True})
        self.assertEqual(st, 200)
        self.assertFalse(json.loads(data)["password"])
        self.assertFalse(os.path.exists(settings.GMA_LIVE))
        st, data = self.req("POST", path, dict(form, password=GMA_PW, enabled=False))
        self.assertEqual(st, 200)
        self.assertNoSecret(path, data)
        self.assertIs(json.loads(data)["password"], True)
        self.assertTrue(apps.gma.read()["password"] == GMA_PW)
        self.assertEqual(os.stat(apps.field_path("gma.conf")).st_mode & 0o777, 0o600)
        self.assertFalse(os.path.exists(settings.GMA_LIVE))

    def test_eqsl(self):
        path = "/api/eqsl"
        for name in ("eqsl.conf", "eqsl.conf.tmp"):
            file = apps.field_path(name)
            with open(file) as f:
                self.addCleanup(write, file, f.read(), 0o600)
        self.assertIn(b"Test connection", self.get("/eqsl", 200)[1])
        self.assertEqual(self.json_get(path)["last"], "error (hidden)")
        form = {"username": "ON6URE", "password": "", "auto": True, "enabled": True,
                "stations": "on6ure=Home\nON6URE/P=Field Day"}
        with mock.patch.object(apps.eqsl, "run"):
            st, data = self.req("POST", path, form)
            self.assertEqual(st, 200)
            self.assertNoSecret(path, data)
            self.assertTrue(json.loads(data)["enabled"])
            conf = apps.eqsl.read()
            self.assertEqual(conf["password"], EQSL_PW)
            self.assertEqual(conf["qth.ON6URE/P"], "Field Day")
            self.assertGreater(int(conf["since"]), 0)
            for change in ({"stations": "bad"}, {"username": "OTHER"}, {"password": "x\nenabled=0"},
                           {"nickname": "<EOR>"}, {"stations": "A=B\na=C"}):
                self.assertEqual(self.req("POST", path, dict(form, **change))[0], 400)
            self.assertEqual(apps.eqsl.read(), conf)
        typed = secrets.token_hex(16) + "=&"
        with mock.patch.object(subprocess, "run") as helper:
            helper.return_value.stdout = "error " + typed
            st, data = self.req("POST", path + "/test", dict(form, password=typed))
            self.assertEqual(st, 502)
            self.assertNotIn(typed.encode(), data)
            self.assertEqual(json.loads(helper.call_args.kwargs["input"])["password"], typed)
            self.assertNotIn(typed, str(helper.call_args.args))
            self.assertEqual(apps.eqsl.read(), conf)
            helper.return_value.stdout = "ok connection successful"
            self.assertEqual(self.req("POST", path + "/test", form)[0], 200)
            self.assertEqual(json.loads(helper.call_args.kwargs["input"])["password"], EQSL_PW)
            helper.return_value.stdout = "ok 1 eQSL: DL1ABC uploaded"
            st, data = self.req("POST", path + "/sync")
            self.assertEqual(json.loads(data)["result"], helper.return_value.stdout)
            self.assertEqual(helper.call_args.args[0], [settings.EQSL_CMD, "sync"])
        st, data = self.req("POST", path, {"remove": True})
        self.assertFalse(json.loads(data)["enabled"])
        self.assertFalse(json.loads(data)["password"])
        self.assertNotIn("password", apps.eqsl.read())

    def test_save_with_the_fields_empty_and_clear(self):
        st, data = self.req("POST", "/api/wavelog", {"url": "https://log.example.org", "key": "", "station_id": "1",
                                                     "verify_tls": True, "enabled": False})
        self.assertEqual(st, 200, data)
        self.assertNoSecret("Wavelog Save", data)
        self.assertIs(json.loads(data)["key"], True)
        st, data = self.req("POST", "/api/field/qrz", {"active": 1, "profiles": [{"call": "ON6URE", "key": ""}] * 3})
        self.assertNoSecret("QRZ Save", data)
        self.assertEqual([p["key"] for p in json.loads(data)["qrz"]["profiles"]], [True, True, True])
        st, data = self.req("POST", "/api/field/hota", {"key": ""})
        self.assertNoSecret("HOTA Save", data)
        self.assertIs(json.loads(data)["hota_key"], True)
        st, data = self.req("POST", "/api/winlink", {"password": "", "mycall": "ON6URE"})
        self.assertEqual(st, 200, data)
        self.assertNoSecret("Winlink Save", data)
        self.assertTrue(os.path.exists(apps.WINLINK_PASSWORD))
        st, data = self.req("POST", "/api/winlink", {"password": "new-one", "clear_password": True})
        self.assertEqual(st, 400, data)
        st, data = self.req("POST", "/api/winlink", {"clear_password": True})
        self.assertEqual(st, 200, data)
        self.assertNoSecret("Winlink Clear", data)
        with open(self.calls) as f:
            self.assertIn("clear-password", f.read().split("\n"))

    def test_zello_save_test_clear(self):
        """Saved empty: kept, nothing said back. A new password: written for root alone and not said back. Test: the
        helper's line with the account hidden, the user name too. Clear: gone, the channels stay"""
        self.addCleanup(self.write_zello)
        acc, key = settings.ZELLO_DIR + "/account.conf", settings.ZELLO_DIR + "/private_key.pem"
        st, data = self.req("POST", "/api/zello", {"user": "", "password": "", "issuer": "", "private_key": "",
                                                   "channels": ["Test channel", "Second"]})
        self.assertEqual(st, 200, data)
        self.assertNoSecret("Zello Save", data)
        with open(acc) as f:
            self.assertEqual(f.read(), f"user={ZELLO_USER}\npassword={ZELLO_PW}\nissuer={ZELLO_ISSUER}\n")
        self.assertEqual(json.loads(data)["channels"], ["Test channel", "Second"])
        st, data = self.req("POST", "/api/zello", {"password": "brand-new-pw-1", "private_key": "not a key"})
        self.assertEqual(st, 400, data)
        st, data = self.req("POST", "/api/zello", {"password": "brand-new-pw-1", "private_key": ZELLO_PEM})
        self.assertEqual(st, 200, data)
        self.assertNotIn(b"brand-new-pw-1", data)
        self.assertNoSecret("Zello Save, a new password", data)
        for path in (acc, key):
            self.assertEqual(os.stat(path).st_mode & 0o777, 0o600, path)
        self.write_zello()
        st, data = self.req("POST", "/api/zello/test")
        self.assertEqual(st, 200, data)
        self.assertNoSecret("Zello Test", data)
        self.assertEqual(json.loads(data), {"ok": False, "msg": "logon of (hidden) with (hidden), (hidden), (hidden) "
                                                                 "refused"})
        st, data = self.req("POST", "/api/zello", {"clear": True})
        self.assertEqual(st, 200, data)
        self.assertNoSecret("Zello Clear", data)
        self.assertFalse(os.path.exists(acc) or os.path.exists(key))
        self.assertEqual(json.loads(data)["channels"], ["Test channel", "Second"])

    def test_svxconnect(self):
        """The settings: checked as svxconnect reads them, the file written whole with the radio's paths. The
        certificate: what --cert-status says. A request: its log with the key's lines hidden; Stop ends it; Remove
        takes pki/ away, not while a request runs"""
        if not hasattr(settings, "SVX_DIR"):
            self.skipTest("a web server from before SVXConnect")
        conf = settings.SVX_DIR + "/svxconnect.conf"
        self.addCleanup(self.write_svx)
        others = {k: v for k, v in self.svx_files().items() if re.search("[23]", k)}
        st, data = self.get("/api/svxconnect", 200)
        d = json.loads(data)
        self.assertEqual((d["conf"]["callsign"], d["conf"]["monitored"], d["conf"]["port"]), ("ON6URE", "8++, 9990", 5300))
        self.assertEqual((d["cert"]["status"], d["cert"]["usable"], d["cert"]["days"]), ("valid", True, 300))
        for bad in ({"callsign": "ON6URE/P"}, {"monitored": "8++++"}, {"switchable": "8, x"}, {"email": "a#b@c.d"},
                    {"reflector": "refl.example.org; rm"}, {"port": 0}, {"default_tg": 9990},
                    {"location": "Gent # here"}, {"tx_timeout_sec": 0}, {"switchable": "", "monitored": ""},
                    {"monitored": ", ".join(str(n) for n in range(100, 140))}):
            st, data = self.req("POST", "/api/svxconnect", bad)
            self.assertEqual(st, 400, (bad, data))
        st, data = self.req("POST", "/api/svxconnect", {"callsign": "on6ure", "monitored": "8+++ 9990 8",
                                                        "location": "Gent", "idle_seconds": 0})
        self.assertEqual(st, 200, data)
        self.assertNoSecret("SVXConnect Save", data)
        with open(conf) as f:
            text = f.read()
        for line in ("callsign = ON6URE", "monitored = 8+++, 9990", "switchable = 8, 1745", "location = Gent",
                     f"pki_dir = {settings.SVX_DIR}/pki", "ctl_fifo =", "log_file =", "status_file =",
                     "lock_file = /tmp/svxconnect.lock", "idle_seconds = 0", "tx_timeout_sec = 120"):
            self.assertIn(line + "\n", text)
        st, data = self.req("POST", "/api/svxconnect/enroll", {"action": "start"})
        self.assertEqual(st, 200, data)
        self.addCleanup(self.req, "POST", "/api/svxconnect/enroll", {"action": "stop"})
        self.assertTrue(json.loads(data)["enroll"]["running"])
        st, data = self.req("POST", "/api/svxconnect", {"location": "Brugge"})
        self.assertEqual(st, 400, data)                  # not while it runs: it reads the settings
        st, data = self.req("POST", "/api/svxconnect/enroll", {"action": "remove"})
        self.assertEqual(st, 409, data)
        for _ in range(50):
            st, data = self.get("/api/svxconnect", 200)
            if json.loads(data)["enroll"]["log"]:
                break
            threading.Event().wait(0.1)
        self.assertEqual(json.loads(data)["enroll"]["log"], ["12:00:00 [info] key (hidden) (hidden)"])
        st, data = self.req("POST", "/api/svxconnect/enroll", {"action": "stop"})
        self.assertEqual(st, 200, data)
        self.assertFalse(json.loads(data)["enroll"]["running"])
        st, data = self.req("POST", "/api/svxconnect/enroll", {"action": "remove"})
        self.assertEqual(st, 200, data)
        self.assertEqual({k: v for k, v in self.svx_files().items() if k != "svxconnect.conf"}, others)

    # ---- SVXConnect's reflectors (#773). 1 and 3 log in with a certificate, 2 with an auth key (write_svx)

    def svx_files(self):
        """Everything in its folder: path -> bytes"""
        out = {}
        for d, _, names in os.walk(settings.SVX_DIR):
            for n in names:
                with open(os.path.join(d, n), "rb") as f:
                    out[os.path.relpath(os.path.join(d, n), settings.SVX_DIR)] = f.read()
        return out

    def svx_post(self, body, status=200, path="/api/svxconnect"):
        st, data = self.req("POST", path, body)
        self.assertEqual(st, status, data)
        self.assertNoSecret(f"{path}, {sorted(body)}", data)
        return json.loads(data)

    def svx_start(self):
        if not hasattr(settings, "SVX_DIR"):
            self.skipTest("a web server from before SVXConnect")
        self.addCleanup(self.write_svx)
        return self.svx_files()

    def test_svxconnect_certificate_file_as_before(self):
        """A reflector with a certificate and no name: the file is what v0.3.19 wrote, byte for byte"""
        self.svx_start()
        self.svx_post({"callsign": "ON6URE"})
        self.assertEqual(self.svx_files()["svxconnect.conf"].decode(), f"""\
# Written by the radio's web page (SVXConnect): edit it there, it is written whole at each Save
callsign = ON6URE
email = on6ure@example.org
reflector = refl.example.org
port = 5300
pki_dir = {settings.SVX_DIR}/pki
switchable = 8, 1745
monitored = 8++, 9990
default_tg = 8
lock_on_start = off
linger_seconds = 30
idle_seconds = 0
tx_timeout_sec = 120
roger_beep = on
ctl_fifo =
status_file =
log_file =
lock_file = /tmp/svxconnect.lock
log_level = info
""")

    def test_svxconnect_list(self):
        self.svx_start()
        shown = {n: self.json_get("/api/svxconnect" + q) for n, q in
                 ((None, ""), (1, "?profile=1"), (2, "?profile=2"), (3, "?profile=3"), (0, "?profile=0"))}
        self.assertEqual(shown[None], shown[1])
        for n in (0, 1, 2, 3):
            d = shown[n]
            self.assertEqual((d["profile"], d["saved"], d["auth_key"]), (n, n > 0, n == 2))
            self.assertEqual(d["profiles"], [{"n": 1, "name": "refl.example.org", "protocol": 3},
                                             {"n": 2, "name": "Two", "protocol": 2},
                                             {"n": 3, "name": "three.example.org", "protocol": 3}])
        self.assertIsNone(shown[2]["cert"])              # svxconnect is not asked for one
        self.assertEqual((shown[0]["conf"]["protocol"], shown[0]["conf"]["reflector"]), (3, ""))
        for q in ("4", "9", "-1", "x", "", "../1", "1%00"):
            self.assertEqual(self.get("/api/svxconnect?profile=" + q)[0], 404, q)
        self.assertEqual(self.json_get("/api/backup")["parts"]["apps"].split(", ")[-1],
                         "SVXConnect settings of 3 reflectors")
        self.assertIsNotNone(apps.backup_member("svxconnect/svxconnect-8.conf"))
        for name in ("svxconnect-9.conf", "svxconnect-1.conf", "pki/2/auth-key", "pki/auth-key"):
            self.assertIsNone(apps.backup_member("svxconnect/" + name), name)

    def test_svxconnect_auth_key(self):
        """One added with its auth key, the key kept, for another host typed again, and cleared"""
        before = self.svx_start()
        new = {"profile": 0, "name": "Test FM", "protocol": 2, "reflector": "Four.example.org.", "port": 5301,
               "callsign": "n0ccc/p", "switchable": "260", "monitored": "260+, 8", "auth_key": SVX_TYPED_KEYS[0]}
        d = self.svx_post(new)
        self.assertEqual((d["profile"], d["auth_key"], d["cert"], d["conf"]["callsign"]), (4, True, None, "N0CCC/P"))
        self.assertEqual(d["result"], "Saved. On the radio: APP > SVXConnect, Profile, Connect")
        files = self.svx_files()
        key_file = settings.SVX_DIR + "/pki/4/auth-key"
        self.assertEqual({k: v for k, v in files.items() if k in before}, before)
        self.assertEqual(set(files) - set(before), {"svxconnect-4.conf", "pki/4/auth-key"})
        self.assertEqual(files["pki/4/auth-key"].decode(), f"Four.example.org\n{SVX_TYPED_KEYS[0]}\n")
        self.assertEqual(os.stat(key_file).st_mode & 0o777, 0o600)
        text = files["svxconnect-4.conf"].decode()
        for line in ("name = Test FM", "callsign = N0CCC/P", "reflector = Four.example.org", "protocol = 2",
                     f"auth_key_file = {key_file}", f"pki_dir = {settings.SVX_DIR}/pki/4", "default_tg = 0"):
            self.assertIn(line + "\n", text)

        self.assertTrue(self.svx_post({"profile": 4, "auth_key": "", "port": 5302, "reflector": "FOUR.example.org"})
                        ["auth_key"])
        self.assertEqual(self.svx_files()["pki/4/auth-key"], files["pki/4/auth-key"])
        # over to a certificate and back: it is still there
        self.assertFalse(b"protocol" in (self.svx_post({"profile": 4, "protocol": 3, "callsign": "N0CCC"}) and
                                         self.svx_files()["svxconnect-4.conf"]))
        self.assertTrue(self.svx_post({"profile": 4, "protocol": 2})["auth_key"])
        d = self.svx_post({"profile": 4, "reflector": "five.example.org"})
        self.assertFalse(d["auth_key"])
        self.assertEqual(d["result"], "Saved. It needs this reflector's auth key too: the one of Four.example.org is "
                                      "removed")
        self.assertFalse(os.path.exists(key_file))
        for key in SVX_TYPED_KEYS[1:]:
            self.assertTrue(self.svx_post({"profile": 4, "auth_key": key})["auth_key"])
            self.assertEqual(self.svx_files()["pki/4/auth-key"].decode(), f"five.example.org\n{key}\n")
        # settings that came from elsewhere (a backup's) with another host: the key is not this one's
        write(settings.SVX_DIR + "/svxconnect-4.conf", "reflector = six.example.org\nprotocol = 2\n")
        self.assertFalse(self.json_get("/api/svxconnect?profile=4")["auth_key"])
        d = self.svx_post({"profile": 4, "clear_auth_key": True})
        self.assertEqual((d["profile"], d["auth_key"], d["result"]), (4, False, "Auth key cleared"))
        self.assertEqual({k: v for k, v in self.svx_files().items() if k != "svxconnect-4.conf"}, before)

    def test_svxconnect_refused(self):
        """Nothing is written, and the answer does not repeat the key"""
        before = self.svx_start()
        for bad in ({"profile": 2, "auth_key": SVX_TYPED_KEYS[1] * 7}, {"profile": 2, "auth_key": "\u017c" * 65},
                    {"profile": 2, "auth_key": SVX_TYPED_KEYS[1] + "\nx"}, {"profile": 2, "auth_key": [SVX_TYPED_KEYS[1]]},
                    {"profile": 3, "auth_key": SVX_TYPED_KEYS[1]}, {"profile": 2, "protocol": 1},
                    {"profile": 2, "protocol": "V2"}, {"profile": 2, "name": "x" * 25}, {"profile": 2, "name": "a # b"},
                    {"profile": 2, "callsign": "N0 CCC"}, {"profile": 3, "callsign": "N0CCC/P"},
                    {"profile": 0, "protocol": 2, "auth_key": SVX_TYPED_KEYS[1]}, {"profile": 0, "port": 0},
                    {"profile": 4, "callsign": "N0CCC"}, {"profile": 9}, {"profile": "../2"}, {"profile": True}):
            with self.subTest(bad=bad):
                self.svx_post(bad, 400)
                self.assertEqual(self.svx_files(), before)

    def test_svxconnect_add_and_remove(self):
        """Eight at most. One removed takes its own key and nothing of the others; a new one in its place starts
        without one, also where a key was left without its settings"""
        before = self.svx_start()
        write(settings.SVX_DIR + "/pki/4/auth-key", f"new.example.org\n{SVX_TYPED_KEYS[1]}\n", 0o600)
        new = {"profile": 0, "protocol": 2, "callsign": "N0CCC", "reflector": "new.example.org", "monitored": "8"}
        self.assertEqual([self.svx_post(new)["profile"] for _ in range(4)], [5, 6, 7, 8])
        d = self.svx_post(new)
        self.assertEqual((d["profile"], d["auth_key"], len(d["profiles"])), (4, False, 8))
        self.assertNotIn("pki/4/auth-key", self.svx_files())
        self.assertIn("8 reflectors at most", self.svx_post(new, 400)["msg"])
        for n in range(4, 9):
            self.svx_post({"profile": n, "remove": True})
        self.assertEqual(self.svx_files(), before)
        self.assertEqual(self.get("/api/svxconnect?profile=4")[0], 404)

        d = self.svx_post({"profile": 1, "remove": True})
        self.assertEqual((d["profile"], [p["n"] for p in d["profiles"]], d["result"]), (2, [2, 3], "Removed, with its key"))
        left = {k: v for k, v in before.items() if re.search("[23]", k)}
        self.assertEqual(self.svx_files(), left)
        self.svx_post({"profile": 2, "remove": True})
        self.assertEqual(self.svx_files(), {k: v for k, v in left.items() if "3" in k})
        d = self.svx_post({"profile": 3, "remove": True})
        self.assertEqual((self.svx_files(), d["profile"], d["saved"], d["profiles"]), ({}, 1, False, []))
        self.assertEqual(self.svx_post(dict(new, profile=1))["profile"], 1)      # the first one, where it always was
        self.assertEqual(set(self.svx_files()), {"svxconnect.conf"})

    def test_svxconnect_requests(self):
        """A certificate request is one reflector's: its settings, its log, its files. The others can be saved"""
        before = self.svx_start()
        enroll, conf3 = "/api/svxconnect/enroll", settings.SVX_DIR + "/svxconnect-3.conf"
        self.addCleanup(self.req, "POST", enroll, {"profile": 3, "action": "stop"})
        self.assertTrue(self.svx_post({"profile": 3, "action": "start"}, path=enroll)["enroll"]["running"])
        self.svx_post({"profile": 3, "action": "start"}, 409, enroll)
        self.svx_post({"profile": 3, "location": "Gent"}, 400)
        self.svx_post({"profile": 3, "remove": True}, 400)
        self.assertEqual(self.svx_files(), before)
        for _ in range(50):
            e = self.json_get("/api/svxconnect?profile=3")["enroll"]
            if e["log"]:
                break
            time.sleep(0.1)
        self.assertEqual((e["running"], e["log"]), (True, ["12:00:00 [info] (hidden), (hidden)"]))
        with open(self.calls) as f:
            self.assertIn(f"svx --enroll -c {conf3}", f.read().splitlines())
        self.assertTrue(os.path.exists(os.path.dirname(settings.SVX_ENROLL_LOG) + "/svxconnect-enroll-3.txt"))
        for n in (1, 2):
            e = self.json_get(f"/api/svxconnect?profile={n}")["enroll"]
            self.assertEqual((e["running"], [line for line in e["log"] if "," in line]), (False, []))
            self.svx_post({"profile": n, "location": "Gent"})
        self.assertIn("takes an auth key", self.svx_post({"profile": 2, "action": "start"}, 400, enroll)["msg"])
        self.svx_post({"profile": 4, "action": "start"}, 404, enroll)
        self.svx_post({"profile": 3, "action": "remove"}, 409, enroll)
        self.svx_post({"profile": 3, "action": "stop"}, path=enroll)
        write(settings.SVX_DIR + "/pki/3/auth-key", f"three.example.org\n{SVX_TYPED_KEYS[1]}\n", 0o600)
        self.svx_post({"profile": 3, "action": "remove"}, path=enroll)
        self.assertEqual({k for k in self.svx_files() if k.startswith("pki")},
                         {k for k in before if k.startswith("pki") and not k.startswith("pki/3")} | {"pki/3/auth-key"})

    def test_what_a_helper_said(self):
        form = {"url": "https://log.example.org", "key": "", "verify_tls": True}
        for path in ("/api/wavelog/test", "/api/wavelog/stations"):
            for key in ("", TYPED_KEY):
                st, data = self.req("POST", path, dict(form, key=key))
                self.assertEqual(st, 502, data)
                self.assertNoSecret(f"{path} with key {key!r}", data)
                self.assertIn(b"station_info/(hidden) not found", data)
        st, data = self.req("POST", "/api/wavelog/sync")
        self.assertNoSecret("Wavelog Sync", data)
        self.assertIn("station_info/(hidden)", json.loads(data)["result"])
        st, data = self.req("POST", "/api/field/update")
        for t in threading.enumerate():
            if t is not threading.main_thread():
                t.join(30)
        st, data = self.get("/api/field", 200)
        self.assertEqual(json.loads(data)["update"]["result"], "error the list server refused (hidden) and (hidden)")
        st, data = self.req("POST", "/api/winlink", {"enabled": True})
        self.assertEqual(st, 500, data)
        self.assertNoSecret("Winlink on, refused", data)
        self.assertIn(b"login (hidden) refused", data)
        st, data = self.get("/api/winlink/logs", 200)
        self.assertIn(b"Pat: login (hidden) / (hidden); wifi (hidden)", data)

    def test_wavelog_helper_itself(self):
        """x6100-wavelog as it is, against a Wavelog stand-in that quotes the request in its errors (the station
        list's path, the version check's body): the helper's own line has the key hidden already"""
        class Echo(http.server.BaseHTTPRequestHandler):
            def answer(self, code, text):
                self.send_response(code)
                self.send_header("Content-Type", "text/plain")
                self.end_headers()
                self.wfile.write(text.encode())

            def do_GET(self):
                self.answer(404, self.path)

            def do_POST(self):
                self.answer(500, self.rfile.read(int(self.headers["Content-Length"])).decode())

            def log_message(self, *a):
                pass

        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Echo)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        url = f"http://127.0.0.1:{server.server_port}"
        conf = os.path.join(settings.FIELD_DIR, "wavelog.conf")
        with open(conf) as f:
            saved = f.read()
        self.addCleanup(write, conf, saved, 0o600)
        write(conf, saved.replace("https://log.example.org", url), 0o600)
        self.addCleanup(setattr, settings, "WAVELOG_CMD", settings.WAVELOG_CMD)
        settings.WAVELOG_CMD = os.path.join(TOP, "rootfs", "usr", "sbin", "x6100-wavelog")
        hiding = mock.patch.object(apps, "hide_secrets", lambda text, *also: text, create=True)
        hiding.start()                                    # the web server's own hiding out of the way
        self.addCleanup(hiding.stop)
        for path, said in (("/api/wavelog/stations", "Wavelog: HTTP 404 /index.php/api/station_info/(hidden)"),
                           ("/api/wavelog/test", 'Wavelog: HTTP 500 {"key": "(hidden)"}')):
            for key in ("", TYPED_KEY):
                st, data = self.req("POST", path, {"url": url, "key": key, "verify_tls": True})
                self.assertEqual(st, 502, data)
                self.assertNoSecret(f"{path} with key {key!r}", data)
                self.assertEqual(json.loads(data)["msg"], said)

    def test_dmr(self):
        """GET: Set or Not set only, the master's words in "On the air" hidden. Save with the password empty: kept, the
        helper not run. A new one: to the helper on its stdin, never on its command line. A new one and Clear: refused.
        Clear: the helper's clear-password. A BrandMeister server, a DMR ID not 7 digits: refused. Test: its line with
        the password hidden"""
        if not hasattr(settings, "DMR_DIR"):
            self.skipTest("a web server from before DMR")
        self.addCleanup(self.write_dmr_password)
        conf = settings.DMR_DIR + "/dmr.conf"
        d = json.loads(self.get("/api/dmr", 200)[1])
        self.assertEqual((d["password_set"], d["hotspot"], d["radio_callsign"], d["network"]),
                         (True, "999000101", "ON6URE", "freedmr"))
        self.assertEqual(d["talkgroups"], [{"tg": 91, "name": "World"}, {"tg": 2062, "name": "Belgium"}])
        self.assertEqual(d["on_air"]["why"], "the master said (hidden)")
        open(self.calls, "w").close()
        st, data = self.req("POST", "/api/dmr", {"password": "", "talkgroups": [{"tg": 91, "name": "World"},
                                                                               {"tg": "9", "name": "Local"}]})
        self.assertEqual(st, 200, data)
        self.assertNoSecret("DMR Save", data)
        with open(self.calls) as f:
            self.assertEqual(f.read(), "")                  # the password kept: the helper not asked
        with open(conf) as f:
            self.assertIn("TALKGROUPS=91 World|9 Local\n", f.read())
        for bad, why in (({"host": "4001.master.BrandMeister.network"}, b"BrandMeister"),
                         ({"dmr_id": "12345"}, b"DMR ID"), ({"ssid": "00"}, b"two, 01 to 99"),
                         ({"password": "new-one-1", "clear_password": True}, b"not both"),
                         ({"options": "TS2=\x01"}, b"Options"), ({"talkgroups": [{"tg": 0}]}, b"Talkgroups"),
                         ({"talkgroups": [{"tg": 91, "name": "a|b"}]}, b"without |")):
            with self.subTest(bad=bad):
                st, data = self.req("POST", "/api/dmr", bad)
                self.assertEqual(st, 400, data)
                self.assertIn(why, data)
        with open(conf) as f:
            self.assertNotIn("brandmeister", f.read().lower())
        st, data = self.req("POST", "/api/dmr", {"password": "brand-new-dmr-pw"})
        self.assertEqual(st, 200, data)
        self.assertNotIn(b"brand-new-dmr-pw", data)
        with open(self.calls) as f:
            calls = f.read()
        self.assertEqual(calls, "dmr set-password\n")        # on its stdin, not its command line
        with open(self.root + "/bin/dmr-stdin") as f:
            self.assertEqual(f.read(), "brand-new-dmr-pw\n")
        st, data = self.req("POST", "/api/dmr", {"clear_password": True})
        self.assertEqual(st, 200, data)
        with open(self.calls) as f:
            self.assertEqual(f.read().split("\n")[-2], "dmr clear-password")
        self.write_dmr_password()
        st, data = self.req("POST", "/api/dmr/test")
        self.assertEqual(st, 200, data)
        self.assertNoSecret("DMR Test", data)
        self.assertEqual(json.loads(data), {"ok": False, "msg": "the master refused (hidden)"})

    @unittest.skipUnless(hasattr(settings, "WG_CONF"), "older web server")
    def test_wireguard(self):
        """The page, boot and the exact commands they hand to fake ip and wg. No network or host keys."""
        from x6100_webserver import wireguard

        def post(action, code=200, **fields):
            st, data = self.req("POST", "/api/wireguard", dict(action=action, **fields))
            self.assertFalse(any(key.encode() in data for key in (WG_PRIVATE, WG_PSK)), "key in response")
            self.assertEqual(st, code, action)
            return json.loads(data)

        calls, inputs = [], []
        fail = False

        def fake_run(args, **kw):
            self.assertFalse(any(key in str(args) for key in (WG_PRIVATE, WG_PSK)), "key in argv")
            self.assertEqual(kw["stderr"], subprocess.DEVNULL)
            self.assertTrue(kw["check"])
            calls.append(args)
            out = ""
            if args[:3] == ("ip", "link", "add"):
                write(settings.WG_FLAGS, "0x0")
            elif args[:3] == ("ip", "link", "set"):
                write(settings.WG_FLAGS, "0x1")
            elif args[:3] == ("ip", "link", "delete"):
                os.remove(settings.WG_FLAGS)
            elif args == (settings.WG_CMD, "setconf", "wg-radio", "/proc/self/fd/0"):
                inputs.append(kw["input"])
                if fail:
                    raise subprocess.CalledProcessError(1, args, stderr=WG_PRIVATE)
            elif args == (settings.WG_CMD, "show", "wg-radio", "latest-handshakes"):
                out = f"{WG_PUBLIC}\t1234567890\n"
            elif args == (settings.WG_CMD, "show", "wg-radio", "fwmark"):
                out = "0xca6c" if (settings.WG_CMD, "set", "wg-radio", "fwmark", "51820") in calls else "off"
            return subprocess.CompletedProcess(args, 0, stdout=out)

        with mock.patch.object(subprocess, "run", fake_run):
            self.get("/wireguard", 200)
            self.assertFalse(self.json_get("/api/wireguard")["enabled"])
            self.assertEqual(apps.hide_secrets(WG_PRIVATE + " " + WG_PSK), "(hidden) (hidden)")
            post("forget")
            post("on", 400)
            wireguard.boot()
            self.assertFalse(calls)
            for bad, line, field in (
                (WG_CONFIG.replace(f"PrivateKey = {WG_PRIVATE}", ""), 1, "PrivateKey"),
                (WG_CONFIG.replace(f"PublicKey = {WG_PUBLIC}", ""), 4, "PublicKey"),
                (WG_CONFIG.replace(WG_PRIVATE, ""), 2, "PrivateKey"),
                (WG_CONFIG.replace(WG_PRIVATE, WG_PRIVATE[:-2]), 2, "PrivateKey"),
                (WG_CONFIG.replace("Address", "PostUp"), 3, "unsupported"),
            ):
                msg = post("save", 400, config=bad)["msg"]
                self.assertIn(f"Line {line} ", msg)
                self.assertIn(field, msg)
            self.assertFalse(os.path.exists(settings.WG_CONF))
            self.assertFalse(post("save", config=WG_CONFIG)["enabled"])
            self.assertEqual(os.stat(settings.WG_CONF).st_mode & 0o777, 0o600)
            with mock.patch.object(settings, "WG_CMD", self.root + "/missing"):
                post("on", 409)
            post("save", 400, config="[Interface]\n")
            wireguard.boot()
            self.assertFalse(calls, "saving or booting while off ran a network command")

            expected = WG_CONFIG.replace("Address = 10.77.0.2/32\n", "")
            fail = True
            post("on", 500)
            self.assertFalse(os.path.exists(settings.WG_FLAGS))
            self.assertFalse(os.path.exists(settings.WG_ENABLED))
            fail = False
            state = post("on")
            self.assertTrue(state["enabled"] and state["up"])
            self.assertEqual(state["handshake"], 1234567890)
            self.assertTrue(inputs == [expected, expected], "setconf got the wrong configuration")
            self.assertIn(("ip", "address", "add", "10.77.0.2/32", "dev", "wg-radio"), calls)
            self.assertIn(("ip", "route", "add", "10.77.0.0/24", "dev", "wg-radio"), calls)
            post("save", 409, config=WG_CONFIG)
            os.remove(settings.WG_FLAGS)  # reboot, only the saved files survive
            wireguard.boot()
            self.assertTrue(len(inputs) == 3 and inputs[-1] == expected, "boot used the wrong configuration")
            self.assertTrue(self.json_get("/api/wireguard")["up"])
            self.assertFalse(post("off")["up"])
            self.assertFalse(any(args[:2] == ("ip", "rule") for args in calls))
            calls.clear()
            wireguard.boot()
            self.assertFalse(calls)

            # Only a default route needs policy rules. Take those same rules back out on Off.
            post("save", config=WG_CONFIG.replace("10.77.0.0/24", "0.0.0.0/0"))
            self.assertTrue(post("on")["up"])
            self.assertIn(("ip", "route", "add", "default", "dev", "wg-radio", "table", "51820"), calls)
            post("off")
            rules = [args[3:] for args in calls if args[:3] == ("ip", "rule", "add")]
            self.assertEqual(len(rules), 2)
            self.assertEqual(rules[::-1], [args[3:] for args in calls if args[:3] == ("ip", "rule", "del")])

    def test_backup_download(self):
        st, data = self.get("/api/backup/download?parts=settings,memories,cluster,tci,qso,cw,voice,bootpic,apps", 200)
        with tarfile.open(fileobj=io.BytesIO(data)) as tf:   # the Zello channels in it, its account and key not
            names = tf.getnames()
        self.assertFalse(any("gma.conf" in name for name in names))
        self.assertIn("zello/channels.txt", names)
        self.assertFalse([n for n in names if "account" in n or n.endswith(".pem")], names)
        if hasattr(settings, "SVX_DIR"):                      # SVXConnect's settings in it, its key and certificate not
            for name in ("svxconnect.conf", "svxconnect-2.conf", "svxconnect-3.conf"):
                self.assertIn("svxconnect/" + name, names)
            self.assertFalse([n for n in names if "pki" in n or n.endswith((".key", ".crt", ".csr", "auth-key"))], names)
        if hasattr(settings, "DMR_DIR"):                      # DMR's settings in it, its hotspot password not
            self.assertIn("dmr/dmr.conf", names)
            self.assertFalse([n for n in names if "password" in n], names)
        st, data = self.req("GET", "/api/backup/download?parts=wifi")
        self.assertEqual(st, 200, data)
        found = [s for s in SECRETS if s.encode() in unpacked(data)]
        self.assertEqual(found, list(WIFI_PSKS))     # the owner's own file: the WiFi passwords in it, as before


if __name__ == "__main__":
    unittest.main()
