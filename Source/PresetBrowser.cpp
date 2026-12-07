#include "PresetBrowser.h"
#include "PluginSearch.h"

PresetBrowser::PresetBrowser (UltrapatcherProcessor& p, Action action)
    : proc (p), onAction (std::move (action)), root (p.getPresetFolder())
{
    for (auto* c : std::initializer_list<juce::Component*> { &searchBox, &listBox, &saveAsButton, &openButton,
                                                              &newButton, &folderButton })
        addAndMakeVisible (c);

    searchBox.setFont (juce::Font (juce::FontOptions (15.0f)));
    searchBox.onTextChange = [this] { rebuild(); };
    searchBox.onEscapeKey  = [this] { searchBox.clear(); };

    listBox.setRowHeight (34);
    listBox.setOutlineThickness (1);

    saveAsButton.onClick = [this] { report ("saveAs"); };
    openButton.onClick   = [this] { report ("open"); };
    newButton.onClick    = [this] { report ("new"); };
    folderButton.onClick = [this] { report ("folder"); };

    all = scanPresets (root);
    rebuild();

    // start on the current preset
    for (int i = 0; i < (int) shown.size(); ++i)
        if (shown[(size_t) i].file == proc.getPresetFile())
            listBox.selectRow (i, false, true);

    setSize (420, 480);
    lookAndFeelChanged();
}

void PresetBrowser::lookAndFeelChanged()
{
    theme::refreshEditor (searchBox, "Search presets...");
}

void PresetBrowser::setSearchText (const juce::String& text)
{
    searchBox.setText (text, false);
    rebuild();
}

void PresetBrowser::rebuild()
{
    const auto terms = splitSearchTerms (searchBox.getText());
    shown.clear();

    for (const auto& e : all)
    {
        bool hit = true;

        for (const auto& term : terms)
            hit = hit && (e.name.containsIgnoreCase (term) || e.folder.containsIgnoreCase (term));

        if (hit)
            shown.push_back (e);
    }

    listBox.updateContent();
    listBox.repaint();
    repaint();
}

void PresetBrowser::report (const juce::String& action, const juce::File& file)
{
    // the popup closes first: most actions open a dialog or replace the patch
    if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
        box->dismiss();

    if (onAction)
        onAction (action, file);
}

void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
    theme::frame (g, listBox);
}

// Over the list, which would otherwise hide the message.
void PresetBrowser::paintOverChildren (juce::Graphics& g)
{
    if (shown.empty())
    {
        g.setColour (theme::pal().text.interpolatedWith (theme::pal().window, 0.35f));
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText (all.empty() ? "No presets yet.\nPress Save in the toolbar to make the first one.\n\n" + root.getFullPathName()
                                      : "Nothing matches that search.",
                          listBox.getBounds().reduced (24), juce::Justification::centred, 6);
    }
}

void PresetBrowser::resized()
{
    auto area = getLocalBounds().reduced (10);
    searchBox.setBounds (area.removeFromTop (28));
    area.removeFromTop (8);

    auto buttons = area.removeFromBottom (28);
    const int w = (buttons.getWidth() - 12) / 4;
    saveAsButton.setBounds (buttons.removeFromLeft (w));  buttons.removeFromLeft (4);
    openButton.setBounds   (buttons.removeFromLeft (w));  buttons.removeFromLeft (4);
    newButton.setBounds    (buttons.removeFromLeft (w));  buttons.removeFromLeft (4);
    folderButton.setBounds (buttons);

    area.removeFromBottom (8);
    listBox.setBounds (area.reduced (2));
}

void PresetBrowser::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size()))
        return;

    const auto& e = shown[(size_t) row];
    const bool current = e.file == proc.getPresetFile();

    if (selected)
        g.fillAll (theme::pal().selection);

    const auto textColour = selected ? theme::pal().selectionText : theme::pal().text;

    auto area = juce::Rectangle<int> (0, 0, width, height).reduced (10, 0);

    if (current)
    {
        g.setColour (theme::readableOn (juce::Colour (0xff46c37b), selected ? theme::pal().selection : theme::pal().window, 2.0f));
        g.fillEllipse ((float) area.getX(), (float) height * 0.5f - 4.0f, 8.0f, 8.0f);
    }

    area.removeFromLeft (16);

    g.setColour (textColour);
    g.setFont (juce::Font (juce::FontOptions (14.5f, current ? juce::Font::bold : juce::Font::plain)));

    if (e.folder.isNotEmpty())
    {
        auto right = area.removeFromRight (juce::jmin (150, area.getWidth() / 2));
        g.drawText (e.name, area, juce::Justification::centredLeft, true);
        g.setColour (textColour.withAlpha (0.7f));
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawText (e.folder, right, juce::Justification::centredRight, true);
    }
    else
    {
        g.drawText (e.name, area, juce::Justification::centredLeft, true);
    }
}

void PresetBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, (int) shown.size()))
        report ("load", shown[(size_t) row].file);
}

void PresetBrowser::returnKeyPressed (int row)
{
    if (juce::isPositiveAndBelow (row, (int) shown.size()))
        report ("load", shown[(size_t) row].file);
}

void PresetBrowser::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() || ! juce::isPositiveAndBelow (row, (int) shown.size()))
        return;

    const auto file = shown[(size_t) row].file;

    juce::PopupMenu menu;
    menu.addItem (1, "Load");
    menu.addItem (2, "Rename...");
    menu.addItem (3, "Delete...");
    menu.addSeparator();
    menu.addItem (4, "Show in file manager");

    juce::Component::SafePointer<PresetBrowser> safeThis (this);

    menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis, file] (int result)
    {
        if (safeThis == nullptr || result == 0)
            return;

        static const char* actions[] = { "", "load", "rename", "delete", "reveal" };
        safeThis->report (actions[result], file);
    });
}
