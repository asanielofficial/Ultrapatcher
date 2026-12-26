#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Image skins for knobs, sliders and buttons. Two kinds:
//  - a filmstrip: one PNG holding every position as an equal-sized frame, stacked vertically or
//    side by side (the format KnobMan, JUCE and most plugin skins use);
//  - a rotating image: one picture turned by the value.
// The image is kept inside the preset as a base64 PNG.
struct SkinSpec
{
    juce::String image;
    int mode = 0;        // 0 none, 1 filmstrip, 2 rotating image
    int frames = 0;      // filmstrip: 0 works it out from the picture's shape
    int direction = 0;   // filmstrip: 0 automatic, 1 frames stacked vertically, 2 side by side
    int sweep = 270;     // rotating image: degrees from the lowest to the highest value

    bool isSet() const { return mode > 0 && image.isNotEmpty(); }

    bool operator== (const SkinSpec& o) const
    {
        return image == o.image && mode == o.mode && frames == o.frames && direction == o.direction && sweep == o.sweep;
    }

    void toXml (juce::XmlElement& e) const
    {
        if (mode == 0 && image.isEmpty())
            return;

        e.setAttribute ("skinMode", mode);
        e.setAttribute ("skinImage", image);

        if (frames)         e.setAttribute ("skinFrames", frames);
        if (direction)      e.setAttribute ("skinDir", direction);
        if (sweep != 270)   e.setAttribute ("skinSweep", sweep);
    }

    static SkinSpec fromXml (const juce::XmlElement& e)
    {
        SkinSpec s;
        s.mode = juce::jlimit (0, 2, e.getIntAttribute ("skinMode", 0));
        s.image = e.getStringAttribute ("skinImage");
        s.frames = juce::jlimit (0, 1024, e.getIntAttribute ("skinFrames", 0));
        s.direction = juce::jlimit (0, 2, e.getIntAttribute ("skinDir", 0));
        s.sweep = juce::jlimit (10, 360, e.getIntAttribute ("skinSweep", 270));
        return s;
    }
};

namespace skins
{
    struct Skin
    {
        juce::Image img;
        int mode = 0, frames = 1, sweep = 270;
        bool vertical = true;

        juce::Rectangle<int> frameRect (int index) const
        {
            const int n = juce::jmax (1, frames);
            index = juce::jlimit (0, n - 1, index);

            if (vertical)
            {
                const int h = img.getHeight() / n;
                return { 0, index * h, img.getWidth(), h };
            }

            const int w = img.getWidth() / n;
            return { index * w, 0, w, img.getHeight() };
        }
    };

    inline juce::Image decode (const juce::String& text)
    {
        juce::MemoryOutputStream bytes;

        if (text.isEmpty() || ! juce::Base64::convertFromBase64 (bytes, text))
            return {};

        return juce::ImageFileFormat::loadFrom (bytes.getData(), bytes.getDataSize());
    }

    // The frame count and direction of a filmstrip, from the picture's shape unless set by hand.
    inline void layoutOf (const SkinSpec& spec, int w, int h, int& frames, bool& vertical)
    {
        vertical = spec.direction == 1 || (spec.direction == 0 && h >= w);
        const int frame = juce::jmax (1, vertical ? w : h);
        frames = spec.frames > 0 ? spec.frames : juce::jmax (1, juce::roundToInt ((double) (vertical ? h : w) / (double) frame));
        frames = juce::jlimit (1, juce::jmax (1, vertical ? h : w), frames);
    }

    inline std::map<juce::String, std::shared_ptr<const Skin>>& registry()
    {
        static std::map<juce::String, std::shared_ptr<const Skin>> r;
        return r;
    }

    // Registers the skin and returns the key a component carries in its properties; empty for no skin.
    inline juce::String keyFor (const SkinSpec& spec)
    {
        if (! spec.isSet())
            return {};

        const auto key = juce::String (spec.image.hashCode64()) + "/" + juce::String (spec.mode) + "/" + juce::String (spec.frames)
                         + "/" + juce::String (spec.direction) + "/" + juce::String (spec.sweep);
        auto& reg = registry();

        if (reg.find (key) != reg.end())
            return key;

        auto s = std::make_shared<Skin>();
        s->img = decode (spec.image);

        if (s->img.isNull())
            return {};

        s->mode = spec.mode;
        s->sweep = spec.sweep;
        layoutOf (spec, s->img.getWidth(), s->img.getHeight(), s->frames, s->vertical);

        if (spec.mode == 2)
            s->frames = 1;

        reg[key] = s;
        return key;
    }

    inline std::shared_ptr<const Skin> find (const juce::String& key)
    {
        if (key.isEmpty())
            return {};

        const auto& reg = registry();
        const auto it = reg.find (key);
        return it == reg.end() ? nullptr : it->second;
    }

    inline std::shared_ptr<const Skin> find (const juce::Component& c)
    {
        return find (c.getProperties().getWithDefault ("skin", {}).toString());
    }

    // A knob or slider: the frame for this value, or the picture turned by it.
    inline void draw (juce::Graphics& g, juce::Rectangle<float> area, const Skin& s, float proportion)
    {
        proportion = juce::jlimit (0.0f, 1.0f, proportion);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

        if (s.mode == 2)
        {
            const float side = juce::jmin (area.getWidth(), area.getHeight());
            const float scale = side / (float) juce::jmax (s.img.getWidth(), s.img.getHeight());
            const auto centre = area.getCentre();
            const float angle = juce::degreesToRadians (((proportion - 0.5f) * (float) s.sweep));
            g.drawImageTransformed (s.img, juce::AffineTransform::scale (scale)
                                               .translated (centre.x - (float) s.img.getWidth() * scale * 0.5f,
                                                            centre.y - (float) s.img.getHeight() * scale * 0.5f)
                                               .rotated (angle, centre.x, centre.y));
            return;
        }

        const auto frame = s.frameRect (juce::roundToInt (proportion * (float) (s.frames - 1)));
        const auto dest = juce::RectanglePlacement (juce::RectanglePlacement::centred)
                              .appliedTo (frame.toFloat(), area).toNearestInt();
        g.drawImage (s.img, dest.getX(), dest.getY(), dest.getWidth(), dest.getHeight(),
                     frame.getX(), frame.getY(), frame.getWidth(), frame.getHeight());
    }

    // A slider whose picture is a moving cap: the rotating-image mode places it along the track.
    inline void drawThumb (juce::Graphics& g, juce::Rectangle<float> area, const Skin& s, float proportion, bool vertical)
    {
        if (s.mode != 2)
        {
            draw (g, area, s, proportion);
            return;
        }

        proportion = juce::jlimit (0.0f, 1.0f, proportion);
        const float side = juce::jmin (area.getWidth(), area.getHeight());
        const float along = vertical ? area.getBottom() - side * 0.5f - proportion * (area.getHeight() - side)
                                     : area.getX() + side * 0.5f + proportion * (area.getWidth() - side);
        const auto cap = vertical ? juce::Rectangle<float> (side, side).withCentre ({ area.getCentreX(), along })
                                  : juce::Rectangle<float> (side, side).withCentre ({ along, area.getCentreY() });
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (s.img, cap);
    }

    // Buttons: frame 0 off, 1 on, 2 pressed (when there are three or more), 3 on and pressed.
    inline void drawState (juce::Graphics& g, juce::Rectangle<float> area, const Skin& s, bool on, bool down)
    {
        int index = on ? 1 : 0;

        if (down && s.frames >= 3)
            index = (on && s.frames >= 4) ? 3 : 2;

        if (s.mode == 2)   // a single picture: dimmed when off
        {
            g.setOpacity (on || down ? 1.0f : 0.6f);
            draw (g, area, s, 0.5f);
            return;
        }

        draw (g, area, s, s.frames > 1 ? (float) juce::jmin (index, s.frames - 1) / (float) (s.frames - 1) : 0.0f);
    }

    //==========================================================================
    inline juce::String encode (const juce::File& file)
    {
        auto picture = juce::ImageFileFormat::loadFrom (file);

        if (picture.isNull())
            return {};

        // filmstrips are long; keep them whole unless they are enormous
        const int longest = juce::jmax (picture.getWidth(), picture.getHeight());

        if (longest > 8192)
            picture = picture.rescaled (juce::jmax (1, picture.getWidth() * 8192 / longest),
                                        juce::jmax (1, picture.getHeight() * 8192 / longest),
                                        juce::Graphics::highResamplingQuality);

        juce::MemoryOutputStream png;
        juce::PNGImageFormat().writeImageToStream (picture, png);
        return juce::Base64::toBase64 (png.getData(), png.getDataSize());
    }

    inline juce::String encode (const juce::Image& picture)
    {
        juce::MemoryOutputStream png;
        juce::PNGImageFormat().writeImageToStream (picture, png);
        return juce::Base64::toBase64 (png.getData(), png.getDataSize());
    }

    inline juce::File libraryFolder (const juce::File& dataFolder) { return dataFolder.getChildFile ("skins"); }

    //==========================================================================
    // Starter skins drawn on the spot, so there is something to try before you make your own.
    inline juce::StringArray sampleNames()
    {
        return { "Dial (64 frame filmstrip)", "LED ring (64 frames)", "Pointer (rotating image)",
                 "Fader (64 frames)", "Switch (2 frame filmstrip)" };
    }

    inline SkinSpec sample (int which)
    {
        SkinSpec spec;
        const int size = 64;

        auto strip = [size] (int frames, bool vertical, const std::function<void (juce::Graphics&, juce::Rectangle<float>, float)>& paint)
        {
            juce::Image img (juce::Image::ARGB, vertical ? size : size * frames, vertical ? size * frames : size, true);
            juce::Graphics g (img);

            for (int i = 0; i < frames; ++i)
            {
                const float p = frames > 1 ? (float) i / (float) (frames - 1) : 0.0f;
                juce::Rectangle<float> r (vertical ? 0.0f : (float) (i * size), vertical ? (float) (i * size) : 0.0f, (float) size, (float) size);
                juce::Graphics::ScopedSaveState state (g);
                g.reduceClipRegion (r.toNearestInt());
                paint (g, r, p);
            }

            return img;
        };

        auto dial = [] (juce::Graphics& g, juce::Rectangle<float> r, float p)
        {
            const auto c = r.getCentre();
            const float rad = r.getWidth() * 0.5f - 5.0f;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a6472), c.x, c.y - rad, juce::Colour (0xff20252c), c.x, c.y + rad, false));
            g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
            g.setColour (juce::Colour (0xff0c0f12));
            g.drawEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f, 1.5f);
            const float a = juce::degreesToRadians (-135.0f + p * 270.0f);
            g.setColour (juce::Colour (0xffffd166));
            g.drawLine (c.x + std::sin (a) * rad * 0.3f, c.y - std::cos (a) * rad * 0.3f,
                        c.x + std::sin (a) * rad * 0.85f, c.y - std::cos (a) * rad * 0.85f, 3.0f);
        };

        switch (which)
        {
            case 0:
                spec.mode = 1;
                spec.image = encode (strip (64, true, dial));
                break;

            case 1:
                spec.mode = 1;
                spec.image = encode (strip (64, true, [dial] (juce::Graphics& g, juce::Rectangle<float> r, float p)
                {
                    const auto c = r.getCentre();
                    const float rad = r.getWidth() * 0.5f - 4.0f;

                    for (int i = 0; i < 27; ++i)
                    {
                        const float a = juce::degreesToRadians (-135.0f + (float) i / 26.0f * 270.0f);
                        const bool lit = (float) i / 26.0f <= p + 0.001f;
                        g.setColour (lit ? juce::Colour (0xff46c37b) : juce::Colour (0xff2b3138));
                        g.fillEllipse (c.x + std::sin (a) * rad - 2.0f, c.y - std::cos (a) * rad - 2.0f, 4.0f, 4.0f);
                    }

                    juce::Graphics::ScopedSaveState s (g);
                    dial (g, r.reduced (9.0f), p);
                }));
                break;

            case 2:
            {
                spec.mode = 2;
                spec.sweep = 270;
                juce::Image img (juce::Image::ARGB, 128, 128, true);
                juce::Graphics g (img);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6b7686), 64.0f, 10.0f, juce::Colour (0xff1f242b), 64.0f, 118.0f, false));
                g.fillEllipse (8.0f, 8.0f, 112.0f, 112.0f);
                g.setColour (juce::Colour (0xffe5484d));
                g.fillRoundedRectangle (60.0f, 14.0f, 8.0f, 40.0f, 3.0f);
                spec.image = encode (img);
                break;
            }

            case 3:
                spec.mode = 1;
                spec.direction = 1;
                spec.image = encode (strip (64, true, [] (juce::Graphics& g, juce::Rectangle<float> r, float p)
                {
                    g.setColour (juce::Colour (0xff12161a));
                    g.fillRoundedRectangle (r.getCentreX() - 3.0f, r.getY() + 4.0f, 6.0f, r.getHeight() - 8.0f, 3.0f);
                    const float y = r.getBottom() - 12.0f - p * (r.getHeight() - 24.0f);
                    g.setColour (juce::Colour (0xffcbd2db));
                    g.fillRoundedRectangle (r.getCentreX() - 22.0f, y - 8.0f, 44.0f, 16.0f, 4.0f);
                    g.setColour (juce::Colour (0xff20252c));
                    g.fillRect (r.getCentreX() - 20.0f, y - 1.0f, 40.0f, 2.0f);
                }));
                break;

            default:
                spec.mode = 1;
                spec.image = encode (strip (2, false, [] (juce::Graphics& g, juce::Rectangle<float> r, float p)
                {
                    auto body = r.reduced (6.0f, 16.0f);
                    g.setColour (juce::Colour (0xff20252c));
                    g.fillRoundedRectangle (body, 8.0f);
                    g.setColour (p > 0.5f ? juce::Colour (0xff46c37b) : juce::Colour (0xff6b7686));
                    const float x = p > 0.5f ? body.getRight() - 20.0f : body.getX() + 4.0f;
                    g.fillEllipse (x, body.getY() + 2.0f, 16.0f, 16.0f);
                }));
                break;
        }

        return spec;
    }
}
