#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class UltrapatcherProcessor;

// The plugin database window: your installed plugins (tags, favourites, ratings,
// notes, filters) and an index of open-source plugins that can be refreshed from
// GitHub and installed. See PluginCatalog.h and PluginInstall.h for the data side.
std::unique_ptr<juce::DocumentWindow> openLibraryWindow (UltrapatcherProcessor&, std::function<void()> onClose, const juce::String& search = {});
