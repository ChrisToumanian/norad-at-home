# Offline HUD maps

The Windows resource compiler embeds `world.bin`, `context.bin`, `borders.bin` and `transport.bin` in the portable EXE. No map service, external runtime files or Python install are needed to run the widget or build it from this checkout.

## Data and credits

- [GeoNames](https://www.geonames.org/) provides the [cities15000 data](https://download.geonames.org/export/dump/cities15000.zip) under [Creative Commons Attribution 4.0](https://creativecommons.org/licenses/by/4.0/). The HUD uses 34,294 place names from this snapshot. We uppercased the primary names, ranked places by population and administrative role, rounded coordinates and grouped the results into tiles. The adapted place data retains this attribution and license. GeoNames provides the data as is, without guarantees of accuracy or completeness.
- [Natural Earth 1:10m land](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-land/) supplies [public domain](https://www.naturalearthdata.com/about/terms-of-use/) coastline geometry. The generator dissolves internal polygon seams, simplifies shorelines at two resolutions and clips land to each tile. It retains fine vertices down to a tolerance of 0.00025 degrees and uses 0.027 degrees for wide views. These tolerances describe simplification, not survey accuracy. In Windowed Map, **Waterways** can replace the bundled shoreline with [OpenFreeMap](https://openfreemap.org/) ocean polygons at radii up to 30 miles (© [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)).
- The [Natural Earth roads](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/roads/), [shaded relief](https://www.naturalearthdata.com/downloads/10m-raster-data/10m-shaded-relief/) and [elevation points](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-physical-labels/) are public domain. The context layer keeps a selection of main roads, four levels of hillshade and named mountains. Roads are generalized and coverage varies by region.
- [Natural Earth 1:10m cultural vectors](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/) supply generalized country and first-level administrative boundaries, names and label positions. We simplify and tile these public domain layers for display. The boundaries reflect the source snapshot and are approximate.
- The [station catalog](../stations/README.md) supplies [OurAirports](https://ourairports.com/data/) airport codes, plus US peaks and fire lookouts from GeoNames under CC BY 4.0. Airport labels favor longer runways. Summit labels favor high peaks across separate ridges. The window adjusts their number and brightness for the available space and active reports. Some lookout sites are historical.

## Physical names

`physical.bin` contains 1,924 searchable names for islands, marine features and landforms. [Natural Earth physical labels](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-physical-labels/) supply worldwide names. [USGS GNIS](https://www.usgs.gov/us-board-on-geographic-names/download-gnis-data) adds US islands that can be matched to an offshore land polygon. The index uses the same three-degree cells as the city atlas.

To regenerate the file, put the following inputs in one folder.

- Download `ne_10m_land`, `ne_10m_geography_marine_polys`, `ne_10m_geography_regions_points` and `ne_10m_geography_regions_polys` from [Natural Earth GeoJSON](https://github.com/nvkelso/natural-earth-vector/tree/master/geojson). Remove the `ne_10m_` prefix and change the extension to `.json`.
- Save [the national names archive](https://prd-tnm.s3.amazonaws.com/StagedProducts/GeographicNames/DomesticNames/DomesticNames_National_Text.zip) as `DomesticNames_National_Text.zip`. Leave it zipped.

Run `python tools/pack-physical.py <folder>` from the repository root. The packer uses only the Python standard library. [Windowed Map tile sources](../../MAP-DETAILS.md#map-backgrounds) supply the finer street, water and elevation overlays at runtime.

## Transport layers

These overlays are simplified snapshots for orientation. Coverage varies by region and zoom. They are unsuitable for navigation or routing.

| Map switch | Drawing | Data |
| --- | --- | --- |
| Trains | Dashed lavender rail lines | [Natural Earth railroads](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/railroads/) with additional North American lines |
| Roads | Amber roads | [Natural Earth roads](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/roads/), including secondary highways beyond the original main roads in `context.bin` |
| Marine traffic | Dashed international connections | [Eurostat SeaRoute](#international-shipping-routes) |
| Marine traffic | Solid teal lane and fairway outlines | [US Coast Guard shipping lanes and regulations via NOAA](https://gis.charttools.noaa.gov/arcgis/rest/services/NavigationChartData/MarineTransportation/MapServer/0). Only traffic lanes and shipping fairways, lanes and zones are included. |

The Natural Earth data is public domain. The packer clips the line work to tiles, simplifies it and rounds coordinates. A line can be visible with zero reports. Trains and vessels use reported positions independently of the lines.

To refresh the optional transport snapshot, use Node.js 22 and PowerShell 7 from the repository root. Keep the extracted shapefiles together. The NOAA service can change between builds. Check for a transfer limit warning before packing.

```powershell
$dir = 'build/transport-inputs'
New-Item -ItemType Directory -Force -Path $dir
foreach ($file in 'ne_10m_roads', 'ne_10m_railroads', 'ne_10m_railroads_north_america') {
    Invoke-WebRequest "https://naturalearth.s3.amazonaws.com/10m_cultural/$file.zip" -OutFile "$dir/$file.zip"
    Expand-Archive -LiteralPath "$dir/$file.zip" -DestinationPath $dir -Force
}
$service = 'https://gis.charttools.noaa.gov/arcgis/rest/services/NavigationChartData/MarineTransportation/MapServer/0'
$filter = [uri]::EscapeDataString("THEMELAYER IN ('Traffic Separation Schemes/Traffic Lanes','Shipping Fairways Lanes and Zones')")
Invoke-WebRequest "$service/query?where=$filter&outFields=THEMELAYER&outSR=4326&geometryPrecision=5&f=geojson" -OutFile "$dir/lanes.geojson"
$lanes = Get-Content -Raw "$dir/lanes.geojson" | ConvertFrom-Json -AsHashtable
if (!$lanes.features.Count -or $lanes.exceededTransferLimit -or $lanes.properties.exceededTransferLimit) {
    throw 'Incomplete shipping lane response'
}
node tools/pack-map-context.mjs build/transport-inputs third_party/maps/transport.bin --transport
```

### International shipping routes

The separate `marnet.bin` layer adapts the 5 km maritime network from [Eurostat SeaRoute](https://github.com/eurostat/searoute/tree/88a2e568a8e0144d1f5a81c3931a7bc2bcce6901) under the [EUPL 1.2](SeaRoute-LICENSE.txt). Dashed teal lines indicate possible shipping connections. Use the solid outlines for the US lane and fairway overlay. Actual ship positions come from AIS. The app reads both line layers offline.

To reproduce this adaptation, use Node.js 22.13 or later with `node:sqlite`. The [packer](../../tools/pack-map-context.mjs) joins consecutive edges between intersections, simplifies the paths, and writes a `SEA1` index with the `NET1` tile layout.

```powershell
$dir = 'build/transport-inputs'
New-Item -ItemType Directory -Force -Path $dir
$file = "$dir/marnet_plus_5km.gpkg"
Invoke-WebRequest "https://raw.githubusercontent.com/eurostat/searoute/88a2e568a8e0144d1f5a81c3931a7bc2bcce6901/modules/core/src/main/resources/marnet/marnet_plus_5km.gpkg" -OutFile $file
if ((Get-FileHash -LiteralPath $file).Hash -ne "75CA6CC130B3748F568196A9CAF62889E9F096EC358F65223B4095AC070BE0E7") { throw "Unexpected network snapshot" }
node tools/pack-map-context.mjs build/transport-inputs third_party/maps/marnet.bin --sea
```

## Parks

The standalone `parks.bin` database contains 4,684 distinct mapped park features from the 20261214_190122_pt snapshot. It covers large parks worldwide, with extra detail in parts of the US and Japan. The outlines are simplified. Some parks and smaller features are missing. A pin identifies a spot in the polygon and does not locate an entrance.

Data from [OpenFreeMap](https://openfreemap.org/) · © [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The [adapted park database](parks.bin) is available under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The [schema](https://openmaptiles.org/schema/) is credited under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

The [build tool](../../tools/pack-parks.mjs) uses the existing land index, filters park polygons, keeps supported names and groups features by their source ID. It serializes a `PRK1` header followed by records with one byte each for zoom, column and row, then the little-endian 32-bit payload length and a compact vector-tile layer. This snapshot used 624 tiles in a single 35.5 MB download. The app only reads the local database.

To generate a new snapshot, use Node.js 22 or later. Run the first command once for fresh inputs in an empty directory. The second rebuilds from cached files with no network requests. The tool uses a unique app user agent, three concurrent requests and a 48 MB transfer ceiling. Check [offline download limits](https://openfreemap.org/quick_start/) before updating.

```powershell
node tools/pack-parks.mjs build/park-inputs --download
node tools/pack-parks.mjs build/park-inputs
```

## Optional data refresh

Download [ne_10m_land.zip](https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_land.zip) and [cities15000.zip](https://download.geonames.org/export/dump/cities15000.zip) into `build/map-inputs`. Leave the archives intact. The bundled snapshot was built with Python 3.12 and Shapely 2.1.2. From the repository root, run the following in PowerShell.

```powershell
python -m venv build/map-tools
.\build\map-tools\Scripts\python.exe -m pip install shapely==2.1.2
.\build\map-tools\Scripts\python.exe tools/build_atlas.py build/map-inputs
.\build\map-tools\Scripts\python.exe tools/build_news_places.py build/map-inputs/cities15000.zip
.\build.ps1 -Test
```

To regenerate the optional background detail, extract [SR_HR.zip](https://naturalearth.s3.amazonaws.com/10m_raster/SR_HR.zip), [ne_10m_roads.zip](https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_roads.zip) and [ne_10m_geography_regions_elevation_points.zip](https://naturalearth.s3.amazonaws.com/10m_physical/ne_10m_geography_regions_elevation_points.zip) into the same input folder. Place `SR_HR.tif` and the two pairs of `.dbf` and `.shp` files directly in that folder. With Node.js 22, run `node tools/pack-map-context.mjs build/map-inputs` from the repository root before building. No npm packages are needed.

To rebuild the borders, save these four ZIPs in `build/map-inputs` without extracting them. The [generator](../../tools/build_borders.py) uses the same coordinate grid as the coastlines.

- [Country boundaries](https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_admin_0_boundary_lines_land.zip)
- [Country labels](https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_admin_0_countries.zip)
- [State and province boundaries](https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_admin_1_states_provinces_lines.zip)
- [State and province labels](https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_admin_1_states_provinces.zip)

```powershell
.\build\map-tools\Scripts\python.exe -m pip install pyshp==2.3.1
.\build\map-tools\Scripts\python.exe tools/build_borders.py build/map-inputs
```

At 30 miles or closer, `towns.bin` adds 194,982 settlements from [GeoNames](https://www.geonames.org/), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The compact index groups names by tile, country and US state. Positions are rounded to the atlas grid and names are uppercased. It omits places already in the larger-city file, neighborhoods, abandoned places and historic sites. The same labels support local news matching. To rebuild, run `python tools/build_towns.py cities500.zip cities15000.zip` with the [GeoNames downloads](https://download.geonames.org/export/dump/).

The supplemental `news-places.bin` uses the same [GeoNames](https://www.geonames.org/) city archive under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). It adds country codes, US state abbreviations, a shared-name flag and selected native spellings to support offline city matching.

GeoNames updates its archive periodically. The SHA-256 values of the input archives for this snapshot are listed below.

| File | SHA-256 |
| --- | --- |
| ne_10m_land.zip | `E547D749445EAA0964ABA76738090EC88F5E63C4585122170F98C67A7EA922DC` |
| cities15000.zip | `4EFE97FB61CBDD968EBCDA787FC310D3EEB799C4F0EDF1D271BFAB1F7613B2F4` |
| SR_HR.zip | `B2619FFF2FC73C17152983C066ADFAA25C4B626916B822BAD2FAE8BCD9BE41A5` |
| ne_10m_roads.zip | `880B235383A1E1CCF33F4EA6F82B6755A2FFBCE07E3974E412B43E88FE954AE9` |
| ne_10m_geography_regions_elevation_points.zip | `C7465B5DF43045C3B639AB26CE61128273C2391B597074077A55F06FE63E1C99` |
| ne_10m_admin_0_boundary_lines_land.zip | `16EAD035F539C8B6C23650C5845D86AD3556553E7456BDF9B4730210F26AACBE` |
| ne_10m_admin_0_countries.zip | `CE1AC7036499A0EDD641FBC093CD209A98F96A49D2ECA8480AAACAD35138A7F6` |
| ne_10m_admin_1_states_provinces_lines.zip | `86ACD56CE6C0E47F5FA79725591533B5766F26D6ED1437B086F2B8D4028FE456` |
| ne_10m_admin_1_states_provinces.zip | `EFC59726337323058F9446210ADC96673179CD344E053666EE3D28CB58BA2B05` |
| `ne_10m_railroads_north_america.zip` | `13D6888338DD2C5453FA3A8E48EFC3286ACF3D4A51A71FCDADE809D099261B2B` |
| `ne_10m_railroads.zip` | `0BCE64D1BB7CE1178810F0A341322B0459ACB0689A61016259EF38F75ABED0A4` |
| `lanes.geojson` | `4694B934A2BF41DEC93F8B158FAC2A97EF990AC4744FCAC4A65EECEC82B6F382` |

## Binary format

The `NET1` transport index uses the same tile layout and coordinate deltas as `GEO1`. Each polyline starts with a 16-bit word. The upper two bits select local rail, main rail, secondary highway or shipping lane in that order. The remaining 14 bits give the vertex count.

The `ADM1` index uses the same offsets and deltas as `HUD1`. Three 16-bit byte counts precede open paths for country borders, major state lines and local divisions. The remaining records follow the city format, with the high bit of the rank marking country labels.

The `HUD1` header precedes 7,201 little-endian 32-bit offsets for 120 × 60 three-degree tiles in row order from the southwest. Offsets are relative to the end of the index. Identical consecutive offsets represent an empty ocean tile. Each nonempty tile starts with two 16-bit byte lengths, followed by the fine and coarse polygon rings and the city records.

Each ring has a 16-bit vertex count and pairs of signed, zigzag-encoded coordinate deltas in units of 1/4096 degree, measured from the tile origin. The high bit of the first byte indicates that the value continues in a second byte. Each city record stores two unsigned 16-bit coordinates followed by priority, UTF-8 byte count and the name itself. Priority and name length each occupy one byte. See [the generator](../../tools/build_atlas.py) and [the renderer](../../src/map.cpp).

The [context generator](../../tools/pack-map-context.mjs) writes a separate `GEO1` index with the same tile layout. A nonempty tile begins with a 16-bit byte length and a hillshade grid of 30 or 60 samples per side packed into two bits per sample with zero runs. A 16-bit count precedes the summit records with coordinates, elevation in meters and UTF-8 names. Road polylines follow, each with a 16-bit vertex count whose high bit identifies principal routes. Coordinates are in units of 1/2048 of a tile. Road vertices use zigzag deltas. The [renderer](../../src/map-context.inc) decodes only tiles near the current view.
