# SPDX-License-Identifier: LGPL-2.1-or-later
"""Custom waterfall labels. The GUI owns the list and the settings writes."""
import csv
import io
import re

LIMIT = 32
COLOURS = ("Yellow", "Green", "Orange", "Pink", "Blue", "White")
HEADER = ["frequency_hz", "name", "region", "colour"]


def check(rows):
    """Check before forwarding to the GUI, including strings cJSON would cut at NUL."""
    if not isinstance(rows, list) or len(rows) > LIMIT:
        raise ValueError(f"Use a list of up to {LIMIT} markers")
    seen = set()
    for i, row in enumerate(rows, 1):
        if not isinstance(row, list) or len(row) != 4:
            raise ValueError(f"Row {i} needs four fields")
        hz, name, region, colour = row
        if type(hz) is not int or not 1 <= hz <= 2_147_483_647:
            raise ValueError(f"Row {i} needs a positive whole frequency in Hz")
        if (not isinstance(name, str) or not name or not name.isprintable() or
                name.strip() != name or name[0] in '=+-@' or len(name.encode()) > 24):
            raise ValueError(f"Row {i} needs a printable name of 1–24 UTF-8 bytes. "
                             "Trim spaces and avoid = + - @ at the start")
        if type(region) is not int or region not in range(4) or type(colour) is not int or colour not in range(len(COLOURS)):
            raise ValueError(f"Row {i} has an unknown region or colour")
        for r in (region,) if region else (1, 2, 3):
            if (hz, r) in seen:
                raise ValueError(f"Row {i} duplicates {hz} Hz in Region {r}")
            seen.add((hz, r))
    return rows


def visible(rows, region):
    """Region zero on a row means explicitly shared with all regions."""
    return [row for row in rows if row[2] in (0, region)]


def replace_visible(rows, region, edited):
    """Keep the other regions and preserve the original order on a no-op save."""
    if any(row[2] not in (0, region) for row in check(edited)):
        raise ValueError("Choose the active region or All regions")
    pending = iter(edited)
    merged = []
    for row in rows:
        if row[2] in (0, region):
            row = next(pending, None)
        if row is not None:
            merged.append(row)
    merged.extend(pending)
    return check(merged)


def from_csv(text):
    if not isinstance(text, str) or len(text.encode()) > 8192:
        raise ValueError("CSV must be at most 8 KiB")
    try:
        reader = csv.reader(io.StringIO(text.removeprefix("\ufeff"), newline=""), strict=True)
        if next(reader, None) != HEADER:
            raise ValueError("Expected the header " + ",".join(HEADER))
        rows = []
        for fields in reader:
            if not fields:
                continue
            if len(fields) != 4 or not re.fullmatch(r"[0-9]{1,10}", fields[0]):
                raise ValueError(f"Invalid fields on CSV line {reader.line_num}")
            hz, name, region, colour = fields
            if region not in ("All", "1", "2", "3") or colour not in COLOURS:
                raise ValueError(f"Unknown region or colour on CSV line {reader.line_num}")
            rows.append([int(hz), name, 0 if region == "All" else int(region), COLOURS.index(colour)])
    except csv.Error as exc:
        raise ValueError("Invalid CSV quoting") from exc
    if not rows:
        raise ValueError("No markers to import")
    return check(rows)


def to_csv(rows):
    out = io.StringIO(newline="")
    writer = csv.writer(out)
    writer.writerow(HEADER)
    for hz, name, region, colour in check(rows):
        writer.writerow([hz, name, region or "All", COLOURS[colour]])
    return out.getvalue()
