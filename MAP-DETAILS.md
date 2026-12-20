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

## Selection lookups and privacy

Clicking an eligible aircraft or vessel automatically checks for a public record if one is missing from the cache. Hovering and panning alone send no registry requests. The other layers use the data already collected for that reading.

- [ADSBdb](https://www.adsbdb.com/) receives the aircraft’s Mode S address.
- [Open Waters](https://openwaters.io/api/ais/) receives the vessel’s MMSI. The app uses vessel particulars attributed to [Wikidata](https://www.wikidata.org/) under CC0. A passenger vessel’s linked Wikidata item ID can be sent to Wikidata for capacity.

These requests send an object identifier. Providers also see the requesting IP address. The app matches replies to the selected ID, limits lookups to one job at a time and waits at least five seconds between jobs. It holds up to 128 results in memory. Successful results normally last six hours and empty results ten minutes. A provider’s retry delay can extend the wait. Missing details leave the original report available.
