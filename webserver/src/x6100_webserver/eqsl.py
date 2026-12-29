# SPDX-License-Identifier: LGPL-2.1-or-later
"""Operating > eQSL. Only this page writes eqsl.conf, only x6100-eqsl contacts eQSL.cc."""
import json
import os
import re
import subprocess
import threading
import time

import bottle

from . import apps, log_account, settings

lock = threading.Lock()


def read():
    return log_account.read(apps.field_path("eqsl.conf"))


def form(body, saved):
    auth = log_account.credentials(body, saved, "eQSL")
    enabled = body.get("enabled") is True
    auto = body.get("auto") is True
    if enabled and not (auth["username"] and auth["password"]):
        raise ValueError("Enter the eQSL username and password to switch on uploads")
    since = saved.get("since", "0")
    if enabled and saved.get("enabled") != "1":
        since = str(int(time.time()))
    conf = {"enabled": str(int(enabled)), "since": since, **auth, "auto": str(int(auto))}
    nickname = body.get("nickname", "")
    if not isinstance(nickname, str) or not re.fullmatch(r"[^<>\x00-\x1f]{0,128}", nickname):
        raise ValueError("Check the QTH nickname")
    conf["nickname"] = nickname
    stations = body.get("stations", "")
    if not isinstance(stations, str) or len(stations) > 4096:
        raise ValueError("Check the callsign list")
    for line in stations.splitlines():
        if not line.strip():
            continue
        call, _, nickname = line.partition("=")
        call, nickname = call.strip().upper(), nickname.strip()
        if not re.fullmatch(r"[A-Z0-9/]{1,32}", call) or not re.fullmatch(r"[^<>\x00-\x1f]{1,128}", nickname):
            raise ValueError("Use one callsign=nickname per line")
        if "qth." + call in conf:
            raise ValueError("Use each callsign only once")
        conf["qth." + call] = nickname
    if auto and enabled and not stations.strip():
        raise ValueError("Enter a callsign and QTH nickname")
    return conf


def run(cmd, auth=None):
    try:
        reply = subprocess.run([settings.EQSL_CMD, cmd], input=json.dumps(auth) if auth else "",
                               env=dict(os.environ, X6100_FIELD_DIR=settings.FIELD_DIR),
                               capture_output=True, text=True, timeout=40 if auth else 330)
    except subprocess.TimeoutExpired:
        return "error eQSL: timed out"
    except (OSError, UnicodeError):
        return "error eQSL: helper unavailable"
    return apps.hide_secrets(reply.stdout.strip(), (auth or {}).get("password")) or "error eQSL: no answer"


@apps.app.get("/eqsl")
def page():
    return bottle.template("eqsl")


@apps.app.get("/api/eqsl")
def state():
    conf = read()
    last = apps.wavelog_json("eqsl.state", {}).get("last")
    result = last.get("result") if isinstance(last, dict) else None
    return {"enabled": conf.get("enabled") == "1", "username": conf.get("username", ""),
            "password": bool(conf.get("password")), "auto": conf.get("auto") == "1",
            "nickname": conf.get("nickname", ""),
            "stations": "\n".join(f"{k[4:]}={v}" for k, v in conf.items() if k.startswith("qth.")),
            "queue": len(apps.wavelog_json("eqsl.queue", [])),
            "last": apps.hide_secrets(result) if isinstance(result, str) else ""}


@apps.app.post("/api/eqsl")
def save():
    body = bottle.request.json
    if not isinstance(body, dict):
        return apps.api_error(400, "Invalid eQSL settings")
    with lock:
        conf = read()
        if body.get("remove") is True:
            conf.pop("password", None)
            conf["enabled"] = "0"
        else:
            try:
                conf = form(body, conf)
            except ValueError as e:
                return apps.api_error(400, str(e))
        try:
            log_account.write(apps.field_path("eqsl.conf"), conf)
        except OSError:
            return apps.api_error(500, "Cannot save eQSL settings on the SD card")
    if conf["enabled"] == "1":
        threading.Thread(target=run, args=("sync",), daemon=True).start()
    return state()


@apps.app.post("/api/eqsl/test")
def test():
    body = bottle.request.json
    if not isinstance(body, dict):
        return apps.api_error(400, "Invalid eQSL settings")
    try:
        auth = log_account.credentials(body, read(), "eQSL")
    except ValueError as e:
        return apps.api_error(400, str(e))
    if not (auth["username"] and auth["password"]):
        return apps.api_error(400, "Enter the eQSL username and password")
    result = run("test", auth)
    if not result.startswith("ok "):
        return apps.api_error(502, result.partition(" ")[2])
    return {"ok": True}


@apps.app.post("/api/eqsl/sync")
def sync():
    result = run("sync")
    return dict(state(), result=result)
