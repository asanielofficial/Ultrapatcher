#pragma once

#include "Skin.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <classic_look/classic_look.h>

// Extra looks for panel controls (PanelLooks.cpp). Their options travel as
// component properties: "ticks", "glow", "rounded", "thickness", "uiScale".
namespace looks
{
    struct Opts
    {
        bool ticks = false, glow = false, rounded = false;
        float thick = 1.0f;    // line thickness factor
        float scale = 1.0f;    // how much bigger or smaller than the default size the control is drawn
    };

    Opts optsOf (const juce::Component&);

    // `variant` 3 and up for knobs, 2 and up for sliders. area/rect are what the slider gives its look.
    void drawKnob (juce::Graphics&, juce::Rectangle<float> area, float proportion, float startAngle, float endAngle,
                   int variant, const Opts&, juce::Slider&);
    void drawLinear (juce::Graphics&, juce::Rectangle<int> area, float pos, bool vertical, int variant, const Opts&, juce::Slider&);

    // A soft halo, used by several looks.
    void halo (juce::Graphics&, juce::Rectangle<float>, juce::Colour, bool ellipse, float scale);

    // Surfaces drawn the way the current theme draws its own: raised with a bevel in Bevel, with a gradient
    // and gloss in Gel and Glass, and plain in Flat (their effect strengths are all zero). So a control's
    // style changes with the theme instead of looking the same everywhere.
    // tint: leave unset for the theme's button colours, or give a colour to build the face from.
    void surface (juce::Graphics&, juce::Rectangle<float>, bool ellipse, juce::Colour tint, bool down, bool over, float radius = -1.0f);
    void well (juce::Graphics&, juce::Rectangle<float>, bool ellipse, float radius = -1.0f);   // a sunken field or groove
    void lamp (juce::Graphics&, juce::Rectangle<float>, juce::Colour accent, bool on);          // a round indicator
}

// Ultrapatcher's side of Classic Look: the drawing helpers its own views use,
// the controls the shared module does not cover, and the saved theme choice.
namespace theme
{
    inline const classic::Palette& pal() { return classic::pal(); }

    // Secondary text on the face or window colour.
    inline juce::Colour muted() { return pal().text.interpolatedWith (pal().face, 0.3f); }

    inline juce::Colour blackOrWhiteOn (juce::Colour c)
    {
        return classic::contrastRatio (c, juce::Colours::black) >= classic::contrastRatio (c, juce::Colours::white)
                   ? juce::Colours::black : juce::Colours::white;
    }

    // A source or signal colour, darkened or lightened only as far as it takes
    // to be seen on the given background.
    inline juce::Colour readableOn (juce::Colour c, juce::Colour background, float ratio = 3.0f)
    {
        const auto target = blackOrWhiteOn (background);
        auto result = c;

        for (int step = 1; step <= 10 && classic::contrastRatio (result, background) < ratio; ++step)
            result = c.interpolatedWith (target, (float) step * 0.1f);

        return result;
    }

    // A sunken white (or near black) field: canvas, scopes, pads, lists.
    inline void field (juce::Graphics& g, juce::Rectangle<int> r)
    {
        g.setColour (pal().window);
        g.fillRect (r);
        classic::bevel (g, r, true);
    }

    // A raised grey panel.
    inline void panel (juce::Graphics& g, juce::Rectangle<int> r)
    {
        g.setColour (pal().face);
        g.fillRect (r);
        classic::bevel (g, r, false);
    }

    // The edge round a ListBox; draw it from the parent's paint().
    inline void frame (juce::Graphics& g, const juce::Component& c)
    {
        if (c.isVisible())
            classic::bevel (g, c.getBounds().expanded (2), true);
    }

    // The caption gradient of a window; unfocused captions are greyed.
    inline void caption (juce::Graphics& g, juce::Rectangle<int> r, bool active)
    {
        const auto& p = pal();
        auto first = active ? p.title1 : p.title1.withSaturation (p.title1.getSaturation() * 0.3f);
        auto second = active ? p.title2 : p.title2.withSaturation (p.title2.getSaturation() * 0.3f);

        g.setGradientFill (p.style == classic::Style::bevel
                               ? juce::ColourGradient::horizontal (first, (float) r.getX(), second, (float) r.getRight())
                               : juce::ColourGradient::vertical (first, (float) r.getY(), second, (float) r.getBottom()));
        g.fillRect (r);
    }

    // TextEditors keep the colour their text was typed in, and a fixed
    // placeholder colour, so both are set again after a theme change.
    inline void refreshEditor (juce::TextEditor& editor, const juce::String& placeholder = {})
    {
        editor.applyColourToAllText (pal().text);

        if (placeholder.isNotEmpty())
            editor.setTextToShowWhenEmpty (placeholder, pal().text.interpolatedWith (pal().window, 0.4f));
    }

    // A colour picker in a popup. The callback runs on every change. With
    // withAlpha there is an opacity slider and the colour keeps its opacity.
    inline void pickColour (juce::Component& anchor, juce::Colour initial, std::function<void (juce::Colour)> onChange,
                            bool withAlpha = false)
    {
        struct Picker : juce::Component, private juce::ChangeListener
        {
            Picker (juce::Colour c, std::function<void (juce::Colour)> fn, bool alpha)
                : selector (juce::ColourSelector::showColourAtTop | juce::ColourSelector::editableColour
                            | juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace
                            | (alpha ? juce::ColourSelector::showAlphaChannel : 0)),
                  callback (std::move (fn))
            {
                selector.setColour (juce::ColourSelector::backgroundColourId, pal().face);
                selector.setColour (juce::ColourSelector::labelTextColourId, pal().text);
                selector.setCurrentColour (c, juce::dontSendNotification);
                selector.addChangeListener (this);
                addAndMakeVisible (selector);
                setSize (280, 320);
            }

            void resized() override { selector.setBounds (getLocalBounds()); }
            void changeListenerCallback (juce::ChangeBroadcaster*) override { callback (selector.getCurrentColour()); }

            juce::ColourSelector selector;
            std::function<void (juce::Colour)> callback;
        };

        juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (withAlpha ? initial : initial.withAlpha (1.0f), std::move (onChange), withAlpha),
                                                anchor.getScreenBounds(), nullptr);
    }

    //==========================================================================
    class Look : public classic::Look
    {
    public:
        Look() { refreshColours(); }

        // Call after every classic::apply: the module sets no slider colours.
        void refreshColours()
        {
            const auto& p = pal();
            setColour (juce::Slider::textBoxTextColourId, p.text);
            setColour (juce::Slider::textBoxBackgroundColourId, p.window);
            setColour (juce::Slider::textBoxOutlineColourId, p.border);
            setColour (juce::Slider::textBoxHighlightColourId, p.selection);
            setColour (juce::Slider::trackColourId, p.selection);
            setColour (juce::Slider::rotarySliderFillColourId, p.wave);
            setColour (juce::Slider::thumbColourId, p.wave);
            setColour (juce::Label::textWhenEditingColourId, p.text);
            setColour (juce::Label::backgroundWhenEditingColourId, p.window);
        }

        // Adds a visible "on" state: a button with its own on-colour (mute,
        // solo, sync...) is filled with it, other toggled buttons are marked.
        void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& colour,
                                   bool over, bool down) override
        {
            classic::Look::drawButtonBackground (g, b, colour, over, down);

            if (! b.getToggleState())
                return;

            const auto inner = b.getLocalBounds().reduced (2);

            if (b.isColourSpecified (juce::TextButton::buttonOnColourId))
            {
                g.setColour (b.findColour (juce::TextButton::buttonOnColourId)
                                 .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
                g.fillRect (inner);
            }
            else
            {
                g.setColour (pal().selection.withAlpha (0.22f));
                g.fillRect (inner);
                g.setColour (pal().selection);
                g.fillRect (inner.withTop (inner.getBottom() - 2));
            }
        }

        // The module draws horizontal sliders only; this adds vertical and bar
        // sliders, and fills with the slider's own track colour.
        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                               juce::Slider::SliderStyle style, juce::Slider& s) override
        {
            if (const auto skin = skins::find (s))
            {
                const bool vertical = style == juce::Slider::LinearVertical || style == juce::Slider::LinearBarVertical;
                const float p = (float) s.valueToProportionOfLength (s.getValue());
                g.setOpacity (s.isEnabled() ? 1.0f : 0.4f);
                skins::drawThumb (g, juce::Rectangle<int> (x, y, w, h).toFloat(), *skin, p, vertical);
                return;
            }

            const auto fill = s.findColour (juce::Slider::trackColourId)
                                  .withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f);

            if (style == juce::Slider::LinearBar || style == juce::Slider::LinearBarVertical)
            {
                const juce::Rectangle<int> r (x, y, w, h);
                const auto bo = looks::optsOf (s);
                field (g, r);
                const auto bar = r.reduced (2).withRight (juce::jlimit (2, juce::jmax (2, r.getRight() - 2), (int) pos));

                if (bo.glow)
                    looks::halo (g, bar.toFloat(), fill, false, bo.scale);

                g.setColour (fill);
                g.fillRect (bar);

                if (bo.ticks)       // eleven marks along the bottom edge
                {
                    g.setColour (pal().text.withAlpha (0.55f));

                    for (int i = 0; i <= 10; ++i)
                    {
                        const float at = (float) r.getX() + 2.0f + (float) (r.getWidth() - 4) * (float) i / 10.0f;
                        g.fillRect (at - 0.5f, (float) r.getBottom() - 2.0f - juce::jmax (3.0f, 4.0f * bo.scale), 1.0f, juce::jmax (3.0f, 4.0f * bo.scale));
                    }
                }

                return;
            }

            const bool vertical = style == juce::Slider::LinearVertical;
            const auto o = looks::optsOf (s);

            if (const int look = s.getProperties().getWithDefault ("sliderStyle", 0); look >= 2)
            {
                looks::drawLinear (g, { x, y, w, h }, pos, vertical, look, o, s);
                return;
            }

            const int half = juce::jmax (2, juce::roundToInt (3.0f * o.scale * (o.thick)));
            const auto track = vertical ? juce::Rectangle<int> (x + w / 2 - half, y, half * 2, h)
                                        : juce::Rectangle<int> (x, y + h / 2 - half, w, half * 2);

            int marks = s.getProperties().getWithDefault ("steps", 0);

            if (! (marks > 1 && marks <= 64))
                marks = o.ticks ? 11 : 0;   // the Ticks option on a smooth slider

            if (marks > 1)
            {
                g.setColour (pal().text.withAlpha (0.55f));
                const int steps = marks;

                for (int i = 0; i < steps; ++i)
                {
                    const float at = s.getPositionOfValue ((double) i / (steps - 1));

                    const float reach = 13.0f * o.scale;

                    if (vertical) g.fillRect ((float) (x + w / 2) - reach, at - 0.5f, reach * 2.0f, 1.0f);
                    else          g.fillRect (at - 0.5f, (float) (y + h / 2) - reach, 1.0f, reach * 2.0f);
                }
            }

            field (g, track);
            const auto lit = vertical ? track.reduced (2, 1).withTop ((int) pos) : track.reduced (1, 2).withRight ((int) pos);

            if (o.glow)
                looks::halo (g, lit.toFloat(), fill, false, o.scale);

            g.setColour (fill);
            g.fillRect (lit);

            const int tl = juce::roundToInt (20.0f * o.scale), ts = juce::roundToInt (11.0f * o.scale);
            const auto thumb = vertical ? juce::Rectangle<int> (x + w / 2 - tl / 2, (int) pos - ts / 2, tl, ts)
                                        : juce::Rectangle<int> ((int) pos - ts / 2, y + h / 2 - tl / 2, ts, tl);
            classic::raised (g, thumb, false, s.isMouseOverOrDragging());
        }

        static bool steps_unused (juce::Slider& s)
        {
            const int steps = s.getProperties().getWithDefault ("steps", 0);
            return ! (steps > 1 && steps <= 64);
        }

        // A raised round knob with a pointer, inside an arc showing its value.
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float proportion,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            if (const auto skin = skins::find (s))
            {
                g.setOpacity (s.isEnabled() ? 1.0f : 0.4f);
                skins::draw (g, juce::Rectangle<int> (x, y, w, h).toFloat(), *skin, proportion);
                return;
            }

            const auto& p = pal();
            const int variant = s.getProperties().getWithDefault ("knobStyle", 0);   // 0 classic, 1 arc, 2 dot, then PanelLooks
            const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();

            if (variant >= 3)
            {
                looks::drawKnob (g, area, proportion, startAngle, endAngle, variant, looks::optsOf (s), s);
                return;
            }
            float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 2.0f;
            const auto centre = area.getCentre();

            // a stepped knob wears its tick marks around the outside
            if (const int steps = s.getProperties().getWithDefault ("steps", 0); steps > 1 && steps <= 64)
            {
                const float tick = juce::jmax (2.0f, radius * 0.14f);
                g.setColour (p.text.withAlpha (0.7f));

                for (int i = 0; i < steps; ++i)
                {
                    const float a = startAngle + (float) i / (float) (steps - 1) * (endAngle - startAngle);
                    g.drawLine ({ centre.getPointOnCircumference (radius - tick, a), centre.getPointOnCircumference (radius + 1.0f, a) }, 1.2f);
                }

                radius -= tick + 1.5f;
            }
            const auto opts = looks::optsOf (s);

            // the shared options on the older looks: tick marks, line weight and a glow on the arc
            if (opts.ticks && steps_unused (s))
            {
                const float len = juce::jmax (3.0f, radius * 0.12f);
                g.setColour (p.text.withAlpha (0.7f));

                for (int i = 0; i < 11; ++i)
                {
                    const float a = startAngle + (float) i / 10.0f * (endAngle - startAngle);
                    g.drawLine ({ centre.getPointOnCircumference (radius - len, a), centre.getPointOnCircumference (radius + 1.0f, a) }, juce::jmax (1.0f, radius / 30.0f));
                }

                radius -= len + 2.0f;
            }

            const float angle = startAngle + proportion * (endAngle - startAngle);
            const float thickness = juce::jmax (2.0f, radius * (variant == 1 ? 0.3f : 0.14f) * opts.thick);

            auto arc = [&] (float to, juce::Colour c)
            {
                juce::Path path;
                path.addCentredArc (centre.x, centre.y, radius - thickness * 0.5f, radius - thickness * 0.5f,
                                    0.0f, startAngle, to, true);
                g.setColour (c);
                g.strokePath (path, juce::PathStrokeType (thickness));
            };

            const auto fill = readableOn (s.findColour (juce::Slider::rotarySliderFillColourId), p.window, 2.0f);

            if (variant != 2)
            {
                arc (endAngle, p.window);

                if (s.isEnabled())
                {
                    if (opts.glow)
                        for (int i = 3; i >= 1; --i)
                        {
                            juce::Path glowPath;
                            glowPath.addCentredArc (centre.x, centre.y, radius - thickness * 0.5f, radius - thickness * 0.5f, 0.0f, startAngle, angle, true);
                            g.setColour (fill.withAlpha (0.1f));
                            g.strokePath (glowPath, juce::PathStrokeType (thickness + (float) i * 2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                        }

                    arc (angle, fill);
                }
            }

            if (variant == 1)
                return;

            const float body = juce::jmax (3.0f, radius - thickness - 2.0f);
            const auto knob = juce::Rectangle<float> (body * 2.0f, body * 2.0f).withCentre (centre);

            if (p.style == classic::Style::bevel)
            {
                g.setGradientFill ({ p.edge, knob.getX(), knob.getY(), p.dark, knob.getRight(), knob.getBottom(), false });
                g.fillEllipse (knob);
                g.setColour (p.face);
                g.fillEllipse (knob.reduced (juce::jmin (2.0f, body * 0.2f)));
            }
            else
            {
                g.setGradientFill (juce::ColourGradient::vertical (p.buttonTop, knob.getY(), p.buttonBottom, knob.getBottom()));
                g.fillEllipse (knob);
                g.setColour (classic::orElse (p.buttonOutline, p.dark));
                g.drawEllipse (knob, 1.0f);
            }

            if (variant == 2)
            {
                const float dot = juce::jmax (4.0f, body * 0.26f);
                g.setColour (fill.withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f));
                g.fillEllipse (juce::Rectangle<float> (dot, dot).withCentre (centre.getPointOnCircumference (body * 0.65f, angle)));
                return;
            }

            juce::Path pointer;
            pointer.startNewSubPath (centre.getPointOnCircumference (body * 0.25f, angle));
            pointer.lineTo (centre.getPointOnCircumference (body * 0.85f, angle));
            g.setColour (p.text.withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f));
            g.strokePath (pointer, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // A slider's number box and a dropdown follow the control's size.
        juce::Font getLabelFont (juce::Label& l) override
        {
            auto f = classic::Look::getLabelFont (l);

            if (auto* parent = l.getParentComponent())
                if (parent->getProperties().contains ("uiScale"))
                    return f.withHeight (f.getHeight() * (float) (double) parent->getProperties()["uiScale"]);

            return f;
        }

        juce::Font getComboBoxFont (juce::ComboBox& c) override
        {
            auto f = classic::Look::getComboBoxFont (c);
            return c.getProperties().contains ("uiScale") ? f.withHeight (f.getHeight() * (float) (double) c.getProperties()["uiScale"]) : f;
        }

        // A panel button can ask for its own text size.
        juce::Font getTextButtonFont (juce::TextButton& b, int height) override
        {
            const auto f = classic::Look::getTextButtonFont (b, height);
            const int size = b.getProperties().getWithDefault ("textSize", 0);
            return size > 0 ? f.withHeight ((float) size) : f;
        }

        // As in the module, but the title starts after any button on the left,
        // such as the standalone app's Options button.
        void drawDocumentWindowTitleBar (juce::DocumentWindow& window, juce::Graphics& g, int w, int h,
                                         int, int, const juce::Image*, bool) override
        {
            caption (g, { 0, 0, w, h }, window.isActiveWindow());

            if (pal().style == classic::Style::glass)
            {
                g.setColour (juce::Colours::white.withAlpha (classic::isDark (pal()) ? 0.08f : 0.35f));
                g.fillRect (0, 0, w, h / 2);
            }

            int left = 6;

            for (auto* child : window.getChildren())
                if (auto* button = dynamic_cast<juce::TextButton*> (child))
                    if (button->getY() < h && button->getX() < w / 2)
                        left = juce::jmax (left, button->getRight() + 6);

            g.setColour (pal().titleText);
            g.setFont (classic::font (true));
            g.drawText (window.getName(), left, 0, w - left - 64, h, juce::Justification::centredLeft);
        }

        // Popups such as the preset browser and the mapping editor.
        void drawCallOutBoxBackground (juce::CallOutBox&, juce::Graphics& g, const juce::Path& path,
                                       juce::Image&) override
        {
            g.setColour (pal().face);
            g.fillPath (path);
            g.setColour (pal().style == classic::Style::bevel ? pal().edge : pal().border);
            g.strokePath (path, juce::PathStrokeType (1.5f));
        }
    };

    //==========================================================================
    // A theme used by one control alone. The classic palette is global, so the
    // control swaps its own in while it paints (ScopedPalette) and carries its
    // own LookAndFeel for the colours JUILCE reads from there.
    struct ControlTheme
    {
        juce::String id;
        classic::Palette palette;
        Look look;

        // Rebuilt in place whenever the dark mode or colour changes, so pointers stay valid.
        void rebuild (bool dark, const juce::String& colour)
        {
            palette = classic::makePalette (id, dark, colour);
            auto saved = classic::detail::currentPalette();
            const auto savedColour = classic::detail::currentColour();
            look.applyTheme (id, dark, colour);
            look.refreshColours();
            classic::detail::currentPalette() = std::move (saved);
            classic::detail::currentColour() = savedColour;
        }
    };

    inline std::map<juce::String, std::unique_ptr<ControlTheme>>& controlThemes()
    {
        static std::map<juce::String, std::unique_ptr<ControlTheme>> all;
        return all;
    }

    inline bool themeExists (const juce::String& id)
    {
        for (const auto& t : classic::themes())
            if (t.id == id)
                return true;

        return false;
    }

    // The theme for a control, or null when it should follow the preset (empty,
    // unknown, or the same as the theme already showing).
    inline ControlTheme* controlTheme (const juce::String& id, const classic::ThemeChoice& current)
    {
        if (id.isEmpty() || id == current.theme || ! themeExists (id))
            return nullptr;

        auto& slot = controlThemes()[id];

        if (slot == nullptr)
        {
            // A new classic Look applies the current theme by id when it is built. With edited colours the
            // current palette has no id the registry knows, which would reset everything to the default
            // Bevel, so the palette is put back as it was.
            auto saved = classic::detail::currentPalette();
            const auto savedColour = classic::detail::currentColour();
            slot = std::make_unique<ControlTheme>();
            classic::detail::currentPalette() = std::move (saved);
            classic::detail::currentColour() = savedColour;
            slot->id = id;
            slot->rebuild (current.darkMode, current.colour);
        }

        return slot.get();
    }

    inline void refreshControlThemes (const classic::ThemeChoice& current)
    {
        for (auto& [id, t] : controlThemes())
            t->rebuild (current.darkMode, current.colour);
    }

    // Paints with another palette for as long as it lives.
    struct ScopedPalette
    {
        explicit ScopedPalette (ControlTheme* t) : theme (t)
        {
            if (theme != nullptr)
                std::swap (classic::detail::currentPalette(), theme->palette);
        }

        ~ScopedPalette()
        {
            if (theme != nullptr)
                std::swap (classic::detail::currentPalette(), theme->palette);
        }

        ControlTheme* theme;
    };

    //==========================================================================
    // One per loaded binary, shared by every open editor (hold it through a
    // juce::SharedResourcePointer). Hosted plugins are separate binaries, so
    // making this the default LookAndFeel does not restyle them.
    class Shared
    {
    public:
        // The user's own changes to the colours and effects of the chosen theme,
        // kept separately for the light and the dark version.
        struct Tweaks
        {
            std::map<juce::String, juce::Colour> colours[2];
            std::map<juce::String, float> effects[2];
        };

        // A theme that travels inside a preset: the choice and the user's colour and effect edits.
        struct PresetTheme
        {
            bool valid = false;
            classic::ThemeChoice choice;
            Tweaks tweaks;

            void toXml (juce::XmlElement& parent) const
            {
                if (! valid)
                    return;

                auto* e = parent.createNewChildElement ("THEME");
                e->setAttribute ("id", choice.theme);
                e->setAttribute ("dark", choice.darkMode);
                e->setAttribute ("colour", choice.colour);

                for (int m = 0; m < 2; ++m)
                {
                    for (const auto& [k, v] : tweaks.colours[m])
                    {
                        auto* c = e->createNewChildElement ("C");
                        c->setAttribute ("m", m);
                        c->setAttribute ("k", k);
                        c->setAttribute ("v", v.toString());
                    }

                    for (const auto& [k, v] : tweaks.effects[m])
                    {
                        auto* f = e->createNewChildElement ("FX");
                        f->setAttribute ("m", m);
                        f->setAttribute ("k", k);
                        f->setAttribute ("v", (double) v);
                    }
                }
            }

            static PresetTheme fromXml (const juce::XmlElement& parent)
            {
                PresetTheme t;
                auto* e = parent.getChildByName ("THEME");

                if (e == nullptr)
                    return t;

                t.valid = true;
                t.choice.theme = e->getStringAttribute ("id", "bevel");
                t.choice.darkMode = e->getBoolAttribute ("dark", true);
                t.choice.colour = e->getStringAttribute ("colour", "default");

                for (auto* c : e->getChildWithTagNameIterator ("C"))
                    t.tweaks.colours[c->getIntAttribute ("m") == 1 ? 1 : 0][c->getStringAttribute ("k")] = juce::Colour::fromString (c->getStringAttribute ("v"));

                for (auto* f : e->getChildWithTagNameIterator ("FX"))
                    t.tweaks.effects[f->getIntAttribute ("m") == 1 ? 1 : 0][f->getStringAttribute ("k")] = (float) f->getDoubleAttribute ("v");

                return t;
            }
        };

        static Shared*& self() { static Shared* s = nullptr; return s; }

        // Flat: solid fills, thin outlines, no bevels, gloss or gradients. It is the Gel drawing with every
        // effect turned to zero, so it needs no drawing code of its own and follows the same colour options.
        static void registerFlatTheme()
        {
            using C = juce::Colour;
            classic::Palette light, dark;
            light.id = "flat";
            light.name = "Flat";
            light.style = classic::Style::gel;
            light.face = C (0xfff3f4f6);        light.window = C (0xffffffff);       light.text = C (0xff1f2328);
            light.light = C (0xffffffff);       light.shadow = C (0xffd0d4da);       light.dark = C (0xffb4b9c1);
            light.edge = C (0xffffffff);        light.border = C (0xffc9ced6);       light.selection = C (0xff2f7cf6);
            light.selectionText = C (0xffffffff); light.title1 = C (0xffe9ebef);     light.title2 = C (0xffe9ebef);
            light.titleText = C (0xff1f2328);   light.wave = C (0xff2f7cf6);         light.buttonTop = C (0xffe6e8ec);
            light.buttonBottom = C (0xffe6e8ec); light.hover = C (0xff2f7cf6);       light.buttonOutline = C (0xffc4c9d1);
            light.hoverTop = C (0xffd9dde3);    light.hoverBottom = C (0xffd9dde3);  light.titleButton = C (0xffe9ebef);
            light.closeButton = C (0xffe5484d); light.titleGlyph = C (0xff1f2328);
            light.fx.radius = 2.0f;             light.fx.titleRadius = 0.0f;         light.fx.gloss = 0.0f;
            light.fx.innerHighlight = 0.0f;     light.fx.glow = 0.0f;                light.fx.titleSheen = 0.0f;
            light.fx.windowSheen = 0.0f;        light.fx.windowGradient = 0.0f;      light.fx.selectionLift = 0.0f;
            light.fx.selectionSink = 0.0f;      light.fx.selectionOutline = 0.0f;    light.fx.selectionRim = 0.0f;
            light.fx.selectionGloss = 0.0f;     light.fx.fieldShade = 0.0f;

            dark = light;
            dark.face = C (0xff2b2d31);         dark.window = C (0xff1e1f22);        dark.text = C (0xffe3e5e8);
            dark.light = C (0xff3a3d42);        dark.shadow = C (0xff17181a);        dark.dark = C (0xff0e0f10);
            dark.edge = C (0xff4a4d52);         dark.border = C (0xff3f4248);        dark.selection = C (0xff3b82f6);
            dark.title1 = C (0xff25272a);       dark.title2 = C (0xff25272a);        dark.titleText = C (0xffe3e5e8);
            dark.wave = C (0xff5aa2ff);         dark.buttonTop = C (0xff383b40);     dark.buttonBottom = C (0xff383b40);
            dark.hover = C (0xff5aa2ff);        dark.buttonOutline = C (0xff4a4d54); dark.hoverTop = C (0xff43464c);
            dark.hoverBottom = C (0xff43464c);  dark.titleButton = C (0xff25272a);   dark.titleGlyph = C (0xffe3e5e8);
            classic::addTheme (light, dark);
        }

        Shared()
        {
            self() = this;
            registerFlatTheme();
            saver.owner = this;
            choice.darkMode = true;   // Ultrapatcher opens in dark Bevel
            juce::LookAndFeel::setDefaultLookAndFeel (&look);
        }

        ~Shared()
        {
            self() = nullptr;
            if (saver.isTimerRunning())
                saver.timerCallback();

            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }

        // Editors listen here for changes to the interface options.
        juce::ChangeBroadcaster optionsChanged;

        // Picks up theme files added to the folder (a bundle brought some).
        void reloadThemeFiles (const juce::File& themeFolder)
        {
            for (const auto& themeFile : themeFolder.findChildFiles (juce::File::findFiles, false, "*.json"))
                classic::loadThemes (themeFile);
        }

        // Reads the saved choice and applies it to every open window. Theme
        // files in themeFolder are read first, so the choice can name them.
        void load (const juce::File& file, const juce::File& themeFolder)
        {
            for (const auto& themeFile : themeFolder.findChildFiles (juce::File::findFiles, false, "*.json"))
                classic::loadThemes (themeFile);   // a broken file is skipped

            if (overlayActive)
                return;   // another instance's preset theme is showing; the user's own comes back when it goes

            settingsFile = file;
            juce::PropertiesFile properties (file, juce::PropertiesFile::Options());
            choice.load (properties);
            usePreset = properties.getBoolValue ("usePresetTheme", true);
            tweaks = Tweaks();

            for (int mode = 0; mode < 2; ++mode)
            {
                const juce::String prefix (mode == 1 ? "dark." : "light.");

                for (const auto& key : properties.getAllProperties().getAllKeys())
                {
                    if (key.startsWith ("tw." + prefix))
                        tweaks.colours[mode][key.fromFirstOccurrenceOf (prefix, false, false)] = juce::Colour::fromString (properties.getValue (key));
                    else if (key.startsWith ("fx." + prefix))
                        tweaks.effects[mode][key.fromFirstOccurrenceOf (prefix, false, false)] = (float) properties.getDoubleValue (key);
                }
            }

            if (properties.containsKey ("customColour"))
                setCustomColour (juce::Colour::fromString (properties.getValue ("customColour")));

            apply();
        }

        // The "Custom" entry of the Color list.
        void setCustomColour (juce::Colour c)
        {
            custom = c.withAlpha (1.0f);
            classic::addColourChoice ({ "custom", "Custom", custom });
        }

        juce::Colour getCustomColour() const { return custom; }

        const Tweaks& getTweaks() const { return tweaks; }
        int mode() const { return choice.darkMode ? 1 : 0; }

        // One theme colour (a token such as "face") for the current mode.
        void setColourTweak (const juce::String& token, juce::Colour c)
        {
            tweaks.colours[mode()][token] = c;
            saveTweaks();
            apply();
        }

        void setEffectTweak (const juce::String& name, float value)
        {
            tweaks.effects[mode()][name] = value;
            saveTweaks();
            apply();
        }

        void clearTweak (const juce::String& name, bool effect)
        {
            (effect ? tweaks.effects[mode()].erase (name) : tweaks.colours[mode()].erase (name));
            saveTweaks();
            apply();
        }

        void clearAllTweaks()
        {
            tweaks.colours[mode()].clear();
            tweaks.effects[mode()].clear();
            saveTweaks();
            apply();
        }

        bool hasTweaks() const { return ! tweaks.colours[mode()].empty() || ! tweaks.effects[mode()].empty(); }

        // The choice and the tweaks as a Classic Look theme file, which can be
        // loaded again from the Themes page or shared.
        juce::Result exportTheme (const juce::File& file, const juce::String& name) const
        {
            auto* root = new juce::DynamicObject();
            auto* entry = new juce::DynamicObject();
            const auto id = "custom-" + juce::File::createLegalFileName (name).toLowerCase().replaceCharacter (' ', '-');
            entry->setProperty ("id", id);
            entry->setProperty ("name", name);
            entry->setProperty ("base", choice.theme);

            auto* effects = new juce::DynamicObject();

            for (const auto& [key, value] : tweaks.effects[mode()])
                effects->setProperty (juce::Identifier (key), (double) value);

            if (effects->getProperties().size() > 0)
                entry->setProperty ("effects", effects);
            else
                delete effects;

            for (int m = 0; m < 2; ++m)
            {
                auto* colours = new juce::DynamicObject();

                for (const auto& [key, value] : tweaks.colours[m])
                    colours->setProperty (juce::Identifier (key), "#" + value.toDisplayString (value.getAlpha() != 255));

                entry->setProperty (m == 1 ? "dark" : "light", colours);
            }

            juce::Array<juce::var> themes;
            themes.add (juce::var (entry));
            root->setProperty ("themes", themes);

            if (! file.getParentDirectory().createDirectory())
                return juce::Result::fail ("Could not create " + file.getParentDirectory().getFullPathName());

            return file.replaceWithText (juce::JSON::toString (juce::var (root))) ? juce::Result::ok()
                                                                                  : juce::Result::fail ("Could not write " + file.getFullPathName());
        }

        void set (const classic::ThemeChoice& newChoice, const juce::File& file)
        {
            choice = newChoice;
            settingsFile = file;

            if (! overlayActive)
            {
                juce::PropertiesFile properties (file, juce::PropertiesFile::Options());
                choice.save (properties);

                if (custom != juce::Colour())
                    properties.setValue ("customColour", custom.toString());

                properties.saveIfNeeded();
            }

            apply();
            presetThemeEdited.sendChangeMessage();
        }

        const classic::ThemeChoice& get() const { return choice; }

        //======================================================================
        // The theme saved in a preset. While one is shown, the user's own theme is
        // kept aside and edits go to the preset's theme, so loading a preset never
        // overwrites the user's settings.
        juce::ChangeBroadcaster presetThemeEdited;

        PresetTheme snapshot() const
        {
            PresetTheme t;
            t.valid = true;
            t.choice = choice;
            t.tweaks = tweaks;
            return t;
        }

        bool isShowingPresetTheme() const { return overlayActive; }
        bool getUsePresetTheme() const { return usePreset; }

        void setUsePresetTheme (bool use, const PresetTheme& current)
        {
            usePreset = use;

            if (settingsFile != juce::File())
            {
                juce::PropertiesFile properties (settingsFile, juce::PropertiesFile::Options());
                properties.setValue ("usePresetTheme", use);
                properties.saveIfNeeded();
            }

            showPresetTheme (current);
        }

        // Shows a preset's theme (or goes back to the user's own when it has none
        // or the option is off).
        void showPresetTheme (const PresetTheme& t)
        {
            if (t.valid && usePreset)
            {
                if (! overlayActive)
                {
                    userChoice = choice;
                    userTweaks = tweaks;
                    overlayActive = true;
                }

                choice = t.choice;
                tweaks = t.tweaks;
            }
            else if (overlayActive)
            {
                choice = userChoice;
                tweaks = userTweaks;
                overlayActive = false;
            }
            else
            {
                return;
            }

            apply();
            optionsChanged.sendChangeMessage();
        }

    private:
        // Written a moment after the last change, so dragging in a picker does not write a file each step.
        void saveTweaks() { saver.startTimer (500); }

        void saveTweaksNow()
        {
            if (settingsFile == juce::File())
                return;

            if (overlayActive)
            {
                presetThemeEdited.sendChangeMessage();
                return;
            }

            juce::PropertiesFile properties (settingsFile, juce::PropertiesFile::Options());

            for (const auto& key : properties.getAllProperties().getAllKeys())
                if (key.startsWith ("tw.") || key.startsWith ("fx."))
                    properties.removeValue (key);

            for (int m = 0; m < 2; ++m)
            {
                const juce::String prefix (m == 1 ? "dark." : "light.");

                for (const auto& [key, value] : tweaks.colours[m])
                    properties.setValue ("tw." + prefix + key, value.toString());

                for (const auto& [key, value] : tweaks.effects[m])
                    properties.setValue ("fx." + prefix + key, (double) value);
            }

            properties.saveIfNeeded();
        }

        void apply()
        {
            if (! hasTweaks())
            {
                classic::apply (look, choice);
            }
            else
            {
                // The tweaked palette goes in as a theme of its own, is applied,
                // and is taken out again so it does not appear in the Theme list.
                auto p = classic::makePalette (choice.theme, choice.darkMode, choice.colour);

                classic::forEachColour (p, [this] (const char* token, juce::Colour& c)
                {
                    if (auto it = tweaks.colours[mode()].find (token); it != tweaks.colours[mode()].end())
                        c = it->second;
                });

                classic::forEachEffect (p.fx, [this] (const char* name, float& value)
                {
                    if (auto it = tweaks.effects[mode()].find (name); it != tweaks.effects[mode()].end())
                        value = it->second;
                });

                p.id = "ultrapatcher-tweaked";
                p.name = "Tweaked";
                classic::addTheme (p, p);
                look.applyTheme (p.id, choice.darkMode, "default");

                for (bool dark : { false, true })
                {
                    auto& list = classic::detail::registry (dark);
                    list.erase (std::remove_if (list.begin(), list.end(), [] (const classic::Palette& x) { return x.id == "ultrapatcher-tweaked"; }),
                                list.end());
                }

                auto& desktop = juce::Desktop::getInstance();

                for (int i = desktop.getNumComponents(); --i >= 0;)
                {
                    desktop.getComponent (i)->sendLookAndFeelChange();
                    desktop.getComponent (i)->repaint();
                }
            }

            look.refreshColours();
            refreshControlThemes (choice);
            auto& desktop = juce::Desktop::getInstance();

            // classic::apply has already told every window; the slider colours
            // changed after that, so tell them once more.
            for (int i = desktop.getNumComponents(); --i >= 0;)
                desktop.getComponent (i)->sendLookAndFeelChange();
        }

        Look look;
        classic::ThemeChoice choice;
        juce::Colour custom;
        juce::File settingsFile;
        Tweaks tweaks;
        bool overlayActive = false, usePreset = true;
        classic::ThemeChoice userChoice;
        Tweaks userTweaks;

        struct Saver : juce::Timer
        {
            void timerCallback() override { stopTimer(); owner->saveTweaksNow(); }
            Shared* owner = nullptr;
        } saver;
    };

    // The theme a control with this id shows, or null to follow the preset's theme.
    inline ControlTheme* activeControlTheme (const juce::String& id)
    {
        if (auto* shared = Shared::self())
            return controlTheme (id, shared->get());

        return nullptr;
    }

    // A "Theme" choice for one control: the first entry follows the preset, the rest are every theme
    // that is loaded, the built-in ones and the user's own.
    inline void fillThemeBox (juce::ComboBox& box)
    {
        box.clear (juce::dontSendNotification);
        box.addItem ("Preset theme (default)", 1);
        int index = 0;

        for (const auto& t : classic::themes())
            box.addItem (t.name, 10 + index++);
    }

    inline void showThemeChoice (juce::ComboBox& box, const juce::String& id)
    {
        int found = 1;
        int index = 0;

        for (const auto& t : classic::themes())
        {
            if (t.id == id)
                found = 10 + index;

            ++index;
        }

        box.setSelectedId (found, juce::dontSendNotification);
    }

    inline juce::String themeChoiceOf (const juce::ComboBox& box)
    {
        const int index = box.getSelectedId() - 10;
        const auto& all = classic::themes();
        return index >= 0 && index < (int) all.size() ? all[(size_t) index].id : juce::String();
    }
}
