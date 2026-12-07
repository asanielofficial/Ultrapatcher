#include "PluginEditor.h"
#include "PluginSearch.h"
#include "PoolParameter.h"

static juce::Font makeFont (float height, int styleFlags = juce::Font::plain)
{
    return juce::Font (juce::FontOptions (height, styleFlags));
}

//==============================================================================
// Floating window that owns a hosted plugin's editor component.
class HostedPluginWindow : public juce::DocumentWindow
{
public:
    HostedPluginWindow (juce::AudioProcessorEditor* editor, const juce::String& name,
                        bool alwaysOnTop, std::function<void()> onClose)
        : juce::DocumentWindow (name, theme::pal().face, juce::DocumentWindow::closeButton),
          onCloseFn (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), false);
        centreWithSize (getWidth(), getHeight());
        setAlwaysOnTop (alwaysOnTop);
        setVisible (true);
    }

    void closeButtonPressed() override
    {
        if (onCloseFn)
            onCloseFn();
    }

private:
    std::function<void()> onCloseFn;
};

//==============================================================================
// Settings: custom scan folders, Scan Now, and the pin-window option.
class SettingsComponent : public juce::Component,
                          private juce::ListBoxModel,
                          private juce::ChangeListener
{
public:
    explicit SettingsComponent (UltrapatcherProcessor& p) : proc (p)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &foldersTitle, &folderList, &addButton,
                                                                  &removeButton, &scanNowButton, &hint,
                                                                  &windowTitle, &pinToggle, &presetTitle, &presetPath,
                                                                  &presetChange, &presetDefault })
            addAndMakeVisible (c);

        foldersTitle.setText ("Custom scan folders", juce::dontSendNotification);
        foldersTitle.setFont (makeFont (15.0f, juce::Font::bold));
        windowTitle.setText ("Plugin window", juce::dontSendNotification);
        windowTitle.setFont (makeFont (15.0f, juce::Font::bold));
        presetTitle.setText ("Preset folder", juce::dontSendNotification);
        presetTitle.setFont (makeFont (15.0f, juce::Font::bold));
        presetPath.setFont (makeFont (12.5f));
        presetPath.setMinimumHorizontalScale (1.0f);

        presetChange.onClick = [this] { choosePresetFolder(); };
        presetDefault.onClick = [this]
        {
            proc.setPresetFolder (proc.getPresetFolder().getParentDirectory().getChildFile ("presets"));
        };

        hint.setText ("Scan in the main window covers the default plugin folders and these folders. "
                      "Scan Now covers only these folders.", juce::dontSendNotification);
        hint.setFont (makeFont (12.5f));
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setMinimumHorizontalScale (1.0f);

        folderList.setModel (this);
        folderList.setRowHeight (24);
        folderList.setOutlineThickness (1);

        addButton.onClick = [this] { chooseFolder(); };

        removeButton.onClick = [this]
        {
            const int row = folderList.getSelectedRow();

            if (row >= 0)
                proc.removeScanFolder (row);
        };

        scanNowButton.onClick = [this] { proc.startScan (true); };
        pinToggle.onClick = [this] { proc.setWindowAlwaysOnTop (pinToggle.getToggleState()); };

        proc.addChangeListener (this);
        refresh();
        setSize (500, 450);
    }

    ~SettingsComponent() override { proc.removeChangeListener (this); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::pal().face);
        theme::frame (g, folderList);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14);

        foldersTitle.setBounds (area.removeFromTop (22));
        area.removeFromTop (4);

        auto bottom = area.removeFromBottom (134 + 10 + 22 + 4 + 28);
        folderList.setBounds (area.withTrimmedBottom (8));

        auto row = bottom.removeFromTop (28);
        addButton.setBounds (row.removeFromLeft (110));
        row.removeFromLeft (8);
        removeButton.setBounds (row.removeFromLeft (90));
        row.removeFromLeft (8);
        scanNowButton.setBounds (row.removeFromLeft (100));

        bottom.removeFromTop (8);
        hint.setBounds (bottom.removeFromTop (36));
        bottom.removeFromTop (10);
        windowTitle.setBounds (bottom.removeFromTop (22));
        bottom.removeFromTop (4);
        pinToggle.setBounds (bottom.removeFromTop (26));

        bottom.removeFromTop (10);
        presetTitle.setBounds (bottom.removeFromTop (22));
        bottom.removeFromTop (4);
        auto presetRow = bottom.removeFromTop (28);
        presetDefault.setBounds (presetRow.removeFromRight (70));
        presetRow.removeFromRight (4);
        presetChange.setBounds (presetRow.removeFromRight (84));
        presetRow.removeFromRight (6);
        presetPath.setBounds (presetRow);
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void refresh()
    {
        folders = proc.getScanFolders();
        folderList.updateContent();
        folderList.repaint();
        removeButton.setEnabled (folderList.getSelectedRow() >= 0);
        scanNowButton.setEnabled (! proc.isScanning() && folders.size() > 0);
        pinToggle.setToggleState (proc.isWindowAlwaysOnTop(), juce::dontSendNotification);
        presetPath.setText (proc.getPresetFolder().getFullPathName(), juce::dontSendNotification);
    }

    void chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a folder to scan for plugins", juce::File());

        juce::Component::SafePointer<SettingsComponent> safeThis (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safeThis] (const juce::FileChooser& fc)
                              {
                                  const auto result = fc.getResult();

                                  if (safeThis != nullptr && result.isDirectory())
                                      safeThis->proc.addScanFolder (result);
                              });
    }

    void choosePresetFolder()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose the preset folder", proc.getPresetFolder());

        juce::Component::SafePointer<SettingsComponent> safeThis (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safeThis] (const juce::FileChooser& fc)
                              {
                                  const auto result = fc.getResult();

                                  if (safeThis != nullptr && result.isDirectory())
                                      safeThis->proc.setPresetFolder (result);
                              });
    }

    // ListBoxModel
    int getNumRows() override { return folders.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (selected)
            g.fillAll (theme::pal().selection);

        if (juce::isPositiveAndBelow (row, folders.size()))
        {
            g.setColour (selected ? theme::pal().selectionText : theme::pal().text);
            g.setFont (makeFont (14.0f));
            g.drawText (folders[row], 8, 0, width - 16, height, juce::Justification::centredLeft, true);
        }
    }

    void selectedRowsChanged (int) override { removeButton.setEnabled (folderList.getSelectedRow() >= 0); }

    UltrapatcherProcessor& proc;
    juce::StringArray folders;

    juce::Label foldersTitle, hint, windowTitle, presetTitle, presetPath;
    juce::TextButton presetChange { "Change..." }, presetDefault { "Default" };
    juce::ListBox folderList { "folders", nullptr };
    juce::TextButton addButton { "Add Folder..." };
    juce::TextButton removeButton { "Remove" };
    juce::TextButton scanNowButton { "Scan Now" };
    juce::ToggleButton pinToggle { "Keep plugin window on top (pinned)" };
    std::unique_ptr<juce::FileChooser> chooser;
};

// The Themes page: Classic Look's picker, applied with the button below it.
class ThemesPage : public juce::Component
{
public:
    explicit ThemesPage (UltrapatcherProcessor& p)
        : proc (p), edited (sharedTheme->get()), picker (edited, { "Reverb", "Delay", "Compressor" })
    {
        addAndMakeVisible (picker);
        addAndMakeVisible (applyButton);
        applyButton.onClick = [this] { sharedTheme->set (edited, proc.getThemeFile()); };
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

    void resized() override
    {
        auto area = getLocalBounds();
        picker.setBounds (area.removeFromTop (picker.getPreferredHeight()));
        applyButton.setBounds (area.removeFromTop (28).reduced (12, 0).removeFromRight (90));
    }

private:
    juce::SharedResourcePointer<theme::Shared> sharedTheme;
    UltrapatcherProcessor& proc;
    classic::ThemeChoice edited;
    classic::ThemeTab picker;
    juce::TextButton applyButton { "Apply" };
};

class SettingsWindow : public juce::DocumentWindow
{
public:
    SettingsWindow (UltrapatcherProcessor& p, std::function<void()> onClose)
        : juce::DocumentWindow ("Ultrapatcher Settings", theme::pal().face, juce::DocumentWindow::closeButton, false),
          onCloseFn (std::move (onClose))
    {
        // Our own caption bar, so the window matches the theme.
        setUsingNativeTitleBar (false);
        setTitleBarHeight (22);

        auto* tabs = new juce::TabbedComponent (juce::TabbedButtonBar::TabsAtTop);
        tabs->setTabBarDepth (26);
        tabs->addTab ("General", theme::pal().face, new SettingsComponent (p), true);
        tabs->addTab ("Themes", theme::pal().face, new ThemesPage (p), true);
        tabs->setSize (500, 476);

        // Sized before it goes on screen: added at zero size, a window with its
        // own caption bar can stay collapsed on some window managers.
        setContentOwned (tabs, true);
        centreWithSize (getWidth(), getHeight());
        addToDesktop();
        setVisible (true);
    }

    void lookAndFeelChanged() override
    {
        juce::DocumentWindow::lookAndFeelChanged();
        setBackgroundColour (theme::pal().face);
    }

    void closeButtonPressed() override
    {
        if (onCloseFn)
            onCloseFn();
    }

private:
    std::function<void()> onCloseFn;
};

//==============================================================================
static bool isVst3Path (const juce::String& path)
{
    return path.trimCharactersAtEnd ("/\\").endsWithIgnoreCase (".vst3");
}

UltrapatcherEditor::UltrapatcherEditor (UltrapatcherProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p), canvas (p), rackView (p), surface (p), paramBrowser (p), modPanel (p), panelView (p)
{
    sharedTheme->load (proc.getThemeFile());

    for (auto* c : std::initializer_list<juce::Component*> { &patcherButton, &rackButton, &panelButton, &panelView, &scanButton, &addButton,
                                                              &removeButton, &openButton, &bypassButton, &pinButton,
                                                              &nodeButton, &presetPrev, &presetNameButton, &presetNext,
                                                              &presetSave, &presetMenuButton, &settingsButton, &searchBox, &listBox, &statusLabel,
                                                              &canvas, &rackView, &surface, &modPanel, &paramBrowser,
                                                              &pluginsTab, &paramsTab, &surfaceTab, &modsTab })
        addAndMakeVisible (c);

    pluginsTab.onClick = [this] { showLeftTab (false); };
    paramsTab.onClick  = [this] { showLeftTab (true); };
    surfaceTab.onClick = [this] { showBottomTab (false); };
    modsTab.onClick    = [this] { showBottomTab (true); };

    modPanel.onShowParameters = [this] (int modulator)
    {
        paramBrowser.setNode (kModUidBase + (NodeUid) modulator);
        showLeftTab (true);
    };

    patcherButton.onClick = [this] { showPanelView (false); requestMode (RackMode::patcher); };
    rackButton.onClick    = [this] { showPanelView (false); requestMode (RackMode::rack); };
    panelButton.onClick   = [this] { showPanelView (true); };
    panelView.onEditingChanged = [this] { updateVisibility(); resized(); };

    // Toolbar
    bypassButton.setClickingTogglesState (false);
    pinButton.setClickingTogglesState (true);

    scanButton.onClick     = [this] { proc.startScan(); };
    addButton.onClick      = [this] { addSelectedPlugin(); };
    removeButton.onClick   = [this] { removeSelection(); };
    openButton.onClick     = [this] { for (auto uid : selectedPlugins()) openNodeWindow (uid); };
    pinButton.onClick      = [this] { proc.setWindowAlwaysOnTop (pinButton.getToggleState()); };
    settingsButton.onClick = [this] { openSettings(); };
    nodeButton.onClick     = [this] { showNewNodeMenu(); };

    presetPrev.onClick       = [this] { stepPreset (-1); };
    presetNext.onClick       = [this] { stepPreset (1); };
    presetNameButton.onClick = [this] { showPresetBrowser(); };
    presetSave.onClick       = [this] { savePresetNow ({}); };
    presetMenuButton.onClick = [this] { showPresetMenu(); };
    bypassButton.onClick = [this] { toggleBypassOnSelection(); };

    // Search and list
    searchBox.setFont (makeFont (15.0f));
    searchBox.onTextChange = [this] { applyFilter(); };
    searchBox.onEscapeKey  = [this] { searchBox.clear(); };

    listBox.setRowHeight (36);
    listBox.setOutlineThickness (1);

    statusLabel.setJustificationType (juce::Justification::centredLeft);
    statusLabel.setMinimumHorizontalScale (1.0f);

    canvas.onSelectionChanged = [this] { selectionChanged(); };
    canvas.onOpenNode         = [this] (NodeUid uid) { openNodeWindow (uid); };
    canvas.onContextMenu      = [this] { showContextMenu(); };

    rackView.onSelectionChanged = [this] { selectionChanged(); };
    rackView.onOpenDevice       = [this] (NodeUid uid) { openNodeWindow (uid); };
    rackView.onContextMenu      = [this] { showContextMenu(); };
    rackView.onAddToChain       = [this] (int chainId)
    {
        proc.setActiveChain (chainId);
        addSelectedPlugin();
    };

    proc.addChangeListener (this);
    proc.knownPlugins.addChangeListener (this);

    setResizable (true, true);
    setResizeLimits (1120, 580, 2200, 1400);
    setSize (1240, 700);
    startTimerHz (4);
    showingPanel = proc.isPanelViewActive();
    showLeftTab (false);
    showBottomTab (false);
    refresh();
    sendLookAndFeelChange();   // lets every child pick up the theme's colours
}

void UltrapatcherEditor::lookAndFeelChanged()
{
    presetSave.setColour (juce::TextButton::buttonOnColourId, theme::pal().selection);
    presetSave.setColour (juce::TextButton::textColourOnId, theme::pal().selectionText);
    theme::refreshEditor (searchBox, "Search plugins...");
    updateStatus();
    repaint();
}

UltrapatcherEditor::~UltrapatcherEditor()
{
    proc.removeChangeListener (this);
    proc.knownPlugins.removeChangeListener (this);
    pluginWindows.clear();   // hosted editors must die before anything else
    settingsWindow.reset();
}

//==============================================================================
void UltrapatcherEditor::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
    theme::frame (g, listBox);
}

void UltrapatcherEditor::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover)
        return;

    const auto r = getLocalBounds().reduced (3);
    g.setColour (theme::pal().selection.withAlpha (0.25f));
    g.fillRect (r);
    g.setColour (theme::pal().selection);
    g.drawRect (r, 3);

    const auto message = r.withSizeKeepingCentre (360, 56);
    theme::panel (g, message);
    g.setColour (theme::pal().text);
    g.setFont (makeFont (18.0f, juce::Font::bold));
    g.drawText ("Drop a VST3 plugin to add it", message, juce::Justification::centred);
}

void UltrapatcherEditor::resized()
{
    auto area = getLocalBounds().reduced (10);

    auto bar = area.removeFromTop (30);
    settingsButton.setBounds (bar.removeFromRight (90));
    patcherButton.setBounds (bar.removeFromLeft (80)); bar.removeFromLeft (4);
    rackButton.setBounds    (bar.removeFromLeft (64)); bar.removeFromLeft (4);
    panelButton.setBounds   (bar.removeFromLeft (64)); bar.removeFromLeft (18);
    scanButton.setBounds   (bar.removeFromLeft (80));  bar.removeFromLeft (6);
    addButton.setBounds    (bar.removeFromLeft (70));  bar.removeFromLeft (6);
    removeButton.setBounds (bar.removeFromLeft (80));  bar.removeFromLeft (6);
    openButton.setBounds   (bar.removeFromLeft (70));  bar.removeFromLeft (6);
    bypassButton.setBounds (bar.removeFromLeft (80));  bar.removeFromLeft (6);
    pinButton.setBounds    (bar.removeFromLeft (60));  bar.removeFromLeft (6);
    nodeButton.setBounds   (bar.removeFromLeft (84));

    // The preset controls take whatever room is left between New node and Settings.
    bar.removeFromLeft (16);
    bar.removeFromRight (10);
    const int presetFixed = 26 + 26 + 48 + 28 + 4 * 4;
    const int nameWidth = juce::jlimit (40, 200, bar.getWidth() - presetFixed);
    presetPrev.setBounds (bar.removeFromLeft (26));             bar.removeFromLeft (4);
    presetNameButton.setBounds (bar.removeFromLeft (nameWidth)); bar.removeFromLeft (4);
    presetNext.setBounds (bar.removeFromLeft (26));             bar.removeFromLeft (4);
    presetSave.setBounds (bar.removeFromLeft (48));             bar.removeFromLeft (4);
    presetMenuButton.setBounds (bar.removeFromLeft (28));

    area.removeFromTop (8);

    // Playing the front panel gives it the whole window.
    if (showingPanel && ! panelView.isEditing())
    {
        panelView.setBounds (area);
        return;
    }

    auto left = area.removeFromLeft (290);
    area.removeFromLeft (8);

    auto tabs = left.removeFromTop (26);
    pluginsTab.setBounds (tabs.removeFromLeft (tabs.getWidth() / 2 - 2));
    tabs.removeFromLeft (4);
    paramsTab.setBounds (tabs);
    left.removeFromTop (8);

    statusLabel.setBounds (left.removeFromBottom (44));
    left.removeFromBottom (6);
    paramBrowser.setBounds (left);

    searchBox.setBounds (left.removeFromTop (28));
    left.removeFromTop (8);
    listBox.setBounds (left.reduced (2));

    if (showingPanel)
    {
        panelView.setBounds (area);   // designing: the Parameters list stays on the left to drag from
        return;
    }

    auto bottomTabs = area.removeFromBottom (24 + 4 + 190);
    auto tabRow = bottomTabs.removeFromTop (24);
    surfaceTab.setBounds (tabRow.removeFromLeft (96));
    tabRow.removeFromLeft (4);
    modsTab.setBounds (tabRow.removeFromLeft (110));
    bottomTabs.removeFromTop (4);
    surface.setBounds (bottomTabs);
    modPanel.setBounds (bottomTabs);

    area.removeFromBottom (8);
    canvas.setBounds (area);
    rackView.setBounds (area);
}

void UltrapatcherEditor::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showContextMenu();
}

//==============================================================================
// Drag and drop: any .vst3 dropped on the window is added to the patch.
bool UltrapatcherEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isVst3Path (f))
            return true;

    return false;
}

void UltrapatcherEditor::fileDragEnter (const juce::StringArray& files, int, int)
{
    dragHover = isInterestedInFileDrag (files);
    repaint();
}

void UltrapatcherEditor::fileDragExit (const juce::StringArray&)
{
    dragHover = false;
    repaint();
}

void UltrapatcherEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    repaint();

    for (const auto& f : files)
    {
        if (isVst3Path (f))
        {
            proc.loadPluginFromFile (juce::File (f));
            return;
        }
    }
}

//==============================================================================
// Plugin list model.
int UltrapatcherEditor::getNumRows()
{
    return shownTypes.size();
}

void UltrapatcherEditor::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (selected)
        g.fillAll (theme::pal().selection);

    if (! juce::isPositiveAndBelow (row, shownTypes.size()))
        return;

    const auto& d = shownTypes.getReference (row);
    const auto textColour = selected ? theme::pal().selectionText : theme::pal().text;

    auto area = juce::Rectangle<int> (0, 0, width, height).reduced (8, 0);

    g.setColour (textColour);
    g.setFont (makeFont (14.5f));
    g.drawText (d.name, area.removeFromTop (height * 11 / 20), juce::Justification::bottomLeft, true);

    g.setColour (textColour.withAlpha (selected ? 0.85f : 0.65f));
    g.setFont (makeFont (11.0f));
    g.drawText (d.manufacturerName + "  |  " + d.pluginFormatName, area, juce::Justification::topLeft, true);
}

void UltrapatcherEditor::selectedRowsChanged (int)
{
    updateButtons();
}

void UltrapatcherEditor::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    listBox.selectRow (row);
    addSelectedPlugin();
}

void UltrapatcherEditor::listBoxItemClicked (int, const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showContextMenu();
}

void UltrapatcherEditor::backgroundClicked (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showContextMenu();
}

//==============================================================================
void UltrapatcherEditor::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    // A node is about to be removed: destroy its plugin window first.
    if (source == &proc && proc.isStructureChanging())
    {
        const auto uid = proc.getChangingUid();

        rackView.releaseRows();   // rows hold parameter attachments into nodes about to be destroyed

        if (uid == 0)
            pluginWindows.clear();
        else
            pluginWindows.erase (uid);

        return;
    }

    refresh();
}

juce::String UltrapatcherEditor::getSelectedIdentifier() const
{
    const int row = listBox.getSelectedRow();

    return juce::isPositiveAndBelow (row, shownTypes.size()) ? shownTypes.getReference (row).createIdentifierString()
                                                             : juce::String();
}

void UltrapatcherEditor::refresh()
{
    allTypes = proc.knownPlugins.getTypes();

    std::sort (allTypes.begin(), allTypes.end(),
               [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
               {
                   return a.name.compareIgnoreCase (b.name) < 0;
               });

    applyFilter();

    // a loaded preset can open on the panel
    if (showingPanel != proc.isPanelViewActive())
    {
        showingPanel = proc.isPanelViewActive();
        resized();
    }

    updateVisibility();

    canvas.refresh();
    panelView.refresh();
    rackView.refresh();
    surface.refresh();
    modPanel.refresh();
    paramBrowser.refresh();
    updateBrowserNode (false);
    updatePresetLabel();
    lastPatchGeneration = proc.getPatchGeneration();

    pinButton.setToggleState (proc.isWindowAlwaysOnTop(), juce::dontSendNotification);

    for (auto& entry : pluginWindows)
        entry.second->setAlwaysOnTop (proc.isWindowAlwaysOnTop());

    updateButtons();
    updateStatus();
}

// Live filter: every search term must hit the name, manufacturer or format.
void UltrapatcherEditor::applyFilter()
{
    const auto selectedId = getSelectedIdentifier();
    const auto terms = splitSearchTerms (searchBox.getText());

    shownTypes.clear();

    for (const auto& d : allTypes)
        if (pluginMatchesSearch (d, terms))
            shownTypes.add (d);

    listBox.updateContent();

    int row = -1;

    if (selectedId.isNotEmpty())
        for (int i = 0; i < shownTypes.size(); ++i)
            if (shownTypes.getReference (i).createIdentifierString() == selectedId)
            {
                row = i;
                break;
            }

    if (row >= 0)
        listBox.selectRow (row, true);
    else
        listBox.deselectAllRows();

    listBox.repaint();
    repaint();
    updateButtons();
    updateStatus();
}

std::vector<NodeUid> UltrapatcherEditor::selectedPlugins() const
{
    std::vector<NodeUid> list;

    if (proc.getMode() == RackMode::rack)
    {
        if (rackView.getSelectedDevice() != 0)
            list.push_back (rackView.getSelectedDevice());
    }
    else
    {
        for (auto uid : canvas.getSelectedNodes())
            if (uid != kInputUid && uid != kOutputUid)
                list.push_back (uid);
    }

    return list;
}

void UltrapatcherEditor::updateButtons()
{
    const auto selection = selectedPlugins();
    const bool any = ! selection.empty();

    scanButton.setEnabled (! proc.isScanning());
    addButton.setEnabled (listBox.getSelectedRow() >= 0);
    removeButton.setEnabled (any);
    openButton.setEnabled (any);
    bypassButton.setEnabled (any);

    bool allBypassed = any;

    for (const auto& info : proc.getPatchNodes())
        if (std::find (selection.begin(), selection.end(), info.uid) != selection.end())
            allBypassed = allBypassed && info.bypassed;

    bypassButton.setToggleState (allBypassed, juce::dontSendNotification);
}

void UltrapatcherEditor::updateStatus()
{
    const int total = allTypes.size();
    const int shown = shownTypes.size();
    const bool filtering = searchBox.getText().trim().isNotEmpty();

    auto count = [] (int n) { return juce::String (n) + (n == 1 ? " plugin" : " plugins"); };

    juce::String text;
    bool isError = false;

    if (proc.isScanning())
    {
        text = "Scanning... " + count (total) + " found so far";
    }
    else if (proc.getLastError().isNotEmpty())
    {
        text = proc.getLastError();
        isError = true;
    }
    else
    {
        int inPatch = 0;

        for (const auto& info : proc.getPatchNodes())
            if (! info.isIO && info.subtitle != "Chain mixer")
                ++inPatch;

        const auto chainCount = (int) proc.getChains().size();
        const auto where = proc.getMode() == RackMode::rack
                             ? juce::String (chainCount) + (chainCount == 1 ? " chain, " : " chains, ")
                                 + juce::String (inPatch) + (inPatch == 1 ? " device" : " devices")
                             : (inPatch > 0 ? juce::String (inPatch) + (inPatch == 1 ? " plugin" : " plugins") + " in patch"
                                            : juce::String ("Patch is empty (passthrough)"));

        text = where
             + "\n"
             + (filtering ? juce::String (shown) + " of " + count (total) : count (total)) + " known";
    }

    statusLabel.setText (text, juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId,
                           isError ? theme::readableOn (juce::Colours::orange, theme::pal().face, 4.5f)
                                   : theme::pal().text);
}

//==============================================================================
void UltrapatcherEditor::addSelectedPlugin()
{
    const int row = listBox.getSelectedRow();

    if (juce::isPositiveAndBelow (row, shownTypes.size()))
        proc.addPlugin (shownTypes.getReference (row));
}

void UltrapatcherEditor::removeSelection()
{
    if (proc.getMode() == RackMode::rack)
    {
        if (const auto uid = rackView.getSelectedDevice(); uid != 0)
            proc.removeNode (uid);
    }
    else
    {
        canvas.deleteSelection();
    }
}

void UltrapatcherEditor::toggleBypassOnSelection()
{
    const auto selection = selectedPlugins();
    bool allBypassed = ! selection.empty();

    for (const auto& info : proc.getPatchNodes())
        if (std::find (selection.begin(), selection.end(), info.uid) != selection.end())
            allBypassed = allBypassed && info.bypassed;

    for (auto uid : selection)
        proc.setNodeBypassed (uid, ! allBypassed);
}

// Patcher to Rack starts a fresh rack (a free-form graph has no rack form),
// so it asks first when there is something to lose. Rack to Patcher is lossless.
void UltrapatcherEditor::requestMode (RackMode newMode)
{
    if (newMode == proc.getMode())
    {
        refresh();
        return;
    }

    if (newMode == RackMode::rack && proc.getPatchNodes().size() > 2)
    {
        juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::WarningIcon,
            "Switch to Rack mode?",
            "A free-form patch cannot be turned into a rack, so this starts a new, empty rack. "
            "The plugins, cords and knob mappings in the current patch will be removed.\n\n"
            "Switching back to Patcher mode later keeps whatever is in the rack.",
            "Switch to Rack", "Cancel", this,
            juce::ModalCallbackFunction::create ([safeThis] (int result)
            {
                if (safeThis != nullptr && result == 1)
                    safeThis->proc.setMode (RackMode::rack);
            }));

        refresh();   // snap the toggle back until the user confirms
        return;
    }

    proc.setMode (newMode);
}

void UltrapatcherEditor::chooseAndLoadPluginFile()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Select a VST3 plugin", juce::File(), "*.vst3");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    // .vst3 is a single file on some platforms and a folder bundle on others.
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode
                                  | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectDirectories,
                              [safeThis] (const juce::FileChooser& fc)
                              {
                                  const auto result = fc.getResult();

                                  if (safeThis != nullptr && result != juce::File())
                                      safeThis->proc.loadPluginFromFile (result);
                              });
}

void UltrapatcherEditor::showContextMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Load Plugin from File...");
    menu.addItem (2, "Scan plugins", ! proc.isScanning());
    menu.addItem (3, "Settings...");
    menu.addSeparator();
    menu.addItem (4, "Add rack node");
    menu.addItem (5, "Add patcher node");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int result)
    {
        if (safeThis == nullptr)
            return;

        if (result == 1)      safeThis->chooseAndLoadPluginFile();
        else if (result == 2) safeThis->proc.startScan();
        else if (result == 3) safeThis->openSettings();
        else if (result == 4) safeThis->proc.addContainer (RackMode::rack);
        else if (result == 5) safeThis->proc.addContainer (RackMode::patcher);
    });
}

// A nested rack or patch is a node like any plugin: it can be cabled, bypassed,
// opened in its own window, and its knobs mapped from the Surface.
void UltrapatcherEditor::showNewNodeMenu()
{
    juce::PopupMenu menu;
    menu.addItem (1, "Rack node");
    menu.addItem (2, "Patcher node");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&nodeButton), [safeThis] (int result)
    {
        if (safeThis == nullptr)
            return;

        if (result == 1)      safeThis->proc.addContainer (RackMode::rack);
        else if (result == 2) safeThis->proc.addContainer (RackMode::patcher);
    });
}

void UltrapatcherEditor::openSettings()
{
    if (settingsWindow != nullptr)
    {
        settingsWindow->toFront (true);
        return;
    }

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    settingsWindow = std::make_unique<SettingsWindow> (proc, [safeThis]
    {
        // Defer: this runs inside the window's own button handler.
        juce::MessageManager::callAsync ([safeThis]
        {
            if (safeThis != nullptr)
                safeThis->settingsWindow.reset();
        });
    });
}

void UltrapatcherEditor::openNodeWindow (NodeUid uid)
{
    if (auto it = pluginWindows.find (uid); it != pluginWindows.end())
    {
        it->second->toFront (true);
        return;
    }

    auto* hostedProcessor = proc.getNodeProcessor (uid);

    if (hostedProcessor == nullptr || ! hostedProcessor->hasEditor())
        return;

    auto* hostedEditor = hostedProcessor->createEditorAndMakeActive();

    if (hostedEditor == nullptr)
        return;

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    pluginWindows[uid] = std::make_unique<HostedPluginWindow> (hostedEditor, proc.getNodeName (uid),
                                                               proc.isWindowAlwaysOnTop(), [safeThis, uid]
    {
        // Defer: this runs inside the window's own button handler.
        juce::MessageManager::callAsync ([safeThis, uid]
        {
            if (safeThis != nullptr)
                safeThis->pluginWindows.erase (uid);
        });
    });
}

//==============================================================================
// Tabs and the parameter browser's node.
void UltrapatcherEditor::showLeftTab (bool parameters)
{
    showingParameters = parameters;
    updateVisibility();
}

void UltrapatcherEditor::showBottomTab (bool modulators)
{
    showingModulators = modulators;
    updateVisibility();
}

// The patch screen and the panel are two views of the same instance. On the
// patch screen: canvas or rack, the left column, and the Surface or
// Modulators below. Designing the panel keeps only the left column. Playing
// it hides everything but the panel.
void UltrapatcherEditor::showPanelView (bool show)
{
    if (showingPanel == show)
        return;

    showingPanel = show;
    proc.setPanelViewActive (show);
    updateVisibility();
    resized();
    panelView.refresh();
}

void UltrapatcherEditor::updateVisibility()
{
    const bool rack = proc.getMode() == RackMode::rack;
    const bool playing = showingPanel && ! panelView.isEditing();
    const bool showLeft = ! playing;
    const bool patchView = ! showingPanel;

    canvas.setVisible (patchView && ! rack);
    rackView.setVisible (patchView && rack);
    panelView.setVisible (showingPanel);

    pluginsTab.setVisible (showLeft);
    paramsTab.setVisible (showLeft);
    statusLabel.setVisible (showLeft);
    searchBox.setVisible (showLeft && ! showingParameters);
    listBox.setVisible (showLeft && ! showingParameters);
    paramBrowser.setVisible (showLeft && showingParameters);

    surfaceTab.setVisible (patchView);
    modsTab.setVisible (patchView);
    surface.setVisible (patchView && ! showingModulators);
    modPanel.setVisible (patchView && showingModulators);

    patcherButton.setToggleState (patchView && ! rack, juce::dontSendNotification);
    rackButton.setToggleState (patchView && rack, juce::dontSendNotification);
    panelButton.setToggleState (showingPanel, juce::dontSendNotification);

    pluginsTab.setToggleState (! showingParameters, juce::dontSendNotification);
    paramsTab.setToggleState (showingParameters, juce::dontSendNotification);
    surfaceTab.setToggleState (! showingModulators, juce::dontSendNotification);
    modsTab.setToggleState (showingModulators, juce::dontSendNotification);
    repaint();   // the plugin list's frame
}

void UltrapatcherEditor::selectionChanged()
{
    updateButtons();
    updateBrowserNode (true);
}

// The browser follows the selection: the clicked node in the patch, or in a
// rack the selected device, falling back to the active chain's mixer. A
// modulator picked from its own menu stays up until the selection changes.
void UltrapatcherEditor::updateBrowserNode (bool switchTab)
{
    NodeUid selected = 0;

    if (proc.getMode() == RackMode::rack)
    {
        selected = rackView.getSelectedDevice();

        if (selected == 0)
            for (const auto& chain : proc.getChains())
                if (chain.id == proc.getActiveChain())
                    selected = chain.stripUid;
    }
    else
    {
        selected = canvas.getSelectedNode();

        if (selected == kInputUid || selected == kOutputUid)
            selected = 0;
    }

    if (selected == lastSelectedNode)
        return;

    lastSelectedNode = selected;
    paramBrowser.setNode (selected);

    if (switchTab && selected != 0)
        showLeftTab (true);
}

//==============================================================================
// Presets.
void UltrapatcherEditor::updatePresetLabel()
{
    const auto name = proc.getPresetName().isNotEmpty() ? proc.getPresetName() : juce::String ("Untitled");
    const bool modified = proc.isModified();
    const auto text = name + (modified ? " *" : "");

    if (presetNameButton.getButtonText() != text)
        presetNameButton.setButtonText (text);

    presetSave.setToggleState (modified, juce::dontSendNotification);
}

void UltrapatcherEditor::showPresetBrowser()
{
    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    juce::CallOutBox::launchAsynchronously (
        std::make_unique<PresetBrowser> (proc, [safeThis] (const juce::String& action, const juce::File& file)
        {
            if (safeThis != nullptr)
                safeThis->handlePresetAction (action, file);
        }),
        presetNameButton.getScreenBounds(), nullptr);
}

void UltrapatcherEditor::showPresetMenu()
{
    juce::PopupMenu menu;
    const bool hasFile = proc.getPresetFile().existsAsFile();

    menu.addItem (1, "New");
    menu.addItem (2, "Open file...");
    menu.addSeparator();
    menu.addItem (3, "Save");
    menu.addItem (4, "Save as...");
    menu.addSeparator();
    menu.addItem (5, "Rename...", hasFile);
    menu.addItem (6, "Delete...", hasFile);
    menu.addSeparator();
    menu.addItem (7, "Show preset folder");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetMenuButton), [safeThis] (int result)
    {
        if (safeThis == nullptr)
            return;

        auto& self = *safeThis;

        switch (result)
        {
            case 1: self.startNewPreset(); break;
            case 2: self.openPresetFileDialog(); break;
            case 3: self.savePresetNow ({}); break;
            case 4: self.showSaveAsDialog ({}); break;
            case 5: self.showRenameDialog (self.proc.getPresetFile()); break;
            case 6: self.confirmDelete (self.proc.getPresetFile()); break;
            case 7: self.handlePresetAction ("folder", {}); break;
            default: break;
        }
    });
}

void UltrapatcherEditor::handlePresetAction (const juce::String& action, const juce::File& file)
{
    if (action == "load")         loadPresetFile (file);
    else if (action == "rename")  showRenameDialog (file);
    else if (action == "delete")  confirmDelete (file);
    else if (action == "reveal")  file.revealToUser();
    else if (action == "saveAs")  showSaveAsDialog ({});
    else if (action == "open")    openPresetFileDialog();
    else if (action == "new")     startNewPreset();
    else if (action == "folder")
    {
        const auto folder = proc.getPresetFolder();
        folder.createDirectory();
        folder.revealToUser();
    }
}

// Anything that would replace the patch first offers to save what is there.
void UltrapatcherEditor::withUnsavedCheck (std::function<void()> proceed)
{
    if (! proc.isModified())
    {
        proceed();
        return;
    }

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);
    const auto name = proc.getPresetName().isNotEmpty() ? proc.getPresetName() : juce::String ("this patch");

    juce::AlertWindow::showYesNoCancelBox (juce::MessageBoxIconType::QuestionIcon, "Unsaved changes",
                                           "Save changes to " + name + " first?",
                                           "Save", "Don't save", "Cancel", this,
                                           juce::ModalCallbackFunction::create ([safeThis, proceed] (int result)
    {
        if (safeThis == nullptr)
            return;

        if (result == 1)       safeThis->savePresetNow (proceed);
        else if (result == 2)  proceed();
    }));
}

// Save overwrites the current preset's file; with none yet it asks for a name.
void UltrapatcherEditor::savePresetNow (std::function<void()> then)
{
    const auto file = proc.getPresetFile();

    if (file.existsAsFile())
        writePreset (file, std::move (then));
    else
        showSaveAsDialog (std::move (then));
}

void UltrapatcherEditor::writePreset (const juce::File& file, std::function<void()> then)
{
    if (proc.savePreset (file))
    {
        updatePresetLabel();

        if (then)
            then();
    }
}

void UltrapatcherEditor::showSaveAsDialog (std::function<void()> then)
{
    auto* window = new juce::AlertWindow ("Save preset", "Name the preset. A folder keeps presets organised, and can be nested like Leads/Bright.",
                                          juce::MessageBoxIconType::NoIcon, this);

    window->addTextEditor ("name", proc.getPresetName(), "Name");
    window->addTextEditor ("folder", folderWithin (proc.getPresetFolder(), proc.getPresetFile()), "Folder (optional)");
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    window->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, window, then] (int result)
    {
        if (result != 1 || safeThis == nullptr)
            return;

        const auto name = cleanPresetName (window->getTextEditorContents ("name"));

        if (name.isEmpty())
            return;

        const auto file = presetFileFor (safeThis->proc.getPresetFolder(), window->getTextEditorContents ("folder"), name);

        if (file.existsAsFile() && file != safeThis->proc.getPresetFile())
        {
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Replace preset?",
                                                "A preset called " + file.getFileNameWithoutExtension() + " already exists there.",
                                                "Replace", "Cancel", safeThis.getComponent(),
                                                juce::ModalCallbackFunction::create ([safeThis, file, then] (int ok)
            {
                if (ok == 1 && safeThis != nullptr)
                    safeThis->writePreset (file, then);
            }));
        }
        else
        {
            safeThis->writePreset (file, then);
        }
    }), true);
}

void UltrapatcherEditor::loadPresetFile (const juce::File& file)
{
    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    withUnsavedCheck ([safeThis, file]
    {
        if (safeThis != nullptr)
            safeThis->proc.loadPreset (file);
    });
}

void UltrapatcherEditor::openPresetFileDialog()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Open a preset", proc.getPresetFolder(), "*.upatch");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis] (const juce::FileChooser& fc)
                              {
                                  const auto result = fc.getResult();

                                  if (safeThis != nullptr && result.existsAsFile())
                                      safeThis->loadPresetFile (result);
                              });
}

// Previous and next walk the preset list in the order the browser shows it.
void UltrapatcherEditor::stepPreset (int direction)
{
    const auto presets = scanPresets (proc.getPresetFolder());

    if (presets.empty())
        return;

    int current = -1;

    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].file == proc.getPresetFile())
            current = i;

    const int count = (int) presets.size();
    const int target = current < 0 ? (direction > 0 ? 0 : count - 1)
                                   : (current + direction + count) % count;

    loadPresetFile (presets[(size_t) target].file);
}

void UltrapatcherEditor::startNewPreset()
{
    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    withUnsavedCheck ([safeThis]
    {
        if (safeThis != nullptr)
            safeThis->proc.newPreset();
    });
}

void UltrapatcherEditor::showRenameDialog (const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    auto* window = new juce::AlertWindow ("Rename preset", {}, juce::MessageBoxIconType::NoIcon, this);
    window->addTextEditor ("name", file.getFileNameWithoutExtension(), "Name");
    window->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    window->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, window, file] (int result)
    {
        if (result != 1 || safeThis == nullptr)
            return;

        juce::File renamed;

        if (renamePresetFile (file, window->getTextEditorContents ("name"), renamed))
        {
            if (file == safeThis->proc.getPresetFile())
                safeThis->proc.setCurrentPresetFile (renamed);

            safeThis->updatePresetLabel();
        }
        else
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not rename",
                                                    "That name is empty or already used by another preset.");
        }
    }), true);
}

void UltrapatcherEditor::confirmDelete (const juce::File& file)
{
    if (! file.existsAsFile())
        return;

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Delete preset?",
                                        "Move " + file.getFileNameWithoutExtension() + " to the bin?",
                                        "Delete", "Cancel", this,
                                        juce::ModalCallbackFunction::create ([safeThis, file] (int result)
    {
        if (result != 1 || safeThis == nullptr)
            return;

        if (! file.moveToTrash())
            file.deleteFile();

        // the patch stays as it is; it just no longer has a file to save over
        if (file == safeThis->proc.getPresetFile())
            safeThis->proc.setCurrentPresetFile (juce::File());

        safeThis->updatePresetLabel();
    }));
}
