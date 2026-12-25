#pragma once

#include "PluginProcessor.h"
#include "SourceColours.h"
#include "Theme.h"
#include "ModulatorCurve.h"
#include "MappingEditor.h"
#include <deque>

// A panel control that shows one of the eight modulators: its waveform with a moving marker, a scrolling
// trace of its output, a bar, a dial, or a compact card with the modulator's own settings. All of them
// can be dragged onto a parameter to assign the modulator, like the strips in the Modulators panel.
class ModulatorView : public juce::Component
{
public:
    enum Style { waveform, trace, bar, dial, card, filledWave, historyBars, verticalBar, ring, compactCard, numStyles };
    static bool isCard (int st) { return st == card || st == compactCard; }

    ModulatorView (UltrapatcherProcessor& p, int modulatorIndex) : proc (p), index (modulatorIndex)
    {
        setOpaque (false);
        rebuild();
    }

    void configure (int newStyle, juce::Colour accent, bool newGlow, bool newRounded, int newThickness, juce::Colour text, float textPx)
    {
        const bool restyle = juce::jlimit (0, (int) numStyles - 1, newStyle) != style;
        style = juce::jlimit (0, (int) numStyles - 1, newStyle);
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

            if (isCard (style))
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

        if (isCard (style))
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
            case filledWave: looks::well (g, area, false, radius); drawWave (g, area.reduced (4.0f), *m, radius, true); break;
            case historyBars: looks::well (g, area, false, radius); drawHistoryBars (g, area.reduced (4.0f)); break;
            case verticalBar: drawVerticalBar (g, area, *m, radius); break;
            case ring: drawRing (g, area, *m); break;
            case trace:    looks::well (g, area, false, radius); drawTrace (g, area.reduced (4.0f)); break;
            case bar:      drawBar (g, area, *m, radius); break;
            case dial:     drawDial (g, area, *m); break;
            default: break;
        }

    }

    void resized() override { layoutCard(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragged = false;
        editingCurve = false;

        if (e.mods.isPopupMenu())
        {
            showMenu();
            return;
        }

        // the footer of a card opens the mapping editor (range, curve, invert and remove for each target)
        if (isCard (style) && footerArea().contains (e.getPosition()))
        {
            juce::CallOutBox::launchAsynchronously (makeSlotMappingEditor (proc, UltrapatcherProcessor::modSlot (index)),
                                                    getScreenBounds(), nullptr);
            return;
        }

        // with the Custom shape the picture itself is the editor
        if (auto* m = proc.getModulator (index))
            if (((m->type->getIndex() == ModulatorProcessor::lfo && m->shape->getIndex() == ModulatorProcessor::custom) || m->type->getIndex() == ModulatorProcessor::sequencer)
                && (style == waveform || style == filledWave || (isCard (style) && waveArea().contains (e.position))))
            {
                editingCurve = true;
                editCurve (e);
            }
    }

    void mouseUp (const juce::MouseEvent&) override { editingCurve = false; }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (editingCurve)
        {
            editCurve (e);
            return;
        }

        if (dragged || e.getDistanceFromDragStart() < 6 || proc.getModulator (index) == nullptr || e.mods.isPopupMenu())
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
    juce::Rectangle<int> footerArea() const
    {
        return getLocalBounds().reduced (6).removeFromBottom ((int) (textSize + 6.0f));
    }

    void editCurve (const juce::MouseEvent& e)
    {
        auto* m = proc.getModulator (index);

        if (m == nullptr)
            return;

        const auto r = (isCard (style) ? waveArea() : getLocalBounds().toFloat().reduced (7.0f));
        const float level = juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight());

        if (m->type->getIndex() == ModulatorProcessor::sequencer)
        {
            const int n = juce::jlimit (2, ModulatorProcessor::kSeqSteps, m->seqLength->get());
            const int s = juce::jlimit (0, n - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * (float) n));
            m->seq[(size_t) s].store (level);
            repaint();
            return;
        }

        const int i = juce::jlimit (0, ModulatorProcessor::kCurvePoints - 1,
                                    juce::roundToInt ((e.position.x - r.getX()) / r.getWidth() * (float) ModulatorProcessor::kCurvePoints));
        m->curve[(size_t) i].store (level);
        repaint();
    }

    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Edit mappings...");
        menu.addItem (2, "Clear mappings");
        menu.addSeparator();
        addModulatorMenuItems (menu, 10);

        juce::Component::SafePointer<ModulatorView> safe (this);
        menu.showMenuAsync ({}, [safe] (int r)
        {
            if (safe == nullptr || r == 0)
                return;

            const int slot = UltrapatcherProcessor::modSlot (safe->index);

            if (r == 1)
                juce::CallOutBox::launchAsynchronously (makeSlotMappingEditor (safe->proc, slot), safe->getScreenBounds(), nullptr);
            else if (r == 2)
                safe->proc.clearSlot (slot);
            else
                handleModulatorMenu (safe->proc, safe->index, r, 10, *safe);
        });
    }

    static float stepped (int i)   // a repeatable "random" pattern for the sample and hold picture
    {
        static const float v[] = { 0.2f, 0.75f, 0.45f, 0.95f, 0.1f, 0.6f, 0.35f, 0.85f };
        return v[i & 7];
    }

    // What the output would be at a point in the cycle: invert, depth and offset included.
    float curveAt (ModulatorProcessor& m, float x) const
    {
        if (m.type->getIndex() == ModulatorProcessor::off)
            return 0.0f;

        float v = rawCurve (m, x);
        v = m.invert->get() ? 1.0f - v : v;
        return juce::jlimit (0.0f, 1.0f, m.offset->get() + m.depth->get() * v);
    }

    float rawCurve (ModulatorProcessor& m, float x) const   // x in 0..1 across the picture
    {
        switch (m.type->getIndex())
        {
            case ModulatorProcessor::lfo:    return m.drawShapeAt (x);
            case ModulatorProcessor::random: return stepped ((int) (x * 8.0f));
            case ModulatorProcessor::envelope:
            {
                const float a = juce::jlimit (0.05f, 0.45f, m.attack->get() / 500.0f * 0.45f + 0.05f);
                const float r = juce::jlimit (0.1f, 0.9f, m.release->get() / 2000.0f * 0.8f + 0.1f);
                return x < a ? x / a : juce::jmax (0.0f, 1.0f - (x - a) / r);
            }
            case ModulatorProcessor::follower: return m.followValue.load();
            case ModulatorProcessor::sequencer:
            {
                const int n = juce::jlimit (2, ModulatorProcessor::kSeqSteps, m.seqLength->get());
                return m.seq[(size_t) juce::jlimit (0, n - 1, (int) (x * (float) n))].load();
            }
            case ModulatorProcessor::adsr:
            {
                const float a = 0.2f, d = 0.2f, rl = 0.25f, s = m.sustain->get();
                if (x < a) return x / a;
                if (x < a + d) return 1.0f - (1.0f - s) * (x - a) / d;
                if (x < 1.0f - rl) return s;
                return s * juce::jmax (0.0f, (1.0f - x) / rl);
            }
            default: break;
        }

        return 0.0f;
    }

    void drawWave (juce::Graphics& g, juce::Rectangle<float> r, ModulatorProcessor& m, float, bool fill = false)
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

        if (fill && ! off)
        {
            juce::Path area (p);
            area.lineTo (r.getRight(), r.getBottom());
            area.lineTo (r.getX(), r.getBottom());
            area.closeSubPath();
            g.setColour (colour.withAlpha (0.28f));
            g.fillPath (area);
        }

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

    void drawHistoryBars (juce::Graphics& g, juce::Rectangle<float> r)
    {
        const int n = 48;
        const float w = r.getWidth() / (float) n;
        const int have = (int) history.size();

        for (int i = 0; i < n; ++i)
        {
            const int hi = have - 1 - (n - 1 - i) * 4;
            const float v = hi >= 0 ? history[(size_t) hi] : 0.0f;
            const float h = juce::jmax (1.5f, v * r.getHeight());
            g.setColour (colour.withAlpha (0.35f + 0.65f * (float) i / (float) n));
            g.fillRoundedRectangle (r.getX() + (float) i * w + 0.5f, r.getBottom() - h, juce::jmax (1.0f, w - 1.0f), h, rounded ? w * 0.4f : 0.0f);
        }
    }

    void drawVerticalBar (juce::Graphics& g, juce::Rectangle<float> area, ModulatorProcessor& m, float radius)
    {
        const float v = juce::jlimit (0.0f, 1.0f, m.output.load());
        auto track = area.reduced (2.0f);
        looks::well (g, track, false, rounded ? track.getWidth() * 0.5f : radius);
        auto fill = track.reduced (2.0f);
        const float h = fill.getHeight() * v;
        fill = fill.withTop (fill.getBottom() - h);

        if (! fill.isEmpty())
            looks::surface (g, fill, false, colour, false, false, rounded ? fill.getWidth() * 0.5f : juce::jmax (1.0f, radius - 1.0f));

        if (glow && ! fill.isEmpty())
        {
            g.setColour (colour.withAlpha (0.25f));
            g.fillRoundedRectangle (fill.expanded (2.0f), radius);
        }
    }

    void drawRing (juce::Graphics& g, juce::Rectangle<float> area, ModulatorProcessor& m)
    {
        // the waveform wrapped round a circle, with a dot where the cycle is now
        const float d = juce::jmin (area.getWidth(), area.getHeight());
        auto c = area.getCentre();
        const float r0 = d * 0.28f, r1 = d * 0.46f;
        juce::Path p;
        const int n = 160;

        for (int i = 0; i <= n; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) n - juce::MathConstants<float>::halfPi;
            const float rr = r0 + curveAt (m, (float) i / (float) n) * (r1 - r0);
            const juce::Point<float> pt (c.x + std::cos (a) * rr, c.y + std::sin (a) * rr);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }

        g.setColour (theme::muted().withAlpha (0.3f));
        g.drawEllipse (c.x - r0, c.y - r0, r0 * 2.0f, r0 * 2.0f, 1.0f);

        if (glow)
        {
            g.setColour (colour.withAlpha (0.25f));
            g.strokePath (p, juce::PathStrokeType (5.0f * thicknessFactor (thickness)));
        }

        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.8f * thicknessFactor (thickness)));

        if (m.type->getIndex() != ModulatorProcessor::off && m.type->getIndex() != ModulatorProcessor::envelope)
        {
            const float a = juce::MathConstants<float>::twoPi * m.phaseOut.load() - juce::MathConstants<float>::halfPi;
            const float rr = r0 + m.output.load() * (r1 - r0);
            g.fillEllipse (c.x + std::cos (a) * rr - 4.0f, c.y + std::sin (a) * rr - 4.0f, 8.0f, 8.0f);
        }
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
        typeAtt.reset(); shapeAtt.reset(); divisionAtt.reset(); syncAtt.reset(); invertAtt.reset(); retrigAtt.reset();

        for (auto& sa : sliderAtts)
            sa.reset();

        for (auto* c : allControls())
            removeChildComponent (c);

        if (! isCard (style))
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

        struct Spec { juce::Slider* s; juce::Label* l; const char* name; juce::RangedAudioParameter* p; };
        const Spec specs[] = { { &rateSlider, &rateLabel, "Rate", m->rate }, { &phaseSlider, &phaseLabel, "Phase", m->phase },
                               { &attackSlider, &attackLabel, "Attack", m->attack }, { &releaseSlider, &releaseLabel, "Release", m->release },
                               { &depthSlider, &depthLabel, "Depth", m->depth }, { &offsetSlider, &offsetLabel, "Offset", m->offset },
                               { &smoothSlider, &smoothLabel, "Smooth", m->smooth }, { &followSlider, &followLabel, "Macro", m->follow },
                               { &stepsSlider, &stepsLabel, "Steps", m->steps }, { &widthSlider, &widthLabel, "Width", m->width },
                               { &decaySlider, &decayLabel, "Decay", m->decay }, { &sustainSlider, &sustainLabel, "Sustain", m->sustain },
                               { &seqLenSlider, &seqLenLabel, "Steps", m->seqLength } };

        size_t i = 0;

        for (const auto& sp : specs)
        {
            sp.s->setSliderStyle (juce::Slider::LinearHorizontal);
            sp.s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 18);
            addAndMakeVisible (*sp.s);
            sp.l->setText (sp.name, juce::dontSendNotification);
            sp.l->setJustificationType (juce::Justification::centredLeft);
            sp.l->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*sp.l);
            sliderAtts[i++] = std::make_unique<juce::SliderParameterAttachment> (*sp.p, *sp.s, nullptr);
        }

        syncButton.setButtonText ("Sync");
        invertButton.setButtonText ("Invert");
        retrigButton.setButtonText ("Retrig");

        for (auto* b : { &syncButton, &invertButton, &retrigButton })
            addAndMakeVisible (*b);

        syncAtt = std::make_unique<juce::ButtonParameterAttachment> (*m->sync, syncButton, nullptr);
        invertAtt = std::make_unique<juce::ButtonParameterAttachment> (*m->invert, invertButton, nullptr);
        retrigAtt = std::make_unique<juce::ButtonParameterAttachment> (*m->retrigger, retrigButton, nullptr);

        lastType = -1;
        layoutCard();
    }

    std::vector<juce::Component*> allControls()
    {
        return { &typeBox, &shapeBox, &divisionBox, &rateSlider, &phaseSlider, &attackSlider, &releaseSlider, &depthSlider, &offsetSlider,
                 &smoothSlider, &followSlider, &stepsSlider, &widthSlider, &decaySlider, &sustainSlider, &seqLenSlider,
                 &decayLabel, &sustainLabel, &seqLenLabel,
                 &rateLabel, &phaseLabel, &attackLabel, &releaseLabel, &depthLabel, &offsetLabel, &smoothLabel, &followLabel, &stepsLabel, &widthLabel,
                 &syncButton, &invertButton, &retrigButton };
    }

    void layoutCard()
    {
        if (! isCard (style))
            return;

        auto* m = proc.getModulator (index);

        if (m == nullptr)
            return;

        const int t = m->type->getIndex(), sh = m->shape->getIndex();
        const bool isLfo = t == ModulatorProcessor::lfo, isRandom = t == ModulatorProcessor::random;
        const bool isSeq = t == ModulatorProcessor::sequencer, isAdsr = t == ModulatorProcessor::adsr;
        const bool periodic = isLfo || isRandom || isSeq;
        const bool isEnv = t == ModulatorProcessor::envelope, isFol = t == ModulatorProcessor::follower, synced = m->sync->get();

        for (auto* c : allControls())
            c->setVisible (false);

        auto r = getLocalBounds().reduced (6);
        r.removeFromTop ((int) (textSize + 6.0f));
        r.removeFromBottom ((int) (textSize + 6.0f));
        r.removeFromTop ((int) waveArea().getHeight() + 4);

        struct Item { juce::Component* c; juce::Label* l; };
        std::vector<std::vector<Item>> rows;

        rows.push_back (isLfo ? std::vector<Item> { { &typeBox, nullptr }, { &shapeBox, nullptr } } : std::vector<Item> { { &typeBox, nullptr } });

        if (isFol)   rows.push_back ({ { &followSlider, &followLabel } });
        if (periodic) rows.push_back (synced ? std::vector<Item> { { &syncButton, nullptr }, { &divisionBox, nullptr } }
                                             : std::vector<Item> { { &syncButton, nullptr }, { &rateSlider, &rateLabel } });
        if (isSeq)   rows.push_back ({ { &seqLenSlider, &seqLenLabel } });
        if (isEnv || isAdsr) rows.push_back ({ { &attackSlider, &attackLabel } });
        if (isAdsr)  { rows.push_back ({ { &decaySlider, &decayLabel } }); rows.push_back ({ { &sustainSlider, &sustainLabel } }); }
        if (isEnv || isAdsr) rows.push_back ({ { &releaseSlider, &releaseLabel } });
        if (isLfo && sh == ModulatorProcessor::steppedShape) rows.push_back ({ { &stepsSlider, &stepsLabel } });
        if (isLfo && sh == ModulatorProcessor::square)       rows.push_back ({ { &widthSlider, &widthLabel } });

        if (t != ModulatorProcessor::off)
        {
            rows.push_back ({ { &depthSlider, &depthLabel } });

            if (style == card)
            {
                rows.push_back ({ { &offsetSlider, &offsetLabel } });
                rows.push_back ({ { &smoothSlider, &smoothLabel } });
                rows.push_back (periodic ? std::vector<Item> { { &invertButton, nullptr }, { &retrigButton, nullptr } }
                                         : std::vector<Item> { { &invertButton, nullptr } });
            }
        }

        const int rowH = 22;
        const int fit = juce::jmax (1, r.getHeight() / (rowH + 2));

        for (int ri = 0; ri < (int) rows.size() && ri < fit; ++ri)
        {
            auto row = r.removeFromTop (rowH).reduced (0, 1);
            r.removeFromTop (2);
            const int n = (int) rows[(size_t) ri].size();

            for (int i = 0; i < n; ++i)
            {
                auto cell = i == n - 1 ? row : row.removeFromLeft (row.getWidth() / (n - i)).withTrimmedRight (3);
                auto& item = rows[(size_t) ri][(size_t) i];

                if (item.l != nullptr)
                {
                    item.l->setBounds (cell.removeFromLeft (46));
                    item.l->setVisible (true);
                }

                item.c->setBounds (cell);
                item.c->setVisible (true);
            }
        }

        const auto txt = textColour;

        for (auto* l : { &rateLabel, &phaseLabel, &attackLabel, &releaseLabel, &depthLabel, &offsetLabel, &smoothLabel, &followLabel, &stepsLabel, &widthLabel, &decayLabel, &sustainLabel, &seqLenLabel })
        {
            l->setColour (juce::Label::textColourId, txt);
            l->setFont (juce::FontOptions (juce::jmin (textSize, 13.0f)));
        }

        for (auto* b : { &syncButton, &invertButton, &retrigButton })
        {
            b->setColour (juce::ToggleButton::textColourId, txt);
            b->setColour (juce::ToggleButton::tickColourId, colour);
        }
    }

    UltrapatcherProcessor& proc;
    int index = 0, style = 0, thickness = 0, lastType = -1, lastDriven = -1;
    juce::Colour colour { juce::Colours::white }, textColour { juce::Colours::white };
    bool glow = false, rounded = false, dragged = false, editingCurve = false;
    float textSize = 13.0f;
    std::deque<float> history;

    juce::ComboBox typeBox, shapeBox, divisionBox;
    juce::Slider rateSlider, phaseSlider, attackSlider, releaseSlider, depthSlider, offsetSlider, smoothSlider, followSlider, stepsSlider, widthSlider,
                 decaySlider, sustainSlider, seqLenSlider;
    juce::Label rateLabel, phaseLabel, attackLabel, releaseLabel, depthLabel, offsetLabel, smoothLabel, followLabel, stepsLabel, widthLabel,
                decayLabel, sustainLabel, seqLenLabel;
    juce::ToggleButton syncButton, invertButton, retrigButton;
    std::unique_ptr<juce::ComboBoxParameterAttachment> typeAtt, shapeAtt, divisionAtt;
    std::array<std::unique_ptr<juce::SliderParameterAttachment>, 13> sliderAtts;
    std::unique_ptr<juce::ButtonParameterAttachment> syncAtt, invertAtt, retrigAtt;
};
