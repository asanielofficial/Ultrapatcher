#include "Updater.h"

#include <cstdlib>

namespace
{
   #if ! JUCE_WINDOWS
    // Starts a program that keeps running after we quit (and is not stopped when its handle goes away).
    bool launchDetached (const juce::StringArray& command)
    {
        juce::String line;

        for (const auto& arg : command)
            line << "'" << arg.replace ("'", "'\\''") << "' ";

        line << ">/dev/null 2>&1 &";
        return std::system (line.toRawUTF8()) == 0;
    }
   #endif
}

namespace updater
{
Version Version::parse (const juce::String& text)
{
    auto s = text.trim();

    if (s.startsWithIgnoreCase ("v"))
        s = s.substring (1);

    s = s.upToFirstOccurrenceOf ("-", false, false).upToFirstOccurrenceOf ("+", false, false);

    const auto parts = juce::StringArray::fromTokens (s, ".", "");
    Version v;
    v.major = parts[0].getIntValue();
    v.minor = parts[1].getIntValue();
    v.patch = parts[2].getIntValue();
    return v;
}

bool Version::operator> (const Version& o) const
{
    if (major != o.major) return major > o.major;
    if (minor != o.minor) return minor > o.minor;
    return patch > o.patch;
}

bool Version::operator== (const Version& o) const { return major == o.major && minor == o.minor && patch == o.patch; }
juce::String Version::toString() const { return juce::String (major) + "." + juce::String (minor) + "." + juce::String (patch); }

bool isNewer (const juce::String& candidateTag, const juce::String& currentVersion)
{
    return Version::parse (candidateTag) > Version::parse (currentVersion);
}

juce::String currentOs()
{
   #if JUCE_WINDOWS
    return "windows";
   #elif JUCE_MAC
    return "macos";
   #else
    return "linux";
   #endif
}

Flavour currentFlavour()
{
   #if JUCE_WINDOWS
    return Flavour::windows;
   #elif JUCE_MAC
    return Flavour::macos;
   #else
    if (juce::SystemStats::getEnvironmentVariable ("APPIMAGE", {}).isNotEmpty())
        return Flavour::linuxAppImage;

    const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();

    if (exe.startsWith ("/usr/") && ! exe.startsWith ("/usr/local/"))
        return Flavour::linuxDeb;

    return Flavour::linuxPortable;
   #endif
}

library::Asset chooseInstaller (const library::Release& release, Flavour flavour)
{
    const auto wanted = [flavour]() -> juce::String
    {
        switch (flavour)
        {
            case Flavour::windows:       return "Ultrapatcher-Windows-Setup.exe";
            case Flavour::macos:         return "Ultrapatcher-macOS.pkg";
            case Flavour::linuxDeb:      return "Ultrapatcher-Linux.deb";
            case Flavour::linuxAppImage: return "Ultrapatcher-Linux-x86_64.AppImage";
            case Flavour::linuxPortable: break;
        }

        return {};
    }();

    if (wanted.isNotEmpty())
        for (const auto& a : release.assets)
            if (a.name.equalsIgnoreCase (wanted))
                return a;

    return {};
}

Info parseReleases (const juce::var& json, const juce::String& currentVersion, Flavour flavour)
{
    Info info;

    if (auto* list = json.getArray())
    {
        for (const auto& r : *list)
        {
            if (static_cast<bool> (r.getProperty ("draft", false)))
                continue;

            const auto release = library::parseRelease (r);

            if (release.tag.isEmpty())
                continue;

            info.ok = true;
            info.tag = release.tag;
            info.notes = r.getProperty ("body", {}).toString();
            info.page = r.getProperty ("html_url", {}).toString();
            info.newer = isNewer (release.tag, currentVersion);
            info.asset = chooseInstaller (release, flavour);
            return info;
        }

        info.error = "No releases have been published yet";
        return info;
    }

    info.error = "GitHub's answer was not a list of releases";
    return info;
}

Info check (const juce::String& currentVersion)
{
    const auto result = library::githubGet ("/repos/" + juce::String (repository()) + "/releases?per_page=10");

    if (! result.ok)
    {
        Info info;
        info.error = result.status == 404 ? "The release page cannot be read (is the repository public?)"
                                          : result.error.isNotEmpty() ? result.error : "Could not reach GitHub";
        return info;
    }

    return parseReleases (result.json, currentVersion, currentFlavour());
}

Plan planFor (Flavour flavour, const juce::File& file, const juce::String& appImagePath, bool standalone)
{
    Plan plan;
    plan.closesApp = standalone;

    switch (flavour)
    {
        case Flavour::windows:
            plan.description = standalone ? "Ultrapatcher closes, the installer updates it and starts it again."
                                          : "The installer starts. Close your host before continuing, since it has Ultrapatcher loaded.";
            break;

        case Flavour::macos:
            plan.description = "The macOS Installer opens. It asks for your password to finish.";
            break;

        case Flavour::linuxDeb:
            plan.command = { "pkexec", "apt-get", "install", "-y", file.getFullPathName() };
            plan.closesApp = false;
            plan.description = "Your system asks for your password, then installs the package. Restart Ultrapatcher afterwards.";
            break;

        case Flavour::linuxAppImage:
            plan.replacesAppImage = appImagePath.isNotEmpty();
            plan.description = "The AppImage file is replaced and started again.";
            plan.closesApp = standalone;
            break;

        case Flavour::linuxPortable:
            break;
    }

    return plan;
}

juce::String apply (const Plan& plan, const juce::File& file, const juce::String& appImagePath)
{
    if (! file.existsAsFile())
        return "The downloaded file is missing";

   #if JUCE_WINDOWS
    // Inno Setup: close Ultrapatcher if needed, run with progress only, start it again afterwards.
    const juce::String args = plan.closesApp ? "/SILENT /CLOSEAPPLICATIONS /RESTARTAPPLICATIONS /NORESTART" : "";

    if (! file.startAsProcess (args))
        return "Could not start the installer";

    return {};
   #else
    if (plan.replacesAppImage)
    {
        const juce::File target (appImagePath);
        const auto staged = target.getSiblingFile (target.getFileName() + ".new");

        if (! file.copyFileTo (staged))
            return "Could not write next to " + target.getFullPathName();

        juce::ChildProcess chmod;
        chmod.start (juce::StringArray { "chmod", "+x", staged.getFullPathName() });
        chmod.waitForProcessToFinish (5000);

        if (! staged.moveFileTo (target))
            return "Could not replace " + target.getFullPathName();

        if (! launchDetached ({ target.getFullPathName() }))
            return "Updated, but could not start the new version";

        return {};
    }

    if (plan.command.isEmpty())
    {
        if (! file.startAsProcess())
            return "Could not open the installer";

        return {};
    }

    // Package manager with a password prompt; fall back to the file manager.
    if (! launchDetached (plan.command))
        return file.startAsProcess() ? juce::String() : juce::String ("Could not start the installer");

    return {};
   #endif
}
}
