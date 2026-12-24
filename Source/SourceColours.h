#pragma once

#include "PluginProcessor.h"

// Each source has a colour wherever it appears: the knob's strip, the ring
// around a mapped parameter, the dot in the list. Knobs follow the rainbow
// (after Bitwig's soft controls); modulators use a separate set.
inline juce::Colour sourceColour (int slot)
{
    static const juce::Colour knobs[8] = { juce::Colour (0xffe5484d), juce::Colour (0xfff5a524), juce::Colour (0xffe6d84a),
                                           juce::Colour (0xff46c37b), juce::Colour (0xff35c1d6), juce::Colour (0xff4c8dff),
                                           juce::Colour (0xff6c5ce7), juce::Colour (0xffb35cf0) };
    static const juce::Colour mods[8]  = { juce::Colour (0xffff6ec7), juce::Colour (0xff7be0ad), juce::Colour (0xffffd166),
                                           juce::Colour (0xff8ecae6), juce::Colour (0xffc77dff), juce::Colour (0xffff9f68),
                                           juce::Colour (0xff6fe3e1), juce::Colour (0xffb8c0a8) };

    return UltrapatcherProcessor::isModSlot (slot) ? mods[UltrapatcherProcessor::modIndexOf (slot) % 8]
                                                   : knobs[juce::jmax (0, slot) % 8];
}

// The drag description a source puts on a drag, and how to read it back.
inline juce::var makeSourceDrag (int slot)   { return "src:" + juce::String (slot); }

inline int readSourceDrag (const juce::var& description)
{
    const auto text = description.toString();
    return text.startsWith ("src:") ? text.substring (4).getIntValue() : -1;
}

// A small image shown under the cursor while a source is dragged.
inline juce::ScaledImage makeSourceDragImage (const juce::String& name, juce::Colour colour)
{
    juce::Image image (juce::Image::ARGB, 130, 26, true);
    juce::Graphics g (image);
    g.setColour (colour.withAlpha (0.9f));
    g.fillRoundedRectangle (image.getBounds().toFloat().reduced (1.0f), 6.0f);
    g.setColour (juce::Colours::black);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText (name, image.getBounds().reduced (8, 0), juce::Justification::centredLeft, true);
    return juce::ScaledImage (image);
}

// A parameter dragged out of the Parameters list: "param:<node uid>:<index>".
inline juce::var makeParamDrag (NodeUid uid, int paramIndex)
{
    return "param:" + juce::String ((juce::int64) uid) + ":" + juce::String (paramIndex);
}

inline bool readParamDrag (const juce::var& description, NodeUid& uid, int& paramIndex)
{
    const auto text = description.toString();

    if (! text.startsWith ("param:"))
        return false;

    const auto parts = juce::StringArray::fromTokens (text.substring (6), ":", "");

    if (parts.size() != 2)
        return false;

    uid = (NodeUid) parts[0].getLargeIntValue();
    paramIndex = parts[1].getIntValue();
    return true;
}
