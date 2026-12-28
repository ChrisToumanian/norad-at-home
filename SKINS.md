# Make a NORAD@home skin

Choose **Settings → Widget → Skin** for the desktop and **Settings → Screen Saver → Skin** for the screen saver. Use **Test** to see the screen saver full screen. Map and Readings use their own neutral theme. All eight designs are included with the app. **Default** keeps the original HUD. **Evangelion** is the working example of a JSON skin, with original vector graphics and typography inspired by [sudoStef’s reference compilation](https://www.youtube.com/watch?v=k0oQr7ZVtBQ).

![Sample desktop with two full-width maps and two split instruments](docs/evangelion.png)

## Try a change

1. On macOS, use `~/Library/Application Support/NORAD@home/Skins/`. On Windows, create a folder called `Skins` beside the copy of `norad-at-home.exe` you run. For a local build this is usually `build\Skins`.
2. Copy [Evangelion.json](Skins/Evangelion.json) into it as `MyConsole.json`. Change its `name` to `My Console`. Every name must be unique.
3. Change `layouts` → `Flight grid` from `"track"` to `"stack"`. Remove the `Flight grid` entry under `blocks` to use the standard stacked fields. Or keep the wide map and edit just the `TRACK` dial.
4. Quit NORAD@home, start it again and choose **My Console**. The app remembers the filename. If that file disappears or does not load, it falls back to **Default**.

The ZIP includes [Default.json](Skins/Default.json), [Evangelion.json](Skins/Evangelion.json), [Polar.json](Skins/Polar.json), [Techtronic.json](Skins/Techtronic.json), [Frutiger Aero.json](Skins/Frutiger%20Aero.json), [Amp.json](Skins/Amp.json), [Jet.json](Skins/Jet.json) and [Quasar.json](Skins/Quasar.json). Edit a file in place, keeping its filename and display name, then restart the widget and screen saver. A missing or invalid file falls back to the corresponding built-in design. **Default** keeps the native layout and accepts only the primary color and screen saver overrides. Make a backup before extracting a newer ZIP.

## Quasar

Keep `"style": "quasar"` in [Quasar.json](Skins/Quasar.json) for thin instrument rules, a flat screen saver and compact clock faces. The screen saver uses `#111111` for its background. The desktop widget stays transparent. Set `colors.primary` for teal traces and `colors.guide` for highlighted contacts and peak markers.

- The radar shows headings, with a speed comparison in the large view when available. A blank column means the source supplied no speed.
- Air pollution uses one block per sample. Height represents AQI relative to the highest value in the grid. The orange block marks the peak. The inset locates it relative to your city. **Full size map** keeps the geographic overlay.
- The front edge of a perspective history plot ends at the latest sample. The strip underneath shows the whole interval. The planet diagram uses calculated longitudes and schematic orbit spacing.

When the screen has room, contact lists and extra charts appear beside the main readings. They use data from the visible instruments without polling more sources.

## Jet

[Jet.json](Skins/Jet.json) selects `"style": "jet"` for the widget and screen saver. The native renderer draws white outlines, stepped traces and hatched usage meters. Its compact radio labels take inspiration from [displays by Nathan Matsuda](https://www.instagram.com/nathanmatsuda/). The skin uses Windows fonts and the existing map and flight feeds.

Set `colors.primary` for the outlines and headings, `colors.guide` for the selected contact and `colors.dark` for the backing under small labels. The screen saver clock and UTC colors are separate settings. A crowded map drops secondary details first, keeping the aircraft at their reported positions.

## Amp

Keep `"style": "amp"` for beveled panels, silver keys and the playlist layout. Set `primary` for the LCD and level meters, `guide` for unit labels and `dark` for the recessed displays. The four lamps beside the weather digits use `art.readout`. Their staggered pulses stop when you turn off **Fade between readings**. The screen saver draws the city labels and clocks directly on the background. It uses square LCD segments for `seven-segment`. Set the clock font to an installed typeface to replace them.

The sliders show up to ten recent samples of the displayed percentage, oldest on the left. The strip graphs use the existing history. Now Playing shows recent speaker peaks when the audio meter is available. The player keys and small faders beneath the weather are decorative.

## Frutiger Aero

Copy [Frutiger Aero.json](Skins/Frutiger%20Aero.json) and keep `"style": "aero"` to use the glass panels, rolling hills, bubbles and gel meters. The renderer draws these from vectors. The primary color tints the shell and map, `dark` sets the base of the glass, and `guide` colors the gauges. Adjust the two sparkle shapes in `art.readout` or remove them. The screen saver draws light trails over the selected background. Counters reserve equal space for digits even when the display font is proportional.

## Vector terminal

Copy [Techtronic.json](Skins/Techtronic.json) to use `"style": "terminal"` in a new skin. This enables the wireframe weather landscape, numbered telemetry channels, fine plot grids and transparent map outlines. The widget uses the primary color for its phosphor tint and a faded red accent for selections and warnings. The screen saver background and clocks are independent. The air pollution map uses plotted dots whose size and intensity increase with AQI.

## Screen saver clocks and background

A skin can style the clocks over both the curved wall and **Full size map**. Choose **Polar** in the skin picker to try the following settings with a navy background, mint city clocks and a larger ivory UTC clock. To keep an existing layout, copy just the `screensaver` object into that skin.

```json
{
  "version": 1,
  "name": "Polar",
  "colors": { "primary": "#5BE7D0" },
  "screensaver": {
    "background": "#091629",
    "clock": { "font": "Bahnschrift", "size": 1.25, "color": "#76F7D9" },
    "utc": { "font": "Consolas", "size": 1.35, "color": "#FFE4AC" },
    "labels": { "font": "Segoe UI", "size": 1.2, "color": "#95CDF7" }
  }
}
```

| Property | What it controls |
| --- | --- |
| `background` | Solid `#RRGGBB` backdrop behind the readings, in the reflection area and on other monitors. The desktop widget stays transparent. |
| `clock` | Clock digits. Use an installed Windows font family or `"seven-segment"` for the built-in LED strokes. |
| `utc` | Overrides for the center clock. Omit this object to apply the clock options to every time. |
| `labels` | The city names and UTC caption above the digits. Choose an installed font family. |

Each text object accepts an optional `font`, `size` and `color`. Size multiplies the normal size for that part of the clock row, from 0.5 to 2. A value of 1.25 is 25% larger, subject to the available space. Even proportional fonts keep fixed digit slots. Use `#RRGGBB` colors and allow enough contrast with the background. Brightness and glow affect the readings. The solid background keeps its specified color.

Missing fonts fall back to seven-segment digits and Bahnschrift labels. Skins without these settings keep the red clocks on black. The clock row is independent of the desktop time bar and the World clocks reading.

## Full size map

Set the top-level property `"mapStyle": "tactical"` to use the Evangelion sector reticle, angled corner marks and inset telemetry. The map uses the skin’s palette and body and digits fonts. Set it to `"default"` for the plain map. These styles apply on the desktop and in the screen saver.

## A small working example

Save this as `Skins\Vector.json`. The flight grid uses a wide map. Only the track field gets a custom compass, with the arrow driven by the heading value. Earthquakes can alternate between an overlay and a side column when a shuffle changes orientation.

```json
{
  "version": 1,
  "name": "Vector",
  "colors": { "primary": "#ff8430", "guide": "#82ffd4" },
  "layouts": {
    "*": "stack",
    "Flight grid": "track",
    "Earthquakes": ["vector", "levels"]
  },
  "blocks": {
    "Flight grid": {
      "cells": {
        "TRACK": {
          "caption": { "x": 28, "y": 6, "width": 44, "size": 10, "font": "digits", "ink": "guide", "align": 2 },
          "value": { "x": 25, "y": 21, "width": 40, "size": 18, "font": "body", "ink": "paper", "align": 2 },
          "suffix": { "x": 66, "y": 19, "width": 7, "size": 13, "font": "body", "ink": "primary" },
          "bearing": { "x": 12, "y": 16, "radius": 10 },
          "art": [
            { "shape": "line", "points": [26,12,73,12], "ink": "guide", "motion": "pulse" }
          ]
        }
      }
    }
  }
}
```

## Layout and data

The native app fetches readings, formats values and units, handles localization and alerts, projects maps and schedules shuffles. A skin chooses how to compose that data. The same file drives the [desktop and screensaver](docs/evangelion-screensaver.png). Use the English names in [names and channels](src/hud.hpp) as keys, even on a translated desktop.

In `layouts`, set `*` for the fallback and override individual readings by name. A single style works in both orientations. A two-item array selects the first style for the standard orientation and the second for the flipped orientation.

| Style | What it draws |
| --- | --- |
| `stack` | A bank of up to four measurements using the shared text fields and side art |
| `track` | A wide map with cut-corner labels over its edges |
| `vector` | A wide map with fine brackets and directional marks |
| `orbit` | A linked sequence of coordinates with serif figures |
| `levels` | Miniature histories, percentage gauges or calibration marks |
| `plate` | Angled tabs with a highlighted first measurement |
| `forecast` | High, low and precipitation indicators for weather |

A normal panel uses 188 × 165 logical units. A separate side bank uses 91 × 41 per row. The 13-unit gap fits both tracks into a 292-unit span. Bars use 292 × 46. Neighboring columns share their outer margins. Eligible plots without a bank can expand across both tracks. Traffic and regional maps can overlay up to four short fields, each designed on a 74 × 32 canvas. The engine reserves space for city names and keeps the central range ring clear. Long reports, APRS comments, flight restrictions and unrelated sensor readings keep a separate column. Independent sensors can trade places. Data belonging to one contact stays together.

### Design individual blocks

- Under `blocks`, give a reading its own optional `art` layer and `cells`. Use English field keys such as `ALTITUDE`, `GND SPEED`, `VERT SPEED` or `TRACK`. For an independent sensor beside a block, use the sensor's English name, such as `Download`. Omitted fields use that reading's layout. Missing measurements consume no row.
- Each authored cell supplies `caption`, `value` and `suffix` for the label, measurement and unit. Set `x`, vertical center `y`, `width`, font `size` (7–112), `font` and `ink`. Alignment is 0 for left, 1 for center and 2 for right. Coordinates start at the top left. The renderer adapts horizontal anchors to the available space and clips the cell. Optional `bearing` draws a compass for numeric degrees, with a radius of 3–20.
- The root `fields` object sets common `title`, `number`, `unit`, `caption`, `value` and `suffix` positions. Root `fonts` maps `title`, `body`, `display`, `digits` and `serif` to installed Windows families. The app uses a fallback for missing fonts and East Asian characters.
- Root `colors` uses `#RRGGBB` for `primary`, `paper`, `guide`, `signal` and `dark`. Selecting a skin loads its primary color into the color picker and applies it to the readings. **Choose color** overrides it across restarts. **Reset** or selecting the skin again restores its primary. Alerts retain their warning colors.

### Draw vectors and motion

The root `art` object accepts arrays for `panel`, `side`, `bar`, `readout` and `plot`. The last layer sits on the traffic scope and uses 172 × 95 units. A block's own art draws above the shared panel marks. Cell art uses the local cell coordinates.

| Property | Accepted values |
| --- | --- |
| `shape` and `points` | `line` and `polygon` use alternating x and y coordinates. `rect` and `ellipse` take x, y, width and height. |
| `ink`, `opacity`, `stroke` | Palette role, opacity 0–1 and stroke width 0–10. Zero fills a closed shape. Lines need a positive width. |
| `motion` | `still`, `pulse`, `blink` or `sweep`. A blink hides the mark for one second each cycle. A sweep moves a small mark across its layer. |
| `alternate` | Set to `true` on a sweep to keep every other eligible sweep across the layout. Other animations stay visible. |
| `period`, `offset` | Whole seconds. Period 2–180, offset 0–180. Default periods are 30 seconds for sweeps and 6 for pulses and blinks. |

The live HUD and screensaver stagger animated accents across readings. Sweeps and rotating marks vary their pace slightly around the specified period. **Fade between readings** also controls this motion. Drawing the accents leaves data collection and network requests on their usual schedules.

## Loading limits

Use UTF-8 JSON with `version` 1 and a unique display name up to 32 characters. The app inspects up to 128 JSON filenames on startup and accepts up to 32 external skins. Each file is limited to 64 KiB and 12 levels of nesting. Each block accepts up to 32 custom field entries. Each art array accepts up to 64 shapes with 48 vertices per shape. The loader skips invalid files, duplicate names and reparse points. Skins contain data only. Native code supplies the available layouts and plotting methods. The loader has no script, external image, arbitrary SVG or network support.

For implementation details see the [loader](src/skins.inc), [grid](src/layout.cpp), [skin painter](src/evangelion-paint.inc) and [tests](tests/test.cpp).
