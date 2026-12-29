# SPDX-License-Identifier: LGPL-2.1-or-later
"""Read the automatic upload helpers' files only when the operator opens QSO uploads.
No sync, no locks and no scan of the logs (a logged QSO need not have been queued).
"""

import hashlib
import json
import re

import bottle

from . import apps


PAGE_SIZE = 50
# Only these exact comments of x6100-qrz identify a particular refusal. Older comments
# may contain arbitrary server text, even ADIF tags. Never copy them into the page.
QRZ_WHY = (b"the date is outside the logbook's range", b"the station callsign is not this logbook's")
QRZ_DONE = {"ok": ("Sent", ""), "dupe": ("Sent", "was already there"),
            "refused": ("Refused", "QRZ refused it"), "unconfirmed": ("Unconfirmed", "")}


def mapping(value):
    return value if isinstance(value, dict) else {}


def records(name):
    """Complete ADIF records only. Wavelog appends without a header, QRZ with a dated comment."""
    try:
        with open(apps.field_path(name), "rb") as f:
            data = f.read()
    except OSError:
        return
    if name.startswith("qrz."):
        # Remove comments before splitting on tags. Only a fixed phrase can survive.
        def reason(m):
            why = m[1].strip().partition(b"QRZ refused it: ")[2]
            return why if why in QRZ_WHY else b""

        data = re.sub(rb"(?m)^[ \t]*#(.*)$", reason, data)
    for rec in apps.adif_split(data)[1][:-1]:
        try:
            fields = apps.adif_fields(rec)
        except ValueError:
            continue
        if fields.get("call"):
            comment = rec.lstrip().partition(b"\n")[0].strip()
            yield fields, comment.decode() if comment in QRZ_WHY else ""


def qso(fields):
    """x6100-wavelog's six-part key. x6100-qrz omits the mode, even after an edit."""
    return tuple(s.strip().upper() for s in (
        fields.get("call", ""), fields.get("qso_date", ""), (fields.get("time_on", "") + "00")[:6],
        fields.get("band", ""), fields.get("submode") or fields.get("mode", ""),
        fields.get("station_callsign") or fields.get("operator", "")))


def queued(item, qrz=False):
    adif = item.get("adif")
    if isinstance(adif, str):
        try:
            fields = apps.adif_fields(adif.encode())
            if fields.get("call"):
                return qso(fields)
        except ValueError:
            pass
    key = item.get("key")
    if isinstance(key, str):
        parts = key.split("|")
        if parts[0] and len(parts) == (5 if qrz else 6):
            if qrz:
                parts.insert(4, "")
            return tuple(parts)


def old_key(parts):
    call, date, time, band, mode, _ = parts
    return call, date, time[:4], band, mode


def wavelog_rows(service="wavelog"):
    state = apps.wavelog_json(service + ".state", {})
    sent = mapping(state.get("sent"))
    revs = mapping(state.get("revs"))
    taken = state.get("taken")
    taken = taken if isinstance(taken, list) else []
    rows = {}
    # Each modern key also appears under a rollback alias (minute, no station).
    # Keep genuinely old entries, without inventing a station or seconds for them.
    aliases = set()
    for key in sent:
        parts = tuple(key.split("|"))
        if len(parts) == 6 and parts[0]:
            rows[parts] = ("Sent", "")
            aliases.add(old_key(parts))
    for fields, _ in records(service + ".failed.adi"):
        parts = qso(fields)
        aliases.add(old_key(parts))
        # mark_sent records refusals too. An edited QSO can have gone through since.
        if service in ("eqsl", "gma") and parts in rows:   # only accepted QSOs enter sent
            continue
        history = revs.get("|".join(parts))
        if parts in rows and isinstance(history, list) and len(history) > 1:
            rev = hashlib.sha1(json.dumps(sorted(fields.items())).encode()).hexdigest()[:12]
            if rev in history[:-1] and rev != history[-1]:
                continue
        # Taken since, and longer ago than x6100-wavelog remembers what it sent
        elif parts not in rows and "|".join(parts) in taken:
            continue
        rows[parts] = ("Refused", "")
    for item in apps.wavelog_json(service + ".queue", []):
        parts = queued(mapping(item))
        if parts:
            aliases.add(old_key(parts))
            rows[parts] = ("Waiting", "")
    for key in sent:
        parts = tuple(key.split("|"))
        if len(parts) == 5 and parts[0] and parts not in aliases:
            rows[parts + ("",)] = ("Sent", "")
    return rows


def notes():
    """The GUI's notes before x6100-qrz has taken them into the queue."""
    try:
        with open(apps.field_path("qrz.outbox"), "rb") as f:
            for line in f:
                try:
                    note = mapping(json.loads(line))
                except (ValueError, RecursionError):
                    continue
                if note.get("v") == 1 and note.get("id") and note.get("adif"):
                    yield note
    except OSError:
        pass


def qrz_rows():
    state = apps.wavelog_json("qrz.state", {})
    last = mapping(state.get("last")).get("result") if state.get("v") == 2 else None
    # A refused key leaves the station's QSOs waiting. Match only the helper's
    # wording and never use the result line itself as the explanation.
    held = mapping(state.get("hold"))
    last_key = re.match(r"error QRZ: key refused for ([^ ,]+)(?: |,|$)", last) if isinstance(last, str) else None
    rows = {}

    def add(parts, status, note=""):
        key = parts[:4] + parts[5:]   # no mode in the QRZ key
        if status != "Waiting" or key not in rows:
            rows[key] = (parts, (status, note))

    enabled, gen = apps.qrz_auto_read()
    queue = apps.wavelog_json("qrz.queue", [])
    queue.extend(notes())
    for item in queue:
        item = mapping(item)
        parts = queued(item, qrz=True)
        if not parts:
            continue
        if item.get("tried") or item.get("unknown"):
            add(parts, "Unconfirmed")
        elif not item.get("gen") or (enabled and item["gen"] == gen):
            station = parts[-1]
            why = ""
            if station in held:
                why = f"{station} is held after refusals"
            elif item.get("why") == "key" or (last_key and last_key[1] == station):
                why = f"key refused for {station}"
            add(parts, "Waiting", why)

    # done is saved before the queue entry disappears. It also outlives the
    # outbox note if power failed during the handover.
    for name, result in mapping(state.get("done")).items():
        parts = tuple(name.split("|"))
        how = mapping(result).get("how")
        if len(parts) == 5 and parts[0] and isinstance(how, str) and how in QRZ_DONE:
            add(parts[:4] + ("", parts[4]), *QRZ_DONE[how])
    for fields, why in records("qrz.failed.adi"):
        add(qso(fields), "Refused", why or "QRZ refused it")
    for fields, _ in records("qrz.unconfirmed.adi"):
        add(qso(fields), "Unconfirmed")
    return dict(rows.values())


def page(name, rows):
    ordered = sorted(rows, key=lambda p: (p[1], p[2], p[0]), reverse=True)
    total = len(rows)
    pages = max(1, (total + PAGE_SIZE - 1) // PAGE_SIZE)
    try:
        number = max(1, min(pages, int(bottle.request.query.get(name, "1"))))
    except ValueError:
        number = 1
    start = (number - 1) * PAGE_SIZE
    counts = {s: 0 for s in ("Waiting", "Sent", "Refused", "Unconfirmed")}
    for status, _ in rows.values():
        counts[status] += 1
    return {"name": name, "counts": counts, "number": number, "pages": pages,
            "rows": [(p, *rows[p]) for p in ordered[start:start + PAGE_SIZE]]}


@apps.app.get("/uploads")
def uploads():
    services = [page("wavelog", wavelog_rows()), page("eqsl", wavelog_rows("eqsl")),
                page("gma", wavelog_rows("gma")), page("qrz", qrz_rows())]
    return bottle.template("uploads", services=services, hide=apps.secret_hider())
