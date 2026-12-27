#pragma once

#include "PanelModel.h"
#include "Dialogs.h"
#include "Theme.h"
#include "SkinEditor.h"

// Saved control looks ("style presets"): a name and the look fields of a control, kept in the data folder
// so every preset can use them.
struct StylePresets
{
    struct Entry { juce::String name; PanelWidget look; };

    static juce::File file (const juce::File& dataFolder) { return dataFolder.getChildFile ("stylepresets.xml"); }

    static std::vector<Entry> load (const juce::File& dataFolder)
    {
        std::vector<Entry> list;

        if (auto xml = juce::parseXML (file (dataFolder)))
            for (auto* e : xml->getChildWithTagNameIterator ("STYLE"))
            {
                Entry entry;
                entry.name = e->getStringAttribute ("name");
                entry.look.readLook (*e);
                entry.look.style = e->getIntAttribute ("style", 0);

                if (entry.name.isNotEmpty())
                    list.push_back (std::move (entry));
            }

        return list;
    }

    static void save (const juce::File& dataFolder, const std::vector<Entry>& list)
    {
        juce::XmlElement xml ("STYLES");

        for (const auto& entry : list)
        {
            auto* e = xml.createNewChildElement ("STYLE");
            e->setAttribute ("name", entry.name);
            entry.look.writeLook (*e);
        }

        dataFolder.createDirectory();
        xml.writeTo (file (dataFolder));
    }
};

// Everything about how a control looks and shows its value that the inspector has no room for.
class LookDetails : public juce::Component, private juce::Timer
{
public:
    using Provider = std::function<PanelWidget()>;
    using Applier = std::function<void (const juce::String&, const std::function<void (PanelWidget&)>&)>;

    LookDetails (juce::File dataFolderToUse, Provider getter, Applier setter)
        : dataFolder (std::move (dataFolderToUse)), provider (std::move (getter)), apply (std::move (setter))
    {
        auto addRow = [this] (const juce::String& text, std::initializer_list<juce::Component*> controls)
        {
            auto* r = rows.add (new Row());
            r->label.setText (text, juce::dontSendNotification);
            r->label.setFont (juce::FontOptions (12.5f));
            r->label.setMinimumHorizontalScale (0.8f);
            inner.addAndMakeVisible (r->label);

            for (auto* c : controls)
            {
                r->controls.push_back (c);
                inner.addAndMakeVisible (*c);
            }

            return r;
        };

        auto heading = [this] (const juce::String& text)
        {
            auto* r = rows.add (new Row());
            r->heading = true;
            r->label.setText (text, juce::dontSendNotification);
            r->label.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            inner.addAndMakeVisible (r->label);
        };

        auto slider = [] (juce::Slider& s, double lo, double hi, double step, const juce::String& suffix = {})
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
            s.setRange (lo, hi, step);
            s.setTextValueSuffix (suffix);
        };

        // ---- image skin
        heading ("Image skin (knobs, sliders, buttons)");
        skinEditor = std::make_unique<SkinEditor> (dataFolder,
                                                   [this] { return provider().skin; },
                                                   [this] (const SkinSpec& spec) { apply ("skin", [spec] (PanelWidget& w) { w.skin = spec; }); });
        {
            auto* r = rows.add (new Row());
            r->full = true;
            r->height = skinEditor->getHeight();
            r->controls.push_back (skinEditor.get());
            inner.addAndMakeVisible (*skinEditor);
        }

        // ---- look
        heading ("Look");
        fontBox.addItem ("Theme font", 1);
        fonts = juce::Font::findAllTypefaceNames();

        for (int i = 0; i < fonts.size(); ++i)
            fontBox.addItem (fonts[i], 2 + i);

        boldButton.setButtonText ("Bold");
        italicButton.setButtonText ("Italic");
        addRow ("Font", { &fontBox });
        addRow ("Weight", { &boldButton, &italicButton });

        slider (radiusSlider, 0, 40, 1, " px");
        addRow ("Corner radius (0 is automatic)", { &radiusSlider });
        swatches::setUp (bgBox, "None", [this] (juce::uint32 c) { apply ("bg", [c] (PanelWidget& w) { w.bgColour = c; }); });
        addRow ("Background", { &bgBox });
        swatches::setUp (borderBox, "None", [this] (juce::uint32 c) { apply ("border", [c] (PanelWidget& w) { w.borderColour = c; }); });
        addRow ("Border colour", { &borderBox });
        slider (borderSlider, 0, 12, 1, " px");
        addRow ("Border width", { &borderSlider });
        shadowButton.setButtonText ("Drop shadow");
        addRow ("Shadow", { &shadowButton });
        slider (opacitySlider, 10, 100, 1, "%");
        addRow ("Opacity", { &opacitySlider });
        slider (rotationSlider, -180, 180, 1, " deg");
        addRow ("Rotation", { &rotationSlider });
        swatches::setUp (trackBox, "Auto", [this] (juce::uint32 c) { apply ("track", [c] (PanelWidget& w) { w.trackColour = c; }); });
        addRow ("Track / groove colour", { &trackBox });
        swatches::setUp (thumbBox, "Auto", [this] (juce::uint32 c) { apply ("thumb", [c] (PanelWidget& w) { w.thumbColour = c; }); });
        addRow ("Handle colour", { &thumbBox });
        swatches::setUp (hoverBox, "None", [this] (juce::uint32 c) { apply ("hover", [c] (PanelWidget& w) { w.hoverColour = c; }); });
        addRow ("Hover tint (buttons, switches)", { &hoverBox });
        swatches::setUp (activeBox, "None", [this] (juce::uint32 c) { apply ("active", [c] (PanelWidget& w) { w.activeColour = c; }); });
        addRow ("Active tint (buttons, switches)", { &activeBox });

        // ---- value
        heading ("Value (knobs and sliders)");
        formatBox.addItemList ({ "Automatic", "Whole numbers", "1 decimal", "2 decimals", "3 decimals", "Percent of the range" }, 1);
        addRow ("Number format", { &formatBox });
        unitEdit.setTextToShowWhenEmpty ("the parameter's own", theme::muted());
        addRow ("Unit text", { &unitEdit });
        slider (lowSlider, 0, 99, 1, "%");
        slider (highSlider, 1, 100, 1, "%");
        addRow ("Lowest reachable", { &lowSlider });
        addRow ("Highest reachable", { &highSlider });
        slider (curveSlider, -100, 100, 1);
        curveSlider.setDoubleClickReturnValue (true, 0.0);
        curveSlider.setTooltip ("Above 0 gives low values more room, below 0 gives high values more room");
        addRow ("Response curve", { &curveSlider });

        // ---- layer
        heading ("Layer");
        addRow ("Name in the layers list", { &nameEdit });
        lockButton.setButtonText ("Locked");
        hideButton.setButtonText ("Hidden");
        addRow ("State", { &lockButton, &hideButton });

        // Right-click the name of a setting to put it back to its default.
        {
            const PanelWidget d;
            struct Item { const char* label; std::function<void (PanelWidget&)> fn; };
            const Item items[] = {
                { "Font",                          [d] (PanelWidget& w) { w.fontName = d.fontName; } },
                { "Weight",                        [d] (PanelWidget& w) { w.fontStyle = d.fontStyle; } },
                { "Corner radius (0 is automatic)", [d] (PanelWidget& w) { w.radius = d.radius; } },
                { "Background",                    [d] (PanelWidget& w) { w.bgColour = d.bgColour; } },
                { "Border colour",                 [d] (PanelWidget& w) { w.borderColour = d.borderColour; } },
                { "Border width",                  [d] (PanelWidget& w) { w.borderWidth = d.borderWidth; } },
                { "Shadow",                        [d] (PanelWidget& w) { w.shadow = d.shadow; } },
                { "Opacity",                       [d] (PanelWidget& w) { w.opacity = d.opacity; } },
                { "Rotation",                      [d] (PanelWidget& w) { w.rotation = d.rotation; } },
                { "Track / groove colour",         [d] (PanelWidget& w) { w.trackColour = d.trackColour; } },
                { "Hover tint (buttons, switches)", [d] (PanelWidget& w) { w.hoverColour = d.hoverColour; } },
                { "Active tint (buttons, switches)", [d] (PanelWidget& w) { w.activeColour = d.activeColour; } },
                { "Handle colour",                 [d] (PanelWidget& w) { w.thumbColour = d.thumbColour; } },
                { "Number format",                 [d] (PanelWidget& w) { w.valueFormat = d.valueFormat; } },
                { "Unit text",                     [d] (PanelWidget& w) { w.unit = d.unit; } },
                { "Lowest reachable",              [d] (PanelWidget& w) { w.rangeLow = d.rangeLow; } },
                { "Highest reachable",             [d] (PanelWidget& w) { w.rangeHigh = d.rangeHigh; } },
                { "Response curve",                [d] (PanelWidget& w) { w.valueCurve = d.valueCurve; } },
            };

            for (const auto& item : items)
                for (auto* r : rows)
                    if (! r->heading && r->label.getText() == item.label)
                    {
                        auto fn = item.fn;
                        reverters.add (new Reverter ([this, fn] { apply ("revert", fn); pull (true); }));
                        r->label.addMouseListener (reverters.getLast(), false);
                        r->label.setTooltip ("Right-click to reset to the default");
                    }
        }

        // ---- presets
        heading ("Style presets");
        addRow ("Saved styles", { &presetBox });
        applyPresetButton.setButtonText ("Apply");
        deletePresetButton.setButtonText ("Delete");
        addRow ("", { &applyPresetButton, &deletePresetButton });
        presetName.setTextToShowWhenEmpty ("name for a new style", theme::muted());
        savePresetButton.setButtonText ("Save this look");
        addRow ("Save the look as", { &presetName, &savePresetButton });

        wire();
        loadPresets();

        viewport.setViewedComponent (&inner, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        setSize (400, 560);
        pull (true);
        startTimerHz (5);
    }

    void resized() override
    {
        viewport.setBounds (getLocalBounds());
        const int w = viewport.getWidth() - viewport.getScrollBarThickness() - 4;
        int y = 4;

        for (auto* r : rows)
        {
            if (r->heading)
            {
                y += 6;
                r->label.setBounds (4, y, w - 8, 20);
                y += 24;
                continue;
            }

            if (r->full)
            {
                r->controls[0]->setBounds (4, y, w - 8, r->height);
                y += r->height + 6;
                continue;
            }

            r->label.setBounds (4, y, 150, 24);
            auto area = juce::Rectangle<int> (160, y, w - 164, 24);
            const int n = (int) r->controls.size();

            for (int i = 0; i < n; ++i)
                r->controls[(size_t) i]->setBounds (i == n - 1 ? area : area.removeFromLeft (area.getWidth() / (n - i)).withTrimmedRight (4));

            y += 28;
        }

        inner.setSize (w + viewport.getScrollBarThickness(), y + 8);
    }

private:
    struct Row
    {
        juce::Label label;
        std::vector<juce::Component*> controls;
        bool heading = false;
        bool full = false;       // one component across the whole width
        int height = 24;
    };

    void timerCallback() override { pull (false); }

    void wire()
    {
        fontBox.onChange = [this]
        {
            const int id = fontBox.getSelectedId();
            const auto name = id <= 1 ? juce::String() : fonts[id - 2];
            apply ("font", [name] (PanelWidget& w) { w.fontName = name; });
        };
        boldButton.onClick = [this] { setFontBit (1, boldButton.getToggleState()); };
        italicButton.onClick = [this] { setFontBit (2, italicButton.getToggleState()); };
        radiusSlider.onValueChange = [this] { const int v = (int) radiusSlider.getValue(); apply ("radius", [v] (PanelWidget& w) { w.radius = v; }); };
        borderSlider.onValueChange = [this] { const int v = (int) borderSlider.getValue(); apply ("borderWidth", [v] (PanelWidget& w) { w.borderWidth = v; }); };
        shadowButton.onClick = [this] { const bool v = shadowButton.getToggleState(); apply ("shadow", [v] (PanelWidget& w) { w.shadow = v; }); };
        rotationSlider.onValueChange = [this] { const int v = (int) rotationSlider.getValue(); apply ("rotation", [v] (PanelWidget& w) { w.rotation = v; }); };
        opacitySlider.onValueChange = [this] { const int v = (int) opacitySlider.getValue(); apply ("opacity", [v] (PanelWidget& w) { w.opacity = v; }); };
        formatBox.onChange = [this] { const int v = formatBox.getSelectedId() - 1; apply ("format", [v] (PanelWidget& w) { w.valueFormat = v; }); };
        unitEdit.onTextChange = [this] { const auto v = unitEdit.getText(); apply ("unit", [v] (PanelWidget& w) { w.unit = v; }); };
        lowSlider.onValueChange = [this]
        {
            const int v = (int) lowSlider.getValue();
            apply ("rangeLow", [v] (PanelWidget& w) { w.rangeLow = v; w.rangeHigh = juce::jmax (w.rangeHigh, v + 1); });
        };
        highSlider.onValueChange = [this]
        {
            const int v = (int) highSlider.getValue();
            apply ("rangeHigh", [v] (PanelWidget& w) { w.rangeHigh = v; w.rangeLow = juce::jmin (w.rangeLow, v - 1); });
        };
        curveSlider.onValueChange = [this] { const int v = (int) curveSlider.getValue(); apply ("valueCurve", [v] (PanelWidget& w) { w.valueCurve = v; }); };
        nameEdit.onTextChange = [this] { const auto v = nameEdit.getText(); apply ("name", [v] (PanelWidget& w) { w.name = v; }); };
        lockButton.onClick = [this] { const bool v = lockButton.getToggleState(); apply ("lock", [v] (PanelWidget& w) { w.locked = v; }); };
        hideButton.onClick = [this] { const bool v = hideButton.getToggleState(); apply ("hide", [v] (PanelWidget& w) { w.hidden = v; }); };

        applyPresetButton.onClick = [this]
        {
            const int i = presetBox.getSelectedId() - 1;

            if (juce::isPositiveAndBelow (i, (int) presets.size()))
            {
                const auto look = presets[(size_t) i].look;
                apply ("style preset", [look] (PanelWidget& w) { w.copyLookFrom (look); });
            }
        };
        deletePresetButton.onClick = [this]
        {
            const int i = presetBox.getSelectedId() - 1;

            if (juce::isPositiveAndBelow (i, (int) presets.size()))
            {
                presets.erase (presets.begin() + i);
                StylePresets::save (dataFolder, presets);
                loadPresets();
            }
        };
        savePresetButton.onClick = [this]
        {
            auto name = presetName.getText().trim();

            if (name.isEmpty())
                name = "Style " + juce::String ((int) presets.size() + 1);

            auto look = provider();

            for (auto& p : presets)
                if (p.name == name)
                {
                    p.look = look;
                    StylePresets::save (dataFolder, presets);
                    loadPresets();
                    return;
                }

            presets.push_back ({ name, look });
            StylePresets::save (dataFolder, presets);
            presetName.clear();
            loadPresets();
            presetBox.setSelectedId ((int) presets.size(), juce::dontSendNotification);
        };
    }

    void setFontBit (int bit, bool on)
    {
        apply ("font style", [bit, on] (PanelWidget& w) { w.fontStyle = on ? (w.fontStyle | bit) : (w.fontStyle & ~bit); });
    }

    void loadPresets()
    {
        presets = StylePresets::load (dataFolder);
        const int keep = presetBox.getSelectedId();
        presetBox.clear (juce::dontSendNotification);

        for (size_t i = 0; i < presets.size(); ++i)
            presetBox.addItem (presets[i].name, (int) i + 1);

        if (presetBox.getNumItems() == 0)
            presetBox.setTextWhenNothingSelected ("(none saved yet)");
        else
            presetBox.setSelectedId (juce::jlimit (1, presetBox.getNumItems(), keep > 0 ? keep : 1), juce::dontSendNotification);
    }

    // Shows the selected control's values, without sending them back.
    void pull (bool force)
    {
        if (isMouseButtonDownAnywhere() && ! force)
            return;

        const auto w = provider();

        if (! force && w.id == seen.id && w.sameContent (seen))
            return;

        seen = w;
        skinEditor->load (w.skin);
        const bool valueType = w.type == WidgetType::knob || w.type == WidgetType::sliderV || w.type == WidgetType::sliderH;

        const int fontIndex = w.fontName.isEmpty() ? 0 : fonts.indexOf (w.fontName) + 1;
        fontBox.setSelectedId (fontIndex > 0 ? fontIndex + 1 : 1, juce::dontSendNotification);
        boldButton.setToggleState ((w.fontStyle & 1) != 0, juce::dontSendNotification);
        italicButton.setToggleState ((w.fontStyle & 2) != 0, juce::dontSendNotification);
        radiusSlider.setValue (w.radius, juce::dontSendNotification);
        swatches::show (bgBox, w.bgColour);
        swatches::show (borderBox, w.borderColour);
        borderSlider.setValue (w.borderWidth, juce::dontSendNotification);
        shadowButton.setToggleState (w.shadow, juce::dontSendNotification);
        opacitySlider.setValue (w.opacity, juce::dontSendNotification);
        rotationSlider.setValue (w.rotation, juce::dontSendNotification);
        swatches::show (trackBox, w.trackColour);
        swatches::show (thumbBox, w.thumbColour);
        swatches::show (hoverBox, w.hoverColour);
        swatches::show (activeBox, w.activeColour);
        formatBox.setSelectedId (w.valueFormat + 1, juce::dontSendNotification);

        if (unitEdit.getText() != w.unit)
            unitEdit.setText (w.unit, false);

        lowSlider.setValue (w.rangeLow, juce::dontSendNotification);
        highSlider.setValue (w.rangeHigh, juce::dontSendNotification);
        curveSlider.setValue (w.valueCurve, juce::dontSendNotification);

        if (nameEdit.getText() != w.name)
            nameEdit.setText (w.name, false);

        lockButton.setToggleState (w.locked, juce::dontSendNotification);
        hideButton.setToggleState (w.hidden, juce::dontSendNotification);

        for (auto* c : std::initializer_list<juce::Component*> { &formatBox, &unitEdit, &lowSlider, &highSlider, &curveSlider })
            c->setEnabled (valueType);

        trackBox.setEnabled (valueType);
        thumbBox.setEnabled (valueType);
    }

    juce::File dataFolder;
    Provider provider;
    Applier apply;
    PanelWidget seen;
    std::vector<StylePresets::Entry> presets;
    juce::StringArray fonts;

    juce::Viewport viewport;
    juce::Component inner;
    struct Reverter : juce::MouseListener
    {
        explicit Reverter (std::function<void()> f) : run (std::move (f)) {}

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                return;

            juce::PopupMenu m;
            m.addItem ("Reset to default", run);
            m.showMenuAsync ({});
        }

        std::function<void()> run;
    };

    juce::OwnedArray<Reverter> reverters;
    juce::OwnedArray<Row> rows;

    juce::ComboBox fontBox, bgBox, borderBox, trackBox, thumbBox, hoverBox, activeBox, formatBox, presetBox;
    juce::ToggleButton boldButton, italicButton, shadowButton, lockButton, hideButton;
    std::unique_ptr<SkinEditor> skinEditor;
    juce::Slider rotationSlider, radiusSlider, borderSlider, opacitySlider, lowSlider, highSlider, curveSlider;
    juce::TextEditor unitEdit, nameEdit, presetName;
    juce::TextButton applyPresetButton, deletePresetButton, savePresetButton;
};
