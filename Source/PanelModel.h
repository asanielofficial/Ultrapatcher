#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "Icons.h"
#include "Skin.h"

// The front panel: controls you place wherever you like and bind to the
// instance's sources. The patch lives on its own screen; the panel is what you
// play. It is part of the preset.
// New types go at the end: presets store the name, menus list them in this order.
enum class WidgetType { knob, sliderV, sliderH, button, xy, label, box, meter, toggle, dropdown, readout, image, visualizer, keyboard, levelMeter, pluginGui, modulator };

inline constexpr WidgetType kWidgetTypes[] = { WidgetType::knob, WidgetType::sliderV, WidgetType::sliderH, WidgetType::button,
                                               WidgetType::toggle, WidgetType::dropdown, WidgetType::xy, WidgetType::meter,
                                               WidgetType::readout, WidgetType::visualizer, WidgetType::levelMeter, WidgetType::modulator, WidgetType::keyboard, WidgetType::pluginGui, WidgetType::label, WidgetType::box,
                                               WidgetType::image };

struct PanelWidget
{
    int id = 0;
    WidgetType type = WidgetType::knob;
    juce::Rectangle<int> bounds { 20, 20, 90, 110 };
    juce::String caption;
    int slot = -1;           // the source: a knob (0..127); a meter may also read a modulator (128..135)
    int slot2 = -1;          // XY pad: the vertical axis
    juce::uint32 colour = 0; // ARGB; 0 follows the source's colour

    // Appearance. Zero or empty means the default, which is what older presets get.
    juce::uint32 textColour = 0;
    int textSize = 0;
    int style = 0;           // a variant that depends on the type: see widgetStyleNames
    bool showValue = true;   // knobs and sliders: the number box

    // Options that most styles share (see widgetOptions). Off and 0 are the old look.
    bool ticks = false;      // scale or tick marks
    bool glow = false;       // a soft halo around what is lit
    bool rounded = false;    // rounder corners
    int thickness = 0;       // 0 as designed, 1 thin, 2 medium, 3 thick
    bool momentary = false;  // buttons: on only while held, instead of toggling
    juce::String theme;      // a theme id for this control alone; empty follows the preset's theme
    juce::String items;      // dropdown: the choices, separated by commas
    juce::String image;      // picture: a PNG as base64, kept inside the preset
    bool showLabel = true;   // the caption or button text
    int steps = 0;           // knobs and sliders: 0 turns smoothly, otherwise this many positions
    juce::String stepNames;  // what each position is called, separated by commas
    IconSpec icon;

    // Look details. Zero or empty is the old look. Fonts apply to the control's own text.
    int fontStyle = 0;                 // 1 bold, 2 italic
    juce::String fontName;             // a typeface installed on the computer; empty is the theme's font
    int radius = 0;                    // corner radius in pixels for the control's own panel; 0 follows "rounded"
    juce::uint32 bgColour = 0;         // a fill behind the control
    juce::uint32 borderColour = 0;
    int borderWidth = 0;
    bool shadow = false;
    int opacity = 100;                 // percent
    SkinSpec skin;                     // a picture for a knob, slider or button: see Skin.h
    int rotation = 0;                  // degrees, -180..180, turning the whole control around its centre
    juce::uint32 trackColour = 0;      // sliders and knobs: the groove or ring
    juce::uint32 thumbColour = 0;      // sliders and knobs: the handle
    juce::uint32 hoverColour = 0;      // buttons and switches: a tint while the pointer is over them
    juce::uint32 activeColour = 0;     // buttons and switches: a tint while on or pressed

    // Value display (knobs and sliders)
    int valueFormat = 0;               // 0 automatic, 1 whole numbers, 2..4 one to three decimals, 5 percent of the range
    juce::String unit;                 // shown after the number; empty keeps the parameter's own
    int rangeLow = 0, rangeHigh = 100; // the part of the range the control can reach, in percent
    int valueCurve = 0;                // -100..100: 0 is even, above 0 gives more room to low values, below 0 to high ones

    // Layers
    juce::String name;                 // what the layers list calls it; empty uses the control's text
    bool locked = false;               // can't be moved, resized or deleted by accident
    bool hidden = false;               // not shown (still listed under layers)
    int group = 0;                     // controls with the same non-zero group are picked and moved together
    juce::uint32 layerColour = 0;      // a colour tag in the layers list
    int page = 0;                      // which page of the panel it is on; -1 for every page
    int gotoPage = -1;                 // a button with no source that jumps to this page

    // Conditional visibility: show or hide this control depending on a macro or modulator.
    int condMode = 0;                  // 0 always shown, 1 only while the source is above the level, 2 only while below, 3 while on (above 50%), 4 while off
    int condSlot = -1;                 // the source
    int condLevel = 50;                // percent, for modes 1 and 2

    // visualizer (its kind is the style)
    bool vizInput = false;   // watch the dry input rather than the output
    int vizModule = 0;       // or the signal of this visualizer module (a node uid); 0 for none
    int vizSpeed = 1;        // 0 slow, 1 medium, 2 fast
    int vizSmoothing = 50;   // percent
    int vizRange = 72;       // decibels from top to bottom

    // keyboard
    int keyLow = 4;          // lowest key as note number / 12 (4 is the C below middle C)
    int keyOctaves = 2;
    int keyLink = 0;         // 0: the first keyboard node, a node's id: that one, -1: on its own
    bool keyBar = true;      // the Hold and Release all buttons

    // level meter (it also uses vizInput and vizRange)
    int meterMode = 0;       // peak, RMS, momentary, short-term or integrated loudness
    bool meterHold = true;   // peak hold line and clip mark

    // plugin GUI
    int guiNode = 0;         // the node whose editor is shown (0: none chosen)
    float guiAspect = 0.0f;  // width / height of that editor, measured from the plugin (0: not seen yet). Not part of equality

    bool operator== (const PanelWidget& o) const { return bounds == o.bounds && sameContent (o) && id == o.id; }
    bool operator!= (const PanelWidget& o) const { return ! operator== (o); }

    // Everything except where it is.
    bool sameContent (const PanelWidget& o) const
    {
        return type == o.type && caption == o.caption && slot == o.slot && slot2 == o.slot2 && colour == o.colour
            && textColour == o.textColour && textSize == o.textSize && style == o.style && showValue == o.showValue
            && ticks == o.ticks && glow == o.glow && rounded == o.rounded && thickness == o.thickness && momentary == o.momentary && theme == o.theme
            && items == o.items && image == o.image && showLabel == o.showLabel && steps == o.steps
            && stepNames == o.stepNames && icon == o.icon && vizInput == o.vizInput && vizModule == o.vizModule && vizSpeed == o.vizSpeed
            && vizSmoothing == o.vizSmoothing && vizRange == o.vizRange && keyLow == o.keyLow && keyOctaves == o.keyOctaves
            && keyLink == o.keyLink && keyBar == o.keyBar && meterMode == o.meterMode && meterHold == o.meterHold
            && guiNode == o.guiNode && fontStyle == o.fontStyle && fontName == o.fontName && radius == o.radius
            && bgColour == o.bgColour && borderColour == o.borderColour && borderWidth == o.borderWidth && shadow == o.shadow
            && opacity == o.opacity && rotation == o.rotation && skin == o.skin && trackColour == o.trackColour && thumbColour == o.thumbColour && hoverColour == o.hoverColour && activeColour == o.activeColour
            && valueFormat == o.valueFormat && unit == o.unit && rangeLow == o.rangeLow && rangeHigh == o.rangeHigh && valueCurve == o.valueCurve
            && name == o.name && locked == o.locked && hidden == o.hidden && group == o.group
            && layerColour == o.layerColour && page == o.page && gotoPage == o.gotoPage && condMode == o.condMode && condSlot == o.condSlot && condLevel == o.condLevel;
    }

    // The fields that make up a control's look, for copying a style from one control to another and for style presets.
    void copyLookFrom (const PanelWidget& o)
    {
        colour = o.colour; textColour = o.textColour; textSize = o.textSize; ticks = o.ticks; glow = o.glow; rounded = o.rounded;
        thickness = o.thickness; theme = o.theme; fontStyle = o.fontStyle; fontName = o.fontName; radius = o.radius;
        bgColour = o.bgColour; borderColour = o.borderColour; borderWidth = o.borderWidth; shadow = o.shadow; opacity = o.opacity;
        trackColour = o.trackColour; thumbColour = o.thumbColour; hoverColour = o.hoverColour; activeColour = o.activeColour; skin = o.skin;

        if (type == o.type)
            style = o.style;
    }

    void writeLook (juce::XmlElement& e) const
    {
        e.setAttribute ("colour", juce::String ((juce::int64) colour));
        e.setAttribute ("textColour", juce::String ((juce::int64) textColour));
        e.setAttribute ("textSize", textSize);
        e.setAttribute ("ticks", ticks);
        e.setAttribute ("glow", glow);
        e.setAttribute ("rounded", rounded);
        e.setAttribute ("thickness", thickness);
        e.setAttribute ("theme", theme);
        e.setAttribute ("fontStyle", fontStyle);
        e.setAttribute ("fontName", fontName);
        e.setAttribute ("radius", radius);
        e.setAttribute ("bg", juce::String ((juce::int64) bgColour));
        e.setAttribute ("border", juce::String ((juce::int64) borderColour));
        e.setAttribute ("borderWidth", borderWidth);
        e.setAttribute ("shadow", shadow);
        e.setAttribute ("opacity", opacity);
        e.setAttribute ("track", juce::String ((juce::int64) trackColour));
        e.setAttribute ("thumb", juce::String ((juce::int64) thumbColour));
        e.setAttribute ("hover", juce::String ((juce::int64) hoverColour));
        e.setAttribute ("active", juce::String ((juce::int64) activeColour));
    }

    void readLook (const juce::XmlElement& e)
    {
        colour = (juce::uint32) e.getStringAttribute ("colour", "0").getLargeIntValue();
        textColour = (juce::uint32) e.getStringAttribute ("textColour", "0").getLargeIntValue();
        textSize = juce::jlimit (0, 96, e.getIntAttribute ("textSize", 0));
        ticks = e.getBoolAttribute ("ticks", false);
        glow = e.getBoolAttribute ("glow", false);
        rounded = e.getBoolAttribute ("rounded", false);
        thickness = juce::jlimit (0, 3, e.getIntAttribute ("thickness", 0));
        theme = e.getStringAttribute ("theme");
        fontStyle = juce::jlimit (0, 3, e.getIntAttribute ("fontStyle", 0));
        fontName = e.getStringAttribute ("fontName");
        radius = juce::jlimit (0, 40, e.getIntAttribute ("radius", 0));
        bgColour = (juce::uint32) e.getStringAttribute ("bg", "0").getLargeIntValue();
        borderColour = (juce::uint32) e.getStringAttribute ("border", "0").getLargeIntValue();
        borderWidth = juce::jlimit (0, 12, e.getIntAttribute ("borderWidth", 0));
        shadow = e.getBoolAttribute ("shadow", false);
        opacity = juce::jlimit (10, 100, e.getIntAttribute ("opacity", 100));
        trackColour = (juce::uint32) e.getStringAttribute ("track", "0").getLargeIntValue();
        thumbColour = (juce::uint32) e.getStringAttribute ("thumb", "0").getLargeIntValue();
        hoverColour = (juce::uint32) e.getStringAttribute ("hover", "0").getLargeIntValue();
        activeColour = (juce::uint32) e.getStringAttribute ("active", "0").getLargeIntValue();
    }
};

// What a link changes on its target.
enum class LinkProperty { visibility, style, colour, textColour, caption, source };

inline const char* linkPropertyName (LinkProperty p)
{
    switch (p)
    {
        case LinkProperty::visibility: return "visibility";
        case LinkProperty::style:      return "style";
        case LinkProperty::colour:     return "colour";
        case LinkProperty::textColour: return "textColour";
        case LinkProperty::caption:    return "caption";
        case LinkProperty::source:     return "source";
    }

    return "visibility";
}

// "While the driver is at this option (or in this range), the target's property
// is this value." When no link applies, the target keeps its own setting.
struct PanelLink
{
    int driver = 0, target = 0;       // widget ids
    int option = 0;                   // dropdown choice, or 0 off / 1 on for buttons and switches
    float lo = 0.0f, hi = 0.5f;       // knobs, sliders and the like
    LinkProperty property = LinkProperty::visibility;
    juce::String value;               // visibility "0"/"1", style index, ARGB, caption text or source slot

    bool operator== (const PanelLink& o) const
    {
        return driver == o.driver && target == o.target && option == o.option && juce::exactlyEqual (lo, o.lo)
            && juce::exactlyEqual (hi, o.hi) && property == o.property && value == o.value;
    }
};

struct PanelLayout
{
    int width = 900, height = 520;
    int nextId = 1;
    std::vector<PanelWidget> widgets;   // back to front

    juce::uint32 background = 0;        // ARGB; 0 follows the theme
    juce::uint32 background2 = 0;       // the other end of a gradient; 0 for a plain fill
    int gradientDirection = 0;          // 0 top to bottom, 1 left to right, 2 diagonal, 3 radial
    struct PageInfo { juce::String name; juce::uint32 background = 0; };
    std::vector<PageInfo> pages;        // empty: one page
    int pageCount() const { return juce::jmax (1, (int) pages.size()); }
    std::vector<std::pair<int, juce::String>> groupNames;   // what the layers list calls each group
    juce::String backgroundImage;       // a PNG as base64
    int backgroundFit = 0;              // see pictureFitNames
    bool hideLabels = false;            // every control's caption at once
    std::vector<PanelLink> links;       // later ones win
    std::vector<int> guidesX, guidesY;  // snapping guide lines (design pixels); drawn only while editing
};

inline juce::StringArray pictureFitNames() { return { "Fit", "Stretch", "Fill", "Tile" }; }

// New styles are only ever added at the end of a list: presets store the number.
inline juce::StringArray widgetStyleNames (WidgetType t)
{
    switch (t)
    {
        case WidgetType::knob:    return { "Classic", "Arc", "Dot", "Vintage", "Flat", "Pointer", "Segmented", "Chicken head", "Minimal", "Neon ring" };
        case WidgetType::sliderV:
        case WidgetType::sliderH: return { "Fader", "Bar", "Channel strip", "Thin line", "LED ladder", "Centre zero", "Ball" };
        case WidgetType::button:  return { "Classic", "Flat", "Pill", "Lamp", "Outline" };
        case WidgetType::toggle:  return { "Switch", "Pill", "Checkbox", "Radio", "Rocker", "Flat" };
        case WidgetType::dropdown: return { "Classic", "Flat", "Segmented", "Stepper", "List" };
        case WidgetType::label:   return { "Left", "Centred", "Right", "Left plain", "Centred plain", "Right plain",
                                           "Left underlined", "Centred underlined", "Right underlined" };
        case WidgetType::box:     return { "Group", "Raised", "Sunken", "Outline", "Rounded", "Rounded outline", "Header bar", "Underline" };
        case WidgetType::readout: return { "Percent", "0 to 1", "0 to 100", "Large", "Digital", "With bar" };
        case WidgetType::meter:   return { "Bar", "Segments", "Thin", "Gradient", "Arc" };
        case WidgetType::xy:      return { "Classic", "Crosshair", "Grid", "Dot", "Target", "Minimal" };
        case WidgetType::keyboard: return { "Classic", "Dark", "Ivory", "Flat", "Neon" };
        case WidgetType::image:   return pictureFitNames();
        case WidgetType::visualizer: return { "Spectrum", "Spectrogram", "Waveform", "Stereo field" };
        case WidgetType::levelMeter: return { "Bars", "LEDs", "Analog needle", "Numeric" };
        case WidgetType::modulator: return { "Waveform", "Trace", "Bar", "Dial", "Card", "Filled wave", "History bars", "Vertical bar", "Ring", "Compact card" };
        case WidgetType::pluginGui: break;
    }

    return {};
}

// Buttons used to fold "hold" into the style list; older presets are converted on load.
inline void upgradeOldButtonStyle (int oldStyle, int& style, bool& momentary)
{
    static const int look[] = { 0, 0, 1, 1, 2, 2, 3, 3, 4, 5, 5 };
    static const bool hold[] = { false, true, false, true, false, true, false, true, false, false, true };
    const int i = juce::jlimit (0, 10, oldStyle);
    style = look[i];
    momentary = hold[i];
}

// Style lists lost entries that were doubles of others (the rocker is only a switch now, the lamp only a
// button, and the older bar slider is the filled one). Presets saved before (no "sv" attribute) are converted.
constexpr int kStyleVersion = 2;

inline int upgradeStyleList (WidgetType t, int oldStyle)
{
    static const int button[] = { 0, 1, 2, 3, 1, 4 };      // the rocker becomes a flat button
    static const int toggle[] = { 0, 1, 2, 3, 3, 4, 5 };   // the lamp becomes a radio dot
    static const int slider[] = { 0, 1, 2, 3, 1, 4, 5, 6 };

    if (t == WidgetType::button) return button[juce::jlimit (0, 5, oldStyle)];
    if (t == WidgetType::toggle) return toggle[juce::jlimit (0, 6, oldStyle)];
    if (t == WidgetType::sliderV || t == WidgetType::sliderH) return slider[juce::jlimit (0, 7, oldStyle)];
    return oldStyle;
}

// Which of the shared options a type responds to.
struct WidgetOptions { bool ticks = false, glow = false, rounded = false, thickness = false; };

inline WidgetOptions widgetOptions (WidgetType t)
{
    switch (t)
    {
        case WidgetType::knob:
        case WidgetType::sliderV:
        case WidgetType::sliderH:  return { true, true, true, true };
        case WidgetType::meter:    return { true, true, true, true };
        case WidgetType::modulator: return { false, true, true, true };
        case WidgetType::xy:       return { false, true, true, true };
        case WidgetType::button:
        case WidgetType::toggle:   return { false, true, true, false };
        case WidgetType::dropdown:
        case WidgetType::box:
        case WidgetType::readout:  return { false, false, true, false };
        case WidgetType::label:
        case WidgetType::image:
        case WidgetType::visualizer:
        case WidgetType::levelMeter:
        case WidgetType::keyboard:
        case WidgetType::pluginGui: break;
    }

    return {};
}

inline juce::StringArray thicknessNames() { return { "As designed", "Thin", "Medium", "Thick" }; }
inline float thicknessFactor (int t) { return t == 1 ? 0.5f : t == 2 ? 1.5f : t == 3 ? 2.2f : 1.0f; }

inline const char* widgetTypeName (WidgetType t)
{
    switch (t)
    {
        case WidgetType::knob:    return "knob";
        case WidgetType::sliderV: return "sliderV";
        case WidgetType::sliderH: return "sliderH";
        case WidgetType::button:  return "button";
        case WidgetType::xy:      return "xy";
        case WidgetType::label:   return "label";
        case WidgetType::box:     return "box";
        case WidgetType::meter:   return "meter";
        case WidgetType::toggle:   return "toggle";
        case WidgetType::dropdown: return "dropdown";
        case WidgetType::readout:  return "readout";
        case WidgetType::image:    return "image";
        case WidgetType::visualizer: return "visualizer";
        case WidgetType::levelMeter: return "levelMeter";
        case WidgetType::pluginGui: return "pluginGui";
        case WidgetType::modulator: return "modulator";
        case WidgetType::keyboard: return "keyboard";
    }

    return "knob";
}

inline WidgetType widgetTypeFromName (const juce::String& name)
{
    for (auto t : kWidgetTypes)
        if (name == widgetTypeName (t))
            return t;

    return WidgetType::knob;
}

inline juce::String widgetTypeLabel (WidgetType t)
{
    switch (t)
    {
        case WidgetType::knob:    return "Knob";
        case WidgetType::sliderV: return "Slider (vertical)";
        case WidgetType::sliderH: return "Slider (horizontal)";
        case WidgetType::button:  return "Button";
        case WidgetType::xy:      return "XY pad";
        case WidgetType::label:   return "Label";
        case WidgetType::box:     return "Box";
        case WidgetType::meter:   return "Meter";
        case WidgetType::toggle:   return "Switch";
        case WidgetType::dropdown: return "Dropdown";
        case WidgetType::readout:  return "Value readout";
        case WidgetType::image:    return "Picture";
        case WidgetType::visualizer: return "Visualizer";
        case WidgetType::levelMeter: return "Level meter";
        case WidgetType::pluginGui: return "Plugin GUI";
        case WidgetType::modulator: return "Modulator";
        case WidgetType::keyboard: return "Keyboard";
    }

    return {};
}

inline juce::Point<int> defaultWidgetSize (WidgetType t)
{
    switch (t)
    {
        case WidgetType::knob:    return { 90, 110 };
        case WidgetType::sliderV: return { 70, 180 };
        case WidgetType::sliderH: return { 200, 60 };
        case WidgetType::button:  return { 110, 40 };
        case WidgetType::xy:      return { 200, 200 };
        case WidgetType::label:   return { 160, 32 };
        case WidgetType::box:     return { 240, 160 };
        case WidgetType::meter:   return { 160, 28 };
        case WidgetType::toggle:   return { 120, 32 };
        case WidgetType::dropdown: return { 160, 48 };
        case WidgetType::readout:  return { 96, 48 };
        case WidgetType::image:    return { 200, 140 };
        case WidgetType::visualizer: return { 280, 140 };
        case WidgetType::levelMeter: return { 110, 200 };
        case WidgetType::pluginGui: return { 400, 300 };
        case WidgetType::modulator: return { 260, 170 };
        case WidgetType::keyboard: return { 360, 112 };
    }

    return { 90, 110 };
}

inline bool widgetHasSource (WidgetType t)
{
    return t != WidgetType::label && t != WidgetType::box && t != WidgetType::image && t != WidgetType::visualizer
        && t != WidgetType::keyboard && t != WidgetType::levelMeter && t != WidgetType::pluginGui && t != WidgetType::modulator;
}

// Meters and readouts only watch a source, so they can also follow a modulator.
inline bool widgetOnlyWatches (WidgetType t)   { return t == WidgetType::meter || t == WidgetType::readout; }
inline bool widgetIsInteractive (WidgetType t) { return widgetHasSource (t) && ! widgetOnlyWatches (t); }

inline bool widgetCanStep (WidgetType t)
{
    return t == WidgetType::knob || t == WidgetType::sliderV || t == WidgetType::sliderH;
}

// Whether the type has a caption that can be hidden. A Label is nothing but text.
inline bool widgetHasCaption (WidgetType t)
{
    return t != WidgetType::label && t != WidgetType::image && t != WidgetType::visualizer && t != WidgetType::keyboard
        && t != WidgetType::levelMeter && t != WidgetType::pluginGui && t != WidgetType::modulator;
}

inline bool widgetCanHaveIcon (WidgetType t)
{
    return t != WidgetType::image && t != WidgetType::visualizer && t != WidgetType::keyboard && t != WidgetType::levelMeter && t != WidgetType::pluginGui && t != WidgetType::modulator;
}

// How one of the eight macros on the Surface is drawn and played. Defaults are the knob it always was.
struct MacroLook
{
    int type = 0;                 // see macroTypeNames
    int style = 0;                // as in widgetStyleNames for that type
    juce::uint32 colour = 0, textColour = 0;
    bool ticks = false, glow = false, rounded = false;
    int thickness = 0;
    juce::String theme;           // empty follows the preset's theme
    SkinSpec skin;

    bool isDefault() const
    {
        return ! skin.isSet() && theme.isEmpty() && type == 0 && style == 0 && colour == 0 && textColour == 0 && ! ticks && ! glow && ! rounded && thickness == 0;
    }

    bool operator== (const MacroLook& o) const
    {
        return type == o.type && style == o.style && colour == o.colour && textColour == o.textColour
            && ticks == o.ticks && glow == o.glow && rounded == o.rounded && thickness == o.thickness && theme == o.theme && skin == o.skin;
    }

    void toXml (juce::XmlElement& e) const
    {
        if (type)       e.setAttribute ("lookType", type);
        if (style)      e.setAttribute ("lookStyle", style);
        if (colour)     e.setAttribute ("lookColour", juce::String ((juce::int64) colour));
        if (textColour) e.setAttribute ("lookText", juce::String ((juce::int64) textColour));
        if (ticks)      e.setAttribute ("lookTicks", true);
        if (glow)       e.setAttribute ("lookGlow", true);
        if (rounded)    e.setAttribute ("lookRounded", true);
        if (thickness)  e.setAttribute ("lookThick", thickness);
        if (theme.isNotEmpty()) e.setAttribute ("lookTheme", theme);
        skin.toXml (e);
        e.setAttribute ("lookSv", kStyleVersion);
    }

    static MacroLook fromXml (const juce::XmlElement& e)
    {
        MacroLook l;
        l.type = juce::jlimit (0, 4, e.getIntAttribute ("lookType", 0));
        l.style = juce::jlimit (0, 31, e.getIntAttribute ("lookStyle", 0));
        l.colour = (juce::uint32) e.getStringAttribute ("lookColour", "0").getLargeIntValue();
        l.textColour = (juce::uint32) e.getStringAttribute ("lookText", "0").getLargeIntValue();
        l.ticks = e.getBoolAttribute ("lookTicks", false);
        l.glow = e.getBoolAttribute ("lookGlow", false);
        l.rounded = e.getBoolAttribute ("lookRounded", false);
        l.thickness = juce::jlimit (0, 3, e.getIntAttribute ("lookThick", 0));
        l.theme = e.getStringAttribute ("lookTheme");
        l.skin = SkinSpec::fromXml (e);

        if (! e.hasAttribute ("lookSv") && l.style > 0)   // saved before some style lists were trimmed
        {
            static const WidgetType types[] = { WidgetType::knob, WidgetType::toggle, WidgetType::sliderV, WidgetType::button, WidgetType::dropdown };
            l.style = upgradeStyleList (types[l.type], l.style);
        }

        return l;
    }
};

// What a macro can be: a knob, a switch, a (vertical) slider, a button or a dropdown.
inline juce::StringArray macroTypeNames() { return { "Knob", "Switch", "Slider", "Button", "Dropdown" }; }

inline WidgetType macroWidgetType (int type)
{
    switch (type)
    {
        case 1:  return WidgetType::toggle;
        case 2:  return WidgetType::sliderV;
        case 3:  return WidgetType::button;
        case 4:  return WidgetType::dropdown;
        default: return WidgetType::knob;
    }
}

// The panel control that draws and plays a macro.
inline PanelWidget macroAsWidget (int slot, const MacroLook& look, int steps, const juce::String& stepNames)
{
    PanelWidget w;
    w.type = macroWidgetType (look.type);
    w.slot = slot;
    w.style = juce::jlimit (0, juce::jmax (0, widgetStyleNames (w.type).size() - 1), look.style);
    w.colour = look.colour;
    w.textColour = look.textColour;
    w.ticks = look.ticks;
    w.glow = look.glow;
    w.rounded = look.rounded;
    w.thickness = look.thickness;
    w.theme = look.theme;
    w.skin = look.skin;
    w.showLabel = look.type == 3;     // the name sits under the macro; a button still needs a word on it
    w.caption = look.type == 3 ? "On" : juce::String();
    w.showValue = true;
    w.steps = steps;
    w.stepNames = stepNames;
    w.id = 0;

    if (w.type == WidgetType::dropdown)
        w.items = stepNames.isNotEmpty() ? stepNames
                : steps > 1 ? [steps] { juce::StringArray n; for (int i = 1; i <= steps; ++i) n.add (juce::String (i)); return n.joinIntoString (","); }()
                            : juce::String ("Low, Mid, High");

    return w;
}

inline juce::StringArray widgetChoices (const PanelWidget& w)
{
    auto items = juce::StringArray::fromTokens (w.items.isNotEmpty() ? w.items : juce::String ("One, Two, Three"), ",", "");
    items.trim();
    items.removeEmptyStrings();
    return items;
}

// Links from these pick an option; from anything else with a value, a range.
inline bool linkDriverHasOptions (WidgetType t)
{
    return t == WidgetType::dropdown || t == WidgetType::button || t == WidgetType::toggle;
}

inline bool linkApplies (const PanelLink& link, const PanelWidget& driver, float value)
{
    if (driver.type == WidgetType::dropdown)
    {
        const int last = juce::jmax (1, widgetChoices (driver).size() - 1);
        return juce::roundToInt (value * (float) last) == link.option;
    }

    if (driver.type == WidgetType::button || driver.type == WidgetType::toggle)
        return (value > 0.5f) == (link.option == 1);

    return value >= link.lo - 0.001f && value <= link.hi + 0.001f;
}

// Applies one link's change to a copy of its target.
inline void applyLink (const PanelLink& link, PanelWidget& w, bool& visible)
{
    switch (link.property)
    {
        case LinkProperty::visibility: visible = link.value != "0"; break;
        case LinkProperty::style:      w.style = juce::jlimit (0, juce::jmax (0, widgetStyleNames (w.type).size() - 1), link.value.getIntValue()); break;
        case LinkProperty::colour:     w.colour = (juce::uint32) link.value.getLargeIntValue(); break;
        case LinkProperty::textColour: w.textColour = (juce::uint32) link.value.getLargeIntValue(); break;
        case LinkProperty::caption:    w.caption = link.value; break;
        case LinkProperty::source:     if (widgetHasSource (w.type)) w.slot = link.value.getIntValue(); break;
    }
}

inline void panelToXml (const PanelLayout& panel, juce::XmlElement& parent)
{
    auto* e = parent.createNewChildElement ("PANEL");
    e->setAttribute ("width", panel.width);
    e->setAttribute ("height", panel.height);
    e->setAttribute ("nextId", panel.nextId);
    e->setAttribute ("background", juce::String ((juce::int64) panel.background));
    e->setAttribute ("backgroundFit", panel.backgroundFit);

    if (panel.background2 != 0)
    {
        e->setAttribute ("background2", juce::String ((juce::int64) panel.background2));
        e->setAttribute ("gradientDirection", panel.gradientDirection);

        {
            auto join = [] (const std::vector<int>& v) { juce::StringArray a; for (int n : v) a.add (juce::String (n)); return a.joinIntoString (","); };
            if (! panel.guidesX.empty()) e->setAttribute ("guidesX", join (panel.guidesX));
            if (! panel.guidesY.empty()) e->setAttribute ("guidesY", join (panel.guidesY));
        }
    }

    for (const auto& pg : panel.pages)
    {
        auto* pe = e->createNewChildElement ("PAGE");
        pe->setAttribute ("name", pg.name);

        if (pg.background != 0)
            pe->setAttribute ("background", juce::String ((juce::int64) pg.background));
    }

    for (const auto& [id, name] : panel.groupNames)
        if (name.isNotEmpty())
        {
            auto* g = e->createNewChildElement ("GROUP");
            g->setAttribute ("id", id);
            g->setAttribute ("name", name);
        }

    if (panel.backgroundImage.isNotEmpty())
        e->setAttribute ("backgroundImage", panel.backgroundImage);

    for (const auto& w : panel.widgets)
    {
        auto* we = e->createNewChildElement ("WIDGET");
        we->setAttribute ("id", w.id);
        we->setAttribute ("type", widgetTypeName (w.type));
        we->setAttribute ("x", w.bounds.getX());
        we->setAttribute ("y", w.bounds.getY());
        we->setAttribute ("w", w.bounds.getWidth());
        we->setAttribute ("h", w.bounds.getHeight());
        we->setAttribute ("caption", w.caption);
        we->setAttribute ("slot", w.slot);
        we->setAttribute ("slot2", w.slot2);
        we->setAttribute ("colour", juce::String ((juce::int64) w.colour));
        we->setAttribute ("textColour", juce::String ((juce::int64) w.textColour));
        we->setAttribute ("textSize", w.textSize);
        we->setAttribute ("style", w.style);
        we->setAttribute ("showValue", w.showValue);

        if (w.ticks)     we->setAttribute ("ticks", true);
        if (w.glow)      we->setAttribute ("glow", true);
        if (w.rounded)   we->setAttribute ("rounded", true);
        if (w.thickness) we->setAttribute ("thickness", w.thickness);
        if (w.theme.isNotEmpty()) we->setAttribute ("theme", w.theme);

        if (w.fontStyle)               we->setAttribute ("fontStyle", w.fontStyle);
        if (w.fontName.isNotEmpty())   we->setAttribute ("fontName", w.fontName);
        if (w.radius)                  we->setAttribute ("radius", w.radius);
        if (w.bgColour)                we->setAttribute ("bg", juce::String ((juce::int64) w.bgColour));
        if (w.borderColour)            we->setAttribute ("border", juce::String ((juce::int64) w.borderColour));
        if (w.borderWidth)             we->setAttribute ("borderWidth", w.borderWidth);
        if (w.shadow)                  we->setAttribute ("shadow", true);
        if (w.opacity != 100)          we->setAttribute ("opacity", w.opacity);
        if (w.rotation != 0)           we->setAttribute ("rotation", w.rotation);
        w.skin.toXml (*we);
        if (w.trackColour)             we->setAttribute ("track", juce::String ((juce::int64) w.trackColour));
        if (w.thumbColour)             we->setAttribute ("thumb", juce::String ((juce::int64) w.thumbColour));
        if (w.hoverColour)             we->setAttribute ("hover", juce::String ((juce::int64) w.hoverColour));
        if (w.activeColour)            we->setAttribute ("active", juce::String ((juce::int64) w.activeColour));
        if (w.valueFormat)             we->setAttribute ("valueFormat", w.valueFormat);
        if (w.unit.isNotEmpty())       we->setAttribute ("unit", w.unit);
        if (w.rangeLow != 0)           we->setAttribute ("rangeLow", w.rangeLow);
        if (w.rangeHigh != 100)        we->setAttribute ("rangeHigh", w.rangeHigh);
        if (w.valueCurve)              we->setAttribute ("valueCurve", w.valueCurve);
        if (w.name.isNotEmpty())       we->setAttribute ("name", w.name);
        if (w.locked)                  we->setAttribute ("locked", true);
        if (w.hidden)                  we->setAttribute ("hidden", true);
        if (w.group)                   we->setAttribute ("group", w.group);
        if (w.layerColour)             we->setAttribute ("layerColour", juce::String ((juce::int64) w.layerColour));
        if (w.page != 0)               we->setAttribute ("page", w.page);
        if (w.gotoPage >= 0)           we->setAttribute ("gotoPage", w.gotoPage);
        if (w.condMode)
        {
            we->setAttribute ("condMode", w.condMode);
            we->setAttribute ("condSlot", w.condSlot);
            we->setAttribute ("condLevel", w.condLevel);
        }

        we->setAttribute ("sv", kStyleVersion);
        if (w.type == WidgetType::button) { we->setAttribute ("btn", 2); if (w.momentary) we->setAttribute ("momentary", true); }

        if (w.items.isNotEmpty())  we->setAttribute ("items", w.items);
        if (w.image.isNotEmpty())  we->setAttribute ("image", w.image);

        we->setAttribute ("showLabel", w.showLabel);

        if (w.steps > 0)
            we->setAttribute ("steps", w.steps);

        if (w.stepNames.isNotEmpty())
            we->setAttribute ("stepNames", w.stepNames);

        if (w.type == WidgetType::levelMeter)
        {
            we->setAttribute ("vizInput", w.vizInput);
            we->setAttribute ("vizRange", w.vizRange);
            we->setAttribute ("meterMode", w.meterMode);
            we->setAttribute ("meterHold", w.meterHold);
        }

        if (w.type == WidgetType::visualizer)
        {
            we->setAttribute ("vizInput", w.vizInput);

            if (w.vizModule != 0)
                we->setAttribute ("vizModule", w.vizModule);

            we->setAttribute ("vizSpeed", w.vizSpeed);
            we->setAttribute ("vizSmoothing", w.vizSmoothing);
            we->setAttribute ("vizRange", w.vizRange);
        }

        if (w.type == WidgetType::pluginGui)
        {
            we->setAttribute ("guiNode", w.guiNode);
            we->setAttribute ("guiAspect", (double) w.guiAspect);
        }

        if (w.type == WidgetType::keyboard)
        {
            we->setAttribute ("keyLow", w.keyLow);
            we->setAttribute ("keyOctaves", w.keyOctaves);
            we->setAttribute ("keyLink", w.keyLink);
            we->setAttribute ("keyBar", w.keyBar);
        }

        w.icon.toXml (*we);
    }

    e->setAttribute ("hideLabels", panel.hideLabels);

    for (const auto& l : panel.links)
    {
        auto* le = e->createNewChildElement ("LINK");
        le->setAttribute ("driver", l.driver);
        le->setAttribute ("target", l.target);
        le->setAttribute ("option", l.option);
        le->setAttribute ("lo", (double) l.lo);
        le->setAttribute ("hi", (double) l.hi);
        le->setAttribute ("property", linkPropertyName (l.property));
        le->setAttribute ("value", l.value);
    }
}

inline PanelLayout panelFromXml (const juce::XmlElement* e)
{
    PanelLayout panel;
    std::map<int, WidgetType> oldStyles;   // widgets saved before the style lists were trimmed, by id
    std::vector<int> oldButtons;   // buttons saved before "momentary" became its own option

    if (e == nullptr)
        return panel;

    panel.width  = juce::jlimit (200, 4000, e->getIntAttribute ("width", 900));
    panel.height = juce::jlimit (150, 3000, e->getIntAttribute ("height", 520));
    panel.nextId = 1;
    panel.background = (juce::uint32) e->getStringAttribute ("background", "0").getLargeIntValue();
    panel.backgroundFit = juce::jlimit (0, 3, e->getIntAttribute ("backgroundFit", 0));
    panel.backgroundImage = e->getStringAttribute ("backgroundImage");
    panel.background2 = (juce::uint32) e->getStringAttribute ("background2", "0").getLargeIntValue();
    panel.gradientDirection = juce::jlimit (0, 3, e->getIntAttribute ("gradientDirection", 0));

    {
        auto split = [] (const juce::String& t) { std::vector<int> v; for (auto& a : juce::StringArray::fromTokens (t, ",", "")) if (a.isNotEmpty()) v.push_back (a.getIntValue()); return v; };
        panel.guidesX = split (e->getStringAttribute ("guidesX"));
        panel.guidesY = split (e->getStringAttribute ("guidesY"));
    }

    for (auto* pe : e->getChildWithTagNameIterator ("PAGE"))
    {
        PanelLayout::PageInfo pg;
        pg.name = pe->getStringAttribute ("name");
        pg.background = (juce::uint32) pe->getStringAttribute ("background", "0").getLargeIntValue();
        panel.pages.push_back (pg);
    }

    for (auto* g : e->getChildWithTagNameIterator ("GROUP"))
        panel.groupNames.emplace_back (g->getIntAttribute ("id"), g->getStringAttribute ("name"));

    for (auto* we : e->getChildWithTagNameIterator ("WIDGET"))
    {
        PanelWidget w;
        w.id = we->getIntAttribute ("id", 0);

        if (w.id <= 0)
            continue;

        w.type = widgetTypeFromName (we->getStringAttribute ("type"));
        w.bounds = { we->getIntAttribute ("x", 0), we->getIntAttribute ("y", 0),
                     juce::jmax (16, we->getIntAttribute ("w", 90)), juce::jmax (16, we->getIntAttribute ("h", 90)) };
        w.caption = we->getStringAttribute ("caption");
        w.slot = we->getIntAttribute ("slot", -1);
        w.slot2 = we->getIntAttribute ("slot2", -1);
        w.colour = (juce::uint32) we->getStringAttribute ("colour", "0").getLargeIntValue();
        w.textColour = (juce::uint32) we->getStringAttribute ("textColour", "0").getLargeIntValue();
        w.textSize = juce::jlimit (0, 96, we->getIntAttribute ("textSize", 0));
        w.style = juce::jlimit (0, 31, we->getIntAttribute ("style", 0));
        w.showValue = we->getBoolAttribute ("showValue", true);
        w.items = we->getStringAttribute ("items");
        w.image = we->getStringAttribute ("image");
        w.showLabel = we->getBoolAttribute ("showLabel", true);
        w.steps = juce::jlimit (0, 128, we->getIntAttribute ("steps", 0));
        w.stepNames = we->getStringAttribute ("stepNames");
        w.vizInput = we->getBoolAttribute ("vizInput", false);
        w.vizModule = we->getIntAttribute ("vizModule", 0);
        w.vizSpeed = juce::jlimit (0, 2, we->getIntAttribute ("vizSpeed", 1));
        w.vizSmoothing = juce::jlimit (0, 100, we->getIntAttribute ("vizSmoothing", 50));
        w.vizRange = juce::jlimit (24, 120, we->getIntAttribute ("vizRange", 72));
        w.meterMode = juce::jlimit (0, 4, we->getIntAttribute ("meterMode", 0));
        w.meterHold = we->getBoolAttribute ("meterHold", true);
        w.keyLow = juce::jlimit (0, 8, we->getIntAttribute ("keyLow", 4));
        w.keyOctaves = juce::jlimit (1, 7, we->getIntAttribute ("keyOctaves", 2));
        w.keyLink = we->getIntAttribute ("keyLink", 0);
        w.keyBar = we->getBoolAttribute ("keyBar", true);
        w.guiNode = we->getIntAttribute ("guiNode", 0);
        w.ticks = we->getBoolAttribute ("ticks", false);
        w.glow = we->getBoolAttribute ("glow", false);
        w.rounded = we->getBoolAttribute ("rounded", false);
        w.thickness = juce::jlimit (0, 3, we->getIntAttribute ("thickness", 0));
        w.theme = we->getStringAttribute ("theme");
        w.fontStyle = juce::jlimit (0, 3, we->getIntAttribute ("fontStyle", 0));
        w.fontName = we->getStringAttribute ("fontName");
        w.radius = juce::jlimit (0, 40, we->getIntAttribute ("radius", 0));
        w.bgColour = (juce::uint32) we->getStringAttribute ("bg", "0").getLargeIntValue();
        w.borderColour = (juce::uint32) we->getStringAttribute ("border", "0").getLargeIntValue();
        w.borderWidth = juce::jlimit (0, 12, we->getIntAttribute ("borderWidth", 0));
        w.shadow = we->getBoolAttribute ("shadow", false);
        w.opacity = juce::jlimit (10, 100, we->getIntAttribute ("opacity", 100));
        w.rotation = juce::jlimit (-180, 180, we->getIntAttribute ("rotation", 0));
        w.skin = SkinSpec::fromXml (*we);
        w.trackColour = (juce::uint32) we->getStringAttribute ("track", "0").getLargeIntValue();
        w.thumbColour = (juce::uint32) we->getStringAttribute ("thumb", "0").getLargeIntValue();
        w.hoverColour = (juce::uint32) we->getStringAttribute ("hover", "0").getLargeIntValue();
        w.activeColour = (juce::uint32) we->getStringAttribute ("active", "0").getLargeIntValue();
        w.valueFormat = juce::jlimit (0, 5, we->getIntAttribute ("valueFormat", 0));
        w.unit = we->getStringAttribute ("unit");
        w.rangeLow = juce::jlimit (0, 99, we->getIntAttribute ("rangeLow", 0));
        w.rangeHigh = juce::jlimit (w.rangeLow + 1, 100, we->getIntAttribute ("rangeHigh", 100));
        w.valueCurve = juce::jlimit (-100, 100, we->getIntAttribute ("valueCurve", 0));
        w.name = we->getStringAttribute ("name");
        w.locked = we->getBoolAttribute ("locked", false);
        w.hidden = we->getBoolAttribute ("hidden", false);
        w.group = we->getIntAttribute ("group", 0);
        w.layerColour = (juce::uint32) we->getStringAttribute ("layerColour", "0").getLargeIntValue();
        w.page = juce::jmax (-1, we->getIntAttribute ("page", 0));
        w.gotoPage = we->getIntAttribute ("gotoPage", -1);
        w.condMode = juce::jlimit (0, 4, we->getIntAttribute ("condMode", 0));
        w.condSlot = we->getIntAttribute ("condSlot", -1);
        w.condLevel = juce::jlimit (0, 100, we->getIntAttribute ("condLevel", 50));
        w.guiAspect = (float) we->getDoubleAttribute ("guiAspect", 0.0);
        w.icon = IconSpec::fromXml (*we);

        if (w.type == WidgetType::button)
        {
            if (we->hasAttribute ("btn"))
                w.momentary = we->getBoolAttribute ("momentary", false);
            else
            {
                upgradeOldButtonStyle (w.style, w.style, w.momentary);
                oldButtons.push_back (w.id);
            }
        }

        if (! we->hasAttribute ("sv") && (w.type == WidgetType::button || w.type == WidgetType::toggle
                                          || w.type == WidgetType::sliderV || w.type == WidgetType::sliderH))
        {
            w.style = upgradeStyleList (w.type, w.style);
            oldStyles[w.id] = w.type;
        }

        panel.nextId = juce::jmax (panel.nextId, w.id + 1);
        panel.widgets.push_back (std::move (w));
    }

    panel.hideLabels = e->getBoolAttribute ("hideLabels", false);

    for (auto* le : e->getChildWithTagNameIterator ("LINK"))
    {
        PanelLink l;
        l.driver = le->getIntAttribute ("driver");
        l.target = le->getIntAttribute ("target");
        l.option = le->getIntAttribute ("option");
        l.lo = (float) le->getDoubleAttribute ("lo", 0.0);
        l.hi = (float) le->getDoubleAttribute ("hi", 0.5);
        l.value = le->getStringAttribute ("value");

        for (auto p : { LinkProperty::visibility, LinkProperty::style, LinkProperty::colour,
                        LinkProperty::textColour, LinkProperty::caption, LinkProperty::source })
            if (le->getStringAttribute ("property") == linkPropertyName (p))
                l.property = p;

        if (l.property == LinkProperty::style && std::find (oldButtons.begin(), oldButtons.end(), l.target) != oldButtons.end())
        {
            bool unused = false;
            int converted = 0;
            upgradeOldButtonStyle (l.value.getIntValue(), converted, unused);
            l.value = juce::String (converted);
        }

        if (l.property == LinkProperty::style)
            if (auto it = oldStyles.find (l.target); it != oldStyles.end())
                l.value = juce::String (upgradeStyleList (it->second, l.value.getIntValue()));

        panel.links.push_back (std::move (l));
    }

    panel.nextId = juce::jmax (panel.nextId, e->getIntAttribute ("nextId", 1));
    return panel;
}
