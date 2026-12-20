# NORAD@home on macOS

The universal app runs on Apple silicon and Intel Macs with macOS 13 or later.

## Install

1. [Download for Mac](https://www.zipfx.net/downloads/norad-at-home-mac.zip) from ZIPFX or choose the Mac package from [GitHub Releases](https://github.com/ChrisToumanian/norad-at-home/releases/latest).
2. Open the download and move **NORAD@home.app** to Applications. To upgrade, quit the previous app from **N@** before replacing it.
3. Open the app and look for **N@** in the menu bar. The widget starts near the upper-left corner. It allows clicks to pass through to the desktop. Click **N@ → Settings…** to open the settings window. The menu also lets you start the screen saver, show or hide the widget, hold or shuffle the layout, and quit.

The Mac app uses an ad hoc signature. This release has no Apple Developer ID signature or Apple notarization. macOS may decline to open the download. You can build a copy from source below. See [Apple’s guidance on downloaded apps](https://support.apple.com/en-us/102445) before deciding whether to open a downloaded build.

The SHA-256 for the [v1.25.0 Mac download](https://github.com/ChrisToumanian/norad-at-home/releases/tag/v1.25.0) is `c75069c652afc3c39ba062c06aca5deb18a6bf595847f34925e2e9add34e8e08`.

## Settings

Open **N@ → Settings…**. Changes apply immediately and survive a restart.

- **General** has **Full size map** and the number of highlights per reading (1–64). Click the city name to change Tokyo. The clock follows the computer’s time zone unless you enable UTC. You can also set the shuffle speed, temperature units and startup behavior. macOS may ask for approval to run at login.
- **Appearance** controls the skin, primary color, brightness, display, corner and widget grid. Switching skins loads the new primary color. Reset restores it after a custom choice.
- **Readings** puts every category in one searchable list. An operating mode selects a starting set. Click a reading’s name to enable it. Click again to lock or unlock it. Use its switch to turn it off. Auto restores the original selection. Unavailable sensors are dimmed.
- **Traffic** contains filters for aircraft, vessels, satellites and launches. The trackers share the city in General.

In **Readings**, enable **Environment → Parks** for nearby park names and simplified boundaries. Under **Traffic**, **Marine traffic** combines local vessels and cruise ships. **Trains**, **Highway traffic** and **Marine traffic** add the corresponding routes to the map. The outlines and routes are bundled with the app. Live traffic coverage varies by region. See [map coverage and sources](../MAP-DETAILS.md#transport-coverage).

With **Full size map** on, the widget and screen saver each give the area below the top strips to one map. The map follows enabled readings. Give the first feeds time to arrive. Turn the switch off to return to individual panels.

Choose **N@ → Start screen saver** to try full screen. Move the pointer or press a key to return. This in-app view cannot lock your Mac or replace the system screen saver.

The widget starts live requests for enabled readings, including alerts and upcoming views. The network adapter reading can query a public IP service. Turn off **Settings → General → Show public IP** before sharing your desktop if you want to keep that address private. See the [reading directory](../READINGS.md) for sources.

## Mac coverage

The two builds share the C++ map projections, astronomical calculations, skin files, feed parsers, screen saver effects and layout engine. macOS uses AppKit with Core Graphics and Core Text. Installed fonts, text metrics and some menu labels differ. The settings window uses native Mac controls.

The Mac samples CPU, estimated memory usage, local volumes, transfer rates, process activity, idle time, battery, output volume and system information where available. Some audio devices have no software volume control. Process statistics are limited to information macOS makes available.

The Mac build currently skips GPU utilization, native temperature and fan sensors, disk throughput, ping, the audio spectrum, Now Playing and direct smart plug polling. Power and energy readings, GPU memory, drive health and local AI statistics can use the [optional CSV feeds](../INSTRUMENTS.md). The app does not request administrator access for sensors.

Settings and caches live in `~/Library/Application Support/NORAD@home/`. Put edited skin JSON in its `Skins` subfolder and optional data files in `HUD-sources`. Relaunch to load skin changes. Editing files inside the app bundle invalidates its signature.

## Build and verify

Install the [Apple Command Line Tools](https://developer.apple.com/documentation/xcode/installing-the-command-line-tools) if needed with `xcode-select --install`. A recent Xcode toolchain with the macOS SDK works too. No third-party package manager is needed.

```sh
git clone https://github.com/ChrisToumanian/norad-at-home.git
cd norad-at-home
bash macos/build.sh --test
open build/NORAD@home.app
```

The build verifies the architectures and local code signature, writes a ZIP and checksum into `build/`, and renders transparent and desktop previews in `build/previews/`. The aircraft and graph history in the previews are fixtures. Production uses the configured providers.

The CI window test opens Settings from the menu bar, captures its tabs, switches on the full size map, enters the screen saver, returns to the widget and switches back. It uses temporary preferences and skips network requests. Run it manually with `build/NORAD@home.app/Contents/MacOS/NORAD --smoke` after quitting the app. The optional `--check-weather` argument requests one forecast for Tokyo.

## Where to contribute

| File | Responsibility |
| --- | --- |
| [main.mm](main.mm) | Menu, click-through window, screen selection and full-screen input |
| [settings.mm](settings.mm) | Native Settings window, tabs and reading switches |
| [engine.hpp](engine.hpp) | Background scheduling, sample collection and frame delivery |
| [metrics.mm](metrics.mm) | Native host and process statistics |
| [platform.mm](platform.mm) | Time zones, preferences, bundled resources, HTTPS and sound |
| [quartz.hpp](quartz.hpp) and [text.mm](text.mm) | Core Graphics drawing and Core Text labels for the shared painters |
| [preview.mm](preview.mm) | Repeatable rendering and data checks |
| [Shared sources](../src) | Reading definitions, layout, map, animation, screensaver and skin parsing |

Keep layout and feed changes in the shared sources when possible. Use the platform files for operating system calls. Run `./build.ps1 -Test` on Windows and `bash macos/build.sh --test` on macOS before merging changes to shared code.
