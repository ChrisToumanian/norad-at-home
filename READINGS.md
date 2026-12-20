## System

| Reading | What it shows | Sources |
| --- | --- | --- |
| CPU load | Processor busy time and the highest load in the past 30 seconds. | [Windows CPU times](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getsystemtimes) |
| Memory | Physical RAM in use, in GiB and as a percentage of total RAM. | [Windows memory status](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-globalmemorystatusex) |
| GPU load | Utilization of the busiest graphics engine. | [Windows performance counters](https://learn.microsoft.com/en-us/windows/win32/perfctrs/using-the-pdh-functions-to-consume-counter-data) |
| Local drives | Drive letter, volume label, used percentage and free space for each readable drive. | [Windows disk space](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getdiskfreespaceexw) · [Windows volume labels](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getvolumeinformationw) |
| System info | Windows version, CPU, GPU, RAM, display resolution and refresh rate. | [Windows display and registry data](src/system.cpp) · [Windows memory status](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-globalmemorystatusex) |
| Processes | Number of running processes and their total thread count. | [Windows process snapshot](https://learn.microsoft.com/en-us/windows/win32/api/tlhelp32/nf-tlhelp32-createtoolhelp32snapshot) |
| Volume | Volume and mute status of the default audio output. | [Windows Core Audio](https://learn.microsoft.com/en-us/windows/win32/api/endpointvolume/nn-endpointvolume-iaudioendpointvolume) |
| Idle time | Time since the last keyboard, mouse or other input in this session. | [Windows last input](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getlastinputinfo) |
| Now playing | Track, artist, playback progress and output level for a supported player. | [Windows media sessions](https://learn.microsoft.com/en-us/uwp/api/windows.media.control.globalsystemmediatransportcontrolssessionmanager) · [Windows audio meter](https://learn.microsoft.com/en-us/windows/win32/api/endpointvolume/nf-endpointvolume-iaudiometerinformation-getpeakvalue) |
| Battery | Remaining charge and whether the PC is on battery or external power. | [Windows power status](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-getsystempowerstatus) |
| Segment meter | Displays an enabled percentage reading as a segmented bar. | [HUD readings](src/layout.cpp) |
| History graph | Plots up to 30 recent samples of a rotating reading. | [HUD sample history](src/layout.cpp) |

## Hardware

| Reading | What it shows | Sources |
| --- | --- | --- |
| PC temperatures | CPU, GPU and drive temperatures where sensors are available. | [NVIDIA NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) · [Windows GPU performance data](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/d3dkmthk/ns-d3dkmthk-_d3dkmt_adapter_perfdata) · [Windows drive temperatures](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntddstor/ns-ntddstor-_storage_temperature_info) · [Libre Hardware Monitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) · [Open Hardware Monitor](https://openhardwaremonitor.org/) |
| Fan speeds | Fan RPM or GPU fan setting when the driver only reports a percentage. | [NVIDIA NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) · [Windows GPU performance data](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/d3dkmthk/ns-d3dkmthk-_d3dkmt_adapter_perfdata) · [Libre Hardware Monitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) · [Open Hardware Monitor](https://openhardwaremonitor.org/) |
| GPU memory | Dedicated video memory in use and total capacity. | [NVIDIA NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) · [DXGI](https://learn.microsoft.com/en-us/windows/win32/api/dxgi/ns-dxgi-dxgi_adapter_desc1) · [Windows performance counters](https://learn.microsoft.com/en-us/windows/win32/perfctrs/using-the-pdh-functions-to-consume-counter-data) |
| Disk activity | Combined read and write speeds across physical disks. | [Windows performance counters](https://learn.microsoft.com/en-us/windows/win32/perfctrs/using-the-pdh-functions-to-consume-counter-data) |
| Drive health | Disk status, model, capacity and estimated life remaining when wear data is available. | [Windows Storage](https://learn.microsoft.com/en-us/windows-hardware/drivers/storage/msft-physicaldisk) · [Drive wear](https://learn.microsoft.com/en-us/windows-hardware/drivers/storage/msft-storagereliabilitycounter) · [Optional `health.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Network latency | Round-trip time, jitter and packet loss for a ping to 1.1.1.1. | [Windows ICMP](https://learn.microsoft.com/en-us/windows/win32/api/icmpapi/nf-icmpapi-icmpsendecho) · [Cloudflare 1.1.1.1](https://one.one.one.one/) |
| Connectivity | Internet connection status and the duration of observed outages. | [Windows Network List Manager](https://learn.microsoft.com/en-us/windows/win32/api/netlistmgr/nn-netlistmgr-inetworklistmanager) |
| Top processes | Applications ranked by CPU use and resident memory. | [Windows process snapshot](https://learn.microsoft.com/en-us/windows/win32/api/tlhelp32/nf-tlhelp32-createtoolhelp32snapshot) · [Windows process statistics](src/telemetry.cpp) |
| Audio spectrum | Frequency levels calculated from the default playback device. | [Windows audio loopback](https://learn.microsoft.com/en-us/windows/win32/coreaudio/audclnt-streamflags-xxx-constants) |
| Local inference | Loaded models, video memory, job queue or token rate from local AI services. | [Ollama](https://docs.ollama.com/api/ps) · [ComfyUI](https://docs.comfy.org/development/comfyui-server/comms_routes) · [llama.cpp](https://github.com/ggml-org/llama.cpp/tree/master/tools/server) · [Optional `ai.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |


## Network

| Reading | What it shows | Sources |
| --- | --- | --- |
| Download | Incoming data rate across active physical network adapters. | [Windows interface counters](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-getiftable2) |
| Upload | Outgoing data rate across active physical network adapters. | [Windows interface counters](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-getiftable2) |
| Network adapter | Active outbound adapter, link speed and local IP address. | [Windows IP Helper](https://learn.microsoft.com/en-us/windows/win32/iphlp/ip-helper-start-page) |
| Public IP | Optional external IP address shown on the network adapter strip. | [ipify](https://www.ipify.org/) |
| Internet outages | Country-level internet disruption signals over the past day, plotted at country centers. | [Georgia Tech IODA](https://ioda.inetintel.cc.gatech.edu/) · [Google DSPL](https://raw.githubusercontent.com/google/dspl/master/samples/google/canonical/countries.csv) · [Natural Earth](https://www.naturalearthdata.com/) |
| Subsea cables | Submarine cable routes and approximate distances to sampled points along each route. | [TeleGeography Submarine Cable Map](https://www.submarinecablemap.com/) |

## Traffic

| Reading | What it shows | Sources |
| --- | --- | --- |
| Flight grid | Nearby aircraft with callsigns, distance, altitude, speed and track. Highlights up to eight, prioritizing identifiable fire and government aircraft. Shows roles or aircraft types when available. **Government aircraft only** filters the grid and full size map using recognized callsigns, operator names and military flags. | [adsb.lol API](https://www.adsb.lol/docs/open-data/api) · [ADSBdb](https://www.adsbdb.com/) |
| Marine traffic | Nearby vessels and a worldwide sample of [cruise ships](https://www.wikidata.org/wiki/Q39804), combined by vessel ID. Click a vessel to see [destination, ETA and registry facts](MAP-DETAILS.md) where available. | [Wikidata](https://www.wikidata.org/) · [AISHub contributors](https://www.aishub.net/) · [Open Waters AIS](https://openwaters.io/api/ais/) |
| Flight restrictions | Highlights up to eight mapped, time-limited U.S. notices. Shows active and upcoming windows, distance, altitude and NOTAM number. | [FAA temporary flight restrictions](https://tfr.faa.gov/) |
| Flight map | Offline coastlines, cities, terrain, main roads, airport codes, summits and US lookout sites. Landmarks share the background across maps. | [Natural Earth](https://www.naturalearthdata.com/) · [GeoNames](https://www.geonames.org/) · [OurAirports](https://ourairports.com/data/) · [Offline atlas](third_party/maps/README.md) |
| Marine map | Coastlines, cities and landmarks. Marine traffic adds dashed international routes and US shipping lane and fairway outlines. | [Eurostat SeaRoute](https://github.com/eurostat/searoute) · [NOAA / US Coast Guard](https://gis.charttools.noaa.gov/arcgis/rest/services/NavigationChartData/MarineTransportation/MapServer/0) · [Natural Earth coastlines](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-land/) · [GeoNames cities](https://download.geonames.org/export/dump/readme.txt) · [Offline atlas](third_party/maps/README.md) |
| World flights | Global count of tracked aircraft with airborne and ground totals where available. | [adsb.lol statistics](https://www.adsb.lol/live) · [Optional `aircraft.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Trains | Train type, speed, direction and route or service details where available. Includes freight in Finland and local reports. Fading trails and offline rail lines. | [Amtraker](https://amtraker.com/) · [Fintraffic](https://www.digitraffic.fi/en/railway-traffic/) · [Optional local CSV](MAP-DETAILS.md#local-train-reports) · [Natural Earth](third_party/maps/README.md#transport-layers) |
| Highway incidents | Reported road hazards, closures and construction in California and British Columbia. | [California Highway Patrol](https://media.chp.ca.gov/) · [DriveBC](https://api.open511.gov.bc.ca/help) |
| Roads | Main road lines worldwide, with additional street detail in Map at 30 miles or closer. | [Natural Earth](third_party/maps/README.md#transport-layers) · [OpenFreeMap](https://openfreemap.org/) · [OpenStreetMap](https://www.openstreetmap.org/copyright) |
| Traffic cams | Map only. Click a California highway camera for its public image, road, district and county. | [Caltrans CCTV](https://cwwp2.dot.ca.gov/documentation/cctv/cctv.htm) |
| Maritime chokepoints | Major maritime passages with dated transit counts, vessel mix and a prior-week comparison when available. | [IMF PortWatch](https://portwatch.imf.org/) · [Daily transits](https://www.arcgis.com/home/item.html?id=3da2b9ca97684916b75c4013f95d18ab) |
| Aircraft emergencies | Fresh regional transponder codes 7500, 7600 and 7700. The cause is unconfirmed. | [adsb.lol](https://www.adsb.lol/docs/open-data/api) |

## Radio

| Reading | What it shows | Sources |
| --- | --- | --- |
| HAM repeaters | Nearby amateur repeaters with callsign, frequency, offset, tone and mode. | [HearHam](https://hearham.com/) · [Offline catalog](third_party/stations/README.md) · [Optional `repeaters.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| AM / FM radio | Nearby US broadcast stations, frequencies, cities and service classes. | [US AM towers](https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_AM_Transmission_Towers/FeatureServer/0) · [US FM towers](https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_FM_TransTowers/FeatureServer/0) · [Optional `broadcast.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Weather radio | Nearby US weather transmitters, frequencies and rated power. | [NOAA Weather Radio](https://www.weather.gov/nwr/) · [Offline catalog](third_party/stations/README.md) |
| HF propagation | Estimated daytime and nighttime radio band conditions and solar indices. | [N0NBH / HamQSL](https://www.hamqsl.com/solar.html) |
| APRS traffic | Highlights up to eight stations within 100–500 miles, with scrolling comments, visible station stats and an on-demand packet viewer. | [APRS World](https://aprs.world/) · Local CSV · [APRS-IS](https://www.aprs-is.net/Connecting.aspx) · [Tier 2 network](https://aprs2.net/) · [Optional `aprs.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Cell towers | Off by default. Recorded US tower locations, licensees, structure types and heights. | [US cellular tower inventory](https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_CellularTowers/FeatureServer/0) · [Optional `towers.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Amateur passes | Predicted amateur satellite passes and reference radio frequencies. | [CelesTrak](https://celestrak.org/) · [SGP4](https://github.com/aholinch/sgp4) · [AMSAT](https://www.amsat.org/) |

## Space

| Reading | What it shows | Sources |
| --- | --- | --- |
| Rocket launches | Upcoming launches within the selected radius, with mission, provider, pad, status and countdown. | [The Space Devs](https://thespacedevs.com/) · [Launch Library 2](https://thespacedevs.com/llapi) |
| Satellite grid | Estimated satellite positions, distances and purpose labels for recognized objects. Markers move on the full size map and fade at world scale. | [CelesTrak](https://celestrak.org/) · [SGP4](https://github.com/aholinch/sgp4) · [Satellite labels](src/satellites.cpp) |
| Ground map with cities | Coastlines, cities, terrain and scale-dependent landmarks beneath satellite positions. | [Natural Earth coastlines](https://www.naturalearthdata.com/downloads/10m-physical-vectors/10m-land/) · [GeoNames cities](https://download.geonames.org/export/dump/readme.txt) · [Offline atlas](third_party/maps/README.md) |
| Solar activity | Geomagnetic activity, solar wind, radio flux and X-ray history. | [NOAA SWPC](https://services.swpc.noaa.gov/) |
| ISS visibility | Predicted passes of the sunlit International Space Station during local darkness. | [CelesTrak](https://celestrak.org/) · [SGP4](https://github.com/aholinch/sgp4) · [Local orbit calculations](src/satellites.cpp) |
| Space stations | A moving map follows the ISS and Tiangong in turn. On the full size map, the stations stay on the city-centered map. Shows ground coordinates, a 500-mile radius, path, altitude, orbital speed, course and period. | [CelesTrak stations](https://celestrak.org/NORAD/elements/table.php?GROUP=stations) · [SGP4](https://github.com/aholinch/sgp4) · [Natural Earth](https://www.naturalearthdata.com/) · [GeoNames](https://www.geonames.org/) |
| Orbitals | Wide view of Earth showing the ISS and Tiangong. Recent and predicted ground tracks stop at the horizon. | [CelesTrak stations](https://celestrak.org/NORAD/elements/table.php?GROUP=stations) · [SGP4](https://github.com/aholinch/sgp4) · [Natural Earth](https://www.naturalearthdata.com/) · [GeoNames](https://www.geonames.org/) |
| Star chart | Local horizon and constellations, bright stars, Sun, Moon and naked-eye planets. Highlights a prominent object with elevation, azimuth and apparent magnitude. Also draws the sky beyond Earth on the full size map. | [Astronomy Engine](https://github.com/cosinekitty/astronomy) · [D3-Celestial](https://github.com/ofrohn/d3-celestial) · [Catalog license](third_party/sky/LICENSE) |
| Moon | Lunar phase, illumination, distance, moonrise and moonset. | [Astronomy Engine](https://github.com/cosinekitty/astronomy) |
| Sun | Sun position, dawn, sunrise, sunset and dusk at the selected location. | [Astronomy Engine](https://github.com/cosinekitty/astronomy) |
| Planets | Sun-centered map of all eight planets, including Earth. The highlighted planet shows its distance from the Sun, orbital speed, ecliptic coordinates and sunlight travel time. | [Astronomy Engine](https://github.com/cosinekitty/astronomy) |
| Asteroids | Upcoming close approaches to Earth with distance, speed and estimated size. | [NASA JPL Close Approach Data](https://ssd-api.jpl.nasa.gov/doc/cad.html) |
| Meteor showers | Estimated peak times and sky positions for nine major meteor showers. | [IMO](https://www.imo.net/) · [Astronomy Engine](https://github.com/cosinekitty/astronomy) · [HUD calculations](src/ephemeris.cpp) |
| Starlink trains | Predicted groups of Starlink satellites from the same launch passing close together. | [CelesTrak](https://celestrak.org/) · [SGP4](https://github.com/aholinch/sgp4) · [Local orbit calculations](src/satellites.cpp) |
| Day and night | World map showing the current boundary between daylight and darkness. | [Astronomy Engine](https://github.com/cosinekitty/astronomy) · [Natural Earth](https://www.naturalearthdata.com/) |
| Reentries | Estimated atmospheric reentry windows for tracked objects. | [SIS](https://sicto.si/api/sis-reentry.php?a=list) · [Optional `reentry.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Voyager | Distance, one-way light travel time and radial speed relative to Earth for both probes. | [JPL Horizons](https://ssd.jpl.nasa.gov/horizons/) |
| Deep Space Network | Active spacecraft links, ground station, dish, band, pointing angles and reported signal power and data rate. | [NASA/JPL DSN Now](https://eyes.nasa.gov/apps/dsn-now/) · [DSN XML](https://eyes.nasa.gov/dsn/data/dsn.xml) |
| Juno dashboard | Jupiter and its four Galilean moons, Juno’s position or direction, one-way light time and the next predicted perijove as seen from Earth. | [Juno Perijove Tools](https://github.com/ChrisToumanian/juno-perijove-tools) · [JPL Horizons](https://ssd.jpl.nasa.gov/horizons/) · [NAIF orbit schedule](https://naif.jpl.nasa.gov/pub/naif/JUNO/kernels/spk/juno_pred_orbit.orb) · [Astronomy Engine](https://github.com/cosinekitty/astronomy) |
| Above horizon | Estimated number of satellites above the local horizon, split into Starlink and others. | [CelesTrak](https://celestrak.org/) · [SGP4](https://github.com/aholinch/sgp4) |

## Environment

| Reading | What it shows | Sources |
| --- | --- | --- |
| Weather | Current temperature and conditions, daily low and high, and chance of precipitation. | [Open-Meteo forecast](https://open-meteo.com/en/docs) |
| Weekly forecast | Seven days of weather symbols, highs, lows and precipitation chances. | [Open-Meteo forecast](https://open-meteo.com/en/docs) |
| Topography | Windowed Map background with land and seabed contours. On by default. | [Mapzen Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) · [Source credits](https://github.com/tilezen/joerd/blob/master/docs/attribution.md) |
| Waterways | Windowed Map rivers, streams, canals, lakes, reservoirs and close-up coastlines. On by default. The offline coast remains available when disabled. | [OpenFreeMap](https://openfreemap.org/) · © [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) |
| Earthquakes | Earthquakes over the past day with magnitude and depth. The local reading covers 250 miles. Windowed Map can show more distant events. | [USGS](https://earthquake.usgs.gov/earthquakes/feed/v1.0/geojson.php) |
| Fire hotspots | Satellite detections of intense heat in the past day, including possible fires. | [NASA FIRMS](https://firms.modaps.eosdis.nasa.gov/) |
| Active fires | US wildfire origins, acres, containment and update times. Windowed Map can extend beyond the local 250-mile range. The full-size map adds available boundaries. | [NIFC WFIGS perimeters](https://services3.arcgis.com/T4QMspbfLg3qTGWY/arcgis/rest/services/WFIGS_Interagency_Perimeters/FeatureServer/0) · [NIFC WFIGS current incidents](https://services3.arcgis.com/T4QMspbfLg3qTGWY/arcgis/rest/services/WFIGS_Incident_Locations_Current/FeatureServer/0) |
| Lightning | Recent lightning flashes near the selected location where coverage is available. Off by default. | [WxAlerts](https://api.wxalerts.org/) |
| Air quality | Modeled US air quality index with a color-coded status, pollutant levels and overhead smoke where available. | [AirNow AQI categories](https://www.airnow.gov/aqi/aqi-basics/) · [Open-Meteo Air Quality](https://open-meteo.com/en/docs/air-quality-api) · [CAMS](https://atmosphere.copernicus.eu/) · [NOAA HMS](https://www.ospo.noaa.gov/products/land/hms.html) · [WildfireData](https://wildfiredata.dev/) |
| Air pollution map | Hourly 280-mile map of estimated US AQI with nearby cities, coastlines and the regional peak. The HUD interpolates 77 model samples. | [Open-Meteo Air Quality](https://open-meteo.com/en/docs/air-quality-api) · [CAMS](https://atmosphere.copernicus.eu/) |
| Weather radar | Up to four recent precipitation radar frames. When enabled, the full-size map includes cloud cover and rain. Off by default. | [RainViewer](https://www.rainviewer.com/api.html) · [Open-Meteo cloud cover](https://open-meteo.com/en/docs) |
| Volcanoes | Monitored US volcanoes with elevated alert levels. | [USGS Volcano Hazards Program](https://volcanoes.usgs.gov/) |
| Parks | Offline national, state, provincial and local park outlines where mapped. Select a tree for the park type, distance and bearing. Off by default. | [OpenFreeMap](https://openfreemap.org/) · © [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) |
| Ocean buoys | Off by default. Highlights up to eight nearby buoy reports for waves, wind, water temperature and swell. | [NOAA NDBC](https://www.ndbc.noaa.gov/) |
| Tides | Next high and low tides and a 48-hour prediction for a nearby US tide gauge. | [NOAA CO-OPS](https://tidesandcurrents.noaa.gov/) · [Offline catalog](third_party/stations/README.md) |
| Weather alerts | Active US weather alerts for the selected location, including severity. Windowed Map adds regional warnings with available outlines. | [US National Weather Service](https://www.weather.gov/documentation/services-web-api) |
| Radiation | Ambient gamma dose rates from monitoring stations in Germany or a local file. | [German BfS](https://odlinfo.bfs.de/) · [Optional `radiation.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Quake count | Worldwide earthquake count and hourly distribution over the past 24 hours. | [USGS](https://earthquake.usgs.gov/earthquakes/feed/v1.0/geojson.php) |
| Snowpack | Modeled snow depth and snowfall over the past 24 hours. | [Open-Meteo forecast](https://open-meteo.com/en/docs) |
| Air pressure | Sea-level pressure and its trend over the past day. | [Open-Meteo forecast](https://open-meteo.com/en/docs) |
| Weather stations | Nearby aviation weather stations with identifiers, locations and elevations. | [NOAA Aviation Weather Center](https://aviationweather.gov/data/api/) |
| Airport weather | Airport observations including flight category, visibility, temperature and wind. | [NOAA Aviation Weather Center](https://aviationweather.gov/data/api/) |
| Global disasters | Recent disaster reports with severity, affected areas, impact and a link to the original report. | [Global Disaster Alert and Coordination System](https://www.gdacs.org/) |
| Natural events | Latest reported positions of open natural events including storms, floods, landslides, dust and sea ice. | [NASA EONET](https://eonet.gsfc.nasa.gov/docs/v3) |

## Time and place

| Reading | What it shows | Sources |
| --- | --- | --- |
| Local clock | Time bar clock in local 24-hour time or UTC when selected. | [Windows time](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtimeasfiletime) |
| Date | Date on the time bar in the selected time zone. | [Windows time zones](https://learn.microsoft.com/en-us/windows/win32/api/timezoneapi/nf-timezoneapi-systemtimetotzspecificlocaltimeex) |
| Uptime | Elapsed time since Windows started, shown on the time bar. | [Windows uptime](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-gettickcount64) |
| 24-hour clock | Full-size local or UTC clock with the date and astronomical readings. | [Windows UTC](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtimeasfiletime) |
| Julian date | Julian date and modified Julian date calculated from UTC. | [Windows UTC](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtimeasfiletime) · [HUD calculations](src/ephemeris.cpp) |
| GPS week | GPS week number, day, seconds into the week and offset from UTC. | [Windows UTC](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtimeasfiletime) · [HUD leap-second table](src/ephemeris.cpp) |
| Sidereal time | Local and Greenwich mean sidereal time for tracking the sky. | [Windows UTC](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtimeasfiletime) · [HUD calculations](src/ephemeris.cpp) |
| Grid locator | Maidenhead amateur radio grid code for the selected location. | [City search](https://open-meteo.com/en/docs/geocoding-api) · [GeoNames](https://www.geonames.org/) · [HUD calculations](src/ephemeris.cpp) |
| Magnetic north | Estimated angle between magnetic and true north at the selected location. | [NOAA / BGS World Magnetic Model](https://www.ncei.noaa.gov/products/world-magnetic-model) · [HUD calculations](src/ephemeris.cpp) |
| Coordinates | WGS84 latitude and longitude of the selected city or postal code. | [City search](https://open-meteo.com/en/docs/geocoding-api) · [GeoNames](https://www.geonames.org/) |
| Antipode | Coordinates of the point directly opposite the selected location on Earth. | [City search](https://open-meteo.com/en/docs/geocoding-api) · [GeoNames](https://www.geonames.org/) · [HUD calculations](src/ephemeris.cpp) |
| World clocks | Local times and dates for ten cities using Windows time-zone rules. | [Windows UTC](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtimeasfiletime) · [Windows time zones](https://learn.microsoft.com/en-us/windows/win32/api/timezoneapi/nf-timezoneapi-systemtimetotzspecificlocaltimeex) |
| Event history | The last 36 session events and live feed receipts, with provider, topic and decoded size in a full-width log. Times follow the local or UTC setting. | [HUD event log](src/instruments.cpp) · [Windows UTC](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsystemtimeasfiletime) |

## Infrastructure

| Reading | What it shows | Sources |
| --- | --- | --- |
| PC power | Live watts and a short trend. The source label identifies the CPU, GPU, or both. | [Component sensors](src/telemetry.cpp) |
| Energy consumption | Sampled energy for this session, local day and month, in Wh or kWh. Each source has its own totals. | [Power integration](src/energy.cpp) |
| CPU power | CPU package power and recent peak in watts. | [Libre Hardware Monitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) · [Open Hardware Monitor](https://openhardwaremonitor.org/) · [Optional `power.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| GPU power | Current and recent peak graphics card power in watts. | [NVIDIA NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) · [Libre Hardware Monitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) · [Open Hardware Monitor](https://openhardwaremonitor.org/) · [Optional `power.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| UPS telemetry | Backup power status, load, input voltage and remaining runtime where available. | [Windows UPS](https://learn.microsoft.com/en-us/previous-versions/aa394503%28v%3Dvs.85%29) · [Network UPS Tools](https://networkupstools.org/) · [Optional `ups.csv`](INSTRUMENTS.md#privacy-and-optional-inputs) |
| Battery health | Full-charge capacity compared with the battery’s original design capacity. | [Windows battery data](src/telemetry.cpp) |
| Grid load | Electricity demand in the California ISO region, in megawatts, with generation details. | [California ISO](https://www.caiso.com/todays-outlook) · [CAISO demand](https://www.caiso.com/outlook/current/demand.csv) · [CAISO generation](https://www.caiso.com/outlook/current/fuelsource.csv) |
| Renewables | Renewable share of California ISO generation, excluding imports and batteries. | [California ISO](https://www.caiso.com/todays-outlook) · [CAISO generation](https://www.caiso.com/outlook/current/fuelsource.csv) |
| Generation mix | Shares of California ISO generation from solar, wind, nuclear, gas, hydro and other sources. | [California ISO](https://www.caiso.com/todays-outlook) |
| Grid capacity | Demand relative to demand plus the available four-hour capacity in the California ISO region. | [California ISO](https://www.caiso.com/todays-outlook) |
| Grid forecast | Remaining day-ahead demand curve and projected peak in MW with Pacific time. | [California ISO](https://www.caiso.com/todays-outlook) |
| Power plants | Highlights up to eight nearby plants rated 10 MW or more, with fuel and capacity, within 250 miles. | [WRI Global Power Plant Database, 2021](third_party/energy/README.md) |
| Solar potential | Estimated 24-hour output of a flat 1 kWp reference array at your selected location. | [Open-Meteo shortwave radiation](https://open-meteo.com/en/docs) · [Model](src/feeds.cpp) |
| Reservoirs | Storage and percentage of capacity for nearby California reservoirs. | [California DWR / CDEC](https://cdec.water.ca.gov/) · [Reservoir dataset](https://services.arcgis.com/aa38u6OgfNoCkTJ6/ArcGIS/rest/services/CDEC_Reservoir_Levels_Daily_Updated_Points/FeatureServer/0) |
| National economies | Latest annual GDP in current US dollars, marked near the country center with the reporting year. | [World Bank](https://data.worldbank.org/indicator/NY.GDP.MKTP.CD) |

## News

All five readings filter for English. The map can include older, dated coverage in quiet areas. [How the local news queue works](MAP-DETAILS.md#map-bulletins)

| Reading | What it shows | Sources |
| --- | --- | --- |
| World headlines | Leading stories from three or more outlets. The map includes additional placeable reports within the chosen time window. | [FairGazette](https://fairgazette.com/) · [Syndication](https://fairgazette.com/open-syndication) |
| Local news | Any topic within 50 miles of the saved place or around the area being explored on the map. City pins are approximate. | [FairGazette area search](https://fairgazette.com/developers) and linked publishers. Regional feeds include [ABC7](https://abc7.com/feed/), [KTLA](https://ktla.com/news/local-news/feed/), [Los Angeles Times](https://www.latimes.com/local/rss2.0.xml), [FOX 5](https://fox5sandiego.com/news/local-news/feed/) and [10News](https://www.10news.com/news/local-news.rss) in Southern California, [ABC7 NY](https://abc7ny.com/feed/) and [PIX11](https://pix11.com/news/local-news/feed/) in New York, plus [The Japan Times](https://www.japantimes.co.jp/feed/) and [Tokyo Reporter](https://www.tokyoreporter.com/feed/) near Tokyo. |
| Google News | Personal RSS reader for cities in view or near your saved location. Includes publisher links and approximate city pins. | [Google News RSS](https://news.google.com/rss/search?q=Nairobi&hl=en-KE&gl=KE&ceid=KE%3Aen) for personal, non-commercial use · [GeoNames](https://www.geonames.org/) |
| Conflict reports | Recent coverage with a summary, date and publisher links. Only stories with a supported location get pins. | [FairGazette](https://fairgazette.com/) and linked publishers |
| Cyber incidents | Reports of breaches, ransomware and other incidents. Markers refer to reported areas, without inferring who was responsible. | [FairGazette](https://fairgazette.com/) and linked publishers |
