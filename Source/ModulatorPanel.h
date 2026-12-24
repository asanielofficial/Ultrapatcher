#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

// The modulators: eight sources that run on their own. Each one can be an LFO
// (free or tempo-synced), a random sample and hold, or an envelope follower
// on the audio coming into this instance. Drag a modulator's coloured strip
// onto a parameter in the Parameters list to modulate it. The mapped range is
// centred on where the parameter sits when you drop; change it in Mappings.
class ModulatorPanel : public juce::Component,
                       private juce::Timer
{
public:
    explicit ModulatorPanel (UltrapatcherProcessor&);
    ~ModulatorPanel() override;

    void refresh();
    void removeRequested (int modulatorIndex);
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    // Called when the user asks to see a modulator's own parameters.
    std::function<void (int modulatorIndex)> onShowParameters;

private:
    class Cell;

    std::unique_ptr<class StripHost> strip;
    std::vector<int> shownIndices;
    void timerCallback() override;

    UltrapatcherProcessor& proc;
    juce::OwnedArray<Cell> cells;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModulatorPanel)
};
