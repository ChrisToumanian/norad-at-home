"""Build the close-up town labels from GeoNames cities500 (CC BY 4.0).

Usage: python tools/build_towns.py path/to/cities500.zip path/to/cities15000.zip
Both archives are from https://download.geonames.org/export/dump/.
"""
from collections import defaultdict
from pathlib import Path
from zipfile import ZipFile
import math
import struct
import sys


def rows(source, member):
    with ZipFile(source) as archive, archive.open(member) as stream:
        for row in stream:
            yield row.decode("utf-8").split("\t")


def build(small, world):
    # The base atlas already labels the largest towns. Keep its ranks
    # and avoid adding duplicates, city districts and historical places.
    existing = {r[0] for r in rows(world, "cities15000.txt")}
    tiles = defaultdict(lambda: defaultdict(list))
    count = 0
    for f in rows(small, "cities500.txt"):
        if f[0] in existing or f[7] in ("PPLX", "PPLQ", "PPLH", "PPLW"):
            continue
        name = f[1].upper().encode("utf-8")
        if not 1 <= len(name) <= 79 or len(f[8]) != 2:
            continue
        lat, lon = map(float, f[4:6])
        col, row = min(119, int((lon + 180) // 3)), min(59, int((lat + 90) // 3))
        x = round((lon + 180 - col * 3) * 4096)
        y = round((lat + 90 - row * 3) * 4096)
        rank = min(138, round(math.log2(1 + int(f[14])) * 10))
        if f[7] in ("PPLA", "PPLA2", "PPLA3"):
            rank = max(112, rank)
        state = f[10] if f[8] == "US" and len(f[10]) == 2 else "  "
        region = (f[8] + state).encode("ascii")
        tiles[row * 120 + col][region].append((rank, x, y, name))
        count += 1

    # Group by region so the renderer can read the normal atlas label
    # format while news searches can qualify a whole group by state.
    data, offsets = bytearray(), []
    for tile in range(7200):
        offsets.append(len(data))
        for region, places in sorted(tiles[tile].items()):
            block = bytearray()
            for rank, x, y, name in sorted(places, reverse=True):
                if len(block) + 6 + len(name) > 65535:
                    data.extend(region + struct.pack("<H", len(block)) + block)
                    block.clear()
                block.extend(struct.pack("<HHBB", x, y, rank, len(name)))
                block.extend(name)
            data.extend(region + struct.pack("<H", len(block)) + block)
    offsets.append(len(data))
    target = Path(__file__).resolve().parents[1] / "third_party/maps/towns.bin"
    target.write_bytes(b"TWN1" + struct.pack("<7201I", *offsets) + data)
    print(count, "towns,", target.stat().st_size, "bytes")


if __name__ == "__main__":
    build(*sys.argv[1:])
