"""Pack physical labels with the same three-degree index as the city atlas.
See third_party/maps/README.md for inputs. Only Python's standard library is needed.
"""
import collections
import json
import math
import pathlib
import struct
import sys
import zipfile

source = pathlib.Path(sys.argv[1])
tiles = collections.defaultdict(list)
islands = collections.defaultdict(list)
known = set()


def label(name, x, y, rank):
    if not name or not (-180 <= x < 180 and -90 <= y < 90):
        return
    key = (name.casefold(), round(x, 1), round(y, 1))
    if key in known:
        return
    known.add(key)
    col, row = int((180 + x) // 3), int((90 + y) // 3)
    text = name.strip().encode()
    if not 0 < len(text) <= 79:
        return
    point = (round((x + 180 - col * 3) * 4096), round((y + 90 - row * 3) * 4096))
    record = struct.pack("<HHBB", *point, rank, len(text)) + text
    tiles[col + row * 120].append((rank, record))


def rings(geom):
    if geom["type"] == "Polygon":
        return [geom["coordinates"][0]]
    return [part[0] for part in geom["coordinates"] if part]


def area(ring):
    return abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(ring, ring[1:]))) / 2


def features(dataset):
    return json.loads((source / (dataset + ".json")).read_bytes())["features"]


def inside(ring, x, y):
    odd = False
    for a, b in zip(ring, ring[1:]):
        if (a[1] > y) != (b[1] > y) and x < a[0] + (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]):
            odd = not odd
    return odd


# Only retain US islands large enough to have their own coastline at 1:10m.
with zipfile.ZipFile(source / "DomesticNames_National_Text.zip") as archive:
    with archive.open("Text/DomesticNames_National.txt") as data:
        for line in data:
            if b"|Island|" not in line:
                continue
            fields = line.decode().split("|")
            if fields[2] == "Island" and fields[15] and fields[16]:
                x, y = float(fields[16]), float(fields[15])
                islands[math.floor(x), math.floor(y)].append((fields[1], x, y))

for feature in features("land"):
    for ring in rings(feature["geometry"]):
        if len(ring) > 12000:
            continue
        xs, ys = zip(*ring)
        left, right, low, high = min(xs), max(xs), min(ys), max(ys)
        if right < -180 or left > -60 or low > 73 or high < 16:
            continue
        size = area(ring) * 111**2 * math.cos(math.radians((low + high) / 2))
        if size < 0.4 or size > 20000:
            continue
        choices = []
        for col in range(math.floor(left), math.floor(right) + 1):
            for row in range(math.floor(low), math.floor(high) + 1):
                for name, x, y in islands.get((col, row), ()):
                    if left <= x <= right and low <= y <= high and inside(ring, x, y):
                        # Smoothed shorelines can absorb offshore rocks. Prefer a
                        # named island with a point well inside the coast.
                        margin = min(math.hypot(x-u, y-v) for u, v in ring)
                        score = math.hypot(x - (left + right) / 2, y - (low + high) / 2) - margin
                        choices.append((not name.endswith((" Island", " Isle")), score, name, x, y))
        if choices:
            _, _, name, x, y = min(choices)
            label(name, x, y, min(253, int(65 + math.log2(1 + size) * 18)))

for dataset in ("geography_regions_points", "geography_regions_polys", "geography_marine_polys"):
    for f in features(dataset):
        p = {k.lower(): v for k, v in f["properties"].items()}
        name = p.get("name_en") or p.get("name")
        short = p.get("label") or p.get("name")
        if short and name and name.startswith(short + " of "):
            name = short
        kind = p["featurecla"].lower()
        if not name or kind in ("continent", "ocean", "generic", "pole"):
            continue
        geom = f["geometry"]
        if geom["type"] == "Point":
            x, y = geom["coordinates"][:2]
        else:
            # An interior midline is a better label anchor than a bounding
            # rectangle center for narrow seas and crescent-shaped islands.
            ring = max(rings(geom), key=area)
            y = (min(b[1] for b in ring) + max(b[1] for b in ring)) / 2
            cuts = sorted(a[0] + (y-a[1]) * (b[0]-a[0]) / (b[1]-a[1])
                          for a, b in zip(ring, ring[1:]) if (a[1] > y) != (b[1] > y))
            if len(cuts) < 2:
                continue
            a, b = max(zip(cuts[::2], cuts[1::2]), key=lambda pair: pair[1]-pair[0])
            x = (a + b) / 2
        rank = max(115, 234 - int(p.get("scalerank") or 5) * 10)
        label(name, x, y, rank)

blob, index = bytearray(), bytearray(b"PHY1")
for tile in range(7200):
    index += struct.pack("<I", len(blob))
    for _, record in sorted(tiles[tile], reverse=True):
        blob += record
index += struct.pack("<I", len(blob))
path = pathlib.Path("third_party/maps/physical.bin")
path.write_bytes(index + blob)
print(sum(map(len, tiles.values())), "labels,", path.stat().st_size, "bytes")
