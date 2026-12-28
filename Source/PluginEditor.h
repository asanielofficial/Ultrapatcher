#pragma once

#include "PluginKinds.h"
#include "PluginProcessor.h"
#include "PatchCanvas.h"
#include "RackView.h"
#include "ParameterBrowser.h"
#include "ModulatorPanel.h"
#include "PresetBrowser.h"
#include "PanelView.h"
#include "SurfacePanel.h"
#include "Theme.h"
#include "UiOptions.h"
#include "Dialogs.h"
#include "ToolButton.h"

class HostedPluginWindow;
class SettingsWindow;

// A thin bar between two panes that can be dragged to resize them.
class Splitter : public juce::Component
{
public:
    explicit Splitter (bool isVertical) : vertical (isVertical)
    {
        setMouseCursor (vertical ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::UpDownResizeCursor);
    }

    std::function<void()> onStart, onEnd;
    std::function<void (int distance)> onDrag;

    void paint (juce::Graphics& g) override
    {
        const auto grip = getLocalBounds().withSizeKeepingCentre (vertical ? 3 : 40, vertical ? 40 : 3);
        classic::bevel (g, grip, false);
    }

    void mouseDown (const juce::MouseEvent&) override { if (onStart) onStart(); }
    void mouseUp (const juce::MouseEvent&) override   { if (onEnd) onEnd(); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        // in the parent's coordinates, because the splitter moves as it is dragged
        const auto in = e.getEventRelativeTo (getParentComponent());

        if (onDrag)
            onDrag (vertical ? in.getDistanceFromDragStartX() : in.getDistanceFromDragStartY());
    }

private:
    const bool vertical;
};

// Toolbar; on the left the plugin list or the selected node's parameters; the
// patch canvas (Patcher mode) or the rack view (Rack mode) in the middle; the
// Surface or the Modulators along the bottom.
class UltrapatcherEditor : public juce::Component,
                           public OverlayHost,
                           public juce::DragAndDropContainer,
                           public juce::FileDragAndDropTarget,
                           private juce::Timer,
                           private juce::ChangeListener,
                           private juce::ListBoxModel
{
public:
    explicit UltrapatcherEditor (UltrapatcherProcessor&);
    ~UltrapatcherEditor() override;

    // Opens a file chooser and loads the chosen .vst3. Also reachable from
    // the right-click menu.
    void chooseAndLoadPluginFile();

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void lookAndFeelChanged() override;

    // FileDragAndDropTarget
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    // ListBoxModel
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void selectedRowsChanged (int lastRowSelected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void backgroundClicked (const juce::MouseEvent&) override;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refresh();
    void applyFilter();
    void showFilterMenu();
    void updateStatus();
    void updateButtons();
    juce::String getSelectedIdentifier() const;
    void addSelectedPlugin();
    void removeSelection();
    void toggleBypassOnSelection();
    void requestMode (RackMode);
    std::vector<NodeUid> selectedPlugins() const;
    void showContextMenu();
    void showNewNodeMenu();
    juce::PopupMenu modulesMenu();
    void addModule (int type);

    // presets
    void timerCallback() override { updatePresetLabel(); if (proc.isCpuShown()) canvas.repaint(); }
    void updatePresetLabel();
    void showPresetBrowser();
    void showPresetMenu();
    void handlePresetAction (const juce::String& action, const juce::File& file);
    void withUnsavedCheck (std::function<void()> proceed);
    void savePresetNow (std::function<void()> then);
    void showSaveAsDialog (std::function<void()> then);
    void writePreset (const juce::File& file, std::function<void()> then);
    void loadPresetFile (const juce::File& file);
    void openPresetFileDialog();
    void stepPreset (int direction);
    void showRenameDialog (const juce::File& file);
    void confirmDelete (const juce::File& file);
    void startNewPreset();
    void selectionChanged();
    void updateBrowserNode (bool switchTab);
    void showLeftTab (bool parameters);
    void showBottomTab (bool modulators);
    void showPanelView (bool show);
    void updateVisibility();
    void openSettings();
    void openLibrary (const juce::String& search = {});
    void exportBundleDialog();
    void importBundleDialog();
    void importBundleFile (const juce::File&);
    void showMissingPlugins();
    int shownMissingRevision = 0;
    void openUpdates();
    void applyOptions();
    void applyPresetTheme();
    void storePresetTheme();
    int shownThemeRevision = -1;
    void showViewMenu();
    void changeOptions (std::function<void (UiOptions&)>);
    void openNodeWindow (NodeUid);

    // First, so it outlives every child component.
    juce::SharedResourcePointer<theme::Shared> sharedTheme;

    UltrapatcherProcessor& proc;

    // Toolbar
    ToolButton patcherButton  { "Patcher", "patcher", "Patcher: wire plugins with cords" };
    ToolButton rackButton     { "Rack", "rack", "Rack: chains of devices that mix together" };
    ToolButton panelButton    { "Panel", "panel", "Panel: your own front panel" };
    ToolButton scanButton     { "Scan", "search", "Scan for plugins" };
    ToolButton addButton      { "Add", "plus", "Add the selected plugin" };
    ToolButton removeButton   { "Remove", "trash", "Remove the selected node" };
    ToolButton openButton     { "Open", "open", "Open the selected plugin's window" };
    ToolButton bypassButton   { "Bypass", "power", "Bypass the selected node" };
    ToolButton pinButton      { "Pin", "pin", "Pin the selected plugin's parameters" };
    ToolButton nodeButton     { "New node", "node", "Add a mixer, keyboard or container" };
    ToolButton undoButton     { "Undo", "undo", "Undo (Ctrl+Z)" };
    ToolButton redoButton     { "Redo", "redo", "Redo (Ctrl+Shift+Z or Ctrl+Y)" };
    ToolButton historyButton  { "History", "history", "History: jump back to an earlier step" };
    ToolButton presetPrev     { "<", "left", "Previous preset" };
    juce::TextButton presetNameButton { "Untitled" };
    ToolButton presetNext     { ">", "right", "Next preset" };
    ToolButton presetSave     { "Save", "save", "Save the preset" };
    ToolButton presetMenuButton { "...", "dots", "Preset menu" };
    ToolButton pluginsTab     { "Plugins", "plugin" };
    ToolButton paramsTab      { "Parameters", "faders" };
    ToolButton surfaceTab     { "Macros", "knob" };
    ToolButton modsTab        { "Modulators", "sine" };
    ToolButton libraryButton  { "Library", "book", "Plugin library: installed plugins and open-source plugins" };
    ToolButton settingsButton { "Settings", "gear", "Settings" };
    ToolButton updateButton   { "Updates", "update", "Updates: check for a newer Ultrapatcher and install it" };
    ToolButton viewButton     { "View", "eye", "View options" };

    juce::TooltipWindow tooltipWindow { this, 700 };
    void updateButtonStyles (int style);
    int saveButtonWidth = 72;
    void showHistoryMenu();
    bool keyPressed (const juce::KeyPress&) override;

    Splitter leftSplitter { true }, bottomSplitter { false };
    UiOptions options;
    int dragStartSize = 0;

    // Plugin list
    juce::TextEditor searchBox;
    juce::TextButton filterButton { "Filter" };
    kinds::Filter pluginFilter;
    juce::ListBox    listBox { "plugins", this };
    juce::Label      statusLabel;
    bool errorStrip = false;

    PatchCanvas  canvas;
    CanvasViewport canvasView;
    RackView     rackView;
    SurfacePanel surface;
    ParameterBrowser paramBrowser;
    ModulatorPanel   modPanel;
    PanelView        panelView;

    juce::Array<juce::PluginDescription> allTypes, shownTypes;
    std::map<NodeUid, std::unique_ptr<HostedPluginWindow>> pluginWindows;
    std::unique_ptr<SettingsWindow> settingsWindow;
    std::unique_ptr<juce::DocumentWindow> libraryWindow;
    std::unique_ptr<juce::DocumentWindow> updateWindow;
    std::unique_ptr<juce::FileChooser> fileChooser;
    int lastPatchGeneration = -1;
    NodeUid lastSelectedNode = 0;
    bool showingParameters = false, showingModulators = false, showingPanel = false;
    bool interfaceMode = false;          // the front panel alone, with no toolbar or lists
    juce::TextButton interfaceExit { "Exit" };

public:
    void setInterfaceMode (bool on);
    bool isInterfaceMode() const { return interfaceMode; }

private:
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UltrapatcherEditor)
};

// What the host sees: holds the editor and scales it to the chosen zoom.
class UltrapatcherShell : public juce::AudioProcessorEditor,
                          private juce::ChangeListener
{
public:
    explicit UltrapatcherShell (UltrapatcherProcessor&);
    ~UltrapatcherShell() override;

    UltrapatcherEditor& getEditor() { return *editor; }
    void resized() override;
    void parentHierarchyChanged() override;   // the standalone window gets a maximize button

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void applyZoom (int percent);

    juce::SharedResourcePointer<theme::Shared> sharedTheme;
    juce::SharedResourcePointer<icons::Cache> iconCache;
    UltrapatcherProcessor& proc;
    std::unique_ptr<UltrapatcherEditor> editor;
    float zoom = 1.0f;
    int baseWidth = 1240, baseHeight = 700;   // the size before zoom
    bool ready = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UltrapatcherShell)
};
