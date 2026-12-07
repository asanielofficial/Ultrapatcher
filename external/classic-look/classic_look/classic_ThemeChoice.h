// The user's theme choice: saving it, applying it and offering it in a menu.
#pragma once

namespace classic
{
struct ThemeChoice
{
    juce::String theme { "bevel" };
    bool darkMode = false;
    juce::String colour { "default" };

    // Same keys as Samplite Explorer and VialLauncher, so saved settings carry over.
    void load (juce::PropertiesFile& f)
    {
        theme    = f.getValue ("theme", theme);
        darkMode = f.getBoolValue ("darkMode", darkMode);
        colour   = f.getValue ("colour", colour);
    }

    // Does not write to disk; call f.saveIfNeeded() when you want that.
    void save (juce::PropertiesFile& f) const
    {
        f.setValue ("theme", theme);
        f.setValue ("darkMode", darkMode);
        f.setValue ("colour", colour);
    }

    bool operator== (const ThemeChoice& o) const { return theme == o.theme && darkMode == o.darkMode && colour == o.colour; }
    bool operator!= (const ThemeChoice& o) const { return ! operator== (o); }
};

// Switches the palette and redraws every open window.
inline void apply (Look& look, const ThemeChoice& choice)
{
    look.applyTheme (choice.theme, choice.darkMode, choice.colour);
    auto& desktop = juce::Desktop::getInstance();
    for (int i = desktop.getNumComponents(); --i >= 0;)
    {
        desktop.getComponent (i)->sendLookAndFeelChange();
        desktop.getComponent (i)->repaint();
    }
}

// Adds "Dark Mode" and the "Theme" and "Color" submenus. Theme items use themeCmd,
// themeCmd + 1, ... and colour items colourCmd, colourCmd + 1, ... Keep the ranges apart.
inline void addMenuItems (juce::PopupMenu& menu, const ThemeChoice& choice, int darkCmd, int themeCmd, int colourCmd)
{
    juce::PopupMenu themeMenu, colourMenu;
    int id = themeCmd;
    for (auto& t : themes())
        themeMenu.addItem (id++, t.name, true, choice.theme == t.id);
    id = colourCmd;
    for (auto& c : colourChoices())
        colourMenu.addItem (id++, c.name, true, choice.colour == c.id);
    menu.addItem (darkCmd, "Dark Mode", true, choice.darkMode);
    menu.addSubMenu ("Theme", themeMenu);
    menu.addSubMenu ("Color", colourMenu);
}

// Returns true, and updates choice, if the command was one of the items above.
inline bool handleMenuCommand (int command, ThemeChoice& choice, int darkCmd, int themeCmd, int colourCmd)
{
    if (command == darkCmd)
    {
        choice.darkMode = ! choice.darkMode;
        return true;
    }
    const int theme = command - themeCmd, colour = command - colourCmd;
    if (theme >= 0 && theme < (int) themes().size())
    {
        choice.theme = themes()[(size_t) theme].id;
        return true;
    }
    if (colour >= 0 && colour < (int) colourChoices().size())
    {
        choice.colour = colourChoices()[(size_t) colour].id;
        return true;
    }
    return false;
}
} // namespace classic
