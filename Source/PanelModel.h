#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// The front panel: controls you place wherever you like and bind to the
// instance's sources. The patch lives on its own screen; the panel is what you
// play. It is part of the preset.
// New types go at the end: presets store the name, menus list them in this order.
enum class WidgetType { knob, sliderV, sliderH, button, xy, label, box, meter, toggle, dropdown, readout, image };

inline constexpr WidgetType kWidgetTypes[] = { WidgetType::knob, WidgetType::sliderV, WidgetType::sliderH, WidgetType::button,
                                               WidgetType::toggle, WidgetType::dropdown, WidgetType::xy, WidgetType::meter,
                                               WidgetType::readout, WidgetType::label, WidgetType::box, WidgetType::image };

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
    juce::String items;      // dropdown: the choices, separated by commas
    juce::String image;      // picture: a PNG as base64, kept inside the preset

    bool operator== (const PanelWidget& o) const { return bounds == o.bounds && sameContent (o) && id == o.id; }
    bool operator!= (const PanelWidget& o) const { return ! operator== (o); }

    // Everything except where it is.
    bool sameContent (const PanelWidget& o) const
    {
        return type == o.type && caption == o.caption && slot == o.slot && slot2 == o.slot2 && colour == o.colour
            && textColour == o.textColour && textSize == o.textSize && style == o.style && showValue == o.showValue
            && items == o.items && image == o.image;
    }
};

struct PanelLayout
{
    int width = 900, height = 520;
    int nextId = 1;
    std::vector<PanelWidget> widgets;   // back to front

    juce::uint32 background = 0;        // ARGB; 0 follows the theme
    juce::String backgroundImage;       // a PNG as base64
    int backgroundFit = 0;              // see pictureFitNames
};

inline juce::StringArray pictureFitNames() { return { "Fit", "Stretch", "Fill", "Tile" }; }

inline juce::StringArray widgetStyleNames (WidgetType t)
{
    switch (t)
    {
        case WidgetType::knob:    return { "Classic", "Arc", "Dot" };
        case WidgetType::sliderV:
        case WidgetType::sliderH: return { "Fader", "Bar" };
        case WidgetType::button:  return { "Toggle", "Momentary" };
        case WidgetType::label:   return { "Left", "Centred", "Right" };
        case WidgetType::box:     return { "Group", "Raised", "Sunken" };
        case WidgetType::readout: return { "Percent", "0 to 1" };
        case WidgetType::image:   return pictureFitNames();
        case WidgetType::xy:
        case WidgetType::meter:
        case WidgetType::toggle:
        case WidgetType::dropdown: break;
    }

    return {};
}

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
    }

    return { 90, 110 };
}

inline bool widgetHasSource (WidgetType t)
{
    return t != WidgetType::label && t != WidgetType::box && t != WidgetType::image;
}

// Meters and readouts only watch a source, so they can also follow a modulator.
inline bool widgetOnlyWatches (WidgetType t)   { return t == WidgetType::meter || t == WidgetType::readout; }
inline bool widgetIsInteractive (WidgetType t) { return widgetHasSource (t) && ! widgetOnlyWatches (t); }

inline void panelToXml (const PanelLayout& panel, juce::XmlElement& parent)
{
    auto* e = parent.createNewChildElement ("PANEL");
    e->setAttribute ("width", panel.width);
    e->setAttribute ("height", panel.height);
    e->setAttribute ("nextId", panel.nextId);
    e->setAttribute ("background", juce::String ((juce::int64) panel.background));
    e->setAttribute ("backgroundFit", panel.backgroundFit);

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

        if (w.items.isNotEmpty())  we->setAttribute ("items", w.items);
        if (w.image.isNotEmpty())  we->setAttribute ("image", w.image);
    }
}

inline PanelLayout panelFromXml (const juce::XmlElement* e)
{
    PanelLayout panel;

    if (e == nullptr)
        return panel;

    panel.width  = juce::jlimit (200, 4000, e->getIntAttribute ("width", 900));
    panel.height = juce::jlimit (150, 3000, e->getIntAttribute ("height", 520));
    panel.nextId = 1;
    panel.background = (juce::uint32) e->getStringAttribute ("background", "0").getLargeIntValue();
    panel.backgroundFit = juce::jlimit (0, 3, e->getIntAttribute ("backgroundFit", 0));
    panel.backgroundImage = e->getStringAttribute ("backgroundImage");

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
        w.style = juce::jlimit (0, 3, we->getIntAttribute ("style", 0));
        w.showValue = we->getBoolAttribute ("showValue", true);
        w.items = we->getStringAttribute ("items");
        w.image = we->getStringAttribute ("image");
        panel.nextId = juce::jmax (panel.nextId, w.id + 1);
        panel.widgets.push_back (std::move (w));
    }

    panel.nextId = juce::jmax (panel.nextId, e->getIntAttribute ("nextId", 1));
    return panel;
}
