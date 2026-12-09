#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "Theme.h"

// An on-screen keyboard that fits a number of octaves to its width and lets go
// of its notes when it is closed or replaced.
class PlayKeys : public juce::MidiKeyboardComponent
{
public:
    PlayKeys (juce::MidiKeyboardState& source, int lowOctave, int numOctaves)
        : juce::MidiKeyboardComponent (source, juce::MidiKeyboardComponent::horizontalKeyboard),
          low (juce::jlimit (0, 8, lowOctave)), octaves (juce::jlimit (1, 7, numOctaves))
    {
        setScrollButtonsVisible (false);
        setAvailableRange (low * 12, juce::jmin (127, (low + octaves) * 12));   // ends on a C
        setColour (keyDownOverlayColourId, theme::pal().selection);
        setColour (mouseOverKeyOverlayColourId, theme::pal().selection.withAlpha (0.35f));
    }

    ~PlayKeys() override { focusLost (juce::Component::focusChangedDirectly); }

    void resized() override
    {
        const float white = (float) getWidth() / (float) (octaves * 7 + 1);

        if (white > 1.0f && ! juce::approximatelyEqual (white, getKeyWidth()))
            setKeyWidth (white);   // lays out again
        else
            juce::MidiKeyboardComponent::resized();
    }

private:
    const int low, octaves;
};

//==============================================================================
// One mixer channel standing up: name, pan, fader, mute and solo.
class StripView : public juce::Component
{
public:
    static constexpr int kWidth = 76;

    StripView (const juce::String& title, juce::RangedAudioParameter& volume, juce::RangedAudioParameter& pan,
               juce::RangedAudioParameter& mute, juce::RangedAudioParameter* solo)
    {
        name.setText (title, juce::dontSendNotification);
        name.setJustificationType (juce::Justification::centred);
        name.setFont (classic::font (true));
        name.setMinimumHorizontalScale (0.7f);

        panKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        panKnob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 16);
        fader.setSliderStyle (juce::Slider::LinearVertical);
        fader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 18);

        for (auto* b : { &muteButton, &soloButton })
        {
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        }

        muteButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5a000));
        soloButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4c8dff));

        for (auto* c : std::initializer_list<juce::Component*> { &name, &panKnob, &fader, &muteButton })
            addAndMakeVisible (c);

        panAttachment    = std::make_unique<juce::SliderParameterAttachment> (pan, panKnob);
        volumeAttachment = std::make_unique<juce::SliderParameterAttachment> (volume, fader);
        muteAttachment   = std::make_unique<juce::ButtonParameterAttachment> (mute, muteButton);

        if (solo != nullptr)
        {
            addAndMakeVisible (soloButton);
            soloAttachment = std::make_unique<juce::ButtonParameterAttachment> (*solo, soloButton);
        }
    }

    void setTitle (const juce::String& title) { name.setText (title, juce::dontSendNotification); }

    void paint (juce::Graphics& g) override { theme::panel (g, getLocalBounds().reduced (1, 0)); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (5, 4);
        name.setBounds (area.removeFromTop (18));
        panKnob.setBounds (area.removeFromTop (54));
        auto buttons = area.removeFromBottom (22);

        if (soloAttachment != nullptr)
        {
            muteButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2, 0));
            soloButton.setBounds (buttons.reduced (2, 0));
        }
        else
        {
            muteButton.setBounds (buttons.withSizeKeepingCentre (34, 22));
        }

        area.removeFromBottom (4);
        fader.setBounds (area);
    }

private:
    juce::Label name;
    juce::Slider panKnob, fader;
    juce::TextButton muteButton { "M" }, soloButton { "S" };
    std::unique_ptr<juce::SliderParameterAttachment> panAttachment, volumeAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> muteAttachment, soloAttachment;
};
