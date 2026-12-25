#pragma once

#include "ModulatorProcessor.h"
#include "Theme.h"

// Draws the Custom shape as sixteen points you drag up and down (click and sweep across to paint a curve).
class CurveEditor : public juce::Component, private juce::Timer
{
public:
    CurveEditor (ModulatorProcessor& m, juce::Colour c) : mod (m), colour (c)
    {
        setSize (340, 150);
        startTimerHz (30);
    }

    bool sequencing() const { return mod.type->getIndex() == ModulatorProcessor::sequencer; }

    void paint (juce::Graphics& g) override
    {
        if (sequencing())
        {
            auto sr = area();
            g.fillAll (theme::pal().face);
            theme::field (g, sr.toNearestInt().expanded (2));
            const int n = juce::jlimit (2, ModulatorProcessor::kSeqSteps, mod.seqLength->get());
            const float w = sr.getWidth() / (float) n;
            const int playing = juce::jlimit (0, n - 1, (int) (mod.phaseOut.load() * (float) n));

            for (int i = 0; i < n; ++i)
            {
                const float v = mod.seq[(size_t) i].load();
                const auto bar = juce::Rectangle<float> (sr.getX() + w * (float) i + 1.0f, sr.getBottom() - v * sr.getHeight(), w - 2.0f, v * sr.getHeight());
                g.setColour (colour.withAlpha (i == playing ? 1.0f : 0.65f));
                g.fillRect (bar);
            }

            return;
        }

        auto r = area();
        g.fillAll (theme::pal().face);
        theme::field (g, r.toNearestInt().expanded (2));
        g.setColour (theme::muted().withAlpha (0.3f));

        for (int i = 1; i < 4; ++i)
            g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());

        juce::Path p;
        const int n = ModulatorProcessor::kCurvePoints;

        for (int i = 0; i <= n; ++i)
        {
            const float v = mod.curve[(size_t) (i % n)].load();
            const auto pt = point (i, v, r);
            if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
        }

        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.8f));

        for (int i = 0; i < n; ++i)
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (point (i, mod.curve[(size_t) i].load(), r)));

        g.setColour (theme::pal().text.withAlpha (0.6f));
        g.drawVerticalLine ((int) (r.getX() + mod.phaseOut.load() * r.getWidth()), r.getY(), r.getBottom());
    }

    void mouseDown (const juce::MouseEvent& e) override { set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { set (e); }

    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        if (sequencing())
        {
            for (int i = 0; i < ModulatorProcessor::kSeqSteps; ++i)
                mod.seq[(size_t) i].store (ModulatorProcessor::defaultStep (i));

            repaint();
            return;
        }

        for (int i = 0; i < ModulatorProcessor::kCurvePoints; ++i)
            mod.curve[(size_t) i].store (ModulatorProcessor::defaultCurve (i));

        repaint();
    }

private:
    juce::Rectangle<float> area() const { return getLocalBounds().toFloat().reduced (10.0f); }

    static juce::Point<float> point (int i, float v, juce::Rectangle<float> r)
    {
        return { r.getX() + r.getWidth() * (float) i / (float) ModulatorProcessor::kCurvePoints, r.getBottom() - v * r.getHeight() };
    }

    void set (const juce::MouseEvent& e)
    {
        const auto r = area();

        if (sequencing())
        {
            const int n = juce::jlimit (2, ModulatorProcessor::kSeqSteps, mod.seqLength->get());
            const int i = juce::jlimit (0, n - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * (float) n));
            mod.seq[(size_t) i].store (juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight()));
            repaint();
            return;
        }

        const int i = juce::jlimit (0, ModulatorProcessor::kCurvePoints - 1,
                                    juce::roundToInt ((e.position.x - r.getX()) / r.getWidth() * (float) ModulatorProcessor::kCurvePoints));
        mod.curve[(size_t) i].store (juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight()));
        repaint();
    }

    void timerCallback() override { repaint(); }

    ModulatorProcessor& mod;
    juce::Colour colour;
};

// A small helper both the Modulators panel and the panel's card use.
inline void showModulatorColourPicker (UltrapatcherProcessor& proc, int index, juce::Component& anchor)
{
    struct Picker : juce::ColourSelector, juce::ChangeListener
    {
        Picker (UltrapatcherProcessor& p, int i, juce::Colour c) : juce::ColourSelector (juce::ColourSelector::showColourspace | juce::ColourSelector::showSliders), proc (p), idx (i)
        {
            setCurrentColour (c, juce::dontSendNotification);
            addChangeListener (this);
            setSize (260, 260);
        }
        ~Picker() override { removeChangeListener (this); }
        void changeListenerCallback (juce::ChangeBroadcaster*) override { proc.setModulatorColour (idx, getCurrentColour().withAlpha (1.0f).getARGB()); }
        UltrapatcherProcessor& proc;
        int idx;
    };

    juce::CallOutBox::launchAsynchronously (std::make_unique<Picker> (proc, index, proc.getSourceColour (UltrapatcherProcessor::modSlot (index))),
                                            anchor.getScreenBounds(), nullptr);
}

inline void renameModulator (UltrapatcherProcessor& proc, int index)
{
    auto* w = new juce::AlertWindow ("Rename modulator", "Leave empty to use the default name.", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", proc.getModulator (index) != nullptr ? proc.getModulator (index)->customName : juce::String());
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, &proc, index] (int r)
    {
        if (r == 1)
            proc.setModulatorName (index, w->getTextEditorContents ("name"));

        delete w;
    }), false);
}

// The modulator menu items the card and the panel share. Returns true when it handled the result.
inline void addModulatorMenuItems (juce::PopupMenu& m, int base)
{
    m.addItem (base + 0, "Rename...");
    m.addItem (base + 1, "Colour...");
    m.addItem (base + 2, "Edit curve or steps...");
    m.addSeparator();
    m.addItem (base + 3, "Duplicate into the next free modulator");
    m.addItem (base + 4, "Move up (swap with the previous)");
    m.addItem (base + 5, "Move down (swap with the next)");
}

inline bool handleModulatorMenu (UltrapatcherProcessor& proc, int index, int result, int base, juce::Component& anchor)
{
    switch (result - base)
    {
        case 0: renameModulator (proc, index); return true;
        case 1: showModulatorColourPicker (proc, index, anchor); return true;
        case 2:
            if (auto* mod = proc.getModulator (index))
                juce::CallOutBox::launchAsynchronously (std::make_unique<CurveEditor> (*mod, proc.getSourceColour (UltrapatcherProcessor::modSlot (index))),
                                                        anchor.getScreenBounds(), nullptr);
            return true;
        case 3: proc.duplicateModulator (index); return true;
        case 4:
        case 5:
        {
            // the neighbour on the strip, skipping any that were removed
            const auto shown = proc.getShownModulators();
            const auto at = std::find (shown.begin(), shown.end(), index);

            if (at == shown.end())
                return true;

            if (result - base == 4 && at != shown.begin())
                proc.swapModulators (index, *(at - 1));
            else if (result - base == 5 && at + 1 != shown.end())
                proc.swapModulators (index, *(at + 1));

            return true;
        }
        default: break;
    }

    return false;
}
