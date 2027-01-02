#pragma once

#include "PluginProcessor.h"
#include "Keybinds.h"
#include "Theme.h"

// Settings tab: every shortcut, the key it uses, and a way to change it. Click a key, press the new
// one (Escape cancels). A key another shortcut already uses asks before it is taken over.
class KeybindsPage : public juce::Component
{
public:
    explicit KeybindsPage (UltrapatcherProcessor& p) : proc (p)
    {
        addAndMakeVisible (heading);
        heading.setText ("Keyboard shortcuts (click a key, then press the new one)", juce::dontSendNotification);
        heading.setFont (classic::font (true));

        addAndMakeVisible (status);
        heading.setColour (juce::Label::textColourId, theme::pal().text);
        status.setColour (juce::Label::textColourId, theme::pal().text);
        status.setMinimumHorizontalScale (0.8f);

        addAndMakeVisible (resetAll);
        resetAll.onClick = [this]
        {
            keys::Bindings::get().resetAll();
            recording.clear();
            saveAndRefresh ("All shortcuts are back to their defaults.");
        };

        viewport.setViewedComponent (&holder, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        for (const auto& a : keys::actions())
        {
            auto row = std::make_unique<Row> (*this, juce::String (a.id));
            holder.addAndMakeVisible (*row);
            rows.push_back (std::move (row));
        }

        setWantsKeyboardFocus (true);
        refresh();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        heading.setBounds (r.removeFromTop (22));
        auto bottom = r.removeFromBottom (28);
        resetAll.setBounds (bottom.removeFromLeft (120));
        bottom.removeFromLeft (8);
        status.setBounds (bottom);
        r.removeFromBottom (6);
        viewport.setBounds (r);
        layoutRows();
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (recording.isEmpty())
            return false;

        if (key == juce::KeyPress::escapeKey)
        {
            recording.clear();
            status.setText ("Cancelled.", juce::dontSendNotification);
            refresh();
            return true;
        }

        assign (juce::String (recording), key);
        return true;
    }

    // Test hook: pretend the key was pressed while this shortcut was being recorded.
    void testRecord (const juce::String& id, const juce::KeyPress& key)
    {
        recording = id;
        keyPressed (key);
    }

    bool isRecording() const { return recording.isNotEmpty(); }

private:
    struct Row : public juce::Component
    {
        Row (KeybindsPage& o, juce::String i) : owner (o), id (std::move (i))
        {
            addAndMakeVisible (keyButton);
            addAndMakeVisible (reset);
            keyButton.onClick = [this] { owner.startRecording (id); };
            reset.onClick = [this] { owner.resetOne (id); };
        }

        void paint (juce::Graphics& g) override
        {
            const auto* a = keys::Bindings::find (id);
            g.setColour (theme::pal().text);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (a != nullptr ? juce::String (a->label) : id, getLocalBounds().withTrimmedRight (190).reduced (4, 0),
                        juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (2);
            reset.setBounds (r.removeFromRight (58));
            r.removeFromRight (4);
            keyButton.setBounds (r.removeFromRight (124));
        }

        KeybindsPage& owner;
        juce::String id;
        juce::TextButton keyButton, reset { "Reset" };
    };

    void layoutRows()
    {
        const int width = viewport.getWidth() - viewport.getScrollBarThickness();
        int y = 0;
        juce::String group;

        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto* a = keys::Bindings::find (keys::actions()[i].id);
            juce::ignoreUnused (a, group);
            rows[i]->setBounds (0, y, width, 28);
            y += 28;
        }

        holder.setSize (width, y);
    }

    void startRecording (const juce::String& id)
    {
        recording = id;
        status.setText ("Press the new key for this shortcut, or Escape to cancel.", juce::dontSendNotification);
        refresh();
        grabKeyboardFocus();
    }

    void resetOne (const juce::String& id)
    {
        keys::Bindings::get().reset (id);
        recording.clear();

        const auto key = keys::Bindings::get().keyFor (id);
        const auto other = keys::Bindings::get().conflictFor (id, key);
        saveAndRefresh (other.isNotEmpty() ? "The default key is also used by " + other + "." : juce::String ("Back to the default."));
    }

    void assign (const juce::String& id, const juce::KeyPress& key)
    {
        auto& kb = keys::Bindings::get();
        const auto otherId = kb.conflictIdFor (id, key);
        recording.clear();

        if (otherId.isEmpty())
        {
            kb.set (id, key);
            saveAndRefresh ({});
            return;
        }

        const auto* mine = keys::Bindings::find (id);
        const auto* theirs = keys::Bindings::find (otherId);
        const auto keyName = keys::Bindings::describe (key);
        const juce::String myLabel = mine != nullptr ? mine->label : id;
        const juce::String theirLabel = theirs != nullptr ? theirs->label : otherId;

        status.setText (keyName + " is already used by \"" + theirLabel + "\".", juce::dontSendNotification);
        refresh();

        juce::Component::SafePointer<KeybindsPage> safeThis (this);

        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Shortcut already in use",
                                            keyName + " already runs \"" + theirLabel + "\".\n\nUse it for \"" + myLabel
                                                + "\" instead? \"" + theirLabel + "\" will have no key until you give it one.",
                                            "Use it here", "Cancel", this,
                                            juce::ModalCallbackFunction::create ([safeThis, id, otherId, key] (int r)
                                            {
                                                if (r != 1 || safeThis == nullptr)
                                                    return;

                                                auto& kb2 = keys::Bindings::get();
                                                kb2.set (otherId, juce::KeyPress());
                                                kb2.set (id, key);
                                                safeThis->saveAndRefresh ({});
                                            }));
    }

    void saveAndRefresh (const juce::String& message)
    {
        keys::Bindings::get().save (proc.getUiFile());
        status.setText (message, juce::dontSendNotification);
        refresh();
    }

    void refresh()
    {
        const auto& kb = keys::Bindings::get();

        for (size_t i = 0; i < rows.size(); ++i)
        {
            auto& row = *rows[i];
            const bool isRec = recording == row.id;
            row.keyButton.setButtonText (isRec ? juce::String ("Press a key...") : keys::Bindings::describe (kb.keyFor (row.id)));
            row.keyButton.setToggleState (isRec, juce::dontSendNotification);
            row.reset.setEnabled (! kb.isDefault (row.id));
            row.repaint();
        }
    }

    UltrapatcherProcessor& proc;
    juce::Label heading, status;
    juce::TextButton resetAll { "Reset all" };
    juce::Viewport viewport;
    juce::Component holder;
    std::vector<std::unique_ptr<Row>> rows;
    juce::String recording;
};
