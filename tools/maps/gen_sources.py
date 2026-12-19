#!/usr/bin/env python3
"""Makes rootfs/usr/share/x6100/field/maps_sources.json, the aerial photos x6100-maps downloads (the MAPS tile of
Field Ops): each country's or region's open service, the area it covers, and EOX's satellite picture of the world
for the rest.

  python3 -I tools/maps/gen_sources.py NE_ADMIN0.geojson NE_ADMIN1.geojson

The areas are Natural Earth's (public domain, naturalearthdata.com, 10 m admin 0 and admin 1, v5.1.2):
the borders simplified to some 1 km and widened by 2 km, so that a tile on a border tries the country's
service too; x6100-maps takes the next source for a tile a service sends empty (x6100-tilemix "blank").
The services were each tried from a Pi on 2026-12-05 (a tile at z13, z15 and z17, HTTP 200 and a picture on it).
Those that are only community relays of OpenStreetMap's editors are left out: EOX there.
In order of their areas, the smallest first (a region before its country, Luxembourg before France): the first
that covers a tile and sends a picture wins. "kb": what a tile weighs downloaded, for the radio's estimate (the
services that send PNG, some 170 kB).

Which the radio may download from (x6100-maps bulk_ok): a source in BULK, with the https URL of its provider's own
document that allows its tiles to be downloaded in bulk, and none for non-commercial use only ("nc"). A licence on the
pictures (CC BY, dl-de, Etalab) says nothing of their server's use. The terms read on 2026-12-19 (#506) gave no such
document: EOX's picture is for non-commercial use, swisstopo sends offline use to its download service, basemap.at
offers its offline products as files, IGN (France, Spain) say nothing of bulk downloads from their tile services; the
others are not checked. So BULK is empty and the radio downloads nothing: the sources stay listed for their names,
areas and credits. A source goes into BULK only with that document read and its URL here.

SPDX-License-Identifier: LGPL-2.1-or-later
"""
import json
import os
import sys

WMS = "{minx},{miny},{maxx},{maxy}"     # EPSG:3857 metres, 256 x 256 px
IGN = ("https://data.geopf.fr/wmts?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER={layer}&STYLE=normal"
       "&TILEMATRIXSET=PM&TILEMATRIX={z}&TILEROW={y}&TILECOL={x}&FORMAT={fmt}")
IT_PCN = ("http://wms.pcn.minambiente.it/ogc?map=/ms_ogc/WMS_v1.3/raster/ortofoto_colore_12.map&SERVICE=WMS"
          "&VERSION=1.3.0&REQUEST=GetMap&LAYERS=OI.ORTOIMMAGINI.2012.{utm}&STYLES=&CRS=EPSG:3857&BBOX=" + WMS
          + "&WIDTH=256&HEIGHT=256&FORMAT=image/jpeg")


def wms13(base, layers, fmt="image/jpeg", extra=""):
    return (base + ("&" if "?" in base else "?") + "SERVICE=WMS&VERSION=1.3.0&REQUEST=GetMap&LAYERS=" + layers
            + "&STYLES=&CRS=EPSG:3857&BBOX=" + WMS + "&WIDTH=256&HEIGHT=256&FORMAT=" + fmt + extra)


# id, the name the radio shows, its credit, the area (admin 0 codes, or admin 1 iso_3166_2 codes), the URL, the
# levels it has (the radio's are 13, 15 and 17), the roads layer over it (France only)
SOURCES = [
    ("BE-BRU", "UrbIS (Brussels)", "(c) UrbIS CIRB", {"a1": ["BE-BRU"]},
     wms13("https://geoservices-grid.irisnet.be/geoserver/urbisgrid/ows", "Ortho", "image/png", "&TRANSPARENT=true")),
    ("BE-VLA", "Digitaal Vlaanderen", "(c) Digitaal Vlaanderen", {"a1": ["BE-VWV", "BE-VOV", "BE-VAN", "BE-VLI", "BE-VBR"]},
     "https://geo.api.vlaanderen.be/OMW/wmts?SERVICE=WMTS&REQUEST=GetTile&VERSION=1.0.0&LAYER=omwrgb26vl&STYLE="
     "&TILEMATRIXSET=GoogleMapsVL&TILEMATRIX={z}&TILEROW={y}&TILECOL={x}&FORMAT=image/png"),
    ("BE-WAL", "SPW Wallonie", "(c) SPW", {"a1": ["BE-WHT", "BE-WNA", "BE-WLX", "BE-WLG", "BE-WBR"]},
     "https://geoservices.wallonie.be/arcgis/rest/services/IMAGERIE/ORTHO_LAST/MapServer/export?bbox=" + WMS
     + "&bboxSR=3857&imageSR=3857&size=256,256&format=jpg&f=image"),
    ("DE-BY", "Bayern DOP", "(c) Bayerische Vermessungsverwaltung", {"a1": ["DE-BY"]},
     "https://wmtsod1.bayernwolke.de/wmts/by_dop/smerc/{z}/{x}/{y}"),
    ("DE-NW", "NRW DOP", "(c) Geobasis NRW, dl-de/zero-2-0", {"a1": ["DE-NW"]},
     "https://www.wmts.nrw.de/geobasis/wmts_nw_dop/tiles/nw_dop/EPSG_3857_16/{zz}/{x}/{y}"),
    ("DE-NI", "LGLN DOP", "(c) LGLN, CC BY 4.0", {"a1": ["DE-NI"]},
     "https://opendata.lgln.niedersachsen.de/doorman/noauth/dop_wms?SERVICE=WMS&VERSION=1.1.1&REQUEST=GetMap"
     "&LAYERS=ni_dop20&STYLES=&SRS=EPSG:3857&BBOX=" + WMS + "&WIDTH=256&HEIGHT=256&FORMAT=image/jpeg"),
    ("DE-RP", "RLP DOP20", "(c) GeoBasis-DE / LVermGeoRP, dl-de/by-2-0", {"a1": ["DE-RP"]},
     wms13("https://geo4.service24.rlp.de/wms/rp_dop20.fcgi", "rp_dop20", "image/png", "&TRANSPARENT=TRUE")),
    ("DE-SL", "Saarland DOP20", "(c) GeoBasis DE/LVGL-SL, dl-de/by-2-0", {"a1": ["DE-SL"]},
     wms13("https://geoportal.saarland.de/freewms/truedop", "sl_dop20_rgb", "image/png", "&TRANSPARENT=TRUE")),
    ("DE-BB", "Berlin-Brandenburg DOP20", "(c) GeoBasis-DE/LGB, dl-de/by-2-0", {"a1": ["DE-BB", "DE-BE"]},
     wms13("https://isk.geobasis-bb.de/mapproxy/dop20c/service/wms", "bebb_dop20c", "image/png", "&TRANSPARENT=TRUE")),
    ("DE-SN", "Sachsen DOP", "(c) GeoSN, dl-de/by-2-0", {"a1": ["DE-SN"]},
     wms13("https://geodienste.sachsen.de/wms_geosn_dop-rgb/guest", "sn_dop_020")),
    ("DE-HH", "Hamburg DOP20", "(c) FHH, LGV", {"a1": ["DE-HH"]},
     wms13("https://geodienste.hamburg.de/wms_dop_zeitreihe_unbelaubt", "dop_zeitreihe_unbelaubt")),
    ("DE-MV", "MV DOP20", "(c) GeoBasis-DE/M-V, CC BY 4.0", {"a1": ["DE-MV"]},
     wms13("https://www.geodaten-mv.de/dienste/adv_dop", "mv_dop", "image/png", "&TRANSPARENT=TRUE")),
    ("DE-TH", "Thueringen DOP20", "(c) GDI-Th, dl-de/by-2-0", {"a1": ["DE-TH"]},
     wms13("https://www.geoproxy.geoportal-th.de/geoproxy/services/DOP", "th_dop", "image/png", "&TRANSPARENT=TRUE")),
    ("IT-BZ", "Suedtirol 2023", "(c) Provincia di Bolzano", {"a1": ["IT-BZ"]},
     wms13("https://geoservices.buergernetz.bz.it/mapproxy/p_bz-Orthoimagery/wms", "Aerial-2023-RGB")),
    ("FR", "IGN", "IGN, Etalab 2.0", {"a0": ["FRA"]},
     IGN.replace("{layer}", "ORTHOIMAGERY.ORTHOPHOTOS").replace("{fmt}", "image/jpeg"),
     IGN.replace("{layer}", "TRANSPORTNETWORKS.ROADS").replace("{fmt}", "image/png")),
    ("CH", "swisstopo", "(c) swisstopo", {"a0": ["CHE", "LIE"]},
     "https://wmts.geo.admin.ch/1.0.0/ch.swisstopo.swissimage/default/current/3857/{z}/{x}/{y}.jpeg"),
    ("LU", "geoportail.lu", "(c) geoportail.lu", {"a0": ["LUX"]},
     "https://wmts1.geoportail.lu/opendata/wmts/ortho_latest/GLOBAL_WEBMERCATOR_4_V3/{z}/{x}/{y}.jpeg"),
    ("NL", "PDOK", "PDOK", {"a0": ["NLD"]},
     "https://service.pdok.nl/hwh/luchtfotorgb/wmts/v1_0/Actueel_orthoHR/EPSG:3857/{z}/{x}/{y}.jpeg"),
    ("AT", "basemap.at", "basemap.at, CC BY 4.0", {"a0": ["AUT"]},
     "https://mapsneu.wien.gv.at/basemap/bmaporthofoto30cm/normal/google3857/{z}/{y}/{x}.jpeg"),
    ("ES", "IGN Espana PNOA", "PNOA (c) IGN Espana, CC BY 4.0", {"a0": ["ESP", "AND"]},
     "https://www.ign.es/wmts/pnoa-ma?service=WMTS&request=GetTile&version=1.0.0&layer=OI.OrthoimageCoverage"
     "&style=default&tilematrixset=GoogleMapsCompatible&tilematrix={z}&tilerow={y}&tilecol={x}&format=image/jpeg"),
    ("PT", "DGT Ortos 2025", "Direcao-Geral do Territorio", {"a0": ["PRT"]},
     wms13("https://cartografia.dgterritorio.gov.pt/wms/ortos2025", "Ortos2025-RGB")),
    ("CZ", "CUZK", "(c) CUZK, CC BY 4.0", {"a0": ["CZE"]},
     "https://ags.cuzk.cz/arcgis1/rest/services/ORTOFOTO_WM/MapServer/tile/{z}/{y}/{x}"),
    ("PL", "Geoportal.gov.pl", "Geoportal.gov.pl", {"a0": ["POL"]},
     "https://mapy.geoportal.gov.pl/wss/service/PZGIK/ORTO/WMTS/StandardResolution?SERVICE=WMTS&REQUEST=GetTile"
     "&VERSION=1.0.0&LAYER=ORTOFOTOMAPA&STYLE=default&TILEMATRIXSET=EPSG:3857&TILEMATRIX=EPSG:3857:{z}"
     "&TILEROW={y}&TILECOL={x}&FORMAT=image/jpeg"),
    ("EE", "Maa-amet", "(c) Maa-amet", {"a0": ["EST"]},
     wms13("https://kaart.maaamet.ee/wms/alus-geo", "of10000")),
    ("IT", "PCN 2012", "Geoportale Nazionale", {"a0": ["ITA", "SMR", "VAT"]}, IT_PCN),
]
# Levels a service is left out of: Italy's photos of 2012 are washed out at z13 and patchy beside EOX's
LEVELS = {"IT": [15, 17]}
# id: the https URL of the provider's document that allows the bulk download of its tiles (see above). None yet
BULK = {}
# The world: Sentinel-2 cloudless, 10 m a pixel, nothing finer than z13 is worth it. For non-commercial use only
WORLD = {"id": "EOX", "name": "EOX Sentinel-2", "credit": "Sentinel-2 cloudless by EOX (Copernicus data), CC BY-NC-SA 4.0",
         "url": "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2024_3857/default/g/{z}/{y}/{x}.jpg", "levels": [13],
         "nc": True}


def main():
    from shapely.geometry import shape
    from shapely.ops import unary_union

    a0 = json.load(open(sys.argv[1]))["features"]
    a1 = json.load(open(sys.argv[2]))["features"]
    out = []
    for s in SOURCES:
        sid, name, credit, area, url = s[:5]
        geoms = [shape(f["geometry"]) for f in a0 if f["properties"]["ADM0_A3"] in area.get("a0", ())]
        geoms += [shape(f["geometry"]) for f in a1 if f["properties"]["iso_3166_2"] in area.get("a1", ())]
        want = len(area.get("a0", ())) + len(area.get("a1", ()))
        if len(geoms) != want:
            sys.exit(f"{sid}: {len(geoms)} areas found of {want}")
        g = unary_union(geoms).simplify(0.01).buffer(0.02).simplify(0.005)
        polys = [g] if g.geom_type == "Polygon" else list(g.geoms)
        rings = [[[round(x, 3), round(y, 3)] for x, y in p.exterior.coords] for p in polys if p.area > 1e-4]
        png = "png" in url.lower() and sid != "FR"
        e = {"id": sid, "name": name, "credit": credit, "url": url, "levels": LEVELS.get(sid, [13, 15, 17]),
             "kb": 170 if png else 27 if sid == "FR" else 25, "areas": rings, "size": g.area}
        if len(s) > 5:
            e["roads"] = s[5]
        if sid in BULK:
            e["bulk"] = BULK[sid]
        out.append(e)
    out.sort(key=lambda e: e.pop("size"))
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../rootfs/usr/share/x6100/field/maps_sources.json")
    with open(path, "w") as f:
        json.dump({"sources": out, "world": WORLD}, f, separators=(",", ":"))
        f.write("\n")
    print(path, os.path.getsize(path), "bytes,", sum(len(r) for e in out for r in e["areas"]), "points")


if __name__ == "__main__":
    main()
