#pragma once

#include "ClapHost.h"
#include "LadspaHost.h"
#include <juce_audio_processors/format/juce_AudioPluginFormatManagerHelpers.h>

// The formats Ultrapatcher can host. Shared by the app and the scanner helper so
// both see exactly the same set.
inline void registerHostedFormats (juce::AudioPluginFormatManager& manager)
{
    juce::addDefaultFormatsToManager (manager);
    manager.addFormat (std::make_unique<ClapPluginFormat>());
    manager.addFormat (std::make_unique<PortableLadspaFormat>());
}
