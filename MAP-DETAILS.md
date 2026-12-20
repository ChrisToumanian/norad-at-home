# Map details

In **Windowed mode → Map**, click a marker to pin its report. Additional fields appear as they arrive. Use the wheel over the right panel, drag its scrollbar, or press **Page Up** and **Page Down** to browse a long report. Scroll over the map to zoom. Click empty map space or press **Esc** to release the pin.

Hover over the small clock or spinning arc beside a reading to see the sources being checked. Each enabled reading keeps its clock between checks. It shows the estimated next check, local data, or a pause while another layer is in focus. A spinning arc covers both scheduled checks and lookups for the selected object. A cached selection can outlast the last live report.

Fields depend on the report. For point objects the panel also shows position, distance and bearing from the map center. See the [reading directory](READINGS.md) for data providers and [feed guide](INSTRUMENTS.md) for polling schedules.

## Traffic

| Reading | What you can find |
| --- | --- |
| Flight grid | Altitude, movement, aircraft type, Mode S address, registration, squawk, emitter class, true airspeed and selected altitude. An optional registry check can add manufacturer, model and country of registration. |
| Marine traffic | AIS identifiers, type, speed, course, heading, navigation status, flag, call sign, length, beam, draught, reported destination and ETA. Optional vessel records can add operator, home port, builder, year, registry and gross tonnage. The same switch includes a worldwide cruise sample with capacity where available. **Passenger capacity** requires an explicit passenger unit or qualifier. **Max capacity** is a general figure. Neither is a count of people currently aboard. |
| Trains | Reported speed, direction, type, service and operator. Route details can include origin, destination, status, reported stop and next stop. |
| Highway traffic | Highway, incident type, area and report time from the California Highway Patrol. Road lines extend beyond the incident feed. |
| Flight restrictions | US notice identifier, altitude limits and active or scheduled times. Consult the [FAA](https://tfr.faa.gov/) for flight planning. |

![Traffic symbols enlarged and at normal scale](docs/traffic-symbols.png)

When the type is unknown the generic symbol stays in use. Trails connect recent reports. Long gaps and implausible jumps break the trail. A straight segment between train reports can cut across bends in the track.

### Transport coverage

**Marine traffic** draws dashed [Eurostat SeaRoute](https://github.com/eurostat/searoute) connections worldwide and solid teal outlines of charted lanes and fairways in covered US waters. The map merges local and cruise reports by MMSI and keeps the freshest position. When the harbor is busy, up to one eighth of the density limit is reserved for cruise ships in view. **Trains** displays dashed rail lines. **Highway traffic** displays amber roads. The [offline transport atlas](third_party/maps/README.md#transport-layers) covers railways and highways in many countries. Lines fade with zoom. They describe infrastructure and designated corridors independently of live positions. Use current charts for navigation.

The Windows map looks for trains within 2,000 miles of its center. Compact readings use 175 miles. [Amtraker](https://amtraker.com/) supplies passenger services in North America. The app has no nationwide US freight feed. In Finland, [Fintraffic / digitraffic.fi](https://www.digitraffic.fi/en/railway-traffic/) supplies active services including freight, commuter trains and locomotives under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The app filters reports by location and age and estimates course from successive positions where possible.

### Local train reports

An optional [local input](INSTRUMENTS.md#privacy-and-optional-inputs) can add freight, work trains, transit or other services in any region. Supply one current row per run in `HUD-sources/trains.csv` beside the Windows executable. This sample shows the column order. Replace the example time and coordinates with your observation.

```csv
utc,id,name,latitude,longitude,type,speed,course,destination,operator
2026-01-15T18:42:00Z,run-20260115-42,Train 42,33.7800,-118.1900,Freight,23.5,90,Yard A,Example Rail
```

Keep the same ID for successive observations of a run and assign a fresh ID for a new run. Use UTC, a name and decimal latitude and longitude. The remaining columns are optional. Speed is in mph and course in degrees clockwise from north. The app checks about every five minutes while active and skips reports over ten minutes old or more than a minute in the future.

## Environment

| Reading | What you can find |
| --- | --- |
| Topography | [Land and seabed contours](#map-backgrounds) in Windowed Map. |
| Waterways | [Rivers and lakes](#map-backgrounds) in Windowed Map, independent of roads. |
| Weather alerts | Active US warnings and advisories, severity, affected area, issuer and expiration. The map draws available warning boundaries. |
| Earthquakes | Magnitude, depth, scale, review status, felt report count, intensity, network and event code. |
| Fire hotspots | Detection time, confidence, infrared brightness, scan and track dimensions, and day or night pass. |
| Active fires | Incident name and type, state, area and containment where the incident report provides them. |
| Lightning | Flash time and energy for recent satellite detections. |
| Weather radar | Precipitation and cloud overlays across a region. These are continuous layers without individual pins. |
| Volcanoes | Alert level, previous level, observatory notice and volcano ID. |
| Parks | Park type, outline, map ID, and coordinates, distance and bearing to the marker. [OpenFreeMap](https://openfreemap.org/) · © [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). |
| Ocean buoys | Wind and wave direction, gusts, pressure, air and water temperature, wave and swell reports. |
| Radiation | Ambient dose rate, terrestrial contribution, station ID, elevation and sampling interval where available. |
| Air pollution map | A regional layer with center and peak US AQI and the update time. The cells represent modeled conditions. |
| Airport weather | Wind, gusts, visibility, pressure, cloud cover, temperature, dew point and the original weather report. |
| Weather stations | Station location, elevation, IATA, FAA or WMO identifiers and supported reports. |

## Space and radio

| Reading | What you can find |
| --- | --- |
| Satellite grid | Object name, catalog number, estimated altitude and range, and purpose when identified. |
| Space stations | Estimated altitude, speed, track and period. Station positions are calculated from orbital elements. |
| Rocket launches | Provider, mission, launch site, status and timing precision when reported. |
| HAM repeaters | Output frequency, offset, tone and mode. Input frequency and common band names appear where known. |
| AM / FM radio | Call sign, service, class, frequency, licensee, state and county. |
| Weather radio | Transmitter, coverage area, frequency, radiated power and bearing. |
| APRS traffic | Station comments, reported position, movement, available telemetry and symbol code. |
| Cell towers | Registered structure, height, licensee and location where supplied. |

## Network and infrastructure

| Reading | What you can find |
| --- | --- |
| Internet outages | Country, country code, signal, start and duration. A country center represents the affected region. |
| Subsea cables | Cable name, route, catalog ID and approximate distance to a sampled point. |
| Reservoirs | Station ID, observation date, storage, percentage of capacity and seasonal comparison. |
| Power plants | Facility name, primary fuel and rated capacity from the plant catalog. |

## Map backgrounds

Open **Map → Environment** in Windowed mode. **Topography** and **Waterways** start on. Each switch saves independently. Choose **Mode → Default** to restore both. They change the map background without adding a card to the Readings grid.

| Switch | What appears | Map radius |
| --- | --- | --- |
| Environment → Topography | Thin contours with subtle shading between elevations. Fainter blue lines show the seabed. | Up to 500 mi |
| Environment → Waterways | Rivers, canals, streams, lakes, reservoirs and ponds where mapped. Detailed coastlines replace the built-in shoreline at 25 miles or closer when matching tiles are available. | Up to 100 mi |
| Traffic → Highway traffic | Street and service road detail at close range. Main road lines remain available from the offline atlas. | Extra detail from 26 mi, with stronger lines closer in |

During a zoom, the map temporarily scales the previous street and contour layers until the new tiles arrive. A small margin of terrain covers short drags. Pause after a pan or zoom to let tiles load. A spinning arc shows when a layer is fetching data. Waterways and streets reuse the same [OpenFreeMap](https://openfreemap.org/) tiles (© [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)). Elevations come from [Mapzen Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) ([source credits](https://github.com/tilezen/joerd/blob/master/docs/attribution.md)). Tile requests identify the area and zoom level. Each cache holds up to 4 MiB of decoded data in memory, plus working space and display buffers. The app keeps no disk cache for these layers.

Land contours use intervals from 10 to 500 meters depending on zoom. Depth lines use wider intervals and coarser data. Coverage and detail vary, especially offshore and near the poles. Treat these lines as a visual aid. Use official charts for navigation. The built-in [atlas](third_party/maps/README.md) supplies coastlines and place names even when downloads fail.

## Alerts only

Choose **Mode → Alerts only** or use the same switch in **Settings → General**. It starts off. The filter keeps the enabled map layers and narrows their results, including search matches and geographic cards. Regular readings and **Event priority** keep their own settings. Turn it off to see routine traffic again.

| Group | Examples that pass the filter |
| --- | --- |
| Traffic | Rescue, medical, firefighting and police aircraft or boats, aircraft emergency reports, distress devices, active flight restrictions, road hazards and reported train incidents or emergency roles. |
| Environment | Active weather alerts, wildfire reports, heat detections, lightning, earthquakes of magnitude 4.5 or greater or with elevated USGS impact alerts, elevated volcano status, hazardous airport or buoy conditions and air pollution grids with peak US AQI of at least 151. |
| Radio | Weather warning broadcasts and relevant APRS or amateur radio reports identified by symbols, emergency service roles or message content. APRS expires after 15 minutes. |
| Space and network | Satellites with an identified rescue mission, imminent launches and internet outages. |

Place names, parks and map background layers remain available for orientation. The filter can recognize a service role such as a fire plane without knowing whether it is responding to an incident. Public reports may be incomplete, ambiguous or delayed. Use official warnings for safety decisions.

**Weather alerts** uses the [US National Weather Service](https://www.weather.gov/documentation/services-web-alerts). The point query sends the map center and can show a local alert marked **Applies here** even without an outline. Windowed Map also checks national alerts with supplied boundaries. These can include tornado, flood and hurricane warnings. Distant warnings do not trigger a local sound or take priority.

Switching a reading on requests a check as soon as the provider budget and cooldown allow. Windowed Map can look beyond the local 250-mile range for earthquakes, fire hotspots and active fires. Lightning coverage expands with zoom. **Density** allows up to 512 objects per layer. Coverage, report age, the region supplied by each source and overlapping markers can all reduce the number shown.

## Map search

Press **Ctrl+F** in Map. Local matching includes built-in cities, regions, islands, airports and terrain names. Parks and other reading results follow their switches. Search checks loaded contacts even when density or zoom hides their markers. It lists up to 60 matches, with objects first and cities, airports and other places last.

**Updated within** filters the window’s live map by report age, from 5 minutes to 24 hours. It starts at one hour. Search uses a separate 48-hour window for dated reports. APRS keeps its 15-minute limit in both. Static data, predicted orbits and scheduled events keep their own timing. Sources may supply shorter histories. Extending the slider cannot recover reports the app never received.

The map holds recent aircraft, vessel and train positions in memory, keeping the latest available fix for each ID. Turning off a layer clears its list. **Last reported** gives the time of an older observation. A selection centers the map once. **Ctrl+Home** returns to your saved location.

After a short typing pause, a search without an exact local match can check enabled providers in the background. With Flight grid on, a likely flight number, US registration or aircraft address can go to [adsb.lol](https://www.adsb.lol/). These checks share the regular flight request budget. With Marine traffic on, a possible vessel name or MMSI can go to [Open Waters](https://openwaters.io/api/ais/). Its name search uses a prefix. A match in the [cruise name index](src/cruise-names.inc) can also find a word at the end of a ship name, such as *Princess*. The app checks up to 20 matching ship IDs in at most two batches. It skips the second batch if the first is slow or fails. The same age limit applies to every ship. Coverage depends on available AISHub and Open Waters volunteer reports. The name index contains no coordinates. A catalog match can appear even when no recent position is available.

Vessel search contains information from the [Open Waters AIS volunteer database](https://openwaters.io/ais/), available under the [Open Database License (ODbL) 1.0](https://opendatacommons.org/licenses/odbl/1-0/). See [provider credits](https://openwaters.io/ais/faq/license/) and [AISHub terms](https://www.aishub.net/terms).

## Selection lookups and privacy

Selecting a result or marker can retrieve additional facts for that one object. Hovering and panning alone send no registry requests. Local CSV records stay out of these lookups.

- [ADSBdb](https://www.adsbdb.com/) receives the aircraft’s Mode S address.
- [Open Waters](https://openwaters.io/api/ais/) receives the vessel’s MMSI. The app uses vessel particulars attributed to [Wikidata](https://www.wikidata.org/) under CC0. A passenger vessel’s linked Wikidata item ID can be sent to Wikidata for capacity.

- [Wikidata](https://www.wikidata.org/) can receive a public identifier such as a satellite catalog number, registration or airport code. For named objects such as cities or parks, the app can send a name and compare coordinates locally. It skips ambiguous matches. Anonymous events and weather pixels retain their original reports.

Providers also see the requesting IP address. The app matches replies to the selected ID, limits lookups to one job at a time and waits at least five seconds between jobs. It holds up to 128 results in memory. Successful results normally last six hours and empty results ten minutes. A provider’s retry delay can extend the wait. Missing details leave the original report available.
