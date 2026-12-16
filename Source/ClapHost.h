#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// CLAP (https://cleveraudio.org) hosting. JUCE has no CLAP host, so this adds a
// juce::AudioPluginFormat of our own; scanned plugins show up in the plugin list
// and load into the graph exactly like VST3 / LV2 / AU ones.
//
// Supported: audio ports (any number of buses: sidechains, multi-out), note
// ports (CLAP and MIDI dialects), parameters (both directions), state, latency,
// tail, transport, timer-support and a floating plugin window. Not supported
// yet: embedded windows, posix-fd-support, voice info / note expressions and
// per-note parameter modulation.
class ClapPluginFormat : public juce::AudioPluginFormat
{
public:
    ClapPluginFormat();
    ~ClapPluginFormat() override;

    static juce::String getFormatName() { return "CLAP"; }

    juce::String getName() const override { return getFormatName(); }
    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>&, const juce::String& fileOrIdentifier) override;
    bool fileMightContainThisPluginType (const juce::String& fileOrIdentifier) override;
    juce::String getNameOfPluginFromIdentifier (const juce::String& fileOrIdentifier) override;
    bool pluginNeedsRescanning (const juce::PluginDescription&) override;
    bool doesPluginStillExist (const juce::PluginDescription&) override;
    bool canScanForPlugins() const override { return true; }
    bool isTrivialToScan() const override { return false; }
    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool recursive, bool allowAsync) override;
    juce::FileSearchPath getDefaultLocationsToSearch() override;
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override { return false; }

private:
    void createPluginInstance (const juce::PluginDescription&, double sampleRate, int blockSize,
                               PluginCreationCallback) override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClapPluginFormat)
};
