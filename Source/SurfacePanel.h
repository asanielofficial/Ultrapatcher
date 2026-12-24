#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

// The Surface: eight knobs, colour-coded in rainbow order (after Bitwig's soft
// controls). Each knob is a DAW-automatable parameter that can drive many
// plugin parameters at once.
//  - Drag a knob's coloured strip onto a parameter in the Parameters list to
//    map it, or right-click the parameter and choose the knob.
//  - Double-click the name to rename. "Mappings" edits ranges and removes.
class SurfacePanel : public juce::Component
{
public:
    explicit SurfacePanel (UltrapatcherProcessor&);
    ~SurfacePanel() override;

    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class KnobCell;

    std::unique_ptr<class StripHost> strip;
    std::vector<int> shownSlots;

    UltrapatcherProcessor& proc;
    juce::OwnedArray<KnobCell> cells;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SurfacePanel)
};
