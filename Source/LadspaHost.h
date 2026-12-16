#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// LADSPA hosting on Windows, macOS and Linux (JUCE's own LADSPA format is Linux-only).
class PortableLadspaFormat : public juce::AudioPluginFormat
{
public:
    PortableLadspaFormat() = default;

    static juce::String getFormatName()                   { return "LADSPA"; }
    juce::String getName() const override                 { return getFormatName(); }
    bool canScanForPlugins() const override               { return true; }
    bool isTrivialToScan() const override                 { return false; }

    void findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>&, const juce::String& fileOrIdentifier) override;
    bool fileMightContainThisPluginType (const juce::String& fileOrIdentifier) override;
    juce::String getNameOfPluginFromIdentifier (const juce::String& fileOrIdentifier) override;
    bool pluginNeedsRescanning (const juce::PluginDescription&) override;
    juce::StringArray searchPathsForPlugins (const juce::FileSearchPath&, bool recursive, bool) override;
    bool doesPluginStillExist (const juce::PluginDescription&) override;
    juce::FileSearchPath getDefaultLocationsToSearch() override;

private:
    void createPluginInstance (const juce::PluginDescription&, double initialSampleRate,
                               int initialBufferSize, PluginCreationCallback) override;
    bool requiresUnblockedMessageThreadDuringCreation (const juce::PluginDescription&) const override;
    void recursiveFileSearch (juce::StringArray&, const juce::File&, bool recursive);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PortableLadspaFormat)
};
