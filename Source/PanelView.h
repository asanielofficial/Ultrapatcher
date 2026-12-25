#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include "UiOptions.h"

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
class LayersBar;
class PageBar;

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
    void releasePluginGuis (unsigned int uid);   // 0: all. Gives hosted editors back before a window or a node needs them
    void applyOptions();                  // snap and grid, after Settings changes them

    void paint (juce::Graphics&) override;
    void lookAndFeelChanged() override;
    void resized() override;

private:
    void layoutContent();
    void layoutInspector();
    void showGridMenu();
    void updateUndoButtons();
    void zoomBy (float factor, juce::Point<float> screenAnchor);
    void zoomTo (float newZoom);
    void clampPan();

    float zoom = 1.0f;                 // 1 fits the whole panel in the window
    juce::Point<float> pan;            // in panel-window pixels
    juce::Component stage;             // clips the zoomed panel to its own area

    UltrapatcherProcessor& proc;
    bool editing = false;
    juce::Rectangle<int> contentArea;

    juce::TextButton editButton { "Edit" }, addButton { "Add control" }, undoButton { "Undo" }, redoButton { "Redo" },
                     arrangeButton { "Arrange" }, snapButton { "Snap" }, gridButton { "Grid" },
                     zoomButton { "Fit" };
    juce::Label hint;
    std::unique_ptr<PanelContent> content;
    std::unique_ptr<PanelInspector> inspector;
    std::unique_ptr<LayersBar> layers;
    std::unique_ptr<PageBar> pageBar;
    int shownPage = -1;
    bool pageBarWasWanted = false;
    juce::Viewport inspectorView;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PanelView)
};

// A macro on the Surface is drawn and played by the same control a panel would use.
std::unique_ptr<juce::Component> makeMacroControl (UltrapatcherProcessor&, const PanelWidget&);
void updateMacroControl (juce::Component&, const PanelWidget&);
