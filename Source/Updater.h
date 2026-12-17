#pragma once

#include "PluginInstall.h"

// Keeping Ultrapatcher itself up to date: read the newest release from GitHub,
// pick the installer made for this system, download it and hand it to the
// system. The choosing and comparing parts take plain data so they can be tested
// without a network.
namespace updater
{
    // GitHub repository whose releases are checked.
    inline const char* repository() { return "asanielofficial/Ultrapatcher"; }

    // "v0.9.1", "0.10.0-beta" -> {0,9,1}. Anything unreadable is {0,0,0}.
    struct Version
    {
        int major = 0, minor = 0, patch = 0;
        static Version parse (const juce::String&);
        bool operator> (const Version&) const;
        bool operator== (const Version&) const;
        juce::String toString() const;
    };

    bool isNewer (const juce::String& candidateTag, const juce::String& currentVersion);

    // How this copy of Ultrapatcher is installed, which decides what an update can do.
    enum class Flavour { windows, macos, linuxDeb, linuxAppImage, linuxPortable };

    Flavour currentFlavour();
    juce::String currentOs();

    // The installer file of a release for this system, or none (empty name).
    library::Asset chooseInstaller (const library::Release&, Flavour);

    struct Info
    {
        bool ok = false;
        juce::String error;
        bool newer = false;
        juce::String tag, notes, page;
        library::Asset asset;          // empty name: nothing to install automatically here
    };

    // The newest published release (pre-releases included) out of GitHub's list.
    Info parseReleases (const juce::var& releasesJson, const juce::String& currentVersion, Flavour);

    // Blocking; call from a background thread.
    Info check (const juce::String& currentVersion);

    // What launching the downloaded file does, for the confirmation text.
    struct Plan
    {
        juce::StringArray command;     // empty: open the file with the system
        bool replacesAppImage = false;
        bool closesApp = false;
        juce::String description;
    };

    Plan planFor (Flavour, const juce::File& downloaded, const juce::String& appImagePath, bool standalone);

    // Start the installer. Returns an error, or empty when it has been started.
    // The caller quits the application afterwards when `closesApp` is set.
    juce::String apply (const Plan&, const juce::File& downloaded, const juce::String& appImagePath);
}
