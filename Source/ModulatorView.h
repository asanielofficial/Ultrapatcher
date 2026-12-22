#pragma once

#include "PluginProcessor.h"
#include "SourceColours.h"
#include "Theme.h"
#include <deque>

// A panel control that shows one of the eight modulators: its waveform with a moving marker, a scrolling
// trace of its output, a bar, a dial, or a compact card with the modulator's own settings. All of them
// can be dragged onto a parameter to assign the modulator, like the strips in the Modulators panel.
class ModulatorView : public juce::Component
{
public:
    enum Style { waveform, trace, bar, dial, card };

    ModulatorView (UltrapatcherProcessor& p, int modulatorIndex) : proc (p), index (modulatorIndex)
    {
        setOpaque (false);
        rebuild();
    }

    void configure (int newStyle, juce::Colour accent, bool newGlow, bool newRounded, int newThickness, juce::Colour text, float textPx)
    {
        const bool restyle = juce::jlimit (0, 4, newStyle) != style;
        style = juce::jlimit (0, 4, newStyle);
        colour = accent;
        glow = newGlow;
        rounded = newRounded;
        thickness = newThickness;
        textColour = text;
        textSize = textPx;

        if (restyle)
            rebuild();

        resized();
        repaint();
    }

    // About 30 times a second.
    void tick()
    {
        if (! isShowing())
            return;

        if (auto* m = proc.getModulator (index))
        {
            const float v = m->output.load();
            history.push_back (v);

            while (history.size() > 400)
                history.pop_front();

            const int t = m->type->getIndex();

            if (t != lastType)
            {
                lastType = t;
                layoutCard();
            }

            if (style == card)
            {
                const int driven = (int) proc.getSlotTargets (UltrapatcherProcessor::modSlot (index)).size();

                if (driven != lastDriven)
                {
                    lastDriven = driven;
                    repaint();
                }
            }
        }

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto* m = proc.getModulator (index);
        auto area = getLocalBounds().toFloat();
        const float radius = rounded ? 10.0f : 3.0f;

        if (m == nullptr)
        {
            g.setColour (theme::muted());
            g.setFont (textSize);
            g.drawFittedText ("Choose a modulator", getLocalBounds(), juce::Justification::centred, 2);
            return;
        }

        if (style == card)
        {
            looks::well (g, area, false, radius);
            auto inner = area.reduced (6.0f);
            auto header = inner.removeFromTop (textSize + 6.0f);
            g.setColour (colour);
            g.fillEllipse (header.removeFromLeft (10.0f).withSizeKeepingCentre (8.0f, 8.0f));
            g.setColour (textColour);
            g.setFont (juce::FontOptions (textSize, juce::Font::bold));
            g.drawText (proc.getSourceName (UltrapatcherProcessor::modSlot (index)), header.withTrimmedLeft (4.0f).toNearestInt(),
                        juce::Justification::centredLeft, true);

            const auto driven = proc.getSlotTargets (UltrapatcherProcessor::modSlot (index));
            const int bottomPad = (int) (textSize + 6.0f);
            auto footer = inner.removeFromBottom ((float) bottomPad);
            g.setColour (theme::muted());
            g.setFont (textSize * 0.9f);
            juce::String names;

            for (size_t i = 0; i < driven.size() && i < 3; ++i)
                names << (i > 0 ? ", " : "") << driven[i].paramName;

            if (driven.size() > 3)
                names << " +" << juce::String ((int) driven.size() - 3);

            g.drawText (driven.empty() ? juce::String ("Drives nothing yet (drag this onto a parameter)") : "Drives: " + names,
                        footer.toNearestInt(), juce::Justification::centredLeft, true);

            drawWave (g, waveArea(), *m, radius);
            return;
        }

        switch (style)
        {
            case waveform: looks::well (g, area, false, radius); drawWave (g, area.reduced (4.0f), *m, radius); break;
            case trace:    looks::well (g, area, false, radius); drawTrace (g, area.reduced (4.0f)); break;
            case bar:      drawBar (g, area, *m, radius); break;
            case dial:     drawDial (g, area, *m); break;
            default: break;
        }

    }

    void resized() override { layoutCard(); }

    void mouseDown (const juce::MouseEvent&) override { dragged = false; }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragged || e.getDistanceFromDragStart() < 6 || proc.getModulator (index) == nullptr)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! container->isDragAndDropActive())
            {
                dragged = true;
                const int slot = UltrapatcherProcessor::modSlot (index);
                container->startDragging (makeSourceDrag (slot), this, makeSourceDragImage (proc.getSourceName (slot), colour));
            }
    }

private:
    static float stepped (int i)   // a repeatable "random" pattern for the sample and hold picture
    {
        static const float v[] = { 0.2f, 0.75f, 0.45f, 0.95f, 0.1f, 0.6f, 0.35f, 0.85f };
        return v[i & 7];
    }

    float curveAt (ModulatorProcessor& m, float x) const   // x in 0..1 across the picture
    {
        switch (m.type->getIndex())
        {
            case ModulatorProcessor::lfo:    return ModulatorProcessor::shapeValue (m.shape->getIndex(), x);
            case ModulatorProcessor::random: return stepped ((int) (x * 8.0f));
            case ModulatorProcessor::envelope:
            {
                const float a = juce::jlimit (0.05f, 0.45f, m.attack->get() / 500.0f * 0.45f + 0.05f);
                const float r = juce::jlimit (0.1f, 0.9f, m.release->get() / 2000.0f * 0.8f + 0.1f);
                return x < a ? x / a : juce::jmax (0.0f, 1.0f - (x - a) / r);
            }
            default: break;
        }

        return 0.0f;
    }

    void drawWave (juce::Graphics& g, juce::Rectangle<float> r, ModulatorProcessor& m, float)
    {
        r = r.reduced (3.0f);
        const bool isEnv = m.type->getIndex() == ModulatorProcessor::envelope;
        const bool off = m.type->getIndex() == ModulatorProcessor::off;
        juce::Path p;
        const int n = juce::jmax (8, (int) r.getWidth());

        for (int i = 0; i <= n; ++i)
        {
            const float x = (float) i / (float) n;
            const float y = r.getBottom() - curveAt (m, x) * r.getHeight();
            if (i == 0) p.startNewSubPath (r.getX() + x * r.getWidth(), y); else p.lineTo (r.getX() + x * r.getWidth(), y);
        }

        g.setColour (theme::muted().withAlpha (0.25f));
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());

        if (glow && ! off)
        {
            g.setColour (colour.withAlpha (0.25f));
            g.strokePath (p, juce::PathStrokeType (5.0f * thicknessFactor (thickness), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour (colour.withAlpha (off ? 0.35f : 1.0f));
        g.strokePath (p, juce::PathStrokeType (1.6f * thicknessFactor (thickness), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // the marker: where in the cycle it is, and what it is putting out
        const float out = m.output.load();
        const float x = isEnv ? 0.0f : r.getX() + m.phaseOut.load() * r.getWidth();

        if (! isEnv && ! off)
        {
            g.setColour (colour.withAlpha (0.7f));
            g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
            g.fillEllipse (x - 4.0f, r.getBottom() - out * r.getHeight() - 4.0f, 8.0f, 8.0f);
        }
        else if (isEnv)
        {
            g.setColour (colour);
            g.fillRect (juce::Rectangle<float> (r.getX() - 2.0f, r.getBottom() - out * r.getHeight(), 5.0f, 2.0f));
            g.setColour (colour.withAlpha (0.18f));
            g.fillRect (r.withTrimmedTop (r.getHeight() * (1.0f - out)).withWidth (4.0f));
        }
    }

    void drawTrace (juce::Graphics& g, juce::Rectangle<float> r)
    {
        r = r.reduced (3.0f);

        if (history.size() < 2)
            return;

        juce::Path p;
        const int n = (int) history.size();
        const float dx = r.getWidth() / 399.0f;

        for (int i = 0; i < n; ++i)
        {
            const float x = r.getRight() - (float) (n - 1 - i) * dx;
            const float y = r.getBottom() - history[(size_t) i] * r.getHeight();
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }

        g.setColour (theme::muted().withAlpha (0.25f));
        g.drawHorizontalLine ((int) r.getCentreY(), r.getX(), r.getRight());

        if (glow)
        {
            g.setColour (colour.withAlpha (0.25f));
            g.strokePath (p, juce::PathStrokeType (5.0f * thicknessFactor (thickness)));
        }

        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.6f * thicknessFactor (thickness)));
    }

    void drawBar (juce::Graphics& g, juce::Rectangle<float> area, ModulatorProcessor& m, float radius)
    {
        const float v = juce::jlimit (0.0f, 1.0f, m.output.load());
        auto track = area.reduced (2.0f);
        looks::well (g, track, false, rounded ? track.getHeight() * 0.5f : radius);
        auto fill = track.reduced (2.0f);
        fill = fill.withWidth (juce::jmax (0.0f, fill.getWidth() * v));

        if (! fill.isEmpty())
        {
            looks::surface (g, fill, false, colour, false, false, rounded ? fill.getHeight() * 0.5f : juce::jmax (1.0f, radius - 1.0f));

            if (glow)
            {
                g.setColour (colour.withAlpha (0.25f));
                g.fillRoundedRectangle (fill.expanded (2.0f), radius);
            }
        }

        g.setColour (textColour);
        g.setFont (juce::jmin (textSize, track.getHeight() * 0.7f));
        g.drawText (juce::String (juce::roundToInt (v * 100.0f)) + "%", track.toNearestInt(), juce::Justification::centred);
    }

    void drawDial (juce::Graphics& g, juce::Rectangle<float> area, ModulatorProcessor& m)
    {
        const float v = juce::jlimit (0.0f, 1.0f, m.output.load());
        const float d = juce::jmin (area.getWidth(), area.getHeight() - textSize - 2.0f);
        auto dialArea = juce::Rectangle<float> (d, d).withCentre ({ area.getCentreX(), area.getY() + d * 0.5f + 1.0f }).reduced (3.0f);
        const float a0 = juce::MathConstants<float>::pi * 1.2f, a1 = juce::MathConstants<float>::pi * 2.8f;
        const float angle = a0 + v * (a1 - a0);
        const float stroke = juce::jmax (2.0f, d * 0.09f * thicknessFactor (thickness));

        looks::surface (g, dialArea.reduced (stroke * 1.5f), true, juce::Colour(), false, false, 0.0f);

        juce::Path track, value;
        track.addCentredArc (dialArea.getCentreX(), dialArea.getCentreY(), dialArea.getWidth() * 0.5f, dialArea.getHeight() * 0.5f, 0.0f, a0, a1, true);
        value.addCentredArc (dialArea.getCentreX(), dialArea.getCentreY(), dialArea.getWidth() * 0.5f, dialArea.getHeight() * 0.5f, 0.0f, a0, angle, true);
        g.setColour (theme::muted().withAlpha (0.35f));
        g.strokePath (track, juce::PathStrokeType (stroke));

        if (glow)
        {
            g.setColour (colour.withAlpha (0.25f));
            g.strokePath (value, juce::PathStrokeType (stroke * 2.0f));
        }

        g.setColour (colour);
        g.strokePath (value, juce::PathStrokeType (stroke));

        const auto c = dialArea.getCentre();
        const float inner = dialArea.getWidth() * 0.5f - stroke * 2.0f;
        g.setColour (textColour);
        g.drawLine (c.x + std::cos (angle) * inner * 0.3f, c.y + std::sin (angle) * inner * 0.3f,
                    c.x + std::cos (angle) * inner, c.y + std::sin (angle) * inner, stroke * 0.6f);

        g.setFont (textSize);
        g.drawText (juce::String (juce::roundToInt (v * 100.0f)) + "%",
                    area.withTop (area.getBottom() - textSize - 2.0f).toNearestInt(), juce::Justification::centred);
    }

    juce::Rectangle<float> waveArea() const
    {
        auto r = getLocalBounds().toFloat().reduced (6.0f);
        r.removeFromTop (textSize + 6.0f);
        r.removeFromBottom (textSize + 6.0f);
        const float h = juce::jmax (24.0f, r.getHeight() * 0.38f);
        return r.removeFromTop (h);
    }

    // The card's own controls
    void rebuild()
    {
        typeAtt.reset(); shapeAtt.reset(); divisionAtt.reset();
        rateAtt.reset(); phaseAtt.reset(); attackAtt.reset(); releaseAtt.reset(); syncAtt.reset();

        for (auto* c : allControls())
            removeChildComponent (c);

        if (style != card)
            return;

        auto* m = proc.getModulator (index);

        if (m == nullptr)
            return;

        auto fillCombo = [this] (juce::ComboBox& box, juce::AudioParameterChoice* p)
        {
            box.clear (juce::dontSendNotification);
            box.addItemList (p->choices, 1);
            addAndMakeVisible (box);
        };

        fillCombo (typeBox, m->type);
        fillCombo (shapeBox, m->shape);
        fillCombo (divisionBox, m->division);
        typeAtt  = std::make_unique<juce::ComboBoxParameterAttachment> (*m->type, typeBox);
        shapeAtt = std::make_unique<juce::ComboBoxParameterAttachment> (*m->shape, shapeBox);
        divisionAtt = std::make_unique<juce::ComboBoxParameterAttachment> (*m->division, divisionBox);

        auto setupSlider = [this] (juce::Slider& s, juce::Label& l, const juce::String& name)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 18);
            addAndMakeVisible (s);
            l.setText (name, juce::dontSendNotification);
            l.setJustificationType (juce::Justification::centredLeft);
            l.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (l);
        };

        setupSlider (rateSlider, rateLabel, "Rate");
        setupSlider (phaseSlider, phaseLabel, "Phase");
        setupSlider (attackSlider, attackLabel, "Attack");
        setupSlider (releaseSlider, releaseLabel, "Release");
        rateAtt = std::make_unique<juce::SliderParameterAttachment> (*m->rate, rateSlider, nullptr);
        phaseAtt = std::make_unique<juce::SliderParameterAttachment> (*m->phase, phaseSlider, nullptr);
        attackAtt = std::make_unique<juce::SliderParameterAttachment> (*m->attack, attackSlider, nullptr);
        releaseAtt = std::make_unique<juce::SliderParameterAttachment> (*m->release, releaseSlider, nullptr);

        syncButton.setButtonText ("Sync");
        addAndMakeVisible (syncButton);
        syncAtt = std::make_unique<juce::ButtonParameterAttachment> (*m->sync, syncButton, nullptr);

        lastType = -1;
        layoutCard();
    }

    std::vector<juce::Component*> allControls()
    {
        return { &typeBox, &shapeBox, &divisionBox, &rateSlider, &phaseSlider, &attackSlider, &releaseSlider,
                 &rateLabel, &phaseLabel, &attackLabel, &releaseLabel, &syncButton };
    }

    void layoutCard()
    {
        if (style != card)
            return;

        auto* m = proc.getModulator (index);

        if (m == nullptr)
            return;

        const int t = m->type->getIndex();
        const bool isLfo = t == ModulatorProcessor::lfo, isRandom = t == ModulatorProcessor::random, isEnv = t == ModulatorProcessor::envelope;
        const bool synced = m->sync->get();

        for (auto* c : allControls())
            c->setVisible (false);

        auto r = getLocalBounds().reduced (6);
        r.removeFromTop ((int) (textSize + 6.0f));
        r.removeFromBottom ((int) (textSize + 6.0f));
        r.removeFromTop ((int) waveArea().getHeight() + 4);

        const int rowH = juce::jlimit (20, 30, r.getHeight() / 3);
        auto row = [&r, rowH] { return r.removeFromTop (rowH).reduced (0, 1); };

        auto first = row();
        typeBox.setBounds (first.removeFromLeft (first.getWidth() * (isLfo ? 50 : 100) / 100 - 2));
        typeBox.setVisible (true);

        if (isLfo)
        {
            shapeBox.setBounds (first.withTrimmedLeft (4));
            shapeBox.setVisible (true);
        }

        auto labelled = [] (juce::Rectangle<int> rr, juce::Label& l, juce::Slider& s)
        {
            l.setBounds (rr.removeFromLeft (46));
            s.setBounds (rr);
            l.setVisible (true);
            s.setVisible (true);
        };

        if (isLfo || isRandom)
        {
            auto second = row();
            syncButton.setBounds (second.removeFromLeft (62));
            syncButton.setVisible (true);

            if (synced)
            {
                divisionBox.setBounds (second.reduced (2, 0));
                divisionBox.setVisible (true);
            }
            else
                labelled (second, rateLabel, rateSlider);

            labelled (row(), phaseLabel, phaseSlider);
        }
        else if (isEnv)
        {
            labelled (row(), attackLabel, attackSlider);
            labelled (row(), releaseLabel, releaseSlider);
        }

        const auto txt = textColour;

        for (auto* l : { &rateLabel, &phaseLabel, &attackLabel, &releaseLabel })
        {
            l->setColour (juce::Label::textColourId, txt);
            l->setFont (juce::FontOptions (juce::jmin (textSize, 13.0f)));
        }

        syncButton.setColour (juce::ToggleButton::textColourId, txt);
        syncButton.setColour (juce::ToggleButton::tickColourId, colour);
    }

    UltrapatcherProcessor& proc;
    int index = 0, style = 0, thickness = 0, lastType = -1, lastDriven = -1;
    juce::Colour colour { juce::Colours::white }, textColour { juce::Colours::white };
    bool glow = false, rounded = false, dragged = false;
    float textSize = 13.0f;
    std::deque<float> history;

    juce::ComboBox typeBox, shapeBox, divisionBox;
    juce::Slider rateSlider, phaseSlider, attackSlider, releaseSlider;
    juce::Label rateLabel, phaseLabel, attackLabel, releaseLabel;
    juce::ToggleButton syncButton;
    std::unique_ptr<juce::ComboBoxParameterAttachment> typeAtt, shapeAtt, divisionAtt;
    std::unique_ptr<juce::SliderParameterAttachment> rateAtt, phaseAtt, attackAtt, releaseAtt;
    std::unique_ptr<juce::ButtonParameterAttachment> syncAtt;
};
