#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Stand-in for the web server in units_live_test.py, run inside host_shots' sandbox (--serve): Units set on the GUI's
own socket (/tmp/x6100_cfg.sock, disp_set as /api/display sends it) while an app is open. It waits for the driver's
shots (each writes /tmp/screen.raw): after the first Units goes to US (2), after the second to Metric (1). What the
GUI answered goes to /tmp/sock.log."""
import json, os, socket, time

def ask(cmd):
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(5)
    s.connect("/tmp/x6100_cfg.sock")
    s.sendall(json.dumps(cmd).encode() + b"\n")
    r = b""
    while not r.endswith(b"\n"):
        c = s.recv(65536)
        if not c:
            break
        r += c
    s.close()
    return r.decode(errors="replace").strip()

def stamp():
    try:
        return os.stat("/tmp/screen.raw").st_mtime_ns
    except OSError:
        return 0

end = time.time() + 240
for val in (2, 1):
    seen = stamp()
    while stamp() == seen and time.time() < end:
        time.sleep(0.1)
    time.sleep(1.0)     # the shot written and taken by the driver
    try:
        r = ask({"cmd": "disp_set", "text": "units", "val": val})
    except OSError as e:
        r = repr(e)
    with open("/tmp/sock.log", "a") as f:
        f.write("units %d -> %s\n" % (val, r[:120]))
