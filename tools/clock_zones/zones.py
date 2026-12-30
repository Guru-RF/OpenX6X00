#!/usr/bin/env python3
"""Makes src/clock_zones.inc, the time zones Settings > General > DATE / TIME and the first-start guide offer
(src/clock_zones.h). Nothing in it is typed by hand: a zone added, dropped or changed in the time zone database is
in the list after this ran again.

  python3 -I tools/clock_zones/zones.py            # write it from this PC's time zone database
  python3 -I tools/clock_zones/zones.py --check    # write nothing: say what would change, exit 1 when something would

The source is tzdata (/usr/share/zoneinfo, public domain; the PC's own updates bring the new ones): zonenow.tab, one
row for each clock in use from now on, and each zone's own file for its rule (a POSIX TZ string).

The cities in CITIES are offered too, whatever zonenow.tab names for their clock, as the list had them before.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import argparse
import io
import pathlib
import re
import struct
import sys
from datetime import datetime, timedelta, timezone
from zoneinfo import ZoneInfo

ROOT = pathlib.Path(__file__).resolve().parents[2]
ZI = pathlib.Path('/usr/share/zoneinfo')
OUT = ROOT / 'src' / 'clock_zones.inc'

CITIES = ('Pacific/Honolulu America/Anchorage America/Los_Angeles America/Denver America/Chicago America/New_York '
          'America/Sao_Paulo America/Buenos_Aires Europe/London Europe/Lisbon Europe/Rome Europe/Athens '
          'Africa/Johannesburg Europe/Moscow Asia/Kolkata Asia/Singapore Asia/Shanghai Australia/Perth Asia/Seoul '
          'Asia/Tokyo Australia/Brisbane Australia/Sydney Pacific/Auckland').split()

NAME = r'(<[^>]+>|[A-Za-z]{3,})'
RULE = re.compile(NAME + r'([-+]?\d+)(?::(\d+))?(?:' + NAME + r'[^,]*,.+)?')


def posix_tz(name):
    """The rule of a zone from its last change on: the POSIX TZ string that ends its file. tzdata has two forms of
    the same clock, and Linux distributions differ in the one they take: Ireland as summer time in winter
    (IST-1GMT0,M10.5.0,M3.5.0/1) or in summer (GMT0IST,M3.5.0/1,M10.5.0). Always the second here, so the list does
    not depend on the PC it was made on"""
    rule = (ZI / name).read_bytes().rstrip(b'\n').rsplit(b'\n', 1)[-1].decode()
    m = re.fullmatch(NAME + r'([-+]?[\d:]+)' + NAME + r'([-+]?[\d:]+),([^,]+),([^,]+)', rule)
    if not m or minutes(m[4]) >= minutes(m[2]):
        return rule
    std, summer = minutes(m[4]), minutes(m[2])
    return f"{m[3]}{m[4]}{m[1]}{'' if summer == std + 60 else m[2]},{m[6]},{m[5]}"


def minutes(s):
    """A POSIX offset in minutes east of UTC: -5:30 is 330"""
    h, _, m = s.lstrip('+-').partition(':')
    v = int(h) * 60 + int(m or 0)
    return v if s[0] == '-' else -v


def zone_file(name):
    """The rule from the last change on (the POSIX TZ string that ends the file), and whether the next two years have
    a time that rule does not give: a change announced and still to come, or one year unlike the others"""
    rule = posix_tz(name)
    # The rule alone, as a zone file: no changes, one type (UTC), the string at the end
    head = b'TZif2' + bytes(15) + struct.pack('>6l', 0, 0, 0, 0, 1, 4)
    body = struct.pack('>lbb', 0, 0, 0) + b'UTC\0'
    alone = ZoneInfo.from_file(io.BytesIO((head + body) * 2 + b'\n' + rule.encode() + b'\n'))
    with (ZI / name).open('rb') as f:
        zone = ZoneInfo.from_file(f)
    now = datetime.now(timezone.utc)
    days = (now + timedelta(days=d) for d in range(730))
    return rule, any(t.astimezone(zone).utcoffset() != t.astimezone(alone).utcoffset() for t in days)


def coord(s):
    """+DDMM, +DDMMSS, +DDDMM or +DDDMMSS in degrees"""
    d = s[1:]
    deg = 2 if len(d) in (4, 6) else 3
    v = int(d[:deg]) + int(d[deg:deg + 2]) / 60 + int(d[deg + 2:] or 0) / 3600
    return -v if s[0] == '-' else v


def label(name, rule):
    """America/Denver (MST/MDT); a zone without letters of its own by its offset: Asia/Dubai (UTC+4)"""
    std, hours, mins, dst = RULE.fullmatch(rule).groups()
    if std[0] != '<':
        return f'{name} ({std}/{dst})' if dst and dst[0] != '<' else f'{name} ({std})'
    h = int(hours)
    if not h and not mins:
        return f'{name} (UTC)'
    east = h < 0 or (h == 0 and hours[0] == '-')
    return f"{name} (UTC{'+' if east else '-'}{abs(h)}{':' + mins if mins else ''})"


def offset(rule):
    """Minutes east of UTC, without summer time"""
    _, hours, mins, _ = RULE.fullmatch(rule).groups()
    return minutes(f'{hours}:{mins or 0}')


def version():
    first = (ZI / 'tzdata.zi').read_text().split('\n', 1)[0]
    return first.split()[-1] if first.startswith('# version ') else '?'


def make():
    places = {}
    for tab in ('zone.tab', 'zonenow.tab'):
        rows = [l.split('\t') for l in (ZI / tab).read_text().splitlines() if l and l[0] != '#']
        for r in rows:
            i = max(r[1].rfind('+'), r[1].rfind('-'))
            places[r[2]] = (coord(r[1][:i]), coord(r[1][i:]))
    now = [r[2] for r in rows]                              # zonenow.tab's
    places['America/Buenos_Aires'] = places['America/Argentina/Buenos_Aires']

    rules, ahead = {}, []
    for name in CITIES + now:
        rules[name], more = zone_file(name)
        if more:
            ahead.append(name)
    # A clock zonenow.tab names by another city than ours is in the list once, by ours
    ours = {rules[n] for n in CITIES}
    names = CITIES + [n for n in now if n not in CITIES and rules[n] not in ours]
    names.sort(key=lambda n: (offset(rules[n]), places[n][1]))

    out = ['/* Made by tools/clock_zones/zones.py: not edited by hand. tzdata ' + version() + ' (public domain) */',
           '    { "UTC", "UTC", "UTC0", 0.00f, 0.00f },']
    for n in names:
        out.append(f'    {{ "{n}", "{label(n, rules[n])}", "{rules[n]}", {places[n][0]:.2f}f, {places[n][1]:.2f}f }},')
    return '\n'.join(out) + '\n', ahead


def rows_of(text):
    return {l.split('"')[1]: l.split('"')[5] for l in text.splitlines() if l.startswith('    {')}


def main():
    ap = argparse.ArgumentParser(description='The time zones the radio offers, from the time zone database')
    ap.add_argument('--check', action='store_true', help='write nothing; exit 1 when the list is out of date')
    args = ap.parse_args()
    text, ahead = make()
    old, new = rows_of(OUT.read_text() if OUT.exists() else ''), rows_of(text)
    for n in sorted(set(old) | set(new)):
        if old.get(n) != new.get(n):
            print(f"{n}: {old.get(n, 'not in the list')} -> {new.get(n, 'not in the list')}")
    if ahead:
        print('The rule alone is not right yet in the next two years, run this again later: ' + ', '.join(ahead))
    if not args.check:
        OUT.write_text(text)
    print(f"tzdata {version()}: {len(new)} zones, {'up to date' if old == new else 'changed'}")
    return 1 if args.check and old != new else 0


if __name__ == '__main__':
    sys.exit(main())
