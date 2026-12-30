#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Pack local Natural Earth 50m GeoJSON into coast50.bin (see README.md)."""

import json
import struct
import sys
from pathlib import Path


def paths(source):
    for feature in json.loads(source.read_text(encoding="utf-8"))["features"]:
        geometry = feature["geometry"]
        coords = geometry["coordinates"]
        if geometry["type"] == "LineString":
            yield coords
        elif geometry["type"] in ("MultiLineString", "Polygon"):
            yield from coords
        else:
            raise ValueError(geometry["type"])


def pack(sources):
    data = bytearray()
    for source in sources:
        for path in paths(source):
            points = []
            for lon, lat in path:
                if not (-180 <= lon <= 180 and -90 <= lat <= 90):
                    raise ValueError((lon, lat))
                point = round(lon * 100), round(lat * 100)
                if not points or points[-1] != point:
                    points.append(point)
            # Share the end point so no segment is lost between chunks.
            for start in range(0, len(points) - 1, 127):
                chunk = points[start:start + 128]
                data.extend(struct.pack("<H", len(chunk)))
                for point in chunk:
                    data.extend(struct.pack("<hh", *point))
    if not 0 < len(data) <= 512 * 1024:
        raise ValueError("unexpected coastline size")
    return struct.pack("<4sI", b"NE50", len(data)) + data


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: generate.py ne_50m_coastline.geojson ne_50m_lakes.geojson")
    Path("coast50.bin").write_bytes(pack(map(Path, sys.argv[1:])))
