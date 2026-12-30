# Optional coastlines and lakes

Copy [coast50.bin](coast50.bin) (314 KiB) to the top level of the DATA
partition, `/mnt/coast50.bin` on the radio. For the host GUI use its data
directory, normally `build-host/data/`. Reopen the map or change the zoom
to redraw the base layer. Remove the file to use the built-in map everywhere.

Live Map, Log Map, JS8 and DMR use the extra detail from 4×, including
automatic zoom. At 1× and 2× the radio draws the built-in 110m coastline
without opening the file. Propagation only has the world view.

The southern North Sea at 16×, centred on 52° N, 5° E. The top canvas uses
the built-in points and the bottom one uses the file.

![The outline of the English Channel and the Dutch coast with the islands and lakes visible below](comparison.png)

## Offline host test

Run `make -C tools/coast` from the repository root. The test records the
lines sent to the canvas in a temporary DATA directory. It checks the
original paths, the switch at 4×, coastline and lake segments at 16×,
coasts on both sides of the date line, and
fallback after removal, truncation or a malformed chunk. It needs a C
compiler and Make. No download, LVGL build or radio is needed.

## Rebuilding the file

The input is public-domain [Natural Earth 1:50m physical data](https://www.naturalearthdata.com/downloads/50m-physical-vectors/)
from the v5.1.2 repository tag. Save the two GeoJSON files locally and
run the packer with Python 3. It uses only the standard library.

- [ne_50m_coastline.geojson](https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_50m_coastline.geojson)
- [ne_50m_lakes.geojson](https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/ne_50m_lakes.geojson)

```sh
cd tools/coast
python3 -I generate.py /path/to/ne_50m_coastline.geojson /path/to/ne_50m_lakes.geojson
```

The file starts with `NE50` and a 32-bit unsigned payload size in bytes
(up to 512 KiB). Each chunk has a 16-bit unsigned point count (2–128)
followed by signed 16-bit longitude and latitude pairs in hundredths of
a degree. All integers are little endian. Consecutive chunks of the same
line share an endpoint. Only the source geometry closes a ring, so open
coastlines at the date line stay open.
