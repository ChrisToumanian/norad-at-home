"""Build the supplemental city index from the same GeoNames dump as world.bin.
Usage: python tools/build_news_places.py path/to/cities15000.zip
GeoNames cities15000, CC BY 4.0, https://www.geonames.org/
"""
from collections import defaultdict
from pathlib import Path
import struct
import sys
from zipfile import ZipFile


def build(source):
    tiles = defaultdict(list)
    names = defaultdict(list)
    with ZipFile(source) as archive, archive.open("cities15000.txt") as stream:
        for line in stream:
            f = line.decode().split("\t")
            name, country, population = f[2].upper(), f[8], int(f[14])
            # A generic district name (e.g. Financial District) is a poor
            # standalone news query. Keep large boroughs such as Brooklyn.
            if f[7] == "PPLX" and population < 500000:
                continue
            lat, lon = map(float, f[4:6])
            col, row = min(119, int((lon + 180) // 3)), min(59, int((lat + 90) // 3))
            x = round((lon + 180 - col * 3) * 4096)
            y = round((lat + 90 - row * 3) * 4096)
            state = f[10] if country == "US" and len(f[10]) == 2 else ""
            # Store a local spelling when the atlas uses transliteration.
            alias = ""
            if country in ("JP", "KR"):
                suffixes = ("市", "都", "区", "町") if country == "JP" else ("시", "특별시", "광역시")
                for suffix in suffixes:
                    alias = next((a[:-len(suffix)] for a in f[3].split(",")
                                  if a.endswith(suffix) and 2 <= len(a) - len(suffix) <= 16), "")
                    if alias:
                        break
            names[name].append(population)
            tiles[row * 120 + col].append((x, y, country, state, name, population, alias))

    data, offsets = bytearray(), []
    for tile in range(7200):
        offsets.append(len(data))
        for x, y, country, state, name, population, alias in tiles[tile]:
            # A dominant namesake can stand alone. Require more context for
            # smaller ones, or for two similarly sized places with one name.
            peers = names[name]
            uncertain = len(peers) > 1 and (population < max(peers) or population < 5 * sorted(peers)[-2])
            region = (country + (state or alias)).encode("utf8")
            data.extend(struct.pack("<HHB", x, y, len(region) | (128 if uncertain else 0)))
            data.extend(region)
    offsets.append(len(data))
    output = Path(__file__).resolve().parents[1] / "third_party/maps/news-places.bin"
    output.write_bytes(b"NWS1" + struct.pack("<7201I", *offsets) + data)
    print(sum(map(len, tiles.values())), "cities,", output.stat().st_size, "bytes")


if __name__ == "__main__":
    build(sys.argv[1])
