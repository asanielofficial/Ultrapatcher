#pragma once

#include "PluginProcessor.h"
#include "SourceColours.h"
#include "Theme.h"

class TrashButton : public juce::Button
{
public:
    TrashButton() : juce::Button ("Delete mapping") { setTooltip ("Delete this mapping"); }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        classic::raised (g, getLocalBounds(), down, over);

        const auto icon = juce::Drawable::parseSVGPath ("M4 6 H20 M9 6 V3.5 H15 V6 M6 6 L7 21 H17 L18 6 M10 10 V17 M14 10 V17");
        const float side = (float) juce::jmin (getWidth(), getHeight()) - 8.0f;
        const auto to = getLocalBounds().toFloat().withSizeKeepingCentre (side, side).translated (down ? 1.0f : 0.0f, down ? 1.0f : 0.0f);
        g.setColour (theme::pal().text);
        g.strokePath (icon, juce::PathStrokeType (1.8f),
                      juce::AffineTransform::scale (side / 24.0f).translated (to.getX(), to.getY()));
    }
};

struct MappingRow
{
    juce::String label;
    int slot = 0, targetIndex = 0;
    float rangeMin = 0.0f, rangeMax = 1.0f, curve = 0.0f;
};

// Edits mappings: for each one, the range the target sweeps as its source goes
// from 0 to 1. Setting the first value above the second reverses the control.
// Used from a source ("what does this knob drive?") and from a parameter
// ("what drives this parameter?"); the caller says which rows to show.
class MappingEditor : public juce::Component
{
public:
    using Provider = std::function<std::vector<MappingRow>()>;

    MappingEditor (UltrapatcherProcessor& p, Provider rowsProvider, juce::String emptyMessage, juce::String firstColumn)
        : proc (p), provider (std::move (rowsProvider)), empty (std::move (emptyMessage)), header (std::move (firstColumn))
    {
        addAndMakeVisible (close);
        close.setTooltip ("Close");
        close.onClick = [this]
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
        };
        rebuild();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::pal().face);

        const juce::Rectangle<int> bar (0, 0, getWidth(), kTitle - 2);
        theme::caption (g, bar, true);
        g.setColour (theme::pal().titleText);
        g.setFont (classic::font (true));
        g.drawText ("Mappings", bar.reduced (8, 0), juce::Justification::centredLeft);

        g.setColour (theme::muted());
        g.setFont (juce::Font (juce::FontOptions (12.0f)));

        if (rows.isEmpty())
        {
            g.drawFittedText (empty, getLocalBounds().withTrimmedTop (kTitle).reduced (16, 6), juce::Justification::centred, 3);
            return;
        }

        g.drawText (header, 12, kTitle + 4, 200, 18, juce::Justification::centredLeft);
        g.drawText ("Source at 0", 232, kTitle + 4, 150, 18, juce::Justification::centred);
        g.drawText ("Source at 1", 390, kTitle + 4, 150, 18, juce::Justification::centred);
        g.drawText ("Curve", 548, kTitle + 4, 90, 18, juce::Justification::centred);

        for (int i = 0; i < rows.size(); ++i)
        {
            g.setColour (proc.getSourceColour (rows[i]->slot));
            g.fillRect (juce::Rectangle<int> (4, kTitle + 26 + i * 30 + 3, 3, 18));
        }
    }

    void resized() override
    {
        close.setBounds (getWidth() - 23, 2, 21, kTitle - 6);
        int y = kTitle + 26;

        for (auto* r : rows)
        {
            r->label.setBounds (12, y, 214, 24);
            r->low.setBounds (232, y, 150, 24);
            r->high.setBounds (390, y, 150, 24);
            r->curve.setBounds (548, y, 90, 24);
            r->remove.setBounds (644, y, 26, 24);
            y += 30;
        }
    }

private:
    struct Row
    {
        int slot = 0, targetIndex = 0;
        juce::Label label;
        juce::Slider low, high, curve;
        TrashButton remove;
    };

    void rebuild()
    {
        rows.clear();
        const auto specs = provider();

        for (const auto& spec : specs)
        {
            auto* r = rows.add (new Row());
            r->slot = spec.slot;
            r->targetIndex = spec.targetIndex;

            r->label.setText (spec.label, juce::dontSendNotification);
            r->label.setFont (juce::Font (juce::FontOptions (13.0f)));
            r->label.setMinimumHorizontalScale (0.8f);

            for (auto* s : { &r->low, &r->high })
            {
                s->setSliderStyle (juce::Slider::LinearHorizontal);
                s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 20);
                s->setRange (0.0, 1.0, 0.001);
                s->setNumDecimalPlacesToDisplay (2);
            }

            r->curve.setSliderStyle (juce::Slider::LinearHorizontal);
            r->curve.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            r->curve.setRange (-1.0, 1.0, 0.01);
            r->curve.setDoubleClickReturnValue (true, 0.0);
            r->curve.setTooltip ("Response curve: left starts fast, right starts slowly, centre is straight");
            r->curve.setValue (spec.curve, juce::dontSendNotification);
            r->curve.onValueChange = [this, r] { proc.setTargetCurve (r->slot, r->targetIndex, (float) r->curve.getValue()); };

            r->low.setValue (spec.rangeMin, juce::dontSendNotification);
            r->high.setValue (spec.rangeMax, juce::dontSendNotification);

            auto apply = [this, r] { proc.setTargetRange (r->slot, r->targetIndex, (float) r->low.getValue(), (float) r->high.getValue()); };
            r->low.onValueChange = apply;
            r->high.onValueChange = apply;

            r->remove.onClick = [this, r]
            {
                juce::Component::SafePointer<MappingEditor> safeThis (this);
                const int slot = r->slot, target = r->targetIndex;

                juce::MessageManager::callAsync ([safeThis, this, slot, target]
                {
                    if (safeThis == nullptr)
                        return;

                    proc.removeTarget (slot, target);
                    rebuild();
                });
            };

            for (auto* c : std::initializer_list<juce::Component*> { &r->label, &r->low, &r->high, &r->curve, &r->remove })
                addAndMakeVisible (c);
        }

        setSize (680, juce::jmax (80 + kTitle, kTitle + 32 + (int) specs.size() * 30));
        resized();
        repaint();
    }

    static constexpr int kTitle = 26;

    UltrapatcherProcessor& proc;
    juce::TextButton close { "X" };
    Provider provider;
    juce::String empty, header;
    juce::OwnedArray<Row> rows;
};

// The two common editors.
inline std::unique_ptr<MappingEditor> makeSlotMappingEditor (UltrapatcherProcessor& proc, int slot)
{
    return std::make_unique<MappingEditor> (proc, [&proc, slot]
    {
        std::vector<MappingRow> rows;
        const auto targets = proc.getSlotTargets (slot);

        for (int i = 0; i < (int) targets.size(); ++i)
            rows.push_back ({ targets[(size_t) i].nodeName + ": " + targets[(size_t) i].paramName, slot, i,
                              targets[(size_t) i].rangeMin, targets[(size_t) i].rangeMax, targets[(size_t) i].curve });

        return rows;
    }, "Nothing is mapped yet. Drag this source onto a parameter in the Parameters list.", "Parameter");
}

inline std::unique_ptr<MappingEditor> makeParamMappingEditor (UltrapatcherProcessor& proc, NodeUid uid, int paramIndex)
{
    return std::make_unique<MappingEditor> (proc, [&proc, uid, paramIndex]
    {
        std::vector<MappingRow> rows;

        for (const auto& m : proc.getMappingsForParam (uid, paramIndex))
            rows.push_back ({ proc.getSourceName (m.slot), m.slot, m.targetIndex, m.rangeMin, m.rangeMax, m.curve });

        return rows;
    }, "Nothing drives this parameter yet. Drag a knob or modulator onto it, or right-click it.", "Source");
}
