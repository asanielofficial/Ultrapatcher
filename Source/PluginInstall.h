#pragma once

#include "PluginCatalog.h"

// Online half of the plugin database: reading GitHub, choosing a release asset for
// this system, downloading it and installing the plugins in it into the user's
// plugin folders. Parsing, choosing and installing take plain data or local files
// so they can be tested without a network.
namespace library
{
    //==========================================================================
    // GitHub
    struct ApiResult
    {
        bool ok = false;
        int status = 0;
        juce::var json;
        juce::String error;
    };

    // Blocking; call from a background thread. A GITHUB_TOKEN environment
    // variable, if set, raises GitHub's rate limit.
    ApiResult githubGet (const juce::String& path);

    // Fill in licence, description, stars, date and the latest release.
    void applyRepoJson (IndexEntry&, const juce::var& repoJson);
    Release parseRelease (const juce::var& releaseJson);

    // Entries found by a topic search. Only repositories with an open-source licence are kept.
    std::vector<IndexEntry> parseSearch (const juce::var& searchJson, const juce::String& topic);

    // Update one entry from GitHub. Returns an error message, or empty on success.
    juce::String refreshEntry (IndexEntry&);

    // Look for new open-source plugins by GitHub topic. Returns an error message or empty.
    juce::String discover (Index&, juce::StringArray& foundNames);

    //==========================================================================
    // Choosing and installing
    struct AssetChoice
    {
        Asset asset;
        int score = 0;
        bool installable = false;     // an archive we can unpack, or an installer we can run here
        bool isInstaller = false;     // an installer program (.exe, .msi, .pkg, .dmg) rather than an archive
        juce::String note;            // why not, or what it is
    };

    // Assets of a release that suit this system, best first. `os` and `arm` are
    // parameters so the choice is testable for every system.
    std::vector<AssetChoice> chooseAssets (const Release&, const juce::StringArray& formats,
                                           const juce::String& os, bool arm);

    // Where a plugin of this extension goes for the current user (no admin rights).
    juce::File userFolderFor (const juce::String& extension, const juce::String& os);

    struct InstallResult
    {
        bool ok = false;
        juce::String error;
        juce::StringArray installed;   // full paths
    };

    // Unpack the archive and copy the plugins in it into the folders returned by
    // `folderFor` (extension, e.g. ".clap" -> folder). Nothing outside those folders is written.
    InstallResult installArchive (const juce::File& archive, const juce::StringArray& wantedExtensions,
                                  const std::function<juce::File (const juce::String&)>& folderFor,
                                  bool includeLadspa);

    //==========================================================================
    // Installer programs
    enum class InstallerKind { none, innoSetup, nsis, msi, exe, pkg, dmg };

    // By file extension; a .exe is opened to see which setup builder made it.
    InstallerKind installerKindFor (const juce::File&);

    // Arguments that make a Windows installer run without its wizard; empty if unknown.
    juce::String silentArguments (InstallerKind);

    // Which installers can be run on this system at all.
    bool canRunInstaller (const juce::String& fileName, const juce::String& os);

    // Run an installer and wait for it. Windows: setup programs run silently when their kind is
    // known, otherwise with their own wizard. macOS: .pkg through the system installer (asks for
    // your password); .dmg is mounted and the .pkg inside installed, or the disk is opened.
    // `usedWizard` says the installer showed its own screens. Blocking; background thread.
    // Returns an error, or empty on success.
    juce::String runInstaller (const juce::File& installer, bool& usedWizard);

    // True for a shared library (.so, .dll, .dylib) that exports "ladspa_descriptor".
    bool looksLikeLadspaPlugin (const juce::File&);

    // Safe to put in a command line or a path.
    juce::String sanitiseFileName (const juce::String&);

    // https only, and only GitHub hosts.
    bool isAllowedDownloadUrl (const juce::String& url);

    // Blocking download with progress (0..1). Returns an error, or empty.
    juce::String downloadAsset (const Asset&, const juce::File& destination,
                                const std::function<bool (double)>& progressAndContinue);
}
