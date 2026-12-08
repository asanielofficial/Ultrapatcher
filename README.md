# Ultrapatcher

A plugin that hosts other VST3 plugins inside one instance and lets you wire
them, macro-control them, modulate them and put your own front panel on the
result. Builds as a VST3 and as a standalone application.

## What it does

- **Patcher view:** hosted plugins as nodes, connected with audio and MIDI cords.
  Drag from a port to connect, or drop a node on a cord to splice it in.
- **Rack view:** the same plugins as parallel chains, each with volume, pan,
  mute and solo.
- **Nested nodes:** a rack or a patcher can be a node inside another.
- **Surface knobs:** each knob can drive many parameters, each with its own
  range. Drag a knob's coloured strip onto a parameter in the Parameters list.
- **Modulators:** LFO, random and envelope follower, mapped the same way.
- **Front panel:** your own layout of controls for playing a patch.
- **Presets:** saved with folders. The panel is part of the preset.

## Getting started

1. Press **Scan** to find your VST3 plugins. Extra folders can be added under
   **Settings > General**.
2. Pick a plugin in the list and press **Add**, or drop a `.vst3` on the window.
3. Press **Save** to keep the patch as a preset.

## Front panel

Open **Panel** and press **Edit**.

- **Add control** places a knob, slider, button, switch, dropdown, XY pad,
  meter, value readout, label, box or picture. Dropping a parameter from the
  Parameters list makes a knob already mapped to it.
- The inspector on the right sets source, style, colours, text size and whether
  the number is shown. With nothing selected it sets the panel's size and
  background colour or picture.
- **Arrange** aligns, spaces and resizes a selection. **Snap** and **Grid**
  control the editing grid.
- Right-click for a menu. Shortcuts (Cmd on macOS): Ctrl+Z and Ctrl+Y undo and
  redo, Ctrl+C, X and V copy, cut and paste, Ctrl+D duplicates, Ctrl+A selects
  all, and the arrow keys nudge (with Shift, by one grid step).

Undo covers the panel layout. Undoing a dropped parameter removes the control
but leaves its knob mapping.

Pictures are stored inside the preset, so large ones make larger presets.

## Window and options

- **View** shows or hides the left list and the bottom pane, and sets the zoom
  (75% to 200%). Drag the bar beside a pane to resize it.
- **Settings > Options** sets what is shown when the window opens, whether the
  size is remembered, and the panel grid.
- Right-click menus and call-out pop-ups are not zoomed.

## Themes

**Settings > Themes** switches between the Bevel, Gel and Glass looks in light
or dark. **Custom color...** picks your own accent. **Load theme file...** adds a
JSON theme, for example:

```json
{
  "themes": [
    { "id": "dusk", "name": "Dusk", "base": "bevel", "accent": "#c2517a" }
  ],
  "colours": [
    { "id": "moss", "name": "Moss", "value": "#5f8f5a" }
  ]
}
```

Click **Apply** to use the choice.

Settings, presets and loaded themes are kept in `%APPDATA%\Ultrapatcher` on
Windows, `~/Library/Ultrapatcher` on macOS and `~/.config/Ultrapatcher` on
Linux.

## Building

You need CMake 3.22 or newer and a C++17 compiler. JUCE is a git submodule:

```sh
git clone https://github.com/asanielofficial/Ultrapatcher.git
cd Ultrapatcher
git submodule update --init
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Ultrapatcher_VST3 Ultrapatcher_Standalone
```

The results are in `build/Ultrapatcher_artefacts/Release`. On Linux, install
the packages listed in `.github/workflows/build.yml` first.

GitHub Actions builds Windows, macOS and Linux on every push to `main`. Pushing
a version tag such as `v0.3.0` publishes those builds as a pre-release.

The interface uses [Classic Look](https://github.com/asanielofficial/Classic-Look),
vendored in `external/classic-look`.
