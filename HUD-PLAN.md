# NORAD@home

**Design notes · Windows x64**

The default skin uses a large instrument, smaller side readings and horizontal strips. [Evangelion](Skins/) can expand maps across both tracks, position telemetry around the map and draw a custom layout for each field. Both skins share the same model, timers and reading selection.

See the [user guide](README.md) for screenshots and build instructions, and the [skin guide](SKINS.md) for the JSON format.

## Readings and ideas for future versions

**First run** uses Fahrenheit and sets Los Angeles, CA as the shared location for weather, aircraft and rocket launches. The Readings tab has switches for each feed. Current conditions and the weekly forecast have independent switches and share a single hourly request. The date, uptime and clock can share one rotating strip.

The table below is a list of candidates for future versions, including ways to extend existing readings. The suggested refresh intervals still need benchmarking.

| Source | Useful readings | Suggested refresh |
| --- | --- | --- |
| **Time** | Local time, seconds, weekday, date, day of year, week number, UTC, second time zone, workday progress | Local clock every second or minute |
| **Session** | Uptime, last boot, current session duration, time since last input, stopwatch, countdown, focus timer, next break | Local timer |
| **Processor** | Total busy %, busiest logical processor if enabled, 30-second average and peak, recent load trace, logical processor count | 1 s for load, once for core count |
| **Memory** | Physical memory used, available, total and %, committed memory versus limit, peak usage since launch | 1–2 s |
| **Storage** | Selected local drives, free and used GiB, capacity %, low-space flag, space change since launch | 30–60 s |
| **Disk activity** | Read and write throughput, transfers per second, active time, queue length, average latency | 2–5 s while enabled |
| **Network** | Receive and send rates, peak rates, session transfer totals, 30-second history, active adapter, online or offline, link speed | 1 s for rates, on change for status |
| **Wi-Fi** | Signal quality, band, channel, negotiated rate, network name if permitted | On change or 15–30 s |
| **Power** | AC or battery, charge %, charging state, estimated time remaining when available, battery saver, power mode, UPS if exposed | On change or 30 s |
| **Display** | Monitor count, active resolution, display refresh rate, scale, orientation, HDR state where exposed | On display change |
| **Audio** | Volume, output mute, microphone mute, active playback device, device switch | On change |
| **Playback** | Title, artist, elapsed time, duration, output peaks and progress from compatible Windows media sessions | Check playback on the sensor tick and refresh active track metadata every three seconds |
| **Input** | Keyboard layout, Caps Lock, Num Lock, Scroll Lock, connected controllers, accessory battery when reported | On change or 1–5 min for charge |
| **Desktop** | Foreground app, current app session length, process count, thread count, highest CPU or memory consumer | On app switch or 5–15 s. Keep names opt-in |
| **System identity** | PC alias, processor and GPU names, OS build, installed RAM, selected volume label | At launch or hardware change |
| **Graphics** | GPU engine utilization, dedicated and shared memory, adapter name | 2–5 s with supported counters |
| **Sensors** | CPU, GPU or SSD temperature, fan RPM, clock speed, power draw, thermal throttling | 3–10 s only through an available data source |
| **Weather now** | Temperature, feels-like, conditions, humidity, pressure, wind direction and speed, gusts, cloud cover, visibility, dew point | Shared forecast at most once an hour |
| **Flight grid** | Up to 10 reported aircraft within 25 miles, with direction, call sign, distance and snapshot time | [adsb.lol](https://www.adsb.lol/docs/open-data/api) every 5 minutes while displayed. Highlight rotates locally every 3 seconds. |
| **Weather ahead** | Daily high and low, hourly rain chance, next likely rain, snowfall, next six hours, tomorrow, UV, sunrise, sunset, daylight remaining | Reuse the forecast and local clock |
| **Air quality** | US or European AQI, PM2.5, PM10, ozone, pollen where available | Separate optional hourly request |
| **Local reminders** | Next appointment from an opted-in calendar file, time to event, task count, recurring reminders, important date countdown | File change or once per minute |
| **Developer tools** | Current branch, local build result and elapsed time, test totals, job progress, service state | Read a small local status file on change |
| **Connectivity checks** | Latency and recent packet loss to a chosen endpoint, connectivity of a selected service | Opt-in every 30–60 s, no speed tests |
| **Other online sources** | Selected calendar, transit departure, repository checks, feed headline, exchange rate or home automation reading | Optional, cache per provider and respect rate limits |

**Especially cheap additions** derive from readings already collected. Use those samples for min, max, mean, change arrows, peaks, short traces, and threshold duration. An offline timer can count down to sunset from the last forecast. A refresh of the display never needs to trigger another weather request.

**Leave off initially** anything requiring a sensor driver, game hook, constant per-process tracing, full filesystem scans, frequent pinging or account access. GPU, sensor and accessory support vary by device. Unknown values read as unavailable. A disconnected network is distinct from a connected, idle one.

## Visual rules and motion

- The square is a placement boundary. Leave every gap transparent to the desktop. No outer border, background slab, emblem or logo. Draw only the occasional instrument outline, small selection bracket or tag. A narrow dark shadow behind the strokes helps over bright wallpaper.
- Default to the **upper left** with a 20-pixel inset at 100% Windows display scaling. Let users choose any corner on their preferred display. By default, keep the HUD behind application windows and let clicks reach desktop icons. Offer placement behind the icons as an experimental tray option.
- Use a segmented rail, compact side column and dominant numeral inspired by a car HUD. Give the large digits seven-segment shapes. Keep regular-width Bahnschrift or Segoe UI for labels, Consolas for units, and a Japanese fallback where available. Use natural text widths and uniform digit scaling.
- Primary orange `#FF871C` and its label shade `#FF741A` change together. The clock and divider follow the primary color. Keep blue guides `#8FDCFA`, mint status `#9FEDBC` and red alerts `#FF4127` independent. Brightness adjusts the HUD only. Adapt the fixed guide marks and moving signal in the [video around 0:03](https://www.youtube.com/watch?v=Y2hiCw8EnnE&t=3s) to real history.
- Shuffle the grid about every **20 seconds** by default. Swap equal-size cells, exchange the wide rows, or promote a strip above the main number. Keep the clock fixed within the chosen design. Move label, value, unit, status and history together. Validate occupied cells first, skip the last move and serialize simultaneous changes.
- Stagger the display of fresh values across 785 milliseconds. Render the sample once, keep the clock on the first tick, and schedule only sections that changed. Present an entire section at once so the value and its units stay together.
- Use four independent timers. **Switching pace** scales their randomized delays together. At the original speed the grid changes every 3–5 seconds, the main instrument every 5–7 seconds, the meter every 8–12 seconds and the graph every 9–13 seconds. Select primary readings from a shuffled list without immediate repeats. Typical fades take 170 ms. The launch strip rolls in 360 ms. Reduced motion uses instant changes. Hold freezes placement and metric selection while data continues to update.
- Rotate visible drives every five seconds. Show the letter and volume label together. Above 95% usage, highlight only that drive's instruments in red.
- Alternate the graph with upcoming launch times inside a 500-mile radius by default. Use the independently selected launch location to filter the hourly schedule locally. Reserve red striped rails and a CAUTION label for a confirmed launch in its final ten minutes. Avoid flashing and sounds.

## Portable Windows implementation

1. **Host** — One statically linked C++ executable using Windows system libraries. No installer, background service, administrator prompt or browser runtime. Start one instance with a borderless, no-activate tool window and a [notification-area icon](https://learn.microsoft.com/en-us/windows/win32/shell/notification-area). Re-add the icon after Explorer restarts. Remove it and stop workers on Quit.
2. **Tray and Settings** — Keep the HUD behind application windows. Anchor inside the selected monitor's work area and recalculate for DPI, taskbar or monitor changes. Always pass clicks through to the desktop. Offer operating mode, corner selection, hold, next reading, hide and Quit in the tray. Use Settings for display, margin, scale, color, brightness, readings, weather and shuffle. Save preferences to an adjacent JSON file with a per-user fallback if read-only.
3. **Sampling** — A timer posts due local reads to a worker. Use [CPU time deltas](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getsystemtimes), [physical memory](https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-globalmemorystatusex), [volume space](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getdiskfreespaceexw) and [adapter byte counters](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/ns-netioapi-mib_if_row2). Derive rates using elapsed time. Reset baselines on resume, counter reset or adapter change. Publish timestamped snapshots and a bounded history per enabled series.
4. **Weather** — Resolve a chosen [city or postal code](https://open-meteo.com/en/docs/geocoding-api) once. Confirm the matching place and cache approximate coordinates. Fetch only selected [forecast fields](https://open-meteo.com/en/docs) via WinHTTP in a separate asynchronous request. Offer °F or °C. Cache the last response and attempt time across restarts. Wait an hour between attempts, including after failures. Hide current conditions after two hours and the weekly outlook after 24. Disabling both weather readings stops forecast requests. Keep [air quality](https://open-meteo.com/en/docs/air-quality-api) separate. Include attribution in the tray menu and review [provider terms](https://open-meteo.com/en/pricing) before distribution.
5. **Layout and drawing** — A scheduler assigns the latest snapshots to compatible grid slots. Render with GDI+ to a premultiplied alpha surface and present via [UpdateLayeredWindow](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-updatelayeredwindow). Refresh on each sample and during brief transitions. The tray remains accessible in [click-through mode](https://learn.microsoft.com/en-us/windows/win32/winmsg/window-features#layered-windows).

**Acceptance checks** — Test all four corners at 100%, 150% and 200% scaling, monitor removal, light and dark wallpapers, negative temperatures, 100% readings, long units, shuffled layouts, reconnects, offline weather, sleep and resume, and tray recovery. Verify that clicks reach desktop icons through gaps. Profile a release build for ten minutes with rotation on and off. Initial targets are under 0.5% average total CPU and 30 MiB private working set on the test PC. These targets still need benchmarking.
