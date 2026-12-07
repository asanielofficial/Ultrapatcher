#pragma once

#include "PluginProcessor.h"
#include "SourceColours.h"
#include "Theme.h"

struct MappingRow
{
    juce::String label;
    int slot = 0, targetIndex = 0;
    float rangeMin = 0.0f, rangeMax = 1.0f;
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
        rebuild();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::pal().face);
        g.setColour (theme::muted());
        g.setFont (juce::Font (juce::FontOptions (12.0f)));

        if (rows.isEmpty())
        {
            g.drawFittedText (empty, getLocalBounds().reduced (16), juce::Justification::centred, 3);
            return;
        }

        g.drawText (header, 12, 6, 200, 18, juce::Justification::centredLeft);
        g.drawText ("Source at 0", 232, 6, 150, 18, juce::Justification::centred);
        g.drawText ("Source at 1", 390, 6, 150, 18, juce::Justification::centred);

        for (int i = 0; i < rows.size(); ++i)
        {
            g.setColour (sourceColour (rows[i]->slot));
            g.fillRect (juce::Rectangle<int> (4, 28 + i * 30 + 3, 3, 18));
        }
    }

    void resized() override
    {
        int y = 28;

        for (auto* r : rows)
        {
            r->label.setBounds (12, y, 214, 24);
            r->low.setBounds (232, y, 150, 24);
            r->high.setBounds (390, y, 150, 24);
            r->remove.setBounds (548, y, 26, 24);
            y += 30;
        }
    }

private:
    struct Row
    {
        int slot = 0, targetIndex = 0;
        juce::Label label;
        juce::Slider low, high;
        juce::TextButton remove { "x" };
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

            for (auto* c : std::initializer_list<juce::Component*> { &r->label, &r->low, &r->high, &r->remove })
                addAndMakeVisible (c);
        }

        setSize (586, juce::jmax (80, 34 + (int) specs.size() * 30));
        resized();
        repaint();
    }

    UltrapatcherProcessor& proc;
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
                              targets[(size_t) i].rangeMin, targets[(size_t) i].rangeMax });

        return rows;
    }, "Nothing is mapped yet. Drag this source onto a parameter in the Parameters list.", "Parameter");
}

inline std::unique_ptr<MappingEditor> makeParamMappingEditor (UltrapatcherProcessor& proc, NodeUid uid, int paramIndex)
{
    return std::make_unique<MappingEditor> (proc, [&proc, uid, paramIndex]
    {
        std::vector<MappingRow> rows;

        for (const auto& m : proc.getMappingsForParam (uid, paramIndex))
            rows.push_back ({ proc.getSourceName (m.slot), m.slot, m.targetIndex, m.rangeMin, m.rangeMax });

        return rows;
    }, "Nothing drives this parameter yet. Drag a knob or modulator onto it, or right-click it.", "Source");
}
