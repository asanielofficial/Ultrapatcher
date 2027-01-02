# Ultrapatcher

A plugin that hosts other VST3 plugins inside one instance and lets you wire
them, macro-control them, modulate them and put your own front panel on the
result. Builds as a VST3 and as a standalone application.

## What it does

- **Patcher view:** hosted plugins as nodes, connected with audio and MIDI cords.
  The canvas has no limit to the right or downwards: it grows past your furthest node, scrolls
  with the wheel (Shift+wheel sideways) and remembers where you were looking in the preset.
  **Ctrl+T** (or **View > Tidy patcher nodes**) lays the selected nodes, or all of them, out left
  to right in signal order, and can be undone. **View > Clean wires in the patcher** draws every
  cord in neat right-angle lanes. **Ctrl+D** duplicates the selected nodes, and holding **Ctrl** (or Alt) while dragging a node
  drags out a copy. A copy is wired in series straight after its original, so a serial chain stays
  serial. The same works on rack devices and panel controls, and a macro's menu can copy it into
  the next empty macro.
  Drag from a port to connect, or drop a node on a cord to splice it in.
- **Rack view:** the same plugins as parallel chains, each with volume, pan,
  mute and solo, all summing into a master.
  The Patcher and Rack buttons switch without losing anything: converting a patch to a rack turns
  each serial run of plugins into a chain (parallel runs become separate chains); parts that cannot
  be arranged that way go bypassed into an *Unplaced* chain after a warning.
- **Plugin formats and kinds:** VST3, CLAP, LV2, Audio Units and LADSPA; instruments,
  MIDI effects, sidechains and multi-out plugins. See below.
- **Mixer and keyboard:** built in, see below.
- **Nested nodes:** a rack or a patcher can be a node inside another.
- **Macros:** eight controls along the bottom, each driving many parameters, each with its own
  range. Drag a macro's frame or name onto a parameter in the Parameters list. A macro is a knob
  unless you change it: its **Look...** (right-click menu) picks a switch, vertical slider, button
  or dropdown, with its style, colours, ticks, glow, rounded corners and line weight. The same
  settings are in the Panel inspector (**Macro looks...**) with nothing selected.
- **Modulators:** LFO, random and envelope follower, mapped the same way.
- **Front panel:** your own layout of controls and visualizers for playing a
  patch, with controls that can change each other.
- **Presets:** saved with folders. The panel is part of the preset.

## Getting started

1. Press **Scan** to find your VST3 plugins. Extra folders can be added under
   **Settings > General**.
2. Pick a plugin in the list and press **Add**, or drop a `.vst3` on the window.
3. Press **Save** to keep the patch as a preset.

## Mixer and keyboard

**New node** (or right-click empty space) adds these.

- **Mixer** in the Patcher: eight stereo inputs, each with volume, pan, mute and
  solo, and a master level. It shows the inputs in use plus a spare. If several
  cords already feed the Output, a new mixer takes them over. Double-click it
  for the faders.
- **Mixer** in the Rack: a one-channel volume, pan and mute that sits anywhere
  in the selected chain.
- **Mixer** button at the top of the Rack: every chain's fader side by side,
  with the master.
- **Keyboard**, in the Patcher or in a Rack chain: double-click it to play.
  Notes join the MIDI passing through it. In the Patcher it is cabled to
  whatever the incoming MIDI reaches. In a chain it feeds the devices after it.
- **Hold** (on the keyboard window and on the panel control): pressed keys stay
  down, and pressing a held key again releases it. Turning Hold off, or pressing
  **Release all**, lets go of every held note. A keyboard node remembers its
  Hold setting in the preset.
- The **Keyboard** panel control follows the first keyboard node by default, so
  it plays the same keys and shares its Hold setting. In the inspector, **Plays
  through** picks a particular keyboard or lets it play on its own into the
  patch's MIDI input.

All mixer settings can be mapped to knobs like any parameter.

## Built-in modules and ready-made effects

Add these from *Add module* or the library (no plugin needed). Each has a window with its controls, a *Presets* button, and a search for parameters.

| Group | Modules |
| --- | --- |
| Mixing | Gain, Pan, Channel, Width, Crossfade, Select, DC block |
| Filters and dynamics | Filter, Compressor, Sidechain compressor, Limiter, Gate, Saturator, Envelope filter, Vocoder |
| Time and generators | Delay, Oscillator, Noise, Bitcrusher, Sampler, Ring modulator, Step gate, Granular, Convolution reverb |
| Meters and analysis | Visualizer |
| MIDI and control | Transpose, Channel map, Key range, Velocity, Arpeggiator, Chord, Scale lock, Randomiser |

Ready-made effects are modules built from modules, so you can open one and change how it works: Chorus, Flanger, Phaser, Tremolo, Auto pan, EQ, Reverb, Lo-fi, Telephone, Tape echo and Ping-pong echo. Each has macros for its main controls.

**Convolution reverb** makes a room of its own (size and damping) until you press *Load impulse...* and pick a sound file, such as a recording of a real space. The file travels inside the patch, up to 16 MB.

**Vocoder**: the main input is the carrier (a synth, say) and the second input port is the voice (the modulator). Wire the voice to that second input.

## Mapping a parameter, quickly

Every device card and patch node has a searchable parameter list. For any bar:

1. Drag the grip on the left to put the control on the front panel.
2. Drop a macro or modulator on the bar to map it. A coloured dot shows each mapped source.
3. Right-click for *Map to macro*, *Map to modulator*, *Edit ranges...*, *Clear mappings*, *Put on the front panel* and *MIDI learn...*.

## Ticks and icons

Press the button under a macro (or right-click its frame):

- **Ticks...** gives the knob a set number of positions, with marks around it.
  Its targets snap to them, from the mouse, automation and modulation alike.
  Positions can be named; **Note values** names them 1/1 to 1/32 (these are
  labels, and do not sync anything to tempo).
- **Icon...** puts an icon by the knob's name.

The icon browser has a built-in set, and **Import SVG/PNG...** adds your own.
Choose its colour, size, and whether it sits left of, above, or instead of the
text. Presets carry their own copy of imported icons.

## Front panel

Open **Panel** and press **Edit**.

- **Add control** places a knob, slider, button, switch, dropdown, XY pad,
  meter, value readout, visualizer, keyboard, plugin GUI, label, box or picture. Dropping a parameter from the
  Parameters list makes a knob already mapped to it.
- The inspector on the right sets source, style, colours, text size and whether
  the number is shown. With nothing selected it sets the panel's size and
  background colour or picture.
- Knobs and sliders can have **Ticks** of their own, or follow their macro's. Each control can have an **Icon**, and **Show the text** hides its
  label. With nothing selected, **Hide every control's text** hides them all.
- A **Visualizer** shows a spectrum, spectrogram, waveform or stereo field of
  the plugin's output or dry input, with speed, smoothing and level range.
- A **Level meter** shows how loud the plugin's output or dry input is. Its Mode
  is peak, RMS, or loudness in LUFS (momentary, short-term or integrated, measured
  to ITU-R BS.1770 with its gates). Its Style is bars, LEDs, an analog needle or a
  number; bars run vertically or horizontally to suit the shape you give it.
  Peak mode has a hold line and a clip mark. On the panel, click the mode name to
  step through the modes, and click the meter to clear holds (or restart the
  integrated reading).
- A **Plugin GUI** shows a hosted plugin's own window inside the panel. Pick the plugin in
  the inspector; resize the box and the window scales to fit, centred, and is clipped if the
  plugin will not scale. The box learns the plugin window's shape when you pick it (or the
  first time it opens) and keeps that shape while you resize, so there are no empty margins.
  While you edit it is a placeholder. A plugin has one window, so
  opening it from the Patcher or Rack takes it off the panel until that window is closed.
- Every control resizes freely and its drawing scales to fit: knobs, switches,
  thumbs, text and dropdowns all grow or shrink with the box. A selected control has eight
  handles (corners and edge midpoints); hold Shift to keep its proportions. Text size,
  when set, overrides the automatic size.
- Most controls have many **Styles** (knobs, sliders, buttons, switches, dropdowns, meters,
  readouts, XY pads, keyboards, boxes and labels). New styles are added after the older
  ones, so existing presets look the same. Where they apply, the inspector also offers
  **Ticks**, **Glow**, **Rounded** and **Line weight**.
  A button's **Momentary** option makes it on only while held. A switch fills its box (centred, or
  with its caption beside or underneath it), and labels shrink to fit their width.
- A **Keyboard** can span one to seven octaves from the key you choose.
- **Arrange** aligns, spaces and resizes a selection. **Snap** and **Grid**
  control the editing grid.
- Right-click for a menu. Shortcuts (Cmd on macOS): Ctrl+Z and Ctrl+Y undo and
  redo, Ctrl+C, X and V copy, cut and paste, Ctrl+D duplicates, Ctrl+A selects
  all, and the arrow keys nudge (with Shift, by one grid step).

### Links between controls

A link says: while this control is at this option (or in this range), that
control has this visibility, type or style, colour, text colour, text, or drives
this knob. Open **Links** in the inspector.

For example, to switch a visualizer from a dropdown: select the dropdown, press
**Links**, then **Add link** (it picks the visualizer and its Type), then **One
for every option**. A control that drives a link and has no source takes a free
knob to hold its value. Links work when you leave **Edit**. If several apply to
the same setting, the lowest in the list wins.

Undo covers the panel layout. Undoing a dropped parameter removes the control
but leaves its knob mapping.

Pictures are stored inside the preset, so large ones make larger presets.

### Modulator controls

Add a **Modulator** from the panel's control list and pick one of the eight modulators in the inspector. Styles: **Waveform** (the shape with a marker that moves through the cycle), **Trace** (a scrolling history of the output), **Bar**, **Dial** and **Card**. The card shows the waveform and the modulator's own settings (type, shape, rate or sync division, phase, attack and release) and lists what it drives. Any modulator control can be dragged onto a parameter to assign it. Colours, theme, glow, rounded corners and thickness work as on other controls.

Knobs, sliders, switches, buttons and dropdowns can also be bound to a single modulator setting: in the inspector, open **Modulator N setting** in the Source list (type, shape, rate, sync, division, phase, attack, release). Depth and offset are set per assignment, as before.

### What is new in 0.29

- **Ctrl while mapping covers the whole range.** Hold Ctrl (Cmd on a Mac) when you drop a parameter on a macro or modulator, or when you pick it in a Map menu, and the mapping runs from 0 to 100 percent. Without Ctrl, modulators still swing a quarter either side of where the parameter is now.
- **Keybinds tab in Settings.** Every shortcut is listed (undo, redo, select all, delete, duplicate, group, tidy, copy, paste, zoom and more). Click a key, press the new one; Escape cancels. If the key is already taken you are asked before it moves. *Reset* restores one row, *Reset all* restores everything. Arrow-key nudging, Escape and Enter are fixed.
- **Feedback loops.** Drag a cord that would close a loop and a pop-up asks you to confirm. The loop adds one block of delay, and the signal inside it is cleaned of bad values and limited to plus or minus 4. Loop cords are drawn dashed. Only audio cords can loop; MIDI loops are still refused.
- **Duplicate keeps mappings.** Ctrl+D copies a node together with the macro and modulator mappings that move its parameters (same range and curve). Ctrl+Shift+D copies it without them. Dragging a copy out keeps the mappings unless Shift is held. Mappings that reach into a grouped module are not copied.

### What is new in 0.28.1

- **One history step per gesture.** Moving a node in the patcher or a control on the panel now records a single undo step when you let go of the mouse button, however long you pause while dragging. (The undo button's status check used to settle the history mid-drag.)
- **The mouse wheel edits a knob without scrolling the list.** Over a knob or slider on a macro or modulator card, the wheel changes the value only; the strip stays where it is. The same goes for the parameter bars on rack devices and patch nodes.
- **Settings, General tab.** The window is larger and the layout has room for every row; the preset folder row and the last options were being cut off.

### What is new in 0.28

- **Visualizer module.** Drop it anywhere in a chain: the sound passes through unchanged and the module shows it as a spectrum, spectrogram, waveform or stereo field (style, speed, smoothing and range in its window). Wire a second signal into its second input to compare the two (drawn in another colour; the spectrogram shows the main signal only). It also draws live inside its rack card and patch node, and a front-panel visualizer can pick it as its source (*Audio: Module: ...* in the inspector). It records only while something is looking at it, so a hidden visualizer costs almost nothing.
- **Saturator oversampling.** Off, 2x or 4x, to cut the harsh aliasing that hard clipping and folding make. It adds a few samples of delay, shown in the latency display.
- **Preset browser polish.** Clearer star outlines.

Not built: oversampling on the other modules, freeze nodes, offline (faster than real time) bounce, and a separate spectrum analyser module (the Visualizer covers the basics).

### What is new in 0.27

- **Convolution reverb module.** A generated room (size, damping, mix, wet level) or your own impulse response file.
- **Four more ready-made effects:** Lo-fi, Telephone, Tape echo and Ping-pong echo.
- **A guide in this file:** *Built-in modules and ready-made effects* and *Mapping a parameter, quickly*.

The envelope follower already exists as a modulator type (*Envelope* and *Follower*), so it is not a separate module.

Not built: spectrum analyser, per-module oversampling, freeze nodes, and offline (faster than real time) bounce. Loading an impulse cannot be undone from the module (make a new module for the built-in room).

### What is new in 0.26

- **MIDI learn from card bars.** Right-click a parameter bar and choose *MIDI learn...*. The bar gets a macro (a new one named after the parameter, or the one already mapped) and the MIDI editor opens, waiting for a controller.
- **A/B snapshots.** The history menu can save the whole patch as snapshot A or B and recall either one, to compare two versions.
- **Preset search, tags and favourites.** In the preset browser, click the star to favourite a preset (favourites sort first, and typing `fav` lists them). Right-click for *Edit tags...*; tags show under the name and are searched. They are kept in `preset-tags.json` in the preset folder; renaming a preset outside the app loses its tags.
- **Two more modules.** *Vocoder* (main input is the carrier, the side input the voice, 4 to 16 bands) and *Granular* (grain size, density, pitch, scatter, mix).
- **Latency display.** With *Show CPU load and delay* on, nodes that delay the sound show how long, and the patch shows the total latency.
- **Record the output.** *Record the output to a WAV file...* in the preset menu writes a 24-bit WAV of what the plugin plays, in real time, until you stop it.

Not built: envelope follower to modulation, convolution reverb, spectrum analyser, per-module oversampling, freeze nodes, and offline (faster than real time) bounce.

### What is new in 0.25

- **Card parameter bars match the Parameters list.** Each bar has a grip on the left: drag it onto the front panel to add a control for that parameter. Drop a macro or modulator on a bar to map it, and a coloured dot shows each source that moves it. Right-click a bar for *Map to macro*, *Map to modulator*, *Edit ranges...*, *Clear mappings* and *Put on the front panel*.
- **Two new modules.** *Ring modulator* (sine, square or triangle, with mix) and *Step gate* (a 16-step volume pattern, set as bits, with rate, step count, smoothing and depth).
- **Window sizes are saved.** Node window sizes are stored in the patch and come back after the app restarts.

Not built in this update: MIDI learn from card bars (map to a macro, then learn the macro), envelope follower to modulation, vocoder, granular, convolution reverb, spectrum analyser, A/B snapshots, patch search and tags, per-module oversampling, latency display, freeze and offline bounce.

### What is new in 0.24

- **Parameters on every card.** Each rack device and each patch node carries a slim, scrollable parameter list with a search box. Drag a bar to change a value, double-click for the default. The card stays short: the list shows three rows and scrolls. Turn it off in *Settings*.
- **Sampler files travel with the patch.** The sound is stored inside the module (files up to 16 MB), so saved patches, presets and bundles play on another computer without the file.
- **Better window resizing.** Every node window can be stretched, even ones with a fixed-size plugin editor: the editor stays at the top and the extra room goes to the parameter list. Each node's window size is remembered while the app is open. The main window can be made larger (up to 4000 pixels wide) and the standalone app has a maximize button.
- **Dividers.** The dividers between the plugin list, the patch or rack, and the bottom pane were already draggable; the maximum window size no longer limits them.

Not built: cards do not offer macro mapping from their parameter bars (use the Parameters tab or the node window for that), and window sizes are not kept after the app is closed.

### What is new in 0.23.3

- **Speed macros in the built-in effects.** Chorus, Flanger, Phaser, Tremolo and Auto pan now have a *Rate* macro that sets the LFO speed.
- **Hover and active tints.** Buttons and switches have *Hover tint* and *Active tint* in the look details: a colour wash while the pointer is over them, and while they are on or pressed. Right-click the name to reset.
- **Module layouts.** In a module window, *Presets > Layout* chooses wrapped, one row or one column. It is saved with the module.
- **Ungroup in rack mode.** Right-click a nested device in the rack and choose *Ungroup this device*; its devices go back into the chain in order.

This finishes the checklist. Not built: sampler files are not bundled into presets.

### What is new in 0.23.2

- **Sampler module.** Load a WAV, AIFF, FLAC or OGG file (button in the module window) and play it from MIDI notes, pitched across the keyboard from a root note, with eight voices, loop, level and release. The file is remembered by its path in the patch, so keep it where it is.
- **Envelope filter module.** A low-pass or band-pass filter whose cutoff opens as the sound gets louder (auto-wah), with closed and open frequencies, sensitivity, attack, release and resonance.

Still not done: hover and active looks per state, ungrouping in rack mode, module GUI layouts, and macro control of the LFO speed inside the built-in effects. Sampler files are not bundled into presets yet.

### What is new in 0.23.1

- **Sidechain compressor module.** Turns the sound down when its side input (the key) is loud, for ducking. The first input is the sound and the side input is the key.
- **Reset a single setting.** In the control look details, right-click the name of a setting (radius, colours, opacity, rotation, number format, range, curve and so on) to put just that one back to its default.

Still not done: hover and active looks per state, envelope follower, sampler, ungrouping in rack mode, module GUI layouts, and macro control of the LFO speed inside the built-in effects.

### What is new in 0.23

- **Effects built from modules.** *Modules > Effects built from modules* (and the Installed tab) adds Chorus, Flanger, Phaser, Tremolo, Auto pan, EQ and Reverb. Each is a nested patch of the small native modules, with named macros (Mix, Size, Decay, Mid freq...) you can map and automate. Open one to see how it is built, then change or ungroup it. The LFO speed inside Chorus, Flanger, Phaser, Tremolo and Auto pan is set inside the patch rather than by a macro.
- **Three MIDI modules.** *Chord* (ten chord types, inversion, spread), *Scale lock* (moves notes to a scale) and *Randomiser* (drops notes by chance, varies pitch and velocity).
- **CPU meters.** The patch shows its total load in the corner, and every module and nested patch shows its own share on its card. Turn it off in *Settings*.
- **MIDI learn on panel controls.** Right-click a control bound to a macro, in edit mode or in the finished panel, for *MIDI learn*, settings and clear.
- **Mappings page.** *Settings > Mappings* lists every MIDI binding with edit and clear, shows the last MIDI and OSC message, and holds the next two items.
- **MIDI feedback.** Turn on *MIDI feedback* and mapped macros send their value back out as CC, for motorised faders and LED rings. Moves that came from the controller are not echoed.
- **OSC input.** Set a UDP port (0 is off). `/macro/N` takes 0 to 1 (N counts from 1) and `/macro/N/toggle` flips a macro.
- **Rulers and click-to-guide.** The panel editor draws rulers along the top and left; click one to drop a guide.
- **Module presets.** Each module window has a *Presets* button: save, load, delete and reset the settings of that kind of module.
- **Group rack devices.** In rack mode, right-click a device: *Group with the next device* or *Group the whole chain into one device*. The devices become one nested patch in the chain; macros that drove them keep working.

Not in 0.23: hover and active looks per state, per-property revert, a sidechain compressor, envelope follower, sampler, ungrouping in rack mode, and sample-accurate oscillator timing. Saving a selection as a reusable piece already exists as *Components*.

### What is new in 0.22.2

- **Parameter list in node windows.** Every node window (modules, mixer, keyboard, nested modules, and plugins) gets a small searchable parameter list under it in both patcher and rack mode. It shows three rows and scrolls; the header folds it away. Rows work as in the Parameters tab: drag a macro onto one, or right-click to map it. Turn it off in *Settings* with *Show a searchable parameter list under module and plugin windows*.
- **Modules in the Plugin GUI control.** A module's editor now fills the control's box, laying its knobs out to the box's shape (or shrinking them to fit) and drawing over the panel's own background instead of a solid block. Module windows can be resized too.

### What is new in 0.22.1

- **Modules can have several inputs and outputs.** Grouping now gives the module one stereo input for each different signal coming in and one stereo output for each different signal going out (up to four of each). *Module ports...* in the node menu changes the count later. Cords to ports that no longer exist are dropped.
- **Ungroup module.** Right-click a module node in a patch to put its nodes and cords back into the patch. The patch reloads.
- **Macros keep working through a module.** A macro mapped to grouped nodes now drives a macro inside the module, and the outer macro drives that one. Ungrouping reverses it. Modulators mapped to grouped nodes are still dropped.
- **Modules in the library.** The Installed tab lists the native modules (format "Module") and your saved modules next to plugins, with the same search and filters. *Add to patch* adds one.

### What is new in 0.22

- **Native modules.** *New node > Modules* (or the View menu) adds small building blocks, 21 in four families:
  - *Audio utilities:* Gain, Pan, Channel tool, Stereo width, Crossfade, Selector, DC blocker.
  - *Filters and dynamics:* Filter (low, high, band, notch, shelves, peak), Compressor, Limiter, Gate, Saturator.
  - *Time and generators:* Delay, Oscillator (can follow MIDI notes), Noise, Bitcrusher.
  - *MIDI and control:* Transpose, Channel map, Key range, Velocity, Arpeggiator.
  Every parameter is a normal parameter, so macros, modulators, MIDI learn and panel controls work on them like on any plugin. Crossfade and Selector take two stereo inputs: the first is A, the side input is B. The MIDI modules have no audio ports.
- **Group into a module (Ctrl+G).** Select nodes in a patch, right-click, *Group into a module*. They move into one Patcher node with their cords between them. Cords that crossed the edge now reach the new node. Macros mapped to the grouped nodes are dropped. Open the node to keep editing inside it.
- **Save as module.** Right-click a module node and choose *Save as module...* to keep it in the `modules` folder of the data folder. *New node > My modules* adds it to any patch.

### What is new in 0.21.1

- **Image skins for knobs, sliders, buttons and switches.** Select a control, open *Fonts, border, value format...* and use the *Image skin* section (macros have the same section under *Macro look*). Two kinds of picture work:
  - a **filmstrip**: one PNG with every position as an equal frame, stacked vertically or side by side (the KnobMan / JUCE format). The frame count and direction are worked out from the picture's shape (square frames), and can be set by hand. Sliders use the frame for the current value; buttons and switches use frame 1 for off and 2 for on, then pressed and on-and-pressed if there are 3 or 4 frames.
  - a **rotating picture**: a single image turned by the value over a range you choose (270 degrees by default). On a slider it becomes a cap that moves along the track.
- *Library...* has five generated sample skins, your own skins (PNG files in the `skins` folder of the data folder), and *Save this picture to My skins*. Drag across the preview to scrub through the frames.
- The picture is stored inside the preset, so shared presets and `.upbundle` files keep their knob art.

### What is new in 0.21

- **MIDI learn.** Right-click a macro, choose *MIDI learn*, and move a controller or press a key. Each binding has a channel, a CC or note, a range, an invert switch and a mode (absolute, relative, toggle or momentary). Mapped CCs are used up; notes still pass through. Bindings are saved with the preset. There is no MIDI feedback to controllers yet.
- **Step sequencer and ADSR modulators.** Two new modulator types. The sequencer has up to 32 steps that you draw as bars (use *Edit curve or steps...* or draw directly in a panel modulator). The ADSR follows the MIDI notes that are held.
- **Interface mode (F11).** Hides the toolbar and lists so the panel fills the window. Esc leaves it.
- **Pages.** A panel can have several pages with tabs. Each control sits on one page or on every page, and a button with no source can jump to a page.
- **Templates.** Right-click the panel, choose *Templates*: macro pad, mixer, synth, effect strip.
- **Rotation, and guides.** Rotate any control from the look details. Right-click the panel to add vertical or horizontal guides; controls snap to them while you drag.

### Panel editor and layers (0.20)

- **Layers** is now a tree: groups fold their controls underneath, with a search box, double-click to rename a layer or group, Shift-click for a range and Ctrl-click to add. Drag a row to reorder it, or onto a group row to move it into that group. Each row has an eye and a lock (on a group they act on all of its controls), a badge in the control's colour or its colour tag, and an "if" mark when it has a visibility rule. Right-click for group, duplicate, delete, front/back, select all of one type, hide others (solo), show or unlock all, colour tags and opacity.
- **Zoom and pan** the design canvas: Ctrl/Cmd + wheel zooms around the pointer, the wheel or the middle mouse button moves the panel, Ctrl+0 fits it, Ctrl+/Ctrl- zoom, and the Fit button has a zoom menu.
- **Show when**: a control can appear only while a macro or modulator is above or below a level, or on or off.
- **Gradient backgrounds**: a second colour with a direction (top to bottom, left to right, diagonal, radial).
- **Components**: Add control > Components saves the selected controls under a name and drops them into any panel later.
- **Reset style to default** is in the right-click Group, lock and style menu.

### Unlimited macros and modulators (0.19)

Eight macros and eight modulators are shown by default. A small **+** pinned at the far right of each strip adds another, and the strip scrolls sideways once it is wider than the window. Macros and modulators past the first eight get a small **x** to remove them; if one is in use, you are told how many mappings, panel controls and links it has, and removing it clears them (Undo brings it back). Up to 1024 macros and 256 modulators are available. The first 128 macros are exposed to the host for automation; the rest work everywhere inside the plugin but are not host parameters. Unused modulators (type Off) cost nothing, and a Follower can follow any macro. Presets from older versions load unchanged.

### More modulator options (0.18)

- **New settings:** depth, offset, smoothing, invert, and retrigger (restart the cycle when the host starts playing). Square has an adjustable pulse width and Steps an adjustable step count.
- **New shapes:** smooth random, steps, exp up, exp down, bounce and **Custom**, a sixteen-point curve you draw (on the panel card, in the Modulators panel menu, or by dragging on a Waveform control).
- **Follower type:** a modulator that follows one of the macros, with smoothing.
- **Name and colour** each modulator from its menu, **duplicate** it (settings, curve and assignments) into the next free one, or **move** it up or down; panel controls follow.
- **Per assignment:** each mapping now has a response curve next to its range (Mappings dialog; also opened by clicking the footer of a panel modulator card). Setting the low end above the high end inverts it.
- **Panel modulator styles:** Waveform, Trace, Bar, Dial, Card, Filled wave, History bars, Vertical bar, Ring and Compact card. The full card has every setting for the modulator's type.

### More control customisation (0.18)

Select a control and press **Fonts, border, value format...** in the inspector:

- **Look:** font family, bold and italic, corner radius, background, border colour and width, drop shadow, opacity, track and handle colours.
- **Value (knobs and sliders):** number format, unit text, the lowest and highest part of the range the control can reach, and a response curve.
- **Layer:** a name for the layers list, locked, hidden.
- **Style presets:** save a control's look under a name and apply it to other controls.

While designing, the **layers list** at the left shows the stack (top first) with an eye (hide) and a lock for each control; click to select, Shift/Ctrl-click to add, and Forward / Back to reorder. Right-click > **Group, lock and style** (or Ctrl+G / Ctrl+Shift+G) groups controls so they are picked and moved together, and copies and pastes a style between controls. Locked controls can't be moved, resized or deleted. Hidden controls disappear from the finished panel.

## Undo and redo

One history covers the whole preset, whichever view you are in: patch and rack
edits (adding, removing, moving and bypassing nodes, cords, chains), mappings and
macro settings, modulators, and the front panel layout.

- **Undo** and **Redo** buttons sit beside New node. Ctrl/Cmd+Z undoes,
  Ctrl/Cmd+Shift+Z or Ctrl/Cmd+Y redoes.
- **History** lists the steps; pick one to jump back (or forward) to it.
- A drag, a nudge or typing is one step. Steps appear after a short pause.
- Undoing keeps hosted plugins running as they are. Only undoing an add or a
  remove reloads plugins, with their current settings.
- Plugin parameters and macro knob positions are playing, not editing, so they are
  not in the history. Loading or starting a preset clears it.

## Plugin formats and kinds

**Scanning** runs in a separate helper process (`UltrapatcherScanner`, shipped next to the
app and inside the plugin bundle). A plugin that crashes or hangs while being scanned is
blacklisted and skipped instead of taking Ultrapatcher down, and results are kept as they
come in. Keep the helper beside the app; without it the scan falls back to in-process.
LADSPA is hosted on Windows, macOS and Linux (Windows folders include
`%ProgramFiles%\LADSPA`, `%ProgramFiles%\Audacity\Plug-Ins` and `LADSPA_PATH`).
Most LADSPA libraries only ship for Linux, so the Library lists a **CAPS** build for Windows and
macOS that this project compiles (the *LADSPA pack* workflow in `.github/workflows`, run by hand; it
publishes the `ladspa-pack` pre-release that the Library installs from).

**Formats** (Scan finds them in the usual places; you can also drop a file on the
window or use Add from file):

| Format | Where it is hosted |
| --- | --- |
| VST3 | Windows, macOS, Linux |
| CLAP | Windows, macOS, Linux (`.clap`; extra folders through `CLAP_PATH`) |
| LV2 | Windows, macOS, Linux |
| Audio Units | macOS |
| LADSPA | Windows, macOS, Linux (own host; `LADSPA_PATH` adds folders) |

Plugins without an editor of their own (LADSPA, some LV2) get a generic one.
CLAP plugins open in their own window from a small panel; embedded CLAP windows
and CLAP note expressions are not supported yet.

**Kinds.** Every plugin is sorted automatically from what it reports: Instrument,
Effect or MIDI effect, plus a category (Reverb, Delay, Dynamics, EQ / Filter,
Distortion, Modulation, Pitch, Spatial, Synth, Sampler, Analyzer, Utility,
Generator, MIDI, Other). The plugin list shows them under each name, the search
box matches them ("instrument", "reverb", "clap") and **Filter** narrows the list
by kind, format, category or sidechain.

- **Instruments** get MIDI from the Input and send audio to the Output when added;
  in a rack chain an instrument starts the audio of that chain.
- **MIDI effects** are put in the MIDI path.
- **Sidechains.** Every stereo input bus of a plugin gets its own port ("in",
  "side"); drag any audio cord to it. Extra stereo outputs ("out 1", "out 2" ...)
  work the same way on the output side. Sidechain inputs and extra outputs are
  Patcher features; a rack chain uses the first stereo pair.

## Sharing presets

**Preset > Export bundle to share...** writes one `.upbundle` file: the preset (which already
carries its icons and pictures), a custom theme it uses and a list of the plugins it needs.
**Import bundle...** (or opening a bundle with **Open file...**) unpacks it and opens the preset.

Plugins are matched by name and maker, so a VST3 on Windows finds the same plugin as an AU or
VST3 on macOS. Plugins that are not installed stay in the patch as pass-through placeholders with
their wires, macro mappings and saved settings intact, and a list shows what is missing with a
button that searches the Plugin library for it. Install the plugin and open the preset again to
bring the node to life.

## Plugin library

**Library** in the toolbar opens the plugin database, with two views.

- **Installed** lists every scanned plugin. Mark favourites, give star ratings,
  add tags and notes, and add a plugin to the patch from here. Your data is kept
  in `catalog.json` in the settings folder.
- **Browse** is an index of open-source plugins and collections (Surge XT,
  Cardinal, Dexed, Dragonfly Reverb, LSP, Calf, x42, ZamAudio, SWH, TAP, ...). It
  starts from a bundled list. *Discover on GitHub* adds more by topic
  (`clap-plugin`, `lv2-plugin`, `ladspa-plugins`, `vst3-plugin`, open licences
  only) and *Check latest release* reads one project's licence, stars and release
  files. Results are cached in `index.json`.

Filters in both views: kind, category, format, vendor, library or collection,
licence and tag, plus favourites and rating (Installed) or "runs on" system,
source and open-source-only (Browse). The search box looks at all of those.

**One-click install** (Browse). Pick a release file for your system and choose
*Download and install*. It is offered only for open-source licences and only
for `https://github.com` downloads, shows the exact URL and folders first,
checks GitHub's SHA-256 when it provides one, refuses archives with unsafe
paths, and copies just the plugins this app can host into your user plugin
folders (no admin rights), then scans. LADSPA plugins are recognised by the
`ladspa_descriptor` export inside the library, wherever it sits in the archive, and
the DLLs next to a Windows plugin are installed and found with it.

**Plugins that come as installers.** On Windows `.exe` and `.msi`, and on macOS
`.pkg` and `.dmg`, can be installed with one click after a confirmation that
names the file. Inno Setup and NSIS setups (recognised from the file) and `.msi`
run without their wizard; other `.exe` files show their own screens. Windows asks
for permission when the installer needs it. A `.pkg` goes through macOS's
installer and asks for your password; a `.dmg` is mounted, the `.pkg` inside is
installed, or the disk is opened if there is none. Installers can change anything
on your computer, so only use ones you trust. On Linux, `.deb`, `.rpm` and
AppImage files are not run: use *Open page*. GitHub allows 60 requests an hour
without a token; set `GITHUB_TOKEN` to raise that.

## Installing and updating Ultrapatcher

Each release carries one installer per system:

| System  | File | What it does |
| ------- | ---- | ------------ |
| Windows | `Ultrapatcher-Windows-Setup.exe` | Installs the app (Start menu entry, uninstaller) and, if ticked, the VST3 |
| macOS   | `Ultrapatcher-macOS.pkg` | App to Applications, VST3 to `/Library/Audio/Plug-Ins/VST3` (not signed yet: right-click, Open) |
| Linux   | `Ultrapatcher-Linux.deb` | App in `/usr/lib/ultrapatcher`, VST3 in `/usr/lib/vst3`, menu entry |
| Linux   | `Ultrapatcher-Linux-x86_64.AppImage` | One file, no install |

The **Updates** button (down arrow, top right) looks at this repository's
releases, pre-releases included, shows the notes and installs the newer version
for how you installed it: Windows runs the setup and starts the app again, macOS
opens the installer, a `.deb` is installed through your system's password prompt,
and an AppImage replaces itself and restarts. In a DAW the installer starts but
the host is not closed, so close it first. The app also looks once when it
starts, which can be turned off in the Updates window, and a version can be
skipped. The update check needs the repository to be public.

## Window and options

- **View** shows or hides the left list and the bottom pane, sets the zoom
  (75% to 200%), and sets **Buttons**: toolbar buttons can show icons and text,
  icons only, or text only. On a narrow window, icons and text drop the text from
  the less used buttons first. Drag the bar beside a pane to resize it.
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

**Settings > Colours** changes every colour of the theme (face, window, text,
selection, title bar and so on) and its effects (gloss, glow, highlights, sheen,
radius), live. Changes belong to the light or the dark version in use. **Reset**
returns one value to the theme's own; **Save as theme file...** turns your changes
into a theme you can load again or share.

### Flat theme and styles that follow the theme

**Flat** is a new theme in Settings > Themes (light and dark): solid colours, thin outlines, no bevels
or gloss. Control styles now draw from the theme: knob bodies, slider thumbs and grooves, pill and
lamp buttons, switch tracks and radio dots take the raised bevel of Bevel, the gradients and gloss of
Gel and Glass, or stay plain in Flat. The rocker is a switch style only and the lamp a button style
only, and the old Bar slider is the Filled one; presets saved before are converted when opened.

### Themes in presets and on single controls

A preset saves the theme it was made with: the theme, light or dark, the accent and any
colour or effect changes from **Settings > Colours**. Opening the preset shows that theme,
and your own theme comes back when you open one without. While a preset's theme is showing,
changes you make to the theme belong to that preset (save it to keep them) and your own
settings are not touched. **View > Use preset themes** turns this off.

Every panel control and macro has a **Theme** choice (in the inspector, and in **Macro looks...**).
The default follows the preset; any loaded theme, built in or your own, can be picked for one
control alone.

Every colour menu in the program (controls, text, backgrounds, icons, links) ends in
**Pick a colour...**, which opens the picker at the colour in use, with an opacity slider.

Settings, presets, loaded themes and imported icons are kept in `%APPDATA%\Ultrapatcher` on
Windows, `~/Library/Ultrapatcher` on macOS and `~/.config/Ultrapatcher` on
Linux.

## Building

You need CMake 3.22 or newer and a C++17 compiler. JUCE and the CLAP headers are git submodules (Linux also needs `libcurl4-openssl-dev` for the online plugin index):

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
a version tag such as `v0.8.0` publishes those builds as a pre-release.

The interface uses [Classic Look](https://github.com/asanielofficial/Classic-Look),
vendored in `external/classic-look`.
