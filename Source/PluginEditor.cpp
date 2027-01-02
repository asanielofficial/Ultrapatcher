#include "PluginEditor.h"
#include "PluginKinds.h"
#include "Modules.h"
#include "PluginLibrary.h"
#include "UpdateWindow.h"
#include "PluginSearch.h"
#include "PoolParameter.h"
#include "MappingsPage.h"
#include "KeybindsPage.h"

static juce::Font makeFont (float height, int styleFlags = juce::Font::plain)
{
    return juce::Font (juce::FontOptions (height, styleFlags));
}

//==============================================================================
// A node's own editor with a small searchable parameter list under it (the setting turns it off).
// The list shows a few rows and scrolls; the header folds it away.
class NodeFrame : public juce::Component,
                  private juce::Timer
{
public:
    NodeFrame (UltrapatcherProcessor& p, NodeUid uid, juce::AudioProcessorEditor* editorToOwn, bool withStrip)
        : editor (editorToOwn), hasStrip (withStrip), nodeUid (uid)
    {
        editorFixed = ! editor->isResizable();
        addAndMakeVisible (*editor);
        editorWidth = editor->getWidth();
        editorHeight = editor->getHeight();

        if (hasStrip)
        {
            browser = std::make_unique<ParameterBrowser> (p);
            browser->setEmbedded (true);
            browser->setNode (uid);
            addAndMakeVisible (*browser);
            addAndMakeVisible (fold);
            fold.setClickingTogglesState (true);
            fold.setToggleState (lastOpen(), juce::dontSendNotification);
            fold.onClick = [this] { lastOpen() = fold.getToggleState(); updateFoldText(); fitToContent(); };
            updateFoldText();
            startTimer (500);
        }

        fitToContent();
    }

    // Every node window can be stretched: a fixed-size editor stays put at the top and the extra room goes to the parameter list.
    bool isResizable() const { return hasStrip || editor->isResizable(); }

    int minimumWidth() const { return hasStrip ? 380 : 200; }
    int minimumHeight() const { return editorFixed ? editorHeight + stripHeight() : 140 + stripHeight(); }
    NodeUid getNodeUid() const { return nodeUid; }

    // Sizes live in the processor (so they are saved with the patch); this points at them while an editor exists.
    static std::map<NodeUid, juce::Point<int>>*& sizeStore() { static std::map<NodeUid, juce::Point<int>>* p = nullptr; return p; }
    static std::map<NodeUid, juce::Point<int>>& rememberedSizes()
    {
        static std::map<NodeUid, juce::Point<int>> sizes;
        return sizeStore() != nullptr ? *sizeStore() : sizes;
    }

    void resized() override
    {
        auto area = getLocalBounds();

        if (hasStrip)
        {
            const bool open = fold.getToggleState();
            const int wanted = stripHeight();
            // a fixed editor keeps its size; the parameter list takes everything below it
            const int strip_h = editorFixed && open ? juce::jmax (wanted, getHeight() - editorHeight) : wanted;
            auto strip = area.removeFromBottom (strip_h);
            auto head = strip.removeFromTop (kHeader);
            fold.setBounds (head.reduced (2, 1));
            browser->setVisible (fold.getToggleState());

            if (fold.getToggleState())
                browser->setBounds (strip.reduced (2, 0));
        }

        if (editorFixed)
            editor->setBounds (area.withSizeKeepingCentre (juce::jmin (editorWidth, area.getWidth()), area.getHeight()).withHeight (area.getHeight()));
        else
            editor->setBounds (area);
    }

    void childBoundsChanged (juce::Component* child) override
    {
        if (child == editor.get() && (editor->getWidth() != editorWidth || editor->getHeight() != editorHeight)
            && editor->getHeight() != getHeight() - stripHeight())
        {
            editorWidth = editor->getWidth();
            editorHeight = editor->getHeight();
            fitToContent();
        }
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

private:
    static constexpr int kHeader = 26, kList = 3 * 52 + 34;   // search row and three parameter rows

    static bool& lastOpen() { static bool open = true; return open; }

    int stripHeight() const { return ! hasStrip ? 0 : kHeader + (fold.getToggleState() ? kList + 6 : 0); }

    void updateFoldText() { fold.setButtonText (fold.getToggleState() ? "Parameters (hide)" : "Parameters (show)"); }

    void fitToContent()
    {
        const int width = juce::jmax (editorWidth, hasStrip ? 380 : 0);
        setSize (width, editorHeight + stripHeight());
    }

    void timerCallback() override { if (browser != nullptr && fold.getToggleState()) browser->refresh(); }

    std::unique_ptr<juce::AudioProcessorEditor> editor;
    std::unique_ptr<ParameterBrowser> browser;
    juce::TextButton fold;
    bool hasStrip = false, editorFixed = false;
    NodeUid nodeUid = 0;
    int editorWidth = 0, editorHeight = 0;
};

//==============================================================================
// Floating window that owns a hosted plugin's editor component.
class HostedPluginWindow : public juce::DocumentWindow
{
public:
    HostedPluginWindow (NodeFrame* editor, const juce::String& name,
                        bool alwaysOnTop, std::function<void()> onClose)
        : juce::DocumentWindow (name, theme::pal().face, juce::DocumentWindow::closeButton),
          onCloseFn (std::move (onClose))
    {
        setUsingNativeTitleBar (true);
        frame = editor;
        setContentOwned (editor, true);
        setResizable (editor->isResizable(), true);
        setResizeLimits (editor->minimumWidth(), editor->minimumHeight(), 2400, 1800);

        // reopening a node's window brings back the size it was left at
        auto& sizes = NodeFrame::rememberedSizes();
        const auto it = sizes.find (editor->getNodeUid());

        if (editor->isResizable() && it != sizes.end())
            setSize (juce::jmax (editor->minimumWidth(), it->second.x), juce::jmax (editor->minimumHeight(), it->second.y));

        centreWithSize (getWidth(), getHeight());
        setAlwaysOnTop (alwaysOnTop);
        setVisible (true);
    }

    ~HostedPluginWindow() override { frame = nullptr; }

    void closeButtonPressed() override
    {
        if (onCloseFn)
            onCloseFn();
    }

    void resized() override
    {
        juce::DocumentWindow::resized();

        if (frame != nullptr && frame->isResizable() && isShowing())
            NodeFrame::rememberedSizes()[frame->getNodeUid()] = { getWidth(), getHeight() };
    }

private:
    NodeFrame* frame = nullptr;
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
                                                                  &windowTitle, &pinToggle, &stripToggle, &cardToggle, &cpuToggle, &presetTitle, &presetPath,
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
        stripToggle.onClick = [this] { proc.setParameterStripShown (stripToggle.getToggleState()); };
        cardToggle.onClick = [this] { proc.setCardParamsShown (cardToggle.getToggleState()); };
        cpuToggle.onClick = [this] { proc.setCpuShown (cpuToggle.getToggleState()); };

        proc.addChangeListener (this);
        refresh();
        setSize (580, 560);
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

        // everything below the folder list: buttons, hint, window toggles (4), preset folder row
        auto bottom = area.removeFromBottom (28 + 8 + 36 + 10 + 22 + 4 + 4 * 26 + 10 + 22 + 4 + 28);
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
        stripToggle.setBounds (bottom.removeFromTop (26));
        cardToggle.setBounds (bottom.removeFromTop (26));
        cpuToggle.setBounds (bottom.removeFromTop (26));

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
        stripToggle.setToggleState (proc.isParameterStripShown(), juce::dontSendNotification);
        cardToggle.setToggleState (proc.isCardParamsShown(), juce::dontSendNotification);
        cpuToggle.setToggleState (proc.isCpuShown(), juce::dontSendNotification);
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
    juce::ToggleButton stripToggle { "Show a searchable parameter list under module and plugin windows" };
    juce::ToggleButton cardToggle { "Show a searchable parameter list on every rack device and patch node" };
    juce::ToggleButton cpuToggle { "Show CPU load and delay on the patch and on modules" };
    std::unique_ptr<juce::FileChooser> chooser;
};

// The Themes page: Classic Look's picker, a custom colour, and theme files,
// applied with the Apply button.
class ThemesPage : public juce::Component
{
public:
    explicit ThemesPage (UltrapatcherProcessor& p) : proc (p), edited (sharedTheme->get())
    {
        for (auto* b : { &colourButton, &loadButton, &folderButton, &applyButton })
            addAndMakeVisible (b);

        applyButton.onClick = [this] { sharedTheme->set (edited, proc.getThemeFile()); };
        colourButton.onClick = [this]
        {
            const auto current = sharedTheme->getCustomColour();
            juce::Component::SafePointer<ThemesPage> safe (this);

            theme::pickColour (colourButton, current != juce::Colour() ? current : juce::Colour (0xff4c8dff),
                               [safe] (juce::Colour c)
                               {
                                   if (safe == nullptr)
                                       return;

                                   safe->sharedTheme->setCustomColour (c);
                                   safe->edited.colour = "custom";
                                   safe->makePicker();
                               });
        };
        loadButton.onClick = [this] { chooseThemeFile(); };
        folderButton.onClick = [this]
        {
            proc.getThemeFolder().createDirectory();
            proc.getThemeFolder().revealToUser();
        };

        makePicker();
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

    void resized() override
    {
        auto area = getLocalBounds();
        picker->setBounds (area.removeFromTop (picker->getPreferredHeight()));

        auto row = area.removeFromTop (28).reduced (12, 0);
        colourButton.setBounds (row.removeFromLeft (130)); row.removeFromLeft (6);
        loadButton.setBounds (row.removeFromLeft (130));   row.removeFromLeft (6);
        folderButton.setBounds (row.removeFromLeft (110));

        area.removeFromTop (8);
        applyButton.setBounds (area.removeFromTop (28).reduced (12, 0).removeFromRight (90));
    }

private:
    // rebuilt when the lists of themes or colours change
    void makePicker()
    {
        picker = std::make_unique<classic::ThemeTab> (edited, juce::StringArray { "Reverb", "Delay", "Compressor" });
        addAndMakeVisible (*picker);
        resized();
    }

    // Whether one theme file defines everything another does, which makes it a
    // newer version of that file.
    static bool themeIdsCover (const juce::File& newer, const juce::File& older)
    {
        auto ids = [] (const juce::File& file)
        {
            juce::StringArray found;
            const auto root = juce::JSON::parse (file);

            for (const auto* list : { "themes", "colours" })
                if (const auto* entries = root[list].getArray())
                    for (const auto& entry : *entries)
                        found.add (juce::String (list) + "/" + entry["id"].toString());

            return found;
        };

        const auto offered = ids (newer);

        for (const auto& id : ids (older))
            if (! offered.contains (id))
                return false;

        return true;
    }

    void chooseThemeFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a Classic Look theme file", juce::File(), "*.json");
        juce::Component::SafePointer<ThemesPage> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  const auto file = fc.getResult();

                                  if (safe == nullptr || ! file.existsAsFile())
                                      return;

                                  auto result = classic::loadThemes (file);

                                  if (result.wasOk())
                                  {
                                      const auto folder = safe->proc.getThemeFolder();
                                      folder.createDirectory();

                                      auto copy = folder.getChildFile (file.getFileNameWithoutExtension() + ".json");

                                      // a different file that happens to share the name is kept
                                      if (copy != file && copy.existsAsFile() && ! themeIdsCover (file, copy))
                                          copy = copy.getNonexistentSibling();

                                      if (copy != file && ! file.copyFileTo (copy))
                                          result = juce::Result::fail ("The theme is loaded for now, but could not be saved to " + folder.getFullPathName());

                                      safe->makePicker();
                                  }

                                  if (result.failed())
                                      juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Theme file",
                                                                              result.getErrorMessage(), "OK", safe.getComponent());
                              });
    }

    juce::SharedResourcePointer<theme::Shared> sharedTheme;
    UltrapatcherProcessor& proc;
    classic::ThemeChoice edited;
    std::unique_ptr<classic::ThemeTab> picker;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TextButton colourButton { "Custom color..." }, loadButton { "Load theme file..." },
                     folderButton { "Themes folder" }, applyButton { "Apply" };
};

// The Colours page: every colour of the theme and its effects, changed live.
// Changes belong to the light or dark version that is in use.
class TweaksPage : public juce::Component
{
public:
    explicit TweaksPage (UltrapatcherProcessor& p) : proc (p)
    {
        addAndMakeVisible (viewport);
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (resetAllButton);
        addAndMakeVisible (saveButton);
        resetAllButton.onClick = [this] { sharedTheme->clearAllTweaks(); refresh(); };
        saveButton.onClick = [this] { saveAsThemeFile(); };

        static const std::pair<const char*, const char*> roles[] = {
            { "face", "Windows, toolbars, buttons" }, { "window", "Lists, fields, canvas" }, { "text", "Normal text" },
            { "light", "Inner highlight" }, { "shadow", "Inner shade, separators" }, { "dark", "Outer 3D shade" },
            { "edge", "Outer 3D highlight" }, { "border", "Field outlines" }, { "selection", "Selected rows, fills" },
            { "selectionText", "Text on a selection" }, { "title1", "Title bar start" }, { "title2", "Title bar end" },
            { "titleText", "Title bar text" }, { "wave", "Waveform and data accent" }, { "buttonTop", "Button gradient top" },
            { "buttonBottom", "Button gradient bottom" }, { "hover", "Hover accent" } };

        auto palette = classic::pal();
        classic::forEachColour (palette, [this] (const char* token, auto&)
        {
            auto* row = colourRows.add (new ColourRow (*this, token));
            content.addAndMakeVisible (row);
        });

        for (auto* row : colourRows)
            for (const auto& [token, role] : roles)
                if (row->token == token)
                    row->role = role;

        auto fx = classic::pal().fx;
        classic::forEachEffect (fx, [this] (const char* name, float&)
        {
            auto* row = effectRows.add (new EffectRow (*this, name));
            content.addAndMakeVisible (row);
        });

        refresh();
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

    void resized() override
    {
        auto area = getLocalBounds();
        auto bottom = area.removeFromBottom (36).reduced (12, 4);
        saveButton.setBounds (bottom.removeFromRight (150));
        bottom.removeFromRight (6);
        resetAllButton.setBounds (bottom.removeFromRight (110));
        viewport.setBounds (area);

        const int w = juce::jmax (200, area.getWidth() - viewport.getScrollBarThickness());
        int y = 8;
        headingY[0] = y;
        y += 22;

        for (auto* row : colourRows)
        {
            row->setBounds (0, y, w, 24);
            y += 25;
        }

        y += 10;
        headingY[1] = y;
        y += 22;

        for (auto* row : effectRows)
        {
            row->setBounds (0, y, w, 24);
            y += 25;
        }

        content.setSize (w, y + 8);
        content.headingY[0] = headingY[0];
        content.headingY[1] = headingY[1];
        content.repaint();
    }

    void lookAndFeelChanged() override { refresh(); }

private:
    struct Swatch : juce::Button
    {
        Swatch() : juce::Button ({}) {}
        juce::Colour colour;   // unset: the theme works it out

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            auto r = getLocalBounds().reduced (1);
            g.setColour (juce::Colour (0xff808080));
            g.fillRect (r);
            auto inner = r.reduced (1);

            if (colour == juce::Colour())
            {
                g.setColour (theme::pal().window);
                g.fillRect (inner);
                g.setColour (theme::pal().text);
                g.setFont (12.0f);
                g.drawText ("auto", inner, juce::Justification::centred);
            }
            else
            {
                // a chequerboard shows any transparency
                g.saveState();
                g.reduceClipRegion (inner);

                for (int cy = inner.getY(); cy < inner.getBottom(); cy += 6)
                    for (int cx = inner.getX(); cx < inner.getRight(); cx += 6)
                    {
                        g.setColour (((cx / 6 + cy / 6) & 1) ? juce::Colour (0xffbbbbbb) : juce::Colour (0xff888888));
                        g.fillRect (cx, cy, 6, 6);
                    }

                g.restoreState();
                g.setColour (colour);
                g.fillRect (inner);
            }

            if (over)
            {
                g.setColour (theme::pal().selection);
                g.drawRect (r, 1);
            }
        }
    };

    struct ColourRow : juce::Component
    {
        ColourRow (TweaksPage& o, const juce::String& t) : owner (o), token (t)
        {
            addAndMakeVisible (swatch);
            addAndMakeVisible (reset);
            reset.setButtonText ("Reset");
            reset.setTooltip ("Back to the theme's own colour");
            swatch.setTooltip ("Pick a colour");
            swatch.onClick = [this]
            {
                const auto current = swatch.colour != juce::Colour() ? swatch.colour : theme::pal().face;
                juce::Component::SafePointer<TweaksPage> safe (&owner);
                const auto name = token;
                theme::pickColour (swatch, current, [safe, name] (juce::Colour c)
                {
                    if (safe != nullptr)
                    {
                        safe->sharedTheme->setColourTweak (name, c);
                        safe->refresh();
                    }
                }, true);
            };
            reset.onClick = [this] { owner.sharedTheme->clearTweak (token, false); owner.refresh(); };
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::pal().text);
            g.setFont (13.0f);
            auto r = getLocalBounds().withTrimmedLeft (14);
            g.drawText (token, r.removeFromLeft (110), juce::Justification::centredLeft, true);
            g.setColour (theme::muted());
            g.setFont (12.0f);
            g.drawText (role, r.withTrimmedRight (150), juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 1).withTrimmedRight (12);
            reset.setBounds (r.removeFromRight (56));
            r.removeFromRight (6);
            swatch.setBounds (r.removeFromRight (80));
        }

        TweaksPage& owner;
        juce::String token, role;
        Swatch swatch;
        juce::TextButton reset;
    };

    struct EffectRow : juce::Component
    {
        EffectRow (TweaksPage& o, const juce::String& n) : owner (o), name (n)
        {
            addAndMakeVisible (slider);
            addAndMakeVisible (reset);
            reset.setButtonText ("Reset");
            reset.setTooltip ("Back to the theme's own value");
            const bool radius = name.endsWith ("adius");
            slider.setSliderStyle (juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 20);
            slider.setRange (0.0, radius ? 32.0 : 1.0, radius ? 1.0 : 0.01);
            slider.onValueChange = [this]
            {
                if (! updating)
                {
                    owner.sharedTheme->setEffectTweak (name, (float) slider.getValue());
                    owner.refresh();
                }
            };
            reset.onClick = [this] { owner.sharedTheme->clearTweak (name, true); owner.refresh(); };
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::pal().text);
            g.setFont (13.0f);
            g.drawText (name, getLocalBounds().withTrimmedLeft (14).removeFromLeft (130), juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 1).withTrimmedRight (12);
            reset.setBounds (r.removeFromRight (56));
            r.removeFromRight (6);
            slider.setBounds (r.withTrimmedLeft (146));
        }

        TweaksPage& owner;
        juce::String name;
        juce::Slider slider;
        juce::TextButton reset;
        bool updating = false;
    };

    struct Content : juce::Component
    {
        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::pal().text);
            g.setFont (classic::font (true));
            g.drawText ("Colours", 14, headingY[0], getWidth() - 20, 20, juce::Justification::centredLeft);
            g.drawText ("Effects", 14, headingY[1], getWidth() - 20, 20, juce::Justification::centredLeft);
            g.setColour (theme::pal().shadow);
            g.fillRect (14, headingY[0] + 20, getWidth() - 28, 1);
            g.fillRect (14, headingY[1] + 20, getWidth() - 28, 1);
        }

        int headingY[2] { 0, 0 };
    };

    // Shows what the theme is using now, and which values are the user's own.
    void refresh()
    {
        const auto& tweaks = sharedTheme->getTweaks();
        const int mode = sharedTheme->mode();
        auto palette = classic::pal();

        for (auto* row : colourRows)
        {
            juce::Colour value;
            classic::forEachColour (palette, [&] (const char* token, auto& c) { if (row->token == token) value = c; });
            row->swatch.colour = value;
            row->swatch.repaint();
            row->reset.setEnabled (tweaks.colours[mode].count (row->token) > 0);
        }

        const auto fx = classic::effectsOf (classic::pal());

        for (auto* row : effectRows)
        {
            float value = 0.0f;
            auto copy = fx;
            classic::forEachEffect (copy, [&] (const char* name, float& v) { if (row->name == name) value = v; });
            row->updating = true;
            row->slider.setValue (value, juce::dontSendNotification);
            row->updating = false;
            row->reset.setEnabled (tweaks.effects[mode].count (row->name) > 0);
        }

        resetAllButton.setEnabled (sharedTheme->hasTweaks());
        repaint();
    }

    void saveAsThemeFile()
    {
        auto* window = new juce::AlertWindow ("Save as a theme file",
                                              "Name the theme. It is saved in the themes folder and appears in the Theme list.",
                                              juce::MessageBoxIconType::NoIcon);
        window->addTextEditor ("name", "My theme");
        window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<TweaksPage> safe (this);
        window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
        {
            if (result == 1 && safe != nullptr)
            {
                const auto name = window->getTextEditorContents ("name").trim();

                if (name.isNotEmpty())
                {
                    const auto file = safe->proc.getThemeFolder().getChildFile (juce::File::createLegalFileName (name) + ".json");
                    const auto outcome = safe->sharedTheme->exportTheme (file, name);

                    if (outcome.failed())
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Theme file", outcome.getErrorMessage());
                    else
                    {
                        classic::loadThemes (file);
                        safe->sharedTheme->set (safe->sharedTheme->get(), safe->proc.getThemeFile());
                    }
                }
            }
        }), true);
    }

    juce::SharedResourcePointer<theme::Shared> sharedTheme;
    UltrapatcherProcessor& proc;
    juce::Viewport viewport;
    Content content;
    int headingY[2] { 0, 0 };
    juce::OwnedArray<ColourRow> colourRows;
    juce::OwnedArray<EffectRow> effectRows;
    juce::TextButton resetAllButton { "Reset all" }, saveButton { "Save as theme file..." };
};

// How the window is arranged and how it opens. Changes apply at once.
class OptionsPage : public juce::Component
{
public:
    explicit OptionsPage (UltrapatcherProcessor& p) : proc (p)
    {
        for (auto* h : { &viewHeading, &startHeading, &panelHeading })
        {
            h->setFont (classic::font (true));
            addAndMakeVisible (h);
        }

        for (auto* l : { &zoomLabel, &viewLabel, &gridLabel })
            addAndMakeVisible (l);

        for (int percent : { 75, 90, 100, 110, 125, 150, 175, 200 })
            zoomBox.addItem (juce::String (percent) + "%", percent);

        viewBox.addItemList ({ "The view saved in the preset", "Patch or rack", "Front panel" }, 1);

        for (int size : { 4, 8, 16, 32 })
            gridBox.addItem (juce::String (size) + " px", size);

        for (auto* c : std::initializer_list<juce::Component*> { &zoomBox, &viewBox, &gridBox, &showLeft, &showBottom,
                                                                  &startParams, &startMods, &rememberSize, &snap, &showGrid })
            addAndMakeVisible (c);

        zoomBox.onChange = [this] { change ([this] (UiOptions& o) { o.zoom = zoomBox.getSelectedId(); }); };
        viewBox.onChange = [this] { change ([this] (UiOptions& o) { o.startView = viewBox.getSelectedId() - 1; }); };
        gridBox.onChange = [this] { change ([this] (UiOptions& o) { o.grid = gridBox.getSelectedId(); }); };

        bind (showLeft,     &UiOptions::showLeft);
        bind (showBottom,   &UiOptions::showBottom);
        bind (startParams,  &UiOptions::startOnParameters);
        bind (startMods,    &UiOptions::startOnModulators);
        bind (rememberSize, &UiOptions::rememberSize);
        bind (snap,         &UiOptions::snap);
        bind (showGrid,     &UiOptions::showGrid);

        show();
    }

    void visibilityChanged() override { show(); }   // the View menu may have changed things

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (14, 10);
        auto line = [&area] { auto r = area.removeFromTop (24); area.removeFromTop (3); return r; };
        auto pair = [&line] (juce::Component& label, juce::Component& box)
        {
            auto r = line();
            label.setBounds (r.removeFromLeft (130));
            box.setBounds (r.removeFromLeft (220));
        };

        viewHeading.setBounds (line());
        pair (zoomLabel, zoomBox);
        showLeft.setBounds (line());
        showBottom.setBounds (line());
        area.removeFromTop (8);

        startHeading.setBounds (line());
        pair (viewLabel, viewBox);
        startParams.setBounds (line());
        startMods.setBounds (line());
        rememberSize.setBounds (line());
        area.removeFromTop (8);

        panelHeading.setBounds (line());
        pair (gridLabel, gridBox);
        snap.setBounds (line());
        showGrid.setBounds (line());
    }

private:
    void bind (juce::ToggleButton& button, bool UiOptions::* member)
    {
        button.onClick = [this, &button, member] { change ([&button, member] (UiOptions& o) { o.*member = button.getToggleState(); }); };
        bound.emplace_back (&button, member);
    }

    template <typename Change>
    void change (Change&& apply)
    {
        UiOptions::update (proc.getUiFile(), apply);
        sharedTheme->optionsChanged.sendChangeMessage();
    }

    void show()
    {
        const auto o = UiOptions::load (proc.getUiFile());
        zoomBox.setSelectedId (o.zoom, juce::dontSendNotification);
        viewBox.setSelectedId (o.startView + 1, juce::dontSendNotification);
        gridBox.setSelectedId (o.grid, juce::dontSendNotification);

        for (auto& [button, member] : bound)
            button->setToggleState (o.*member, juce::dontSendNotification);
    }

    juce::SharedResourcePointer<theme::Shared> sharedTheme;
    UltrapatcherProcessor& proc;
    juce::Label viewHeading { {}, "Window" }, startHeading { {}, "When the window opens" }, panelHeading { {}, "Panel editor" };
    juce::Label zoomLabel { {}, "Zoom" }, viewLabel { {}, "Show" }, gridLabel { {}, "Grid size" };
    juce::ComboBox zoomBox, viewBox, gridBox;
    juce::ToggleButton showLeft { "Show the plugin and parameter list" }, showBottom { "Show the macros and modulators" },
                       startParams { "Start on the Parameters list" }, startMods { "Start on Modulators" },
                       rememberSize { "Remember the window size" }, snap { "Snap controls to the grid" },
                       showGrid { "Show grid dots" };
    std::vector<std::pair<juce::ToggleButton*, bool UiOptions::*>> bound;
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
        tabs->addTab ("Options", theme::pal().face, new OptionsPage (p), true);
        tabs->addTab ("Mappings", theme::pal().face, new MappingsPage (p), true);
        tabs->addTab ("Keybinds", theme::pal().face, new KeybindsPage (p), true);
        tabs->addTab ("Themes", theme::pal().face, new ThemesPage (p), true);
        tabs->addTab ("Colours", theme::pal().face, new TweaksPage (p), true);
        tabs->setSize (580, 660);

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
// Files and folders that look like a plugin of a format this build hosts.
static bool isPluginPath (const juce::String& path)
{
    const auto trimmed = path.trimCharactersAtEnd ("/\\");

    for (const char* extension : { ".vst3", ".clap", ".lv2", ".component", ".so" })
        if (trimmed.endsWithIgnoreCase (extension))
            return true;

    return false;
}

UltrapatcherEditor::UltrapatcherEditor (UltrapatcherProcessor& p)
    : proc (p), canvas (p), rackView (p), surface (p), paramBrowser (p), modPanel (p), panelView (p)
{
    NodeFrame::sizeStore() = &proc.nodeWindowSizes;
    sharedTheme->load (proc.getThemeFile(), proc.getThemeFolder());
    options = UiOptions::load (proc.getUiFile());
    keys::Bindings::get().load (proc.getUiFile());
    canvas.setCleanWires (options.cleanWires);
    sharedTheme->presetThemeEdited.addChangeListener (this);
    applyPresetTheme();

    for (auto* c : std::initializer_list<juce::Component*> { &patcherButton, &rackButton, &panelButton, &panelView, &scanButton, &addButton,
                                                              &removeButton, &openButton, &bypassButton, &pinButton,
                                                              &nodeButton, &undoButton, &redoButton, &historyButton, &presetPrev, &presetNameButton, &presetNext,
                                                              &presetSave, &presetMenuButton, &libraryButton, &settingsButton, &updateButton, &searchBox, &filterButton, &listBox, &statusLabel,
                                                              &canvasView, &rackView, &surface, &modPanel, &paramBrowser,
                                                              &pluginsTab, &paramsTab, &surfaceTab, &modsTab,
                                                              &viewButton, &leftSplitter, &bottomSplitter })
        addAndMakeVisible (c);

    viewButton.onClick = [this] { showViewMenu(); };
    interfaceExit.setTooltip ("Leave interface mode (Esc or F11)");
    interfaceExit.onClick = [this] { setInterfaceMode (false); };
    addChildComponent (interfaceExit);
    undoButton.onClick = [this] { proc.undo(); };
    redoButton.onClick = [this] { proc.redo(); };
    historyButton.onClick = [this] { showHistoryMenu(); };
    setWantsKeyboardFocus (true);
    updateButtonStyles (options.buttonStyle);

    leftSplitter.onStart = [this] { dragStartSize = options.leftWidth; };
    leftSplitter.onDrag = [this] (int distance)
    {
        options.leftWidth = juce::jlimit (220, 480, dragStartSize + distance);
        resized();
        repaint();
    };
    leftSplitter.onEnd = [this]
    {
        const int width = options.leftWidth;
        changeOptions ([width] (UiOptions& o) { o.leftWidth = width; });
    };

    bottomSplitter.onStart = [this] { dragStartSize = surface.getHeight(); };
    bottomSplitter.onDrag = [this] (int distance)
    {
        options.bottomHeight = juce::jlimit (180, 420, dragStartSize - distance);
        resized();
    };
    bottomSplitter.onEnd = [this]
    {
        const int height = options.bottomHeight;
        changeOptions ([height] (UiOptions& o) { o.bottomHeight = height; });
    };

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
    libraryButton.onClick  = [this] { openLibrary(); };
    updateButton.onClick   = [this] { openUpdates(); };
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
    filterButton.onClick = [this] { showFilterMenu(); };
    filterButton.setTooltip ("Filter the list by kind, format and category");

    listBox.setRowHeight (36);
    listBox.setOutlineThickness (1);

    statusLabel.setJustificationType (juce::Justification::centredLeft);
    statusLabel.setMinimumHorizontalScale (1.0f);

    canvasView.setViewedComponent (&canvas, false);
    canvasView.setScrollBarsShown (true, true);
    canvasView.setScrollBarThickness (12);
    canvasView.onScrolled = [this] (juce::Point<int> where) { proc.setPatchScroll (where); };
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
    sharedTheme->optionsChanged.addChangeListener (this);

    setSize (options.width, options.height);
    startTimerHz (4);

    if (options.startView != UiOptions::asSaved)
        proc.setPanelViewActive (options.startView == UiOptions::panelView);

    showingPanel = proc.isPanelViewActive();
    showLeftTab (options.startOnParameters);
    showBottomTab (options.startOnModulators);
    refresh();
    sendLookAndFeelChange();   // lets every child pick up the theme's colours

    {
        juce::Component::SafePointer<UltrapatcherEditor> safe (this);
        checkForUpdateAtStart (proc, [safe] { if (safe != nullptr) safe->openUpdates(); });
    }
}

void UltrapatcherEditor::lookAndFeelChanged()
{
    presetSave.setColour (juce::TextButton::buttonOnColourId, theme::pal().selection);
    presetSave.setColour (juce::TextButton::textColourOnId, theme::pal().selectionText);
    theme::refreshEditor (searchBox, "Search plugins, kinds, categories...");
    updateStatus();
    repaint();
}

UltrapatcherEditor::~UltrapatcherEditor()
{
    if (NodeFrame::sizeStore() == &proc.nodeWindowSizes)
        NodeFrame::sizeStore() = nullptr;

    proc.removeChangeListener (this);
    proc.knownPlugins.removeChangeListener (this);
    sharedTheme->optionsChanged.removeChangeListener (this);
    sharedTheme->presetThemeEdited.removeChangeListener (this);
    overlay.reset();
    panelView.releasePluginGuis (0);
    pluginWindows.clear();   // hosted editors must die before anything else
    settingsWindow.reset();
    libraryWindow.reset();
    updateWindow.reset();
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
    g.drawText ("Drop a plugin to add it", message, juce::Justification::centred);
}

void UltrapatcherEditor::resized()
{
    if (interfaceMode)
    {
        panelView.setBounds (getLocalBounds().reduced (6));
        interfaceExit.setBounds (getLocalBounds().removeFromTop (22).removeFromRight (48).reduced (2));
        interfaceExit.toFront (false);
        return;
    }

    auto area = getLocalBounds().reduced (10);

    auto bar = area.removeFromTop (30);

    // Icons and text take more room than text alone. When the bar is too narrow,
    // the less used buttons (drop 1 is the first to go) show only their icon, and
    // then all of them do. View > Buttons keeps the choice itself.
    struct Slot { ToolButton* button; int textWidth; int gapAfter; int drop; };
    const std::vector<Slot> barLeft { { &patcherButton, 70, 4, 0 }, { &rackButton, 52, 4, 0 }, { &panelButton, 56, 18, 0 },
                                      { &scanButton, 60, 6, 6 }, { &addButton, 50, 6, 5 }, { &removeButton, 70, 6, 3 },
                                      { &openButton, 56, 6, 2 }, { &bypassButton, 66, 6, 4 }, { &pinButton, 44, 6, 1 },
                                      { &nodeButton, 84, 14, 0 }, { &undoButton, 0, 2, 0 }, { &redoButton, 0, 2, 0 },
                                      { &historyButton, 0, 0, 0 } };
    const std::vector<Slot> barRight { { &libraryButton, 70, 4, 1 }, { &settingsButton, 74, 4, 0 }, { &updateButton, 0, 4, 0 }, { &viewButton, 50, 0, 0 } };

    updateButtonStyles (options.buttonStyle);

    auto measure = [&] (int dropCount, bool allIcons)
    {
        int total = 0;

        for (const auto& group : { barLeft, barRight })
            for (const auto& slot : group)
            {
                if (slot.textWidth > 0)
                    slot.button->setStyle (allIcons || (slot.drop > 0 && slot.drop <= dropCount && options.buttonStyle == ToolButton::iconAndText)
                                               ? (int) ToolButton::iconOnly : options.buttonStyle);

                total += (slot.textWidth == 0 ? 30 : slot.button->widthFor (slot.textWidth)) + slot.gapAfter;
            }

        saveButtonWidth = allIcons ? 30 : options.buttonStyle == ToolButton::iconAndText ? 48 + 24
                                         : options.buttonStyle == ToolButton::iconOnly ? 30 : 48;
        return total + 16 + 10 + 26 + 26 + 4 * 4 + saveButtonWidth + 28 + 90;   // and room for a preset name
    };

    {
        int dropCount = 0;

        while (dropCount <= 6 && measure (dropCount, false) > bar.getWidth() && options.buttonStyle == ToolButton::iconAndText)
            ++dropCount;

        if (dropCount > 6)
            measure (0, true);
        else
            measure (dropCount, false);
    }

    presetSave.setStyle (saveButtonWidth == 30 ? (int) ToolButton::iconOnly : options.buttonStyle);

    for (const auto& slot : barRight)
    {
        slot.button->setBounds (bar.removeFromRight (slot.textWidth == 0 ? 30 : slot.button->widthFor (slot.textWidth)));
        bar.removeFromRight (slot.gapAfter);
    }

    for (const auto& slot : barLeft)
    {
        slot.button->setBounds (bar.removeFromLeft (slot.textWidth == 0 ? 30 : slot.button->widthFor (slot.textWidth)));
        bar.removeFromLeft (slot.gapAfter);
    }

    // The preset controls take whatever room is left between New node and Settings.
    bar.removeFromLeft (16);
    bar.removeFromRight (10);
    const int presetFixed = 26 + 26 + saveButtonWidth + 28 + 4 * 4;
    const int nameWidth = juce::jlimit (40, 200, bar.getWidth() - presetFixed);
    presetPrev.setBounds (bar.removeFromLeft (26));             bar.removeFromLeft (4);
    presetNameButton.setBounds (bar.removeFromLeft (nameWidth)); bar.removeFromLeft (4);
    presetNext.setBounds (bar.removeFromLeft (26));             bar.removeFromLeft (4);
    presetSave.setBounds (bar.removeFromLeft (saveButtonWidth)); bar.removeFromLeft (4);
    presetMenuButton.setBounds (bar.removeFromLeft (28));

    area.removeFromTop (8);

    // Playing the front panel gives it the whole window.
    if (showingPanel && ! panelView.isEditing())
    {
        panelView.setBounds (area);
        return;
    }

    auto left = area.removeFromLeft (options.showLeft ? options.leftWidth : 0);

    if (options.showLeft)
        leftSplitter.setBounds (area.removeFromLeft (8));

    auto tabs = left.removeFromTop (26);
    pluginsTab.setBounds (tabs.removeFromLeft (tabs.getWidth() / 2 - 2));
    tabs.removeFromLeft (4);
    paramsTab.setBounds (tabs);
    left.removeFromTop (8);

    if (errorStrip)
        statusLabel.setBounds (getLocalBounds().removeFromBottom (36).reduced (8, 0));
    else
        statusLabel.setBounds (left.removeFromBottom (44));
    left.removeFromBottom (6);
    paramBrowser.setBounds (left);

    {
        auto searchRow = left.removeFromTop (28);
        filterButton.setBounds (searchRow.removeFromRight (64));
        searchRow.removeFromRight (4);
        searchBox.setBounds (searchRow);
    }
    left.removeFromTop (8);
    listBox.setBounds (left.reduced (2));

    if (showingPanel)
    {
        panelView.setBounds (area);   // designing: the Parameters list stays on the left to drag from
        return;
    }

    // the canvas keeps at least 200 pixels however tall the bottom pane is set
    const int bottom = options.showBottom ? juce::jlimit (180, juce::jmax (180, area.getHeight() - 236), options.bottomHeight) : 0;
    auto bottomTabs = area.removeFromBottom (options.showBottom ? 24 + 4 + bottom : 0);
    auto tabRow = bottomTabs.removeFromTop (24);
    surfaceTab.setBounds (tabRow.removeFromLeft (96));
    tabRow.removeFromLeft (4);
    modsTab.setBounds (tabRow.removeFromLeft (110));
    bottomTabs.removeFromTop (4);
    surface.setBounds (bottomTabs);
    modPanel.setBounds (bottomTabs);

    if (options.showBottom)
        bottomSplitter.setBounds (area.removeFromBottom (8));

    canvasView.setBounds (area);
    canvas.fitToContent();
    rackView.setBounds (area);
}

void UltrapatcherEditor::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showContextMenu();
}

//==============================================================================
// Drag and drop: any plugin dropped on the window is added to the patch.
bool UltrapatcherEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (isPluginPath (f))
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
        if (isPluginPath (f))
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
    const auto info = kinds::classify (d);
    g.drawText (d.pluginFormatName + "  |  " + kinds::kindName (info.kind) + "  |  " + info.category
                    + (info.sidechain ? "  |  sidechain" : "") + (info.multiOut ? "  |  multi-out" : "")
                    + "  |  " + d.manufacturerName,
                area, juce::Justification::topLeft, true);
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
    if (source == &sharedTheme->optionsChanged)
    {
        applyOptions();
        return;
    }

    if (source == &sharedTheme->presetThemeEdited)
    {
        if (sharedTheme->isShowingPresetTheme())
            storePresetTheme();   // edits to a preset's theme belong to that preset

        return;
    }

    if (source == &proc && proc.getPresetThemeRevision() != shownThemeRevision)
        applyPresetTheme();

    if (source == &proc && proc.getMissingRevision() != shownMissingRevision)
        showMissingPlugins();

    // A node is about to be removed: destroy its plugin window first.
    if (source == &proc && proc.isStructureChanging())
    {
        const auto uid = proc.getChangingUid();

        panelView.releasePluginGuis ((unsigned int) uid);
        rackView.releaseRows();   // rows hold parameter attachments into nodes about to be destroyed

        if (uid == 0)
            pluginWindows.clear();
        else
            pluginWindows.erase (uid);

        return;
    }

    refresh();
}

// The preset's own theme, when it has one and the user allows it.
void UltrapatcherEditor::applyPresetTheme()
{
    shownThemeRevision = proc.getPresetThemeRevision();
    theme::Shared::PresetTheme t;

    if (auto stored = proc.getPresetTheme())
    {
        juce::XmlElement wrapper ("preset");
        wrapper.addChildElement (new juce::XmlElement (*stored));
        t = theme::Shared::PresetTheme::fromXml (wrapper);
    }

    sharedTheme->showPresetTheme (t);
}

// Puts the theme being shown into the preset, so saving keeps it.
void UltrapatcherEditor::storePresetTheme()
{
    juce::XmlElement wrapper ("preset");
    sharedTheme->snapshot().toXml (wrapper);

    if (auto* e = wrapper.getChildElement (0))
        proc.setPresetTheme (std::make_shared<juce::XmlElement> (*e));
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

void UltrapatcherEditor::showFilterMenu()
{
    juce::PopupMenu m;
    const auto set = [this] (std::function<void (kinds::Filter&)> f)
    {
        f (pluginFilter);
        filterButton.setButtonText (pluginFilter.active() ? "Filter *" : "Filter");
        applyFilter();
    };

    m.addSectionHeader ("Kind");
    m.addItem ("Any kind", true, pluginFilter.kind < 0, [=] { set ([] (kinds::Filter& f) { f.kind = -1; }); });
    for (int k = 0; k < 3; ++k)
        m.addItem (juce::String (kinds::kindName ((kinds::Kind) k)) + (k == 0 ? "s" : k == 1 ? "s" : "s"), true, pluginFilter.kind == k,
                   [=] { set ([k] (kinds::Filter& f) { f.kind = k; }); });
    m.addItem ("Sidechain effects only", true, pluginFilter.sidechainOnly,
               [=] { set ([] (kinds::Filter& f) { f.sidechainOnly = ! f.sidechainOnly; }); });

    m.addSectionHeader ("Format");
    m.addItem ("Any format", true, pluginFilter.format.isEmpty(), [=] { set ([] (kinds::Filter& f) { f.format = {}; }); });
    juce::StringArray formats;
    for (const auto& d : allTypes) formats.addIfNotAlreadyThere (d.pluginFormatName);
    formats.sort (true);
    for (const auto& fmt : formats)
        m.addItem (fmt, true, pluginFilter.format == fmt, [=] { set ([fmt] (kinds::Filter& f) { f.format = fmt; }); });

    juce::PopupMenu cats;
    cats.addItem ("Any category", true, pluginFilter.category.isEmpty(), [=] { set ([] (kinds::Filter& f) { f.category = {}; }); });
    for (const auto& cat : kinds::categoryNames())
        cats.addItem (cat, true, pluginFilter.category == cat, [=] { set ([cat] (kinds::Filter& f) { f.category = cat; }); });
    m.addSubMenu ("Category", cats);

    m.addSeparator();
    m.addItem ("Clear filters", pluginFilter.active(), false, [=] { set ([] (kinds::Filter& f) { f = {}; }); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&filterButton));
}

// Live filter: every search term must hit the name, manufacturer or format.
void UltrapatcherEditor::applyFilter()
{
    const auto selectedId = getSelectedIdentifier();
    const auto terms = splitSearchTerms (searchBox.getText());

    shownTypes.clear();

    for (const auto& d : allTypes)
        if (pluginFilter.accepts (d) && kinds::matchesSearch (d, terms))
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
    const bool filtering = searchBox.getText().trim().isNotEmpty() || pluginFilter.active();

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
            if (! info.isIO && info.subtitle != "Chain mixer" && info.subtitle != "Rack master")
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

    // with the list hidden, errors still need somewhere to show
    const bool leftShown = listBox.isVisible() || paramBrowser.isVisible();
    const bool strip = isError && ! leftShown;
    statusLabel.setVisible (leftShown || strip);

    if (strip != errorStrip)
    {
        errorStrip = strip;
        resized();
    }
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

    // Serial runs become chains and everything keeps its settings and mappings. Only a patch with
    // parts that cannot be arranged as chains needs a word first.
    if (const auto plan = proc.planRack(); newMode == RackMode::rack && ! plan.unplaced.empty())
    {
        juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);
        juce::StringArray names;

        for (auto uid : plan.unplaced)
            names.add (proc.getNodeName (uid));

        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::QuestionIcon,
            "Switch to Rack mode?",
            "Serial runs of plugins become chains. These do not fit a chain (they branch, merge into other "
            "plugins, or have no route from the Input), so they go bypassed into a chain called Unplaced:\n\n"
            + names.joinIntoString (", ") + "\n\nSwitching back to Patcher mode keeps everything.",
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
    fileChooser = std::make_unique<juce::FileChooser> ("Select a plugin", juce::File(), "*.vst3;*.clap;*.lv2;*.component;*.so");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    // Plugins are single files on some platforms and folder bundles on others.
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
    menu.addItem (6, "Add mixer");
    menu.addItem (7, "Add keyboard");
    menu.addSeparator();
    menu.addItem (8, "Tidy nodes (Ctrl+T)", proc.getMode() == RackMode::patcher && ! showingPanel);
    menu.addSeparator();
    menu.addSubMenu ("Modules", modulesMenu());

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
        else if (result == 6) safeThis->proc.addBuiltIn ("mixer");
        else if (result == 7) safeThis->proc.addBuiltIn ("keyboard");
        else if (result == 8) safeThis->canvas.tidyNodes();
        else if (result >= 100) safeThis->addModule (result - 100);
    });
}

// A nested rack or patch is a node like any plugin: it can be cabled, bypassed,
// opened in its own window, and its knobs mapped from the Surface.
void UltrapatcherEditor::showNewNodeMenu()
{
    juce::PopupMenu menu;
    menu.addItem (3, "Mixer");
    menu.addItem (4, "Keyboard");
    menu.addSubMenu ("Modules", modulesMenu());

    {
        juce::PopupMenu mine;
        const auto files = proc.getModulesFolder().findChildFiles (juce::File::findFiles, false, "*.upmodule");
        juce::Component::SafePointer<UltrapatcherEditor> safe (this);

        for (const auto& f : files)
            mine.addItem (f.getFileNameWithoutExtension(), [safe, f] { if (safe != nullptr) safe->proc.addSavedModule (f); });

        if (files.isEmpty())
            mine.addItem ("(none saved: group nodes, then Save as module)", false, false, nullptr);

        menu.addSubMenu ("My modules", mine);
    }

    menu.addSeparator();
    menu.addItem (1, "Rack node");
    menu.addItem (2, "Patcher node");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&nodeButton), [safeThis] (int result)
    {
        if (safeThis == nullptr)
            return;

        if (result == 1)      safeThis->proc.addContainer (RackMode::rack);
        else if (result == 2) safeThis->proc.addContainer (RackMode::patcher);
        else if (result == 3) safeThis->proc.addBuiltIn ("mixer");
        else if (result == 4) safeThis->proc.addBuiltIn ("keyboard");
        else if (result >= 100) safeThis->addModule (result - 100);
    });
}

// The native modules, by family: small nodes to build bigger ones from.
juce::PopupMenu UltrapatcherEditor::modulesMenu()
{
    juce::PopupMenu menu;
    juce::String family;
    juce::PopupMenu current;

    for (int t = 0; t < ModuleProcessor::numTypes; ++t)
    {
        const auto& info = ModuleProcessor::info ((ModuleProcessor::Type) t);

        if (family != info.family)
        {
            if (family.isNotEmpty())
                menu.addSubMenu (family, current);

            family = info.family;
            current = juce::PopupMenu();
        }

        current.addItem (100 + t, info.name);
    }

    menu.addSubMenu (family, current);

    {
        // Made of the small modules above: open one to see how it is built.
        juce::PopupMenu made;
        int count = 0;
        const auto* list = ModuleProcessor::composites (count);

        for (int i = 0; i < count; ++i)
            made.addItem (1000 + i, list[i].name);

        menu.addSubMenu ("Effects built from modules", made);
    }

    return menu;
}

void UltrapatcherEditor::addModule (int type)
{
    if (type >= 900)
    {
        proc.addFactoryModule (type - 900);
        return;
    }

    proc.addBuiltIn ("mod." + juce::String (ModuleProcessor::info ((ModuleProcessor::Type) type).id));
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

void UltrapatcherEditor::openLibrary (const juce::String& search)
{
    if (libraryWindow != nullptr)
    {
        if (search.isEmpty())
        {
            libraryWindow->toFront (true);
            return;
        }

        libraryWindow.reset();   // reopened below, so it shows what was asked for
    }

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    libraryWindow = openLibraryWindow (proc, [safeThis]
    {
        juce::MessageManager::callAsync ([safeThis]
        {
            if (safeThis != nullptr)
                safeThis->libraryWindow.reset();
        });
    }, search);
}

void UltrapatcherEditor::openUpdates()
{
    if (updateWindow != nullptr)
    {
        updateWindow->toFront (true);
        return;
    }

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    updateWindow = openUpdateWindow (proc, [safeThis]
    {
        juce::MessageManager::callAsync ([safeThis]
        {
            if (safeThis != nullptr)
                safeThis->updateWindow.reset();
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

    if (hostedProcessor == nullptr)
        return;

    panelView.releasePluginGuis ((unsigned int) uid);   // a plugin has one editor: the panel gets it back when this window closes

    // A plugin without a window of its own (LADSPA, MIDI tools) gets its parameters as sliders.
    auto* hostedEditor = hostedProcessor->hasEditor() ? hostedProcessor->createEditorAndMakeActive()
                                                       : new juce::GenericAudioProcessorEditor (*hostedProcessor);

    if (hostedEditor == nullptr)
        return;

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    auto* frame = new NodeFrame (proc, uid, hostedEditor, proc.isParameterStripShown());

    pluginWindows[uid] = std::make_unique<HostedPluginWindow> (frame, proc.getNodeName (uid),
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

void UltrapatcherEditor::applyOptions()
{
    options = UiOptions::load (proc.getUiFile());
    canvas.setCleanWires (options.cleanWires);
    panelView.applyOptions();
    updateVisibility();
    resized();
}

// Saves a change and tells every open editor, this one included.
void UltrapatcherEditor::changeOptions (std::function<void (UiOptions&)> change)
{
    UiOptions::update (proc.getUiFile(), change);
    sharedTheme->optionsChanged.sendChangeMessage();
}

void UltrapatcherEditor::showViewMenu()
{
    juce::PopupMenu menu, zoomMenu;
    juce::Component::SafePointer<UltrapatcherEditor> safe (this);

    auto item = [safe] (juce::PopupMenu& m, const juce::String& name, bool ticked, std::function<void (UiOptions&)> change)
    {
        m.addItem (name, true, ticked, [safe, change]
        {
            if (safe != nullptr)
                safe->changeOptions (change);
        });
    };

    item (menu, "Plugin and parameter list", options.showLeft, [] (UiOptions& o) { o.showLeft = ! o.showLeft; });
    menu.addItem ("Interface mode (F11)", true, interfaceMode, [safe] { if (safe != nullptr) safe->setInterfaceMode (! safe->interfaceMode); });
    item (menu, "Macros and modulators", options.showBottom, [] (UiOptions& o) { o.showBottom = ! o.showBottom; });

    for (int percent : { 75, 90, 100, 110, 125, 150, 175, 200 })
        item (zoomMenu, juce::String (percent) + "%", options.zoom == percent, [percent] (UiOptions& o) { o.zoom = percent; });

    menu.addSubMenu ("Zoom", zoomMenu);

    item (menu, "Clean wires in the patcher", options.cleanWires, [] (UiOptions& o) { o.cleanWires = ! o.cleanWires; });
    menu.addItem ("Tidy patcher nodes (Ctrl+T)", true, false, [safe] { if (safe != nullptr) safe->canvas.tidyNodes(); });
    menu.addItem ("Use preset themes", true, sharedTheme->getUsePresetTheme(), [safe]
    {
        if (safe == nullptr)
            return;

        theme::Shared::PresetTheme t;

        if (auto stored = safe->proc.getPresetTheme())
        {
            juce::XmlElement wrapper ("preset");
            wrapper.addChildElement (new juce::XmlElement (*stored));
            t = theme::Shared::PresetTheme::fromXml (wrapper);
        }

        safe->sharedTheme->setUsePresetTheme (! safe->sharedTheme->getUsePresetTheme(), t);
    });

    juce::PopupMenu buttonMenu;
    item (buttonMenu, "Icons and text", options.buttonStyle == 0, [] (UiOptions& o) { o.buttonStyle = 0; });
    item (buttonMenu, "Icons only",     options.buttonStyle == 1, [] (UiOptions& o) { o.buttonStyle = 1; });
    item (buttonMenu, "Text only",      options.buttonStyle == 2, [] (UiOptions& o) { o.buttonStyle = 2; });
    menu.addSubMenu ("Buttons", buttonMenu);
    menu.addSeparator();
    item (menu, "Reset layout", false, [] (UiOptions& o)
    {
        const UiOptions fresh;
        o.zoom = fresh.zoom;
        o.leftWidth = fresh.leftWidth;
        o.bottomHeight = fresh.bottomHeight;
        o.showLeft = o.showBottom = true;
        o.buttonStyle = fresh.buttonStyle;
    });

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&viewButton));
}

void UltrapatcherEditor::updateVisibility()
{
    const bool rack = proc.getMode() == RackMode::rack;
    const bool playing = showingPanel && ! panelView.isEditing();
    const bool showLeft = ! playing && options.showLeft && ! interfaceMode;
    const bool patchView = ! showingPanel;
    const bool showBottom = patchView && options.showBottom;

    for (auto* c : std::initializer_list<juce::Component*> { &patcherButton, &rackButton, &panelButton, &scanButton, &addButton, &removeButton, &openButton,
                                                              &bypassButton, &pinButton, &nodeButton, &undoButton, &redoButton, &historyButton, &presetPrev,
                                                              &presetNameButton, &presetNext, &presetSave, &presetMenuButton, &libraryButton, &settingsButton,
                                                              &updateButton, &viewButton, &statusLabel })
        c->setVisible (! interfaceMode);

    interfaceExit.setVisible (interfaceMode);

    canvasView.setVisible (patchView && ! rack);
    rackView.setVisible (patchView && rack);
    panelView.setVisible (showingPanel);

    pluginsTab.setVisible (showLeft);
    paramsTab.setVisible (showLeft);
    searchBox.setVisible (showLeft && ! showingParameters);
    filterButton.setVisible (showLeft && ! showingParameters);
    listBox.setVisible (showLeft && ! showingParameters);
    paramBrowser.setVisible (showLeft && showingParameters);

    surfaceTab.setVisible (showBottom);
    modsTab.setVisible (showBottom);
    surface.setVisible (showBottom && ! showingModulators);
    modPanel.setVisible (showBottom && showingModulators);
    leftSplitter.setVisible (showLeft);
    bottomSplitter.setVisible (showBottom);

    patcherButton.setToggleState (patchView && ! rack, juce::dontSendNotification);
    rackButton.setToggleState (patchView && rack, juce::dontSendNotification);
    panelButton.setToggleState (showingPanel, juce::dontSendNotification);

    pluginsTab.setToggleState (! showingParameters, juce::dontSendNotification);
    paramsTab.setToggleState (showingParameters, juce::dontSendNotification);
    surfaceTab.setToggleState (! showingModulators, juce::dontSendNotification);
    modsTab.setToggleState (showingModulators, juce::dontSendNotification);
    repaint();   // the plugin list's frame
    updateStatus();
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

    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());
    historyButton.setEnabled (true);
}

void UltrapatcherEditor::updateButtonStyles (int style)
{
    for (auto* b : { &patcherButton, &rackButton, &panelButton, &scanButton, &addButton, &removeButton, &openButton,
                     &bypassButton, &pinButton, &nodeButton, &presetSave, &libraryButton, &settingsButton, &viewButton })
        b->setStyle (style);

    updateButton.setStyle (ToolButton::iconOnly);

    for (auto* b : { &undoButton, &redoButton, &historyButton, &presetPrev, &presetNext, &presetMenuButton })
        b->setStyle (ToolButton::iconOnly);

    for (auto* b : { &pluginsTab, &paramsTab, &surfaceTab, &modsTab })
        b->setStyle (style == ToolButton::textOnly ? ToolButton::textOnly : ToolButton::iconAndText);
}

void UltrapatcherEditor::showHistoryMenu()
{
    juce::PopupMenu menu;
    juce::Component::SafePointer<UltrapatcherEditor> safe (this);
    const auto redo = proc.getRedoLabels();
    const auto undo = proc.getUndoLabels();

    // oldest at the top, the present in the middle
    for (int i = redo.size() - 1; i >= 0; --i)
    {
        const int steps = i + 1;
        menu.addItem ("Redo: " + redo[i], [safe, steps] { if (safe != nullptr) safe->proc.redoSteps (steps); });
    }

    menu.addItem ("Now", false, true, nullptr);

    for (int i = 0; i < undo.size() && i < 30; ++i)
    {
        const int steps = i + 1;
        menu.addItem ("Undo: " + undo[i], [safe, steps] { if (safe != nullptr) safe->proc.undoSteps (steps); });
    }

    if (undo.size() > 30)
        menu.addItem ("(" + juce::String (undo.size() - 30) + " older steps)", false, false, nullptr);

    menu.addSeparator();

    for (int w = 0; w < 2; ++w)
    {
        const juce::String name (w == 0 ? "A" : "B");
        menu.addItem ("Save snapshot " + name, [safe, w] { if (safe != nullptr) safe->proc.captureSnapshot (w); });
        menu.addItem ("Recall snapshot " + name, proc.hasSnapshot (w), false, [safe, w] { if (safe != nullptr) safe->proc.recallSnapshot (w); });
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&historyButton));
}

void UltrapatcherEditor::setInterfaceMode (bool on)
{
    if (interfaceMode == on)
        return;

    interfaceMode = on;

    if (on)
    {
        panelView.setEditing (false);
        showPanelView (true);
    }

    updateVisibility();
    resized();
    repaint();
    grabKeyboardFocus();
}

bool UltrapatcherEditor::keyPressed (const juce::KeyPress& key)
{
    const auto& kb = keys::Bindings::get();

    if (kb.matches ("interface", key))
    {
        setInterfaceMode (! interfaceMode);
        return true;
    }

    if (interfaceMode && key == juce::KeyPress::escapeKey)
    {
        setInterfaceMode (false);
        return true;
    }

    if (kb.matches ("undo", key))                            { proc.undo(); return true; }
    if (kb.matches ("redo", key) || kb.matches ("redoAlt", key)) { proc.redo(); return true; }

    return false;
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
    menu.addSeparator();
    menu.addItem (8, "Export bundle to share...");
    menu.addItem (9, "Import bundle...");
    menu.addSeparator();
    menu.addItem (10, proc.isRecording() ? "Stop recording the output" : "Record the output to a WAV file...");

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
            case 8: self.exportBundleDialog(); break;
            case 9: self.importBundleDialog(); break;
            case 10:
                if (self.proc.isRecording())
                {
                    self.proc.stopRecording();
                    self.proc.getRecordingFile().revealToUser();
                }
                else
                {
                    auto chooser = std::make_shared<juce::FileChooser> ("Record the output to...", self.proc.getPresetFolder().getChildFile ("recording.wav"), "*.wav");
                    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                                          [safeThis, chooser] (const juce::FileChooser& fc)
                    {
                        if (safeThis != nullptr && fc.getResult() != juce::File())
                            safeThis->proc.startRecording (fc.getResult().withFileExtension ("wav"));
                    });
                }
                break;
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
    storePresetTheme();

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
    fileChooser = std::make_unique<juce::FileChooser> ("Open a preset", proc.getPresetFolder(), "*.upatch;*.upbundle");

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis] (const juce::FileChooser& fc)
                              {
                                  const auto result = fc.getResult();

                                  if (safeThis == nullptr || ! result.existsAsFile())
                                      return;

                                  if (result.hasFileExtension ("upbundle"))
                                      safeThis->importBundleFile (result);
                                  else
                                      safeThis->loadPresetFile (result);
                              });
}

// A bundle is a preset with what it needs to work on another computer: its theme, and a list of its plugins.
void UltrapatcherEditor::exportBundleDialog()
{
    const auto name = proc.getPresetName().isNotEmpty() ? proc.getPresetName() : juce::String ("Untitled");
    fileChooser = std::make_unique<juce::FileChooser> ("Export a bundle to share", proc.getPresetFolder().getChildFile (name + ".upbundle"), "*.upbundle");
    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safeThis] (const juce::FileChooser& fc)
                              {
                                  auto result = fc.getResult();

                                  if (safeThis == nullptr || result == juce::File())
                                      return;

                                  safeThis->storePresetTheme();
                                  juce::String error;

                                  if (! safeThis->proc.exportBundle (result.withFileExtension ("upbundle"), error))
                                      juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", error, "OK", safeThis.getComponent());
                              });
}

void UltrapatcherEditor::importBundleDialog()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Import a bundle", juce::File(), "*.upbundle");
    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safeThis] (const juce::FileChooser& fc)
                              {
                                  const auto result = fc.getResult();

                                  if (safeThis != nullptr && result.existsAsFile())
                                      safeThis->importBundleFile (result);
                              });
}

void UltrapatcherEditor::importBundleFile (const juce::File& bundle)
{
    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);

    withUnsavedCheck ([safeThis, bundle]
    {
        if (safeThis == nullptr)
            return;

        juce::String error;
        const auto preset = safeThis->proc.importBundle (bundle, error);

        if (preset == juce::File())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", error, "OK", safeThis.getComponent());
            return;
        }

        safeThis->sharedTheme->reloadThemeFiles (safeThis->proc.getThemeFolder());   // so the bundle's theme can be shown
        safeThis->proc.loadPreset (preset);
    });
}

// Plugins a preset uses that are not installed here: which they are, and a way to find them.
void UltrapatcherEditor::showMissingPlugins()
{
    shownMissingRevision = proc.getMissingRevision();
    const auto missing = proc.getMissingPlugins();

    if (missing.empty())
        return;

    juce::String text = "These plugins are not installed on this computer. They stay in the patch as pass-through placeholders, wires, macros and saved settings included, and come back to life once you install them and open the preset again.\n\n";

    for (const auto& d : missing)
        text << "  " << d.name << (d.manufacturerName.isNotEmpty() ? " - " + d.manufacturerName : juce::String()) << "  (" << d.pluginFormatName << ")\n";

    juce::Component::SafePointer<UltrapatcherEditor> safeThis (this);
    const auto first = missing.front().name;

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::InfoIcon, "Missing plugins", text,
                                        "Find in Library", "Close", this,
                                        juce::ModalCallbackFunction::create ([safeThis, first] (int result)
    {
        if (result == 1 && safeThis != nullptr)
            safeThis->openLibrary (first);
    }));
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

//==============================================================================
UltrapatcherShell::UltrapatcherShell (UltrapatcherProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    editor = std::make_unique<UltrapatcherEditor> (proc);
    addAndMakeVisible (*editor);

    const auto options = UiOptions::load (proc.getUiFile());

    if (options.rememberSize)
    {
        baseWidth = options.width;
        baseHeight = options.height;
    }

    setResizable (true, true);
    applyZoom (options.zoom);
    sharedTheme->optionsChanged.addChangeListener (this);
    sendLookAndFeelChange();
}

UltrapatcherShell::~UltrapatcherShell()
{
    sharedTheme->optionsChanged.removeChangeListener (this);

    UiOptions::update (proc.getUiFile(), [this] (UiOptions& o)
    {
        if (o.rememberSize)
        {
            o.width = baseWidth;
            o.height = baseHeight;
        }
    });
}

void UltrapatcherShell::parentHierarchyChanged()
{
    if (! juce::JUCEApplicationBase::isStandaloneApp())
        return;

    if (auto* window = findParentComponentOfClass<juce::DocumentWindow>())
        window->setTitleBarButtonsRequired (juce::DocumentWindow::minimiseButton | juce::DocumentWindow::maximiseButton
                                            | juce::DocumentWindow::closeButton, false);
}

void UltrapatcherShell::changeListenerCallback (juce::ChangeBroadcaster*)
{
    applyZoom (UiOptions::load (proc.getUiFile()).zoom);
}

void UltrapatcherShell::applyZoom (int percent)
{
    float wanted = (float) percent / 100.0f;

    // never so large that the smallest window would not fit on the screen
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();

    if (wanted > 1.0f && display != nullptr)
        wanted = juce::jmax (1.0f, juce::jmin (wanted, (float) display->userBounds.getWidth() / 1120.0f,
                                               (float) display->userBounds.getHeight() / 580.0f));

    if (ready && juce::approximatelyEqual (wanted, zoom))
        return;

    const int width = baseWidth, height = baseHeight;
    auto scaled = [wanted] (int v) { return juce::roundToInt ((float) v * wanted); };

    ready = false;   // the sizes set here are not the user's
    zoom = wanted;
    setResizeLimits (scaled (1120), scaled (560), scaled (4000), scaled (2400));

    int newWidth = scaled (width), newHeight = scaled (height);

    // zooming in should not push the window off the screen
    if (wanted > 1.0f && display != nullptr)
    {
        newWidth = juce::jmax (scaled (1120), juce::jmin (newWidth, (int) display->userBounds.getWidth()));
        newHeight = juce::jmax (scaled (580), juce::jmin (newHeight, (int) display->userBounds.getHeight()));
    }

    setSize (newWidth, newHeight);
    resized();
    ready = true;
}

void UltrapatcherShell::resized()
{
    if (editor == nullptr)
        return;

    const int width = juce::roundToInt ((float) getWidth() / zoom);
    const int height = juce::roundToInt ((float) getHeight() / zoom);
    editor->setTransform (juce::AffineTransform::scale (zoom));
    editor->setBounds (0, 0, width, height);

    if (ready)
    {
        baseWidth = width;
        baseHeight = height;
    }
}
