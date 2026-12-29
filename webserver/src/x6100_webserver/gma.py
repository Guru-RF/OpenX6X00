# SPDX-License-Identifier: LGPL-2.1-or-later
"""Field Ops > Setup. Credentials persist, permission to live log lasts one session."""
import os
import threading
import time

import bottle

from . import apps, log_account, settings

lock = threading.Lock()


def read():
    return log_account.read(apps.field_path("gma.conf"))


def software_id():
    # LOGC identifies the application. Never substitute the example from the API documentation.
    try:
        with open(settings.GMA_LOGC, encoding="ascii") as f:
            value = f.read().strip()
    except (OSError, UnicodeError):
        return ""
    return value if value.isdigit() else ""


@apps.app.get("/api/field/gma")
def state():
    bottle.response.set_header("Cache-Control", "no-store")
    auth = read()
    last = apps.wavelog_json("gma.state", {}).get("last")
    result = last.get("result") if isinstance(last, dict) else None
    return {"enabled": log_account.read(settings.GMA_LIVE).get("enabled") == "1",
            "ready": bool(software_id()), "username": auth.get("username", ""),
            "password": bool(auth.get("password")), "queue": len(apps.wavelog_json("gma.queue", [])),
            "last": apps.hide_secrets(result) if isinstance(result, str) else ""}


@apps.app.post("/api/field/gma")
def save():
    body = bottle.request.json
    if not isinstance(body, dict):
        return apps.api_error(400, "Invalid GMA settings")
    with lock:
        saved = read()
        enabled = body.get("enabled") is True and body.get("remove") is not True
        if body.get("remove") is True:
            auth = {"username": saved.get("username", "")}
        else:
            try:
                auth = log_account.credentials(body, saved, "GMA")
            except ValueError as e:
                return apps.api_error(400, str(e))
        logc = software_id()
        if enabled and not logc:
            return apps.api_error(400, "GMA has to assign OpenX6X00 a software ID first")
        if enabled and not (auth["username"] and auth["password"]):
            return apps.api_error(400, "Enter the GMA username and password")
        live = log_account.read(settings.GMA_LIVE)
        try:
            if not enabled or auth != saved:
                try:
                    os.unlink(settings.GMA_LIVE)
                except FileNotFoundError:
                    pass
            if auth != saved:
                log_account.write(apps.field_path("gma.conf"), auth)
            if enabled:
                since = live.get("since") if live.get("enabled") == "1" else None
                log_account.write(settings.GMA_LIVE, {"enabled": 1, "since": since or int(time.time()), "logc": logc})
        except OSError:
            return apps.api_error(500, "Cannot save GMA settings")
    return state()
