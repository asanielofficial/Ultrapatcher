#include "BuiltInViews.h"
#include "PanelView.h"
#include "SourceColours.h"
#include "Visualizer.h"
#include "LevelMeter.h"
#include "ModulatorView.h"
#include "LookDetails.h"
#include <optional>
#include "LinkEditor.h"
#include "Theme.h"
#include "MacroLookEditor.h"
#include "MidiLearnUi.h"

namespace
{
    constexpr int kHandle = 14;

    // A control can set its own typeface and weight; its text is drawn while this is set (see WidgetView::paint).
    struct FontOverride { juce::String name; int style = 0; };
    FontOverride& fontOverride() { static FontOverride o; return o; }

    juce::Font fontOf (float h, int style = juce::Font::plain)
    {
        const auto& o = fontOverride();
        const int flags = style | ((o.style & 1) != 0 ? juce::Font::bold : 0) | ((o.style & 2) != 0 ? juce::Font::italic : 0);
        auto options = juce::FontOptions (h, flags);

        if (o.name.isNotEmpty())
            options = options.withName (o.name);

        return juce::Font (options);
    }

    // Pictures live in the preset as base64 PNGs.
    juce::Image decodePicture (const juce::String& text)
    {
        juce::MemoryOutputStream bytes;

        if (text.isEmpty() || ! juce::Base64::convertFromBase64 (bytes, text))
            return {};

        return juce::ImageFileFormat::loadFrom (bytes.getData(), bytes.getDataSize());
    }

    // Large pictures are scaled down so presets and host projects stay small.
    juce::String encodePicture (const juce::File& file)
    {
        auto picture = juce::ImageFileFormat::loadFrom (file);

        if (picture.isNull())
            return {};

        const int longest = juce::jmax (picture.getWidth(), picture.getHeight());

        if (longest > 1600)
            picture = picture.rescaled (juce::jmax (1, picture.getWidth() * 1600 / longest),
                                        juce::jmax (1, picture.getHeight() * 1600 / longest),
                                        juce::Graphics::highResamplingQuality);

        juce::MemoryOutputStream png;
        juce::PNGImageFormat().writeImageToStream (picture, png);
        return juce::Base64::toBase64 (png.getData(), png.getDataSize());
    }

    // fit: 0 fit, 1 stretch, 2 fill and crop, 3 tile
    void drawPicture (juce::Graphics& g, const juce::Image& picture, juce::Rectangle<int> area, int fit)
    {
        const juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area);
        g.setOpacity (1.0f);

        if (fit == 3)
        {
            g.setTiledImageFill (picture, area.getX(), area.getY(), 1.0f);
            g.fillRect (area);
            return;
        }

        g.drawImage (picture, area.toFloat(), fit == 0 ? juce::RectanglePlacement (juce::RectanglePlacement::centred)
                                              : fit == 1 ? juce::RectanglePlacement (juce::RectanglePlacement::stretchToFit)
                                                         : juce::RectanglePlacement (juce::RectanglePlacement::fillDestination));
    }

    // What the shared options and the control's size ask of a drawn control.
    struct LookState
    {
        juce::Colour accent = juce::Colours::orange;
        bool glow = false, rounded = false;
        float scale = 1.0f;
    };

    // The fill of a field: square and sunken, or rounded when asked.
    void drawField (juce::Graphics& g, juce::Rectangle<int> r, bool rounded, float scale)
    {
        const auto& p = theme::pal();

        if (! rounded)
        {
            theme::field (g, r);
            return;
        }

        const float radius = juce::jmax (4.0f, 6.0f * scale);
        g.setColour (p.window);
        g.fillRoundedRectangle (r.toFloat(), radius);
        g.setColour (p.border);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), radius, 1.0f);
    }

    // A tick of paper-thin text colour, for the cheap looks.
    juce::Colour softInk() { return theme::pal().text.withAlpha (0.55f); }

    // An on/off switch with its caption beside it.
    class SwitchButton : public juce::Button
    {
    public:
        SwitchButton() : juce::Button ({}) { setClickingTogglesState (true); }

        juce::Colour onColour, textColour;
        float textSize = 13.0f;
        IconSpec icon;
        int look = 0;               // 0 switch, 1 pill, 2 checkbox, 3 radio, 5 rocker, 6 flat
        LookState state;
        juce::String skinKey;       // a picture skin: frame 0 off, 1 on

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            paintBody (g, over, down);

            // optional tints for the pointer being over the control, and for it being on or pressed
            const auto hover = juce::Colour ((juce::uint32) (int) getProperties().getWithDefault ("hoverTint", 0));
            const auto active = juce::Colour ((juce::uint32) (int) getProperties().getWithDefault ("activeTint", 0));
            const auto bounds = getLocalBounds().toFloat().reduced (1.0f);

            if (! active.isTransparent() && (getToggleState() || down))
            {
                g.setColour (active.withAlpha (0.35f));
                g.fillRoundedRectangle (bounds, 6.0f);
            }

            if (! hover.isTransparent() && over && ! down)
            {
                g.setColour (hover.withAlpha (0.3f));
                g.fillRoundedRectangle (bounds, 6.0f);
            }
        }

        void paintBody (juce::Graphics& g, bool over, bool down)
        {
            const auto& p = theme::pal();
            const float alpha = isEnabled() ? 1.0f : 0.5f;
            const bool on = getToggleState();

            if (const auto skin = skins::find (skinKey))
            {
                auto picture = getLocalBounds().toFloat();
                const bool hasText = getButtonText().isNotEmpty();
                auto caption = hasText ? picture.removeFromBottom (juce::jmin (18.0f, picture.getHeight() * 0.3f)) : juce::Rectangle<float>();
                g.setOpacity (alpha);
                skins::drawState (g, picture, *skin, on, down);

                if (hasText)
                {
                    g.setColour (p.text.withMultipliedAlpha (alpha));
                    g.setFont (fontOf (textSize));
                    g.drawText (getButtonText(), caption.toNearestInt(), juce::Justification::centred, true);
                }

                return;
            }

            const auto accent = onColour.withMultipliedAlpha (alpha);
            auto area = getLocalBounds().reduced (2);
            const bool hasText = getButtonText().isNotEmpty() || icon.isSet();
            const float unit = look == 1 || look == 0 || look == 6 ? 2.0f : look == 5 ? 1.2f : 1.0f;   // control width in heights
            // The control fills the box; a caption sits beside it, or underneath when the box is taller than wide.
            const bool stacked = hasText && area.getHeight() > area.getWidth();
            const float wide = (float) area.getWidth() * (hasText && ! stacked ? 0.45f : 1.0f) / unit;
            const float tall = (float) area.getHeight() * (stacked ? 0.6f : 1.0f);
            const int height = juce::jmax (8, juce::roundToInt (juce::jmin (wide, tall)));
            juce::Rectangle<int> below;

            if (stacked)
            {
                below = area.withTrimmedTop (height + 2);
                area = area.removeFromTop (height).withSizeKeepingCentre (juce::roundToInt ((float) height * unit), height);
            }
            else if (! hasText)
            {
                area = area.withSizeKeepingCentre (juce::roundToInt ((float) height * unit), height);
            }

            const float sc = (float) height / 22.0f;
            const int pad = juce::jmax (2, juce::roundToInt (2.0f * sc));
            const bool glow = on && state.glow;

            switch (look)
            {
                case 1:   // pill
                {
                    auto track = area.removeFromLeft (juce::jmin (area.getWidth(), height * 2)).withSizeKeepingCentre (height * 2, height).toFloat();

                    if (glow)
                        looks::halo (g, track, accent, false, sc * 0.5f);

                    if (on)
                        looks::surface (g, track, false, accent, false, false, track.getHeight() * 0.5f);
                    else
                        looks::well (g, track, false, track.getHeight() * 0.5f);

                    const float d = track.getHeight() - (float) pad * 2.0f;
                    looks::surface (g, juce::Rectangle<float> (d, d).withPosition (on ? track.getRight() - d - (float) pad : track.getX() + (float) pad, track.getY() + (float) pad),
                                    true, juce::Colour(), false, over);
                    break;
                }

                case 2:   // checkbox
                {
                    const auto box = area.removeFromLeft (height).withSizeKeepingCentre (height, height);
                    drawField (g, box, state.rounded, sc);

                    if (on)
                    {
                        if (glow)
                            looks::halo (g, box.toFloat(), accent, false, sc * 0.4f);

                        g.setColour (accent);
                        g.fillRoundedRectangle (box.toFloat().reduced (3.0f), state.rounded ? 3.0f : 0.0f);
                        juce::Path tick;
                        const auto b = box.toFloat();
                        tick.startNewSubPath (b.getX() + b.getWidth() * 0.26f, b.getCentreY());
                        tick.lineTo (b.getX() + b.getWidth() * 0.44f, b.getY() + b.getHeight() * 0.7f);
                        tick.lineTo (b.getX() + b.getWidth() * 0.76f, b.getY() + b.getHeight() * 0.3f);
                        g.setColour (theme::blackOrWhiteOn (accent));
                        g.strokePath (tick, juce::PathStrokeType (juce::jmax (1.5f, height * 0.11f)));
                    }

                    break;
                }

                case 3:   // radio
                {
                    const float d = (float) height;
                    const auto dot = juce::Rectangle<float> (d, d).withCentre ({ (float) area.getX() + (float) height * 0.5f, (float) area.getCentreY() });
                    area.removeFromLeft (height);
                    looks::well (g, dot, true);

                    if (over)
                    {
                        g.setColour (accent.withAlpha (0.8f));
                        g.drawEllipse (dot.reduced (0.5f), juce::jmax (1.2f, 1.5f * sc));
                    }

                    if (on)
                    {
                        if (glow)
                            looks::halo (g, dot.reduced (d * 0.25f), accent, true, sc * 0.4f);

                        looks::lamp (g, dot.reduced (d * 0.22f), accent, true);
                    }

                    break;
                }

                case 5:   // rocker
                {
                    const auto body = area.removeFromLeft (juce::jmin (area.getWidth(), juce::roundToInt ((float) height * 1.2f)))
                                          .withSizeKeepingCentre (juce::roundToInt ((float) height * 1.2f), height);
                    drawField (g, body, state.rounded, sc);
                    auto paddle = body.reduced (pad);
                    paddle = on ? paddle.removeFromTop (paddle.getHeight() * 55 / 100) : paddle.removeFromBottom (paddle.getHeight() * 55 / 100);

                    if (glow)
                        looks::halo (g, paddle.toFloat(), accent, false, sc * 0.3f);

                    classic::raised (g, paddle, false, over);
                    g.setColour (on ? accent : p.text.withAlpha (0.35f));
                    g.fillEllipse (juce::Rectangle<float> (height * 0.2f, height * 0.2f).withCentre (paddle.toFloat().getCentre()));
                    break;
                }

                case 6:   // flat
                {
                    const auto track = area.removeFromLeft (juce::jmin (area.getWidth(), height * 2)).withSizeKeepingCentre (height * 2, height).toFloat();

                    if (glow)
                        looks::halo (g, track, accent, false, sc * 0.4f);

                    const float r = state.rounded ? 4.0f * sc : 0.0f;
                    g.setColour (on ? accent : p.window.brighter (0.12f));
                    g.fillRoundedRectangle (track, r);
                    const float d = track.getHeight() - (float) pad * 2.0f;
                    g.setColour (on ? theme::blackOrWhiteOn (accent) : p.text.withAlpha (0.7f));
                    g.fillRoundedRectangle (juce::Rectangle<float> (d, d).withPosition (on ? track.getRight() - d - (float) pad : track.getX() + (float) pad, track.getY() + (float) pad), r * 0.6f);
                    break;
                }

                default:  // the classic sunken track with a raised thumb
                {
                    auto track = area.removeFromLeft (juce::jmin (area.getWidth(), height * 2)).withSizeKeepingCentre (height * 2, height);

                    if (glow)
                        looks::halo (g, track.toFloat(), accent, false, sc * 0.4f);

                    drawField (g, track, state.rounded, sc);

                    if (on)
                    {
                        g.setColour (accent);
                        g.fillRect (track.reduced (2));
                    }

                    auto thumb = track.reduced (2);
                    thumb = on ? thumb.removeFromRight (height - 2) : thumb.removeFromLeft (height - 2);
                    classic::raised (g, thumb, false, over);
                    break;
                }
            }

            if (stacked)
                icons::drawWithText (g, icon, getButtonText(), below, fontOf (textSize), textColour.withMultipliedAlpha (alpha), juce::Justification::centredTop);
            else
                icons::drawWithText (g, icon, getButtonText(), area.withTrimmedLeft (juce::roundToInt (8.0f * sc)), fontOf (textSize),
                                     textColour.withMultipliedAlpha (alpha), juce::Justification::centredLeft);
        }
    };

    // A push button whose face can carry an icon, and which has a few looks of its own.
    class IconButton : public juce::TextButton
    {
    public:
        IconSpec icon;
        juce::String text;
        float textSize = 13.0f;
        int look = 0;               // 0 the theme's button, 1 flat, 2 pill, 3 outline, 4 lamp
        LookState state;
        juce::String skinKey;       // a picture skin (frames: off, on, pressed, on and pressed)

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            paintBody (g, over, down);

            // optional tints for the pointer being over the control, and for it being on or pressed
            const auto hover = juce::Colour ((juce::uint32) (int) getProperties().getWithDefault ("hoverTint", 0));
            const auto active = juce::Colour ((juce::uint32) (int) getProperties().getWithDefault ("activeTint", 0));
            const auto bounds = getLocalBounds().toFloat().reduced (1.0f);

            if (! active.isTransparent() && (getToggleState() || down))
            {
                g.setColour (active.withAlpha (0.35f));
                g.fillRoundedRectangle (bounds, 6.0f);
            }

            if (! hover.isTransparent() && over && ! down)
            {
                g.setColour (hover.withAlpha (0.3f));
                g.fillRoundedRectangle (bounds, 6.0f);
            }
        }

        void paintBody (juce::Graphics& g, bool over, bool down)
        {
            if (const auto skin = skins::find (skinKey))
            {
                g.setOpacity (isEnabled() ? 1.0f : 0.5f);
                skins::drawState (g, getLocalBounds().toFloat(), *skin, getToggleState(), down);

                if (text.isNotEmpty() && ! icon.isSet())
                {
                    g.setColour (findColour (getToggleState() ? textColourOnId : textColourOffId));
                    g.setFont (fontOf (textSize));
                    g.drawText (text, getLocalBounds().reduced (4, 2), juce::Justification::centred, true);
                }

                return;
            }

            if (look == 0)
            {
                if (! icon.isSet())
                {
                    juce::TextButton::paintButton (g, over, down);
                    return;
                }

                getLookAndFeel().drawButtonBackground (g, *this, findColour (getToggleState() ? buttonOnColourId : buttonColourId),
                                                       over, down);
                const auto colour = findColour (getToggleState() ? textColourOnId : textColourOffId)
                                        .withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f);
                icons::drawWithText (g, icon, text, getLocalBounds().reduced (6, 4), fontOf (textSize), colour,
                                     juce::Justification::centred);
                return;
            }

            const auto& p = theme::pal();
            const float alpha = isEnabled() ? 1.0f : 0.5f;
            const bool on = getToggleState() || down;
            const auto accent = (isColourSpecified (buttonOnColourId) ? findColour (buttonOnColourId) : p.selection).withMultipliedAlpha (alpha);
            // a glow is drawn outside the shape, so leave it room inside the box
            const float room = state.glow ? juce::jmin ((float) getHeight() * 0.18f, 4.4f * state.scale) : 0.0f;
            const auto whole = getLocalBounds().toFloat().reduced (1.5f + room);
            const float radius = look == 2 ? whole.getHeight() * 0.5f : state.rounded ? juce::jmin (whole.getHeight() * 0.3f, 12.0f * state.scale) : 0.0f;
            auto content = getLocalBounds().reduced (juce::roundToInt (6.0f * state.scale), 2);
            juce::Colour ink = p.text;

            if (on && state.glow && look != 4)
                looks::halo (g, whole, accent, false, state.scale * 0.5f);

            switch (look)
            {
                case 1:   // flat: a plain colour, whatever the theme
                {
                    auto face = on ? accent : p.face;

                    if (over && ! on)
                        face = face.brighter (0.12f);

                    g.setColour (face.withMultipliedAlpha (alpha));
                    g.fillRoundedRectangle (whole, radius);
                    ink = theme::readableOn (p.text, face, 4.5f);
                    break;
                }

                case 2:   // pill: the theme's button surface, fully rounded
                {
                    auto face = on ? accent : p.buttonTop;
                    looks::surface (g, whole, false, on ? accent.withMultipliedAlpha (alpha) : juce::Colour(), on, over, whole.getHeight() * 0.5f);
                    ink = theme::readableOn (p.text, face, 4.5f);
                    break;
                }

                case 3:   // outline
                {
                    const float line = juce::jmax (1.5f, 2.0f * state.scale);
                    g.setColour (on ? accent.withAlpha (0.22f * alpha) : (over ? p.face.withAlpha (0.4f) : juce::Colours::transparentBlack));
                    g.fillRoundedRectangle (whole, radius);
                    g.setColour (on ? accent : p.text.withAlpha (0.45f * alpha));
                    g.drawRoundedRectangle (whole.reduced (line * 0.5f), radius, line);
                    ink = on ? theme::readableOn (accent, p.face, 3.0f) : p.text;
                    break;
                }

                case 4:   // lamp
                {
                    drawField (g, getLocalBounds(), state.rounded, state.scale);
                    const float d = juce::jmin (whole.getHeight() * 0.5f, (float) getWidth() * 0.4f);
                    const auto dot = juce::Rectangle<float> (d, d).withCentre ({ (float) getLocalBounds().getX() + d + 6.0f * state.scale, whole.getCentreY() });
                    content.removeFromLeft (juce::roundToInt (d * 2.0f + 8.0f * state.scale));

                    if (on && state.glow)
                        looks::halo (g, dot, accent, true, state.scale * 0.6f);

                    looks::lamp (g, dot, accent, on);
                    ink = p.text;
                    break;
                }
            }

            icons::drawWithText (g, icon, text, content, fontOf (textSize), ink.withMultipliedAlpha (alpha), juce::Justification::centred);
        }
    };

    // A choice from a list, drawn as a flat menu, a row of buttons, a stepper or a list.
    class ChoiceView : public juce::Component
    {
    public:
        enum Mode { flat, segmented, stepper, list };

        Mode mode = flat;
        juce::StringArray items;
        LookState state;
        juce::Colour textColour;
        float textSize = 13.0f;
        std::function<void (int)> onChange;

        void setIndex (int i)
        {
            index = juce::jlimit (0, juce::jmax (0, items.size() - 1), i);
            repaint();
        }

        int getIndex() const { return index; }

        void paint (juce::Graphics& g) override
        {
            const auto& p = theme::pal();
            const float alpha = isEnabled() ? 1.0f : 0.5f;
            const auto ink = textColour.withMultipliedAlpha (alpha);
            const auto accent = state.accent.withMultipliedAlpha (alpha);
            const auto font = fontOf (textSize);
            const auto all = getLocalBounds();

            switch (mode)
            {
                case flat:
                {
                    drawField (g, all, state.rounded, state.scale);
                    g.setColour (ink);
                    g.setFont (font);
                    g.drawText (items[index], all.reduced (juce::roundToInt (8.0f * state.scale), 0).withTrimmedRight (all.getHeight()),
                                juce::Justification::centredLeft, true);
                    juce::Path chevron;
                    const auto c = juce::Rectangle<float> ((float) all.getRight() - (float) all.getHeight(), (float) all.getY(), (float) all.getHeight(), (float) all.getHeight()).getCentre();
                    const float s = (float) all.getHeight() * 0.14f;
                    chevron.startNewSubPath (c.x - s * 1.6f, c.y - s * 0.8f);
                    chevron.lineTo (c.x, c.y + s * 0.8f);
                    chevron.lineTo (c.x + s * 1.6f, c.y - s * 0.8f);
                    g.setColour (accent);
                    g.strokePath (chevron, juce::PathStrokeType (juce::jmax (1.5f, s * 0.7f)));
                    break;
                }

                case segmented:
                {
                    const int n = juce::jmax (1, items.size());
                    const bool across = all.getWidth() >= all.getHeight();
                    const float radius = state.rounded ? juce::jmin (12.0f * state.scale, (float) juce::jmin (all.getWidth(), all.getHeight()) * 0.3f) : 0.0f;
                    const auto whole = all.toFloat().reduced (1.0f);
                    g.setColour (p.window);
                    g.fillRoundedRectangle (whole, radius);

                    for (int i = 0; i < n; ++i)
                    {
                        auto cell = across ? juce::Rectangle<float> (whole.getX() + whole.getWidth() * (float) i / (float) n, whole.getY(), whole.getWidth() / (float) n, whole.getHeight())
                                           : juce::Rectangle<float> (whole.getX(), whole.getY() + whole.getHeight() * (float) i / (float) n, whole.getWidth(), whole.getHeight() / (float) n);
                        const bool sel = i == index;

                        if (sel)
                        {
                            if (state.glow)
                                looks::halo (g, cell.reduced (2.0f), accent, false, state.scale * 0.3f);

                            g.setColour (accent);
                            g.fillRoundedRectangle (cell.reduced (2.0f), juce::jmax (0.0f, radius - 2.0f));
                        }

                        g.setColour (sel ? theme::blackOrWhiteOn (accent) : ink);
                        g.setFont (font);
                        g.drawFittedText (items[i], cell.toNearestInt().reduced (2, 0), juce::Justification::centred, 1);
                    }

                    g.setColour (p.border);
                    g.drawRoundedRectangle (whole, radius, 1.0f);
                    break;
                }

                case stepper:
                {
                    drawField (g, all, state.rounded, state.scale);
                    const int arrow = juce::jmin (all.getHeight(), all.getWidth() / 3);

                    for (int side = 0; side < 2; ++side)
                    {
                        const auto zone = side == 0 ? all.withWidth (arrow) : all.withLeft (all.getRight() - arrow);
                        const bool usable = side == 0 ? index > 0 : index < items.size() - 1;
                        const auto c = zone.toFloat().getCentre();
                        const float s = (float) arrow * 0.16f;
                        juce::Path tri;
                        const float dir = side == 0 ? -1.0f : 1.0f;
                        tri.addTriangle (c.x + dir * s, c.y, c.x - dir * s, c.y - s * 1.4f, c.x - dir * s, c.y + s * 1.4f);
                        g.setColour (usable ? accent : p.text.withAlpha (0.2f));
                        g.fillPath (tri);
                    }

                    g.setColour (ink);
                    g.setFont (font);
                    g.drawText (items[index], all.withTrimmedLeft (arrow).withTrimmedRight (arrow), juce::Justification::centred, true);
                    break;
                }

                case list:
                {
                    const int n = juce::jmax (1, items.size());
                    const float row = juce::jlimit (16.0f, juce::jmax (16.0f, 34.0f * state.scale), (float) all.getHeight() / (float) n);

                    for (int i = 0; i < items.size(); ++i)
                    {
                        const auto cell = juce::Rectangle<float> ((float) all.getX(), (float) all.getY() + row * (float) i, (float) all.getWidth(), row);
                        const float d = juce::jmin (row * 0.55f, 18.0f * state.scale + 4.0f);
                        const auto dot = juce::Rectangle<float> (d, d).withCentre ({ cell.getX() + d * 0.5f + 4.0f, cell.getCentreY() });
                        g.setColour (p.window);
                        g.fillEllipse (dot);
                        g.setColour (i == index ? accent : p.border);
                        g.drawEllipse (dot.reduced (0.5f), 1.4f);

                        if (i == index)
                        {
                            if (state.glow)
                                looks::halo (g, dot.reduced (d * 0.25f), accent, true, state.scale * 0.4f);

                            g.setColour (accent);
                            g.fillEllipse (dot.reduced (d * 0.26f));
                        }

                        g.setColour (ink);
                        g.setFont (font);
                        g.drawText (items[i], cell.withTrimmedLeft (d + 10.0f).toNearestInt(), juce::Justification::centredLeft, true);
                    }

                    break;
                }
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! isEnabled() || items.isEmpty() || e.mouseWasDraggedSinceMouseDown())
                return;

            const auto all = getLocalBounds();
            const int n = items.size();
            int next = index;

            switch (mode)
            {
                case flat:
                {
                    juce::PopupMenu menu;

                    for (int i = 0; i < n; ++i)
                        menu.addItem (i + 1, items[i], true, i == index);

                    juce::Component::SafePointer<ChoiceView> safe (this);
                    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                                        [safe] (int result) { if (safe != nullptr && result > 0) safe->choose (result - 1); });
                    return;
                }

                case segmented:
                    next = all.getWidth() >= all.getHeight() ? e.x * n / juce::jmax (1, all.getWidth()) : e.y * n / juce::jmax (1, all.getHeight());
                    break;

                case stepper:
                {
                    const int arrow = juce::jmin (all.getHeight(), all.getWidth() / 3);

                    if (e.x < arrow)                    next = index - 1;
                    else if (e.x > all.getRight() - arrow) next = index + 1;
                    else return;

                    break;
                }

                case list:
                {
                    const float row = juce::jlimit (16.0f, juce::jmax (16.0f, 34.0f * state.scale), (float) all.getHeight() / (float) n);
                    next = (int) ((float) e.y / row);
                    break;
                }
            }

            choose (next);
        }

    private:
        void choose (int i)
        {
            i = juce::jlimit (0, items.size() - 1, i);

            if (i == index)
                return;

            index = i;
            repaint();

            if (onChange)
                onChange (index);
        }

        int index = 0;
    };

    // A control's caption, with its icon if it has one.
    class CaptionView : public juce::Component
    {
    public:
        IconSpec icon;
        juce::String text;
        juce::Colour colour;
        float textSize = 13.0f;

        void paint (juce::Graphics& g) override
        {
            icons::drawWithText (g, icon, text, getLocalBounds(), fontOf (textSize), colour, juce::Justification::centred);
        }
    };
}

//==============================================================================
// A pad with two axes, each bound to a knob.
class XYPad : public juce::Component
{
public:
    XYPad (UltrapatcherProcessor& p, int slotX, int slotY, juce::Colour c) : proc (p), sx (slotX), sy (slotY), colour (c)
    {
        if (auto* px = proc.getPoolParameter (sx))
            ax = std::make_unique<juce::ParameterAttachment> (*px, [this] (float) { repaint(); });

        if (auto* py = proc.getPoolParameter (sy))
            ay = std::make_unique<juce::ParameterAttachment> (*py, [this] (float) { repaint(); });
    }

    // Style 0 classic, 1 crosshair, 2 grid, 3 dot, 4 target, 5 minimal.
    void configure (int newStyle, bool newGlow, bool newRounded, float newThick)
    {
        style = newStyle;
        glow = newGlow;
        rounded = newRounded;
        thick = newThick;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& p = theme::pal();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const float size = juce::jmin (r.getWidth(), r.getHeight());
        const float thumb = thumbSize();
        const float line = juce::jmax (1.0f, size / 200.0f * thick);

        if (style == 5)
        {
            g.setColour (p.border);
            g.drawRoundedRectangle (r, rounded ? size * 0.06f : 0.0f, 1.0f);
        }
        else if (rounded)
        {
            g.setColour (p.window);
            g.fillRoundedRectangle (r, size * 0.06f);
            g.setColour (p.border);
            g.drawRoundedRectangle (r.reduced (0.5f), size * 0.06f, 1.0f);
        }
        else
        {
            theme::field (g, getLocalBounds());
        }

        if (style == 0 || style == 2)
        {
            const int cells = style == 0 ? 4 : 8;
            g.setColour (p.text.withAlpha (style == 0 ? 0.1f : 0.13f));

            for (int i = 1; i < cells; ++i)
            {
                g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / (float) cells), r.getY(), r.getBottom());
                g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / (float) cells), r.getX(), r.getRight());
            }
        }

        const auto travel = r.reduced (margin());
        const float x = travel.getX() + travel.getWidth() * value (sx);
        const float y = travel.getBottom() - travel.getHeight() * value (sy);
        const juce::Point<float> at (x, y);

        if (style == 4)
        {
            for (int i = 3; i >= 1; --i)
            {
                g.setColour (colour.withAlpha (0.1f + 0.05f * (float) (4 - i)));
                g.drawEllipse (juce::Rectangle<float> (thumb * (float) i * 2.4f, thumb * (float) i * 2.4f).withCentre (at), line);
            }
        }

        if (style != 3 && style != 4)
        {
            g.setColour (colour.withAlpha (style == 1 ? 0.8f : 0.45f));
            g.drawLine (x, r.getY(), x, r.getBottom(), style == 1 ? line * 1.6f : line);
            g.drawLine (r.getX(), y, r.getRight(), y, style == 1 ? line * 1.6f : line);
        }

        const float d = style == 1 ? thumb : style == 5 ? thumb * 0.75f : thumb * 2.0f;
        const auto dot = juce::Rectangle<float> (d, d).withCentre (at);

        if (glow)
            looks::halo (g, dot, colour, true, size / 200.0f);

        if (style == 1)
        {
            g.setColour (colour);
            g.drawEllipse (dot, line * 1.6f);
            return;
        }

        g.setColour (colour);
        g.fillEllipse (dot);

        if (style != 5)
        {
            g.setColour (p.text.withAlpha (0.8f));
            g.drawEllipse (dot, juce::jmax (1.0f, line * 1.2f));
        }
    }

    void setColourOfThumb (juce::Colour c) { colour = c; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int s : { sx, sy })
            if (auto* p = proc.getPoolParameter (s))
                p->beginChangeGesture();

        set (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override { set (e); }

    void mouseUp (const juce::MouseEvent&) override
    {
        for (int s : { sx, sy })
            if (auto* p = proc.getPoolParameter (s))
                p->endChangeGesture();
    }

private:
    float value (int slot) const { return UltrapatcherProcessor::isMacroSlot (slot) ? proc.getSourceValue (slot) : 0.5f; }

    // The handle is about 8% of the pad, whatever size the pad is.
    float thumbSize() const { return juce::jlimit (5.0f, 40.0f, (float) juce::jmin (getWidth(), getHeight()) * 0.04f); }
    float margin() const { return thumbSize() * 1.1f + 1.0f; }

    void set (const juce::MouseEvent& e)
    {
        const float m = margin() + 1.0f;
        const float px = juce::jlimit (0.0f, 1.0f, ((float) e.x - m) / juce::jmax (1.0f, (float) getWidth() - 2.0f * m));
        const float py = juce::jlimit (0.0f, 1.0f, 1.0f - ((float) e.y - m) / juce::jmax (1.0f, (float) getHeight() - 2.0f * m));

        if (auto* p = proc.getPoolParameter (sx)) p->setValueNotifyingHost (px);
        if (auto* p = proc.getPoolParameter (sy)) p->setValueNotifyingHost (py);
        repaint();
    }

    UltrapatcherProcessor& proc;
    int sx, sy;
    juce::Colour colour;
    int style = 0;
    bool glow = false, rounded = false;
    float thick = 1.0f;
    std::unique_ptr<juce::ParameterAttachment> ax, ay;
};

//==============================================================================
// A hosted plugin's own editor, scaled to fit the control and clipped to it.
// A plugin has one editor at a time: this one takes it whenever nothing else
// (a floating window) has it, and gives it back when asked.
class PluginGuiHolder : public juce::Component
{
public:
    PluginGuiHolder (UltrapatcherProcessor& p, NodeUid n) : proc (p), uid (n) {}
    ~PluginGuiHolder() override { release(); }

    bool isAttached() const { return editor != nullptr; }

    // The shape of the plugin's own window (width / height), or 0 if it is not open here.
    float getNativeAspect() const { return editor != nullptr ? (float) nativeW / (float) nativeH : 0.0f; }

    // Opens the plugin's editor for a moment just to learn its shape. 0 if it cannot be asked
    // (no editor of its own, or another window has it: the panel then learns it later).
    static float probeAspect (UltrapatcherProcessor& proc, NodeUid uid)
    {
        auto* node = uid != 0 ? proc.getNodeProcessor (uid) : nullptr;

        if (node == nullptr || ! node->hasEditor() || node->getActiveEditor() != nullptr)
            return 0.0f;

        std::unique_ptr<juce::AudioProcessorEditor> probe (node->createEditorAndMakeActive());
        return probe != nullptr && probe->getHeight() > 0 ? (float) probe->getWidth() / (float) probe->getHeight() : 0.0f;
    }

    // The box that keeps the width and takes the plugin's shape, and still fits the panel.
    static juce::Rectangle<int> fitBoxToAspect (juce::Rectangle<int> b, float aspect, int panelW, int panelH)
    {
        if (aspect <= 0.0f)
            return b;

        int w = juce::jmax (16, b.getWidth());
        int h = juce::jmax (16, juce::roundToInt ((float) w / aspect));

        if (b.getY() + h > panelH)
        {
            h = juce::jmax (16, panelH - b.getY());
            w = juce::jmax (16, juce::roundToInt ((float) h * aspect));
        }

        if (b.getX() + w > panelW)
        {
            w = juce::jmax (16, panelW - b.getX());
            h = juce::jmax (16, juce::roundToInt ((float) w / aspect));
        }

        return { b.getX(), b.getY(), w, h };
    }

    // Called from the control's timer. Shows the editor only while it can be seen.
    void sync (bool wanted)
    {
        auto* node = uid != 0 ? proc.getNodeProcessor (uid) : nullptr;

        if (! wanted || node == nullptr)
        {
            release();
            return;
        }

        if (editor == nullptr && node->getActiveEditor() == nullptr)
        {
            editor.reset (node->hasEditor() ? node->createEditorAndMakeActive()
                                            : new juce::GenericAudioProcessorEditor (*node));

            if (editor != nullptr)
            {
                editor->getProperties().set ("inPanel", true);
                nativeW = juce::jmax (1, editor->getWidth());
                nativeH = juce::jmax (1, editor->getHeight());
                addAndMakeVisible (*editor);
                fit();
            }
        }
    }

    void release()
    {
        editor.reset();
    }

    void resized() override { fit(); }

private:
    void fit()
    {
        if (editor == nullptr || getWidth() <= 0 || getHeight() <= 0)
            return;

        // a flexible editor (the native modules) lays itself out to the box, at full size
        if ((bool) editor->getProperties().getWithDefault ("flexible", false))
        {
            editor->setScaleFactor (1.0f);
            editor->setBounds (getLocalBounds());
            return;
        }

        // never larger than the plugin draws itself: a bigger box just has margin
        const float scale = juce::jlimit (0.1f, 4.0f, juce::jmin ((float) getWidth() / (float) nativeW,
                                                                   (float) getHeight() / (float) nativeH));
        editor->setScaleFactor (scale);

        // whatever it ended up as, centre it; what still does not fit is clipped
        const auto b = editor->getBoundsInParent();
        editor->setTopLeftPosition (editor->getX() + (getWidth() - b.getWidth()) / 2 - b.getX(),
                                    editor->getY() + (getHeight() - b.getHeight()) / 2 - b.getY());
    }

    UltrapatcherProcessor& proc;
    NodeUid uid;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    int nativeW = 1, nativeH = 1;
};

//==============================================================================
// One panel control. In play mode it hosts a real JUCE control bound to its
// knob; in edit mode it is only drawn, and the PanelContent handles the mouse.
class WidgetView : public juce::Component
{
public:
    WidgetView (UltrapatcherProcessor& p, const PanelWidget& w) : proc (p), widget (w)
    {
        refreshTheme();
        rebuildChildren();
        setBounds (w.bounds);
        applyFade();
        addMouseListener (this, true);   // right-click on a finished panel control: MIDI learn
    }

    // This view listens to its children (above), which would also pass their mouse wheel turns up to the
    // scroll view around it. A knob or slider that takes the wheel keeps it; anything else scrolls as before.
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (! editing && dynamic_cast<juce::Slider*> (e.originalComponent) != nullptr)
            return;

        juce::Component::mouseWheelMove (e, wheel);
    }

    // A control bound to a macro offers MIDI learn from the finished panel too.
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (editing || ! e.mods.isPopupMenu() || ! UltrapatcherProcessor::isMacroSlot (widget.slot))
            return;

        juce::PopupMenu menu;
        const int slot = widget.slot;
        addMidiMenuItems (menu, proc, slot, 20);
        juce::Component::SafePointer<WidgetView> safe (this);
        auto& p = proc;
        const auto anchor = getScreenBounds();

        menu.showMenuAsync (juce::PopupMenu::Options(), [safe, &p, slot, anchor] (int result)
        {
            if (safe != nullptr && result >= 20 && result <= 22)
                handleMidiMenu (p, slot, result, 20, anchor);
        });
    }

    void update (const PanelWidget& w)
    {
        const bool rebuild = ! widget.sameContent (w);
        widget = w;
        refreshTheme();

        if (rebuild)
            rebuildChildren();

        setBounds (w.bounds);
        applyFade();
        repaint();
    }

    void setEditing (bool shouldEdit)
    {
        editing = shouldEdit;
        setInterceptsMouseClicks (false, ! editing);
        applyFade();
        repaint();
    }

    // Opacity, and what a hidden control does: gone in the finished panel, faint while designing.
    void applyFade()
    {
        if (widget.rotation != 0)
            setTransform (juce::AffineTransform::rotation (juce::degreesToRadians ((float) widget.rotation),
                                                           (float) widget.bounds.getCentreX(), (float) widget.bounds.getCentreY()));
        else if (! getTransform().isIdentity())
            setTransform ({});

        setAlpha ((float) widget.opacity / 100.0f * ((widget.hidden || condHidden) && editing ? 0.35f : 1.0f));
        const bool show = shouldShow();

        if (show != wasShown)
        {
            wasShown = show;
            setVisible (show);
        }
    }

    bool onThisPage() const { return widget.page < 0 || widget.page == proc.getPanelPage(); }
    bool shouldShow() const { return onThisPage() && ((! widget.hidden && ! condHidden) || editing); }
    void pageChanged() { applyFade(); }

    // Conditional visibility follows a macro or modulator while the panel is in use.
    void updateCondition()
    {
        bool hide = false;

        if (widget.condMode != 0 && widget.condSlot >= 0)
        {
            const float v = proc.getSourceValue (widget.condSlot);
            const float level = (float) widget.condLevel / 100.0f;

            switch (widget.condMode)
            {
                case 1: hide = ! (v > level); break;
                case 2: hide = ! (v < level); break;
                case 3: hide = ! (v > 0.5f); break;
                case 4: hide = ! (v <= 0.5f); break;
                default: break;
            }
        }

        if (hide != condHidden)
        {
            condHidden = hide;
            applyFade();
        }
    }

    void tick()
    {
        updateCondition();

        if (widgetOnlyWatches (widget.type))
            repaint();

        if (visualizer != nullptr)
            visualizer->tick();

        if (levelMeter != nullptr)
            levelMeter->tick();

        if (modView != nullptr)
            modView->tick();

        if (gui != nullptr)
        {
            const bool had = gui->isAttached();
            gui->sync (! editing && isShowing());

            if (had != gui->isAttached())
                repaint();

            const float seen = gui->getNativeAspect();

            if (seen > 0.0f && std::abs (seen - widget.guiAspect) > 0.002f && onGuiAspect)
                onGuiAspect (widget.id, seen);
        }

        if (widget.type == WidgetType::keyboard && proc.getKeyboardUid (widget.keyLink) != keyUid)
        {
            rebuildChildren();   // its keyboard node was added, removed or replaced
            resized();
        }
    }

    juce::String shownCaption() const { return widget.showLabel ? widget.caption : juce::String(); }

    // The room a caption needs: none when there is neither text nor icon.
    int captionHeight (float size) const
    {
        const int text = juce::roundToInt (textSize (size)) + 7;

        if (! widget.icon.isSet())
            return shownCaption().isEmpty() ? 0 : text;

        const int icon = icons::heightFor (widget.icon, 18);
        return widget.icon.place == 1 && shownCaption().isNotEmpty() ? icon + text : juce::jmax (text, icon + 2);
    }

    const PanelWidget& getWidget() const { return widget; }

    std::function<void (int, float)> onGuiAspect;   // the plugin's window turned out to have this shape

    void setGuiAspect (float a) { widget.guiAspect = a; }

    // Gives a plugin's editor back (to its own window, or before it is deleted). 0 means every one.
    void releaseGui (NodeUid uid)
    {
        if (gui != nullptr && (uid == 0 || (NodeUid) widget.guiNode == uid))
            gui->release();
    }

    juce::Colour colour() const
    {
        if (widget.colour != 0)
            return juce::Colour (widget.colour);

        if (widget.type == WidgetType::modulator)
            return widget.slot >= 0 ? proc.getSourceColour (UltrapatcherProcessor::modSlot (juce::jlimit (0, UltrapatcherProcessor::kMaxMods - 1, widget.slot))) : theme::pal().wave;

        return widget.slot >= 0 && ! UltrapatcherProcessor::isModParamSlot (widget.slot) ? proc.getSourceColour (widget.slot)
             : UltrapatcherProcessor::isModParamSlot (widget.slot)
                 ? proc.getSourceColour (UltrapatcherProcessor::modSlot (juce::jlimit (0, UltrapatcherProcessor::kMaxMods - 1, UltrapatcherProcessor::modOfParamSlot (widget.slot))))
                 : theme::pal().wave;
    }

    juce::Colour textColour() const
    {
        return widget.textColour != 0 ? juce::Colour (widget.textColour) : theme::pal().text;
    }

    // How much bigger or smaller than its default size the control is, so what it draws follows its box.
    float scale() const
    {
        const auto d = defaultWidgetSize (widget.type);
        return juce::jlimit (0.4f, 10.0f, juce::jmin ((float) getWidth() / (float) d.x, (float) getHeight() / (float) d.y));
    }

    // Text is the set size, or the usual size scaled with the control.
    float textSize (float fallback) const { return widget.textSize > 0 ? (float) widget.textSize : juce::jmax (8.0f, fallback * scale()); }

    LookState lookState() const
    {
        LookState st;
        st.accent = colour();
        st.glow = widget.glow;
        st.rounded = widget.rounded;
        st.scale = scale();
        return st;
    }

    // Hands the shared options and size to the look-and-feel through the control's properties.
    void passLook (juce::Component& c) const
    {
        auto& pr = c.getProperties();
        pr.set ("uiScale", (double) scale());
        pr.set ("ticks", widget.ticks);
        pr.set ("glow", widget.glow);
        pr.set ("rounded", widget.rounded);
        pr.set ("thickness", widget.thickness);
    }

    // Buttons size their words to the height of the box, like switches, unless a size is set.
    float buttonText() const
    {
        const float base = textSize (13.0f);
        return widget.textSize > 0 ? base : juce::jmax (base, juce::jmin (34.0f, (float) getHeight() * 0.34f));
    }

    bool wideKnob() const { return widget.type == WidgetType::knob && (float) getWidth() >= 2.4f * (float) getHeight(); }

    // Everything that depends on the box size; called whenever it changes.
    void refreshSizes()
    {
        if (captionView != nullptr)
            captionView->textSize = textSize (13.0f);

        if (slider != nullptr)
        {
            passLook (*slider);
            const float sc = scale();
            auto pos = slider->getTextBoxPosition();

            // a knob in a wide, short box sits at the left with its value beside it, instead of shrinking
            if (widget.type == WidgetType::knob && pos != juce::Slider::NoTextBox)
                pos = wideKnob() ? juce::Slider::TextBoxRight : juce::Slider::TextBoxBelow;

            if (pos != juce::Slider::NoTextBox)
                slider->setTextBoxStyle (pos, false, juce::roundToInt (60.0f * sc), juce::roundToInt (16.0f * sc));
        }

        if (combo != nullptr)
            passLook (*combo);

        if (auto* sw = dynamic_cast<SwitchButton*> (button.get()))
        {
            sw->textSize = textSize (13.0f);
            sw->state = lookState();
        }
        else if (auto* ib = dynamic_cast<IconButton*> (button.get()))
        {
            ib->textSize = buttonText();
            ib->state = lookState();
        }

        if (choice != nullptr)
        {
            choice->textSize = textSize (13.0f);
            choice->state = lookState();
        }

        if (xy != nullptr)
            xy->configure (widget.style, widget.glow, widget.rounded, thicknessFactor (widget.thickness));
    }

    void lookAndFeelChanged() override
    {
        refreshTheme();
        applyColour();
        repaint();
    }

    // A control with a theme of its own paints with that palette and carries its LookAndFeel.
    void refreshTheme()
    {
        ownTheme = theme::activeControlTheme (widget.theme);
        auto* wanted = ownTheme != nullptr ? &ownTheme->look : nullptr;

        if (wanted != lookAndFeelInUse)
        {
            lookAndFeelInUse = wanted;
            setLookAndFeel (wanted);
        }
    }

    // The palette is swapped in when this control starts painting and back once its children are done
    // (paint and paintOverChildren always come as a pair).
    void paintOverChildren (juce::Graphics&) override
    {
        fontOverride() = {};

        if (paletteSwapped)
        {
            std::swap (classic::detail::currentPalette(), ownTheme->palette);
            paletteSwapped = false;
        }
    }

    // A fill, border and shadow behind the control, if any were asked for.
    void paintBackdrop (juce::Graphics& g) const
    {
        if (widget.bgColour == 0 && widget.borderWidth == 0 && ! widget.shadow)
            return;

        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const float rad = widget.radius > 0 ? (float) widget.radius : widget.rounded ? juce::jmax (4.0f, 8.0f * scale()) : 2.0f;

        if (widget.shadow)
        {
            r = r.withTrimmedRight (3.0f).withTrimmedBottom (3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRoundedRectangle (r.translated (3.0f, 3.0f), rad);
        }

        if (widget.bgColour != 0)
        {
            g.setColour (juce::Colour (widget.bgColour));
            g.fillRoundedRectangle (r, rad);
        }

        if (widget.borderWidth > 0)
        {
            g.setColour (widget.borderColour != 0 ? juce::Colour (widget.borderColour) : textColour());
            g.drawRoundedRectangle (r.reduced ((float) widget.borderWidth * 0.5f), rad, (float) widget.borderWidth);
        }
    }

    void paint (juce::Graphics& g) override
    {
        if (ownTheme != nullptr && ! paletteSwapped)
        {
            std::swap (classic::detail::currentPalette(), ownTheme->palette);
            paletteSwapped = true;
        }

        fontOverride() = { widget.fontName, widget.fontStyle };
        paintBackdrop (g);

        const auto& p = theme::pal();

        switch (widget.type)
        {
            case WidgetType::box:
            {
                const auto area = getLocalBounds().reduced (1);
                const auto areaF = area.toFloat();
                const float radius = juce::jmax (4.0f, 8.0f * scale());
                const int st = widget.style;
                const auto accent = widget.colour != 0 || widget.slot >= 0 ? colour() : p.border;
                const float line = juce::jmax (1.0f, 1.5f * scale() * thicknessFactor (widget.thickness));
                auto behind = p.face;

                if (st == 0)
                {
                    classic::bevel (g, area, true);

                    if (widget.colour != 0 || widget.slot >= 0)
                    {
                        g.setColour (colour().withAlpha (0.55f));
                        g.drawRect (area.reduced (2), 1);
                    }
                }
                else if (st <= 2)
                {
                    behind = widget.colour != 0 ? colour() : st == 2 ? p.window : p.face;
                    g.setColour (behind);
                    g.fillRect (area);
                    classic::bevel (g, area, st == 2);
                }
                else if (st == 3 || st == 5)   // outline, square or rounded
                {
                    g.setColour (accent);
                    g.drawRoundedRectangle (areaF.reduced (line * 0.5f), st == 5 || widget.rounded ? radius : 0.0f, line);
                }
                else if (st == 4)              // a rounded filled panel
                {
                    behind = widget.colour != 0 ? colour() : p.face;
                    g.setColour (behind);
                    g.fillRoundedRectangle (areaF, radius);
                    g.setColour (p.border);
                    g.drawRoundedRectangle (areaF.reduced (0.5f), radius, 1.0f);
                }
                else if (st == 6)              // a header bar over an outlined body
                {
                    const float head = juce::jmax ((float) captionHeight (13.0f) + 8.0f, 22.0f * scale());
                    const auto bar = areaF.withHeight (juce::jmin (head, areaF.getHeight()));
                    behind = widget.colour != 0 ? colour() : p.dark;
                    g.setColour (p.border);
                    g.drawRoundedRectangle (areaF.reduced (0.5f), widget.rounded ? radius : 0.0f, 1.0f);
                    g.setColour (behind);

                    if (widget.rounded)
                    {
                        juce::Path top;
                        top.addRoundedRectangle (bar.getX(), bar.getY(), bar.getWidth(), bar.getHeight(), radius, radius, true, true, false, false);
                        g.fillPath (top);
                    }
                    else
                    {
                        g.fillRect (bar);
                    }
                }
                else                           // underline: just a rule below the title
                {
                    const float y = (float) juce::jmax (captionHeight (13.0f), 18) + 8.0f;
                    g.setColour (accent);
                    g.fillRect (areaF.getX() + 6.0f, juce::jmin (areaF.getBottom() - 1.0f, y), areaF.getWidth() - 12.0f, line);
                }

                const float size = textSize (13.0f);
                const auto ink = widget.textColour != 0 ? textColour()
                                 : st == 0 && widget.colour != 0 ? theme::readableOn (colour(), p.face, 4.5f)
                                 : theme::readableOn (p.text, behind, 4.5f);
                icons::drawWithText (g, widget.icon, shownCaption(),
                                     getLocalBounds().reduced (12, 6).removeFromTop (juce::jmax (captionHeight (13.0f), juce::roundToInt (size) + 7)),
                                     fontOf (size, juce::Font::bold), ink, juce::Justification::centredLeft);
                break;
            }

            case WidgetType::label:
            {
                const int align = widget.style % 3;
                const bool bold = widget.style < 3;
                const bool underlined = widget.style >= 6;
                const auto bounds = getLocalBounds().reduced (4, 0);
                const juce::String shown = widget.caption.isNotEmpty() || widget.icon.isSet() ? widget.caption : juce::String ("Label");
                float size = widget.textSize > 0 ? (float) widget.textSize : (float) juce::jlimit (8, 120, getHeight() - 8);

                if (widget.textSize == 0 && shown.isNotEmpty())      // automatic size: shrink until the words fit the width
                {
                    juce::GlyphArrangement glyphs;
                    glyphs.addLineOfText (fontOf (size, bold ? juce::Font::bold : juce::Font::plain), shown, 0.0f, 0.0f);
                    const float wide = glyphs.getBoundingBox (0, -1, true).getWidth();
                    const float room = (float) bounds.getWidth() - (widget.icon.isSet() ? size * 1.3f : 0.0f);

                    if (wide > room && room > 0.0f)
                        size = juce::jmax (8.0f, size * room / wide);
                }

                const auto ink = widget.textColour != 0 ? textColour()
                                 : widget.colour != 0 ? theme::readableOn (colour(), p.face) : p.text;
                icons::drawWithText (g, widget.icon,
                                     shown,
                                     bounds, fontOf (size, bold ? juce::Font::bold : juce::Font::plain), ink,
                                     align == 1 ? juce::Justification::centred
                                     : align == 2 ? juce::Justification::centredRight
                                                  : juce::Justification::centredLeft);

                if (underlined)
                {
                    g.setColour (ink.withAlpha (0.8f));
                    g.fillRect (bounds.getX(), getHeight() - 2, bounds.getWidth(), juce::jmax (1, juce::roundToInt (size / 14.0f)));
                }

                break;
            }

            case WidgetType::meter:
            {
                auto area = getLocalBounds().reduced (2);
                const float size = textSize (12.0f);
                const int capHeight = juce::jmax (0, captionHeight (12.0f) - 3);
                const auto cap = area.removeFromBottom (capHeight > 0 && getHeight() > capHeight + 20 ? capHeight : 0);
                const float v = juce::jlimit (0.0f, 1.0f, widget.slot >= 0 ? proc.getSourceValue (widget.slot) : 0.0f);
                const float sc = scale();
                const float thick = thicknessFactor (widget.thickness);
                const auto accent = colour();
                const bool horiz = area.getWidth() >= area.getHeight();
                const auto box = area.toFloat();
                const int st = widget.style;
                bool captionInside = false;

                // a point `along` the meter (0 to 1) and `off` pixels to its side
                const auto at = [&] (float along, float off)
                {
                    return horiz ? juce::Point<float> (box.getX() + box.getWidth() * along, box.getCentreY() + off)
                                 : juce::Point<float> (box.getCentreX() + off, box.getBottom() - box.getHeight() * along);
                };
                const auto ticks = [&] (float inner, float outer)
                {
                    g.setColour (p.text.withAlpha (0.5f));

                    for (int i = 0; i <= 10; ++i)
                        g.drawLine ({ at ((float) i / 10.0f, inner), at ((float) i / 10.0f, outer) }, 1.0f);
                };
                const auto span = [&] (float from, float to, float width)
                {
                    const auto a = at (from, 0.0f), b = at (to, 0.0f);
                    return horiz ? juce::Rectangle<float> (a.x, a.y - width * 0.5f, b.x - a.x, width)
                                 : juce::Rectangle<float> (a.x - width * 0.5f, b.y, width, a.y - b.y);
                };

                if (st == 0 || st == 3)   // bar and gradient: a sunken field with a fill
                {
                    drawField (g, area, widget.rounded, sc);
                    const auto track = box.reduced (2.0f);

                    if (widget.glow && v > 0.0f)
                        looks::halo (g, horiz ? track.withWidth (juce::jmax (4.0f, track.getWidth() * v)) : track.withTop (track.getBottom() - juce::jmax (4.0f, track.getHeight() * v)), accent, false, sc * 0.4f);

                    const auto filled = horiz ? track.withWidth (juce::jmax (4.0f, track.getWidth() * v))
                                              : track.withTop (track.getBottom() - juce::jmax (4.0f, track.getHeight() * v));

                    if (st == 3)
                    {
                        const auto lo = horiz ? track.getTopLeft() : track.getBottomLeft(), hi = horiz ? track.getTopRight() : track.getTopLeft();
                        juce::ColourGradient grad (juce::Colour (0xff3fb950), lo.x, lo.y, juce::Colour (0xffe5484d), hi.x, hi.y, false);
                        grad.addColour (0.65, juce::Colour (0xfff5a524));
                        g.setGradientFill (grad);
                    }
                    else
                    {
                        g.setColour (accent);
                    }

                    g.fillRoundedRectangle (filled, widget.rounded ? 3.0f * sc : 0.0f);

                    if (widget.ticks)
                        ticks (horiz ? track.getHeight() * 0.5f - 3.0f : track.getWidth() * 0.5f - 3.0f, horiz ? track.getHeight() * 0.5f : track.getWidth() * 0.5f);

                    captionInside = cap.isEmpty();
                }
                else if (st == 1)         // segments
                {
                    const float length = horiz ? box.getWidth() : box.getHeight();
                    const float cell = juce::jmax (3.0f, 7.0f * sc * thick), gap = juce::jmax (1.5f, 2.0f * sc);
                    const int n = juce::jmax (4, (int) (length / (cell + gap)));
                    const float width = juce::jmin (horiz ? box.getHeight() : box.getWidth(), juce::jmax (6.0f, 18.0f * sc));

                    for (int i = 0; i < n; ++i)
                    {
                        const float a = ((float) i + 0.5f) / (float) n;
                        const bool lit = a <= v + 0.0001f && widget.slot >= 0;
                        const auto c = at (a, 0.0f);
                        const auto rc = (horiz ? juce::Rectangle<float> (cell, width) : juce::Rectangle<float> (width, cell)).withCentre (c);
                        const auto col = a > 0.85f ? juce::Colour (0xffe5484d) : a > 0.7f ? juce::Colour (0xfff5a524) : accent;

                        if (lit && widget.glow)
                            looks::halo (g, rc, col, false, sc * 0.25f);

                        g.setColour (lit ? col : p.window.brighter (0.1f));
                        g.fillRoundedRectangle (rc, widget.rounded ? juce::jmin (cell, width) * 0.4f : 1.0f);
                    }

                    if (widget.ticks)
                        ticks (width * 0.5f + 3.0f * sc, width * 0.5f + 7.0f * sc);
                }
                else if (st == 2)         // thin line
                {
                    const float line = juce::jmax (1.0f, 2.0f * sc * thick);
                    g.setColour (p.text.withAlpha (0.3f));
                    g.fillRect (span (0.0f, 1.0f, juce::jmax (1.0f, line * 0.6f)));

                    if (widget.glow && v > 0.0f)
                        looks::halo (g, span (0.0f, v, line * 1.5f), accent, false, sc * 0.3f);

                    g.setColour (accent);
                    g.fillRoundedRectangle (span (0.0f, v, line * 1.5f), widget.rounded ? line : 0.0f);
                    const float d = juce::jmax (5.0f, 8.0f * sc);
                    g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (at (v, 0.0f)));

                    if (widget.ticks)
                        ticks (line * 0.8f + 3.0f * sc, line * 0.8f + 7.0f * sc);
                }
                else                      // arc: a gauge
                {
                    const float a0 = juce::MathConstants<float>::pi * -0.75f, a1 = juce::MathConstants<float>::pi * 0.75f;
                    const float r = juce::jmin (box.getWidth(), box.getHeight()) * 0.5f - 2.0f;
                    const auto centre = box.getCentre();
                    const float width = juce::jmax (3.0f, r * 0.16f * thick);
                    const auto arc = [&] (float to, juce::Colour col, float w)
                    {
                        juce::Path path;
                        path.addCentredArc (centre.x, centre.y, r - width * 0.5f, r - width * 0.5f, 0.0f, a0, to, true);
                        g.setColour (col);
                        g.strokePath (path, juce::PathStrokeType (w, juce::PathStrokeType::curved, widget.rounded ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt));
                    };
                    const float to = a0 + v * (a1 - a0);
                    arc (a1, p.window.brighter (0.1f), width);

                    if (v > 0.0f)
                    {
                        if (widget.glow)
                            arc (to, accent.withAlpha (0.25f), width + 6.0f * sc);

                        arc (to, accent, width);
                    }

                    if (widget.ticks)
                    {
                        g.setColour (p.text.withAlpha (0.5f));

                        for (int i = 0; i <= 10; ++i)
                        {
                            const float a = a0 + (float) i / 10.0f * (a1 - a0);
                            g.drawLine ({ centre.getPointOnCircumference (r - width - 5.0f * sc, a), centre.getPointOnCircumference (r - width - 1.0f, a) }, 1.0f);
                        }
                    }

                    g.setColour (p.text);
                    g.drawLine ({ centre.getPointOnCircumference (r * 0.2f, to), centre.getPointOnCircumference (r - width - 2.0f, to) }, juce::jmax (1.5f, 2.0f * sc));
                    g.fillEllipse (juce::Rectangle<float> (juce::jmax (4.0f, 6.0f * sc), juce::jmax (4.0f, 6.0f * sc)).withCentre (centre));
                }

                if (captionInside)
                {
                    // too short for a caption underneath: put it inside the bar
                    const auto inside = box.reduced (2.0f).reduced (7.0f, 0.0f).toNearestInt();
                    auto flat = widget.icon;
                    flat.place = flat.place == 1 ? 0 : flat.place;
                    icons::drawWithText (g, flat, shownCaption(), inside.translated (1, 1), fontOf (size),
                                         juce::Colour (0xcc000000), juce::Justification::centredLeft);
                    icons::drawWithText (g, flat, shownCaption(), inside, fontOf (size), juce::Colours::white,
                                         juce::Justification::centredLeft);
                }
                else if (! cap.isEmpty())
                {
                    icons::drawWithText (g, widget.icon, shownCaption(), cap, fontOf (size), textColour(), juce::Justification::centred);
                }

                break;
            }

            case WidgetType::readout:
            {
                auto area = getLocalBounds().reduced (2);
                const auto cap = area.removeFromBottom (juce::jmax (0, captionHeight (12.0f) - 3));
                const float v = widget.slot >= 0 ? proc.getSourceValue (widget.slot) : 0.0f;
                const int st = widget.style;
                const float sc = scale();
                const auto ink = theme::readableOn (colour(), p.window, 4.5f);

                if (st != 3)
                    drawField (g, area, widget.rounded, sc);

                const auto text = st == 1 ? juce::String (v, 2)
                                : st == 2 ? juce::String (juce::roundToInt (v * 100.0f))
                                : st == 4 ? juce::String (juce::roundToInt (v * 100.0f)).paddedLeft ('0', 3)
                                          : juce::String (juce::roundToInt (v * 100.0f)) + "%";

                auto textArea = area;
                float fontHeight = juce::jmax (11.0f, (float) area.getHeight() * 0.55f);

                if (st == 5)   // with a bar under the number
                {
                    const auto bar = area.removeFromBottom (juce::jmax (3, area.getHeight() / 6)).reduced (juce::jmax (4, area.getWidth() / 12), 0)
                                         .withTrimmedBottom (juce::jmax (2, area.getHeight() / 12)).toFloat();
                    g.setColour (p.text.withAlpha (0.15f));
                    g.fillRoundedRectangle (bar, widget.rounded ? bar.getHeight() * 0.5f : 0.0f);
                    g.setColour (colour());
                    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, v)), widget.rounded ? bar.getHeight() * 0.5f : 0.0f);
                    textArea = area;
                    fontHeight = juce::jmax (10.0f, (float) area.getHeight() * 0.7f);
                }
                else if (st == 3)
                {
                    fontHeight = juce::jmax (12.0f, (float) area.getHeight() * 0.82f);
                }
                else if (st == 4)
                {
                    fontHeight = juce::jmax (11.0f, (float) area.getHeight() * 0.62f);
                }

                const auto font = st == 4 ? juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), fontHeight, juce::Font::bold))
                                          : fontOf (fontHeight, juce::Font::bold);

                if (st == 4)   // an unlit "888" behind the number, like a display
                {
                    g.setColour (ink.withAlpha (0.1f));
                    g.setFont (font);
                    g.drawText ("888", textArea, juce::Justification::centred, false);
                }

                if (widget.glow && (st == 4 || st == 3))
                {
                    g.setFont (font);
                    g.setColour (ink.withAlpha (0.2f));
                    g.drawText (text, textArea.translated (1, 1), juce::Justification::centred, false);
                    g.drawText (text, textArea.translated (-1, -1), juce::Justification::centred, false);
                }

                g.setColour (st == 3 ? (widget.textColour != 0 ? textColour() : colour()) : ink);
                g.setFont (font);
                g.drawText (text, textArea, juce::Justification::centred, true);

                icons::drawWithText (g, widget.icon, shownCaption(), cap, fontOf (textSize (12.0f)), textColour(),
                                     juce::Justification::centred);
                break;
            }

            case WidgetType::image:
            {
                if (picture.isValid())
                {
                    drawPicture (g, picture, getLocalBounds(), widget.style);
                }
                else
                {
                    theme::field (g, getLocalBounds());
                    g.setColour (p.text.interpolatedWith (p.window, 0.35f));
                    g.setFont (fontOf (12.0f));
                    g.drawFittedText ("Choose a picture in the inspector", getLocalBounds().reduced (8),
                                      juce::Justification::centred, 3);
                }

                break;
            }

            case WidgetType::pluginGui:
            {
                if (gui == nullptr || ! gui->isAttached())
                {
                    theme::field (g, getLocalBounds());
                    g.setColour (p.text.interpolatedWith (p.window, 0.35f));
                    g.setFont (fontOf (juce::jmax (11.0f, textSize (13.0f))));
                    const auto name = widget.guiNode != 0 ? proc.getNodeName ((NodeUid) widget.guiNode) : juce::String();
                    g.drawFittedText (widget.guiNode == 0 ? juce::String ("Choose a plugin in the inspector")
                                      : name.isEmpty() ? juce::String ("Plugin not found")
                                      : editing ? name + " (its window shows when you leave Edit)"
                                                : name + " (open in its own window)",
                                      getLocalBounds().reduced (8), juce::Justification::centred, 4);
                }

                break;
            }

            case WidgetType::knob:
            case WidgetType::sliderV:
            case WidgetType::sliderH:
            case WidgetType::button:
            case WidgetType::toggle:
            case WidgetType::dropdown:
            case WidgetType::xy:
            case WidgetType::visualizer:
            case WidgetType::levelMeter:
            case WidgetType::modulator:
            case WidgetType::keyboard:
                break;   // drawn by their child controls
        }

        if (editing)
        {
            g.setColour (p.text.withAlpha (0.25f));
            g.drawRect (getLocalBounds(), 1);

            // an interactive control with nothing behind it
            if (widgetHasSource (widget.type) && widget.slot < 0)
            {
                g.setColour (juce::Colour (0xfff5a524));
                g.fillEllipse (4.0f, 4.0f, 8.0f, 8.0f);
            }
        }
    }

    void resized() override
    {
        refreshSizes();
        auto area = getLocalBounds();
        const int height = captionHeight (13.0f);

        switch (widget.type)
        {
            case WidgetType::knob:
            case WidgetType::sliderV:
                if (wideKnob())
                {
                    const int room = juce::jmin (area.getWidth() * 6 / 10, area.getHeight() + juce::roundToInt (68.0f * scale()));
                    if (slider != nullptr) slider->setBounds (area.removeFromLeft (room));
                    if (captionView != nullptr) captionView->setBounds (area);
                    break;
                }

                if (captionView != nullptr) captionView->setBounds (area.removeFromBottom (height));
                if (slider != nullptr)      slider->setBounds (area);
                break;

            case WidgetType::sliderH:
                if (captionView != nullptr) captionView->setBounds (area.removeFromTop (height));
                if (slider != nullptr)      slider->setBounds (area);
                break;

            case WidgetType::button:
            case WidgetType::toggle:
                if (button != nullptr) button->setBounds (area.reduced (2));
                break;

            case WidgetType::dropdown:
                if (captionView != nullptr) captionView->setBounds (area.removeFromTop (height));
                if (combo != nullptr)       combo->setBounds (area.withSizeKeepingCentre (area.getWidth() - 4, juce::jmin (juce::roundToInt (26.0f * scale()), area.getHeight())));

                if (choice != nullptr)
                {
                    const int cap = choice->mode == ChoiceView::list ? area.getHeight()
                                    : juce::roundToInt ((choice->mode == ChoiceView::segmented ? 36.0f : 30.0f) * scale());
                    choice->setBounds (area.withSizeKeepingCentre (area.getWidth() - 4, juce::jmin (cap, area.getHeight())));
                }

                break;

            case WidgetType::xy:
                if (captionView != nullptr) captionView->setBounds (area.removeFromBottom (height));
                if (xy != nullptr)          xy->setBounds (area);
                break;

            case WidgetType::visualizer:
                if (visualizer != nullptr) visualizer->setBounds (area);
                break;

            case WidgetType::levelMeter:
                if (levelMeter != nullptr) levelMeter->setBounds (area);
                break;

            case WidgetType::modulator:
                if (modView != nullptr) modView->setBounds (area);
                break;

            case WidgetType::pluginGui:
                if (gui != nullptr) gui->setBounds (area);
                break;

            case WidgetType::keyboard:
                if (latchBar != nullptr) latchBar->setBounds (area.removeFromTop (LatchBar::kHeight));
                if (keys != nullptr) keys->setBounds (area);
                break;

            case WidgetType::label:
            case WidgetType::box:
            case WidgetType::meter:
            case WidgetType::readout:
            case WidgetType::image:
                break;   // no child controls
        }
    }

private:
    void clearChildren()
    {
        sliderAttachment.reset();
        buttonAttachment.reset();
        valueAttachment.reset();
        slider.reset();
        button.reset();
        combo.reset();
        choice.reset();
        xy.reset();
        gui.reset();    // gives the plugin's editor back
        keys.reset();   // lets go of any held notes
        latchBar.reset();
        captionView.reset();
        picture = {};

        // a visualizer keeps its history while its settings change
        if (widget.type != WidgetType::visualizer)
            visualizer.reset();

        if (widget.type != WidgetType::levelMeter)
            levelMeter.reset();

        modView.reset();
    }

    void applyColour()
    {
        const auto c = colour();

        if (slider != nullptr)
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, c);
            slider->setColour (juce::Slider::thumbColourId, widget.thumbColour != 0 ? juce::Colour (widget.thumbColour) : c);
            slider->setColour (juce::Slider::trackColourId, widget.trackColour != 0 ? juce::Colour (widget.trackColour) : c.withAlpha (0.55f));
        }

        if (auto* sw = dynamic_cast<SwitchButton*> (button.get()))
        {
            sw->onColour = c;
            sw->textColour = textColour();
            sw->textSize = textSize (13.0f);
            sw->repaint();
        }
        else if (button != nullptr)
        {
            button->setColour (juce::TextButton::buttonOnColourId, c);
            button->setColour (juce::TextButton::textColourOnId, theme::blackOrWhiteOn (c));

            if (widget.textColour != 0)
                button->setColour (juce::TextButton::textColourOffId, textColour());
        }

        if (captionView != nullptr)
        {
            captionView->colour = textColour();
            captionView->repaint();
        }

        if (visualizer != nullptr)
            visualizer->configure (widget, c);

        if (levelMeter != nullptr)
            levelMeter->configure (widget.meterMode, widget.style, widget.vizInput, (float) widget.vizRange, widget.meterHold,
                                   widget.colour != 0 ? juce::Colour (widget.colour) : juce::Colour());

        if (modView != nullptr)
            modView->configure (widget.style, c, widget.glow, widget.rounded, widget.thickness, textColour(), textSize (13.0f));

        if (xy != nullptr)
            xy->setColourOfThumb (c);

        if (choice != nullptr)
        {
            choice->textColour = textColour();
            choice->state = lookState();
            choice->repaint();
        }
    }

    // The number format, unit, reachable part of the range and response curve a control was given.
    void applyValueDisplay (juce::Slider& s, juce::RangedAudioParameter& p)
    {
        const auto range = p.getNormalisableRange();
        const bool limited = widget.rangeLow > 0 || widget.rangeHigh < 100 || widget.valueCurve != 0;

        if (limited)
        {
            const double lo = (double) range.convertFrom0to1 ((float) widget.rangeLow / 100.0f);
            const double hi = (double) range.convertFrom0to1 ((float) widget.rangeHigh / 100.0f);
            const double skew = (double) range.skew * std::pow (2.0, -(double) widget.valueCurve / 50.0);
            s.setNormalisableRange (juce::NormalisableRange<double> (juce::jmin (lo, hi), juce::jmax (lo, hi), (double) range.interval, skew));
        }

        const int format = widget.valueFormat;
        const juce::String unit = widget.unit.isNotEmpty() ? widget.unit : format == 0 ? juce::String() : p.getLabel();

        if (format != 0 || widget.unit.isNotEmpty())
        {
            const auto limits = s.getRange();

            s.textFromValueFunction = [this, format, unit, limits, &p, range] (double v)
            {
                if (format == 0)   // the parameter's own text, with the unit swapped
                {
                    auto text = p.getText (range.convertTo0to1 ((float) v), 0);
                    const auto own = p.getLabel();

                    if (own.isNotEmpty() && text.endsWithIgnoreCase (own))
                        text = text.dropLastCharacters (own.length()).trimEnd();

                    return widget.unit.isNotEmpty() ? text + " " + widget.unit : text + (own.isNotEmpty() ? " " + own : juce::String());
                }

                juce::String text;

                if (format == 1)      text = juce::String (juce::roundToInt (v));
                else if (format == 5) text = juce::String (juce::roundToInt ((v - limits.getStart()) / juce::jmax (1.0e-9, limits.getLength()) * 100.0)) + "%";
                else                  text = juce::String (v, format - 1);

                return format == 5 || unit.isEmpty() ? text : text + " " + unit;
            };

            s.valueFromTextFunction = [format, limits, &p, range] (const juce::String& text)
            {
                const double typed = text.retainCharacters ("0123456789.-+eE").getDoubleValue();

                if (format == 5)
                    return limits.getStart() + typed / 100.0 * limits.getLength();

                if (format == 0)
                    return (double) range.convertFrom0to1 (p.getValueForText (text));

                return typed;
            };

            s.updateText();
        }
    }

    void rebuildChildren()
    {
        clearChildren();
        auto* param = proc.getPanelParameter (widget.slot);   // null for no source; a modulator's own parameter is allowed

        auto makeCaption = [this]
        {
            captionView = std::make_unique<CaptionView>();
            captionView->icon = widget.icon;
            captionView->text = shownCaption();
            captionView->textSize = textSize (13.0f);
            captionView->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*captionView);
        };

        switch (widget.type)
        {
            case WidgetType::knob:
            case WidgetType::sliderV:
            case WidgetType::sliderH:
            {
                slider = std::make_unique<juce::Slider>();
                const bool bar = false;   // the bar slider is the filled look now (see sliderVariant)
                static const int sliderVariant[] = { 0, 4, 2, 3, 5, 6, 7 };   // fader, bar, channel strip, thin line, LED, centre zero, ball
                const int styleCode = widget.type == WidgetType::knob ? widget.style : sliderVariant[juce::jlimit (0, 6, widget.style)];
                slider->setSliderStyle (widget.type == WidgetType::knob      ? juce::Slider::RotaryHorizontalVerticalDrag
                                        : widget.type == WidgetType::sliderV ? (bar ? juce::Slider::LinearBarVertical : juce::Slider::LinearVertical)
                                                                             : (bar ? juce::Slider::LinearBar : juce::Slider::LinearHorizontal));

                if (const auto key = skins::keyFor (widget.skin); key.isNotEmpty())
                    slider->getProperties().set ("skin", key);

                if (widget.type == WidgetType::knob)
                    slider->getProperties().set ("knobStyle", widget.style);
                else
                    slider->getProperties().set ("sliderStyle", styleCode);

                // a bar shows its number inside itself
                if (bar)
                    slider->setTextBoxStyle (widget.showValue ? juce::Slider::TextBoxLeft : juce::Slider::NoTextBox, false, 60, 16);
                else
                    slider->setTextBoxStyle (! widget.showValue ? juce::Slider::NoTextBox
                                             : widget.type == WidgetType::sliderH ? juce::Slider::TextBoxRight
                                                                                  : juce::Slider::TextBoxBelow,
                                             false, 60, 16);

                slider->setNumDecimalPlacesToDisplay (2);
                addAndMakeVisible (*slider);
                makeCaption();

                if (param != nullptr)
                    sliderAttachment = std::make_unique<juce::SliderParameterAttachment> (*param, *slider, nullptr);
                else
                    slider->setEnabled (false);

                makeStepped (*slider, widget.steps, widget.stepNames);

                if (param != nullptr && widget.steps < 2)
                    applyValueDisplay (*slider, *param);

                break;
            }

            case WidgetType::button:
            {
                auto made = std::make_unique<IconButton>();
                made->text = ! widget.showLabel ? juce::String()
                             : widget.caption.isNotEmpty() || widget.icon.isSet() ? widget.caption : juce::String ("Button");
                made->icon = widget.icon;
                made->skinKey = skins::keyFor (widget.skin);
                made->getProperties().set ("hoverTint", (int) widget.hoverColour);
                made->getProperties().set ("activeTint", (int) widget.activeColour);
                made->textSize = buttonText();
                static const int buttonLooks[] = { 0, 1, 2, 4, 3 };   // classic, flat, pill, lamp, outline
                made->look = buttonLooks[juce::jlimit (0, 4, widget.style)];
                made->setButtonText (widget.icon.isSet() ? juce::String() : made->text);
                button = std::move (made);
                button->getProperties().set ("textSize", widget.textSize);
                addAndMakeVisible (*button);

                if (param == nullptr && widget.gotoPage >= 0)
                {
                    button->onClick = [this] { proc.setPanelPage (widget.gotoPage); };
                }
                else if (param == nullptr)
                {
                    button->setEnabled (false);
                }
                else if (widget.momentary)   // momentary: on only while held
                {
                    valueAttachment = std::make_unique<juce::ParameterAttachment> (*param, [this] (float v)
                    {
                        button->setToggleState (v > 0.5f, juce::dontSendNotification);
                    });
                    held = false;
                    button->onStateChange = [this]
                    {
                        if (button->isDown() != held)
                        {
                            held = button->isDown();
                            valueAttachment->setValueAsCompleteGesture (held ? 1.0f : 0.0f);
                        }
                    };
                    valueAttachment->sendInitialUpdate();
                }
                else
                {
                    button->setClickingTogglesState (true);
                    buttonAttachment = std::make_unique<juce::ButtonParameterAttachment> (*param, *button, nullptr);
                }

                break;
            }

            case WidgetType::toggle:
            {
                auto made = std::make_unique<SwitchButton>();
                made->icon = widget.icon;
                made->skinKey = skins::keyFor (widget.skin);
                made->getProperties().set ("hoverTint", (int) widget.hoverColour);
                made->getProperties().set ("activeTint", (int) widget.activeColour);
                static const int switchLooks[] = { 0, 1, 2, 3, 5, 6 };   // switch, pill, checkbox, radio, rocker, flat
                made->look = switchLooks[juce::jlimit (0, 5, widget.style)];
                made->setButtonText (! widget.showLabel ? juce::String()
                                     : widget.caption.isNotEmpty() || widget.icon.isSet() ? widget.caption : juce::String ("Switch"));
                button = std::move (made);
                addAndMakeVisible (*button);

                if (param != nullptr)
                    buttonAttachment = std::make_unique<juce::ButtonParameterAttachment> (*param, *button, nullptr);
                else
                    button->setEnabled (false);

                break;
            }

            case WidgetType::dropdown:
            {
                auto items = widgetChoices (widget);

                // bound to a modulator's choice (type, shape, division) with no list of its own: use its names
                if (widget.items.isEmpty())
                    if (auto* pc = dynamic_cast<juce::AudioParameterChoice*> (param))
                        items = pc->choices;

                if (widget.style == 0)
                {
                    combo = std::make_unique<juce::ComboBox>();
                    combo->addItemList (items, 1);
                    addAndMakeVisible (*combo);
                }
                else
                {
                    choice = std::make_unique<ChoiceView>();
                    choice->items = items;
                    choice->mode = widget.style == 2 ? ChoiceView::segmented : widget.style == 3 ? ChoiceView::stepper
                                 : widget.style == 4 ? ChoiceView::list : ChoiceView::flat;
                    choice->textColour = textColour();
                    addAndMakeVisible (*choice);
                }

                makeCaption();

                if (param == nullptr)
                {
                    if (combo != nullptr) combo->setEnabled (false);
                    if (choice != nullptr) choice->setEnabled (false);
                    break;
                }

                // the choices are spread evenly over the knob's travel
                const int last = juce::jmax (1, items.size() - 1);
                valueAttachment = std::make_unique<juce::ParameterAttachment> (*param, [this, last] (float v)
                {
                    const int i = juce::roundToInt (v * (float) last);

                    if (combo != nullptr)  combo->setSelectedItemIndex (i, juce::dontSendNotification);
                    if (choice != nullptr) choice->setIndex (i);
                });

                const auto pick = [this, last] (int i) { valueAttachment->setValueAsCompleteGesture ((float) i / (float) last); };

                if (combo != nullptr)
                    combo->onChange = [this, pick] { pick (combo->getSelectedItemIndex()); };

                if (choice != nullptr)
                    choice->onChange = pick;

                valueAttachment->sendInitialUpdate();
                break;
            }

            case WidgetType::xy:
                xy = std::make_unique<XYPad> (proc, widget.slot, widget.slot2, colour());
                addAndMakeVisible (*xy);
                makeCaption();
                break;

            case WidgetType::image:
                picture = decodePicture (widget.image);
                break;

            case WidgetType::keyboard:
                keyUid = proc.getKeyboardUid (widget.keyLink);
                keys = std::make_unique<PlayKeys> (proc.getKeyboardBus (widget.keyLink), widget.keyLow, widget.keyOctaves);

                if (widget.keyBar)
                {
                    latchBar = std::make_unique<LatchBar> (proc.getKeyboardBus (widget.keyLink));
                    addAndMakeVisible (*latchBar);
                }

                if (widget.colour != 0)
                    keys->setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour (widget.colour));

                // looks: classic follows the theme; the rest set the key colours themselves
                if (widget.style > 0)
                {
                    using K = juce::MidiKeyboardComponent;
                    const auto down = widget.colour != 0 ? juce::Colour (widget.colour) : theme::pal().selection;
                    const auto set = [this] (int id, juce::Colour c) { keys->setColour (id, c); };

                    switch (widget.style)
                    {
                        case 1:   // dark
                            set (K::whiteNoteColourId, juce::Colour (0xff2b2e35));
                            set (K::blackNoteColourId, juce::Colour (0xff0b0c0f));
                            set (K::keySeparatorLineColourId, juce::Colour (0xff4a4f5a));
                            set (K::textLabelColourId, juce::Colour (0xffaab0bc));
                            break;
                        case 2:   // ivory
                            set (K::whiteNoteColourId, juce::Colour (0xfff6f0de));
                            set (K::blackNoteColourId, juce::Colour (0xff3b2f25));
                            set (K::keySeparatorLineColourId, juce::Colour (0xffb9ab8c));
                            set (K::textLabelColourId, juce::Colour (0xff6b5d49));
                            break;
                        case 3:   // flat
                            set (K::whiteNoteColourId, juce::Colour (0xffffffff));
                            set (K::blackNoteColourId, juce::Colour (0xff202124));
                            set (K::keySeparatorLineColourId, juce::Colour (0xffe3e4e6));
                            set (K::textLabelColourId, juce::Colour (0xff80848c));
                            break;
                        default:  // neon
                            set (K::whiteNoteColourId, juce::Colour (0xff12141b));
                            set (K::blackNoteColourId, juce::Colour (0xff000000));
                            set (K::keySeparatorLineColourId, down.withAlpha (0.55f));
                            set (K::textLabelColourId, down.withAlpha (0.7f));
                            break;
                    }

                    set (K::keyDownOverlayColourId, down.withAlpha (widget.style == 4 ? 0.85f : 0.7f));
                    set (K::mouseOverKeyOverlayColourId, down.withAlpha (0.3f));
                }

                addAndMakeVisible (*keys);
                break;

            case WidgetType::pluginGui:
                gui = std::make_unique<PluginGuiHolder> (proc, (NodeUid) widget.guiNode);
                addAndMakeVisible (*gui);
                break;

            case WidgetType::visualizer:
                if (visualizer == nullptr)
                {
                    visualizer = std::make_unique<Visualizer> (proc);
                    addAndMakeVisible (*visualizer);
                }

                break;

            case WidgetType::levelMeter:
                if (levelMeter == nullptr)
                {
                    levelMeter = std::make_unique<LevelMeter> (proc);
                    levelMeter->onModeChange = [this] (int next)
                    {
                        auto changed = widget;
                        changed.meterMode = next;
                        proc.updateWidget (changed);
                    };
                    addAndMakeVisible (*levelMeter);
                }

                break;

            case WidgetType::modulator:
                modView = std::make_unique<ModulatorView> (proc, juce::jmax (0, widget.slot));
                addAndMakeVisible (*modView);
                break;

            case WidgetType::label:
            case WidgetType::box:
            case WidgetType::meter:
            case WidgetType::readout:
                break;   // drawn directly, no child controls
        }

        applyColour();
        setEditing (editing);
        resized();
    }

    UltrapatcherProcessor& proc;
    theme::ControlTheme* ownTheme = nullptr;
    juce::LookAndFeel* lookAndFeelInUse = nullptr;
    bool paletteSwapped = false, wasShown = true, condHidden = false;
    PanelWidget widget;
    bool editing = false, held = false;

    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::Button> button;
    std::unique_ptr<juce::ComboBox> combo;
    std::unique_ptr<ChoiceView> choice;
    std::unique_ptr<XYPad> xy;
    std::unique_ptr<PlayKeys> keys;
    std::unique_ptr<LatchBar> latchBar;
    NodeUid keyUid = 0;   // the keyboard node it plays, so it can follow when that changes
    std::unique_ptr<CaptionView> captionView;
    std::unique_ptr<Visualizer> visualizer;
    std::unique_ptr<LevelMeter> levelMeter;
    std::unique_ptr<ModulatorView> modView;
    std::unique_ptr<PluginGuiHolder> gui;
    juce::Image picture;
    std::unique_ptr<juce::SliderParameterAttachment> sliderAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> buttonAttachment;
    std::unique_ptr<juce::ParameterAttachment> valueAttachment;
};

//==============================================================================
// The design surface: the widgets at their real size, scaled to fit by the PanelView.
class PanelContent : public juce::Component,
                     public juce::DragAndDropTarget,
                     private juce::Timer
{
public:
    explicit PanelContent (UltrapatcherProcessor& p) : proc (p)
    {
        setWantsKeyboardFocus (true);
        startTimerHz (30);
        refresh();
    }

    void toggleSelect (int id)
    {
        if (selection.erase (id) == 0)
            selection.insert (id);

        changed();
    }

    std::function<void()> onSelectionChanged;
    std::function<void (juce::Point<float> screenDelta)> onPan;                  // middle-button drag
    std::function<void (float factor, juce::Point<float> screenPos)> onZoom;     // Ctrl/Cmd + wheel
    std::function<void (juce::Point<float> screenDelta)> onScroll;               // plain wheel
    std::function<void (int)> onZoomKey;                                          // -1 out, 0 fit, 1 in
    bool snap = true, showGrid = true;
    int grid = 8;

    // A control as it should look right now: with the panel-wide label switch,
    // its knob's steps, and (when playing) whatever the links say.
    PanelWidget effective (const PanelWidget& base, bool& visible) const
    {
        auto w = base;
        visible = true;

        if (! editing)
            for (const auto& link : layout.links)
            {
                if (link.target != base.id)
                    continue;

                for (const auto& driver : layout.widgets)
                {
                    if (driver.id != link.driver)
                        continue;

                    const auto* view = findView (driver.id);
                    const int slot = view != nullptr ? view->getWidget().slot : driver.slot;

                    if (slot >= 0 && linkApplies (link, driver, proc.getSourceValue (slot)))
                        applyLink (link, w, visible);
                }
            }

        if (layout.hideLabels && widgetHasCaption (w.type))
            w.showLabel = false;

        if (w.steps == 0 && widgetCanStep (w.type))
        {
            w.steps = proc.getSlotSteps (w.slot);
            w.stepNames = proc.getSlotStepNames (w.slot);
        }

        return w;
    }

    void applyEffective()
    {
        for (const auto& base : layout.widgets)
        {
            auto* view = findView (base.id);

            // not while it is being turned: rebuilding would drop the gesture
            if (view == nullptr || view->isMouseButtonDown (true))
                continue;

            bool visible = true;
            auto w = effective (base, visible);
            w.bounds = view->getBounds();

            if (w != view->getWidget())
                view->update (w);

            view->setVisible (visible && view->shouldShow());
        }
    }

    void refresh()
    {
        layout = proc.getPanel();
        designW = layout.width;
        designH = layout.height;

        std::vector<std::unique_ptr<WidgetView>> ordered;

        for (const auto& w : layout.widgets)
        {
            auto it = std::find_if (views.begin(), views.end(),
                                    [&] (const std::unique_ptr<WidgetView>& v) { return v != nullptr && v->getWidget().id == w.id; });

            if (it != views.end())
            {
                auto shown = (*it)->getWidget();
                shown.bounds = w.bounds;
                (*it)->update (shown);
                ordered.push_back (std::move (*it));
            }
            else
            {
                auto v = std::make_unique<WidgetView> (proc, w);
                v->onGuiAspect = [this] (int id, float a) { applyGuiAspect (id, a); };
                v->setEditing (editing);
                addAndMakeVisible (*v);
                ordered.push_back (std::move (v));
            }
        }

        views = std::move (ordered);   // anything left in the old list is destroyed here

        background = layout.background;

        {
            const int page = proc.getPanelPage();

            if (juce::isPositiveAndBelow (page, (int) layout.pages.size()) && layout.pages[(size_t) page].background != 0)
                background = layout.pages[(size_t) page].background;
        }

        background2 = layout.background2;
        gradientDirection = layout.gradientDirection;
        backgroundFit = layout.backgroundFit;

        if (layout.backgroundImage != backgroundData)
        {
            backgroundData = layout.backgroundImage;
            backgroundPicture = decodePicture (backgroundData);
        }

        for (auto& v : views)
            v->toFront (false);        // z order follows the model

        for (auto it = selection.begin(); it != selection.end();)
            it = findView (*it) == nullptr ? selection.erase (it) : std::next (it);

        applyEffective();
        repaint();
    }

    void setEditing (bool shouldEdit)
    {
        editing = shouldEdit;

        for (auto& v : views)
            v->setEditing (editing);

        if (! editing)
            selection.clear();

        applyEffective();
        repaint();
    }

    // A plugin window's shape was measured: remember it, and let the box take that shape.
    void applyGuiAspect (int id, float aspect)
    {
        for (auto& w : layout.widgets)
        {
            if (w.id != id)
                continue;

            w.guiAspect = aspect;
            w.bounds = PluginGuiHolder::fitBoxToAspect (w.bounds, aspect, designW, designH);
            proc.setWidgetGuiAspect (id, aspect, w.bounds);

            if (auto* v = findView (id))
            {
                v->setGuiAspect (aspect);
                applyBounds (id, w.bounds);
            }

            changed();   // the inspector shows the new size
            return;
        }
    }

    void releaseGuis (NodeUid uid)
    {
        for (auto& v : views)
            v->releaseGui (uid);
    }

    int getDesignWidth() const  { return designW; }
    int getDesignHeight() const { return designH; }
    std::vector<int> getSelection() const { return { selection.begin(), selection.end() }; }
    bool isSelected (int id) const { return selection.count (id) > 0; }
    WidgetView* findView (int id) const
    {
        for (auto& v : views)
            if (v->getWidget().id == id)
                return v.get();

        return nullptr;
    }

    void selectOnly (int id)
    {
        selection.clear();

        if (id != 0)
            selection.insert (id);

        changed();
    }

    void selectIds (const std::vector<int>& ids)
    {
        selection.clear();

        for (int id : ids)
            if (findView (id) != nullptr)
                selection.insert (id);

        changed();
    }

    void pageChanged()
    {
        for (auto& v : views)
            v->pageChanged();

        selection.clear();
        refresh();
        changed();
    }

    void selectAll()
    {
        selection.clear();

        for (auto& v : views)
            if (v->onThisPage())
                selection.insert (v->getWidget().id);

        changed();
    }

    void selectInRect (juce::Rectangle<int> area, bool additive)
    {
        if (! additive)
            selection.clear();

        for (auto& v : views)
            if (v->onThisPage() && area.intersects (v->getBounds()))
                selection.insert (v->getWidget().id);

        changed();
    }

    void deleteSelection()
    {
        auto doomed = getSelection();
        doomed.erase (std::remove_if (doomed.begin(), doomed.end(), [this] (int id)
                      {
                          auto* v = findView (id);
                          return v != nullptr && v->getWidget().locked;   // unlock first
                      }), doomed.end());

        if (doomed.empty())
            return;

        selection.clear();
        proc.rememberPanel();

        for (int id : doomed)
            proc.removeWidget (id);

        refresh();
        changed();
    }

    void duplicateSelection()
    {
        const auto source = getSelection();

        if (source.empty())
            return;

        selection.clear();
        proc.rememberPanel();

        std::map<int, int> copies;

        for (int id : source)
            if (const int copy = proc.duplicateWidget (id); copy != 0)
            {
                selection.insert (copy);
                copies[id] = copy;
            }

        copyLinks (proc.getPanel().links, copies);

        refresh();
        changed();
    }

    // The clipboard holds panel XML, so controls can be pasted into another
    // preset or instance.
    void copySelection()
    {
        PanelLayout copied;

        for (const auto& w : proc.getPanel().widgets)
            if (isSelected (w.id))
                copied.widgets.push_back (w);

        if (copied.widgets.empty())
            return;

        for (const auto& l : proc.getPanel().links)
            if (isSelected (l.driver) && isSelected (l.target))
                copied.links.push_back (l);

        juce::XmlElement holder ("UltrapatcherPanel");
        panelToXml (copied, holder);
        juce::SystemClipboard::copyTextToClipboard (holder.toString());
    }

    void cutSelection()
    {
        copySelection();
        deleteSelection();
    }

    void paste() { pasteXml (juce::SystemClipboard::getTextFromClipboard(), std::nullopt); }

    // Pastes panel XML; with a position the group lands with its top left there.
    void pasteXml (const juce::String& text, std::optional<juce::Point<int>> at)
    {
        const auto xml = juce::parseXML (text);

        if (xml == nullptr || ! xml->hasTagName ("UltrapatcherPanel"))
            return;

        const auto pasted = panelFromXml (xml->getChildByName ("PANEL"));

        if (pasted.widgets.empty())
            return;

        const auto existing = proc.getPanel().widgets;
        auto taken = [&existing] (juce::Point<int> position)
        {
            return std::any_of (existing.begin(), existing.end(),
                                [position] (const PanelWidget& w) { return w.bounds.getPosition() == position; });
        };

        int offset = 0;
        juce::Point<int> shift;

        if (at.has_value())
        {
            auto topLeft = pasted.widgets.front().bounds.getPosition();

            for (const auto& w : pasted.widgets)
                topLeft = { juce::jmin (topLeft.x, w.bounds.getX()), juce::jmin (topLeft.y, w.bounds.getY()) };

            shift = *at - topLeft;
        }
        else
        {
            while (offset < 160 && taken (pasted.widgets.front().bounds.getPosition().translated (offset, offset)))
                offset += 16;

            shift = { offset, offset };
        }

        selection.clear();
        proc.rememberPanel();

        std::map<int, int> copies;

        for (auto w : pasted.widgets)
        {
            const int old = w.id;
            w.bounds = w.bounds.translated (shift.x, shift.y);
            copies[old] = proc.addWidget (w);
            selection.insert (copies[old]);
        }

        copyLinks (pasted.links, copies);

        refresh();
        changed();
    }

    // Links between controls that were both copied go with the copies.
    void copyLinks (const std::vector<PanelLink>& from, const std::map<int, int>& copies)
    {
        auto links = proc.getPanel().links;
        const auto before = links.size();

        for (auto l : from)
        {
            const auto driver = copies.find (l.driver);
            const auto target = copies.find (l.target);

            if (driver != copies.end() && target != copies.end())
            {
                l.driver = driver->second;
                l.target = target->second;
                links.push_back (l);
            }
        }

        if (links.size() != before)
            proc.setPanelLinks (std::move (links));
    }

    void reorderSelection (bool toFront)
    {
        if (selection.empty())
            return;

        proc.rememberPanel();

        // in their current stacking order, so they keep it among themselves
        std::vector<int> ordered;

        for (const auto& w : proc.getPanel().widgets)
            if (isSelected (w.id))
                ordered.push_back (w.id);

        if (! toFront)
            std::reverse (ordered.begin(), ordered.end());

        for (int id : ordered)
            proc.reorderWidget (id, toFront);

        refresh();
    }

    enum class Arrange { left, centre, right, top, middle, bottom, spreadH, spreadV, sameWidth, sameHeight };

    void arrange (Arrange how)
    {
        std::vector<std::pair<int, juce::Rectangle<int>>> items;
        juce::Rectangle<int> all;
        int widest = 0, tallest = 0;

        for (int id : selection)
            if (auto* v = findView (id))
            {
                items.emplace_back (id, v->getBounds());
                all = all.isEmpty() ? v->getBounds() : all.getUnion (v->getBounds());
                widest = juce::jmax (widest, v->getWidth());
                tallest = juce::jmax (tallest, v->getHeight());
            }

        if (items.size() < 2)
            return;

        proc.rememberPanel();
        const bool horizontal = how == Arrange::spreadH;

        if (how == Arrange::spreadH || how == Arrange::spreadV)
        {
            std::sort (items.begin(), items.end(), [horizontal] (const auto& a, const auto& b)
            {
                return horizontal ? a.second.getX() < b.second.getX() : a.second.getY() < b.second.getY();
            });

            int used = 0;

            for (auto& item : items)
                used += horizontal ? item.second.getWidth() : item.second.getHeight();

            const float gap = (float) ((horizontal ? all.getWidth() : all.getHeight()) - used) / (float) (items.size() - 1);
            float at = (float) (horizontal ? all.getX() : all.getY());

            for (auto& item : items)
            {
                auto b = item.second;

                if (horizontal) b.setX (juce::roundToInt (at));
                else            b.setY (juce::roundToInt (at));

                at += (float) (horizontal ? b.getWidth() : b.getHeight()) + gap;
                applyBounds (item.first, b);
            }
        }
        else
        {
            for (auto& item : items)
            {
                auto b = item.second;

                switch (how)
                {
                    case Arrange::left:       b.setX (all.getX()); break;
                    case Arrange::centre:     b.setX (all.getCentreX() - b.getWidth() / 2); break;
                    case Arrange::right:      b.setX (all.getRight() - b.getWidth()); break;
                    case Arrange::top:        b.setY (all.getY()); break;
                    case Arrange::middle:     b.setY (all.getCentreY() - b.getHeight() / 2); break;
                    case Arrange::bottom:     b.setY (all.getBottom() - b.getHeight()); break;
                    case Arrange::sameWidth:  b.setWidth (widest); break;
                    case Arrange::sameHeight: b.setHeight (tallest); break;
                    case Arrange::spreadH:
                    case Arrange::spreadV:    break;
                }

                applyBounds (item.first, b);
            }
        }

        changed();
    }

    // Group, lock, hide and the look clipboard apply to the selection.
    void editSelected (const juce::String& what, const std::function<void (PanelWidget&)>& edit)
    {
        if (selection.empty())
            return;

        proc.rememberPanel (what);

        for (const auto& w : proc.getPanel().widgets)
            if (isSelected (w.id))
            {
                auto copy = w;
                edit (copy);

                if (copy != w)
                    proc.updateWidget (copy);
            }

        refresh();
        changed();
    }

    void groupSelection()
    {
        int next = 1;

        for (const auto& w : proc.getPanel().widgets)
            next = juce::jmax (next, w.group + 1);

        editSelected ("group", [next] (PanelWidget& w) { w.group = next; });
    }

    void ungroupSelection() { editSelected ("ungroup", [] (PanelWidget& w) { w.group = 0; }); }

    bool selectionHas (const std::function<bool (const PanelWidget&)>& test) const
    {
        for (const auto& w : proc.getPanel().widgets)
            if (isSelected (w.id) && test (w))
                return true;

        return false;
    }

    static std::optional<PanelWidget>& styleClipboard() { static std::optional<PanelWidget> c; return c; }

    void copyStyle()
    {
        for (const auto& w : proc.getPanel().widgets)
            if (isSelected (w.id))
            {
                styleClipboard() = w;
                return;
            }
    }

    void pasteStyle()
    {
        if (! styleClipboard().has_value())
            return;

        const auto from = *styleClipboard();
        editSelected ("paste style", [from] (PanelWidget& w) { w.copyLookFrom (from); });
    }

    juce::PopupMenu layerMenu()
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<PanelContent> safe (this);
        const bool any = ! selection.empty();
        const bool grouped = selectionHas ([] (const PanelWidget& w) { return w.group != 0; });
        const bool anyLocked = selectionHas ([] (const PanelWidget& w) { return w.locked; });
        const bool anyHidden = selectionHas ([] (const PanelWidget& w) { return w.hidden; });

        menu.addItem ("Reset style to default", any, false, [safe]
        {
            if (safe != nullptr)
                safe->editSelected ("reset style", [] (PanelWidget& w) { PanelWidget def; def.type = w.type; w.copyLookFrom (def); w.style = 0; });
        });
        menu.addSeparator();
        menu.addItem ("Group  (Ctrl+G)", selection.size() > 1, false, [safe] { if (safe != nullptr) safe->groupSelection(); });
        menu.addItem ("Ungroup  (Ctrl+Shift+G)", grouped, false, [safe] { if (safe != nullptr) safe->ungroupSelection(); });
        menu.addItem (anyLocked ? "Unlock" : "Lock", any, false, [safe, anyLocked]
        {
            if (safe != nullptr)
                safe->editSelected ("lock", [anyLocked] (PanelWidget& w) { w.locked = ! anyLocked; });
        });
        menu.addItem (anyHidden ? "Show" : "Hide", any, false, [safe, anyHidden]
        {
            if (safe != nullptr)
                safe->editSelected ("hide", [anyHidden] (PanelWidget& w) { w.hidden = ! anyHidden; });
        });
        menu.addSeparator();
        menu.addItem ("Copy style", any, false, [safe] { if (safe != nullptr) safe->copyStyle(); });
        menu.addItem ("Paste style", any && styleClipboard().has_value(), false, [safe] { if (safe != nullptr) safe->pasteStyle(); });
        return menu;
    }

    juce::PopupMenu arrangeMenu()
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<PanelContent> safe (this);
        const bool several = selection.size() > 1;

        auto add = [&] (const char* name, Arrange how, bool enabled)
        {
            menu.addItem (name, enabled, false, [safe, how] { if (safe != nullptr) safe->arrange (how); });
        };

        add ("Align left", Arrange::left, several);
        add ("Align centres", Arrange::centre, several);
        add ("Align right", Arrange::right, several);
        add ("Align tops", Arrange::top, several);
        add ("Align middles", Arrange::middle, several);
        add ("Align bottoms", Arrange::bottom, several);
        menu.addSeparator();
        add ("Space evenly across", Arrange::spreadH, selection.size() > 2);
        add ("Space evenly down", Arrange::spreadV, selection.size() > 2);
        add ("Same width", Arrange::sameWidth, several);
        add ("Same height", Arrange::sameHeight, several);
        menu.addSeparator();
        menu.addItem ("Bring to front", ! selection.empty(), false, [safe] { if (safe != nullptr) safe->reorderSelection (true); });
        menu.addItem ("Send to back", ! selection.empty(), false, [safe] { if (safe != nullptr) safe->reorderSelection (false); });
        return menu;
    }

    void addWidgetOfType (WidgetType type, juce::Point<int> position)
    {
        PanelWidget w;
        w.type = type;
        const auto size = defaultWidgetSize (type);
        w.bounds = { position.x, position.y, size.x, size.y };

        if (type == WidgetType::label)
            w.caption = "Label";

        if (type == WidgetType::dropdown)
            w.items = "One, Two, Three";

        proc.rememberPanel();
        const int id = proc.addWidget (w);
        refresh();
        selectOnly (id);
    }

    juce::PopupMenu addMenu (juce::Point<int> position)
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<PanelContent> safe (this);

        for (auto type : kWidgetTypes)
            menu.addItem (widgetTypeLabel (type), [safe, type, position]
            {
                if (safe != nullptr)
                    safe->addWidgetOfType (type, position);
            });

        menu.addSeparator();
        menu.addSubMenu ("Components", componentsMenu (position));
        menu.addSubMenu ("Templates", templatesMenu (position));
        menu.addSeparator();
        {
            const auto lay = proc.getPanel();
            menu.addItem ("Add vertical guide here", [safe, position] { if (safe != nullptr) safe->addGuide (true, position.x); });
            menu.addItem ("Add horizontal guide here", [safe, position] { if (safe != nullptr) safe->addGuide (false, position.y); });
            menu.addItem ("Clear all guides", ! lay.guidesX.empty() || ! lay.guidesY.empty(), false, [safe]
            {
                if (safe != nullptr) { safe->proc.rememberPanel(); safe->proc.setPanelGuides ({}, {}); safe->repaint(); }
            });
        }
        return menu;
    }

    // Built-in starter layouts. Each is a set of controls wired to macros 1..8 that
    // lands at the click position and can then be restyled like anything else.
    static std::vector<PanelWidget> buildTemplate (int which)
    {
        std::vector<PanelWidget> out;
        auto add = [&out] (WidgetType type, int x, int y, int w, int h, const juce::String& caption, int slot = -1, int style = 0)
        {
            PanelWidget c;
            c.type = type;
            c.bounds = { x, y, w, h };
            c.caption = caption;
            c.slot = slot;
            c.style = style;
            out.push_back (c);
        };

        switch (which)
        {
            case 0: // Macro pad: 2 rows of 4 knobs
                for (int i = 0; i < 8; ++i)
                    add (WidgetType::knob, (i % 4) * 100, (i / 4) * 130, 90, 120, "Macro " + juce::String (i + 1), i);
                break;

            case 1: // Mixer: 4 faders with a button under each
                for (int i = 0; i < 4; ++i)
                {
                    add (WidgetType::sliderV, i * 80, 0, 70, 220, "Ch " + juce::String (i + 1), i);
                    add (WidgetType::button, i * 80 + 5, 230, 60, 30, "Mute", i + 4);
                }
                break;

            case 2: // Synth: filter, envelope and a keyboard
                add (WidgetType::label, 0, 0, 200, 24, "Filter");
                add (WidgetType::knob, 0, 28, 90, 120, "Cutoff", 0);
                add (WidgetType::knob, 100, 28, 90, 120, "Resonance", 1);
                add (WidgetType::label, 220, 0, 380, 24, "Envelope");
                for (int i = 0; i < 4; ++i)
                    add (WidgetType::knob, 220 + i * 100, 28, 90, 120, juce::String ("ADSR").substring (i, i + 1) + (i == 0 ? "ttack" : i == 1 ? "ecay" : i == 2 ? "ustain" : "elease"), 2 + i);
                add (WidgetType::keyboard, 0, 160, 600, 90, "Keys");
                break;

            case 3: // Effect rack strip: knobs, XY pad and meter
                add (WidgetType::knob, 0, 0, 90, 120, "Drive", 0);
                add (WidgetType::knob, 100, 0, 90, 120, "Tone", 1);
                add (WidgetType::knob, 200, 0, 90, 120, "Mix", 2);
                add (WidgetType::xy, 310, 0, 160, 160, "Morph", 3);
                out.back().slot2 = 4;
                add (WidgetType::levelMeter, 480, 0, 40, 160, "Out");
                break;
        }

        return out;
    }

    static constexpr int kRuler = 14;

    void addGuide (bool vertical, int at)
    {
        auto lay = proc.getPanel();
        proc.rememberPanel();
        (vertical ? lay.guidesX : lay.guidesY).push_back (at);
        proc.setPanelGuides (lay.guidesX, lay.guidesY);
        repaint();
    }

    juce::PopupMenu templatesMenu (juce::Point<int> position)
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<PanelContent> safe (this);
        const char* names[] = { "Macro pad (8 knobs)", "Mixer (4 faders)", "Synth (filter, envelope, keys)", "Effect strip (knobs, XY, meter)" };

        for (int i = 0; i < 4; ++i)
            menu.addItem (names[i], [safe, i, position]
            {
                if (safe != nullptr)
                    safe->insertTemplate (i, position);
            });

        return menu;
    }

    void insertTemplate (int which, juce::Point<int> position)
    {
        proc.rememberPanel();
        selection.clear();

        for (auto w : buildTemplate (which))
        {
            w.bounds = w.bounds.translated (position.x, position.y);
            selection.insert (proc.addWidget (w));
        }

        refresh();
        changed();
    }

    // Reusable pieces: a selection saved under a name, dropped into any panel later.
    juce::File componentsFolder() const { return proc.getDataFolder().getChildFile ("components"); }

    juce::PopupMenu componentsMenu (juce::Point<int> position)
    {
        juce::PopupMenu menu, remove;
        juce::Component::SafePointer<PanelContent> safe (this);
        const auto files = componentsFolder().findChildFiles (juce::File::findFiles, false, "*.xml");

        for (const auto& f : files)
        {
            menu.addItem (f.getFileNameWithoutExtension(), [safe, f, position]
            {
                if (safe != nullptr)
                    safe->pasteXml (f.loadFileAsString(), position);
            });
            remove.addItem (f.getFileNameWithoutExtension(), [f] { f.deleteFile(); });
        }

        if (files.isEmpty())
            menu.addItem ("(none saved yet)", false, false, nullptr);

        menu.addSeparator();
        menu.addItem ("Save the selection as a component...", ! selection.empty(), false, [safe] { if (safe != nullptr) safe->saveComponent(); });
        menu.addSubMenu ("Delete a component", remove, ! files.isEmpty());
        return menu;
    }

    void saveComponent()
    {
        auto* w = new juce::AlertWindow ("Save as component", "Name this group of controls", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", {}, "Name");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PanelContent> safe (this);

        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            const auto name = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());
            delete w;

            if (r == 1 && safe != nullptr && name.isNotEmpty())
            {
                safe->copySelection();
                const auto folder = safe->componentsFolder();
                folder.createDirectory();
                folder.getChildFile (name + ".xml").replaceWithText (juce::SystemClipboard::getTextFromClipboard());
            }
        }), false);
    }

    void showContextMenu (juce::Point<int> position)
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<PanelContent> safe (this);
        const bool any = ! selection.empty();

        auto add = [&] (const char* name, bool enabled, void (PanelContent::*action)())
        {
            menu.addItem (name, enabled, false, [safe, action] { if (safe != nullptr) (safe.getComponent()->*action)(); });
        };

        menu.addSubMenu ("Add control", addMenu (position));
        menu.addSeparator();
        add ("Cut", any, &PanelContent::cutSelection);
        add ("Copy", any, &PanelContent::copySelection);
        add ("Paste", true, &PanelContent::paste);
        add ("Duplicate", any, &PanelContent::duplicateSelection);
        add ("Delete", any, &PanelContent::deleteSelection);
        menu.addSeparator();
        menu.addSubMenu ("Arrange", arrangeMenu(), any);
        menu.addSubMenu ("Group, lock and style", layerMenu(), any);

        if (selection.size() == 1)
        {
            PanelWidget w;

            for (const auto& x : proc.getPanel().widgets)
                if (x.id == *selection.begin())
                    w = x;

            if (UltrapatcherProcessor::isMacroSlot (w.slot))
            {
                menu.addSeparator();
                juce::PopupMenu midi;
                addMidiMenuItems (midi, proc, w.slot, 20);
                menu.addSubMenu ("MIDI", midi);
                const int slot = w.slot;
                const auto anchor = juce::Rectangle<int> (localPointToGlobal (position), localPointToGlobal (position)).expanded (2);
                menu.showMenuAsync (juce::PopupMenu::Options(), [safe, slot, anchor] (int result)
                {
                    if (safe != nullptr && result >= 20 && result <= 22)
                        handleMidiMenu (safe->proc, slot, result, 20, anchor);
                });
                return;
            }
        }

        menu.showMenuAsync (juce::PopupMenu::Options());
    }

    void paint (juce::Graphics& g) override
    {
        const auto& p = theme::pal();
        const auto behind = background != 0 ? juce::Colour (background) : p.face;
        if (background2 != 0)
        {
            const auto b = getLocalBounds().toFloat();
            const auto c1 = behind, c2 = juce::Colour (background2);
            juce::ColourGradient grad = gradientDirection == 1 ? juce::ColourGradient (c1, b.getX(), 0.0f, c2, b.getRight(), 0.0f, false)
                                      : gradientDirection == 2 ? juce::ColourGradient (c1, b.getX(), b.getY(), c2, b.getRight(), b.getBottom(), false)
                                      : gradientDirection == 3 ? juce::ColourGradient (c1, b.getCentreX(), b.getCentreY(), c2, b.getX(), b.getY(), true)
                                                               : juce::ColourGradient (c1, 0.0f, b.getY(), c2, 0.0f, b.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRect (getLocalBounds());
        }
        else
        {
            g.setColour (behind);
            g.fillRect (getLocalBounds());
        }

        if (backgroundPicture.isValid())
            drawPicture (g, backgroundPicture, getLocalBounds(), backgroundFit);

        classic::bevel (g, getLocalBounds(), false);

        if (editing)
        {
            const auto lay = proc.getPanel();
            g.setColour (juce::Colour (0xff22d3ee).withAlpha (0.8f));

            for (int x : lay.guidesX) g.fillRect (x, 0, 1, getHeight());
            for (int y : lay.guidesY) g.fillRect (0, y, getWidth(), 1);
        }

        if (editing)
        {
            // Rulers along the top and left edges in panel pixels; a click on one drops a guide.
            const auto ink = theme::blackOrWhiteOn (behind);
            g.setColour (behind.overlaidWith (ink.withAlpha (0.12f)));
            g.fillRect (0, 0, getWidth(), kRuler);
            g.fillRect (0, 0, kRuler, getHeight());
            g.setColour (ink.withAlpha (0.6f));
            g.setFont (juce::FontOptions (9.0f));

            for (int x = 0; x < getWidth(); x += 10)
            {
                const bool major = x % 100 == 0;
                g.fillRect (x, major ? 0 : kRuler - (x % 50 == 0 ? 7 : 4), 1, major ? kRuler : (x % 50 == 0 ? 7 : 4));

                if (major && x > 0)
                    g.drawText (juce::String (x), x + 2, 0, 30, 10, juce::Justification::topLeft, false);
            }

            for (int y = 0; y < getHeight(); y += 10)
            {
                const bool major = y % 100 == 0;
                g.fillRect (major ? 0 : kRuler - (y % 50 == 0 ? 7 : 4), y, major ? kRuler : (y % 50 == 0 ? 7 : 4), 1);

                if (major && y > 0)
                {
                    const juce::Graphics::ScopedSaveState save (g);
                    g.addTransform (juce::AffineTransform::rotation (-juce::MathConstants<float>::halfPi, 0.0f, (float) y));
                    g.drawText (juce::String (y), 2, y - 10, 30, 10, juce::Justification::topLeft, false);
                }
            }
        }

        if (editing && showGrid)
        {
            // dots on every grid line, thinned out when the grid is fine
            const int step = grid < 16 ? grid * 4 : grid;
            g.setColour (theme::blackOrWhiteOn (behind).withAlpha (0.35f));

            for (int x = step; x < getWidth(); x += step)
                for (int y = step; y < getHeight(); y += step)
                    g.fillRect (x, y, 1, 1);
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! editing)
            return;

        for (auto& v : views)
        {
            const int id = v->getWidget().id;

            if (isSelected (id))
            {
                g.setColour (theme::readableOn (theme::pal().selection, theme::pal().face));
                g.drawRect (v->getBounds().expanded (1), 2);

                if (selection.size() == 1)
                {
                    // eight handles: the corners and the middle of each side
                    const auto b = v->getBounds();
                    const int hs = juce::jlimit (5, 9, juce::jmin (b.getWidth(), b.getHeight()) / 4);

                    for (int mask : { 1 | 2, 2, 2 | 4, 4, 4 | 8, 8, 8 | 1, 1 })
                    {
                        const int cx = (mask & 1) ? b.getX() : (mask & 4) ? b.getRight() : b.getCentreX();
                        const int cy = (mask & 2) ? b.getY() : (mask & 8) ? b.getBottom() : b.getCentreY();
                        g.fillRect (juce::Rectangle<int> (hs, hs).withCentre ({ cx, cy }));
                    }
                }
            }

            if (id == dropTarget)
            {
                g.setColour (juce::Colour (0xff46c37b));
                g.drawRect (v->getBounds().expanded (2), 3);
            }
        }

        if (marquee)
        {
            const auto r = juce::Rectangle<int> (marqueeStart, marqueeEnd);
            g.setColour (theme::pal().selection.withAlpha (0.18f));
            g.fillRect (r);
            g.setColour (theme::readableOn (theme::pal().selection, theme::pal().face));
            g.drawRect (r, 1);
        }

        if (dropTarget == 0 && dropActive)
        {
            g.setColour (juce::Colour (0xff46c37b));
            g.drawRect (getLocalBounds().reduced (1), 2);
        }
    }

    //==========================================================================
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! editing)
            return;

        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            if (onZoom)
                onZoom (std::exp (w.deltaY * 0.8f), e.getScreenPosition().toFloat());
        }
        else if (onScroll)
        {
            onScroll ({ (e.mods.isShiftDown() ? w.deltaY : w.deltaX) * 160.0f, (e.mods.isShiftDown() ? 0.0f : w.deltaY) * 160.0f });
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! editing)
            return;

        panFrom = e.getScreenPosition().toFloat();

        if (e.mods.isMiddleButtonDown())
            return;

        if (isShowing())
            grabKeyboardFocus();

        const auto p = e.getPosition();

        if (! e.mods.isPopupMenu() && (p.y < kRuler || p.x < kRuler) && hitWidget (p) == nullptr)
        {
            addGuide (p.y < kRuler, p.y < kRuler ? p.x : p.y);
            return;
        }

        if (e.mods.isPopupMenu())
        {
            if (auto* v = hitWidget (p))
            {
                if (! isSelected (v->getWidget().id))
                    selectOnly (v->getWidget().id);
            }
            else
            {
                selectOnly (0);
            }

            showContextMenu (p);
            return;
        }

        const bool additive = e.mods.isShiftDown() || e.mods.isCommandDown();
        moved = false;
        dragCopy = (e.mods.isCtrlDown() || e.mods.isAltDown()) && ! e.mods.isShiftDown();

        // the corner handle of a lone selected widget
        if (selection.size() == 1)
            if (auto* v = findView (*selection.begin()); v != nullptr && edgesAt (v->getBounds(), p) != 0)
            {
                mode = Mode::resize;
                resizeEdges = edgesAt (v->getBounds(), p);
                active = v->getWidget().id;
                startBounds[active] = v->getBounds();
                mouseStart = p;
                return;
            }

        if (auto* v = hitWidget (p))
        {
            const int id = v->getWidget().id;
            wasSelected = isSelected (id);
            clickAdditive = additive;

            if (additive)
            {
                if (wasSelected)
                {
                    selection.erase (id);
                    changed();
                    return;
                }

                selection.insert (id);
                changed();
            }
            else if (! wasSelected)
            {
                selectOnly (id);
            }

            mode = Mode::move;
            active = id;
            mouseStart = p;
            startBounds.clear();

            for (int sel : selection)
                if (auto* sv = findView (sel))
                    startBounds[sel] = sv->getBounds();

            return;
        }

        marqueeBase = additive ? selection : std::set<int>();
        mode = Mode::marquee;
        marquee = true;
        marqueeStart = marqueeEnd = p;

        if (! additive)
        {
            selection.clear();
            changed();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (editing && e.mods.isMiddleButtonDown())
        {
            const auto now = e.getScreenPosition().toFloat();

            if (onPan)
                onPan (now - panFrom);

            panFrom = now;
            return;
        }

        if (! editing)
            return;

        const auto p = e.getPosition();

        if (mode == Mode::marquee)
        {
            marqueeEnd = p;
            selection = marqueeBase;

            for (auto& v : views)
                if (v->onThisPage() && juce::Rectangle<int> (marqueeStart, marqueeEnd).intersects (v->getBounds()))
                    selection.insert (v->getWidget().id);

            changed();
            return;
        }

        if (mode == Mode::none || (! moved && p.getDistanceFrom (mouseStart) < 3))
            return;

        if (! moved)
            proc.rememberPanel();   // one undo step for the whole drag

        if (! moved && dragCopy && mode == Mode::move)
        {
            // Ctrl or Alt: leave the originals where they are and drag out copies
            std::map<int, int> copies;
            std::map<int, juce::Rectangle<int>> copyBounds;

            for (auto& [id, b] : startBounds)
                if (const int copy = proc.duplicateWidget (id); copy != 0)
                {
                    copies[id] = copy;
                    copyBounds[copy] = b;
                }

            if (! copies.empty())
            {
                copyLinks (proc.getPanel().links, copies);
                selection.clear();

                for (auto& [copy, b] : copyBounds)
                {
                    selection.insert (copy);
                    proc.setWidgetBounds (copy, b);
                }

                active = copies.count (active) > 0 ? copies[active] : copyBounds.begin()->first;
                startBounds = copyBounds;
                refresh();
                changed();
            }
        }

        moved = true;
        auto delta = p - mouseStart;

        if (mode == Mode::resize)
        {
            const auto b = startBounds[active];
            const int minSize = 16;
            const auto snapTo = [this] (int v) { return snap ? (v + grid / 2) / grid * grid : v; };
            int l = b.getX(), t = b.getY(), r = b.getRight(), bt = b.getBottom();

            if (resizeEdges & 1) l = snapTo (l + delta.x);
            if (resizeEdges & 4) r = snapTo (r + delta.x);
            if (resizeEdges & 2) t = snapTo (t + delta.y);
            if (resizeEdges & 8) bt = snapTo (bt + delta.y);

            l = juce::jlimit (0, r - minSize, l);
            t = juce::jlimit (0, bt - minSize, t);
            r = juce::jlimit (l + minSize, designW, r);
            bt = juce::jlimit (t + minSize, designH, bt);

            // Shift keeps the proportions; a plugin window always does
            float aspect = 0.0f;

            if (auto* v = findView (active); v != nullptr && v->getWidget().type == WidgetType::pluginGui && v->getWidget().guiAspect > 0.0f)
                aspect = v->getWidget().guiAspect;
            else if (e.mods.isShiftDown())
                aspect = (float) b.getWidth() / (float) juce::jmax (1, b.getHeight());

            if (aspect > 0.0f)
            {
                const bool horizontal = (resizeEdges & 5) != 0;
                int w = r - l, h = bt - t;

                if (horizontal) h = juce::jmax (minSize, juce::roundToInt ((float) w / aspect));
                else            w = juce::jmax (minSize, juce::roundToInt ((float) h * aspect));

                // the edge that was not pulled stays where it is
                if (resizeEdges & 1) l = r - w; else r = l + w;
                if (resizeEdges & 2) t = bt - h; else bt = t + h;

                if (l < 0 || t < 0 || r > designW || bt > designH)
                {
                    l = juce::jmax (0, l);
                    t = juce::jmax (0, t);
                    r = juce::jmin (designW, r);
                    bt = juce::jmin (designH, bt);

                    // shrink the other side to keep the shape
                    const int nw = r - l, nh = bt - t;

                    if ((float) nw / (float) juce::jmax (1, nh) > aspect) { const int w2 = juce::roundToInt ((float) nh * aspect); if (resizeEdges & 1) l = r - w2; else r = l + w2; }
                    else                                                  { const int h2 = juce::roundToInt ((float) nw / aspect); if (resizeEdges & 2) t = bt - h2; else bt = t + h2; }
                }
            }

            applyBounds (active, { l, t, juce::jmax (minSize, r - l), juce::jmax (minSize, bt - t) });
            return;
        }

        // moving: snap the widget you grabbed, and move the rest by the same amount
        if (snap)
        {
            const auto origin = startBounds[active].getPosition();
            const auto target = origin + delta;
            delta = juce::Point<int> ((target.x + grid / 2) / grid * grid, (target.y + grid / 2) / grid * grid) - origin;
        }

        {
            // guides pull the grabbed control's edges and centre within a few pixels
            const auto lay = proc.getPanel();
            const auto moved = startBounds[active].translated (delta.x, delta.y);
            auto pull = [] (const std::vector<int>& guides, int a, int b, int c, int& d)
            {
                int best = 7;

                for (int gd : guides)
                    for (int edge : { a, b, c })
                        if (std::abs (gd - edge) < best) { best = std::abs (gd - edge); d += gd - edge; edge = gd; }
            };
            pull (lay.guidesX, moved.getX(), moved.getCentreX(), moved.getRight(), delta.x);
            pull (lay.guidesY, moved.getY(), moved.getCentreY(), moved.getBottom(), delta.y);
        }

        int minX = 1 << 30, minY = 1 << 30, maxR = 0, maxB = 0;

        for (auto& [id, b] : startBounds)
        {
            minX = juce::jmin (minX, b.getX());      minY = juce::jmin (minY, b.getY());
            maxR = juce::jmax (maxR, b.getRight());  maxB = juce::jmax (maxB, b.getBottom());
        }

        delta.x = juce::jlimit (-minX, juce::jmax (-minX, designW - maxR), delta.x);
        delta.y = juce::jlimit (-minY, juce::jmax (-minY, designH - maxB), delta.y);

        for (auto& [id, b] : startBounds)
            applyBounds (id, b.translated (delta.x, delta.y));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        auto cursor = juce::MouseCursor::NormalCursor;

        if (editing && selection.size() == 1)
            if (auto* v = findView (*selection.begin()))
                switch (edgesAt (v->getBounds(), e.getPosition()))
                {
                    case 1: case 4:  cursor = juce::MouseCursor::LeftRightResizeCursor; break;
                    case 2: case 8:  cursor = juce::MouseCursor::UpDownResizeCursor; break;
                    case 1 | 2:      cursor = juce::MouseCursor::TopLeftCornerResizeCursor; break;
                    case 4 | 2:      cursor = juce::MouseCursor::TopRightCornerResizeCursor; break;
                    case 1 | 8:      cursor = juce::MouseCursor::BottomLeftCornerResizeCursor; break;
                    case 4 | 8:      cursor = juce::MouseCursor::BottomRightCornerResizeCursor; break;
                    default: break;
                }

        setMouseCursor (cursor);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! editing)
            return;

        const bool collapse = mode == Mode::move && ! moved && ! clickAdditive && wasSelected && selection.size() > 1;
        const int id = active;

        mode = Mode::none;
        marquee = false;
        active = 0;
        startBounds.clear();

        if (collapse)
            selectOnly (id);

        repaint();
        changed();   // the inspector shows the new geometry
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (! editing)
            return false;

        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        {
            deleteSelection();
            return true;
        }

        const bool command = key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();

        const auto letter = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

        if (command && (key.getTextCharacter() == '=' || key.getTextCharacter() == '+')) { if (onZoomKey) onZoomKey (1); return true; }
        if (command && key.getTextCharacter() == '-') { if (onZoomKey) onZoomKey (-1); return true; }
        if (command && key.getTextCharacter() == '0') { if (onZoomKey) onZoomKey (0); return true; }
        if (command && letter == 'A') { selectAll(); return true; }
        if (command && letter == 'D') { duplicateSelection(); return true; }
        if (command && letter == 'C') { copySelection(); return true; }
        if (command && letter == 'X') { cutSelection(); return true; }
        if (command && letter == 'V') { paste(); return true; }
        if (command && letter == 'Y') { proc.redoPanel(); return true; }

        if (command && letter == 'G')
        {
            if (key.getModifiers().isShiftDown()) ungroupSelection();
            else                                  groupSelection();

            return true;
        }

        if (command && letter == 'Z')
        {
            if (key.getModifiers().isShiftDown()) proc.redoPanel();
            else                                  proc.undoPanel();

            return true;
        }

        if (key == juce::KeyPress::escapeKey)
        {
            selectOnly (0);
            return true;
        }

        const int step = key.getModifiers().isShiftDown() ? grid : 1;
        juce::Point<int> nudge;

        if (key.isKeyCode (juce::KeyPress::leftKey))       nudge = { -step, 0 };
        else if (key.isKeyCode (juce::KeyPress::rightKey)) nudge = { step, 0 };
        else if (key.isKeyCode (juce::KeyPress::upKey))    nudge = { 0, -step };
        else if (key.isKeyCode (juce::KeyPress::downKey))  nudge = { 0, step };
        else return false;

        if (! selection.empty())
            proc.rememberPanel ("nudge");

        for (int sel : selection)
            if (auto* v = findView (sel))
                applyBounds (sel, v->getBounds().translated (nudge.x, nudge.y));

        changed();
        return true;
    }

    //==========================================================================
    // A parameter dragged from the Parameters list.
    bool isInterestedInDragSource (const SourceDetails& details) override
    {
        NodeUid uid; int index;
        return editing && readParamDrag (details.description, uid, index);
    }

    void itemDragEnter (const SourceDetails& details) override { dropActive = true; itemDragMove (details); }

    void itemDragMove (const SourceDetails& details) override
    {
        auto* v = hitWidget (details.localPosition);
        const int target = v != nullptr && widgetIsInteractive (v->getWidget().type) ? v->getWidget().id : 0;

        if (target != dropTarget)
        {
            dropTarget = target;
            repaint();
        }
    }

    void itemDragExit (const SourceDetails&) override
    {
        dropActive = false;
        dropTarget = 0;
        repaint();
    }

    void itemDropped (const SourceDetails& details) override
    {
        NodeUid uid; int index;
        const bool ok = readParamDrag (details.description, uid, index);
        const int target = dropTarget;

        dropActive = false;
        dropTarget = 0;

        if (! ok)
            return;

        if (target != 0 || hitWidget (details.localPosition) == nullptr)
            proc.rememberPanel();

        if (target != 0)
        {
            proc.bindParamToWidget (target, uid, index);
            refresh();
            selectOnly (target);
        }
        else if (hitWidget (details.localPosition) == nullptr)
        {
            const int id = proc.bindParamToNewWidget (uid, index, details.localPosition);
            refresh();

            if (id != 0)
                selectOnly (id);
        }

        repaint();
    }

private:
    enum class Mode { none, move, resize, marquee };

    // Which edges a point grabs on a selected control: 1 left, 2 top, 4 right, 8 bottom (0: none).
    // Corners are a small square; the sides are a thin strip inside the edge.
    static int edgesAt (juce::Rectangle<int> b, juce::Point<int> p)
    {
        if (! b.expanded (4).contains (p))
            return 0;

        const int small = juce::jmin (b.getWidth(), b.getHeight());
        const int corner = juce::jmin (kHandle, small / 3), side = juce::jmin (6, juce::jmax (2, small / 5));
        const int dl = p.x - b.getX(), dr = b.getRight() - p.x, dt = p.y - b.getY(), db = b.getBottom() - p.y;
        int mask = 0;

        if (dl <= corner && dt <= corner) mask = 1 | 2;
        else if (dr <= corner && dt <= corner) mask = 4 | 2;
        else if (dl <= corner && db <= corner) mask = 1 | 8;
        else if (dr <= corner && db <= corner) mask = 4 | 8;
        else if (dl <= side) mask = 1;
        else if (dr <= side) mask = 4;
        else if (dt <= side) mask = 2;
        else if (db <= side) mask = 8;

        return mask;
    }

    int resizeEdges = 0;

    WidgetView* hitWidget (juce::Point<int> p) const
    {
        for (int i = (int) views.size(); --i >= 0;)
            if (views[(size_t) i]->getBounds().contains (p))
                return views[(size_t) i].get();

        return nullptr;
    }

    void applyBounds (int id, juce::Rectangle<int> b)
    {
        if (auto* locked = findView (id))
            if (locked->getWidget().locked)
                return;

        proc.setWidgetBounds (id, b);

        if (auto* v = findView (id))
        {
            for (const auto& w : proc.getPanel().widgets)
                if (w.id == id)
                    b = w.bounds;   // the model's clamped result

            v->setBounds (b);
        }

        repaint();
    }

    // Picking one member of a group picks them all.
    void expandGroups()
    {
        std::set<int> groups;

        for (int id : selection)
            if (auto* v = findView (id))
                if (v->getWidget().group != 0)
                    groups.insert (v->getWidget().group);

        if (groups.empty())
            return;

        for (auto& v : views)
            if (groups.count (v->getWidget().group) != 0)
                selection.insert (v->getWidget().id);
    }

    void changed()
    {
        expandGroups();
        repaint();

        if (onSelectionChanged)
            onSelectionChanged();
    }

    void timerCallback() override
    {
        if (! editing && ! layout.links.empty() && isShowing())
            applyEffective();

        for (auto& v : views)
            v->tick();
    }

    UltrapatcherProcessor& proc;
    std::vector<std::unique_ptr<WidgetView>> views;
    PanelLayout layout;
    std::set<int> selection;
    int designW = 900, designH = 520;
    bool editing = false;

    juce::Point<float> panFrom;
    Mode mode = Mode::none;
    int active = 0;
    std::map<int, juce::Rectangle<int>> startBounds;
    juce::Point<int> mouseStart;
    bool dragCopy = false, moved = false, wasSelected = false, clickAdditive = false;

    bool marquee = false;
    std::set<int> marqueeBase;
    juce::Point<int> marqueeStart, marqueeEnd;

    int dropTarget = 0;
    bool dropActive = false;

    juce::uint32 background = 0, background2 = 0;
    int gradientDirection = 0;
    int backgroundFit = 0;
    juce::String backgroundData;
    juce::Image backgroundPicture;
};

//==============================================================================
// Properties of the selected widget, of several at once (their shared looks),
// or of the panel when nothing is selected.
class PanelInspector : public juce::Component
{
public:
    PanelInspector (UltrapatcherProcessor& p, PanelContent& c) : proc (p), content (c)
    {
        addAndMakeVisible (title);
        title.setFont (fontOf (14.0f, juce::Font::bold));

        for (auto* row : rows())
        {
            addChildComponent (row->label);
            row->label.setFont (fontOf (12.5f));

            for (auto* control : row->controls)
                addChildComponent (control);
        }

        for (auto* b : { &duplicateButton, &deleteButton, &frontButton, &backButton })
            addChildComponent (b);

        for (auto* t : { &xEdit, &yEdit, &wEdit, &hEdit })
        {
            t->setInputRestrictions (5, "0123456789");
            t->onReturnKey = [this] { applyGeometry(); };
            t->onFocusLost = [this] { applyGeometry(); };
        }

        caption.onTextChange = [this] { change ("caption", [this] (PanelWidget& w) { w.caption = caption.getText(); }); };
        items.onTextChange   = [this] { change ("items", [this] (PanelWidget& w) { w.items = items.getText(); }); };
        source.onChange = [this]
        {
            change ("source", [this] (PanelWidget& w)
            {
                w.slot = source.getSelectedId() <= 1 ? -1 : source.getSelectedId() - 2;
            });
        };
        source2.onChange = [this]
        {
            change ("source2", [this] (PanelWidget& w)
            {
                w.slot2 = source2.getSelectedId() <= 1 ? -1 : source2.getSelectedId() - 2;
            });
        };
        styleBox.onChange = [this]
        {
            if (styleBox.getSelectedId() > 0)
                change ("style", [this] (PanelWidget& w) { w.style = styleBox.getSelectedId() - 1; });
        };
        textSizeBox.onChange = [this]
        {
            if (textSizeBox.getSelectedId() > 0)
                change ("textSize", [this] (PanelWidget& w) { w.textSize = textSizeBox.getSelectedId() == 1 ? 0 : textSizeBox.getSelectedId(); });
        };
        valueToggle.onClick = [this] { change ("value", [this] (PanelWidget& w) { w.showValue = valueToggle.getToggleState(); }); };

        swatches::setUp (colourBox, "Auto (follow the source)", [this] (juce::uint32 argb)
        {
            change ("colour", [argb] (PanelWidget& w) { w.colour = argb; });
        });
        swatches::setUp (textColourBox, "Auto (follow the theme)", [this] (juce::uint32 argb)
        {
            change ("textColour", [argb] (PanelWidget& w) { w.textColour = argb; });
        });
        swatches::setUp (backgroundBox, "Theme", [this] (juce::uint32 argb)
        {
            proc.rememberPanel ("background");
            const auto layout = proc.getPanel();
            proc.setPanelBackground (argb, layout.backgroundImage, layout.backgroundFit);
            content.refresh();
        });

        labelToggle.onClick = [this] { change ("label", [this] (PanelWidget& w) { w.showLabel = labelToggle.getToggleState(); }); };
        macroLooksButton.onClick = [this] { Overlay::show (*this, std::make_unique<MacroLookEditor> (proc, 0, true), "Macro looks"); };
        hideLabelsToggle.onClick = [this]
        {
            proc.rememberPanel();
            proc.setPanelHideLabels (hideLabelsToggle.getToggleState());
            content.refresh();
        };
        iconButton.onClick = [this] { chooseIcon(); };
        ticksButton.onClick = [this] { chooseSteps(); };
        linksButton.onClick = [this] { showLinks(); };
        gradientDirBox.addItemList ({ "Top to bottom", "Left to right", "Diagonal", "Radial" }, 1);
        gradientDirBox.onChange = [this]
        {
            proc.rememberPanel ("gradient");
            proc.setPanelGradient (proc.getPanel().background2, gradientDirBox.getSelectedId() - 1);
            content.refresh();
        };
        swatches::setUp (gradientBox, "None", [this] (juce::uint32 argb)
        {
            proc.rememberPanel ("gradient");
            proc.setPanelGradient (argb, gradientDirBox.getSelectedId() > 0 ? gradientDirBox.getSelectedId() - 1 : 0);
            content.refresh();
        });
        visibilityButton.onClick = [this] { showVisibilityMenu(); };
        pageBox.onChange = [this]
        {
            if (! populating)
                change ("page", [this] (PanelWidget& w) { w.page = pageBox.getSelectedId() - 2; });
        };
        gotoBox.onChange = [this]
        {
            if (! populating)
                change ("jump", [this] (PanelWidget& w) { w.gotoPage = gotoBox.getSelectedId() - 2; });
        };
        lookDetailsButton.onClick = [this]
        {
            juce::Component::SafePointer<PanelInspector> safe (this);
            Overlay::show (*this, std::make_unique<LookDetails> (proc.getDataFolder(),
                [safe] { return safe != nullptr ? safe->current : PanelWidget(); },
                [safe] (const juce::String& what, const std::function<void (PanelWidget&)>& edit)
                {
                    if (safe != nullptr)
                        safe->change (what, edit);
                }), "Look, value and layer details");
        };

        audioBox.addItemList ({ "Output", "Input (dry)" }, 1);
        audioBox.onChange = [this]
        {
            const int id = audioBox.getSelectedId();
            const int module = id >= 10 ? id - 10 : 0;   // ids from 10 are visualizer modules (their node uid + 10)
            change ("vizInput", [id, module] (PanelWidget& w) { w.vizInput = id == 2; w.vizModule = module; });
        };
        speedBox.addItemList ({ "Slow", "Medium", "Fast" }, 1);
        speedBox.onChange = [this] { change ("vizSpeed", [this] (PanelWidget& w) { w.vizSpeed = speedBox.getSelectedId() - 1; }); };

        for (int percent : { 0, 25, 50, 75, 90 })
            smoothingBox.addItem (percent == 0 ? juce::String ("Off") : juce::String (percent) + "%", percent + 1);

        smoothingBox.onChange = [this]
        {
            if (smoothingBox.getSelectedId() > 0)
                change ("vizSmoothing", [this] (PanelWidget& w) { w.vizSmoothing = smoothingBox.getSelectedId() - 1; });
        };

        modeBox.addItemList (LevelMeter::modeNames(), 1);
        modeBox.onChange = [this] { change ("meterMode", [this] (PanelWidget& w) { w.meterMode = modeBox.getSelectedId() - 1; }); };
        holdToggle.onClick = [this] { change ("meterHold", [this] (PanelWidget& w) { w.meterHold = holdToggle.getToggleState(); }); };

        for (int db : { 48, 60, 72, 96 })
            rangeBox.addItem (juce::String (db) + " dB", db);

        rangeBox.onChange = [this]
        {
            if (rangeBox.getSelectedId() > 0)
                change ("vizRange", [this] (PanelWidget& w) { w.vizRange = rangeBox.getSelectedId(); });
        };

        for (int n = 1; n <= 7; ++n)
            octavesBox.addItem (juce::String (n), n);

        for (int n = 0; n <= 8; ++n)
            lowBox.addItem (juce::MidiMessage::getMidiNoteName (n * 12, true, true, 3), n + 1);   // as printed on the keys

        guiBox_.onChange = [this]
        {
            const int id = guiBox_.getSelectedId();
            const int node = id >= 10 && id - 10 < (int) guiNodes.size() ? (int) guiNodes[(size_t) id - 10] : 0;
            change ("guiNode", [node] (PanelWidget& w) { w.guiNode = node; w.guiAspect = 0.0f; });

            // learn the new plugin's window shape now, so the box can follow it while you design
            if (node != 0 && current.id != 0)
                if (const float a = PluginGuiHolder::probeAspect (proc, (NodeUid) node); a > 0.0f)
                    content.applyGuiAspect (current.id, a);
        };

        linkBox.onChange = [this]
        {
            const int id = linkBox.getSelectedId();
            const int link = id == 1 ? 0 : id == 2 ? -1 : id >= 10 && id - 10 < (int) keyNodes.size() ? (int) keyNodes[(size_t) id - 10] : 0;
            change ("keyLink", [link] (PanelWidget& w) { w.keyLink = link; });
        };
        momentaryOpt.onClick = [this] { change ("momentary", [this] (PanelWidget& w) { w.momentary = momentaryOpt.getToggleState(); }); };
        ticksOpt.onClick = [this] { change ("ticks", [this] (PanelWidget& w) { w.ticks = ticksOpt.getToggleState(); }); };
        glowOpt.onClick = [this] { change ("glow", [this] (PanelWidget& w) { w.glow = glowOpt.getToggleState(); }); };
        roundedOpt.onClick = [this] { change ("rounded", [this] (PanelWidget& w) { w.rounded = roundedOpt.getToggleState(); }); };
        thickBox.addItemList (thicknessNames(), 1);
        thickBox.onChange = [this] { change ("thickness", [this] (PanelWidget& w) { w.thickness = thickBox.getSelectedId() - 1; }); };
        theme::fillThemeBox (themeBox);
        themeBox.onChange = [this] { const auto id = theme::themeChoiceOf (themeBox); change ("theme", [id] (PanelWidget& w) { w.theme = id; }); };
        keyBarToggle.onClick = [this] { change ("keyBar", [this] (PanelWidget& w) { w.keyBar = keyBarToggle.getToggleState(); }); };
        octavesBox.onChange = [this] { change ("keyOctaves", [this] (PanelWidget& w) { w.keyOctaves = octavesBox.getSelectedId(); }); };
        lowBox.onChange = [this] { change ("keyLow", [this] (PanelWidget& w) { w.keyLow = lowBox.getSelectedId() - 1; }); };

        textSizeBox.addItem ("Auto", 1);

        for (int size : { 10, 12, 14, 18, 24, 32, 48 })
            textSizeBox.addItem (juce::String (size), size);

        backgroundFitBox.addItemList (pictureFitNames(), 1);
        backgroundFitBox.onChange = [this]
        {
            const auto layout = proc.getPanel();
            const int fit = backgroundFitBox.getSelectedId() - 1;

            if (fit >= 0 && fit != layout.backgroundFit)
            {
                proc.rememberPanel();
                proc.setPanelBackground (layout.background, layout.backgroundImage, fit);
                content.refresh();
            }
        };

        pictureButton.onClick = [this]
        {
            choosePicture ([this] (const juce::String& data)
            {
                change ("picture", [&data] (PanelWidget& w) { w.image = data; });
            });
        };
        backgroundChoose.onClick = [this] { choosePicture ([this] (const juce::String& data) { setBackgroundPicture (data); }); };
        backgroundClear.onClick = [this] { setBackgroundPicture ({}); };

        duplicateButton.onClick = [this] { content.duplicateSelection(); };
        deleteButton.onClick    = [this] { content.deleteSelection(); };
        frontButton.onClick     = [this] { content.reorderSelection (true); };
        backButton.onClick      = [this] { content.reorderSelection (false); };

        refresh();
    }

    std::function<void()> onHeightChanged;

    int getPreferredHeight() const { return preferredHeight; }

    void refresh()
    {
        const juce::ScopedValueSetter<bool> guard (refreshing, true);
        const auto selection = content.getSelection();
        const auto layout = proc.getPanel();

        current = {};
        mode = selection.empty() ? Mode::panel : selection.size() == 1 ? Mode::single : Mode::multi;

        for (const auto& w : layout.widgets)
            if (! selection.empty() && w.id == selection.front())
                current = w;

        if (current.id == 0)
            mode = Mode::panel;

        const bool single = mode == Mode::single, panelMode = mode == Mode::panel;
        const auto type = current.type;

        const auto shownMacros = proc.getShownMacros(), shownMods = proc.getShownModulators();
        const auto isShownMacro = [&] (int slot) { return std::find (shownMacros.begin(), shownMacros.end(), slot) != shownMacros.end(); };
        const auto isShownMod = [&] (int index) { return std::find (shownMods.begin(), shownMods.end(), index) != shownMods.end(); };

        // sources: knobs by name, and modulators for a control that only watches
        source.clear (juce::dontSendNotification);
        source2.clear (juce::dontSendNotification);
        source.addItem ("(none)", 1);
        source2.addItem ("(none)", 1);

        if (single && type == WidgetType::modulator)
        {
            source.clear (juce::dontSendNotification);
            source.addItem ("(none)", 1);

            for (int m = 0; m < proc.getNumModulators(); ++m)
                if (m < UltrapatcherProcessor::kMods || m == current.slot || isShownMod (m))
                    source.addItem ("Modulator " + juce::String (m + 1) + ": " + proc.getSourceName (UltrapatcherProcessor::modSlot (m)), 2 + m);
        }
        else
        {
            for (int i = 0; i < UltrapatcherProcessor::kMaxMacros; ++i)
            {
                if (i >= UltrapatcherProcessor::kPoolSize && ! isShownMacro (i) && i != current.slot && i != current.slot2)
                    continue;

                const auto name = "Macro " + juce::String (i + 1) + ": " + proc.getSourceName (i);
                source.addItem (name, 2 + i);
                source2.addItem (name, 2 + i);
            }

            if (single && widgetOnlyWatches (type))
                for (int m = 0; m < proc.getNumModulators(); ++m)
                    if (m < UltrapatcherProcessor::kMods || isShownMod (m) || UltrapatcherProcessor::modSlot (m) == current.slot)
                        source.addItem (proc.getSourceName (UltrapatcherProcessor::modSlot (m)), 2 + UltrapatcherProcessor::modSlot (m));

            // an interactive control may instead be bound to one setting of a modulator: rate, shape, division ...
            if (single && widgetIsInteractive (type) && type != WidgetType::xy)
                for (int m = 0; m < proc.getNumModulators(); ++m)
                {
                    if (m >= UltrapatcherProcessor::kMods && ! isShownMod (m) && UltrapatcherProcessor::modOfParamSlot (current.slot) != m)
                        continue;

                    juce::PopupMenu sub;

                    if (auto* mod = proc.getModulator (m))
                        for (int p = 0; p < mod->getParameters().size() && p < UltrapatcherProcessor::kModParamsEach; ++p)
                            sub.addItem (2 + UltrapatcherProcessor::modParamSlot (m, p), mod->getParameters()[p]->getName (40));

                    source.getRootMenu()->addSubMenu ("Modulator " + juce::String (m + 1) + " setting", sub);
                }
        }

        const auto styles = single ? widgetStyleNames (type) : juce::StringArray();
        styleBox.clear (juce::dontSendNotification);
        styleBox.addItemList (styles, 1);
        styleRow.label.setText (type == WidgetType::label ? "Alignment" : type == WidgetType::image ? "Picture size"
                                : type == WidgetType::visualizer ? "Type" : "Style",
                                juce::dontSendNotification);

        if (panelMode)
        {
            title.setText ("Panel", juce::dontSendNotification);
            wEdit.setText (juce::String (layout.width), false);
            hEdit.setText (juce::String (layout.height), false);
            swatches::show (backgroundBox, layout.background);
            swatches::show (gradientBox, layout.background2);
            gradientDirBox.setSelectedId (layout.gradientDirection + 1, juce::dontSendNotification);
            hideLabelsToggle.setToggleState (layout.hideLabels, juce::dontSendNotification);
            linksButton.setButtonText ("All links (" + juce::String ((int) layout.links.size()) + ")...");
            backgroundFitBox.setSelectedId (layout.backgroundFit + 1, juce::dontSendNotification);
            backgroundClear.setEnabled (layout.backgroundImage.isNotEmpty());
        }
        else
        {
            title.setText (single ? widgetTypeLabel (type) : juce::String ((int) selection.size()) + " controls selected",
                           juce::dontSendNotification);
            caption.setText (current.caption, false);

            {
                static const char* modes[] = { "Always shown", "While above level", "While below level", "While on", "While off" };
                visibilityButton.setButtonText (current.condMode == 0 ? juce::String (modes[0])
                                                : juce::String (modes[current.condMode]) + (current.condMode <= 2 ? " " + juce::String (current.condLevel) + "%" : juce::String())
                                                    + ": " + proc.getSourceName (current.condSlot));
            }

            if (items.getText() != current.items)
                items.setText (current.items, false);

            source.setSelectedId (current.slot < 0 ? (type == WidgetType::modulator ? 2 : 1) : 2 + current.slot, juce::dontSendNotification);
            source2.setSelectedId (current.slot2 < 0 ? 1 : 2 + current.slot2, juce::dontSendNotification);
            styleBox.setSelectedId (juce::jmin (current.style, styles.size() - 1) + 1, juce::dontSendNotification);
            swatches::show (colourBox, current.colour);
            swatches::show (textColourBox, current.textColour);
            labelToggle.setToggleState (current.showLabel, juce::dontSendNotification);
            iconButton.setButtonText (current.icon.isSet() ? "Icon: " + current.icon.name : juce::String ("Choose icon..."));
            ticksButton.setButtonText (current.steps > 1 ? juce::String (current.steps) + " positions..."
                                       : proc.getSlotSteps (current.slot) > 1 ? juce::String ("From the macro...")
                                                                              : juce::String ("Smooth..."));
            audioBox.clear (juce::dontSendNotification);
            audioBox.addItemList ({ "Output", "Input (dry)" }, 1);

            for (const auto& n : proc.getPatchNodes())
                if (current.type == WidgetType::visualizer)
                  if (auto* provider = dynamic_cast<TapProvider*> (proc.getNodeProcessor (n.uid)); provider != nullptr && provider->getTapSource() != nullptr)
                    audioBox.addItem ("Module: " + n.name, (int) n.uid + 10);

            audioBox.setSelectedId (current.vizModule != 0 ? current.vizModule + 10 : current.vizInput ? 2 : 1, juce::dontSendNotification);
            speedBox.setSelectedId (current.vizSpeed + 1, juce::dontSendNotification);
            smoothingBox.setSelectedId (current.vizSmoothing + 1, juce::dontSendNotification);
            rangeBox.setSelectedId (current.vizRange, juce::dontSendNotification);
            modeBox.setSelectedId (current.meterMode + 1, juce::dontSendNotification);
            holdToggle.setToggleState (current.meterHold, juce::dontSendNotification);
            octavesBox.setSelectedId (current.keyOctaves, juce::dontSendNotification);
            keyBarToggle.setToggleState (current.keyBar, juce::dontSendNotification);
            momentaryOpt.setToggleState (current.momentary, juce::dontSendNotification);
            ticksOpt.setToggleState (current.ticks, juce::dontSendNotification);
            glowOpt.setToggleState (current.glow, juce::dontSendNotification);
            roundedOpt.setToggleState (current.rounded, juce::dontSendNotification);
            thickBox.setSelectedId (current.thickness + 1, juce::dontSendNotification);
            theme::fillThemeBox (themeBox);
            theme::showThemeChoice (themeBox, current.theme);

            keyNodes = proc.getKeyboardNodes();
            linkBox.clear (juce::dontSendNotification);
            linkBox.addItem ("Follow the first keyboard", 1);
            linkBox.addItem ("Play on its own", 2);

            for (size_t i = 0; i < keyNodes.size(); ++i)
                linkBox.addItem ("Keyboard " + juce::String (i + 1), 10 + (int) i);

            const auto at = std::find (keyNodes.begin(), keyNodes.end(), (NodeUid) current.keyLink);
            linkBox.setSelectedId (current.keyLink == 0 ? 1 : at != keyNodes.end() ? 10 + (int) (at - keyNodes.begin()) : 2,
                                   juce::dontSendNotification);
            lowBox.setSelectedId (current.keyLow + 1, juce::dontSendNotification);

            const auto links = std::count_if (layout.links.begin(), layout.links.end(), [this] (const PanelLink& l)
            {
                return l.driver == current.id || l.target == current.id;
            });
            linksButton.setButtonText ("Links (" + juce::String ((int) links) + ")...");
            textSizeBox.setSelectedId (current.textSize == 0 ? 1 : current.textSize, juce::dontSendNotification);

            // a size from another preset that the list does not offer
            if (current.textSize != 0 && textSizeBox.getSelectedId() == 0)
                textSizeBox.setText (juce::String (current.textSize), juce::dontSendNotification);
            valueToggle.setToggleState (current.showValue, juce::dontSendNotification);
            xEdit.setText (juce::String (current.bounds.getX()), false);
            yEdit.setText (juce::String (current.bounds.getY()), false);
            wEdit.setText (juce::String (current.bounds.getWidth()), false);
            hEdit.setText (juce::String (current.bounds.getHeight()), false);
        }

        const bool picture = single && type == WidgetType::image;
        const bool viz = single && type == WidgetType::visualizer;
        const bool piano = single && type == WidgetType::keyboard;
        const bool meter = single && type == WidgetType::levelMeter;
        const bool guiBox = single && type == WidgetType::pluginGui;

        guiNodes.clear();
        guiBox_.clear (juce::dontSendNotification);
        guiBox_.addItem ("(none)", 1);

        for (const auto& n : proc.getPatchNodes())
            if (! n.isIO && n.subtitle != "Chain mixer" && n.subtitle != "Rack master")
            {
                guiNodes.push_back (n.uid);
                guiBox_.addItem (n.name, 10 + (int) guiNodes.size() - 1);
            }

        {
            const auto at = std::find (guiNodes.begin(), guiNodes.end(), (NodeUid) current.guiNode);
            guiBox_.setSelectedId (at != guiNodes.end() ? 10 + (int) (at - guiNodes.begin()) : 1, juce::dontSendNotification);
        }

        guiRow.setVisible (guiBox);
        captionRow.setVisible (single && ! picture && ! viz && ! piano && ! meter && ! guiBox);
        octavesRow.setVisible (piano);
        linkRow.setVisible (piano);
        keyBarRow.setVisible (piano);
        lowRow.setVisible (piano);
        labelRow.setVisible (! panelMode && (! single || widgetHasCaption (type)));
        iconRow.setVisible (single && widgetCanHaveIcon (type));
        ticksRow.setVisible (single && widgetCanStep (type));
        audioRow.setVisible (viz || meter);
        modeRow.setVisible (meter);
        holdRow.setVisible (meter);

        {
            const auto opts = widgetOptions (type);
            momentaryRow.setVisible (single && type == WidgetType::button);
            lookTicksRow.setVisible (single && opts.ticks);
            lookGlowRow.setVisible (single && opts.glow);
            lookRoundRow.setVisible (single && opts.rounded);
            lookThickRow.setVisible (single && opts.thickness);
            themeRow.setVisible (single);
            lookDetailsRow.setVisible (! panelMode);
        }

        speedRow.setVisible (viz);
        smoothingRow.setVisible (viz);
        rangeRow.setVisible (viz || meter);
        linksRow.setVisible (single || panelMode);
        hideLabelsRow.setVisible (panelMode);
        macroLooksRow.setVisible (panelMode);
        sourceRow.setVisible (single && (widgetHasSource (type) || type == WidgetType::modulator));
        sourceRow.label.setText (type == WidgetType::modulator ? "Modulator" : "Source", juce::dontSendNotification);
        source2Row.setVisible (single && type == WidgetType::xy);
        styleRow.setVisible (! styles.isEmpty());
        itemsRow.setVisible (single && type == WidgetType::dropdown);
        pictureRow.setVisible (picture);
        colourRow.setVisible (! panelMode && ! picture && ! guiBox);
        textColourRow.setVisible (! panelMode && ! picture && ! viz && ! piano && ! meter && ! guiBox);
        textSizeRow.setVisible (! panelMode && ! picture && ! viz && ! piano && ! meter && ! guiBox);
        valueRow.setVisible (single && (type == WidgetType::knob || type == WidgetType::sliderV || type == WidgetType::sliderH));
        positionRow.setVisible (single);
        sizeRow.setVisible (single || panelMode);
        backgroundRow.setVisible (panelMode);
        backgroundPictureRow.setVisible (panelMode);
        backgroundFitRow.setVisible (panelMode);
        gradientRow.setVisible (panelMode);
        visibilityRow.setVisible (single);

        {
            const int pageCount = proc.getPanel().pageCount();
            populating = true;
            pageBox.clear (juce::dontSendNotification);
            gotoBox.clear (juce::dontSendNotification);
            pageBox.addItem ("Every page", 1);
            gotoBox.addItem ("Nowhere", 1);

            for (int i = 0; i < pageCount; ++i)
            {
                pageBox.addItem (proc.getPanelPageName (i), i + 2);
                gotoBox.addItem (proc.getPanelPageName (i), i + 2);
            }

            pageBox.setSelectedId (current.page + 2, juce::dontSendNotification);
            gotoBox.setSelectedId (current.gotoPage + 2, juce::dontSendNotification);
            populating = false;
            pageRow.setVisible (single && pageCount > 1);
            gotoRow.setVisible (single && pageCount > 1 && type == WidgetType::button && current.slot < 0);
        }

        for (auto* b : { &duplicateButton, &deleteButton, &frontButton, &backButton })
            b->setVisible (! panelMode);

        const int before = preferredHeight;
        resized();

        if (preferredHeight != before && onHeightChanged)
            onHeightChanged();
    }

    void lookAndFeelChanged() override
    {
        for (auto* t : { &caption, &items, &xEdit, &yEdit, &wEdit, &hEdit })
            theme::refreshEditor (*t);
    }

    void paint (juce::Graphics& g) override { theme::panel (g, getLocalBounds()); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (10).withHeight (2000);
        title.setBounds (area.removeFromTop (24));
        area.removeFromTop (6);

        for (auto* row : rows())
        {
            if (! row->visible)
                continue;

            row->label.setBounds (area.removeFromTop (18));
            auto line = area.removeFromTop (26);
            const int count = (int) row->controls.size();
            const int width = (line.getWidth() - (count - 1) * 6) / count;

            for (auto* control : row->controls)
            {
                control->setBounds (line.removeFromLeft (width));
                line.removeFromLeft (6);
            }

            area.removeFromTop (6);
        }

        if (duplicateButton.isVisible())
        {
            area.removeFromTop (4);

            for (auto pair : { std::make_pair (&duplicateButton, &deleteButton), std::make_pair (&frontButton, &backButton) })
            {
                auto line = area.removeFromTop (28);
                pair.first->setBounds (line.removeFromLeft (line.getWidth() / 2 - 3));
                line.removeFromLeft (6);
                pair.second->setBounds (line);
                area.removeFromTop (6);
            }
        }

        preferredHeight = area.getY() + 6;
    }

private:
    enum class Mode { panel, single, multi };

    // A caption above one or two controls.
    struct Row
    {
        Row (const char* text, std::initializer_list<juce::Component*> c) : controls (c)
        {
            label.setText (text, juce::dontSendNotification);
        }

        void setVisible (bool shouldShow)
        {
            visible = shouldShow;
            label.setVisible (shouldShow);

            for (auto* control : controls)
                control->setVisible (shouldShow);
        }

        juce::Label label;
        std::vector<juce::Component*> controls;
        bool visible = false;
    };

    std::vector<Row*> rows()
    {
        return { &captionRow, &labelRow, &iconRow, &sourceRow, &source2Row, &styleRow, &modeRow, &holdRow, &audioRow, &speedRow,
                 &smoothingRow, &rangeRow, &octavesRow, &lowRow, &linkRow, &keyBarRow, &guiRow, &momentaryRow, &lookTicksRow, &lookGlowRow, &lookRoundRow, &lookThickRow, &themeRow, &lookDetailsRow, &itemsRow, &ticksRow, &pictureRow, &colourRow, &textColourRow, &textSizeRow,
                 &valueRow, &linksRow, &positionRow, &sizeRow, &hideLabelsRow, &macroLooksRow, &backgroundRow, &backgroundPictureRow,
                 &backgroundFitRow, &gradientRow, &visibilityRow, &pageRow, &gotoRow };
    }

    void showVisibilityMenu()
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<PanelInspector> safe (this);
        const auto set = [safe] (std::function<void (PanelWidget&)> f)
        {
            if (safe != nullptr)
                safe->change ("visibility", f);
        };
        static const char* modes[] = { "Always shown", "While the source is above a level", "While the source is below a level", "While the source is on", "While the source is off" };

        for (int m = 0; m < 5; ++m)
            menu.addItem (modes[m], true, current.condMode == m, [set, m] { set ([m] (PanelWidget& w) { w.condMode = m; }); });

        juce::PopupMenu src;

        for (int slot : proc.getShownMacros())
            src.addItem (proc.getSourceName (slot), true, current.condSlot == slot, [set, slot] { set ([slot] (PanelWidget& w) { w.condSlot = slot; if (w.condMode == 0) w.condMode = 3; }); });

        for (int m : proc.getShownModulators())
        {
            const int slot = UltrapatcherProcessor::modSlot (m);
            src.addItem (proc.getSourceName (slot), true, current.condSlot == slot, [set, slot] { set ([slot] (PanelWidget& w) { w.condSlot = slot; if (w.condMode == 0) w.condMode = 3; }); });
        }

        juce::PopupMenu level;

        for (int pct = 10; pct <= 90; pct += 10)
            level.addItem (juce::String (pct) + "%", true, current.condLevel == pct, [set, pct] { set ([pct] (PanelWidget& w) { w.condLevel = pct; }); });

        menu.addSeparator();
        menu.addSubMenu ("Source", src);
        menu.addSubMenu ("Level", level);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&visibilityButton));
    }

    // One control, wherever the selection has gone since a dialog was opened.
    void changeWidget (int id, const juce::String& what, const std::function<void (PanelWidget&)>& apply)
    {
        for (auto w : proc.getPanel().widgets)
        {
            if (w.id != id)
                continue;

            const auto original = w;
            apply (w);

            if (w != original)
            {
                proc.rememberPanel (what + juce::String (id));
                proc.updateWidget (w);
                content.refresh();
                refresh();
            }
        }
    }

    void chooseIcon()
    {
        juce::Component::SafePointer<PanelInspector> safe (this);
        const int id = current.id;

        Overlay::show (*this, std::make_unique<IconBrowser> (current.icon, proc.getIconFolder(), [safe, id] (const IconSpec& icon)
        {
            if (safe != nullptr)
                safe->changeWidget (id, "icon", [&icon] (PanelWidget& w) { w.icon = icon; });
        }), "Icon");
    }

    void chooseSteps()
    {
        juce::Component::SafePointer<PanelInspector> safe (this);
        const int id = current.id;

        Overlay::show (*this, std::make_unique<StepsEditor> (current.steps, current.stepNames,
            "0 follows the knob's own steps. To make automation and modulation snap too, set steps on the knob itself.",
            [safe, id] (int steps, const juce::String& names)
            {
                if (safe != nullptr)
                    safe->changeWidget (id, "steps", [steps, &names] (PanelWidget& w)
                    {
                        w.steps = steps;
                        w.stepNames = steps > 0 ? names : juce::String();
                    });
            }), "Ticks");
    }

    void showLinks()
    {
        juce::Component::SafePointer<PanelInspector> safe (this);

        Overlay::show (*this, std::make_unique<LinkEditor> (proc, mode == Mode::single ? current.id : 0, [safe]
        {
            if (safe != nullptr)
            {
                safe->content.refresh();
                safe->refresh();
            }
        }), "Links");
    }

    // Applies one change to every selected control.
    template <typename Change>
    void change (const juce::String& what, Change&& apply)
    {
        if (refreshing || mode == Mode::panel)
            return;

        std::vector<PanelWidget> changed;

        for (const auto& original : proc.getPanel().widgets)
        {
            if (! content.isSelected (original.id))
                continue;

            auto w = original;
            apply (w);

            // an interactive control can only be bound to a knob, never a modulator
            if (widgetIsInteractive (w.type) && w.slot >= UltrapatcherProcessor::kMaxMacros && ! UltrapatcherProcessor::isModParamSlot (w.slot))
                w.slot = -1;

            if (w != original)
                changed.push_back (w);
        }

        if (changed.empty())
            return;

        proc.rememberPanel (what + juce::String (changed.front().id));

        for (const auto& w : changed)
            proc.updateWidget (w);

        content.refresh();
    }

    void applyGeometry()
    {
        if (refreshing)
            return;

        if (mode == Mode::panel)
        {
            const auto layout = proc.getPanel();
            const int w = wEdit.getText().getIntValue(), h = hEdit.getText().getIntValue();

            if (w != layout.width || h != layout.height)
            {
                proc.rememberPanel();
                proc.setPanelSize (w, h);
                content.refresh();
            }

            return;
        }

        if (mode == Mode::single)
            change ("geometry", [this] (PanelWidget& w)
            {
                w.bounds = { xEdit.getText().getIntValue(), yEdit.getText().getIntValue(),
                             juce::jmax (16, wEdit.getText().getIntValue()), juce::jmax (16, hEdit.getText().getIntValue()) };
            });
    }

    void setBackgroundPicture (const juce::String& data)
    {
        const auto layout = proc.getPanel();
        proc.rememberPanel();
        proc.setPanelBackground (layout.background, data, layout.backgroundFit);
        content.refresh();
        refresh();
    }

    void choosePicture (std::function<void (const juce::String&)> done)
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a picture", juce::File(), "*.png;*.jpg;*.jpeg;*.gif");
        juce::Component::SafePointer<PanelInspector> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe, done] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr || ! fc.getResult().existsAsFile())
                                      return;

                                  const auto data = encodePicture (fc.getResult());

                                  if (data.isNotEmpty())
                                      done (data);
                              });
    }

    UltrapatcherProcessor& proc;
    PanelContent& content;
    PanelWidget current;
    Mode mode = Mode::panel;
    bool refreshing = false;
    int preferredHeight = 0;

    juce::Label title;
    juce::TextEditor caption, items, xEdit, yEdit, wEdit, hEdit;
    juce::ComboBox source, source2, styleBox, colourBox, textColourBox, textSizeBox, backgroundBox, backgroundFitBox;
    juce::ToggleButton valueToggle { "Show value" }, labelToggle { "Show the text" },
                       hideLabelsToggle { "Hide every control's text" };
    juce::TextButton macroLooksButton { "Macro looks..." };
    juce::ComboBox gradientBox, gradientDirBox, pageBox, gotoBox;
    bool populating = false;
    juce::TextButton visibilityButton { "Always shown" };
    juce::TextButton iconButton, ticksButton, linksButton, lookDetailsButton { "Fonts, border, value format..." };
    juce::ComboBox audioBox, speedBox, smoothingBox, rangeBox, octavesBox, lowBox, linkBox, modeBox;
    juce::ToggleButton holdToggle { "Peak hold and clip mark" };
    juce::ToggleButton keyBarToggle { "Show Hold buttons" };
    juce::ToggleButton momentaryOpt { "Momentary (on while held)" }, ticksOpt { "Tick marks" }, glowOpt { "Glow" }, roundedOpt { "Rounded corners" };
    juce::ComboBox thickBox, themeBox;
    std::vector<NodeUid> keyNodes, guiNodes;
    juce::ComboBox guiBox_;
    juce::TextButton pictureButton { "Choose picture..." }, backgroundChoose { "Choose..." }, backgroundClear { "Remove" };
    juce::TextButton duplicateButton { "Duplicate" }, deleteButton { "Delete" },
                     frontButton { "To front" }, backButton { "To back" };
    std::unique_ptr<juce::FileChooser> chooser;

    Row captionRow { "Caption", { &caption } }, sourceRow { "Source", { &source } },
        source2Row { "Vertical source", { &source2 } }, styleRow { "Style", { &styleBox } },
        itemsRow { "Choices (comma separated)", { &items } }, pictureRow { "Picture", { &pictureButton } },
        colourRow { "Colour", { &colourBox } }, textColourRow { "Text colour", { &textColourBox } },
        textSizeRow { "Text size", { &textSizeBox } }, valueRow { "Number box", { &valueToggle } },
        positionRow { "Position (X, Y)", { &xEdit, &yEdit } }, sizeRow { "Size (W, H)", { &wEdit, &hEdit } },
        backgroundRow { "Background colour", { &backgroundBox } },
        backgroundPictureRow { "Background picture", { &backgroundChoose, &backgroundClear } },
        backgroundFitRow { "Picture size", { &backgroundFitBox } },
        labelRow { "Label", { &labelToggle } }, iconRow { "Icon", { &iconButton } },
        ticksRow { "Ticks", { &ticksButton } }, linksRow { "Links to other controls", { &linksButton } },
        modeRow { "Mode", { &modeBox } }, holdRow { "Hold", { &holdToggle } },
        audioRow { "Audio", { &audioBox } }, speedRow { "Speed", { &speedBox } },
        smoothingRow { "Smoothing", { &smoothingBox } }, rangeRow { "Level range", { &rangeBox } },
        octavesRow { "Octaves", { &octavesBox } }, lowRow { "Lowest key", { &lowBox } },
        linkRow { "Plays through", { &linkBox } }, keyBarRow { "Hold", { &keyBarToggle } },
        guiRow { "Plugin", { &guiBox_ } },
        momentaryRow { "Action", { &momentaryOpt } }, lookTicksRow { "Scale", { &ticksOpt } }, lookGlowRow { "Glow", { &glowOpt } },
        lookRoundRow { "Corners", { &roundedOpt } }, lookThickRow { "Line weight", { &thickBox } }, themeRow { "Theme", { &themeBox } }, lookDetailsRow { "More", { &lookDetailsButton } },
        gradientRow { "Gradient to", { &gradientBox, &gradientDirBox } },
        visibilityRow { "Show when", { &visibilityButton } },
        pageRow { "On page", { &pageBox } },
        gotoRow { "Jump to page", { &gotoBox } },
        hideLabelsRow { "Labels", { &hideLabelsToggle } },
        macroLooksRow { "Macros", { &macroLooksButton } };
};

//==============================================================================
std::unique_ptr<juce::Component> makeMacroControl (UltrapatcherProcessor& proc, const PanelWidget& w)
{
    return std::make_unique<WidgetView> (proc, w);
}

void updateMacroControl (juce::Component& c, const PanelWidget& w)
{
    if (auto* view = dynamic_cast<WidgetView*> (&c))
        view->update (w);
}

//==============================================================================
// The layers list at the side of the panel while designing: top of the stack first, as a tree with the groups
// folded under their own rows. Search narrows it, a double click renames, rows can be dragged to reorder them
// or into a group, and the right-click menu has the bulk actions.
class LayersBar : public juce::Component,
                  public juce::DragAndDropTarget,
                  private juce::ListBoxModel
{
public:
    LayersBar (UltrapatcherProcessor& p, PanelContent& c) : proc (p), content (c)
    {
        list.setModel (this);
        list.setRowHeight (24);
        list.setMultipleSelectionEnabled (false);
        addAndMakeVisible (list);

        search.setTextToShowWhenEmpty ("Search layers...", theme::muted());
        search.onTextChange = [this] { refresh(); };
        addAndMakeVisible (search);

        for (auto* b : { &raiseButton, &lowerButton, &groupButton })
            addAndMakeVisible (b);

        raiseButton.setTooltip ("Bring the selected control one step forward");
        lowerButton.setTooltip ("Send the selected control one step back");
        groupButton.setTooltip ("Group the selected controls (Ctrl+G), or ungroup them if they already are one");
        raiseButton.onClick = [this] { move (1); };
        lowerButton.onClick = [this] { move (-1); };
        groupButton.onClick = [this]
        {
            const auto sel = content.getSelection();
            const bool allGrouped = ! sel.empty() && std::all_of (sel.begin(), sel.end(), [this] (int id) { return widgetById (id).group != 0; });

            if (allGrouped) content.ungroupSelection();
            else            content.groupSelection();

            content.refresh();
            refresh();
        };

        rename.setMultiLine (false);
        rename.onReturnKey = [this] { commitRename(); };
        rename.onEscapeKey = [this] { rename.setVisible (false); };
        rename.onFocusLost = [this] { commitRename(); };
        addChildComponent (rename);

        refresh();
    }

    void refresh()
    {
        layout = proc.getPanel();
        rows.clear();
        const auto query = search.getText().trim().toLowerCase();
        std::set<int> placedGroups;

        const auto matches = [&] (const PanelWidget& w)
        {
            return query.isEmpty() || labelFor (w).toLowerCase().contains (query)
                   || widgetTypeLabel (w.type).toLowerCase().contains (query)
                   || (w.slot >= 0 && proc.getSourceName (w.slot).toLowerCase().contains (query));
        };

        const int page = proc.getPanelPage();

        for (auto it = layout.widgets.rbegin(); it != layout.widgets.rend(); ++it)
        {
            const auto& w = *it;

            if (w.page >= 0 && w.page != page)
                continue;

            if (w.group != 0 && query.isEmpty())
            {
                if (placedGroups.insert (w.group).second)
                {
                    rows.push_back ({ true, w.group, 0 });

                    if (! collapsed.count (w.group))
                        for (auto m = layout.widgets.rbegin(); m != layout.widgets.rend(); ++m)
                            if (m->group == w.group && (m->page < 0 || m->page == page))
                                rows.push_back ({ false, w.group, m->id });
                }
            }
            else if (w.group == 0 && matches (w))
                rows.push_back ({ false, 0, w.id });
            else if (w.group != 0 && matches (w))
                rows.push_back ({ false, w.group, w.id });
        }

        list.updateContent();
        list.repaint();
    }

    void paint (juce::Graphics& g) override
    {
        theme::panel (g, getLocalBounds());
        g.setColour (theme::pal().text);
        g.setFont (classic::font (true));
        g.drawText ("Layers (" + juce::String ((int) layout.widgets.size()) + ")", getLocalBounds().removeFromTop (24).reduced (8, 0), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (4);
        area.removeFromTop (22);
        search.setBounds (area.removeFromTop (22));
        area.removeFromTop (3);
        auto bottom = area.removeFromBottom (24);
        raiseButton.setBounds (bottom.removeFromLeft (bottom.getWidth() / 3).reduced (1));
        lowerButton.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2).reduced (1));
        groupButton.setBounds (bottom.reduced (1));
        area.removeFromBottom (4);
        list.setBounds (area);
    }

    // drag and drop of rows
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("layer:"); }

    void itemDragMove (const SourceDetails& d) override
    {
        const auto local = list.getLocalPoint (this, d.localPosition);
        dropRow = juce::jlimit (-1, (int) rows.size() - 1, list.getRowContainingPosition (local.x, local.y));
        list.repaint();
    }

    void itemDragExit (const SourceDetails&) override { dropRow = -1; list.repaint(); }

    void itemDropped (const SourceDetails& d) override
    {
        const int target = dropRow;
        dropRow = -1;
        list.repaint();

        if (! juce::isPositiveAndBelow (target, (int) rows.size()))
            return;

        auto moving = content.getSelection();
        const int dragged = d.description.toString().fromFirstOccurrenceOf ("layer:", false, false).getIntValue();

        if (std::find (moving.begin(), moving.end(), dragged) == moving.end())
            moving = { dragged };

        const auto& t = rows[(size_t) target];
        int targetGroup = t.group;
        int anchor = t.isGroup ? 0 : t.id;

        if (t.isGroup)
        {
            // onto a group's row: join it, on top of its members
            for (auto it = layout.widgets.rbegin(); it != layout.widgets.rend(); ++it)
                if (it->group == t.group) { anchor = it->id; break; }
        }

        if (std::find (moving.begin(), moving.end(), anchor) != moving.end())
            return;

        proc.rememberPanel ("reorder layers");

        // the ones being moved keep their order among themselves
        std::vector<int> ordered;

        for (const auto& w : layout.widgets)
            if (std::find (moving.begin(), moving.end(), w.id) != moving.end())
                ordered.push_back (w.id);

        for (int id : ordered)
        {
            auto w = widgetById (id);
            const auto now = proc.getPanel();
            const auto indexOf = [&now] (int wid)
            {
                return (int) (std::find_if (now.widgets.begin(), now.widgets.end(), [wid] (const PanelWidget& x) { return x.id == wid; }) - now.widgets.begin());
            };
            const int from = indexOf (id), at = indexOf (anchor);
            proc.moveWidgetBy (id, from < at ? at - from : at + 1 - from);

            if (w.group != targetGroup)
            {
                w.group = targetGroup;
                proc.updateWidget (w);
            }

            anchor = id;   // the next one goes on top of this one
        }

        content.refresh();
        refresh();
    }

private:
    struct Row { bool isGroup; int group; int id; };

    int getNumRows() override { return (int) rows.size(); }

    static juce::Rectangle<int> eyeArea (int width)  { return { width - 50, 3, 22, 18 }; }
    static juce::Rectangle<int> lockArea (int width) { return { width - 26, 3, 22, 18 }; }
    static juce::Rectangle<int> arrowArea() { return { 2, 3, 16, 18 }; }

    PanelWidget widgetById (int id) const
    {
        for (const auto& w : layout.widgets)
            if (w.id == id)
                return w;

        return {};
    }

    juce::String labelFor (const PanelWidget& w) const
    {
        return w.name.isNotEmpty() ? w.name : widgetTypeLabel (w.type) + (w.caption.isNotEmpty() ? ": " + w.caption : juce::String());
    }

    juce::String groupName (int group) const
    {
        for (const auto& [id, name] : layout.groupNames)
            if (id == group)
                return name;

        return "Group " + juce::String (group);
    }

    std::vector<int> membersOf (int group) const
    {
        std::vector<int> ids;

        for (const auto& w : layout.widgets)
            if (w.group == group)
                ids.push_back (w.id);

        return ids;
    }

    void paintEye (juce::Graphics& g, juce::Rectangle<float> eye, bool hidden, juce::Colour ink)
    {
        g.setColour (ink.withAlpha (hidden ? 0.35f : 0.9f));
        g.drawEllipse (eye.reduced (2.0f, 4.0f), 1.3f);

        if (! hidden)
            g.fillEllipse (eye.withSizeKeepingCentre (6.0f, 6.0f));
        else
            g.drawLine (eye.getX() + 3.0f, eye.getBottom() - 3.0f, eye.getRight() - 3.0f, eye.getY() + 3.0f, 1.3f);
    }

    void paintLock (juce::Graphics& g, juce::Rectangle<float> lock, bool locked, juce::Colour ink)
    {
        g.setColour (ink.withAlpha (locked ? 0.95f : 0.3f));
        g.drawRect (lock.withSizeKeepingCentre (10.0f, 7.0f).translated (0.0f, 3.0f), 1.5f);

        juce::Path shackle;
        shackle.addArc (lock.getCentreX() - 3.5f, lock.getCentreY() - 6.0f, 7.0f, 8.0f, juce::MathConstants<float>::pi,
                        juce::MathConstants<float>::twoPi, true);
        g.strokePath (shackle, juce::PathStrokeType (1.5f));
    }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        const auto& r = rows[(size_t) row];
        const auto& pal = theme::pal();

        if (r.isGroup)
        {
            const auto members = membersOf (r.group);
            const bool allSel = ! members.empty() && std::all_of (members.begin(), members.end(), [this] (int id) { return content.isSelected (id); });
            const bool allHidden = std::all_of (members.begin(), members.end(), [this] (int id) { return widgetById (id).hidden; });
            const bool allLocked = std::all_of (members.begin(), members.end(), [this] (int id) { return widgetById (id).locked; });
            const auto ink = allSel ? theme::readableOn (pal.selection, pal.window) : pal.text;

            g.setColour (allSel ? pal.selection : pal.text.withAlpha (0.08f));
            g.fillRect (0, 0, width, height);
            g.setColour (ink);

            juce::Path arrow;
            const auto a = arrowArea().toFloat();

            if (collapsed.count (r.group))
                arrow.addTriangle (a.getX() + 5, a.getY() + 3, a.getX() + 5, a.getBottom() - 3, a.getRight() - 3, a.getCentreY());
            else
                arrow.addTriangle (a.getX() + 3, a.getY() + 5, a.getRight() - 3, a.getY() + 5, a.getCentreX(), a.getBottom() - 3);

            g.fillPath (arrow);
            g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
            g.drawText (groupName (r.group) + "  (" + juce::String ((int) members.size()) + ")", 22, 0, width - 80, height, juce::Justification::centredLeft, true);
            paintEye (g, eyeArea (width).toFloat(), allHidden, ink);
            paintLock (g, lockArea (width).toFloat(), allLocked, ink);
        }
        else
        {
            const auto w = widgetById (r.id);
            const bool selected = content.isSelected (w.id);
            const int indent = r.group != 0 ? 16 : 0;

            if (selected)
            {
                g.setColour (pal.selection);
                g.fillRect (0, 0, width, height);
            }

            const auto ink = selected ? theme::readableOn (pal.selection, pal.window) : pal.text;

            // a small badge in the control's colour with its initial, then the name
            const auto badge = juce::Rectangle<int> (6 + indent, 5, 14, 14);
            g.setColour (w.layerColour != 0 ? juce::Colour (w.layerColour) : (w.colour != 0 ? juce::Colour (w.colour) : pal.text.withAlpha (0.35f)));
            g.fillRoundedRectangle (badge.toFloat(), 3.0f);
            g.setColour (theme::readableOn (w.layerColour != 0 ? juce::Colour (w.layerColour) : pal.window, pal.window));
            g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
            g.drawText (widgetTypeLabel (w.type).substring (0, 1), badge, juce::Justification::centred);

            g.setColour (ink.withAlpha (w.hidden ? 0.45f : 1.0f));
            g.setFont (juce::FontOptions (12.5f));
            g.drawText (labelFor (w), 25 + indent, 0, width - 80 - indent, height, juce::Justification::centredLeft, true);
            paintEye (g, eyeArea (width).toFloat(), w.hidden, ink);
            paintLock (g, lockArea (width).toFloat(), w.locked, ink);

            if (w.condMode != 0)
            {
                g.setColour (ink.withAlpha (0.8f));
                g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
                g.drawText ("if", width - 66, 0, 14, height, juce::Justification::centred);
            }
        }

        if (row == dropRow)
        {
            g.setColour (juce::Colour (0xff46c37b));
            g.drawRect (0, 0, width, height, 2);
        }
    }

    juce::var getDragSourceDescription (const juce::SparseSet<int>& rowsSelected) override
    {
        const int row = rowsSelected.size() > 0 ? rowsSelected[0] : -1;

        if (juce::isPositiveAndBelow (row, (int) rows.size()) && ! rows[(size_t) row].isGroup)
            return "layer:" + juce::String (rows[(size_t) row].id);

        return {};
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        const auto r = rows[(size_t) row];
        const int width = list.getRowPosition (row, true).getWidth();
        const auto pos = e.getPosition();

        if (e.mods.isPopupMenu())
        {
            if (! r.isGroup && ! content.isSelected (r.id))
                content.selectOnly (r.id);
            else if (r.isGroup)
                selectGroup (r.group);

            showMenu (r);
            return;
        }

        if (eyeArea (width).contains (pos) || lockArea (width).contains (pos))
        {
            const bool eye = eyeArea (width).contains (pos);
            const auto ids = r.isGroup ? membersOf (r.group) : std::vector<int> { r.id };
            bool anyOn = false;

            for (int id : ids)
                anyOn = anyOn || (eye ? ! widgetById (id).hidden : ! widgetById (id).locked);

            proc.rememberPanel (eye ? "hide" : "lock");

            for (int id : ids)
            {
                auto w = widgetById (id);
                (eye ? w.hidden : w.locked) = anyOn;   // all on if any are on... flips the lot the same way
                proc.updateWidget (w);
            }

            content.refresh();
            refresh();
            return;
        }

        if (r.isGroup)
        {
            if (arrowArea().contains (pos))
            {
                if (! collapsed.erase (r.group))
                    collapsed.insert (r.group);

                refresh();
            }
            else
            {
                selectGroup (r.group);
            }

            return;
        }

        if (e.mods.isShiftDown() && lastClicked != 0)
        {
            // a range between the last click and this one
            int a = -1, b = row;

            for (int i = 0; i < (int) rows.size(); ++i)
                if (! rows[(size_t) i].isGroup && rows[(size_t) i].id == lastClicked)
                    a = i;

            if (a >= 0)
            {
                std::vector<int> ids;

                for (int i = juce::jmin (a, b); i <= juce::jmax (a, b); ++i)
                    if (! rows[(size_t) i].isGroup)
                        ids.push_back (rows[(size_t) i].id);

                content.selectIds (ids);
                list.repaint();
                return;
            }
        }

        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            content.toggleSelect (r.id);
        else
            content.selectOnly (r.id);

        lastClicked = r.id;
        list.repaint();
    }

    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;

        startRename (rows[(size_t) row]);
    }

    void selectGroup (int group)
    {
        content.selectIds (membersOf (group));
        list.repaint();
    }

    void startRename (const Row& r)
    {
        renaming = r;
        const auto bounds = list.getRowPosition ((int) (std::find_if (rows.begin(), rows.end(), [&r] (const Row& x) { return x.isGroup == r.isGroup && x.group == r.group && x.id == r.id; }) - rows.begin()), true);
        rename.setBounds (list.getBounds().getX() + bounds.getX() + 22, list.getBounds().getY() + bounds.getY() + 1, bounds.getWidth() - 80, bounds.getHeight() - 2);
        rename.setText (r.isGroup ? groupName (r.group) : widgetById (r.id).name, false);
        rename.setVisible (true);
        rename.toFront (false);
        rename.grabKeyboardFocus();
        rename.selectAll();
    }

    void commitRename()
    {
        if (! rename.isVisible())
            return;

        rename.setVisible (false);
        const auto text = rename.getText().trim();

        if (renaming.isGroup)
        {
            proc.rememberPanel ("rename group");
            proc.setGroupName (renaming.group, text);
        }
        else if (renaming.id != 0)
        {
            auto w = widgetById (renaming.id);

            if (w.name != text)
            {
                proc.rememberPanel ("rename");
                w.name = text;
                proc.updateWidget (w);
            }
        }

        renaming = {};
        content.refresh();
        refresh();
    }

    void showMenu (const Row& r)
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<LayersBar> safe (this);
        const auto sel = content.getSelection();
        const bool any = ! sel.empty();
        const auto run = [safe] (std::function<void (LayersBar&)> f) { return [safe, f] { if (safe != nullptr) { f (*safe); safe->content.refresh(); safe->refresh(); } }; };

        menu.addItem ("Rename...  (double-click)", true, false, [safe, r] { if (safe != nullptr) safe->startRename (r); });
        menu.addSeparator();
        menu.addItem ("Group  (Ctrl+G)", sel.size() > 1, false, run ([] (LayersBar& b) { b.content.groupSelection(); }));
        menu.addItem ("Ungroup  (Ctrl+Shift+G)", any, false, run ([] (LayersBar& b) { b.content.ungroupSelection(); }));
        menu.addItem ("Duplicate", any, false, run ([] (LayersBar& b) { b.content.duplicateSelection(); }));
        menu.addItem ("Delete", any, false, run ([] (LayersBar& b) { b.content.deleteSelection(); }));
        menu.addSeparator();
        menu.addItem ("Bring to front", any, false, run ([] (LayersBar& b) { b.content.reorderSelection (true); }));
        menu.addItem ("Send to back", any, false, run ([] (LayersBar& b) { b.content.reorderSelection (false); }));
        menu.addSeparator();

        menu.addItem ("Select all of this type", ! r.isGroup, false, run ([r] (LayersBar& b)
        {
            const auto type = b.widgetById (r.id).type;
            std::vector<int> ids;

            for (const auto& w : b.layout.widgets)
                if (w.type == type)
                    ids.push_back (w.id);

            b.content.selectIds (ids);
        }));

        menu.addItem ("Select everything inside the group", r.group != 0, false, run ([r] (LayersBar& b) { b.content.selectIds (b.membersOf (r.group)); }));
        menu.addItem ("Hide others (solo)", any, false, run ([] (LayersBar& b)
        {
            b.proc.rememberPanel ("solo");

            for (auto w : b.layout.widgets)
            {
                const bool keep = b.content.isSelected (w.id);

                if (w.hidden == keep)
                {
                    w.hidden = ! keep;
                    b.proc.updateWidget (w);
                }
            }
        }));
        menu.addItem ("Show all", true, false, run ([] (LayersBar& b)
        {
            b.proc.rememberPanel ("show all");

            for (auto w : b.layout.widgets)
                if (w.hidden)
                {
                    w.hidden = false;
                    b.proc.updateWidget (w);
                }
        }));
        menu.addItem ("Unlock all", true, false, run ([] (LayersBar& b)
        {
            b.proc.rememberPanel ("unlock all");

            for (auto w : b.layout.widgets)
                if (w.locked)
                {
                    w.locked = false;
                    b.proc.updateWidget (w);
                }
        }));
        menu.addSeparator();

        juce::PopupMenu colours;
        const std::pair<const char*, juce::uint32> tags[] = { { "None", 0 }, { "Red", 0xffd9534f }, { "Orange", 0xfff0ad4e }, { "Yellow", 0xffe8d44d },
                                                              { "Green", 0xff46c37b }, { "Blue", 0xff4a90d9 }, { "Purple", 0xff9b6fd1 }, { "Grey", 0xff8a8f98 } };

        for (const auto& [name, argb] : tags)
        {
            juce::PopupMenu::Item item (name);
            item.setColour (argb != 0 ? juce::Colour (argb) : theme::pal().text);
            item.setAction (run ([argb] (LayersBar& b)
                                 {
                                     b.proc.rememberPanel ("colour tag");

                                     for (int id : b.content.getSelection())
                                     {
                                         auto w = b.widgetById (id);
                                         w.layerColour = argb;
                                         b.proc.updateWidget (w);
                                     }
                                 }));
            colours.addItem (item);
        }

        menu.addSubMenu ("Colour tag", colours, any);

        juce::PopupMenu opacity;

        for (int pct : { 100, 75, 50, 25 })
            opacity.addItem (juce::String (pct) + "%", run ([pct] (LayersBar& b)
            {
                b.proc.rememberPanel ("opacity");

                for (int id : b.content.getSelection())
                {
                    auto w = b.widgetById (id);
                    w.opacity = pct;
                    b.proc.updateWidget (w);
                }
            }));

        menu.addSubMenu ("Opacity", opacity, any);
        menu.showMenuAsync (juce::PopupMenu::Options());
    }

    void move (int steps)
    {
        const auto sel = content.getSelection();

        if (sel.empty())
            return;

        proc.rememberPanel ("order");

        // the topmost first when moving up, so they keep their order among themselves
        std::vector<std::pair<int, int>> order;   // position in the stack, id
        const auto now = proc.getPanel();

        for (int i = 0; i < (int) now.widgets.size(); ++i)
            if (content.isSelected (now.widgets[(size_t) i].id))
                order.emplace_back (i, now.widgets[(size_t) i].id);

        if (steps > 0)
            std::reverse (order.begin(), order.end());

        for (auto& o : order)
            proc.moveWidgetBy (o.second, steps);

        content.refresh();
        refresh();
    }

    UltrapatcherProcessor& proc;
    PanelContent& content;
    PanelLayout layout;
    std::vector<Row> rows;
    std::set<int> collapsed;
    int lastClicked = 0, dropRow = -1;
    Row renaming { false, 0, 0 };
    juce::ListBox list;
    juce::TextEditor search, rename;
    juce::TextButton raiseButton { "Forward" }, lowerButton { "Back" }, groupButton { "Group" };
};

// The tabs along the top of a panel with more than one page. While designing, right-click a tab for its menu and
// use + for another page.
class PageBar : public juce::Component
{
public:
    explicit PageBar (UltrapatcherProcessor& p) : proc (p) {}

    bool wanted (bool editing) const { return editing || proc.getPanel().pageCount() > 1; }
    void setEditing (bool e) { editing = e; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto& pal = theme::pal();
        const int count = proc.getPanel().pageCount();
        rects.clear();
        int x = 0;
        g.setFont (juce::FontOptions (13.0f));

        for (int i = 0; i < count; ++i)
        {
            const auto name = proc.getPanelPageName (i);
            const int w = juce::jmax (64, juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 26);
            const auto r = juce::Rectangle<int> (x, 2, w, getHeight() - 2);
            rects.push_back (r);
            const bool on = i == proc.getPanelPage();
            g.setColour (pal.text.withAlpha (on ? 0.30f : 0.10f));
            g.fillRoundedRectangle (r.toFloat(), 4.0f);

            if (on)
            {
                g.setColour (pal.text.withAlpha (0.9f));
                g.fillRect (r.getX() + 6, r.getBottom() - 3, r.getWidth() - 12, 2);
            }

            g.setColour (pal.text);
            g.setFont (juce::FontOptions (13.0f, on ? juce::Font::bold : juce::Font::plain));
            g.drawText (name, r, juce::Justification::centred, true);
            x += w + 3;
        }

        plusRect = {};

        if (editing)
        {
            plusRect = { x + 4, 2, 28, getHeight() - 2 };
            g.setColour (pal.text.withAlpha (0.7f));
            g.drawRoundedRectangle (plusRect.toFloat().reduced (0.5f), 4.0f, 1.0f);
            const auto c = plusRect.getCentre().toFloat();
            g.drawLine (c.x - 5, c.y, c.x + 5, c.y, 1.6f);
            g.drawLine (c.x, c.y - 5, c.x, c.y + 5, 1.6f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (editing && plusRect.contains (e.getPosition()))
        {
            proc.rememberPanel ("add page");
            proc.addPanelPage();
            return;
        }

        for (int i = 0; i < (int) rects.size(); ++i)
            if (rects[(size_t) i].contains (e.getPosition()))
            {
                if (e.mods.isPopupMenu() && editing)
                    showMenu (i);
                else
                    proc.setPanelPage (i);

                return;
            }
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (! editing)
            return;

        for (int i = 0; i < (int) rects.size(); ++i)
            if (rects[(size_t) i].contains (e.getPosition()))
                rename (i);
    }

private:
    void rename (int page)
    {
        if (proc.getPanel().pageCount() <= 1)
            return;

        auto* w = new juce::AlertWindow ("Rename page", {}, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", proc.getPanelPageName (page), "Name");
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        auto* procPtr = &proc;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([w, procPtr, page] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            delete w;

            if (r == 1 && name.isNotEmpty())
            {
                procPtr->rememberPanel ("rename page");
                procPtr->renamePanelPage (page, name);
            }
        }), false);
    }

    void showMenu (int page)
    {
        juce::PopupMenu menu;
        auto* procPtr = &proc;
        juce::Component::SafePointer<PageBar> safe (this);
        const int count = proc.getPanel().pageCount();

        menu.addItem ("Rename...", count > 1, false, [safe, page] { if (safe != nullptr) safe->rename (page); });
        menu.addItem ("Add page", [procPtr] { procPtr->rememberPanel ("add page"); procPtr->addPanelPage(); });
        menu.addItem ("Move left", page > 0 && count > 1, false, [procPtr, page] { procPtr->rememberPanel ("move page"); procPtr->movePanelPage (page, -1); });
        menu.addItem ("Move right", page < count - 1 && count > 1, false, [procPtr, page] { procPtr->rememberPanel ("move page"); procPtr->movePanelPage (page, 1); });

        juce::PopupMenu colours;
        const std::pair<const char*, juce::uint32> tints[] = { { "Same as the panel", 0 }, { "Charcoal", 0xff1d2026 }, { "Navy", 0xff16233a }, { "Forest", 0xff17301f },
                                                               { "Plum", 0xff2e1b33 }, { "Rust", 0xff3a2418 }, { "Paper", 0xffe9e4d8 } };

        for (const auto& [name, argb] : tints)
            colours.addItem (name, count > 1, false, [procPtr, page, argb = argb] { procPtr->rememberPanel ("page colour"); procPtr->setPanelPageBackground (page, argb); });

        menu.addSubMenu ("Background", colours, count > 1);
        menu.addSeparator();
        menu.addItem ("Delete page (its controls move to the page before)", count > 1, false, [procPtr, page] { procPtr->rememberPanel ("delete page"); procPtr->removePanelPage (page); });
        menu.showMenuAsync (juce::PopupMenu::Options());
    }

    UltrapatcherProcessor& proc;
    bool editing = false;
    std::vector<juce::Rectangle<int>> rects;
    juce::Rectangle<int> plusRect;
};

PanelView::PanelView (UltrapatcherProcessor& p) : proc (p)
{
    content = std::make_unique<PanelContent> (proc);
    inspector = std::make_unique<PanelInspector> (proc, *content);
    layers = std::make_unique<LayersBar> (proc, *content);
    addChildComponent (*layers);

    addAndMakeVisible (stage);
    pageBar = std::make_unique<PageBar> (proc);
    addChildComponent (*pageBar);
    stage.addAndMakeVisible (*content);
    stage.setInterceptsMouseClicks (false, true);
    content->onPan = [this] (juce::Point<float> d) { pan += d; clampPan(); layoutContent(); };
    content->onScroll = [this] (juce::Point<float> d) { pan += d; clampPan(); layoutContent(); };
    content->onZoom = [this] (float f, juce::Point<float> at) { zoomBy (f, at); };
    content->onZoomKey = [this] (int k) { if (k == 0) { zoom = 1.0f; pan = {}; layoutContent(); } else zoomBy (k > 0 ? 1.25f : 0.8f, stage.getScreenBounds().getCentre().toFloat()); };
    zoomButton.setTooltip ("Zoom: click for the zoom menu. Ctrl+wheel zooms, the wheel and the middle button move the panel, Ctrl+0 fits it");
    zoomButton.onClick = [this]
    {
        juce::PopupMenu menu;
        juce::Component::SafePointer<PanelView> safe (this);
        menu.addItem ("Fit to window  (Ctrl+0)", [safe] { if (safe != nullptr) { safe->zoom = 1.0f; safe->pan = {}; safe->layoutContent(); } });

        for (float z : { 0.5f, 1.0f, 1.5f, 2.0f, 3.0f })
            menu.addItem (juce::String ((int) (z * 100)) + "% of fit", [safe, z] { if (safe != nullptr) safe->zoomTo (z); });

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&zoomButton));
    };

    inspectorView.setViewedComponent (inspector.get(), false);
    inspectorView.setScrollBarsShown (true, false);
    addChildComponent (inspectorView);

    addAndMakeVisible (editButton);
    addAndMakeVisible (hint);

    for (auto* b : { &addButton, &undoButton, &redoButton, &arrangeButton, &snapButton, &gridButton, &zoomButton })
        addChildComponent (b);

    editButton.setClickingTogglesState (false);
    editButton.onClick = [this] { setEditing (! editing); };

    addButton.onClick = [this]
    {
        const int offset = ((int) proc.getPanel().widgets.size() % 8) * 24;
        content->addMenu ({ 32 + offset, 32 + offset })
            .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addButton));
    };
    arrangeButton.onClick = [this]
    {
        content->arrangeMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&arrangeButton));
    };
    undoButton.onClick = [this] { proc.undoPanel(); };
    redoButton.onClick = [this] { proc.redoPanel(); };

    snapButton.setClickingTogglesState (true);
    snapButton.onClick = [this]
    {
        UiOptions::update (proc.getUiFile(), [this] (UiOptions& o) { o.snap = snapButton.getToggleState(); });
        applyOptions();
    };
    gridButton.onClick = [this] { showGridMenu(); };

    hint.setFont (fontOf (12.5f));
    hint.setMinimumHorizontalScale (1.0f);

    content->onSelectionChanged = [this]
    {
        inspector->refresh();
        layers->refresh();
        updateUndoButtons();   // dragging and nudging send no change message
    };
    inspector->onHeightChanged = [this] { layoutInspector(); };
    applyOptions();
    setEditing (false);
    lookAndFeelChanged();
}

PanelView::~PanelView() = default;

void PanelView::lookAndFeelChanged()
{
    hint.setColour (juce::Label::textColourId, theme::muted());
}

void PanelView::applyOptions()
{
    const auto options = UiOptions::load (proc.getUiFile());
    content->snap = options.snap;
    content->showGrid = options.showGrid;
    content->grid = options.grid;
    snapButton.setToggleState (options.snap, juce::dontSendNotification);
    content->repaint();
}

void PanelView::showGridMenu()
{
    juce::PopupMenu menu;
    juce::Component::SafePointer<PanelView> safe (this);
    const auto options = UiOptions::load (proc.getUiFile());

    for (int size : { 4, 8, 16, 32 })
        menu.addItem (juce::String (size) + " px", true, options.grid == size, [safe, size]
        {
            if (safe != nullptr)
            {
                UiOptions::update (safe->proc.getUiFile(), [size] (UiOptions& o) { o.grid = size; });
                safe->applyOptions();
            }
        });

    menu.addSeparator();
    menu.addItem ("Show grid dots", true, options.showGrid, [safe]
    {
        if (safe != nullptr)
        {
            UiOptions::update (safe->proc.getUiFile(), [] (UiOptions& o) { o.showGrid = ! o.showGrid; });
            safe->applyOptions();
        }
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&gridButton));
}

void PanelView::setEditing (bool shouldEdit)
{
    editing = shouldEdit;
    content->setEditing (editing);
    pageBar->setEditing (editing);
    inspectorView.setVisible (editing);
    layers->setVisible (editing);

    for (auto* b : { &addButton, &undoButton, &redoButton, &arrangeButton, &snapButton, &gridButton, &zoomButton })
        b->setVisible (editing);

    if (! editing)
    {
        zoom = 1.0f;
        pan = {};
    }

    editButton.setToggleState (editing, juce::dontSendNotification);
    hint.setText (editing ? "Right-click for more. Drop a parameter to make a knob."
                          : "Press Edit to design this panel.", juce::dontSendNotification);

    updateUndoButtons();
    inspector->refresh();
    resized();

    if (onEditingChanged)
        onEditingChanged();
}

void PanelView::releasePluginGuis (unsigned int uid)
{
    content->releaseGuis ((NodeUid) uid);
}

void PanelView::updateUndoButtons()
{
    undoButton.setEnabled (proc.canUndoPanel());
    redoButton.setEnabled (proc.canRedoPanel());
}

void PanelView::refresh()
{
    const int page = proc.getPanelPage();
    const bool pagesChanged = page != shownPage;
    shownPage = page;
    const bool wanted = pageBar->wanted (editing);

    if (wanted != pageBarWasWanted)
    {
        pageBarWasWanted = wanted;
        resized();
    }

    pageBar->repaint();

    if (pagesChanged)
        content->pageChanged();

    content->refresh();
    inspector->refresh();
    layers->refresh();
    updateUndoButtons();
    layoutContent();
}

void PanelView::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
}

void PanelView::resized()
{
    auto area = getLocalBounds().reduced (6);
    auto bar = area.removeFromTop (28);

    auto place = [&bar] (juce::Component& c, int width)
    {
        c.setBounds (bar.removeFromLeft (width));
        bar.removeFromLeft (4);
    };

    place (editButton, 64);

    if (editing)
    {
        bar.removeFromLeft (6);
        place (addButton, 96);
        place (undoButton, 52);
        place (redoButton, 52);
        place (arrangeButton, 72);
        place (snapButton, 52);
        place (gridButton, 52);
        place (zoomButton, 60);
    }

    bar.removeFromLeft (6);
    hint.setBounds (bar);
    area.removeFromTop (6);

    if (editing)
    {
        inspectorView.setBounds (area.removeFromRight (252));
        area.removeFromRight (8);
        layoutInspector();
        layers->setBounds (area.removeFromLeft (190));
        area.removeFromLeft (8);
    }

    pageBarWasWanted = pageBar->wanted (editing);
    pageBar->setVisible (pageBarWasWanted);

    if (pageBarWasWanted)
    {
        pageBar->setBounds (area.removeFromTop (26));
        area.removeFromTop (4);
    }

    contentArea = area;
    layoutContent();
}

// The inspector scrolls when its rows do not fit.
void PanelView::layoutInspector()
{
    const int width = inspectorView.getWidth();
    const int height = inspectorView.getHeight();
    inspector->setSize (width, juce::jmax (height, inspector->getPreferredHeight()));

    if (inspector->getPreferredHeight() > height)
        inspector->setSize (width - inspectorView.getScrollBarThickness(), inspector->getPreferredHeight());
}

// The panel keeps its design size and is scaled to fit what room there is; zoom and pan work from that fit.
void PanelView::layoutContent()
{
    const int dw = content->getDesignWidth(), dh = content->getDesignHeight();
    stage.setBounds (contentArea);

    if (contentArea.isEmpty() || dw <= 0 || dh <= 0)
        return;

    const float fit = juce::jlimit (0.2f, 2.0f, juce::jmin ((float) contentArea.getWidth() / (float) dw,
                                                             (float) contentArea.getHeight() / (float) dh));
    const float scale = fit * zoom;
    zoomButton.setButtonText (std::abs (zoom - 1.0f) < 0.005f ? juce::String ("Fit") : juce::String ((int) std::round (zoom * 100.0f)) + "%");

    content->setBounds (0, 0, dw, dh);
    content->setTransform (juce::AffineTransform::scale (scale)
                               .translated (((float) contentArea.getWidth() - scale * (float) dw) * 0.5f + pan.x,
                                            ((float) contentArea.getHeight() - scale * (float) dh) * 0.5f + pan.y));
}

void PanelView::clampPan()
{
    const int dw = content->getDesignWidth(), dh = content->getDesignHeight();

    if (contentArea.isEmpty() || dw <= 0 || dh <= 0)
        return;

    const float fit = juce::jlimit (0.2f, 2.0f, juce::jmin ((float) contentArea.getWidth() / (float) dw,
                                                             (float) contentArea.getHeight() / (float) dh));
    const float scale = fit * zoom;

    // some of the panel always stays in view
    const float limitX = ((float) contentArea.getWidth() + scale * (float) dw) * 0.5f - 40.0f;
    const float limitY = ((float) contentArea.getHeight() + scale * (float) dh) * 0.5f - 40.0f;
    pan.x = juce::jlimit (-limitX, limitX, pan.x);
    pan.y = juce::jlimit (-limitY, limitY, pan.y);
}

void PanelView::zoomTo (float newZoom)
{
    zoomBy (newZoom / zoom, stage.getScreenBounds().getCentre().toFloat());
}

// Zooming keeps the point under the pointer where it is.
void PanelView::zoomBy (float factor, juce::Point<float> screenAnchor)
{
    const float next = juce::jlimit (0.25f, 8.0f, zoom * factor);
    const float applied = next / zoom;
    const auto anchor = screenAnchor - stage.getScreenBounds().getCentre().toFloat();
    pan = anchor + (pan - anchor) * applied;
    zoom = next;
    clampPan();
    layoutContent();
}
