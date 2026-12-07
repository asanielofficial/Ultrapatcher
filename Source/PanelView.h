#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

class WidgetView;
class PanelContent;
class PanelInspector;

// The front panel. In play mode its controls are live: knobs, sliders, buttons
// and XY pads drive the sources they are bound to, so you can play the
// instance without ever seeing the patch. In edit mode it becomes a designer:
//  - add controls from the palette, or drop a parameter from the Parameters
//    list to make a knob already bound to it;
//  - drag to move, drag the corner to resize, drag a rectangle to select
//    several; the inspector sets caption, source, colour and exact geometry.
class PanelView : public juce::Component
{
public:
    explicit PanelView (UltrapatcherProcessor&);
    ~PanelView() override;

    void refresh();                       // reconcile with the model
    bool isEditing() const { return editing; }
    void setEditing (bool);
    std::function<void()> onEditingChanged;

    PanelContent& getContent() { return *content; }

    void paint (juce::Graphics&) override;
    void lookAndFeelChanged() override;
    void resized() override;

private:
    void addWidgetOfType (WidgetType);
    void layoutContent();

    UltrapatcherProcessor& proc;
    bool editing = false;
    juce::Rectangle<int> contentArea;

    juce::TextButton editButton { "Edit" };
    juce::TextButton snapButton { "Snap" };
    juce::OwnedArray<juce::TextButton> paletteButtons;
    juce::Label hint;
    std::unique_ptr<PanelContent> content;
    std::unique_ptr<PanelInspector> inspector;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelView)
};
