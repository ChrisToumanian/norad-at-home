# NORAD@home skins

Choose from eight built-in designs in **Settings → Widget → Skin** and **Settings → Screen Saver → Skin**. Each view remembers its own choice.

[**Default**](Default.json) keeps the original desktop layout. All eight files let you set the primary color and [style the full-screen clocks and background](../SKINS.md#screen-saver-clocks-and-background). Select a skin to apply its primary color. **Choose color** saves an override and **Reset** restores the skin color.

[**Evangelion**](Evangelion.json) is the editable example inspired by *Neon Genesis Evangelion*. The preview uses simulated readings in the normal desktop widget.

![Evangelion desktop widget](../docs/skins.gif)

[**Polar**](Polar.json) pairs mint readings with a navy screen saver and a larger ivory UTC clock.

[**Techtronic**](Techtronic.json) uses transparent vector plots, green phosphor lettering and faded red LEDs inspired by vintage graphics terminals.

[**Frutiger Aero**](Frutiger%20Aero.json) brings sky blue glass, rolling hills, rounded counters and lime meters to the widget and screen saver.

[**Amp**](Amp.json) uses a classic Winamp-inspired equalizer, green LCD counters, silver keys and a playlist for the forecast.

![Sample usage meter, forecast and music in Amp](../docs/amp.png)

[**Quasar**](Quasar.json) pairs teal radar sweeps, thin analog dials and an isometric air-quality grid with a dark grey screen saver.

![Quasar with simulated Tokyo readings](../docs/quasar.png)

[**Jet**](Jet.json) uses white outlined readouts, blue cartography and turquoise highlights. Short brackets connect callsigns with available flight data.

![Jet with simulated traffic](../docs/jet.png)

[Preview Evangelion, Polar, Techtronic, Frutiger Aero, Amp and Jet on ZIPFX](https://www.zipfx.net/norad-at-home.html#skins).

In the ZIP, edit the matching file in the Skins folder beside the app. Restart both to reload changes. Remove the file to restore the built-in design.

## Start a new skin

1. Save [Evangelion.json](Evangelion.json) under a new filename in a `Skins` folder next to your executable.
2. Change the `name` inside the file. The name must be unique.
3. Edit a block, quit the app and launch it again. Choose the new name in **Settings → Widget → Skin**.

Try moving the flight grid's `TRACK` compass or changing the Moon's rise and set markers. [The authoring guide](../SKINS.md) covers layouts, fields, artwork, animation and file limits.
