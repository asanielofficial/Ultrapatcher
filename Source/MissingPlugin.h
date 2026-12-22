#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Stands in for a plugin that is not installed on this computer. Audio passes straight
// through, so the patch still sounds right around it, and the plugin's saved state is kept
// byte for byte so it comes back when the plugin is installed and the preset is opened again.
class MissingPluginProcessor final : public juce::AudioProcessor
{
public:
    MissingPluginProcessor (const juce::PluginDescription& d, const juce::MemoryBlock& state)
        : juce::AudioProcessor (makeBuses (d)), desc (d), saved (state)
    {
    }

    const juce::String getName() const override { return desc.name; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
            buffer.clear (ch, 0, buffer.getNumSamples());

        midi.clear();
    }

    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool acceptsMidi() const override { return desc.isInstrument; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override { dest.append (saved.getData(), saved.getSize()); }
    void setStateInformation (const void*, int) override {}   // never replaces what the real plugin saved

private:
    static BusesProperties makeBuses (const juce::PluginDescription& d)
    {
        BusesProperties props;

        if (d.numInputChannels > 0 || ! d.isInstrument)
            props = props.withInput ("In", juce::AudioChannelSet::stereo(), true);

        return props.withOutput ("Out", juce::AudioChannelSet::stereo(), true);
    }

    juce::PluginDescription desc;
    juce::MemoryBlock saved;
};
