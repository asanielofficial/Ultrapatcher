#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include "PresetStore.h"

// A list of the presets in the preset folder, with search. Shown in a popup
// from the preset name in the toolbar.
//  - Double-click a preset (or select it and press Return) to load it.
//  - Right-click for rename, delete, or to show it in the file manager.
//  - The buttons along the bottom save, open a file, start a new patch, or
//    show the folder.
// What to do is reported through `onAction` ("load", "rename", "delete",
// "reveal", "saveAs", "open", "new", "folder") so the editor owns the dialogs.
class PresetBrowser : public juce::Component,
                      private juce::ListBoxModel
{
public:
    using Action = std::function<void (const juce::String& action, const juce::File& file)>;

    PresetBrowser (UltrapatcherProcessor&, Action);

    void setSearchText (const juce::String&);
    int getNumShown() const { return (int) shown.size(); }
    int getNumTotal() const { return (int) all.size(); }
    std::vector<PresetEntry> getShown() const { return shown; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void lookAndFeelChanged() override;
    void resized() override;

    // ListBoxModel (public so the list can be driven in tests)
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override;

private:
    void rebuild();
    void toggleFavourite (const PresetEntry&);
    void editTags (const PresetEntry&);
    void report (const juce::String& action, const juce::File& file = {});

    UltrapatcherProcessor& proc;
    Action onAction;
    juce::File root;
    std::vector<PresetEntry> all, shown;

    juce::TextEditor searchBox;
    juce::ListBox listBox { "presets", this };
    juce::TextButton saveAsButton { "Save as..." }, openButton { "Open file..." },
                     newButton { "New" }, folderButton { "Show folder" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetBrowser)
};
