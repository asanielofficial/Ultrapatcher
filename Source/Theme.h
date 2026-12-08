#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <classic_look/classic_look.h>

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

    // A colour picker in a popup. The callback runs on every change.
    inline void pickColour (juce::Component& anchor, juce::Colour initial, std::function<void (juce::Colour)> onChange)
    {
        struct Picker : juce::Component, private juce::ChangeListener
        {
            Picker (juce::Colour c, std::function<void (juce::Colour)> fn)
                : selector (juce::ColourSelector::showColourAtTop | juce::ColourSelector::editableColour
                            | juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace),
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

        juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (initial.withAlpha (1.0f), std::move (onChange)),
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
            const auto fill = s.findColour (juce::Slider::trackColourId)
                                  .withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.4f);

            if (style == juce::Slider::LinearBar || style == juce::Slider::LinearBarVertical)
            {
                const juce::Rectangle<int> r (x, y, w, h);
                field (g, r);
                g.setColour (fill);
                g.fillRect (r.reduced (2).withRight (juce::jlimit (2, juce::jmax (2, r.getRight() - 2), (int) pos)));
                return;
            }

            const bool vertical = style == juce::Slider::LinearVertical;
            const auto track = vertical ? juce::Rectangle<int> (x + w / 2 - 3, y, 6, h)
                                        : juce::Rectangle<int> (x, y + h / 2 - 3, w, 6);

            if (const int steps = s.getProperties().getWithDefault ("steps", 0); steps > 1 && steps <= 64)
            {
                g.setColour (pal().text.withAlpha (0.55f));

                for (int i = 0; i < steps; ++i)
                {
                    const float at = s.getPositionOfValue ((double) i / (steps - 1));

                    if (vertical) g.fillRect ((float) (x + w / 2 - 13), at - 0.5f, 26.0f, 1.0f);
                    else          g.fillRect (at - 0.5f, (float) (y + h / 2 - 13), 1.0f, 26.0f);
                }
            }

            field (g, track);
            g.setColour (fill);
            g.fillRect (vertical ? track.reduced (2, 1).withTop ((int) pos)
                                 : track.reduced (1, 2).withRight ((int) pos));

            const auto thumb = vertical ? juce::Rectangle<int> (x + w / 2 - 10, (int) pos - 5, 20, 11)
                                        : juce::Rectangle<int> ((int) pos - 5, y + h / 2 - 10, 11, 20);
            classic::raised (g, thumb, false, s.isMouseOverOrDragging());
        }

        // A raised round knob with a pointer, inside an arc showing its value.
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float proportion,
                               float startAngle, float endAngle, juce::Slider& s) override
        {
            const auto& p = pal();
            const int variant = s.getProperties().getWithDefault ("knobStyle", 0);   // 0 classic, 1 arc, 2 dot
            const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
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
            const float angle = startAngle + proportion * (endAngle - startAngle);
            const float thickness = juce::jmax (2.0f, radius * (variant == 1 ? 0.3f : 0.14f));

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
                    arc (angle, fill);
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
    // One per loaded binary, shared by every open editor (hold it through a
    // juce::SharedResourcePointer). Hosted plugins are separate binaries, so
    // making this the default LookAndFeel does not restyle them.
    class Shared
    {
    public:
        Shared()
        {
            choice.darkMode = true;   // Ultrapatcher opens in dark Bevel
            juce::LookAndFeel::setDefaultLookAndFeel (&look);
        }

        ~Shared()
        {
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }

        // Editors listen here for changes to the interface options.
        juce::ChangeBroadcaster optionsChanged;

        // Reads the saved choice and applies it to every open window. Theme
        // files in themeFolder are read first, so the choice can name them.
        void load (const juce::File& file, const juce::File& themeFolder)
        {
            for (const auto& themeFile : themeFolder.findChildFiles (juce::File::findFiles, false, "*.json"))
                classic::loadThemes (themeFile);   // a broken file is skipped

            juce::PropertiesFile properties (file, juce::PropertiesFile::Options());
            choice.load (properties);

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

        void set (const classic::ThemeChoice& newChoice, const juce::File& file)
        {
            choice = newChoice;
            juce::PropertiesFile properties (file, juce::PropertiesFile::Options());
            choice.save (properties);

            if (custom != juce::Colour())
                properties.setValue ("customColour", custom.toString());

            properties.saveIfNeeded();
            apply();
        }

        const classic::ThemeChoice& get() const { return choice; }

    private:
        void apply()
        {
            classic::apply (look, choice);
            look.refreshColours();
            auto& desktop = juce::Desktop::getInstance();

            // classic::apply has already told every window; the slider colours
            // changed after that, so tell them once more.
            for (int i = desktop.getNumComponents(); --i >= 0;)
                desktop.getComponent (i)->sendLookAndFeelChange();
        }

        Look look;
        classic::ThemeChoice choice;
        juce::Colour custom;
    };
}
