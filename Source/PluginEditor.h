#pragma once

#include "PluginProcessor.h"
#include "PatchCanvas.h"
#include "RackView.h"
#include "ParameterBrowser.h"
#include "ModulatorPanel.h"
#include "PresetBrowser.h"
#include "PanelView.h"
#include "SurfacePanel.h"
#include "Theme.h"

class HostedPluginWindow;
class SettingsWindow;

// Toolbar; on the left the plugin list or the selected node's parameters; the
// patch canvas (Patcher mode) or the rack view (Rack mode) in the middle; the
// Surface or the Modulators along the bottom.
class UltrapatcherEditor : public juce::AudioProcessorEditor,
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

    // presets
    void timerCallback() override { updatePresetLabel(); }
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
    void openNodeWindow (NodeUid);

    // First, so it outlives every child component.
    juce::SharedResourcePointer<theme::Shared> sharedTheme;

    UltrapatcherProcessor& proc;

    // Toolbar
    juce::TextButton patcherButton  { "Patcher" };
    juce::TextButton rackButton     { "Rack" };
    juce::TextButton panelButton    { "Panel" };
    juce::TextButton scanButton     { "Scan" };
    juce::TextButton addButton      { "Add" };
    juce::TextButton removeButton   { "Remove" };
    juce::TextButton openButton     { "Open" };
    juce::TextButton bypassButton   { "Bypass" };
    juce::TextButton pinButton      { "Pin" };
    juce::TextButton nodeButton     { "New node" };
    juce::TextButton presetPrev     { "<" };
    juce::TextButton presetNameButton { "Untitled" };
    juce::TextButton presetNext     { ">" };
    juce::TextButton presetSave     { "Save" };
    juce::TextButton presetMenuButton { "..." };
    juce::TextButton pluginsTab     { "Plugins" };
    juce::TextButton paramsTab      { "Parameters" };
    juce::TextButton surfaceTab     { "Surface" };
    juce::TextButton modsTab        { "Modulators" };
    juce::TextButton settingsButton { "Settings" };

    // Plugin list
    juce::TextEditor searchBox;
    juce::ListBox    listBox { "plugins", this };
    juce::Label      statusLabel;

    PatchCanvas  canvas;
    RackView     rackView;
    SurfacePanel surface;
    ParameterBrowser paramBrowser;
    ModulatorPanel   modPanel;
    PanelView        panelView;

    juce::Array<juce::PluginDescription> allTypes, shownTypes;
    std::map<NodeUid, std::unique_ptr<HostedPluginWindow>> pluginWindows;
    std::unique_ptr<SettingsWindow> settingsWindow;
    std::unique_ptr<juce::FileChooser> fileChooser;
    int lastPatchGeneration = -1;
    NodeUid lastSelectedNode = 0;
    bool showingParameters = false, showingModulators = false, showingPanel = false;
    bool dragHover = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UltrapatcherEditor)
};
