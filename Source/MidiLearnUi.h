#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

// Edits the MIDI binding of one macro: learn it, then set channel, mode and range.
class MidiBindingEditor : public juce::Component, private juce::Timer
{
public:
    MidiBindingEditor (UltrapatcherProcessor& p, int macroSlot) : proc (p), slot (macroSlot)
    {
        title.setText ("MIDI for " + proc.getSourceName (slot), juce::dontSendNotification);
        title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        addAndMakeVisible (title);
        addAndMakeVisible (status);
        status.setMinimumHorizontalScale (0.8f);

        learnButton.onClick = [this]
        {
            if (proc.getMidiLearnSlot() == slot) proc.stopMidiLearn();
            else                                 proc.startMidiLearn (slot);
        };
        removeButton.onClick = [this] { proc.stopMidiLearn(); proc.removeMidiBinding (slot); load(); };
        addAndMakeVisible (learnButton);
        addAndMakeVisible (removeButton);

        channelBox.addItem ("Any channel", 1);

        for (int c = 1; c <= 16; ++c)
            channelBox.addItem ("Channel " + juce::String (c), c + 1);

        modeBox.addItemList ({ "Absolute", "Relative (encoder)", "Toggle", "Momentary" }, 1);
        addAndMakeVisible (channelBox);
        addAndMakeVisible (modeBox);

        for (auto* s : { &lowSlider, &highSlider })
        {
            s->setRange (0.0, 1.0, 0.01);
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 20);
            addAndMakeVisible (s);
        }

        lowSlider.setTextValueSuffix ("  min");
        highSlider.setTextValueSuffix ("  max");
        invertToggle.setButtonText ("Invert");
        addAndMakeVisible (invertToggle);

        const auto apply = [this]
        {
            if (loading)
                return;

            for (auto b : proc.getMidiBindings())
                if (b.slot == slot)
                {
                    b.channel = channelBox.getSelectedId() - 1;
                    b.mode = modeBox.getSelectedId() - 1;
                    b.low = (float) lowSlider.getValue();
                    b.high = (float) highSlider.getValue();
                    b.invert = invertToggle.getToggleState();
                    proc.setMidiBinding (b);
                }
        };

        channelBox.onChange = apply;
        modeBox.onChange = apply;
        lowSlider.onValueChange = apply;
        highSlider.onValueChange = apply;
        invertToggle.onClick = apply;

        load();
        setSize (320, 214);
        startTimerHz (10);
    }

    ~MidiBindingEditor() override { if (proc.getMidiLearnSlot() == slot) proc.stopMidiLearn(); }

    void paint (juce::Graphics& g) override { theme::panel (g, getLocalBounds()); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        title.setBounds (r.removeFromTop (22));
        status.setBounds (r.removeFromTop (22));
        r.removeFromTop (4);
        auto row = r.removeFromTop (26);
        learnButton.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (2, 0));
        removeButton.setBounds (row.reduced (2, 0));
        r.removeFromTop (6);
        auto two = r.removeFromTop (26);
        channelBox.setBounds (two.removeFromLeft (two.getWidth() / 2).reduced (2, 0));
        modeBox.setBounds (two.reduced (2, 0));
        r.removeFromTop (4);
        lowSlider.setBounds (r.removeFromTop (24));
        highSlider.setBounds (r.removeFromTop (24));
        invertToggle.setBounds (r.removeFromTop (24));
    }

private:
    void load()
    {
        loading = true;
        bound = false;
        lowSlider.setValue (0.0, juce::dontSendNotification);
        highSlider.setValue (1.0, juce::dontSendNotification);

        for (const auto& b : proc.getMidiBindings())
            if (b.slot == slot)
            {
                bound = true;
                text = proc.describeMidi (b);
                channelBox.setSelectedId (b.channel + 1, juce::dontSendNotification);
                modeBox.setSelectedId (b.mode + 1, juce::dontSendNotification);
                lowSlider.setValue (b.low, juce::dontSendNotification);
                highSlider.setValue (b.high, juce::dontSendNotification);
                invertToggle.setToggleState (b.invert, juce::dontSendNotification);
            }

        for (auto* c : std::initializer_list<juce::Component*> { &channelBox, &modeBox, &lowSlider, &highSlider, &invertToggle, &removeButton })
            c->setEnabled (bound);

        loading = false;
    }

    void timerCallback() override
    {
        const bool learning = proc.getMidiLearnSlot() == slot;
        learnButton.setButtonText (learning ? "Waiting... (cancel)" : bound ? "Learn again" : "Learn");

        if (! learning && ! bound)
            load();   // a message arrived and was bound
        else if (! learning && text.isEmpty())
            load();

        status.setText (learning ? "Move a knob or press a key on your controller..."
                                 : bound ? text : "Not mapped. Last message: " + proc.getLastMidiText(),
                        juce::dontSendNotification);
    }

    UltrapatcherProcessor& proc;
    int slot;
    bool loading = false, bound = false;
    juce::String text;
    juce::Label title, status;
    juce::TextButton learnButton { "Learn" }, removeButton { "Remove" };
    juce::ComboBox channelBox, modeBox;
    juce::Slider lowSlider, highSlider;
    juce::ToggleButton invertToggle;
};

// The menu entries every macro control offers, and what they do.
inline void addMidiMenuItems (juce::PopupMenu& menu, UltrapatcherProcessor& proc, int slot, int firstId)
{
    const bool learning = proc.getMidiLearnSlot() == slot;
    bool bound = false;
    juce::String text;

    for (const auto& b : proc.getMidiBindings())
        if (b.slot == slot)
        {
            bound = true;
            text = proc.describeMidi (b);
        }

    menu.addItem (firstId, learning ? "Cancel MIDI learn" : "MIDI learn");
    menu.addItem (firstId + 1, bound ? "MIDI: " + text + "..." : "MIDI settings...", bound);
    menu.addItem (firstId + 2, "Clear MIDI", bound);
}

inline bool handleMidiMenu (UltrapatcherProcessor& proc, int slot, int result, int firstId, juce::Rectangle<int> anchor)
{
    switch (result - firstId)
    {
        case 0: if (proc.getMidiLearnSlot() == slot) proc.stopMidiLearn(); else proc.startMidiLearn (slot);
                juce::CallOutBox::launchAsynchronously (std::make_unique<MidiBindingEditor> (proc, slot), anchor, nullptr);
                return true;
        case 1: juce::CallOutBox::launchAsynchronously (std::make_unique<MidiBindingEditor> (proc, slot), anchor, nullptr); return true;
        case 2: proc.removeMidiBinding (slot); return true;
        default: return false;
    }
}
