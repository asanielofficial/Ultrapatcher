#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

// Every parameter of one node, in a list you can search, after Bitwig's device
// parameter view. A picker at the top chooses which node (or modulator) to show. Each row has the parameter's knob, its name and value, and a
// coloured ring for every source (knob or modulator) that drives it.
//  - Drag a knob or modulator onto a row to map it.
//  - Drag a row onto the front panel (while designing it) to make a knob for it.
//  - Right-click a row to map it from a menu, edit ranges, or clear it.
//  - Search matches every word you type against the parameter name.
class ParameterBrowser : public juce::Component,
                         private juce::ListBoxModel,
                         private juce::Timer
{
public:
    explicit ParameterBrowser (UltrapatcherProcessor&);
    ~ParameterBrowser() override;

    void setNode (NodeUid uid);      // 0 clears the list
    NodeUid getNode() const { return node; }
    void refresh();                  // call when the patch or mappings change

    int getNumShown() const { return (int) shown.size(); }
    int getNumTotal() const { return (int) all.size(); }
    void setSearchText (const juce::String&);
    void setEmbedded (bool);         // inside a node window: no node picker, the node is fixed

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void lookAndFeelChanged() override;
    void resized() override;
    void visibilityChanged() override;

    class Row;

private:
    struct Entry { int index = 0; juce::String name; };

    void rebuild();
    void populateNodes();

    // ListBoxModel
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow (int row, bool isSelected, juce::Component* existing) override;

    void timerCallback() override;

    UltrapatcherProcessor& proc;
    bool embedded = false;
    NodeUid node = 0;
    int builtForGeneration = -1, builtForCount = -1;

    juce::Label title;
    juce::ComboBox nodeBox;
    juce::String nodeSignature;
    juce::TextEditor searchBox;
    juce::ListBox listBox { "parameters", this };
    std::vector<Entry> all, shown;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterBrowser)
};
