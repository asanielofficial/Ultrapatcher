#pragma once

#include "PluginProcessor.h"
#include "MidiLearnUi.h"
#include "Theme.h"

// Every MIDI mapping in one list, plus MIDI feedback and the OSC port.
class MappingsPage : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener, private juce::Timer
{
public:
    explicit MappingsPage (UltrapatcherProcessor& p) : proc (p)
    {
        for (auto* l : { &heading, &oscLabel, &lastLabel, &helpLabel })
            addAndMakeVisible (l);

        heading.setText ("MIDI mappings (right-click a macro or a panel control to learn)", juce::dontSendNotification);
        heading.setFont (classic::font (true));
        oscLabel.setText ("OSC port (0 is off)", juce::dontSendNotification);
        helpLabel.setText ("OSC: /macro/N takes 0 to 1 (N counts from 1); /macro/N/toggle flips it.", juce::dontSendNotification);
        helpLabel.setMinimumHorizontalScale (0.8f);

        feedbackToggle.setToggleState (proc.isMidiFeedback(), juce::dontSendNotification);
        feedbackToggle.onClick = [this] { proc.setMidiFeedback (feedbackToggle.getToggleState()); };
        addAndMakeVisible (feedbackToggle);

        oscPort.setText (juce::String (proc.getOscPort()), false);
        oscPort.setInputRestrictions (5, "0123456789");
        addAndMakeVisible (oscPort);
        applyButton.onClick = [this]
        {
            const bool ok = proc.setOscPort (oscPort.getText().getIntValue());
            oscStatus.setText (ok ? (proc.getOscPort() > 0 ? "Listening" : "Off") : "Could not open that port", juce::dontSendNotification);
        };
        addAndMakeVisible (applyButton);
        addAndMakeVisible (oscStatus);
        oscStatus.setText (proc.getOscPort() > 0 ? "Listening" : "Off", juce::dontSendNotification);

        clearAll.onClick = [this]
        {
            for (const auto& b : proc.getMidiBindings())
                proc.removeMidiBinding (b.slot);
        };
        addAndMakeVisible (clearAll);

        list.setModel (this);
        list.setRowHeight (28);
        addAndMakeVisible (list);
        proc.addChangeListener (this);
        refresh();
        startTimerHz (4);
    }

    ~MappingsPage() override { proc.removeChangeListener (this); list.setModel (nullptr); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        heading.setBounds (r.removeFromTop (22));
        clearAll.setBounds (r.removeFromBottom (26).removeFromLeft (110));
        r.removeFromBottom (6);
        auto osc = r.removeFromBottom (28);
        oscLabel.setBounds (osc.removeFromLeft (130));
        oscPort.setBounds (osc.removeFromLeft (70));
        applyButton.setBounds (osc.removeFromLeft (64).reduced (4, 0));
        oscStatus.setBounds (osc);
        helpLabel.setBounds (r.removeFromBottom (22));
        feedbackToggle.setBounds (r.removeFromBottom (26));
        lastLabel.setBounds (r.removeFromBottom (22));
        list.setBounds (r.reduced (0, 4));
    }

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

private:
    class Row : public juce::Component
    {
    public:
        Row (MappingsPage& o) : owner (o)
        {
            edit.onClick = [this]
            {
                juce::CallOutBox::launchAsynchronously (std::make_unique<MidiBindingEditor> (owner.proc, slot), edit.getScreenBounds(), nullptr);
            };
            clear.onClick = [this] { owner.proc.removeMidiBinding (slot); };
            addAndMakeVisible (edit);
            addAndMakeVisible (clear);
        }

        void set (int s, const juce::String& t, bool selected)
        {
            slot = s; text = t; isSelected = selected; repaint();
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::pal().text);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (text, getLocalBounds().withTrimmedRight (130).reduced (6, 0), juce::Justification::centredLeft, true);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (2);
            clear.setBounds (r.removeFromRight (60));
            r.removeFromRight (4);
            edit.setBounds (r.removeFromRight (60));
        }

        MappingsPage& owner;
        int slot = 0;
        juce::String text;
        bool isSelected = false;
        juce::TextButton edit { "Edit" }, clear { "Clear" };
    };

    void refresh()
    {
        bindings = proc.getMidiBindings();
        std::sort (bindings.begin(), bindings.end(), [] (const auto& a, const auto& b) { return a.slot < b.slot; });
        list.updateContent();
        list.repaint();
    }

    int getNumRows() override { return (int) bindings.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}

    juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override
    {
        if (! juce::isPositiveAndBelow (row, (int) bindings.size()))
        {
            delete existing;
            return nullptr;
        }

        auto* c = dynamic_cast<Row*> (existing);

        if (c == nullptr)
        {
            delete existing;
            c = new Row (*this);
        }

        const auto& b = bindings[(size_t) row];
        c->set (b.slot, proc.getSourceName (b.slot) + "  \xe2\x86\x90  " + proc.describeMidi (b), selected);
        return c;
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void timerCallback() override
    {
        const auto midi = proc.getLastMidiText(), osc = proc.getLastOscText();
        lastLabel.setText ("Last MIDI: " + (midi.isEmpty() ? juce::String ("none") : midi) + "     Last OSC: " + (osc.isEmpty() ? juce::String ("none") : osc),
                           juce::dontSendNotification);
    }

    UltrapatcherProcessor& proc;
    std::vector<UltrapatcherProcessor::MidiBinding> bindings;
    juce::Label heading, oscLabel, lastLabel, helpLabel, oscStatus;
    juce::ToggleButton feedbackToggle { "MIDI feedback: send mapped macro values out as CC (for motorised faders and LED rings)" };
    juce::TextEditor oscPort;
    juce::TextButton applyButton { "Apply" }, clearAll { "Clear all" };
    juce::ListBox list;
};
