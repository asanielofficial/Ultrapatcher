#pragma once

#include "PluginProcessor.h"
#include "Dialogs.h"
#include "Theme.h"
#include "SkinEditor.h"

// Sets how a macro is drawn on the Surface: its control type, style, colours and the shared options.
// With `pickMacro` it also has a menu of the eight macros, for use from the Panel.
class MacroLookEditor : public juce::Component
{
public:
    MacroLookEditor (UltrapatcherProcessor& p, int firstSlot, bool pickMacro) : proc (p), slot (firstSlot)
    {
        for (int i : proc.getShownMacros())
            macroBox.addItem (proc.getSourceName (i).isNotEmpty() ? "Macro " + juce::String (i + 1) + ": " + proc.getSourceName (i)
                                                                  : "Macro " + juce::String (i + 1), i + 1);

        typeBox.addItemList (macroTypeNames(), 1);
        thickBox.addItemList (thicknessNames(), 1);
        theme::fillThemeBox (themeBox);
        themeBox.onChange = [this] { const auto id = theme::themeChoiceOf (themeBox); edit ([id] (MacroLook& l) { l.theme = id; }); };
        swatches::setUp (colourBox, "Auto (the macro's colour)", [this] (juce::uint32 c) { edit ([c] (MacroLook& l) { l.colour = c; }); });
        swatches::setUp (textColourBox, "Auto (follow the theme)", [this] (juce::uint32 c) { edit ([c] (MacroLook& l) { l.textColour = c; }); });

        macroBox.onChange = [this] { slot = macroBox.getSelectedId() - 1; load(); };
        typeBox.onChange = [this] { edit ([this] (MacroLook& l) { l.type = typeBox.getSelectedId() - 1; l.style = 0; }); load(); };
        styleBox.onChange = [this] { edit ([this] (MacroLook& l) { l.style = styleBox.getSelectedId() - 1; }); };
        ticks.onClick = [this] { edit ([this] (MacroLook& l) { l.ticks = ticks.getToggleState(); }); };
        glow.onClick = [this] { edit ([this] (MacroLook& l) { l.glow = glow.getToggleState(); }); };
        rounded.onClick = [this] { edit ([this] (MacroLook& l) { l.rounded = rounded.getToggleState(); }); };
        thickBox.onChange = [this] { edit ([this] (MacroLook& l) { l.thickness = thickBox.getSelectedId() - 1; }); };
        reset.onClick = [this] { proc.setSlotLook (slot, {}); load(); };

        showMacro = pickMacro;
        struct L { juce::Label* label; const char* text; juce::Component* control; };

        for (auto l : { L { &macroLabel, "Macro", &macroBox }, L { &typeLabel, "Control", &typeBox }, L { &styleLabel, "Style", &styleBox },
                        L { &colourLabel, "Colour", &colourBox }, L { &textLabel, "Text colour", &textColourBox },
                        L { &thickLabel, "Line weight", &thickBox }, L { &themeLabel, "Theme", &themeBox } })
        {
            l.label->setText (l.text, juce::dontSendNotification);
            addAndMakeVisible (*l.label);
            addAndMakeVisible (*l.control);
        }

        macroLabel.setVisible (pickMacro);
        macroBox.setVisible (pickMacro);

        for (auto* c : std::initializer_list<juce::Component*> { &ticks, &glow, &rounded, &reset })
            addAndMakeVisible (c);

        skinEditor = std::make_unique<SkinEditor> (proc.getDataFolder(),
                                                   [this] { return proc.getSlotLook (slot).skin; },
                                                   [this] (const SkinSpec& spec) { edit ([&spec] (MacroLook& l) { l.skin = spec; }); });
        addAndMakeVisible (*skinEditor);
        setSize (380, (pickMacro ? 364 : 334) + skinEditor->getHeight() + 8);
        load();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12);
        const auto row = [&area] (juce::Label& label, juce::Component& control)
        {
            auto r = area.removeFromTop (28);
            label.setBounds (r.removeFromLeft (100));
            control.setBounds (r);
            area.removeFromTop (6);
        };

        if (showMacro)
            row (macroLabel, macroBox);

        row (typeLabel, typeBox);
        row (styleLabel, styleBox);
        row (colourLabel, colourBox);
        row (textLabel, textColourBox);
        row (thickLabel, thickBox);
        row (themeLabel, themeBox);

        auto toggles = area.removeFromTop (24);
        const int third = toggles.getWidth() / 3;
        ticks.setBounds (toggles.removeFromLeft (third));
        glow.setBounds (toggles.removeFromLeft (third));
        rounded.setBounds (toggles);
        area.removeFromTop (6);
        reset.setBounds (area.removeFromTop (26).removeFromLeft (150));
        area.removeFromTop (8);
        skinEditor->setBounds (area);
    }

private:
    template <typename Fn>
    void edit (Fn&& fn)
    {
        if (loading)
            return;

        auto look = proc.getSlotLook (slot);
        fn (look);
        proc.setSlotLook (slot, look);
    }

    void load()
    {
        const juce::ScopedValueSetter<bool> guard (loading, true);
        const auto look = proc.getSlotLook (slot);
        const auto type = macroWidgetType (look.type);
        const auto opts = widgetOptions (type);
        macroBox.setSelectedId (slot + 1, juce::dontSendNotification);
        typeBox.setSelectedId (look.type + 1, juce::dontSendNotification);

        styleBox.clear (juce::dontSendNotification);
        styleBox.addItemList (widgetStyleNames (type), 1);
        styleBox.setSelectedId (juce::jmin (look.style, styleBox.getNumItems() - 1) + 1, juce::dontSendNotification);

        swatches::show (colourBox, look.colour);
        swatches::show (textColourBox, look.textColour);
        ticks.setToggleState (look.ticks, juce::dontSendNotification);
        glow.setToggleState (look.glow, juce::dontSendNotification);
        rounded.setToggleState (look.rounded, juce::dontSendNotification);
        thickBox.setSelectedId (look.thickness + 1, juce::dontSendNotification);
        theme::showThemeChoice (themeBox, look.theme);
        ticks.setEnabled (opts.ticks);
        glow.setEnabled (opts.glow);
        rounded.setEnabled (opts.rounded);
        thickBox.setEnabled (opts.thickness);
        skinEditor->load (look.skin);
    }

    UltrapatcherProcessor& proc;
    int slot;
    bool loading = false, showMacro = false;
    juce::ComboBox macroBox, typeBox, styleBox, colourBox, textColourBox, thickBox, themeBox;
    juce::Label macroLabel, typeLabel, styleLabel, colourLabel, textLabel, thickLabel, themeLabel;
    juce::ToggleButton ticks { "Ticks" }, glow { "Glow" }, rounded { "Rounded" };
    juce::TextButton reset { "Back to a knob" };
    std::unique_ptr<SkinEditor> skinEditor;
};
