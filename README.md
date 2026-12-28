# NORAD@home

NORAD@home is a **free, open-source OSINT tool** for Windows and macOS. Our mission is to make live data feeds about our world easy for anyone to explore, from the aircraft overhead to the spacecraft talking to Earth.

Open-source intelligence (OSINT) starts with a question you can investigate using public information. Which ship is passing the harbor? How far away was that earthquake? Which spacecraft is NASA tracking right now? NORAD@home brings those public feeds together in one lightweight desktop widget.

Choose a location and the readings you care about. Each feed has its own update schedule. The [reading directory](READINGS.md) lists the sources, and the [instrument guide](INSTRUMENTS.md#where-the-readings-come-from) explains coverage, refresh times and which readings the widget calculates locally.

**NORAD@home is an independent ZIPFX project.** It has no affiliation with or endorsement from the North American Aerospace Defense Command (NORAD).

**[Download for Windows](https://www.zipfx.net/downloads/norad-at-home.zip)** · **[Download for Mac](https://github.com/ChrisToumanian/norad-at-home/releases/download/mac-v1.30.0/norad-at-home-mac.zip)** · [Preview NORAD@home](https://www.zipfx.net/norad-at-home.html)

Windows 10 and 11 x64. The [Mac edition](macos/README.md) supports macOS 13 or later on Apple silicon and Intel. The Mac download is ad hoc signed and has no Apple notarization. See the [Mac installation guide](macos/README.md#install-or-upgrade) for verification and build instructions.

[Quick start](#start-here) · [Windowed map](#windowed-map-on-windows) · [Skins](#choose-a-skin) · [Screensaver](#screensaver) · [Infrastructure](#infrastructure) · [Stations and stars](#space-stations-and-star-chart) · [Planets](#planets) · [Juno dashboard](#juno-dashboard) · [Deep Space Network](#deep-space-network) · [Run at startup](#run-at-startup) · [Temperatures and fans](#temperatures-and-fans) · [Network adapter](#network-adapter) · [Now playing](#now-playing) · [Flight grid](#flight-grid) · [Marine traffic](#marine-traffic) · [Satellite grid](#satellite-grid) · [Nearby launches](#nearby-launches) · [System info](#system-info) · [Language and units](#language-and-temperature-units) · [Readings](#readings) · [Weather](#weather) · [Build from source](#build-from-source) · [Troubleshooting](#troubleshooting) · [Sources and credits](#sources-and-credits)

| Upcoming rocket launch | Processor and network activity |
| :---: | :---: |
| ![SpaceX Falcon 9 launch from Vandenberg with a countdown, local time and distance](docs/launch-strip.png) | ![HUD showing CPU load, RAM, drive space, transfer rates and history](docs/windshield.png) |

**Track upcoming rocket launches** in **Settings → Readings → Space**. Select a city or ZIP code in **General**. The default search radius is 500 miles. A confirmed countdown turns red in the final ten minutes. The screenshot uses a simulated schedule.

[Watch the 38-second demo](docs/demo.gif) to see the station tracker, star chart, moving time bar, flight telemetry and launch alerts with sample data. The previews use a dark backdrop for readability. On the desktop, the spaces around and between the instruments are transparent.

**[Version 1.30.0 for macOS](https://github.com/ChrisToumanian/norad-at-home/releases/tag/mac-v1.30.0)** brings the interactive Map and Readings window to the Mac, alongside the desktop widget and in-app screen saver. Use **N@** in the menu bar for settings, view controls and Quit. [Mac shortcuts and permissions](macos/README.md) · [Mac release notes](macos/RELEASE-NOTES.md)

**[Version 1.30.0 for Windows](https://github.com/ChrisToumanian/norad-at-home/releases/tag/v1.30.0)** adds source links to Readings and the desktop widget. Open the article behind a headline, check an earthquake report or explore the data behind a chart. Two shortcuts beside Settings switch to Widget mode or start the screen saver. Update from **Settings → General → Check for updates**. [Watch the demo](https://www.zipfx.net/norad-at-home.html#windowed-mode) · [Preview skins](https://www.zipfx.net/norad-at-home.html#skins).

Explore the new layers in the desktop widget, screen saver or interactive map with [scrollable object details](MAP-DETAILS.md) and a **Readings** view.

## Windowed map on Windows

On a new Windows setup, NORAD@home opens in a resizable window. Upgrades keep your saved choice. Clicking the tray icon or launching the app again restores the window size, position, expanded categories and density.

Choose **Map** to explore geographic layers or **Readings** to see all ten categories. The Readings view groups the long bars at the top and fills the space below with panels. Readings stay in place while they fit. When space runs out, a waiting reading replaces one visible reading at a time. Enlarge the window or increase **Density** to fit more readings. Click a name to bring a reading into view. The grid uses the saved location and has no map radius.

![Windows Readings view with sample data, Traffic expanded and nine panels](docs/window-readings.png)

Hover over a linked reading to see a white outline and its source. Click the card in Readings or the source bar in the desktop widget. The link opens the article or report when available. Charts such as Generation mix open the provider’s public dashboard.

Beside **Settings**, click the tiles icon for **Widget mode** or the monitor icon for **Screensaver**. Both shortcuts are also in the **File** menu. Turn off **Settings → Widget → Widget mode** to return to the window. In Widget mode, right-click the tray icon and choose **Map window** for a temporary look. Neither window view requires **Full size map**.

- The window starts at a 25-mile radius around your chosen city. Scroll over the map to zoom from 1 to 2,000 miles. Very wide windows stop earlier to keep the map inside its projection. Only the widget and screen saver run automatic tours.
- Hold the left mouse button and drag to explore. The projection adjusts as you move. Release to bring the details into focus. The center coordinates become the search location for enabled feeds. Moving the map or enabling a reading checks whether its data is old enough to refresh. Click the location at the top right or press **Ctrl+Home** to return to your saved city at a 25-mile radius. Panning leaves your widget and screen saver location unchanged.
- Press **Ctrl+F** or click **Search** beside Density. Try a town and state like **Mariposa, CA**, a city, airport code, flight, ship or park. Built-in places and reports from enabled layers appear first, including matches outside the current view. After you pause typing, the map also checks the same online place search as Settings. Use **↑** and **↓** then **Enter**, or click a result. A result with a position centers the map once at a 25-mile radius and leaves your saved city unchanged. **Esc** closes the dropdown.
- With **Marine traffic** on, try **Princess** to find ships whose names contain it. A spinner shows when more matches are loading. Online aircraft and vessel results depend on recent reports and provider limits. See [search coverage and privacy](MAP-DETAILS.md#map-search).
- **Updated within** filters dated reports on the live map. It starts at **24 hours**. Shorten it to as little as 5 minutes or extend it to **48** or **72 hours**. It applies to notices and dated [search results](MAP-DETAILS.md#map-search). In quiet areas, News can fill a short queue with stories up to 30 days old. Each popup shows the publication date. Sources can expire sooner, including APRS after 15 minutes. Changing the slider reuses reports already in memory.
- **Density** sets the maximum per reading, from 10 to 512. It starts at 512. Zoom out and leave the map open to see reports build up across the view. The app checks different areas in turn, including coastlines for vessels. Crowded markers become small clickable dots. The widget stays local.
- Left-click a category to expand or collapse it. Right-click to turn off all its readings on the current page. If they’re all off, right-click to turn them all on. **Map** changes only the layers listed there.
- On **Map**, click a name to isolate that layer and enable it if needed. **Map** shows the enabled geographic layers together. Use **Readings** for Planets, Juno and Orbitals.
- Hover to highlight a marker without covering its normal label. Click to mark the object with a white circle and name tag and pin its details as reports update. Dragging keeps the selection. **Cached** identifies the last report if the selected object leaves feed coverage. Click empty map space or press **Esc** to clear the selection.
- Red aircraft and vessels indicate a recognized emergency service, such as firefighting, rescue, medical transport or law enforcement. Identification depends on the callsign, operator, vessel name or reported type. It does not establish that a callout is underway. Fires without a reported positive area appear as small red dots. Select one for the available details.
- The interactive map aims to check nearby aircraft about every 20 seconds and ships about every 15 seconds. Between aircraft reports, the window estimates motion from ground speed and track for up to 45 seconds after the last fix. Moving to a new area can bring the next check forward. Rate limits and coverage still apply.
- Aircraft, ships and trains leave fading trails as reports arrive. The window remembers up to 48 fixes per track in memory, covering up to 12 minutes for aircraft, 20 minutes for trains and 45 minutes for vessels. Directional symbols reflect the reported vehicle type when known.
- Turn on **Marine traffic** for nearby vessels, worldwide cruise reports, dashed international sea routes and solid US shipping lanes, **Trains** for dashed rail lines, and **Roads** for major roads. These [offline layers](third_party/maps/README.md#transport-layers) follow their switches even where live reports are sparse.
- Choose **Mode → News** for World headlines, Local news, Conflict reports, Cyber incidents and Google News. To keep your other layers, turn on individual readings under **News**. The local reading covers 50 miles around your saved location. In Map it follows the area you explore. All five news readings filter for English headlines and excerpts, regardless of the interface language.
- **Google News** is a separate personal RSS reader, on by default. It searches by city name and edition without an account or key. Its [feed notice](https://news.google.com/rss/search?q=Nairobi&hl=en-KE&gl=KE&ceid=KE%3Aen) limits use to personal, non-commercial reading. Switch it off under **News** to stop these searches.
- Click a newspaper or its popup for the date, source, available summary and article links. City pins are approximate. Stories with uncertain locations stay in the list. Local news also checks regional RSS feeds around Los Angeles, San Diego, New York and Tokyo. [Map bulletins](MAP-DETAILS.md#map-bulletins) rotate automatically.
- New headlines, APRS comments, hazard reports and occasional red service aircraft or vessel cards take turns. After panning, the map can show a recent report for that area. [How the cards and in-memory history work](MAP-DETAILS.md#map-bulletins)
- Under **Traffic**, use **Highway incidents** for reported crashes, closures and roadwork. **Roads** controls the road lines independently. Enable **Traffic cams** in California and select a camera to open its latest public image. Try **Maritime chokepoints** for daily ship counts and **Aircraft emergencies** for recent regional transponder signals.
- Each enabled map layer has a clock. Hover for its source and estimated next check. The clock changes to a spinning arc during a refresh, even when the map is still. A folded category shows the earliest check or an active fetch. Local layers such as Parks work offline.
- Select a marker to open its report. New details appear automatically, including public records for identifiable aircraft, ships, satellites, space stations and places. Use the wheel over the right panel, its scrollbar, or **Page Up** and **Page Down** to read longer reports. See [map details and coverage](MAP-DETAILS.md) for each layer and what gets sent.
- The window uses a dedicated monochrome interface and the Default map palette. Choose separate skins in **Settings → Widget** and **Settings → Screen Saver**.
- **Map → Environment** has separate **Topography** and **Waterways** switches, both on by default. At 30 miles or closer the offline atlas adds small towns worldwide. At the same zoom, **Traffic → Roads** adds local street detail and **Waterways** adds rivers, lakes and detailed coastlines. Turning off Waterways restores the offline shoreline. [Map backgrounds and tile sources](MAP-DETAILS.md#map-backgrounds)
- **Mode → Alerts only** filters enabled map layers for hazards and response roles. It’s also in **Settings → General**. A rescue boat can appear even when the report gives no current assignment. [What the filter includes](MAP-DETAILS.md#alerts-only)
- At the top of **Mode**, check **Event priority** or **Sound effects** to switch each option on or off. **Clear all** turns off every reading. When none are enabled, the command changes to **Turn all on**.
- The switches and **Mode** presets affect the widget, map and screen saver together. The Map sidebar lists only geographic readings. The Readings sidebar includes the full selection.
- **File → Settings** opens the separate settings window. **Ctrl+B** hides or shows the sidebar. Closing the window in Windowed mode leaves the app in the tray. **File → Quit** exits it.

## Choose what rotates

In **Settings → Readings**, each of the ten named [operating modes](INSTRUMENTS.md#operating-modes) starts with one [category](READINGS.md). Choose **Traffic** to turn on aircraft and ships. You can then add the Moon or the clock without leaving Traffic. Your current switches survive a restart. Selecting a named mode again restores its default readings, even if it is already selected. Choose **Default** to restore the original reading switches and clear reading locks. **Turn all on** enables every reading.

The [instrument guide](INSTRUMENTS.md) covers 95 additional readings and layers, the sources behind them, optional inputs and regional coverage. Try a Moon phase dial, the USGS earthquake map, nearby radio repeaters or a live disk activity graph. Coverage varies by region and hardware.

Open **Settings → Readings**. Choose a category on the left or scroll the entire list. Click the name of a disabled reading to enable it and see it immediately. Click an enabled name to lock or unlock the reading. A padlock means it stays visible through shuffles. Use the switch on the right to turn a reading off.

**Volume**, **CPU load**, **GPU load**, **Memory** and other simple PC readings use compact displays when a meter or history graph can show them. **Weather** keeps its large view. **Antipode**, **Coordinates**, **Grid locator**, **GPS week**, **Julian date** and **Sidereal time** use wide bars.

![A sample desktop with volume and antipode coordinates flanking the weather panel](docs/locked-bars.png)

**Environment** has separate switches for satellite **Fire hotspots** and **Active fires**. The [active fire map](INSTRUMENTS.md#environment) shows nearby US incidents, acreage, reported containment and update times. **Air quality** adds a color-coded US AQI label. Turn on **Air pollution map** for a separate, full-width view of modeled air quality across 280 miles. All skins show local and regional values. The examples below use simulated reports.

![Simulated wildfire with red caution frame and containment](docs/fire-alert.png) ![Simulated air quality reading with green Good label](docs/air-good.png)

![Moon phase, local earthquakes, amateur repeaters, day and night, solar activity and airports](docs/instrument-preview.png)

### Infrastructure

| PC power | California generation mix |
| :---: | :---: |
| ![Sample CPU and GPU watts, recent peak, energy today and power history](docs/energy.png) | ![Sample California generation shares by fuel, with total generation and source time](docs/generation.png) |

Choose **Operating mode → Infrastructure** from the tray. Open **Settings → Readings → Infrastructure** to customize the cards. The previews above use sample data.

- **PC power** identifies the available sensors. **GPU ONLY** means that only the graphics card contributes to your totals. Even **CPU + GPU** leaves out the rest of the system.
- **Energy consumption** tracks sampled energy for the session, day and month while the HUD runs.
- **Grid load**, **Renewables**, **Generation mix**, **Grid capacity** and **Grid forecast** cover the California ISO region. **Power plants** and **Solar potential** use your selected location worldwide where data is available.
- **Reservoirs** shows stored water and percentage of capacity for California reservoirs.

See the [Infrastructure setup and source guide](INSTRUMENTS.md#infrastructure) for supported sensors, sampling, privacy and coverage.

### Space stations and star chart

Open **Settings → Readings → Space** and choose **Space stations**, **Orbitals** or **Star chart**.

![The ISS above the Pacific Northwest alongside the night sky over Tokyo](docs/stations-and-stars.png)

[Watch both readings at twice normal speed](docs/station-tracking.gif). These examples use orbital data from December 16, 2026.

**Space stations** alternates between the ISS and Tiangong every 15 seconds. The station stays centered while cities and coastlines move beneath it. North is up. The blue ring has a 500-mile radius. Dashes trace the recent path and arrows mark the predicted path. The coordinates describe the point directly beneath the station. Use **ISS visibility** for local viewing opportunities.

**Star chart** looks up from your selected city. The center is directly overhead and the rim is the horizon. North is up and east is left. Match the highlighted constellation to its name in the list. The green ring marks a separate bright object with its compass bearing and elevation below the chart. Daylight and twilight still show constellation positions. Actual visibility depends on light, weather and obstructions.

### Deep Space Network

Select **Settings → Readings → Space → Deep Space Network** to see which spacecraft NASA is communicating with. The dish tilts to the reported elevation. Green **RX** and **TX** indicators show which directions were active when NASA took the snapshot.

![A NASA DSN snapshot showing ACE and the DSS26 antenna at Goldstone](docs/dsn.png)

The HUD checks [NASA DSN Now](https://eyes.nasa.gov/apps/dsn-now/) every five minutes while enabled. The card cycles through contacts from that snapshot every four seconds. A history graph appears under the signal meter after the same link reports power twice.

### Planets

Choose **Settings → Readings → Space → Planets** to see all eight planets around the Sun. Each planet sits at its current angle on an evenly spaced ring. The HUD calculates positions locally every five minutes, regardless of your city.

![The Sun and eight planets, with Earth highlighted on the third ring](docs/planets.png)

Every four seconds the highlight moves to the next planet. The bottom row shows its distance from the Sun in astronomical units (AU). The side column shows orbital speed, ecliptic longitude and latitude, and how many minutes sunlight takes to reach it.

### Juno dashboard

Open **Settings → Readings → Space → Juno dashboard**. This reading adapts [Juno Perijove Tools](https://github.com/ChrisToumanian/juno-perijove-tools) to the HUD. Jupiter stays centered and the zoom follows Io, Europa, Ganymede and Callisto. A gold **Y** marks Juno. When the spacecraft moves beyond the frame, a gold arrow points toward it.

| Juno in view | Juno beyond the edge |
| :---: | :---: |
| ![Juno below Jupiter with all four Galilean moons labeled](docs/juno.png) | ![Gold arrow pointing toward Juno beyond the lower edge of the view](docs/juno-edge.png) |

The two examples use predicted positions at different times. **PJ** gives the next perijove number and the estimated time the light reaches Earth. See the [instrument guide](INSTRUMENTS.md#space) for units and data sources.

## Adaptive layout

The HUD closes up empty rows automatically. Only enabled readings take up space. In a single row such as 4 × 1, strips can shuffle above or below the large instruments. A strip above one instrument only moves that instrument down. The others stay at the top. When a strip becomes available, the grid makes room for it. Your chosen corner, text size and saved grid settings stay the same.

These **4 × 1** previews show the same four instruments with and without simulated launch and music strips.

![Four instruments aligned at the top without horizontal strips](docs/row-no-bars.png)

![The simulated launch strip sits above the Moon and music plays below the Sun](docs/row-mixed.png)

The next two examples use **2×2** in **Settings → Widget**. This Traffic example shows two maps in one row. Space uses both rows for four instruments. The previews use sample data.

![Traffic mode with ship and aircraft maps sharing one row](docs/compact-traffic.png)

![Space mode with the Moon, Sun, planets and daylight map in two rows](docs/compact-sky.png)

## Upgrading

Open **Settings → General → Check for updates** to check the latest stable GitHub release. NORAD@home only checks when you ask. If an update is available, review the version and release notes, then choose **Download update**. The bar shows the bytes received. Once the download and publisher signature are verified, choose **Install and restart**. Cancelling before installation discards the download.

The updater needs a writable folder. It replaces the app and its companion screen saver in place, keeping your preferences and edited skins. If you only have the app, the screen saver stays uninstalled.

To update manually, quit the previous version from its tray icon. Back up your edited files in the `Skins` folder. Extract the new ZIP into the same folder or replace just the EXE if you only use the widget. Keep the previous files until you’ve confirmed your settings.

- Your green terminal skin selection carries over to **Techtronic**. If you edited that skin, transfer your changes to [Techtronic.json](Skins/Techtronic.json) after extracting the ZIP.
- When no new profile exists, the widget imports the former `EvangelionHUD.json` settings. It also copies existing weather, satellite and energy files to their new names without replacing newer files.
- If you used **Run at startup**, the app updates its own shortcut when it points to the previous executable in the same folder. Check **Settings → General** if you moved the app or changed the shortcut.
- For an existing Git checkout, run `git remote set-url origin https://github.com/ChrisToumanian/norad-at-home.git` to update the remote.

## Start here

The portable build targets **Windows 10 and 11 on Intel and AMD x64 PCs**. [Windows 11 on Arm](https://learn.microsoft.com/en-us/windows/arm/apps-on-arm-x86-emulation) can emulate x64 apps, but this build hasn't been tested on Arm. [Windows in S mode](https://support.microsoft.com/en-us/windows/experience/platform-variants/switching-out-of-s-mode-in-windows) requires Microsoft Store apps. [Managed PCs](https://learn.microsoft.com/en-us/windows/security/application-security/application-control/windows-defender-application-control/feature-availability) may restrict which apps can run.

**Verify your download.** The Windows package from [GitHub v1.30.0](https://github.com/ChrisToumanian/norad-at-home/releases/tag/v1.30.0) and [ZIPFX](https://www.zipfx.net/downloads/norad-at-home.zip) contains two signed, timestamped programs. After extracting the ZIP, right-click either file and choose **Properties → Digital Signatures**. Select **Christopher Toumanian** and open **Details**. [Windows SmartScreen](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation) may still warn about new downloads.

| File | SHA-256 |
| --- | --- |
| `norad-at-home.zip` | `0b853fd092184cfb273a7f7ce48f5d045180dab8252f5498c823a918ad00cd87` |
| `norad-at-home.exe` and `NORAD@home.scr` | `4c77a0ab7a60e4e2eb8ba4404031d816864e0eb9e044eb0e85cd919e496d623e` |

1. Extract the ZIP into a folder you can write to. Keep the two programs and the `Skins` folder together. If you downloaded source code, [build it first](#build-from-source).
2. Double-click the executable to open the map. Choose **Readings** in the sidebar to explore the widget panels in the same window.
3. Open **File → Settings** or right-click the tray icon near the Windows clock and choose **Settings**.
4. Choose your city or postal code under **General**. Use **Readings** to select feeds. For a desktop overlay, turn on **Widget mode** under **Widget** and choose a monitor and corner.
5. Changes take effect immediately and save automatically. **Done** closes Settings and leaves the HUD running.
6. To exit, right-click the tray icon and choose **Quit**.

## Reading the display

The orange bracket marks the main reading. The four smaller readings can swap places, and the graph and meter can trade rows. Each section has its own label, so a graph marked **CPU / 30s** still shows processor history while the main reading shows the weather.

The **time bar** shows the date in green, Windows uptime in blue and the clock in your primary color. It can sit above or below another reading. On a 1×1 HUD it takes turns with the other wide readings, such as the graph and launch countdown. In a larger grid it occupies one strip, even when all three fields are enabled. If the wide readings outnumber the available slots, they take turns. An urgent launch keeps its slot.

![A single time bar above the satellite map and transfer rates](docs/time-strip.png)

The clock ticks once per second. A pause symbol on the time bar indicates **Hold layout**. Between layout changes, the main reading, side values, meter and graph update at slightly different times over the next 0.8 seconds. The HUD samples the sensors once and skips sections that haven't changed.

To watch one reading, right-click the tray icon and choose **Hold layout**. Use **Next reading** until the one you want appears. The numbers keep updating. Choose **Resume shuffle** to restart rotation.

### System info

Choose **Settings → Readings → System → System info** to bring a Neofetch-style summary into the large block. It joins the normal rotation and never takes over a side reading, graph or meter.

![System info with a fixed terminal header, five rows of sample hardware details and a strip of color swatches](docs/system-info.png)

The first five rows show Windows, resolution, processor, graphics adapter and used versus total memory. The list pauses for four seconds, then moves up one row about every three seconds. The heading and color swatches stay put. **RATE** is the display refresh rate, **THR** is the logical processor count, **BLD** is the Windows build and **UP** is uptime in hours, minutes and seconds. Only available extra rows appear. Turn off **Uptime** to omit the last row.

Choose **Hold layout** to keep the summary visible while the list scrolls. Turn off **Fade between readings** to advance the rows without motion. Resolution and GPU refer to the display selected for the HUD. The header uses the same `hud@windows` text on every PC. The screenshot uses example hardware.

## Customize the HUD

### Choose a skin

Choose a skin independently in **Settings → Widget** and **Settings → Screen Saver**. Both menus list **Default**, **Quasar**, **Evangelion**, **Polar**, **Techtronic**, **Frutiger Aero**, **Amp** and **Jet**. Each choice saves automatically. Your readings, locks and feed settings carry over. Selecting a skin applies its primary color. Use **Choose color** for a saved override or **Reset** to restore the skin’s color.

**[Quasar](Skins/Quasar.json)** pairs a charcoal screen saver with fine teal charts and vermilion markers. Watch flights sweep across the radar, follow the Moon through its phases or compare regional air quality in a field of raised blocks. The desktop widget keeps its transparent background.

![Quasar screen saver with simulated Tokyo traffic and system readings](docs/quasar.png)

**[Jet](Skins/Jet.json)** takes its cues from compact air traffic and radio displays. White outlines group the readings, blue lines trace the coast and turquoise marks the selected contact. Aircraft labels show altitude and ground speed when the feed provides them and space allows.

![Jet with sample Tokyo air traffic and system readings](docs/jet.png)

**[Amp](Skins/Amp.json)** borrows the look of classic Winamp. The equalizer shows recent usage from left to right, the seven-day forecast looks like a playlist, and Now Playing displays the track and recent output levels when available. The silver buttons are decorative. The source bar is the only clickable part of the widget.

![Amp with sample Tokyo weather, a ten-slider usage meter and Now Playing](docs/amp.png)

**Frutiger Aero** pairs glossy blue panels with lime meters, glass planets and a weather display with rolling hills. The screen saver adds bubbles and ribbons of light behind the clocks.

![Frutiger Aero widget with sample Tokyo weather, flights, planets and the ISS](docs/frutiger-aero.png)

**Polar** pairs a mint desktop with a navy screen saver, mint world clocks and an ivory UTC readout.

**Techtronic** draws fine green lines directly over your wallpaper. Look for the wireframe landscape under the temperature, the numbered instrument channels and the faded red tracking marker. The screen saver adds red seven-segment clocks on deep green.

Inspired by *Neon Genesis Evangelion*, the **Evangelion** skin uses angular lettering, bright instrument markings and animated vector details. In the flight grid, altitude and heading sit directly over the map. Switch to the planets and the side column becomes a list of orbital measurements.

![Fast desktop preview of twelve Evangelion readings, from flight tracking through the night sky to a launch alert](docs/skins.gif)

This accelerated preview uses sample readings. [See a still image](docs/evangelion.png). Turn off **Fade between readings** to freeze the decorative animations in the widget.

Skins are JSON files. They tell the app where to draw labels, values and vector art for each reading. The same data feeds power every skin. To experiment, copy [Evangelion.json](Skins/Evangelion.json) into a `Skins` folder beside the executable, change its filename and display name, then restart the app. [Read the skin guide](SKINS.md).

![Evangelion in a 2×2 grid with flight and station maps, weather and planetary positions. Sample data.](docs/evangelion.png)

[Preview the screensaver](docs/evangelion-screensaver.png) · [Browse the Skins directory](Skins/)

### Language and temperature units

Open **Settings → General → Language** on Windows. Choose English, 日本語, 한국어, 简体中文, Español, Deutsch or Français. The HUD, tray menu and Settings change immediately. The app remembers your choice.

Choose **°C** or **°F** under **General** to set the units for PC temperatures, current weather and the weekly forecast. The change takes effect immediately and saves automatically. New installations start in °F. Upgrades keep your previous weather setting.

Launch names stay in English as supplied by the feed. The system color picker follows Windows.

### General

![General settings for startup, language, temperature, time, alerts and location](docs/general.png)

**Event history** under **Readings → Time and place** shows nine lines across the full panel in every skin. See alerts alongside incoming data, with the source, time and response size. The RX counter totals responses and decoded bytes for this session. The log holds the last 36 entries in memory, adds no polling and clears when you quit.

![Sample Event History showing incoming data, a launch alert, and the session totals](docs/event-history.png)

**Use UTC (Zulu)** starts off. Times use your PC’s local time zone and a 24-hour clock. Turn the switch on for UTC timestamps marked **Z**. The setting changes how times appear on the HUD, including the time bar, event history and precise launch times. It leaves countdowns, world city clocks and forecast dates unchanged.

### Widget

Use **Widget mode** to switch between the desktop overlay and the window. Click the swatch to choose a primary color. **Reset** restores the selected skin’s original color. The clock digits follow the primary color. Blue guides and the green status indicator keep their own colors. Red highlights warnings. Each display has its own brightness setting.

![Widget settings with the skin picker, 400 px size, color, width, height and switching pace](docs/evangelion-settings.png)

- Choose a monitor and one of four corners. The margin is measured from the usable desktop, clear of the taskbar.
- At the default **125%** size, a full 1×1 grid measures **400 × 344** logical pixels. Windows display scaling applies on top of that. If you've saved a different size, choose **125% · 400 px** under **UI scale** to return to the default.
- Set **Width** and **Height** independently from **1× to 10×**. For example, choose 2× width and 1× height for two instruments side by side, or 1× width and 2× height to stack them. Each block keeps its original text size. Both sliders start at 1× and save automatically.
- The HUD grows inward from your chosen corner. Only whole blocks that fit on the selected monitor appear. A readout like **6× → 4× · 1600 px** means the HUD saved six columns and can currently fit four. Reduce **UI scale** to fit more.
- Expanded grids group each large reading with related details, such as network peaks and averages, drive space or aircraft telemetry. Groups close up when a side column is empty. Each horizontal strip stays one column wide. The date, uptime and clock share one of these strips.
- Stacked rows share the space for meters, graphs, temperatures, fan speeds, network addresses, launches and music. **Height** sets the maximum number of instrument rows. At 400 px per block and 100% Windows scaling, a full 5×2 layout measures 2,000 × 513 px. Empty rows collapse. Any unused cells in a partial row stay transparent.
- **Switching pace** ranges from 4 seconds to 5 minutes. At the default 20-second pace, an expanded grid swaps one pair of groups every 10–15 seconds, swaps two horizontal strips every 20–30 seconds, and cycles one large reading every 25–35 seconds if another reading is available. The meter and history graph change sources about every 40–60 and 45–65 seconds respectively. When timers coincide, the HUD spaces out the changes. Live readings keep updating on their own schedule.
- Click **Shuffle sections** to rearrange the visible sections once. Automatic shuffling starts off. Waiting readings still rotate into the available slots. Use **Hold layout** to pause rotation. **Fade between readings** controls the short transition.
- Clicks pass through the HUD except on the source bar that appears when you hover over a linked reading. It stays visible on the desktop below normal application windows. Choose a corner clear of desktop icons.

A full **2×2** grid fits two large instruments and two horizontal strips in each column. The large instrument and its tall side column can trade sides independently. Whole groups swap mostly left to right and sometimes vertically. Individual strips can trade places with neighboring instruments. When a row packs several narrow instruments together, the columns stay aligned to avoid overlap. **Hold layout** pauses these moves.

![2×2 example with cooling, time, music and launch strips at different heights](docs/stacks.png)

[Watch the 24-second grid demo](docs/stacks.gif) with accelerated swaps and sample readings. In the second screenshot, the time bar has moved into the left column and the CPU temperature warning is active.

![Rearranged 2×2 HUD with a simulated red temperature alert](docs/stacks-alert.png)

Select a mode again to restore its default readings. **Default** restores the initial readings and leaves your location, appearance and map settings unchanged.

### Run at startup

Open **Settings → General** and turn on **Run at startup** to launch the HUD when you sign in to Windows. It starts off. Choose a permanent folder for the executable first.

The switch creates `NORAD@home.lnk` in [your Windows Startup folder](https://support.microsoft.com/en-us/windows/experience/startup-boot/configure-startup-applications-in-windows). Turning it off removes that shortcut. This setting belongs to your Windows account and stays out of the portable JSON file.

If you move the executable, turn the switch back on from its new location. If Windows has disabled the entry, check **Task Manager → Startup apps**. You can inspect the shortcut by pressing **Win + R** and entering `shell:startup`.

### Readings

**Battery is on by default** and appears when Windows reports a battery. **Highway incidents**, **Traffic cams**, **Sound effects**, **Ocean buoys** and **Fire hotspots** start off. **Satellite grid**, **Roads**, **Aircraft emergencies**, **Maritime chokepoints**, **Global disasters**, **Natural events** and all four **News** readings start on. **Active fires** starts on. The widget remembers your selection when you upgrade. Enabled switches have a light track with the knob on the right. On upgrade, the weekly forecast starts on only if you already had weather enabled. When upgrading from a version without Marine traffic or Satellite grid, each new map initially follows your Flight grid switch.

To add the time bar to any mode, open **Settings → Readings → Time and place** and enable **Date**, **Local clock** (or **UTC clock**) or **Uptime**. The fields divide the width evenly. Turn all three off to remove the bar.

**Readings** holds every visibility switch. The ten categories on the left jump to sections of one continuous list. Use the mouse wheel or scrollbar to browse, or press Page Up, Page Down, Home or End while a reading has focus.

**Clear all** above the category list switches off every reading in the current mode. The HUD goes transparent and stays in the tray. Enable just the readings you want, or click **Turn all on** to enable everything, including optional readings such as public IP, process names, audio spectrum and network latency. Both actions save automatically and preserve your mode, location, map options and filters.

Choose an [operating mode](INSTRUMENTS.md#operating-modes) at the top of **Readings** or in the tray menu. Switches show the active selection. Map options and filters are dimmed while the corresponding reading is off.

Use **System** for PC readings and music, **Hardware** for sensors, **Infrastructure** for power, the grid and reservoirs, and **Network** for adapters, outages, transfer rates and subsea cables. **Traffic** includes aircraft, world flight counts, vessels, trains and highway incidents. **Environment** includes weather stations, airport weather, pressure, snowpack and earthquake counts. Find satellite counts and launches in **Space**, broadcast and amateur stations in **Radio**, and clocks and event history in **Time and place**.

![The wider Readings panel with nine category shortcuts, system switches and hardware sensors](docs/readings.png)

| Reading | What it shows |
| --- | --- |
| PC temperatures | GPU and drive temperatures in °C or °F, plus CPU temperature when a supported monitor provides it |
| Network adapter | Active adapter, receive link speed, local IP and optional public IP |
| Fan speeds | Measured RPM when available, or a labeled GPU fan setting in percent |
| Now playing | Track title, artist, playback progress and recent output levels when available |
| Flight grid | Up to eight aircraft within 25 miles, with altitude, ground speed, vertical speed and track for the highlighted aircraft |
| Marine traffic | Local vessels and worldwide cruise ship reports with speed, course or heading, length and vessel type when available |
| Parks | Nearby parks with outlines, type, distance and bearing. Enable **Environment → Parks** to see them |
| Satellite grid | Up to eight nearby satellites above the horizon, estimated distance, elevation and purpose, with optional Starlink and NORAD filters |
| System info | A scrolling hardware and Windows summary in the large block |
| Weather | Current conditions, daily low and high, and precipitation chance for your city |
| Weekly forecast | Seven days of weather symbols, highs, lows and precipitation chances |
| CPU load and memory | Processor busy time with a 30-second peak, physical RAM used and total RAM |
| Local drives | Drive letter, volume label, percent used and free space. Each visible drive gets five seconds. Usage above 95% turns that drive's section red |
| Download and upload | Rates across active physical adapters. Three digit positions keep values steady as units change, for example `001 B/s`, `1.23 KB/s`, `12.3 MB/s` and `123 MB/s` |
| GPU load | Busiest GPU engine reported by Windows performance counters |
| Battery | Charge percentage and power source when Windows reports a battery |
| Processes and idle time | Process and thread counts, time since the last user input |
| Volume | Default output level and mute state |
| Date, local clock and uptime | One wide bar with separate switches for the date, time and elapsed time since Windows started |

The **segment meter** shows a percentage. The **history graph** shows up to 30 recent samples. Both can change sources independently of the large digits. A source with no available data is skipped. CPU and network rates need a second sample before they appear.

With **Local drives** enabled, the HUD cycles through readable drive letters in alphabetical order. The side column shows free space. The main instrument and meter show percent used. Empty media readers, disconnected devices and network shares are skipped. Drive labels and capacity refresh every 30 seconds. **Hold layout** pauses drive rotation.

### Network adapter

**Settings → Readings → Network adapter** shows the adapter Windows selects for outbound traffic, its receive link speed and its local address. This is the connection speed reported by the adapter. The separate **Download** and **Upload** readings measure actual traffic. The HUD checks the route every five seconds, preferring IPv4 and using IPv6 when needed. Long IPv6 addresses get separate lines.

![Adapter and link speed with example local and public IP addresses](docs/network.png)

**Public IP** adds the address seen by [ipify](https://www.ipify.org/). A VPN or proxy can change this address. A dash means it is hidden, pending or unavailable. Turn off **Public IP** to stop lookups and keep local details. Turn off **Network adapter** to hide both addresses before sharing your screen. On upgrade, the adapter strip starts on if either Download or Upload was enabled.

### Temperatures and fans

In **Settings → Readings**, switch **PC temperatures** and **Fan speeds** on or off independently. Both start on for new installations. In the 1×1 widget, a horizontal strip rotates with the history graph, network adapter, music and launches. In an expanded grid, the strip gets its own slot. It shows up to three values at once and cycles through extra sensors every five seconds.

![Sample horizontal strip with CPU and GPU temperatures and measured GPU fan RPM](docs/cooling.png)

The screenshot uses example values. Sensor availability varies by hardware, driver and permissions. The HUD reads local sensors without installing a driver, changing fan settings or uploading measurements.

- **GPU** and **GPU F1 / F2** show the GPU temperature and individual fan speeds on supported NVIDIA cards. Other graphics drivers may expose temperature and main fan RPM through Windows. A reported **0 RPM** is valid. **GPU SET** in percent is the driver's requested fan speed.
- **C:** and other drive letters show the physical drive temperature. The HUD checks supported fixed disks every 30 seconds and uses one letter per disk, even when several partitions share it.
- **CPU** uses a package or control temperature from [Libre Hardware Monitor](https://github.com/LibreHardwareMonitor/LibreHardwareMonitor) or [Open Hardware Monitor](https://openhardwaremonitor.org/) when running and exposing local WMI sensors. **CPU MAX** is the highest available CPU core temperature when no package sensor is available. These optional programs can also supply fan speeds. Allow up to 30 seconds for detection.

GPU and hardware monitor readings refresh about every five seconds. The HUD skips unavailable sensors and leaves the strip out of the rotation if none report data. Select **°C** or **°F** at the bottom of Settings to change hardware and weather temperatures together.

**High temperature warnings** turn the affected label, number, unit and thermometer fill red and add an exclamation mark. A hot sensor takes the first temperature slot while the strip is visible. The check uses Celsius internally, so switching to °F preserves the same warning point.

| Sensor | When the warning appears |
| --- | --- |
| CPU or CPU MAX | 90°C (194°F) |
| GPU | The driver’s reported temperature limit, with 85°C (185°F) as a fallback |
| Local drive | The lower available device warning or upper threshold. If neither is available, 70°C (158°F) for detected solid-state drives and 60°C (140°F) for other drives |

These are display warnings. Operating limits vary by model. Check the manufacturer’s specifications for your hardware. The HUD never controls cooling or changes device limits.

![Simulated high CPU temperature with normal GPU temperature and fan speed](docs/heat-warning.png)

### Now playing

Play a track and look for the **Now playing** strip. It shares the horizontal row with the history graph, hardware sensors, network adapter and nearby rocket launches. It rotates about every 20 seconds at the default pace. Pause or stop playback and the other readings get the row back. To turn it off, open **Settings → Readings → Now playing**.

![Simulated track with orange level bars, title, blue artist line, progress and elapsed time](docs/now-playing.png)

- **Supported players.** The HUD follows the current [Windows media session](https://learn.microsoft.com/en-us/uwp/api/windows.media.control.globalsystemmediatransportcontrolssessionmanager) on Windows 10 version 1809 or later and Windows 11. Music players, browser tabs, podcasts and videos can all appear if they publish playback details to Windows. When several players are open, Windows chooses the current session.
- **Reading the strip.** The orange digits show elapsed time. The blue time below is the track length. Streams and some players omit timing or the artist. Long text scrolls when **Fade between readings** is on.
- **Level bars.** Each column shows a recent peak on the default audio output. Other sounds from the PC also contribute. The values are sampled once per second and move from right to left.

The screenshot uses a fictional song. You can keep the strip in place with **Hold layout** while it is showing. An imminent launch still takes priority.

### Weather

Choose a city in **Settings → General**. The same city centers the aircraft, vessel, launch and satellite trackers. The HUD keeps your saved weather city on upgrade. The default is **Tokyo, Japan** in **°F**. Under **Readings → Environment**, use **Weather** for current conditions and **Weekly forecast** for a seven-day outlook. You can enable either one or both.

| Current conditions | Weekly forecast |
| :---: | :---: |
| ![Tokyo temperature, conditions, low and high](docs/tokyo.png) | ![Seven days of weather symbols, high and low temperatures and precipitation chances in Tokyo](docs/weekly.png) |

The weekly forecast rotates into the large block. Choose **Settings → Readings → Environment → Weekly forecast** to bring it into view once data arrives. The first row is today in the selected city. Each row shows the day's high and low, then its highest hourly chance of precipitation in blue. A dash means the chance is unavailable.

![Location settings showing Tokyo, the location search box, unit switch and last forecast update](docs/weather.png)

1. Enter a city or postal code and click **Search**.
2. Choose the correct city and region from the results. Changing the location updates the enabled readings. Any readings you turned off stay off.
3. Choose **°C** or **°F** under **General** for weather and PC temperatures. Changing the city leaves the clock and date settings alone.

Current conditions and the full week share **one request per hour at most** for the selected city. The HUD waits at least an hour even after a failed request. Restarting the widget, switching units and opening the forecast reuse the saved data.

If an update fails, current conditions show their age and disappear after two hours. The seven-day display shows **CACHED** and expires 24 hours after the last successful update. Local readings keep working offline.

### Flight grid

1. Open **Settings → Readings → Traffic** and turn on **Flight grid**. The map and aircraft filters appear just below it.
2. Choose your city in **Settings → General**.
3. Click the enabled **Flight grid** name in **Readings** to lock it in place while the highlighted flight cycles.

| Flight grid with simulated traffic | Aircraft settings |
| :---: | :---: |
| ![Air traffic over Tokyo with altitude, ground speed, vertical speed and track for ANA242 in the side column](docs/flight-grid.png) | ![Aircraft switch and shortcut to the shared city search](docs/aircraft.png) |

North is up. The green diamond marks the selected location. The HUD plots the **up to eight airborne aircraft within 25 miles** where coverage allows. The scale at the top right adjusts to fit them. Dots represent crowded positions or missing directions.

**Flight map** starts on. A thin blue line traces the coast and a pale tint marks the water. The HUD chooses up to four nearby city labels that fit around the aircraft, compass and scale. Turn off the switch in **Readings → Traffic** for the plain grid.

Individual widget and screen saver cards show layers relevant to that reading. **Flight grid** can show airports. Shipping lanes appear on **Marine traffic**, rail lines on **Trains** and road lines on **Highway incidents** when **Roads** is on. **Satellite grid** shows just city names and satellites over the skin’s grid. **Space stations** keeps the coastline as the view follows the station.

The combined map can show several layers at once. The [offline atlas](third_party/maps/README.md) includes city names, coastlines, terrain, roads and faint country, state and province lines. Regional names appear where space allows. The HUD caches the area around your location locally.

Look for a ring with a runway at airports, a triangle at summits and a small tower at US fire lookout sites. Labels appear where space allows, with priority for traffic and cities. The largest maps show elevations in meters when they fit. Windowed maps spread peak labels across the visible ridges. Larger windows and higher Density settings allow more peaks. When live reports crowd the view, fewer peaks appear and their labels dim. Some lookout sites are historical. Roads and coastlines are approximate.

The blue ring moves about every three seconds. Recognized firefighting callsigns come first, followed by fire services and government aircraft. The remaining spots go to the nearest routine flights and rotate in shuffled order. Distance breaks ties within each priority group. The line below the map shows the selection rank, callsign and distance.

The label shows an aircraft role, agency or model when the feed has enough information. For example, **TKR** identifies a fire tanker. A role does not confirm a dispatch or identify the fire a crew is working. Classification uses the existing [adsb.lol](https://www.adsb.lol/docs/open-data/api/) reports and [FAA designators](https://www.faa.gov/air_traffic/publications/atpubs/cnt_html/chap3_section_3.html), including [special callsigns](https://www.faa.gov/air_traffic/publications/atpubs/cnt_html/chap3_section_4.html).

The side column follows the blue ring. It shows **altitude** in feet, **ground speed** in knots, **vertical speed** in feet per minute and **track** in degrees clockwise from true north. Positive vertical speed means climbing and negative means descending. The HUD skips missing fields. It uses barometric altitude and vertical speed when available, with geometric values as a fallback. See the [readsb field definitions](https://github.com/wiedehopf/readsb/blob/dev/README-json.md) for the units in the feed.

The green time is the snapshot time on your PC. Desktop flight reports refresh at most once every five minutes when the grid is visible, coming up next or monitoring overhead traffic with event priority on. Returning within five minutes reuses the snapshot. Highlighting a flight does not contact the provider. These snapshots can miss traffic or lag actual positions. Use them for display only.

### Flight restrictions and cruise ships

| FAA flight restrictions | Marine traffic | APRS traffic |
| :---: | :---: | :---: |
| ![Sample active and upcoming FAA restrictions with a countdown and altitude range](docs/flight-restrictions.png) | ![Simulated cruise ship, tanker and cargo ship off Miami](docs/cruise-ships.png) | ![A test station’s scrolling APRS comment with speed, course and report age beside the map](docs/aprs-message.png) |

These previews use simulated reports.

In **Settings → Readings → Traffic**, select **Flight restrictions** or **Marine traffic**. The compact readings check for updates every five minutes.

- **Flight restrictions** starts at 250 miles and zooms out to show up to eight distinct, time-limited [FAA notices](https://tfr.faa.gov/). Red indicates an active restriction. Your primary color indicates an upcoming one. The countdown shows time until the next start or end. Always check the official NOTAM before flying.
- **Marine traffic** includes a worldwide sample of recent [AISHub](https://www.aishub.net/) reports that match the cruise catalog. Coverage varies. This uses [Open Waters AIS](https://openwaters.io/api/ais/) and [Wikidata](https://www.wikidata.org/wiki/Q39804). See [coverage, filtering and data terms](INSTRUMENTS.md#traffic).

Under **Radio**, **APRS traffic** keeps the station’s comment and available readings together on one page in the widget and the full-size screen saver map. Only the comment scrolls. The full-size map holds the station through the last line before moving on. Right-click the tray icon, choose **APRS packets**, then select a callsign to read or copy the available text at your own pace.

The map can use [APRS World](https://aprs.world/) without a callsign. It expands from 100 to 500 miles when fewer than four stations are nearby. [Local files and APRS-IS](INSTRUMENTS.md#privacy-and-optional-inputs) remain available.

### Parks

Turn on **Environment → Parks** to see green outlines and selectable tree markers around the map center. The compact reading cycles through nearby parks with the type, distance and bearing to a point inside the mapped area. The offline atlas includes over 4,600 mapped parks worldwide. Coverage varies, especially for smaller state and local parks. [OpenFreeMap](https://openfreemap.org/) · © [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).

![Compact park reading showing an example park boundary, distance and bearing](docs/parks.png)

### Marine traffic

The Windows map combines local positions and a worldwide cruise ship sample under one switch. Pan to a region and use **Density** to show up to 512 vessels. The local search follows the map center even at the widest zoom, covering 50 to 340 miles depending on zoom and latitude. Global cruise reports can appear beyond that search area when in view. Dashed lines show general shipping connections. Solid outlines mark US charted lanes and fairways.

Click **Marine traffic** under **Settings → Readings → Traffic**. The green diamond marks your city. The compact map shows up to **eight nearby vessels within 50 miles**, closest first. It can show more distant cruise ships when no local reports are available. A blue ring moves to the next vessel every four seconds. Choose **Hold layout** to keep the map in place while the highlight cycles.

| Simulated traffic off Long Beach | Marine settings |
| :---: | :---: |
| ![Pacific Dawn selected near Long Beach with a speed of 14.2 knots, course of 138 degrees, length of 218 metres and cargo vessel type](docs/marine.png) | ![Marine controls for location, stationary vessels and the coastline map](docs/marine-settings.png) |

Data: [AISHub contributors](https://www.aishub.net/) via [Open Waters AIS](https://openwaters.io/api/ais/) · [AISHub terms](https://www.aishub.net/terms)

- Look below the map for the vessel’s name and distance. If the name is missing, the HUD uses its call sign or nine-digit maritime identity (MMSI).
- The side column shows **speed over ground** in knots, **course** in degrees, **length** in metres and **vessel type** when available. Heading can substitute for missing course. Recognized types include tugs, fishing boats, cargo ships and tankers. Other reported types show their AIS code.
- Under **Settings → Readings → Traffic**, turn on **Hide stationary vessels** to see up to eight vessels reporting at least one knot, excluding those marked anchored, moored or aground. Switching filters reuses the same snapshot. **Marine map** toggles the offline background.
- The green time shows when your PC received the snapshot. The regular ship feed accepts reports up to one hour old. Check **Last reported** when selecting older search results. The desktop HUD checks for a fresh report every five minutes while the map is visible or about to rotate in. Coverage varies and many small boats do not transmit AIS. Use this display for personal, noncommercial viewing only. Never rely on it for navigation.

### Satellite grid

1. **Satellite grid** starts on under **Settings → Readings → Space**. The filters appear below the switch. Choose your city in **General**.
2. **Hide Starlink** starts on. Turn it off to include Starlink satellites. Saved choices take precedence.
3. Turn on **Hide NORAD-only satellites** to skip satellites whose purpose line would show only a NORAD catalog number. Satellites with a recognized purpose remain eligible.
4. Click the enabled **Satellite grid** name in **Readings** to keep it in place while the blue highlight advances every three seconds.

**Hide NORAD-only satellites** starts off. Both filters save independently. The HUD applies them locally before picking the nearest eight, so the next closest matches can fill the grid without a new download.

| Example ground map with Starlink and the time bar hidden | Satellite settings |
| :---: | :---: |
| ![Simulated sky over Tokyo with Flock 4H-24 highlighted and labeled Earth imaging](docs/satellites.png) | ![Satellite settings showing the separate Hide Starlink and Hide NORAD-only satellites switches](docs/satellite-settings.png) |

**Ground map with cities** starts on. North is up and the green diamond marks your selected location. Each marker estimates the point on Earth below a satellite. The number at upper right gives the ground distance to the outer ring. Turn off this switch in **Settings → Readings → Space** to restore the sky view, where the center is directly overhead and the outer ring is labeled with its elevation angle.

The green number gives the selected satellite's rank by straight-line distance from your location. The two lines below the plot show its name, straight-line distance in miles, purpose and elevation above the horizon. This distance includes altitude, so it can be much larger than the ground distance on the map. For an unfamiliar satellite, the HUD shows its NORAD catalog number in place of a purpose.

The display estimates positions above the horizon. Daylight, clouds, Earth's shadow and satellite brightness can all affect what you can see outdoors. The HUD recalculates positions **locally every five seconds** while the grid is showing. Changing the filter or city reuses the same catalog.

### Nearby launches

The launch tracker starts on and uses the shared location. The strip stays hidden when no launches match.

1. Open **Settings → Readings → Space** and enable **Rocket launches**. Set the shared location in **General**.
2. Choose a **Search radius** from 100 to 2,000 miles. The default covers all providers within **500 miles**. Turn on **SpaceX only** to narrow the results.
3. Watch the horizontal history strip. It scrolls through nearby events in time order and shares that space with the history graph, hardware sensors, network adapter and music. In a 1×1 layout, turn off the additional strips in **Readings → Hardware** as well as **History graph**, **PC temperatures**, **Fan speeds**, **Network adapter** and **Now playing** in Readings for a dedicated launch strip. Turn off **Hide strip when no launches match** to see an empty or offline message.

![Launch settings with a 500-mile search and all providers enabled](docs/launches.png)

| Upcoming launch | Final ten minutes |
| :---: | :---: |
| ![Launch strip with a countdown and local time](docs/launch-strip.png) | ![Red CAUTION strip and diagonal rails around a countdown](docs/launch-caution.png) |

The two launch examples use **simulated schedules**. The strip shows the provider, vehicle, mission, site and approximate straight-line distance from your selected city. **01/03** means the first of three nearby launches. Precise times follow **General → Use UTC (Zulu)**. Day-only estimates show the UTC date.

| Indicator | Meaning |
| --- | --- |
| **GO** and a countdown | The schedule includes a launch time precise to the minute or second. The countdown runs locally. |
| **CAUTION** | An upcoming **GO** launch is within ten minutes. The red striped alert takes priority over music, the graph and other launches, even while the layout is held. |
| **TENTATIVE**, **TIME TBD** or **ON HOLD** | The time is uncertain or the launch is paused. The HUD suppresses the countdown. |
| **CACHED** | The last refresh failed or the schedule is over an hour old. Countdown and caution alerts stop until fresh data arrives. |

The feed refreshes hourly. A last-minute delay may reach the HUD after the countdown ends. Check the launch provider for live confirmation.

### Network and privacy

The additional instruments have [separate feed, privacy and refresh details](INSTRUMENTS.md#privacy-and-optional-inputs). A fresh setup uses Tokyo, Japan and Fahrenheit. New installs and **Default** enable Satellite grid. The readings that start off are AM / FM radio, APRS traffic, Air pollution map, Airport weather, Amateur passes, Antipode, Cell towers, Coordinates, Fire hotspots, GPS week, Grid locator, HAM repeaters, HF propagation, Highway incidents, Lightning, National economies, Ocean buoys, Parks, Power plants, Radiation, Reservoirs, Sidereal time, Starlink trains, Subsea cables, Traffic cams, Trains, Weather radar, Weather radio and Weather stations. Review **Top processes**, **Audio spectrum**, **Network latency** and **Local inference** before sharing your screen. Saved switches take precedence when you upgrade.

**Network adapter** starts on and **Public IP** starts off. When you enable Public IP, the HUD requests a plain-text IP address from [ipify](https://www.ipify.org/) over HTTPS when a route is available. It refreshes every 30 minutes, retries after five minutes on failure and checks again when the adapter or local address changes. The request contains no adapter name, local IP or sensor data. Addresses stay in memory and the HUD never writes them to its settings file.

**Now playing** reads playback details and output levels locally. It does not record audio, save a listening history, send track details to a service or require a streaming account connection. The title and artist are visible to anyone who can see your desktop.

Weather is enabled on first run. [Open-Meteo](https://open-meteo.com/) receives the selected city's coordinates for forecasts and the text you explicitly search for. The app does not look up your physical location or send system readings. Turn off both **Show local weather** and **Weekly forecast** to stop automatic forecast requests.

The most recent weather response, coordinates and request times are stored separately in `%LOCALAPPDATA%\norad-at-home.weather.json`. The HUD uses this file to respect the hourly limit across restarts.

The tracker requests up to 100 upcoming launches from [Launch Library 2](https://ll.thespacedevs.com/docs) at startup and hourly while enabled. Turn off **Rocket launches** to stop these requests. The shared location search uses Open-Meteo. The HUD filters the schedule on your PC without sending your city or ZIP code to the launch provider. Entries without site coordinates or at least a calendar date are skipped. Cached launch data expires two hours after the last successful refresh.

The flight grid sends the shared location’s coordinates to [adsb.lol](https://www.adsb.lol/docs/open-data/api). It uses the public feed without an account or API key. The full-size screen saver keeps a short position history in memory. A timing file in LocalAppData shares request limits across launches. It contains no locations or aircraft identifiers. Selecting a different city can request a new snapshot immediately. Turn off **Flight grid** to stop requests.

**Marine traffic** sends a rectangular search area around the map center or shared location to [Open Waters AIS](https://openwaters.io/api/ais/). No account or API key is needed. The HUD filters AISHub reports by distance locally and keeps only the nearest results in memory. A new location can trigger a new request. Disable **Marine traffic** in **Readings → Traffic** to stop these area requests. The same switch controls worldwide passenger tiles and cruise ship identifier lookups on that service. **Parks** uses the [bundled offline atlas](third_party/maps/README.md#parks) and sends no location or tile requests.

The satellite grid requests the global active satellite catalog from [CelesTrak](https://celestrak.org/NORAD/documentation/gp-data-formats.php) when a visible or upcoming reading or an enabled pass monitor needs it, **at most once every six hours**. It sends no city or coordinates to CelesTrak. The catalog and retry time are stored in `%LOCALAPPDATA%\norad-at-home.satellites.csv` and the adjacent `.csv.retry` file. A failed download triggers a 24-hour wait. Older data is labeled **CACHED** and expires after three days. ISS visibility, space stations and other pass readings share this catalog even when **Satellite grid** is off.

## Screensaver

Open **Settings → Screen Saver** to choose the skin, color, brightness, monitor, switching pace, shuffle, fade and full-size map. The screen saver starts with **Quasar** and the widget starts with **Default**. Your saved skin choices take precedence. Changes on this tab leave the widget alone.

Click **Test** or right-click the NORAD@home tray icon and choose **Screensaver**. Move the mouse, click, or press a key such as **Esc** to return to your desktop. Your widget keeps its original size, position and visibility.

![Sample full-screen view with a red world clock above curved, glowing instruments and a soft floor reflection on black](docs/screensaver.png)

**UI scale** sets a fixed panel size independently for the screen saver and widget. The screen saver starts at **150%** (480 pixels per panel) and the widget at **125%** (400 logical pixels). The clock row keeps its own sizing, with UTC in the center and additional cities across the available width. [Customize clock fonts, sizes, colors and the solid background](SKINS.md#screen-saver-clocks-and-background) in the skin file. Other monitors use the same background. Windows supplies the time zones, including seasonal clock changes. The screenshot uses simulated readings.

One enabled map, chart, history graph or astronomy view takes the center of the screensaver. It spans two rows and two columns, including its sidebar. The plot expands while labels, borders and sidebar text keep their usual sizes. The featured reading rotates at the selected switching pace even when automatic shuffling is off. **Hold layout** keeps it in place.

The screen saver fits up to two columns on each side of the center feature. Quasar uses the outer column for slim instruments when data is available. Long bars sit above the feature. Extra bars and panels rotate into view at the same scale, even with **Shuffle sections** off. If a two-by-two feature won’t fit between the clocks and reflections, the screen saver shows regular panels. Reduce **UI scale** to fit more readings.

### Full size map

![Evangelion full size map with a simulated tanker near Long Beach](docs/full-map.png)

[Watch the simulated map tour on ZIPFX](https://www.zipfx.net/norad-at-home.html#full-map).

Full size map starts off. Enable it separately under **Settings → Widget** and **Settings → Screen Saver**. **UI scale** also sets the size of the bars above the screen saver map. Only the long bars above the map rotate. Use **Hold layout** to pause bar rotation. The top row keeps the normal desktop bar sizes and columns. Without any bars the map fills the widget. Choose **Evangelion** for a sector reticle and a striped telemetry panel.

The regular map stays centered on your city. It starts with the densest nearby group, then adjusts the zoom to fit the nearest highlights in each category. The camera holds steady as those highlights cycle. Enter **1–64** in **Per reading** next to **Full size map** to choose how many contacts to highlight at each stop. The default is **8**. The widget and screen saver share this setting. Each reading shows up to the chosen number of available contacts. The air pollution map gets one view. Highlights start closest to your city and work outward. Extra markers appear when they fit the view, including aircraft. They do not affect the zoom. The separate [Air Traffic panel](#flight-grid) keeps its flight priority rules. One contact gets ten seconds, two get five seconds each, and larger groups get four seconds per contact. Long APRS comments get extra time. The sidebar shows the next three categories when space allows. After the geographic stops, the map visits **Orbitals → Juno dashboard → Planets** in that order. It skips disabled or unavailable views, then starts a fresh local view without zooming back through the earlier stops.

At a radius of **3,600 miles** from the center to the top of the map, ordinary satellites begin to fade. By **5,400 miles** they disappear. A thin blue rim marks the edge of the world wherever the map extends beyond it. The map keeps its distance and bearing scale, so land near the outer edge can look stretched.

![Orbitals shows station tracks and the upcoming Juno and Planets views using sample data](docs/orbitals.png)

Choose these views independently under **Settings → Readings → Space**.

- **Space stations** keeps the ISS and Tiangong on the regular, city-centered map. Its separate card follows one station at a time.
- **Orbitals** shows a wide view of Earth with both station tracks. Solid lines show recent positions. Dashes and an arrow show the predicted path. Both stop at the visible horizon. The sidebar measures distance and bearing from your city. If your saved settings predate Orbitals, it starts with the same setting as Space stations.
- **Juno dashboard** shows Jupiter and its four Galilean moons. In the full-size view, a single thin oval shows the tilt of Jupiter's equator. A small scale below the planet measures distance in Jupiter radii (Rj). When spacecraft tracking is available, a marker shows Juno or an arrow points toward it beyond the frame.
- **Planets** shows the eight planets around the Sun. The angles follow current positions. Distances and planet sizes are schematic.

Enable **Star chart** to see constellations, bright stars, the Sun, Moon and planets in the space around Earth. The sky updates once a minute using the selected location and current time. The stars follow the direction of the map camera, so Earth hides part of the sky. These layers add no network requests.

**Air pollution map** gets its own turn with a full-color hexagonal grid. When the grid doesn’t fit the full map, it fades into the terrain along a circular edge. Cities inside the overlay show estimated AQI. **Weather radar** adds faint local clouds and rain. As you zoom out, clouds fade away before the forecast grid ends. The radar layer softens near the limits of its own coverage. **Active fires** keeps red location markers and available US perimeter outlines in view. **Fire hotspots** uses red squares for satellite detections. These can include non-fire heat sources, and wildfire outlines can be incomplete or delayed. Other contacts stay dimmed until their turn.

Airports, mountain peaks and fire lookouts stay in the background and never take a turn in the sidebar. Cell towers start off on a new setup.

Choose the feeds in **Settings → Readings**. The map uses their existing refresh schedules, filters and coverage. The map frames the nearest reports for your chosen count when available. Crowded areas show smaller dots and fewer labels. A satellite marker shows the point on Earth directly below the satellite. The full-size map can widen a flight query from 25 to 75 miles to show up to twenty nearby aircraft in sparse areas. The desktop flight grid keeps its 25-mile radius. **Settings → Readings → Traffic → Government aircraft only** filters both views using military flags, recognized agency callsigns and operator names. The filter starts off. A tanker callsign alone does not qualify, and incomplete operator data can hide a public aircraft. Switching the filter reuses the current report. If fewer aircraft qualify, the map shows as many as the feed provides.

The sidebar counter shows progress through the highlights. **In view** counts all contacts in the frame, including the dimmed layers. New arrivals wait for the next round. If objects move, the next highlight goes to the closest remaining contact in the group. Contacts that leave the view are skipped. Aircraft and vessels move only when their category is featured. A fresh speed and course can give the marker a short estimated start behind the first known position. After that it glides between reports. Trails use only observed positions. When updates slow down, **REPLAY** marks movement from a cached aircraft report up to five minutes old. The marker stops at the reported position, with **CACHED** beside the observation time. This replay behavior applies to the automatic tour. A pair of orange chevrons points toward the selected contact while it is outside the frame.

Marine traffic refreshes about once a minute in this view. While aircraft are featured, requests can be as close as 10 seconds apart. The [adsb.lol anonymous limit](https://www.adsb.lol/docs/open-data/api) is shared per IP. The app shares a rolling limit of 480 requests per day across flight searches, the desktop and the screen saver. A local file stores request times and cooldowns. After 400 calls the remaining requests are spaced out. Provider limits and gaps in coverage can slow updates.

Choose **Screensaver** from the tray to start the full-screen view immediately. For automatic playback when your PC is idle, use the ZIP.

1. Extract the ZIP to a permanent, writable folder. Keep `norad-at-home.exe`, `NORAD@home.scr` and `Skins` together.
2. Open `norad-at-home.exe`. Right-click its tray icon, choose **Install screen saver…** and confirm the file location. This works even if another program such as AutoCAD opens `.scr` files. Your file associations stay the same.
3. In **Screen Saver Settings**, select **NORAD@home**, try **Preview**, set **Wait** and choose whether Windows should require sign-in when you return. Select **Apply** and **OK**. Set the wait time shorter than your display sleep timer.
4. To change or remove the selection, go to [**Settings → Personalization → Lock screen → Screen saver**](https://support.microsoft.com/en-us/windows/experience/configure-a-screen-saver-in-windows). Select **(None)** or another saver before moving the folder.

If Windows recognizes the .scr file, you can also right-click it and choose **Install** under **Show more options**.

The desktop and screen saver share readings, location and the library of editable skins. When the widget is running on the same Windows desktop from the same folder, it supplies the live readings. Otherwise the screen saver can run on its own. The small Windows preview shows a local sky sample without contacting data providers. **Preview** opens the full wall with your readings. Anyone looking at the screen can see enabled readings, including addresses or media titles.

## Tray shortcuts

| Command | Effect |
| --- | --- |
| **Settings** | Open General, Readings, Widget and Screen Saver |
| **Screensaver** | Open the full-screen view. Move the mouse or press a key to exit |
| **Install screen saver…** | Select NORAD@home in Windows Screen Saver Settings. Available with the screen saver from the ZIP |
| **Operating mode** | Apply a reading preset |
| **Corner** | Move the HUD to another corner of the selected display |
| **Hold layout** / **Resume shuffle** | Freeze or resume placement and instrument selection. Measurements continue updating |
| **Next reading** | Advance the main instrument, including while held |
| **APRS packets** | Read or copy full station reports when APRS has stations available |
| **Hide HUD** / **Show HUD** | Hide or restore the overlay without exiting |
| **About & credits** | View data sources and third-party notices |
| **Quit** | Remove the overlay and tray icon and close the process |

Preferences are saved in `norad-at-home.json` beside the executable after a change. If the folder is read-only, the fallback is `%LOCALAPPDATA%\norad-at-home.json`. To move your settings, copy the JSON file with the executable. To reset them, quit and move the current and former settings files out of both locations. To uninstall, turn off **Run at startup**, quit and remove the executable, its preferences, the weather and satellite caches, and the optional energy totals described in the [Energy guide](INSTRUMENTS.md#infrastructure).

## Build from source

On **macOS**, run `bash macos/build.sh --test` from the project root. The universal app is in `build/NORAD@home.app`. See [Mac build and test instructions](macos/README.md#build-and-test) for prerequisites and AppKit tests.

On **Windows**, use PowerShell and a **64-bit MinGW-w64 GCC toolchain with POSIX threads**. The build was tested with GCC 12.2. Put the toolchain's `bin` folder on `PATH` so that `gcc`, `g++`, `windres` and `objdump` are available. Run these commands in the project root.

```powershell
.\build.ps1 -Test
.\dist\norad-at-home.exe
```

The build script compiles the manifest, icon and credits with `windres`, compiles the Astronomy Engine C source and the C++17 sources with size optimization, then links a Windows GUI executable with the MinGW runtimes linked statically. It checks the imported libraries and places the portable executable in `dist`. Intermediate objects go in `build`. Both folders are ignored by Git. Quit any copy running from `build` or `dist` before rebuilding.

| Command | Purpose |
| --- | --- |
| ` .\build.ps1 ` | Build without tests |
| ` .\build.ps1 -Package ` | Build the desktop EXE, Windows screen saver and portable ZIP with all eight editable skins. To package a signed EXE afterward, run `.\tools\package.ps1` against the signed file in `dist`. Both programs in the archive use the same bytes. |
| ` .\build.ps1 -Test ` | Check Settings visibility, startup shortcuts in a test folder, all seven languages, saved preferences, placement, drive rotation, network formatting, aircraft timing, vessel filtering and telemetry, satellite positions and filtering, cache backoff, time bar controls, sensor rotation, music rotation and scrolling, launch alerts, forecast parsing and transparent rendering offline |
| ` .\build.ps1 -TestWeather ` | Also test Tokyo lookup and forecast retrieval over HTTPS |
| ` .\build\tests.exe --network ` | Check the active adapter and live public IP lookup without printing either address |
| ` .\build\tests.exe --aircraft ` | After a test build, check the live Tokyo aircraft feed over HTTPS |
| ` .\build\tests.exe --marine ` | Check the live Long Beach feed and count available vessel details without printing identifiers |
| ` .\build\tests.exe --launches ` | After a test build, check parsing against The Space Devs' development feed |
| ` .\build.ps1 -Screenshots ` | Regenerate the README images in `docs` using live system readings, the Tokyo forecast and simulated playback, aircraft, vessel, satellite and launch examples. Allow about 30 seconds for history |
| ` .\dist\norad-at-home.exe --marine ` | Start on Marine traffic if enabled and the HUD is closed |
| ` .\dist\norad-at-home.exe --satellites ` | Start on the satellite grid if enabled and the HUD is closed |
| ` .\dist\norad-at-home.exe --settings ` | Launch directly into Settings |

After a test build, start the HUD and run ` .\build\desktop-test.exe ` in the same Windows session. It checks placement and whether Windows accepts new frames. Visually check the desktop as well, especially with experimental icon placement enabled.

### How it works

- [main.cpp](src/main.cpp) runs the Win32 tray menu, single-instance host and non-activating layered overlay at the bottom of the application window stack. [desktop.cpp](src/desktop.cpp) creates a top-level, click-through window. [windows-saver.cpp](src/windows-saver.cpp) handles Windows screen saver options and the embedded preview.
- [settings.cpp](src/settings.cpp) implements the native settings window, switches and color picker. [startup.cpp](src/startup.cpp) manages the optional per-user sign-in shortcut.
- [language.cpp](src/language.cpp) embeds the translations and checks their formatting arguments at compile time. Switching languages works offline.
- [metrics.cpp](src/metrics.cpp) collects enabled local readings on a worker thread. Most refresh once a second. Drive capacity refreshes every 30 seconds. [system.cpp](src/system.cpp) queries Windows and display details locally. The worker caches those details for a minute and refreshes them when you change monitors or display mode.
- [cooling.cpp](src/cooling.cpp) reads GPU and drive sensors and checks for optional hardware monitors on the sampling thread. Disabling both sensor switches stops these queries.
- [data.cpp](src/data.cpp) handles preferences, city search, public IP lookup, weather, aircraft, vessel, orbit and launch downloads. WinHTTP requests run separately from rendering.
- [aircraft.cpp](src/aircraft.cpp) manages snapshot expiry, rate limits and local flight highlighting.
- [marine.cpp](src/marine.cpp) computes search bounds and maintains the nearest vessels, moving filter and refresh timer.
- [satellites.cpp](src/satellites.cpp) uses [SGP4](https://celestrak.org/software/tutorials/sgp4.php) to estimate positions on a background thread. A full scan once a minute finds nearby candidates. The five-second updates recalculate their directions and distances. Changing the location or either satellite filter starts a new local scan.
- [media.cpp](src/media.cpp) reads Windows media metadata and timing on the sensor worker. It uses MinGW’s WinRT interfaces and the system runtime through `-lruntimeobject`.
- [juno.cpp](src/juno.cpp) projects the Juno trajectory and Galilean moons onto the sky for the selected location.
- [dsn.cpp](src/dsn.cpp) reads NASA’s public DSN XML with Windows XmlLite and keeps up to 24 power samples per active link in memory.
- [launch.cpp](src/launch.cpp) filters the schedule by distance, formats local and UTC times and controls countdowns, rotation and warnings.
- [layout.cpp](src/layout.cpp) shuffles compatible slots and keeps each reading's history. [render.cpp](src/render.cpp) draws the seven-segment digits, labels and graph using GDI+ and per-pixel alpha.

The [design notes](HUD-PLAN.md) include three early concepts and ideas for future readings.

## Troubleshooting

- **No visible HUD** — Open **Settings → Widget**, enable **Widget mode** and choose **Primary display** and **Top left**. Enable CPU and memory in Readings. Move any windows covering that corner.
- **Missing GPU or battery** — These fields depend on Windows hardware and driver support. Try another reading if the machine has no battery or compatible GPU counters.
- **Missing characters** — Install the matching Japanese, Korean or Simplified Chinese fonts in Windows language settings.
- **No weather** — Check the switches in **Readings → Environment**, then check the city and last update in **General**. If Open-Meteo is unreachable, the HUD waits until the next hourly check.
- **No satellites** — Select **Settings → Readings → Space → Satellite grid**. If the catalog is unavailable, check your PC's date and time and internet connection. The [provider’s usage policy](https://celestrak.org/usage-policy.php) limits repeated requests, so restarting the widget preserves the retry time.
- **No vessels** — Check **Settings → Readings → Traffic**, switch off **Hide stationary vessels** and check the shared city. A location far inland or outside receiver coverage may have no recent reports.
- **No aircraft** — Check the selected city in **General** and the **Flight grid** switch in **Readings → Traffic**. [Receiver coverage](https://www.adsb.lol/docs/open-data/coverage) varies. The HUD skips ground traffic and reports with positions over a minute old at download. If requests are rate limited, it waits for the provider’s retry interval.
- **No song information** — Check **Settings → Readings → Now playing** and choose **Resume shuffle**. If Windows media controls don’t show the title either, the player may not share it. The HUD cannot identify a track from sound alone.
- **No launch strip** — Open **Settings → Readings → Space** and check the nearby count. Allow up to a minute for the first download. If the count is zero, confirm the launch city, widen the radius or turn off **SpaceX only**. With matches available, choose **Resume shuffle** if the layout is held. The graph shares the strip by default.
- **Schedule unavailable** — The HUD retries in an hour. Local readings keep working. Turn off **Hide strip when no launches match** to see schedule messages on the desktop.

## License

The original NORAD@home code is available under the [MIT License](LICENSE). You can use, modify and distribute it, including commercially, as long as you include the copyright and license notices. Third-party libraries, datasets and data feeds retain their own licenses and terms. See [Sources and credits](#sources-and-credits) and the [instrument guide](INSTRUMENTS.md#where-the-readings-come-from).

## Sources and credits

See the [instrument source directory](INSTRUMENTS.md#where-the-readings-come-from) for additional feeds and the [station catalog notes](third_party/stations/README.md) for offline data and credits.

### Where the readings come from

| Reading | Source | How the HUD uses it |
| --- | --- | --- |
| Current weather and seven-day forecast | [Open-Meteo](https://open-meteo.com/) · [Forecast API](https://open-meteo.com/en/docs) | The HUD rounds temperatures, converts units, draws symbols from weather codes and shows the highest hourly precipitation chance for each day. |
| City and postal code search | [Open-Meteo Geocoding API](https://open-meteo.com/en/docs/geocoding-api) · [GeoNames](https://www.geonames.org/) | Place names, regions and coordinates for the shared weather, aircraft, vessel, satellite and launch location. |
| Windowed and full-size widget map detail | [Mapzen Terrain Tiles](https://registry.opendata.aws/terrain-tiles/) · [OpenFreeMap](https://openfreemap.org/) · © [OpenMapTiles](https://openmaptiles.org/) · © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) | [Land and ocean contours, waterways and close-up streets](MAP-DETAILS.md#map-backgrounds). |
| Offline maps | [Natural Earth](https://www.naturalearthdata.com/) · [GeoNames](https://www.geonames.org/) ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)) · [OurAirports](https://ourairports.com/data/) | The [atlas](third_party/maps/README.md) contains city names, coastlines, country and state borders, region labels, terrain, major roads and summits. The [station catalog](third_party/stations/README.md) adds airports, US peaks and lookout sites. |
| Aircraft positions, flight IDs and telemetry | [adsb.lol](https://www.adsb.lol/) · [ADS-B API](https://www.adsb.lol/docs/open-data/api) · [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/) | The HUD filters airborne reports, converts nautical miles to miles and reads the selected aircraft’s altitude, ground speed, vertical speed and track from the same snapshot. |
| Vessel positions and details | Data: [AISHub contributors](https://www.aishub.net/) · [Terms](https://www.aishub.net/terms) · [Open Waters AIS](https://openwaters.io/api/ais/) | Anonymous snapshots for personal, noncommercial use. Distance, bearing and type labels are calculated locally. |
| Star chart | [D3-Celestial](https://github.com/ofrohn/d3-celestial) © 2015 Olaf Frohn · [BSD-3-Clause license](third_party/sky/LICENSE) · [Astronomy Engine](https://github.com/cosinekitty/astronomy) | The [catalog tool](tools/sky-catalog.mjs) packs bright stars and constellation outlines into a [small table](third_party/sky/catalog.inc). The HUD calculates local positions and planetary brightness offline. |
| Infrastructure | [California ISO](https://www.caiso.com/todays-outlook) · [Open-Meteo](https://open-meteo.com/en/docs) · [Global Power Plant Database, WRI et al., 2021](third_party/energy/README.md) (reduced offline catalog, CC BY 4.0) |
| Satellite orbits and names | [CelesTrak](https://celestrak.org/) · [General Perturbations data](https://celestrak.org/NORAD/documentation/gp-data-formats.php) | Active satellites in CSV format, including six-digit catalog numbers. All positions and distances are estimates calculated locally. |
| Upcoming rocket launches | [The Space Devs](https://thespacedevs.com/) · [Launch Library 2](https://thespacedevs.com/llapi) | Mission names, launch providers, pads, schedules and status. The HUD computes distances, countdowns and the ten-minute warning locally. |
| Now playing | [Windows media sessions](https://learn.microsoft.com/en-us/uwp/api/windows.media.control.globalsystemmediatransportcontrolssessionmanager) · [Windows audio meter](https://learn.microsoft.com/en-us/windows/win32/api/endpointvolume/nf-endpointvolume-iaudiometerinformation-getpeakvalue) | The active player supplies the metadata. Windows provides the output level. |
| Network adapter | [Windows IP Helper](https://learn.microsoft.com/en-us/windows/win32/iphlp/ip-helper-start-page) · [ipify](https://www.ipify.org/) | Windows provides the interface, speed and local IP. The optional HTTPS lookup supplies the public IP. |
| Temperatures and fans | [NVIDIA NVML](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html) · [Windows GPU performance data](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/d3dkmthk/ns-d3dkmthk-_d3dkmt_adapter_perfdata) · [Windows drive temperatures](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntddstor/ns-ntddstor-_storage_temperature_info) | Local sensor data and supported [GPU warning levels](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/d3dkmthk/ns-d3dkmthk-_d3dkmt_adapter_perfdatacaps) and [drive warnings](https://learn.microsoft.com/en-us/windows-hardware/drivers/ddi/ntddstor/ns-ntddstor-_storage_temperature_data_descriptor). Optional WMI sensor sources are listed [above](#temperatures-and-fans). |
| System info and PC readings | [Microsoft Windows APIs](https://learn.microsoft.com/en-us/windows/win32/) | Windows supplies hardware details, performance counters, drive capacity, network activity, audio, power, date and time on your PC. |

Open-Meteo provides weather data under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Review its [API service terms](https://open-meteo.com/en/pricing) before commercial use.

The HUD assigns purpose labels locally from recognized catalog names or IDs. Examples include [Starlink](https://starlink.com/business/transit) and [Direct to Cell](https://www.starlink.com/public-files/DIRECT_TO_CELL_SERVICE_FEB_25.pdf), [OneWeb](https://www.eutelsat.com/satellite-network/oneweb-leo-constellation), [Amazon Leo](https://www.aboutamazon.com/what-we-do/devices-services/amazon-leo), [Planet Flock](https://account.planet.com/pulse/sharing-first-light-images-from-tanager-2-and-superdove-flock-4j/), [Landsat](https://science.nasa.gov/missions/landsat/landsat-9-more-than-just-a-picture/), [GPS](https://www.gps.gov/gps), [Hubble](https://science.nasa.gov/mission/hubble/) and the [International Space Station](https://www.nasa.gov/international-space-station/space-station-research-and-technology/).

### Design and software

- The visual design draws on the instruments in [*Neon Genesis Evangelion*](https://www.evangelion.jp/). [Walabe8](https://www.youtube.com/@walabe8)'s [HUD/GUI 2 video](https://www.youtube.com/watch?v=Y2hiCw8EnnE&t=3s) was a reference for the graph and its guide marks.
- [Winamp](https://winamp.com/) inspired the segmented timer, level bars and scrolling track display.
- [Neofetch](https://github.com/dylanaraps/neofetch) by Dylan Araps inspired the terminal-style **System info** block.
- The C++ [SGP4 implementation by aholinch](https://github.com/aholinch/sgp4/tree/master/src/cpp) is bundled with its [public domain license](third_party/sgp4/LICENSE).
- [picojson 1.3.0](https://github.com/kazuho/picojson/tree/v1.3.0) by Cybozu Labs and Kazuho Oku parses JSON. Its [license and copyright notice](third_party/picojson-LICENSE.txt) ship in the executable under **About & credits**.
- The Windows build uses [MinGW-w64](https://www.mingw-w64.org/), [GCC](https://gcc.gnu.org/) and [GNU Binutils](https://sourceware.org/binutils/).

**[All readings and data sources by category](READINGS.md)**
