#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Icons for panel controls and macro knobs: a built-in set drawn for audio work,
// and the user's own SVG or PNG files.

// Which icon something carries, and how it is shown.
struct IconSpec
{
    juce::String name;       // a built-in id, or the name of an imported icon; empty means none
    juce::String data;       // an imported icon's file as base64, so presets carry it with them
    juce::uint32 colour = 0; // ARGB; 0 follows the text (built in) or keeps its own colours (imported)
    int size = 0;            // pixels; 0 is automatic
    int place = 0;           // 0 left of the text, 1 above it, 2 instead of it

    bool isSet() const { return name.isNotEmpty(); }

    bool operator== (const IconSpec& o) const
    {
        return name == o.name && data == o.data && colour == o.colour && size == o.size && place == o.place;
    }

    void toXml (juce::XmlElement& e) const
    {
        if (! isSet())
            return;

        e.setAttribute ("icon", name);
        e.setAttribute ("iconColour", juce::String ((juce::int64) colour));
        e.setAttribute ("iconSize", size);
        e.setAttribute ("iconPlace", place);

        if (data.isNotEmpty())
            e.setAttribute ("iconData", data);
    }

    static IconSpec fromXml (const juce::XmlElement& e)
    {
        IconSpec s;
        s.name = e.getStringAttribute ("icon");
        s.data = e.getStringAttribute ("iconData");
        s.colour = (juce::uint32) e.getStringAttribute ("iconColour", "0").getLargeIntValue();
        s.size = juce::jlimit (0, 128, e.getIntAttribute ("iconSize", 0));
        s.place = juce::jlimit (0, 2, e.getIntAttribute ("iconPlace", 0));
        return s;
    }
};

namespace icons
{
    struct BuiltIn
    {
        const char* name;
        const char* group;
        const char* stroke;   // SVG path data on a 24 x 24 grid, drawn as 2 px lines
        const char* fill;     // the same, filled
    };

    inline const std::vector<BuiltIn>& library()
    {
        static const std::vector<BuiltIn> all = {
            // waves
            { "sine", "Waves", "M2 12 C5 2 9 2 12 12 C15 22 19 22 22 12", "" },
            { "square", "Waves", "M2 17 V7 H12 V17 H22 V7", "" },
            { "saw", "Waves", "M2 17 L12 7 V17 L22 7 V17", "" },
            { "triangle", "Waves", "M2 12 L7 5 L17 19 L22 12", "" },
            { "pulse", "Waves", "M2 17 H7 V6 H11 V17 H22", "" },
            { "noise", "Waves", "M2 12 L4 8 L6 16 L8 5 L10 14 L12 10 L14 19 L16 7 L18 15 L20 9 L22 12", "" },
            { "random", "Waves", "M2 14 H6 V7 H10 V18 H14 V10 H18 V15 H22", "" },
            { "audio", "Waves", "M3 10 V14 M7 6 V18 M11 3 V21 M15 8 V16 M19 11 V13", "" },

            // filters and curves
            { "lowpass", "Filters", "M2 8 H11 C15 8 16 12 20 20", "" },
            { "highpass", "Filters", "M4 20 C8 12 9 8 13 8 H22", "" },
            { "bandpass", "Filters", "M3 20 C8 18 9 6 12 6 C15 6 16 18 21 20", "" },
            { "notch", "Filters", "M2 7 H8 C11 7 11 19 12 19 C13 19 13 7 16 7 H22", "" },
            { "bell", "Filters", "M2 16 H7 C10 16 10 7 12 7 C14 7 14 16 17 16 H22", "" },
            { "shelf", "Filters", "M2 17 H8 C12 17 12 7 16 7 H22", "" },
            { "envelope", "Filters", "M3 20 L7 4 L11 12 H17 L21 20", "" },
            { "attack", "Filters", "M3 20 C5 8 12 5 21 4", "" },
            { "decay", "Filters", "M3 4 C5 15 12 19 21 20", "" },

            // effects
            { "reverb", "Effects", "M4 12 A2 2 0 0 1 4 12.1 M8 8 A6 6 0 0 1 8 16 M12 5 A10 10 0 0 1 12 19 M16 3 A13 13 0 0 1 16 21", "" },
            { "delay", "Effects", "M4 4 V20 M10 7 V17 M16 10 V14 M21 11 V13", "" },
            { "chorus", "Effects", "M2 9 C5 3 9 3 12 9 C15 15 19 15 22 9 M2 15 C5 9 9 9 12 15 C15 21 19 21 22 15", "" },
            { "distortion", "Effects", "M2 12 L5 5 H9 L15 19 H19 L22 12", "" },
            { "compressor", "Effects", "M3 21 L12 12 L21 8 M3 3 V21 H21", "" },
            { "limiter", "Effects", "M3 21 L13 8 H21 M3 3 V21 H21", "" },
            { "gate", "Effects", "M3 21 H11 V12 L21 4 M3 3 V21", "" },
            { "pitch", "Effects", "M7 20 V5 M3 9 L7 5 L11 9 M17 4 V19 M13 15 L17 19 L21 15", "" },
            { "width", "Effects", "M3 12 H21 M7 8 L3 12 L7 16 M17 8 L21 12 L17 16 M12 5 V19", "" },
            { "mix", "Effects", "M9 6 A6 6 0 1 0 9 18 A6 6 0 1 0 9 6 M15 6 A6 6 0 1 0 15 18 A6 6 0 1 0 15 6", "" },
            { "feedback", "Effects", "M5 12 A7 7 0 1 1 12 19 H5 M8 16 L5 19 L8 22", "" },

            // mixing
            { "volume", "Mix", "M15 9 A4 4 0 0 1 15 15 M18 6 A8 8 0 0 1 18 18", "M3 9 H7 L12 4 V20 L7 15 H3 Z" },
            { "mute", "Mix", "M16 9 L22 15 M22 9 L16 15", "M3 9 H7 L12 4 V20 L7 15 H3 Z" },
            { "headphones", "Mix", "M4 15 V12 A8 8 0 0 1 20 12 V15", "M3 14 H8 V21 H3 Z M16 14 H21 V21 H16 Z" },
            { "microphone", "Mix", "M5 11 A7 7 0 0 0 19 11 M12 18 V22 M8 22 H16", "M12 2 C10 2 9 3 9 5 V11 C9 13 10 14 12 14 C14 14 15 13 15 11 V5 C15 3 14 2 12 2 Z" },
            { "faders", "Mix", "M5 3 V21 M12 3 V21 M19 3 V21", "M2 14 H8 V17 H2 Z M9 6 H15 V9 H9 Z M16 11 H22 V14 H16 Z" },
            { "knob", "Mix", "M12 3 A9 9 0 1 0 12 21 A9 9 0 1 0 12 3 M12 12 L17 7", "" },
            { "meter", "Mix", "M3 18 A10 10 0 0 1 21 18 M12 18 L16 10", "" },
            { "pan", "Mix", "M4 18 A9 9 0 0 1 20 18 M12 18 V9", "M2 20 H6 V22 H2 Z M18 20 H22 V22 H18 Z" },

            // instruments
            { "keyboard", "Instruments", "M2 5 H22 V19 H2 Z M7 13 V19 M12 13 V19 M17 13 V19", "M6 5 H9 V13 H6 Z M11 5 H14 V13 H11 Z M16 5 H19 V13 H16 Z" },
            { "note", "Instruments", "M10 18 V4 L19 2 V15", "M7 15 A3 3 0 1 0 7 21 A3 3 0 1 0 7 15 Z M16 12 A3 3 0 1 0 16 18 A3 3 0 1 0 16 12 Z" },
            { "drum", "Instruments", "M3 9 C3 6 21 6 21 9 C21 12 3 12 3 9 V17 C3 20 21 20 21 17 V9", "" },
            { "guitar", "Instruments", "M13 11 L20 4 M18 3 L21 6 M11 9 C8 9 9 12 6 13 C2 14 3 19 5 20 C7 22 11 22 11 18 C12 15 15 16 15 13 C15 11 13 9 11 9", "" },
            { "midi", "Instruments", "M12 3 A9 9 0 1 0 12 21 A9 9 0 1 0 12 3", "M6 11 H8 V13 H6 Z M16 11 H18 V13 H16 Z M8 15 H10 V17 H8 Z M14 15 H16 V17 H14 Z M11 16 H13 V18 H11 Z" },

            // transport and time
            { "play", "Transport", "", "M6 4 L20 12 L6 20 Z" },
            { "stop", "Transport", "", "M5 5 H19 V19 H5 Z" },
            { "pause", "Transport", "", "M6 4 H10 V20 H6 Z M14 4 H18 V20 H14 Z" },
            { "record", "Transport", "", "M12 4 A8 8 0 1 0 12 20 A8 8 0 1 0 12 4 Z" },
            { "loop", "Transport", "M4 11 V9 A3 3 0 0 1 7 6 H20 M17 3 L20 6 L17 9 M20 13 V15 A3 3 0 0 1 17 18 H4 M7 15 L4 18 L7 21", "" },
            { "clock", "Transport", "M12 3 A9 9 0 1 0 12 21 A9 9 0 1 0 12 3 M12 7 V12 L16 14", "" },
            { "metronome", "Transport", "M8 3 H16 L20 21 H4 Z M12 16 L18 7", "" },
            { "power", "Transport", "M12 3 V12 M7 6 A8 8 0 1 0 17 6", "" },

            // arrows and shapes
            { "up", "Shapes", "M12 20 V4 M5 11 L12 4 L19 11", "" },
            { "down", "Shapes", "M12 4 V20 M5 13 L12 20 L19 13", "" },
            { "left", "Shapes", "M20 12 H4 M11 5 L4 12 L11 19", "" },
            { "right", "Shapes", "M4 12 H20 M13 5 L20 12 L13 19", "" },
            { "plus", "Shapes", "M12 4 V20 M4 12 H20", "" },
            { "minus", "Shapes", "M4 12 H20", "" },
            { "check", "Shapes", "M4 13 L9 18 L20 6", "" },
            { "cross", "Shapes", "M5 5 L19 19 M19 5 L5 19", "" },
            { "star", "Shapes", "", "M12 2 L15 9 L22 9.5 L16.5 14 L18.5 21 L12 17 L5.5 21 L7.5 14 L2 9.5 L9 9 Z" },
            { "heart", "Shapes", "", "M12 21 C5 15 2 12 2 8 C2 3 9 2 12 7 C15 2 22 3 22 8 C22 12 19 15 12 21 Z" },
            { "bolt", "Shapes", "", "M13 2 L4 14 H11 L10 22 L20 9 H13 Z" },
            { "sun", "Shapes", "M12 2 V5 M12 19 V22 M2 12 H5 M19 12 H22 M5 5 L7 7 M17 17 L19 19 M19 5 L17 7 M7 17 L5 19", "M12 7 A5 5 0 1 0 12 17 A5 5 0 1 0 12 7 Z" },
            { "moon", "Shapes", "", "M15 3 C9 4 6 8 6 12 C6 17 11 22 17 20 C12 18 11 15 11 12 C11 8 12 5 15 3 Z" },
            { "eye", "Shapes", "M2 12 C7 4 17 4 22 12 C17 20 7 20 2 12 Z", "M12 9 A3 3 0 1 0 12 15 A3 3 0 1 0 12 9 Z" },
            // interface (the toolbar uses these)
            { "undo", "Interface", "M9 14 L4 9 L9 4 M4 9 H15 A5.5 5.5 0 0 1 15 20 H9", "" },
            { "redo", "Interface", "M15 14 L20 9 L15 4 M20 9 H9 A5.5 5.5 0 0 0 9 20 H15", "" },
            { "history", "Interface", "M3 12 A9 9 0 1 0 6 5.5 M3 4 V9 H8 M12 7 V12 L15 14", "" },
            { "search", "Interface", "M10 3 A7 7 0 1 0 10 17 A7 7 0 1 0 10 3 M15 15 L21 21", "" },
            { "trash", "Interface", "M4 7 H20 M9 7 V4 H15 V7 M6 7 L7 21 H17 L18 7 M10 11 V17 M14 11 V17", "" },
            { "update", "Interface", "M12 3 V15 M7 10 L12 15 L17 10 M5 20 H19", "" },
            { "book", "Interface", "M5 4 H19 V20 H5 Z M9 4 V20 M12 9 H16 M12 13 H16", "" },
            { "folder", "Interface", "M3 6 H10 L12 8 H21 V19 H3 Z", "" },
            { "pin", "Interface", "M9 3 H15 L14 10 L18 13 H6 L10 10 Z M12 13 V21", "" },
            { "node", "Interface", "M4 4 H20 V20 H4 Z M12 8 V16 M8 12 H16", "" },
            { "save", "Interface", "M4 4 H17 L20 7 V20 H4 Z M8 4 V9 H15 V4 M8 20 V14 H16 V20", "" },
            { "gear", "Interface", "M12 8 A4 4 0 1 0 12 16 A4 4 0 1 0 12 8 M12 2 V5 M12 19 V22 M2 12 H5 M19 12 H22 M5 5 L7 7 M17 17 L19 19 M19 5 L17 7 M7 17 L5 19", "" },
            { "patcher", "Interface", "M3 5 H9 V10 H3 Z M15 14 H21 V19 H15 Z M9 8 C13 8 11 16 15 16", "" },
            { "rack", "Interface", "M4 4 H20 V8 H4 Z M4 10 H20 V14 H4 Z M4 16 H20 V20 H4 Z M7 6 H9 M7 12 H9 M7 18 H9", "" },
            { "panel", "Interface", "M4 4 H20 V20 H4 Z M9 9 A2 2 0 1 0 9 13 A2 2 0 1 0 9 9 M16 7 V17", "" },
            { "dots", "Interface", "", "M5 10 A2 2 0 1 0 5 14 A2 2 0 1 0 5 10 Z M12 10 A2 2 0 1 0 12 14 A2 2 0 1 0 12 10 Z M19 10 A2 2 0 1 0 19 14 A2 2 0 1 0 19 10 Z" },
            { "plugin", "Interface", "M9 3 V7 M15 3 V7 M6 7 H18 V13 A6 6 0 0 1 6 13 Z M12 19 V22", "" },
            { "list", "Interface", "M4 6 H20 M4 12 H20 M4 18 H20", "" },
            { "open", "Interface", "M3 7 V19 H18 L21 11 H7 L4 19 M3 7 H9 L11 9 H18 V11", "" },
        };

        return all;
    }

    inline const BuiltIn* findBuiltIn (const juce::String& name)
    {
        for (const auto& b : library())
            if (name == b.name)
                return &b;

        return nullptr;
    }

    // An imported file's bytes as something drawable: SVG or any image JUCE reads.
    inline std::unique_ptr<juce::Drawable> decode (const juce::String& base64)
    {
        juce::MemoryOutputStream bytes;

        if (base64.isEmpty() || ! juce::Base64::convertFromBase64 (bytes, base64))
            return {};

        // handles both pictures and SVG
        return juce::Drawable::createFromImageData (bytes.getData(), bytes.getDataSize());
    }

    // Reads an SVG or picture file into the form presets store, or returns empty.
    inline juce::String encodeFile (const juce::File& file)
    {
        if (file.hasFileExtension ("svg"))
        {
            if (file.getSize() > 200 * 1024)
                return {};

            const auto text = file.loadFileAsString();
            const auto data = juce::Base64::toBase64 (text.toRawUTF8(), text.getNumBytesAsUTF8());
            return decode (data) != nullptr ? data : juce::String();
        }

        auto image = juce::ImageFileFormat::loadFrom (file);

        if (image.isNull())
            return {};

        const int longest = juce::jmax (image.getWidth(), image.getHeight());

        if (longest > 128)
            image = image.rescaled (juce::jmax (1, image.getWidth() * 128 / longest),
                                    juce::jmax (1, image.getHeight() * 128 / longest),
                                    juce::Graphics::highResamplingQuality);

        juce::MemoryOutputStream png;
        juce::PNGImageFormat().writeImageToStream (image, png);
        return juce::Base64::toBase64 (png.getData(), png.getDataSize());
    }

    // Decoded imported icons. The editor window holds this, so the drawables are
    // freed while JUCE is still running.
    struct Cache
    {
        std::map<juce::int64, std::unique_ptr<juce::Drawable>> drawables;
    };

    // Draws an icon inside a square of the given area. Imported icons are decoded
    // once and cached.
    inline void draw (juce::Graphics& g, const IconSpec& spec, juce::Rectangle<float> area, juce::Colour textColour)
    {
        const float side = juce::jmin (area.getWidth(), area.getHeight());

        if (! spec.isSet() || side < 1.0f)
            return;

        area = area.withSizeKeepingCentre (side, side);

        if (spec.data.isEmpty())
        {
            const auto* b = findBuiltIn (spec.name);

            if (b == nullptr)
                return;

            const auto scale = juce::AffineTransform::scale (side / 24.0f).translated (area.getX(), area.getY());
            g.setColour (spec.colour != 0 ? juce::Colour (spec.colour) : textColour);

            if (*b->fill != 0)
                g.fillPath (juce::Drawable::parseSVGPath (b->fill), scale);

            if (*b->stroke != 0)
            {
                auto path = juce::Drawable::parseSVGPath (b->stroke);
                path.applyTransform (scale);
                g.strokePath (path, juce::PathStrokeType (juce::jmax (1.2f, side / 12.0f), juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
            }

            return;
        }

        juce::SharedResourcePointer<Cache> shared;   // message thread only
        auto& cache = shared->drawables;
        const auto key = spec.data.hashCode64();
        auto found = cache.find (key);

        if (found == cache.end())
        {
            if (cache.size() > 200)
                cache.clear();

            found = cache.emplace (key, decode (spec.data)).first;
        }

        auto* drawable = found->second.get();

        if (drawable == nullptr)
            return;

        if (spec.colour == 0)
        {
            drawable->drawWithin (g, area, juce::RectanglePlacement::centred, 1.0f);
            return;
        }

        // tinted: its shape, filled with the chosen colour
        const int pixels = juce::jlimit (8, 256, juce::roundToInt (side * 2.0f));
        juce::Image shape (juce::Image::ARGB, pixels, pixels, true);

        {
            juce::Graphics sg (shape);
            drawable->drawWithin (sg, shape.getBounds().toFloat(), juce::RectanglePlacement::centred, 1.0f);
        }

        g.setColour (juce::Colour (spec.colour));
        g.drawImage (shape, area, juce::RectanglePlacement::centred, true);
    }

    inline int heightFor (const IconSpec& spec, int fallback) { return spec.size > 0 ? spec.size : fallback; }

    // An icon with its text, arranged as the icon asks. An empty text leaves the
    // icon alone in the middle.
    inline void drawWithText (juce::Graphics& g, const IconSpec& spec, const juce::String& text,
                              juce::Rectangle<int> area, const juce::Font& font, juce::Colour textColour,
                              juce::Justification justification)
    {
        g.setFont (font);

        if (! spec.isSet())
        {
            g.setColour (textColour);
            g.drawText (text, area, justification, true);
            return;
        }

        const int textHeight = juce::roundToInt (font.getHeight()) + 3;

        if (spec.place == 2 || text.isEmpty())
        {
            const int side = juce::jmin (area.getWidth(), area.getHeight(),
                                         heightFor (spec, juce::jmax (16, textHeight)));
            draw (g, spec, justification.appliedToRectangle (juce::Rectangle<int> (side, side), area).toFloat(), textColour);
            return;
        }

        if (spec.place == 1)
        {
            const int side = juce::jmax (8, juce::jmin (heightFor (spec, 18), area.getHeight() - textHeight, area.getWidth()));
            auto block = area.withSizeKeepingCentre (area.getWidth(), juce::jmin (area.getHeight(), side + textHeight));
            draw (g, spec, block.removeFromTop (side).toFloat(), textColour);
            g.setColour (textColour);
            g.drawText (text, block, juce::Justification::centred, true);
            return;
        }

        const int side = juce::jmin (heightFor (spec, textHeight), area.getHeight());
        const int textWidth = juce::jmin (juce::GlyphArrangement::getStringWidthInt (font, text) + 2,
                                          juce::jmax (0, area.getWidth() - side - 5));
        auto block = justification.appliedToRectangle (juce::Rectangle<int> (side + 5 + textWidth, area.getHeight()), area);
        draw (g, spec, block.removeFromLeft (side).toFloat(), textColour);
        block.removeFromLeft (5);
        g.setColour (textColour);
        g.drawText (text, block, juce::Justification::centredLeft, true);
    }
}
