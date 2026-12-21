# NORAD@home instrument guide

This guide covers the Default preset, ten category modes and 95 additional readings and layers in NORAD@home. Date, uptime and clock share a rotating wide bar. Provider names, station identifiers and reports retain their original spelling.

![Examples of the Moon, earthquakes, repeaters, daylight, space weather and airports](docs/instrument-preview.png)

## Try a reading

1. Right-click the tray icon and open **Settings → Readings**.
2. Jump to one of the ten categories on the left or scroll through all the readings on the right. Click a reading’s name to bring it into view. An off reading turns on, unlocked. Clicking an enabled name toggles its lock. Use the separate switch to turn it off and remove the lock.
3. Choose an [operating mode](#operating-modes) to start with a category. Turn on any additional readings you like. Selecting a preset or using **Clear all** clears the locks. Otherwise, locks save with your settings.

Locked readings keep updating and stay visible while the other slots rotate. Each grid has separate limits for large panels and wide bars. Date, uptime and clock share one bar. An explicit preview can use a fully locked slot for about 30 seconds before the locked reading returns.
4. Use **General** to change the city shared by the location-based displays. The HUD uses your PC’s local time in 24-hour format. Enable **General → Use UTC (Zulu)** to switch to UTC. A **Z** suffix marks UTC. Times marked **PT** are Pacific time.
5. A highlighted marker and its side readings change together. Empty feeds stay out of automatic rotation. A manual view can display **Updating**, **No reports**, **No sensor** or a pass availability message. After starting the app, give the feeds time to load.

![The additional instrument switches in Settings](docs/instrument-settings.png)

**Event priority** can bring a significant nearby earthquake, a nearby wildfire, nearby lightning, a severe weather alert, solar activity, an approaching visible ISS pass or a very close aircraft into view. Confirmed launch countdowns take precedence on the launch strip. With priority on, music and thermal readings can also move forward. **Hold layout** and a manual selection take precedence over automatic focus changes. Optional **Sound effects** start off. **Time and place → Event history** mixes these events with incoming feed updates in a full-width terminal. The last 36 entries stay in memory until you quit.

These are informational displays. Network delays, outages, model errors and incomplete regional coverage can leave gaps. Use official alerts for emergencies and approved navigation information for flight and marine operations.

## Operating modes

Choose **Mode** in the Windows app, **Operating mode** in the tray menu or at the top of **Settings → Readings**. When you select a named mode, its [category](READINGS.md) switches on and the other readings switch off. Add or remove any reading. The current selection survives a restart. Choose a mode again to restore its default readings, even if that mode is already active. Choose **Default** to restore the original reading switches and clear reading locks. Your location, appearance and **Full size map** setting stay as you set them.

The top of the window’s **Mode** menu has checkmarks for **Event priority** and **Sound effects**. They control the same settings as the Readings tab. **Clear all** changes to **Turn all on** when every reading is off.

| Mode | Readings |
| --- | --- |
| [System](READINGS.md#system) | PC activity, drives, audio, music, battery, meter and history graph |
| [Hardware](READINGS.md#hardware) | Temperatures, fans, drive health, latency, connectivity and local services |
| [Network](READINGS.md#network) | Download, upload, adapter, public IP, Internet outages and subsea cables |
| [Traffic](READINGS.md#traffic) | Aircraft, marine traffic including cruise ships, temporary flight restrictions, world flight counts, trains, highway incidents, roads, traffic cams, maritime chokepoints and aircraft emergencies |
| [Radio](READINGS.md#radio) | Radio stations, propagation, cell towers and amateur passes |
| [Space](READINGS.md#space) | Launches, satellites and counts above the horizon, crewed stations, Orbitals, star chart, solar activity, astronomy, Voyager, the Deep Space Network and Juno |
| [Environment](READINGS.md#environment) | Local and airport weather, weather stations, parks, pressure, snowpack, earthquakes and counts, air, fire and ocean conditions, global disasters and natural events |
| [Time and place](READINGS.md#time-and-place) | Time bar, clocks, coordinates, magnetic north and event history |
| [Infrastructure](READINGS.md#infrastructure) | PC power, energy consumption, battery health, UPS, California grid, nearby plants, local solar potential, reservoirs and national economies |
| [News](READINGS.md#news) | World headlines, Local news, Conflict reports, Cyber incidents and Google News |

The [offline maps](third_party/maps/README.md) show terrain, major roads, airports, mountain peaks and US fire lookouts where space allows. These landmarks share the city layer and stay out of the screen saver rotation. Airport weather remains a separate live reading.

In any mode, enable Date, Uptime or Local clock to add the time bar. The enabled fields share its width. Turn off all three to remove it. Older Orbital and Astronomy selections open as Space, Marine and Aviation as Traffic, Weather as Environment, Regional as Local and Power as Hardware.

![Traffic mode selected with aircraft and marine controls and Radio switched off](docs/traffic-mode.png)

**Clear all** applies to the current mode. It turns off every reading, including the time bar, meter, graph, music, public IP and launches. You can start again with one switch. If the HUD is blank, use the tray icon to open **Readings** and check the selected mode. **Turn all on** enables every reading, including optional inputs. Location, map preferences, event priority and sounds keep their current settings.

## News and regional reports

All five News readings filter for English headlines and excerpts using publisher language tags and offline [Windows language detection](https://learn.microsoft.com/en-us/windows/win32/intl/microsoft-language-detection). The filter can miss short or mixed-language headlines. Publisher names and external articles retain their original languages.

Choose **News** to try all five readings, or use individual switches to keep your current layers. For a broad view, start with **World headlines**. For a town or neighborhood, use **Local news**. Click a newspaper on the Windows map for the report, update and first-seen times, topics, source count and available links. The tray’s **News** menu also lists the current stories and links while using the desktop widget.

The app checks [FairGazette](https://fairgazette.com/developers) about every five minutes in Map and every 15 minutes in the widget. The world reading ranks clusters covered by at least three publishers and rotates the top twelve. Local news accepts single-source reports on any topic. The widget starts with the closest reports within 50 miles of the saved location. Map sends a center rounded to two decimal places and a radius reaching the corners. When that radius exceeds 300 miles, Local news checks about once a minute, alternating full-area searches with searches around towns across the visible map. Moving the map can request a new area after a short cooldown. No account is needed.

**Google News** reads personal RSS searches directly from this computer. Its switch is independent and on by default. Existing Default and News profiles with Local news enabled gain it on upgrade. The reader sends public town names and regional qualifiers to an English edition. It can use the selected town or nearby names from the offline GeoNames index. It preserves the publisher credit and Google News article link. Its [RSS feed notice](https://news.google.com/rss/search?q=Nairobi&hl=en-KE&gl=KE&ceid=KE%3Aen) specifies personal, non-commercial use. Coverage and automatic location matches vary.

Near supported regions the app also reads [ABC30](https://abc30.com/feed/), [Mariposa Gazette](https://www.mariposagazette.com/feed/) and [Sierra News Online](https://sierranewsonline.com/feed/) in central California, along with [ABC7](https://abc7.com/feed/), [KTLA](https://ktla.com/news/local-news/feed/), [Los Angeles Times](https://www.latimes.com/local/rss2.0.xml), [FOX 5](https://fox5sandiego.com/news/local-news/feed/) and [10News](https://www.10news.com/news/local-news.rss) in Southern California, [ABC7 NY](https://abc7ny.com/feed/) and [PIX11](https://pix11.com/news/local-news/feed/) in New York, plus [The Japan Times](https://www.japantimes.co.jp/feed/) and [Tokyo Reporter](https://www.tokyoreporter.com/feed/) near Tokyo. It looks for named cities in the feed’s headline, tags and excerpt. No coordinates are sent to the publishers. Feeds are checked about every 15 minutes and reused as you pan. Article pages open only when you follow a link.

FairGazette supplies short automated summaries, credited under the [FairGazette Open Syndication License](https://fairgazette.com/open-syndication). Use the original publisher links for full coverage. The map checks for a primary city or neighborhood supported by the report text. Place names can be ambiguous and coverage varies, particularly in small towns. Conflict and cyber stories describe published reports. A marker indicates an approximate affected area. It cannot establish an attack’s origin or the precise site of an incident.

**Traffic cams** is a Windows Map layer. It requests directories for up to two nearby California districts and opens a Caltrans image in the browser only when you click **Open camera**. **Highway incidents** checks the California Highway Patrol and DriveBC in British Columbia. **Roads** controls the offline road atlas and close-up streets separately. **Aircraft emergencies** shares the regional flight feed and its request budget. The display accepts reported 7500, 7600 or 7700 signals with a position age up to 90 seconds and expires the signal two minutes after observation. Signal coverage depends on receiver coverage and the timing of each sample.

**Global disasters** checks GDACS about every 15 minutes. **Natural events** checks NASA EONET every 30 minutes for recent open events. **Maritime chokepoints** and **National economies** check daily. PortWatch counts have a reporting delay. The World Bank figures are annual totals with the year shown.

## Where the readings come from

Refresh times are nominal while the HUD is active. Ordinary online readings refresh when visible, requested, or being prepared for an upcoming slot. The scheduler looks ahead about five seconds before a scheduled switch. The full-size map also needs its dimmed layers for context and to choose the next group. Enabled alerts and shared data sources can stay active between appearances. Local sampling and history are separate from online requests. Switching between cached contacts, playing radar frames and updating countdowns do not issue new requests. Location changes invalidate local results. Multiple readings can share a request. Network polling uses two background slots for the new instruments. A failed refresh can leave the last usable sample on screen for up to two refresh periods. Expired severe alerts and lightning reports are removed.

### Traffic

Red markers identify aircraft and vessels associated with fire, rescue, medical services or law enforcement when an operator, callsign, vessel name or service type is recognized. Vessel types follow the [US Coast Guard AIS encoding guide](https://navcen.uscg.gov/sites/default/files/pdf/AIS/USCG_Encoding_Guide_7_1_26.pdf#page=2). Identification is incomplete and does not confirm an active mission.

Open **Settings → Readings → Traffic** and click the name of either reading. The map centers on the shared location. A numbered marker groups nearby reports. The highlighted report changes every four seconds. Both maps refresh every five minutes and are for situational awareness only. Use official briefings and charts for navigation.

**Flight grid** prioritizes identifiable firefighting callsigns, fire service operators and government aircraft before routine traffic. The [FAA identifier list](https://www.faa.gov/air_traffic/publications/atpubs/cnt_html/chap3_section_3.html) and [special callsigns](https://www.faa.gov/air_traffic/publications/atpubs/cnt_html/chap3_section_4.html) inform the local lookup. Optional [readsb fields](https://github.com/wiedehopf/readsb/blob/dev/README-json.md) provide type, operator and the military flag. These clues cannot confirm an active assignment. No extra aircraft lookup is needed.

**Flight restrictions** uses the [FAA TFR map](https://tfr.faa.gov/) and the [FAA list and map guide](https://tfr.faa.gov/tfr3/AboutTFRWebsite.pdf). The HUD downloads the nationwide map, then looks up the closest notices’ XML schedules by NOTAM number. It reuses unchanged schedules in memory. It starts at 250 miles and widens to fit up to ten distinct notices, highlighting up to eight. Distances approximate the center of the nearest mapped area. Red means active, with time to expiry. The primary color means upcoming, with time until the start. Local and UTC times follow General settings.

The HUD includes mapped events with explicit start and end times spanning at most 90 days. It skips indefinite restrictions and notices without usable geometry or schedules. A notice with several areas counts once. Its outlines show the combined footprint and its status reflects any active window for that notice. Read the FAA notice for exact boundaries, altitude limits, exceptions and conditions. A temporary event may occur near a base.

**Marine traffic** merges the freshest report for each vessel with a worldwide cruise sample. The local search follows the center of the Windows map even at a 2,000-mile zoom. Its radius is 50 to 340 miles, adjusted for latitude and provider limits. The cruise survey uses [Open Waters AIS](https://openwaters.io/api/ais/) passenger map tiles and [AISHub contributors](https://www.aishub.net/) for recent position reports. The HUD requests matching maritime mobile service identities (MMSIs) in batches of ten and ranks the returned coordinates on your PC. These requests send ship identifiers, without your city. The regular cruise survey includes passenger types 60–69 reported within the past hour. A [ship search](MAP-DETAILS.md#map-search) can find older reports up to 48 hours old. Coverage depends on receivers, the map sample and the catalog. Ferries and other passenger ships without a cruise match can still appear in the local search. Personal, noncommercial display only. See [provider credits](https://openwaters.io/ais/faq/license/) and [AISHub terms](https://www.aishub.net/terms).

The bundled [identifier list](src/cruise-mmsi.inc) and [search names](src/cruise-names.inc) use [Wikidata](https://www.wikidata.org/wiki/Q39804) structured data under [CC0](https://creativecommons.org/publicdomain/zero/1.0/). To refresh it, run this [Wikidata query](https://query.wikidata.org/) and keep unique nine-digit vessel MMSIs starting with 2 through 7.

```sparql
SELECT DISTINCT ?mmsi WHERE {
  ?ship wdt:P31/wdt:P279* wd:Q39804 .
  ?ship wdt:P587 ?mmsi .
}
ORDER BY ?mmsi
```

For the name index, also select `?ship ?name` and add `?ship rdfs:label ?name . FILTER(LANG(?name)="en")` inside the query. Keep unambiguous names for identifiers in the bundled list.

| Reading | Data and coverage | Refresh |
| --- | --- | --- |
| World flights | [adsb.lol](https://www.adsb.lol/live) tracked aircraft and ground count. Totals depend on receiver coverage and the provider’s public statistics page. | 15 min |
| Trains | [Amtraker](https://amtraker.com/) passenger services in North America, [Fintraffic / digitraffic.fi](https://www.digitraffic.fi/en/railway-traffic/) in Finland and optional local train reports. Includes freight where reported. | 5 min |
| Highway incidents | Closures, hazards and construction from [CHP](https://media.chp.ca.gov/) and [DriveBC](https://api.open511.gov.bc.ca/help). | 10 min |
| Roads | Offline highways and [OpenFreeMap](https://openfreemap.org/) street detail at 30 miles or closer in Map. | As the view changes |
| Traffic cams | Camera locations and image links from [Caltrans](https://cwwp2.dot.ca.gov/documentation/cctv/cctv.htm). | 1 hour |

### Radio

| Reading | Data and coverage | Refresh |
| --- | --- | --- |
| HAM repeaters | [HearHam](https://hearham.com/) callsigns, frequency, offset, tone and mode. Filter FM, DMR, D-STAR or Fusion and 2 m, 70 cm or other bands. Local CSV can replace the catalog. | Offline, reread daily |
| AM / FM radio | US [FM](https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_FM_TransTowers/FeatureServer/0) and [AM](https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_AM_Transmission_Towers/FeatureServer/0) infrastructure records. Station, frequency, city, class and service. Format and transmitter power are supported with local data. | Daily |
| Weather radio | [NOAA Weather Radio](https://www.weather.gov/nwr/) US transmitter locations, frequency and rated power where listed. | Offline |
| HF propagation | [N0NBH / HamQSL](https://www.hamqsl.com/solar.html) day and night band estimates, solar flux, K index and X-rays. | 30 min |
| APRS traffic | [APRS World](https://aprs.world/), local CSV or an opt-in [APRS-IS](https://www.aprs-is.net/Connecting.aspx) receive-only sample from the [Tier 2 network](https://aprs2.net/). Moving and weather stations where packets include telemetry. | 5 min |
| Cell towers | Off on a new setup. [US cellular tower inventory](https://services1.arcgis.com/CD5mKowwN6nIaqd8/arcgis/rest/services/Infrastructure_HVRA_Source_Data_CellularTowers/FeatureServer/0). Historical licensee, structure and height. This cannot identify your active cell or verify current carrier technology. Local CSV can supply those labels. | Daily |
| Amateur passes | [CelesTrak](https://celestrak.org/) orbital elements and [AMSAT](https://www.amsat.org/) frequency references for SO-50, AO-91 and ISS FM. Frequencies are reference values. Service availability varies. | Local prediction every 30 min |

### Space

| Reading | Data and coverage | Refresh |
| --- | --- | --- |
| Solar activity | [NOAA SWPC](https://services.swpc.noaa.gov/) Kp, solar wind, proton density, Bz, F10.7 radio flux, G/R/S scales and a logarithmic GOES X-ray history. An X-class reading or a level 3 or greater event can trigger priority. | 15 min |
| ISS visibility | [CelesTrak](https://celestrak.org/) and [SGP4](https://github.com/aholinch/sgp4). Up to six days ahead, limited by element age. Requires at least 10° elevation, a sunlit spacecraft and a Sun at least 6° below the observer’s horizon. Cloud cover and obstructions can prevent observation. | Local prediction every 30 min |
| Space stations | Follows ISS (25544) and Tiangong’s Tianhe core (48274) independently of the local satellite filters. [SGP4](https://github.com/aholinch/sgp4) estimates the ground track from the shared [CelesTrak](https://celestrak.org/) cache. The marker represents the station, regardless of current crew occupancy. | Local each second, station changes every 15 s, shared catalog every 6 h |
| Orbitals | Uses the same [CelesTrak](https://celestrak.org/) data and [SGP4](https://github.com/aholinch/sgp4) predictions to plot the near side of Earth with station tracks. | Local updates, shared catalog every 6 h |
| Star chart | [Astronomy Engine](https://github.com/cosinekitty/astronomy) projects the [D3-Celestial](https://github.com/ofrohn/d3-celestial) stars and figures for all 88 constellations. The chart highlights up to 12 prominent figures above the horizon and up to seven bright objects. During daylight only the Sun and Moon can be selected. The calculation assumes clear skies. | Offline every minute |
| Moon, Sun | [Astronomy Engine](https://github.com/cosinekitty/astronomy) phase, illumination, distance, rise and set, civil twilight and local sky positions. Moon shading is schematic. | Local every 5 min |
| Planets | [Astronomy Engine](https://github.com/cosinekitty/astronomy) calculates Sun-relative positions and velocities for Mercury through Neptune. Viewed from ecliptic north, longitude increases counterclockwise from the right. Rings are evenly spaced and planet sizes are exaggerated. The selected planet shows its distance in AU, orbital speed, ecliptic longitude and latitude, and light travel time from the Sun. | Local every 5 min |
| Asteroids | [NASA JPL Close Approach Data](https://ssd-api.jpl.nasa.gov/doc/cad.html) upcoming encounters within 0.1 AU, relative speed and lunar distances. An estimated diameter uses absolute magnitude and an assumed albedo of 0.14 when measured size is absent. | 6 h |
| Meteor showers | Approximate peak solar longitudes and radiant positions for nine major showers using [IMO](https://www.imo.net/) calendar conventions and Astronomy Engine. The times are estimates. | Local every 5 min |
| Starlink trains | A candidate requires at least four low-orbit satellites from a shared launch passing a similar sky sector within 90 seconds. This is a geometric estimate and makes no claim about brightness. The separate Satellite grid filter only affects that grid. | Local every 30 min |
| Day and night | Local solar terminator over [Natural Earth](https://www.naturalearthdata.com/) land outlines. | Local every 5 min |
| Reentries | [SIS](https://sicto.si/api/sis-reentry.php?a=list) modeled early, middle and late windows for a limited monitored set. The displayed epoch identifies the observation age. Local CSV accepts additional objects including rocket bodies. The estimates can shift substantially. | 6 h |
| Voyager | [JPL Horizons](https://ssd.jpl.nasa.gov/horizons/) Earth distance, one-way light time and Earth-relative radial speed for each spacecraft. | Daily |
| Deep Space Network | [NASA/JPL DSN Now](https://eyes.nasa.gov/apps/dsn-now/) and its [XML feed](https://eyes.nasa.gov/dsn/data/dsn.xml) supply station, dish, spacecraft ID, band, active directions, antenna angles and available rate and power. | Every 5 minutes |
| Juno dashboard | [JPL Horizons](https://ssd.jpl.nasa.gov/horizons/) supplies Juno’s Jupiter-relative positions and velocities. [NAIF](https://naif.jpl.nasa.gov/pub/naif/JUNO/kernels/spk/juno_pred_orbit.orb) supplies predicted perijoves. [Astronomy Engine](https://github.com/cosinekitty/astronomy) calculates Jupiter and its four Galilean moons. | Daily while running, with local updates every minute |
| Above horizon | [CelesTrak](https://celestrak.org/) orbital data and SGP4 estimates of satellites above the local horizon. | 30 min |

**Juno dashboard** adapts [Juno Perijove Tools](https://github.com/ChrisToumanian/juno-perijove-tools). The selected city sets the viewing angle. Up indicates increasing elevation and right indicates increasing azimuth. The plot follows the moons, with symbols enlarged for legibility. A dim ring marks a moon projected behind Jupiter.

**Juno range** measures distance from Jupiter’s center. **Jupiter ΔZ** measures depth along the line of sight, with positive values farther from Earth than Jupiter. Both use Jupiter’s equatorial radius (1 Rj = 71,492 km). **Az / El** gives azimuth and elevation. **Light time** is the one-way delay to Earth. **PJ** shows the next predicted perijove number and its approximate Earth observation time, including that delay. It follows the local or UTC setting.

The HUD interpolates ten-minute JPL samples in memory. If the trajectory is missing or out of date, **Moons only** keeps the local sky view and hides the spacecraft. The next attempt follows an hour after an unsuccessful download. A missing schedule hides the perijove time.

The existing satellite cache supplies the orbital readings. Running a countdown never downloads new orbital elements on each tick. A pass that cannot be estimated is skipped.

### Environment

**Active fires** skips prescribed fires and incidents reported as contained, controlled or out. A red dot without a name tag marks a fire with no positive acreage reported. Select it to see the available details. A dash means the agency has not supplied a value. A reported 0% stays visible. **CAUTION** appears inside the map when a report less than 24 hours old places the origin within 25 miles, lists at least 100 acres and reports less than 50% containment. This HUD rule can trigger event priority. Reports can lag and fire boundaries can extend beyond the origin. Follow official local alerts for emergency decisions.

**Air quality** uses the [AirNow US AQI categories](https://www.airnow.gov/aqi/aqi-basics/). The status label is green for Good (0–50), your primary color for Moderate (51–100) and Unhealthy for Sensitive Groups (101–150) and red for Unhealthy (151–200), Very Unhealthy (201–300) and Hazardous (301+). The side column keeps your primary color.

**Air pollution map** fills a whole block in both skins and can take the center position in the screensaver. The crosshair marks your selected location and the number beside its name is the modeled US AQI. **Peak AQI** is the highest of the 77 model samples across the region.

Once an hour, the map sends an 11 × 7 grid of coordinates around your chosen location to [Open-Meteo](https://open-meteo.com/en/docs/air-quality-api) in one request. The grid spans 280 miles from west to east. The HUD interpolates the [Copernicus Atmosphere Monitoring Service (CAMS)](https://atmosphere.copernicus.eu/) estimates between samples, then groups the hexagons into color bands. Nearby city values are regional estimates. Small hexagons do not imply street-level accuracy. The map discards incomplete grids and expires the last good data after two hours.

![Simulated active fire report](docs/fire-alert.png) ![Simulated unhealthy air quality](docs/air-bad.png)

| Reading | Data and coverage | Refresh |
| --- | --- | --- |
| Earthquakes | [USGS](https://earthquake.usgs.gov/earthquakes/feed/v1.0/geojson.php) events over the last 24 hours within 250 miles. Windowed Map also shows more distant events. Ring size follows magnitude. M4.5 or higher within 100 miles can trigger priority for 15 minutes. | 5 min |
| Fire hotspots | [NASA FIRMS](https://firms.modaps.eosdis.nasa.gov/) NOAA-20 VIIRS thermal anomalies over 24 hours. Industrial activity and other heat sources can appear. The US subset saves bandwidth. The global response has a 16 MiB limit. | Hourly |
| Active fires | The local reading highlights up to eight US wildfires within 250 miles. Windowed Map can show more reports farther away. Both use data from [NIFC WFIGS](https://services3.arcgis.com/T4QMspbfLg3qTGWY/arcgis/rest/services/WFIGS_Incident_Locations_Current/FeatureServer/0). Distance is to the reported origin. Shows acreage, containment, last update and discovery time when available. The HUD filters the national feed locally. The full-size map requests simplified [WFIGS perimeters](https://services3.arcgis.com/T4QMspbfLg3qTGWY/arcgis/rest/services/WFIGS_Interagency_Perimeters/FeatureServer/0) by incident ID for up to 32 nearby reports. A red point remains when a matching perimeter is unavailable. | 30 min |
| Lightning | [WxAlerts](https://api.wxalerts.org/) GOES GLM optical flashes in the previous 30 minutes in covered parts of the Americas. Flashes can occur within clouds. Reports within 10 miles can trigger priority. | 5 min |
| Air quality | [Open-Meteo](https://open-meteo.com/en/docs/air-quality-api) and [CAMS](https://atmosphere.copernicus.eu/) modeled US AQI, PM₂.₅, PM₁₀, ozone and CO. Where available, an overhead [NOAA HMS](https://www.ospo.noaa.gov/products/land/hms.html) smoke polygon via [WildfireData](https://wildfiredata.dev/) is dated separately. | Hourly |
| Air pollution map | Regional US AQI estimates from [CAMS](https://atmosphere.copernicus.eu/) via [Open-Meteo](https://open-meteo.com/en/docs/air-quality-api), interpolated locally over the built-in coastline and city atlas. | Hourly |
| Weather radar | [RainViewer](https://www.rainviewer.com/api.html) up to four recent radar frames where covered. The timestamp follows the current frame. The map projection is approximate. The full-size map also requests a 77-point [Open-Meteo cloud cover](https://open-meteo.com/en/docs) grid for the selected region while this reading is enabled. Cloud cover is a model estimate. | 15 min for radar, hourly for clouds |
| Volcanoes | [USGS Volcano Hazards Program](https://volcanoes.usgs.gov/) monitored US volcanoes at elevated alert levels. | Hourly |
| Parks | [OpenFreeMap](https://openfreemap.org/) · © [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The [offline atlas](third_party/maps/README.md#parks) supplies simplified outlines and names. Small parks may be missing. The outlines work offline. Selecting a park can look up its public name on Wikidata. The pin represents a point in the mapped area and may be far from an entrance. |
| Ocean buoys | [NOAA NDBC](https://www.ndbc.noaa.gov/) latest nearby marine observations including water temperature, waves, period and wind. When available the closest wave buoy uses a separate spectral swell report. | Hourly |
| Tides | [NOAA CO-OPS](https://tidesandcurrents.noaa.gov/) next high and low and a 48-hour predicted curve in feet relative to MLLW. Uses the nearest supported gauge within 120 miles. | 6 h |
| Weather alerts | [US National Weather Service](https://www.weather.gov/documentation/services-web-api) active alerts at the selected point. Local severe and extreme reports receive priority. Windowed Map adds national reports with available boundaries. | 10 min |
| Radiation | [German BfS](https://odlinfo.bfs.de/) monitoring stations reporting ambient gamma dose rates in µSv/h. Other networks can supply CSV. | Hourly |
| Quake count | [USGS](https://earthquake.usgs.gov/earthquakes/feed/v1.0/geojson.php) earthquake totals by hour over the past 24 hours. | 5 min |
| Snowpack, Air pressure | [Open-Meteo](https://open-meteo.com/en/docs) modeled snow depth, snowfall and sea-level pressure trends over the last day. | Hourly |
| Weather stations, Airport weather | [NOAA Aviation Weather Center](https://aviationweather.gov/data/api/) station locations and METAR reports with flight category, visibility, temperature and wind where supplied. | 30 min |

### Network

| Reading | Data and coverage | Refresh |
| --- | --- | --- |
| Internet outages | [Georgia Tech IODA](https://ioda.inetintel.cc.gatech.edu/) country-level disruption signals overlapping the last day. Markers use country centers. A signal may affect only part of a country. | 30 min |
| Subsea cables | [TeleGeography Submarine Cable Map](https://www.submarinecablemap.com/) simplified route geometry for personal review. Distances use sampled route points. Cable data stays in memory. Check provider terms before distribution. | Daily |

### Infrastructure

![Infrastructure readings with PC sensors and grid data](docs/energy-settings.png)

Choose **Settings → Readings → Infrastructure**. The buttons on the left jump to a section. The operating mode at the top changes the active switches. Click a reading’s name to bring it into view.

| Reading | Data and coverage | Refresh |
| --- | --- | --- |
| PC power | Watts from the available CPU package and first GPU. The source label changes to **CPU ONLY**, **GPU ONLY** or **CPU + GPU**. Components omit other power draws and conversion losses. | 2 s |
| Energy consumption | Samples integrated over time and grouped by source. The main number covers today. The side panel shows session, day and month. Values switch from Wh to kWh at 1,000 Wh. | 2 s |
| Grid load, Renewables | [California ISO](https://www.caiso.com/todays-outlook) demand and generation, with solar, wind and nuclear detail. The renewable fraction uses solar, wind, geothermal, biomass, biogas and small hydro divided by reported generation excluding imports and batteries. Always labeled CAISO. | 15 min |
| Generation mix | CAISO solar, wind, nuclear, gas, combined hydro and other generation. Both percentage views count positive generation and exclude batteries and imports. | 15 min |
| Grid capacity | CAISO demand divided by demand plus unloaded capacity available within four hours. | 15 min |
| Grid forecast | Remaining CAISO day-ahead forecast from the latest demand interval to midnight, with peak MW and time in Pacific time. | 15 min |
| Power plants | [WRI’s 2021 inventory](third_party/energy/README.md) of plants rated at least 10 MW. Highlights up to eight within 250 miles. Capacity is historical nameplate capacity. | Offline |
| Solar potential | [Open-Meteo](https://open-meteo.com/en/docs) hourly horizontal irradiance for your location. Estimates the current hour and next 23 hours for a flat 1 kWp array with 20% losses, capped at 1 kW. Panel orientation, local shade and actual equipment will change production. | Hourly |
| Reservoirs | [California DWR / CDEC](https://cdec.water.ca.gov/) storage in thousands of acre-feet and percentage of capacity. | 6 h |

- **CPU power** looks for measured package watts from [Libre Hardware Monitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) or [Open Hardware Monitor](https://openhardwaremonitor.org/) WMI sensors. GPU power can also use these providers. The HUD installs no driver. Unsupported power readings stay hidden.
- **GPU power** checks NVIDIA NVML first. The individual CPU and GPU switches control their own cards. The combined readings can still sample the sensors when the individual cards are hidden.
- **Battery health** compares full charge with design capacity hourly.
- **UPS telemetry** checks the Windows UPS provider and the first local [Network UPS Tools](https://networkupstools.org/) device on 127.0.0.1 port 3493 once per minute. Load, input voltage, battery charge and runtime depend on device support.

The HUD integrates successive valid power samples while energy readings run. Gaps longer than eight seconds and changes of source break the interval. **Today** and **Month** follow the PC’s local calendar even with UTC display enabled. The HUD saves energy totals in Wh in `%LOCALAPPDATA%\norad-at-home.energy.json` about once a minute and on clean exit. Session totals reset at startup.

### Time and place

The 24-hour clock, Julian date, GPS week, local mean sidereal time, Maidenhead grid, WGS84 coordinates, antipode and world clocks run locally. Windows supplies time-zone rules. GPS time uses a built-in leap-second table through 2017. Magnetic declination uses [WMM 2025](https://www.ncei.noaa.gov/products/world-magnetic-model) at sea level through 2029. Event history shows nine lines at a time in local time or UTC. Each successful, nonempty feed response shows its arrival time, provider, topic and decoded size. Related transfers within five seconds share a row. RX counts individual responses and their total decoded size since launch. Compression and protocol overhead make network usage different. A response can contain no usable readings. Local calculations and cache hits do not count. The log adds no requests and keeps no response bodies or request URLs. New arrivals return you to the top. After twelve quiet seconds, older entries scroll into view.

### Hardware

- **GPU memory** use NVIDIA NVML where present, with Windows DXGI and PDH for dedicated memory on other supported adapters. NVML reports the first adapter. Windows may aggregate adapters.

- **Disk activity** shows combined physical read and write rates. **Drive health** uses Windows Storage health and drive wear counters where exposed. Only a reported wear value produces a remaining-life estimate. Drive health refreshes hourly.
- **Connectivity** tracks Windows internet status and the duration of observed interruptions. **Network latency** sends one ICMP echo to 1.1.1.1 every 15 seconds and tracks loss and jitter. A blocked probe can time out while internet access still works.
- **Top processes** ranks accessible executable names by CPU and working set every five seconds. **Audio spectrum** samples a short window of the default playback device while shown and computes a 2,048-point FFT. It never uses the microphone or writes audio to disk.
- **Local inference** checks only loopback every 10 seconds. It reads [Ollama](https://docs.ollama.com/api/ps) loaded model and VRAM on port 11434, [ComfyUI](https://docs.comfy.org/development/comfyui-server/comms_routes) queue count on 8188 and [llama.cpp](https://github.com/ggml-org/llama.cpp/tree/master/tools/server) token rate on 8080 when metrics are enabled. A loaded model can be idle. No prompts are requested. Other tools can export a CSV.


## Privacy and optional inputs

New installs and **Default** enable Satellite grid. The readings that start off are AM / FM radio, APRS traffic, Air pollution map, Airport weather, Amateur passes, Antipode, Cell towers, Coordinates, Fire hotspots, GPS week, Grid locator, HAM repeaters, HF propagation, Highway incidents, Lightning, National economies, Ocean buoys, Parks, Power plants, Radiation, Reservoirs, Sidereal time, Starlink trains, Subsea cables, Traffic cams, Trains, Weather radar, Weather radio and Weather stations. Use **Settings → Readings** to turn individual features off, including local audio analysis, process names, latency checks and local inference queries. Internet providers receive your IP address. Regional queries can include the selected city coordinates, a bounding box, or the nearest station ID. The HUD uses the configured city and does not request GPS. Turn off readings individually to stop polling. Some pairs share a provider. Turn off both to stop their shared request. Downloaded reports are held in memory except for the existing weather and orbital caches.

In the Windows map, clicking a marker can send the selected aircraft’s Mode S address to [ADSBdb](https://www.adsbdb.com/) or a ship’s MMSI to [Open Waters](https://openwaters.io/api/ais/). The map can look up a selected object's public name or identifier on [Wikidata](https://www.wikidata.org/). Search can check likely flight identifiers or vessel names and numbers with the corresponding enabled provider. See [map search and selection lookups](MAP-DETAILS.md#map-search) for coverage, privacy and cache duration.

Create a folder named `HUD-sources` beside the EXE to supply your own data. Files are UTF-8 CSV with headers, comma separators and a 4 MiB limit per file. Use decimal degrees and UTC ISO timestamps such as `2026-12-16T15:14:00Z`. Use current timestamps for live inputs. The HUD rejects stale rows and rows too far in the future. Replace the file atomically if another program writes it. Only the first four optional fields are displayed.

| File | Columns |
| --- | --- |
| `trains.csv` | `utc,id,name,latitude,longitude,type,speed,course,destination,operator` with a stable ID per run, mph and degrees clockwise from north. See [local trains](MAP-DETAILS.md#local-train-reports). |
| `repeaters.csv` | `callsign,latitude,longitude,frequency,offset,tone,mode` in MHz, or Hz for both frequency and offset. Signed offsets are supported. |
| `broadcast.csv` | `name,latitude,longitude,frequency,power,format` |
| `towers.csv` | `name,latitude,longitude,carrier,technology` |
| `aprs.csv` | `utc,callsign,latitude,longitude,description,speed,course,temperature,message,packet` |
| `radiation.csv` | `utc,name,latitude,longitude,dose,status` |
| `reentry.csv` | `utc,name,window,norad` with the future event time within 60 days |
| `aircraft.csv` | `utc,name,description` with the total as the name |
| `power.csv` | `utc,name,sensor,watts` with sensor `cpu` or `gpu` |
| `health.csv` | `utc,name,health,life` |
| `ups.csv` | `utc,name,load,input,runtime` |
| `ai.csv` | `utc,name,tokens/s,vram,queue,progress` |

The three static location files need no timestamp. A valid file replaces the matching native feed. Include units in optional text fields. Refresh live files regularly. The maximum sample age is twice the refresh interval or five minutes, whichever is longer. Reentries use their own future window.

**APRS traffic** uses [APRS World’s public map](https://aprs.world/guides/aprs-map-browser) when neither input file below exists. No callsign or API key is needed. The HUD requests the last 15 minutes of positions over HTTPS in a box rounded outward to whole degrees. If fewer than four stations are within 100 miles, it widens the search to 500 miles. It highlights the eight closest distinct stations reported, including weather stations. The map fits the results. Disable the reading to stop requests.

The widget and the full-size screen saver map show each station on one page. The sidebar displays the full comment or message in its original language, scrolling long entries one line at a time. The full-size map waits four seconds on the first and last sets of lines. Station readings stay visible below the text throughout. Stations without text use the whole sidebar for telemetry. On the tray menu, **APRS packets** lists the stations in the current sample. A checkmark identifies the station highlighted when you opened the menu. Choose a callsign to open a scrollable, read-only window. You can select and copy the text. Press **Esc** to close it.

- **APRS World** provides position comments in the ordinary map response. Opening a station in **APRS packets** sends its callsign to APRS World over HTTPS to request up to ten recent raw packets. They can include newer reports than the displayed position. A beacon comment and a message addressed to another station are different packet contents. Some stations send only telemetry.
- **Local CSV** accepts optional `message` and `packet` columns. The sidebar uses `description` when `message` is empty. The viewer displays the supplied text without contacting APRS World.
- **APRS-IS** shows the latest addressed message or status from a station with a position in the same sample, falling back to its position comment. The viewer includes the original packet. It sends no follow-up request.

For an optional receive-only APRS-IS connection, enable **APRS traffic** and put your own unique amateur callsign and SSID on the first line of `HUD-sources/aprs-call.txt`. A fresh `aprs.csv` takes precedence. For local-only use, keep `aprs.csv` and omit the callsign file. Both inputs accept stations within 500 miles. The optional connection sends the identifier and an 820 km filter around coordinates rounded to one decimal place in **cleartext** to a regional Tier 2 server on port 14580, with passcode −1. It samples for up to 12 seconds per refresh, accepts uncompressed position reports and transmits no beacons. This is a sample of recent packets and may miss many stations.

See [embedded sources](third_party/stations/README.md) for station snapshot dates, attribution and build instructions. The runtime also includes [Astronomy Engine](third_party/astronomy/LICENSE) by Don Cross.
