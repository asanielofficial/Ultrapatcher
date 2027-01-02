#pragma once

#include "CardParams.h"
#include <map>
#include <set>

#include <map>
#include <set>
#include "PluginProcessor.h"
#include "Theme.h"

// The Patcher canvas: nodes you drag around, cords you pull between ports.
//  - Drag from an output port to an input port to connect (audio or MIDI).
//  - Drop an unconnected node onto a cord to splice it in.
//  - Drag a rectangle on empty space to select several nodes. Shift or
//    Cmd-click adds or removes one. Dragging any selected node moves them all.
//  - Delete removes the selected cord or nodes. Removing a node bridges the
//    cords around it so signal keeps flowing.
//  - Ctrl+D copies the selection; holding Ctrl (or Alt) while dragging a node drags out a copy.
//  - Ctrl or Cmd+A selects everything. Escape clears the selection.
//  - Double-click a node to open its plugin window.
//  - A mixer shows its used inputs and one spare; dropping a cord on its body
//    takes the first free one.
// Scrolls the canvas and reports where it is looking.
class CanvasViewport : public juce::Viewport
{
public:
    std::function<void (juce::Point<int>)> onScrolled;

    void visibleAreaChanged (const juce::Rectangle<int>& area) override
    {
        if (onScrolled)
            onScrolled (area.getPosition());
    }
};

class PatchCanvas : public juce::Component
{
public:
    explicit PatchCanvas (UltrapatcherProcessor&);

    NodeUid getSelectedNode() const { return primary; }          // the one clicked last
    std::vector<NodeUid> getSelectedNodes() const;               // every selected node
    bool isNodeSelected (NodeUid uid) const { return selected.count (uid) > 0; }

    void selectAll();
    void clearSelection();
    void selectInRect (juce::Rectangle<float> area, bool additive);   // canvas coordinates
    void deleteSelection();                                           // Input and Output stay
    void tidyNodes();                                                 // Ctrl+T: lay nodes out left to right by signal flow
    void setCleanWires (bool);                                        // route wires in tidy right-angle lanes
    void groupSelection();                                            // Ctrl+G: the selected nodes become one module node
    void saveSelectionAsModule();
    void ungroupSelection();
    void editModulePorts();
    void duplicateSelection (bool keepMappings = true);                                        // Ctrl+D: copies go in series right after their originals

    void refresh();   // re-read the patch from the processor and repaint
    void fitToContent();   // the canvas is as big as its nodes need, and never smaller than the view

    std::function<void()> onSelectionChanged;
    std::function<void (NodeUid)> onOpenNode;
    std::function<void()> onContextMenu;   // right-click on empty canvas

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr float kNodeW = 150.0f, kNodeH = 80.0f, kParamsH = 96.0f;

private:
    struct PortHit
    {
        bool valid = false;
        NodeUid uid = 0;
        bool midi = false, output = false;
        juce::Point<float> pos;
        int port = 0;
    };

    const PatchNodeInfo* infoFor (NodeUid) const;
    juce::Rectangle<float> boundsOf (const PatchNodeInfo&) const;
    juce::Point<float> portPos (const PatchNodeInfo&, bool midi, bool output, int port = 0) const;
    int portsShown (const PatchNodeInfo&, bool output = false) const;   // audio inputs drawn on a node
    int freePort (NodeUid) const;
    float heightOf (const PatchNodeInfo&) const;
    bool hasCardParams (const PatchNodeInfo&) const;
    void syncCardParams();
    std::map<NodeUid, std::unique_ptr<CardParams>> cardParams;
    float baseWidth() const;   // the visible width: where the Output sits until it is moved
    bool hasPort (const PatchNodeInfo&, bool midi, bool output) const;
    PortHit hitPort (juce::Point<float>) const;
    NodeUid hitNode (juce::Point<float>) const;
    int hitCord (juce::Point<float>, float tolerance) const;
    juce::Path cordPath (juce::Point<float> from, juce::Point<float> to) const;
    juce::Path cordPathFor (int cordIndex) const;   // the cord as drawn: curved, or routed when wires are clean
    juce::Path routedPath (juce::Point<float> from, juce::Point<float> to, float shift) const;
    bool nodeIsConnected (NodeUid) const;
    void select (NodeUid node, int cordIndex);                 // select exactly one node or cord
    void selectionChanged();
    juce::Rectangle<float> marqueeRect() const;
    void showNodeMenu (NodeUid);
    void showCordMenu (int cordIndex);

    UltrapatcherProcessor& proc;
    juce::Array<PatchNodeInfo> infos;
    std::vector<Cord> cords;

    enum class DragMode { none, node, cord, marquee } dragMode = DragMode::none;
    NodeUid dragUid = 0;
    std::map<NodeUid, juce::Point<float>> dragStart;   // positions when a group drag began
    juce::Point<float> dragMouseStart;
    bool dragStartedUnconnected = false;
    bool dragMoved = false, dragWasSelected = false, dragAdditive = false;
    bool dragCopy = false, copyStarted = false, copyPending = false;   // Ctrl or Alt held: drag out copies
    int copyGeneration = 0;
    int seenScrollRevision = -1;
    NodeUid hoverUid = 0;
    bool cleanWires = false;
    bool fitting = false;
    std::set<NodeUid> marqueeBase;                     // selection kept while adding with a marquee
    juce::Point<float> marqueeStart, marqueeEnd;
    PortHit cordFrom;
    juce::Point<float> cordEnd;
    int insertHint = -1;     // cord a dragged node would be spliced into

    std::set<NodeUid> selected;
    NodeUid primary = 0;
    int selectedCord = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PatchCanvas)
};
