# SPDX-License-Identifier: LGPL-2.1-or-later
"""Shared settings for the password-based log uploaders."""
import os
import re


def read(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return dict(line.rstrip("\n").split("=", 1) for line in f if "=" in line)
    except OSError:
        return {}


def write(path, conf):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with os.fdopen(os.open(path + ".tmp", os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w", encoding="utf-8") as f:
        for key, value in conf.items():
            f.write(f"{key}={value}\n")
        f.flush()
        os.fsync(f.fileno())
    os.replace(path + ".tmp", path)


def credentials(body, saved, service):
    user = body.get("username", "")
    password = body.get("password", "")
    if not isinstance(user, str) or not re.fullmatch(r"[^\r\n\x00]{0,128}", user):
        raise ValueError(f"Check the {service} username")
    if not isinstance(password, str) or not re.fullmatch(r"[^\r\n\x00]{0,256}", password):
        raise ValueError(f"Check the {service} password")
    user = user.strip()
    if not password and saved.get("password") and user != saved.get("username"):
        raise ValueError(f"Enter the password for the new {service} username")
    return {"username": user, "password": password or saved.get("password", "")}
