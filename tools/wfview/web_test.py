# SPDX-License-Identifier: LGPL-2.1-or-later
"""The configurator through Bottle, in a temporary data directory."""
import io
import json
from pathlib import Path
import sys
import tempfile
from wsgiref.util import setup_testing_defaults

sys.path.insert(0, str(Path("../../webserver/src").resolve()))
from x6100_webserver import apps, config_pages, settings


def request(data=None, path="/api/wfview", expected=200):
    body = json.dumps(data).encode() if data is not None else b""
    env = {"REQUEST_METHOD": "POST" if body else "GET", "PATH_INFO": path, "HTTP_HOST": "192.168.1.10",
           "CONTENT_TYPE": "application/json", "CONTENT_LENGTH": str(len(body)), "wsgi.input": io.BytesIO(body)}
    setup_testing_defaults(env)
    status = []
    out = b"".join(apps.app(env, lambda s, h, exc=None: status.append(int(s.split()[0]))))
    assert status == [expected], (status, out)
    assert b"synthetic-pass1" not in out
    return json.loads(out) if path.startswith("/api/") else out


with tempfile.TemporaryDirectory() as tmp:
    settings.FILEBROWSER_PATH = tmp
    settings.WFVIEW_CONF = tmp + "/wfview.conf"
    settings.DB_PATH = tmp + "/params.db"
    page = request(path="/wfview")
    assert b'role="switch"' in page and b'type="password"' in page
    assert request() == {"enabled": False, "user": "", "password_set": False}
    for bad in ("", "short", "a" * 17, "bad\nlogin", "not ascii é"):
        request(dict(enabled=True, user="bench", password=bad), expected=400)
    assert request(dict(enabled=True, user="bench", password="synthetic-pass1"))["enabled"]
    assert request() == {"enabled": True, "user": "bench", "password_set": True}
    assert config_pages.secret_file(settings.WFVIEW_CONF)
    assert apps.backup_member("wfview.conf") is None
    request(path="/files/wfview.conf", expected=403)
    assert not request(dict(enabled=False, password=""))["enabled"]
    assert request(dict(enabled=True))["enabled"]
    assert Path(settings.WFVIEW_CONF).read_text() == "enabled=1\nuser=bench\npassword=synthetic-pass1\n"
    print("wfview page and API, validation, saved password, hidden from Files")
