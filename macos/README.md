# NORAD@home for macOS

[Download 1.30.0](https://github.com/ChrisToumanian/norad-at-home/releases/download/mac-v1.30.0/norad-at-home-mac.zip) · [SHA-256 file](https://github.com/ChrisToumanian/norad-at-home/releases/download/mac-v1.30.0/norad-at-home-mac.zip.sha256) · [Release notes](RELEASE-NOTES.md)

The universal app supports Apple silicon and Intel Macs running macOS 13 or later. The standard download is ad hoc signed. It has no Apple Developer ID or notarization, so [Gatekeeper](https://support.apple.com/en-us/102445) may block the downloaded copy. You can also [build it locally](#build-and-test).

## Install or upgrade

1. Download the ZIP and its checksum file into the same folder. To verify the archive before expanding it, run the following in Terminal from that folder.

   ```sh
   shasum -a 256 -c norad-at-home-mac.zip.sha256
   ```

   Look for `norad-at-home-mac.zip: OK`. If verification fails, discard the download.
2. Quit any previous copy from the **N@** menu, expand the ZIP and move **NORAD@home.app** to Applications. Your saved settings and custom skins are separate from the app.
3. Open the app. Use **N@ → Settings → General** to choose a location, language, temperature units, UTC display or login launch. **Check for updates** checks GitHub for Mac releases and offers to open the release page for a newer version. Replace the app manually to upgrade.

## Explore the map

The first launch opens a 25-mile view of Tokyo. Click the city name in **Settings → General** to save a different home. Searching and panning leave the saved location intact.

| Control | Action |
| --- | --- |
| Drag, scroll or pinch | Move the map or change the zoom. Scroll inside the report pane to read more. |
| ⌘F, arrows, Return | Search local places and enabled reports, move through matches and select a result. An online lookup may add results after a short pause. |
| Click a marker | Pin its details. Click a source link to open it in your browser. |
| Esc | Dismiss search results, then clear the pin and layer focus. |
| ⌘0 or the home button | Return to the saved location. |
| Sidebar | Expand a group, toggle a reading or click its name to focus a layer. Option-click a group to toggle its readings together. Hover over a reading for its source and available refresh estimate. |
| Time range and Density | Filter dated reports from 5 minutes to 72 hours and adjust the number of plotted items. Providers may retain reports for less time. |

Use **Readings** for a dashboard that fits the window. Click a reading name in the sidebar to bring it into view. Use **Settings → Readings** to find, enable or lock instruments and **Traffic** to filter aircraft, ships, satellites and launches.

## Widget and screen saver

Close the map window or click the grid button to switch to a transparent, click-through widget. Hover over a linked reading to reveal its source button. **N@ → Map window** brings the window back. Use the same menu to hold or shuffle the layout, hide the widget, start the screen saver or quit.

The screen saver is a full-screen view inside the app. Move the pointer or press a key to leave. The **Widget** and **Screen Saver** tabs each remember their own display and appearance. Choose from [eight skins](../Skins/README.md), including Quasar. Add [custom JSON skins](../SKINS.md) in `~/Library/Application Support/NORAD@home/Skins/` and relaunch the app.

## Data and permissions

- The [reading directory](../READINGS.md) and [map guide](../MAP-DETAILS.md) describe providers, coverage and expiry. Active feeds can send the selected area or search terms to providers. Google News RSS is for personal, non-commercial reading. Disable it under **News** to stop those requests.
- Local readings include processor and memory usage, free space, disk activity, network traffic, top processes and battery data. GPU load appears when the driver exposes it. Latency uses a ping to `1.1.1.1`. Public IP lookup is controlled by **Show public IP**.
- Now Playing uses playback announcements from Music and Spotify. On macOS 14.2 and later, enable the audio spectrum individually and confirm the prompt to sample system output. Audio stays in memory for the measurement. Disable the reading to stop sampling. Bulk presets cannot grant permission.
- Optional local inputs live in `~/Library/Application Support/NORAD@home/HUD-sources/`. The [instrument guide](../INSTRUMENTS.md) describes the power, health, local AI and UPS CSV formats. For fan speeds and temperatures, supply `cooling.csv` with one row per sensor, such as `2026-12-20T12:00:00Z,CPU,49,C` or `2026-12-20T12:00:00Z,Fan,1850,RPM`. Use a current UTC timestamp. Samples expire after five minutes.
- The app stores preferences in `~/Library/Application Support/NORAD@home/norad-at-home.json`. Cached feed data sits alongside the settings file.

## Build and test

Use a Mac with current Apple Command Line Tools or Xcode and the macOS 15 SDK or newer. From the project root, run

```sh
bash macos/build.sh --test
open "build/NORAD@home.app"
```

The script builds both architectures, verifies the app signature and writes the universal ZIP, checksum and offline renders under `build/`. To exercise the AppKit windows in a logged-in desktop session, run `build/NORAD@home.app/Contents/MacOS/NORAD --smoke` after the test build. This uses temporary preferences. The separate `--check-weather` test contacts the Tokyo forecast provider.

[Mac CI](../.github/workflows/mac.yml) builds on Apple silicon and tests the same packaged app on Intel. The automated checks exercise the renderer, settings, map search, Readings, menu, widget and full-screen transitions. Physical sensors, audio permission prompts and login launch require a real-world check on your Mac.
