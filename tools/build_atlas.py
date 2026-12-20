"""Rebuild the embedded HUD atlas. The regular Windows build uses the checked-in result.

Pass a directory containing these two unmodified downloads:
https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_land.zip
https://download.geonames.org/export/dump/cities15000.zip
Requires Python 3.10+ and Shapely 2.1. See third_party/maps/README.md for credits.
"""
import math
import struct
import sys
from collections import defaultdict
from pathlib import Path
from zipfile import ZipFile

import shapely as geo

STEP = 3
SCALE = 4096  # about 27 metres at the equator
COLS, ROWS = 360 // STEP, 180 // STEP


def land_polygons(archive):
    """Read the polygon shapefile and dissolve its arbitrary continental seams."""
    with ZipFile(archive) as z:
        data = z.read("ne_10m_land.shp")
    offset = 100
    rings = []
    while offset < len(data):
        length = struct.unpack_from(">I", data, offset + 4)[0] * 2
        offset += 8
        kind, parts, count = struct.unpack_from("<I32xII", data, offset)
        if kind != 5 or length != 44 + parts * 4 + count * 16:
            raise ValueError("Unexpected land geometry")
        start = offset + 44
        indices = (*struct.unpack_from(f"<{parts}I", data, start), count)
        start += parts * 4
        for a, b in zip(indices, indices[1:]):
            points = struct.iter_unpack("<dd", data[start + a * 16:start + b * 16])
            rings.append(geo.LineString(list(points)))
        offset += length
    return geo.build_area(geo.union_all(rings))


def quantize(value):
    return min(STEP * SCALE, max(0, round(value * SCALE)))


def places(archive):
    result = defaultdict(list)
    with ZipFile(archive) as z, z.open("cities15000.txt") as data:
        for line in data:
            fields = line.decode("utf8").split("\t")
            name = fields[1].upper().encode("utf8")
            lat, lon = map(float, fields[4:6])
            rank = round(math.log2(1 + int(fields[14])) * 10)
            rank = max(rank, {"PPLC": 202, "PPLA": 167}.get(fields[7], 0))
            col = min(COLS - 1, int((lon + 180) // STEP))
            row = min(ROWS - 1, int((lat + 90) // STEP))
            x = quantize(lon + 180 - col * STEP)
            y = quantize(lat + 90 - row * STEP)
            result[row * COLS + col].append((min(rank, 255), x, y, name))
    return result


def delta(out, n):
    code = 2 * n if n >= 0 else -2 * n - 1
    if code < 128:
        out.append(code)
    else:
        out.extend(((code & 127) | 128, code >> 7))


def coastline(tree, west, south):
    """Closed rings in one tile. The renderer suppresses synthetic cut edges."""
    east, north = west + STEP, south + STEP
    out = bytearray()
    for i in sorted(tree.query(geo.box(west, south, east, north))):
        clipped = geo.clip_by_rect(tree.geometries[i], west, south, east, north)
        for polygon in geo.get_parts(clipped):
            if polygon.geom_type != "Polygon" or polygon.is_empty:
                continue
            for ring in geo.get_rings(polygon):
                pts = [(quantize(lon - west), quantize(lat - south)) for lon, lat in ring.coords[:-1]]
                # With almost all the source vertices retained, a few tiny
                # islands can collapse to one or two quantized points.
                if len(set(pts)) < 3:
                    continue
                out.extend(struct.pack("<H", len(pts)))
                x = y = 0
                for u, v in pts:
                    delta(out, u - x)
                    delta(out, v - y)
                    x, y = u, v
    return out


def generate(folder):
    cities = places(folder / "cities15000.zip")
    land = land_polygons(folder / "ne_10m_land.zip")
    # Keep almost all near-shore detail (roughly one quantization step).
    # The regional tier can afford denser curves at roughly 3 km tolerance.
    levels = [geo.STRtree(geo.get_parts(land.simplify(tol, preserve_topology=False)))
              for tol in (0.00025, 0.027)]
    offsets = []
    data = bytearray()
    for tile in range(COLS * ROWS):
        offsets.append(len(data))
        west = (tile % COLS) * STEP - 180
        south = (tile // COLS) * STEP - 90
        near, far = (coastline(tree, west, south) for tree in levels)
        names = cities.get(tile, [])
        if not names and not near and not far:
            continue
        data.extend(struct.pack("<HH", len(near), len(far)))
        data.extend(near)
        data.extend(far)
        for rank, x, y, name in sorted(names, reverse=True):
            data.extend(struct.pack("<HHBB", x, y, rank, len(name)))
            data.extend(name)
    offsets.append(len(data))
    target = Path(__file__).resolve().parents[1] / "third_party/maps/world.bin"
    target.parent.mkdir(exist_ok=True)
    target.write_bytes(b"HUD1" + struct.pack(f"<{len(offsets)}I", *offsets) + data)
    print(f"{sum(map(len, cities.values())):,} places, {target.stat().st_size:,} bytes in {target}")


if __name__ == "__main__":
    generate(Path(sys.argv[1]))
