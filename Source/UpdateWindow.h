#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class UltrapatcherProcessor;

// The "Updates" window: shows what is installed and what is newest, and downloads
// and starts the installer for this system.
std::unique_ptr<juce::DocumentWindow> openUpdateWindow (UltrapatcherProcessor&, std::function<void()> onClose);

// Quietly look for a newer version once per run; calls `found` (message thread)
// only when one is available that the user has not skipped.
void checkForUpdateAtStart (UltrapatcherProcessor&, std::function<void()> found);
