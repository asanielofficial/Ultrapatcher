#pragma once

#include "Icons.h"
#include "Theme.h"

// Small dialogs drawn inside the plugin window, so they zoom with it and never
// hide behind a host: the icon browser and the step editor.

//==============================================================================
// Colour choices shared by the inspector and the dialogs.
namespace swatches
{
    struct Swatch { const char* name; juce::uint32 argb; };

    inline const Swatch all[] = {
        { "Red", 0xffe5484d }, { "Orange", 0xfff5a524 }, { "Yellow", 0xffe6d84a }, { "Green", 0xff46c37b },
        { "Cyan", 0xff35c1d6 }, { "Blue", 0xff4c8dff }, { "Violet", 0xffb35cf0 }, { "Pink", 0xffff6ec7 },
        { "White", 0xffe8eaed }, { "Grey", 0xff8a919b } };

    inline constexpr int kCount = 10, kCustomId = 100, kPickId = 101;

    inline void show (juce::ComboBox& box, juce::uint32 argb);

    // Auto, the named swatches, or any colour from the picker.
    inline void setUp (juce::ComboBox& box, const juce::String& autoName, std::function<void (juce::uint32)> apply)
    {
        box.addItem (autoName, 1);

        for (int i = 0; i < kCount; ++i)
            box.addItem (all[i].name, 2 + i);

        box.addItem ("Custom", kCustomId);
        box.setItemEnabled (kCustomId, false);
        box.addItem ("Pick a colour...", kPickId);

        box.onChange = [&box, apply]
        {
            const int id = box.getSelectedId();

            if (id == 1)
            {
                apply (0);
            }
            else if (id >= 2 && id < 2 + kCount)
            {
                apply (all[id - 2].argb);
            }
            else if (id == kPickId)
            {
                // Starts from the colour in use, and offers opacity.
                juce::Component::SafePointer<juce::ComboBox> safe (&box);
                const auto current = (juce::uint32) (juce::int64) box.getProperties().getWithDefault ("argb", (juce::int64) 0xff4c8dff);

                theme::pickColour (box, current != 0 ? juce::Colour (current) : juce::Colour (0xff4c8dff),
                                   [safe, apply] (juce::Colour c)
                {
                    if (safe == nullptr)
                        return;

                    const auto argb = c.getARGB();
                    apply (argb != 0 ? argb : 0x01000000u);   // 0 means automatic
                    safe->getProperties().set ("argb", (juce::int64) (juce::uint32) c.getARGB());
                    show (*safe, argb != 0 ? argb : 0x01000000u);
                }, true);
            }
        };
    }

    inline void show (juce::ComboBox& box, juce::uint32 argb)
    {
        box.getProperties().set ("argb", (juce::int64) argb);
        int id = argb == 0 ? 1 : kCustomId;

        for (int i = 0; i < kCount; ++i)
            if (argb == all[i].argb)
                id = 2 + i;

        box.changeItemText (kCustomId, id == kCustomId ? "Custom #" + juce::Colour (argb).toDisplayString (juce::Colour (argb).getAlpha() != 255)
                                                       : juce::String ("Custom"));
        box.setSelectedId (id, juce::dontSendNotification);
    }
}

//==============================================================================
// A component that can show one dialog over itself. The main editor is one.
class OverlayHost
{
public:
    virtual ~OverlayHost() = default;
    std::unique_ptr<juce::Component> overlay;
};

class Overlay : public juce::Component
{
public:
    Overlay (OverlayHost& h, std::unique_ptr<juce::Component> c, const juce::String& t)
        : host (h), content (std::move (c)), title (t), width (content->getWidth()), height (content->getHeight())
    {
        addAndMakeVisible (*content);
        addAndMakeVisible (close);
        close.onClick = [this] { dismiss(); };
        setWantsKeyboardFocus (true);
    }

    // Shows a dialog of the content's own size over the window `from` is in.
    static void show (juce::Component& from, std::unique_ptr<juce::Component> content, const juce::String& title)
    {
        auto* host = from.findParentComponentOfClass<OverlayHost>();
        auto* window = dynamic_cast<juce::Component*> (host);

        if (window == nullptr)
            return;

        auto overlay = std::make_unique<Overlay> (*host, std::move (content), title);
        auto* shown = overlay.get();
        host->overlay = std::move (overlay);
        window->addAndMakeVisible (shown);
        shown->setBounds (window->getLocalBounds());
        shown->grabKeyboardFocus();   // so keys do not reach what is behind
    }

    void dismiss()
    {
        // later, because this is called from the dialog's own buttons
        juce::Component::SafePointer<Overlay> safe (this);
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr && safe->host.overlay.get() == safe.getComponent())
                safe->host.overlay.reset();
        });
    }

    void parentSizeChanged() override
    {
        if (auto* p = getParentComponent())
            setBounds (p->getLocalBounds());
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.45f));
        const auto frame = box();
        theme::panel (g, frame);
        theme::caption (g, frame.reduced (3).removeFromTop (24), true);
        g.setColour (theme::pal().titleText);
        g.setFont (classic::font (true));
        g.drawText (title, frame.reduced (11, 3).removeFromTop (24), juce::Justification::centredLeft, true);
    }

    void resized() override
    {
        auto area = box().reduced (3);
        close.setBounds (area.removeFromTop (24).removeFromRight (60).reduced (2));
        content->setBounds (area.reduced (5));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! box().contains (e.getPosition()))
            dismiss();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress::escapeKey)
            return false;

        dismiss();
        return true;
    }

private:
    juce::Rectangle<int> box() const
    {
        return getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth() - 16, width + 16),
                                                       juce::jmin (getHeight() - 16, height + 40));
    }

    OverlayHost& host;
    std::unique_ptr<juce::Component> content;
    const juce::String title;
    const int width, height;
    juce::TextButton close { "Done" };
};

//==============================================================================
// Pick an icon, set how it looks, and keep your own.
class IconBrowser : public juce::Component
{
public:
    IconBrowser (const IconSpec& current, juce::File userFolder, std::function<void (const IconSpec&)> changed)
        : spec (current), folder (std::move (userFolder)), onChange (std::move (changed)), grid (*this)
    {
        search.setTextToShowWhenEmpty ("Search icons", theme::muted());
        search.onTextChange = [this] { fill(); };

        swatches::setUp (colourBox, "Auto", [this] (juce::uint32 argb) { spec.colour = argb; apply(); });
        swatches::show (colourBox, spec.colour);

        sizeBox.addItem ("Auto size", 1);

        for (int size : { 12, 16, 20, 24, 32, 48, 64 })
            sizeBox.addItem (juce::String (size) + " px", size);

        sizeBox.setSelectedId (spec.size == 0 ? 1 : spec.size, juce::dontSendNotification);
        sizeBox.onChange = [this] { spec.size = sizeBox.getSelectedId() <= 1 ? 0 : sizeBox.getSelectedId(); apply(); };

        placeBox.addItemList ({ "Left of the text", "Above the text", "Instead of the text" }, 1);
        placeBox.setSelectedId (spec.place + 1, juce::dontSendNotification);
        placeBox.onChange = [this] { spec.place = placeBox.getSelectedId() - 1; apply(); };

        noneButton.onClick = [this] { spec.name.clear(); spec.data.clear(); apply(); };
        importButton.onClick = [this] { import(); };
        removeButton.onClick = [this] { removeFromLibrary(); };

        view.setViewedComponent (&grid, false);
        view.setScrollBarsShown (true, false);

        for (auto* c : std::initializer_list<juce::Component*> { &search, &view, &colourBox, &sizeBox, &placeBox,
                                                                  &noneButton, &importButton, &removeButton, &status })
            addAndMakeVisible (c);

        setSize (560, 400);
        fill();
    }

    void resized() override
    {
        auto area = getLocalBounds();
        search.setBounds (area.removeFromTop (26));
        area.removeFromTop (6);

        auto buttons = area.removeFromBottom (28);
        noneButton.setBounds (buttons.removeFromLeft (80));       buttons.removeFromLeft (6);
        importButton.setBounds (buttons.removeFromLeft (130));    buttons.removeFromLeft (6);
        removeButton.setBounds (buttons.removeFromLeft (140));    buttons.removeFromLeft (8);
        status.setBounds (buttons);
        area.removeFromBottom (6);

        auto looks = area.removeFromBottom (26);
        const int third = (looks.getWidth() - 12) / 3;
        colourBox.setBounds (looks.removeFromLeft (third)); looks.removeFromLeft (6);
        sizeBox.setBounds (looks.removeFromLeft (third));   looks.removeFromLeft (6);
        placeBox.setBounds (looks);
        area.removeFromBottom (6);

        view.setBounds (area);
        layoutGrid();
    }

private:
    struct Entry { IconSpec icon; juce::File file; };

    class Grid : public juce::Component,
                 public juce::TooltipClient
    {
    public:
        explicit Grid (IconBrowser& o) : owner (o) {}
        static constexpr int kCell = 44;

        void paint (juce::Graphics& g) override
        {
            const int columns = juce::jmax (1, getWidth() / kCell);

            for (int i = 0; i < (int) owner.entries.size(); ++i)
            {
                const auto& e = owner.entries[(size_t) i];
                const juce::Rectangle<int> cell (i % columns * kCell, i / columns * kCell, kCell, kCell);
                const bool chosen = e.icon.name == owner.spec.name && e.icon.data == owner.spec.data;

                if (chosen)
                {
                    g.setColour (theme::pal().selection);
                    g.fillRect (cell.reduced (2));
                }

                auto shown = e.icon;
                shown.colour = 0;
                icons::draw (g, shown, cell.reduced (10).toFloat(), chosen ? theme::pal().selectionText : theme::pal().text);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const int i = indexAt (e.getPosition());

            if (i >= 0)
                owner.choose (i);
        }

        juce::String getTooltip() override
        {
            const int i = indexAt (getMouseXYRelative());
            return i >= 0 ? owner.entries[(size_t) i].icon.name : juce::String();
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int i = indexAt (e.getPosition());
            owner.status.setText (i >= 0 ? owner.entries[(size_t) i].icon.name : juce::String(), juce::dontSendNotification);
        }

    private:
        int indexAt (juce::Point<int> p) const
        {
            const int columns = juce::jmax (1, getWidth() / kCell);
            const int i = p.y / kCell * columns + p.x / kCell;
            return p.x >= 0 && p.y >= 0 && p.x < columns * kCell && i < (int) owner.entries.size() ? i : -1;
        }

        IconBrowser& owner;
    };

    // your own icons first, then the built-in ones
    void fill()
    {
        const auto wanted = search.getText().trim();
        entries.clear();

        auto matches = [&wanted] (const juce::String& name, const juce::String& group)
        {
            return wanted.isEmpty() || name.containsIgnoreCase (wanted) || group.containsIgnoreCase (wanted);
        };

        for (const auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.svg;*.png;*.jpg;*.jpeg;*.gif"))
        {
            if (! matches (file.getFileNameWithoutExtension(), "mine"))
                continue;

            Entry e;
            e.icon.name = file.getFileNameWithoutExtension();
            e.icon.data = icons::encodeFile (file);
            e.file = file;

            if (e.icon.data.isNotEmpty())
                entries.push_back (std::move (e));
        }

        for (const auto& b : icons::library())
            if (matches (b.name, b.group))
            {
                Entry e;
                e.icon.name = b.name;
                entries.push_back (std::move (e));
            }

        layoutGrid();
        updateRemove();
    }

    void layoutGrid()
    {
        const int width = juce::jmax (Grid::kCell, view.getWidth() - view.getScrollBarThickness());
        const int columns = width / Grid::kCell;
        grid.setSize (width, (((int) entries.size() + columns - 1) / columns) * Grid::kCell);
        grid.repaint();
    }

    void choose (int index)
    {
        spec.name = entries[(size_t) index].icon.name;
        spec.data = entries[(size_t) index].icon.data;
        apply();
    }

    void apply()
    {
        grid.repaint();
        updateRemove();

        if (onChange)
            onChange (spec);
    }

    juce::File chosenFile() const
    {
        for (const auto& e : entries)
            if (e.file != juce::File() && e.icon.name == spec.name && e.icon.data == spec.data)
                return e.file;

        return {};
    }

    void updateRemove() { removeButton.setEnabled (chosenFile() != juce::File()); }

    // controls that already use it keep their copy
    void removeFromLibrary()
    {
        chosenFile().deleteFile();
        fill();
    }

    void import()
    {
        chooser = std::make_unique<juce::FileChooser> ("Import icons (SVG or PNG)", juce::File(), "*.svg;*.png;*.jpg;*.jpeg;*.gif");
        juce::Component::SafePointer<IconBrowser> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe != nullptr)
                                      safe->addFiles (fc.getResults());
                              });
    }

    void addFiles (const juce::Array<juce::File>& files)
    {
        int failed = 0;
        juce::File last;
        folder.createDirectory();

        for (const auto& file : files)
        {
            auto copy = folder.getChildFile (file.getFileName());

            if (copy.existsAsFile() && ! copy.hasIdenticalContentTo (file))
                copy = copy.getNonexistentSibling();

            if (icons::encodeFile (file).isEmpty() || (! copy.existsAsFile() && ! file.copyFileTo (copy)))
                ++failed;
            else
                last = copy;
        }

        search.clear();
        fill();

        for (int i = 0; i < (int) entries.size(); ++i)
            if (last != juce::File() && entries[(size_t) i].file == last)
                choose (i);

        if (failed > 0)
            status.setText ("Could not read " + juce::String (failed) + (failed == 1 ? " file" : " files"),
                            juce::dontSendNotification);
    }

    IconSpec spec;
    const juce::File folder;
    std::function<void (const IconSpec&)> onChange;
    std::vector<Entry> entries;

    juce::TextEditor search;
    juce::Viewport view;
    Grid grid;
    juce::ComboBox colourBox, sizeBox, placeBox;
    juce::TextButton noneButton { "No icon" }, importButton { "Import SVG/PNG..." }, removeButton { "Remove from mine" };
    juce::Label status;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IconBrowser)
};

//==============================================================================
// How many positions a knob or slider has, and what they are called.
class StepsEditor : public juce::Component
{
public:
    StepsEditor (int steps, const juce::String& stepNames, const juce::String& note,
                 std::function<void (int, const juce::String&)> changed)
        : onChange (std::move (changed))
    {
        count.setInputRestrictions (3, "0123456789");
        count.setText (juce::String (steps), false);
        names.setText (stepNames, false);

        count.onTextChange = [this] { apply(); };
        names.onTextChange = [this]
        {
            const int named = split (names.getText()).size();

            if (named > 1)
                count.setText (juce::String (named), false);

            apply();
        };

        smoothButton.onClick = [this] { preset (0, {}); };
        notesButton.onClick = [this] { preset (6, "1/1, 1/2, 1/4, 1/8, 1/16, 1/32"); };
        tripletButton.onClick = [this] { preset (8, "1/2, 1/4D, 1/4, 1/4T, 1/8D, 1/8, 1/8T, 1/16"); };

        countLabel.setText ("Positions (0 turns smoothly)", juce::dontSendNotification);
        namesLabel.setText ("Names, separated by commas (optional)", juce::dontSendNotification);
        noteLabel.setText (note, juce::dontSendNotification);
        noteLabel.setMinimumHorizontalScale (1.0f);
        noteLabel.setJustificationType (juce::Justification::topLeft);

        for (auto* c : std::initializer_list<juce::Component*> { &countLabel, &count, &namesLabel, &names, &smoothButton,
                                                                  &notesButton, &tripletButton, &noteLabel })
            addAndMakeVisible (c);

        setSize (420, 190);
    }

    static juce::StringArray split (const juce::String& text)
    {
        auto parts = juce::StringArray::fromTokens (text, ",", "");
        parts.trim();
        parts.removeEmptyStrings();
        return parts;
    }

    void resized() override
    {
        auto area = getLocalBounds();
        countLabel.setBounds (area.removeFromTop (18));
        count.setBounds (area.removeFromTop (26).removeFromLeft (80));
        area.removeFromTop (6);
        namesLabel.setBounds (area.removeFromTop (18));
        names.setBounds (area.removeFromTop (26));
        area.removeFromTop (8);

        auto buttons = area.removeFromTop (28);
        smoothButton.setBounds (buttons.removeFromLeft (90));  buttons.removeFromLeft (6);
        notesButton.setBounds (buttons.removeFromLeft (120));  buttons.removeFromLeft (6);
        tripletButton.setBounds (buttons.removeFromLeft (170));
        area.removeFromTop (6);
        noteLabel.setBounds (area);
    }

private:
    void preset (int steps, const juce::String& text)
    {
        count.setText (juce::String (steps), false);
        names.setText (text, false);
        apply();
    }

    void apply()
    {
        const int steps = count.getText().getIntValue();

        if (onChange)
            onChange (steps < 2 ? 0 : juce::jmin (steps, 128), names.getText());
    }

    std::function<void (int, const juce::String&)> onChange;
    juce::Label countLabel, namesLabel, noteLabel;
    juce::TextEditor count, names;
    juce::TextButton smoothButton { "Smooth" }, notesButton { "Note values" }, tripletButton { "Dotted and triplets" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StepsEditor)
};

//==============================================================================
// Turns a slider into a stepped one with tick marks (drawn by the look). Call it
// after the parameter attachment, which sets the slider's own range.
inline void makeStepped (juce::Slider& slider, int steps, const juce::String& stepNames)
{
    if (steps < 2)
        return;

    slider.getProperties().set ("steps", steps);
    slider.setRange (0.0, 1.0, 1.0 / (steps - 1));

    const auto names = StepsEditor::split (stepNames);

    slider.textFromValueFunction = [steps, names] (double v)
    {
        const int i = juce::roundToInt (v * (steps - 1));
        return juce::isPositiveAndBelow (i, names.size()) ? names[i] : juce::String (i + 1);
    };
    slider.valueFromTextFunction = [steps, names] (const juce::String& text)
    {
        int i = names.indexOf (text.trim(), true);

        if (i < 0)
            i = text.getIntValue() - 1;

        return juce::jlimit (0.0, 1.0, (double) i / (steps - 1));
    };
    slider.updateText();
}
