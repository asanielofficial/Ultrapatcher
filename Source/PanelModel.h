#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// The front panel: controls you place wherever you like and bind to the
// instance's sources. The patch lives on its own screen; the panel is what you
// play. It is part of the preset.
enum class WidgetType { knob, sliderV, sliderH, button, xy, label, box, meter };

struct PanelWidget
{
    int id = 0;
    WidgetType type = WidgetType::knob;
    juce::Rectangle<int> bounds { 20, 20, 90, 110 };
    juce::String caption;
    int slot = -1;           // the source: a knob (0..127); a meter may also read a modulator (128..135)
    int slot2 = -1;          // XY pad: the vertical axis
    juce::uint32 colour = 0; // ARGB; 0 follows the source's colour
};

struct PanelLayout
{
    int width = 900, height = 520;
    int nextId = 1;
    std::vector<PanelWidget> widgets;   // back to front
};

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
    }

    return "knob";
}

inline WidgetType widgetTypeFromName (const juce::String& name)
{
    for (auto t : { WidgetType::knob, WidgetType::sliderV, WidgetType::sliderH, WidgetType::button,
                    WidgetType::xy, WidgetType::label, WidgetType::box, WidgetType::meter })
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
    }

    return { 90, 110 };
}

inline bool widgetHasSource (WidgetType t)    { return t != WidgetType::label && t != WidgetType::box; }
inline bool widgetIsInteractive (WidgetType t) { return widgetHasSource (t) && t != WidgetType::meter; }

inline void panelToXml (const PanelLayout& panel, juce::XmlElement& parent)
{
    auto* e = parent.createNewChildElement ("PANEL");
    e->setAttribute ("width", panel.width);
    e->setAttribute ("height", panel.height);
    e->setAttribute ("nextId", panel.nextId);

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
        panel.nextId = juce::jmax (panel.nextId, w.id + 1);
        panel.widgets.push_back (std::move (w));
    }

    panel.nextId = juce::jmax (panel.nextId, e->getIntAttribute ("nextId", 1));
    return panel;
}
