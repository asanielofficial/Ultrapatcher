#include "PluginInstall.h"

#include <juce_cryptography/juce_cryptography.h>
#include <cstring>

#if JUCE_WINDOWS
 #include <windows.h>
 #include <shellapi.h>
#endif

namespace library
{
//==============================================================================
ApiResult githubGet (const juce::String& path)
{
    ApiResult result;

    juce::String headers = "Accept: application/vnd.github+json\r\nUser-Agent: Ultrapatcher\r\nX-GitHub-Api-Version: 2022-11-28";
    const auto token = juce::SystemStats::getEnvironmentVariable ("GITHUB_TOKEN", "");

    if (token.isNotEmpty())
        headers << "\r\nAuthorization: Bearer " << token;

    int status = 0;
    juce::URL url ("https://api.github.com" + path);

    auto stream = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                             .withExtraHeaders (headers)
                                             .withConnectionTimeoutMs (12000)
                                             .withStatusCode (&status));

    result.status = status;

    if (stream == nullptr)
    {
        result.error = "Could not reach GitHub";
        return result;
    }

    const auto text = stream->readEntireStreamAsString();

    if (status == 403 || status == 429)
    {
        result.error = "GitHub refused the request (403): probably its rate limit. Try later, or set GITHUB_TOKEN.";
        return result;
    }

    if (status < 200 || status >= 300)
    {
        result.error = "GitHub answered " + juce::String (status);
        return result;
    }

    result.json = juce::JSON::parse (text);
    result.ok = ! result.json.isVoid();

    if (! result.ok)
        result.error = "GitHub's answer could not be read";

    return result;
}

void applyRepoJson (IndexEntry& e, const juce::var& repo)
{
    const auto spdx = repo["license"]["spdx_id"].toString();

    if (spdx.isNotEmpty() && spdx != "NOASSERTION")
        e.licence = spdx;

    if (e.description.isEmpty())
        e.description = repo["description"].toString();

    e.stars = (int) repo["stargazers_count"];
    e.updated = repo["pushed_at"].toString().substring (0, 10);

    if (e.homepage.isEmpty())
        e.homepage = repo["homepage"].toString();

    if (e.vendor.isEmpty())
        e.vendor = repo["owner"]["login"].toString();
}

Release parseRelease (const juce::var& json)
{
    Release r;
    r.tag = json["tag_name"].toString();
    r.published = json["published_at"].toString().substring (0, 10);

    if (auto* assets = json["assets"].getArray())
        for (const auto& a : *assets)
        {
            Asset asset;
            asset.name = a["name"].toString();
            asset.url = a["browser_download_url"].toString();
            asset.size = (juce::int64) a["size"];

            auto digest = a["digest"].toString();

            if (digest.startsWithIgnoreCase ("sha256:"))
                asset.sha256 = digest.fromFirstOccurrenceOf (":", false, false).toLowerCase();

            if (asset.name.isNotEmpty() && asset.url.isNotEmpty())
                r.assets.push_back (asset);
        }

    return r;
}

std::vector<IndexEntry> parseSearch (const juce::var& json, const juce::String& topic)
{
    std::vector<IndexEntry> found;

    juce::String format;
    if (topic.contains ("clap"))   format = "CLAP";
    else if (topic.contains ("lv2")) format = "LV2";
    else if (topic.contains ("ladspa")) format = "LADSPA";
    else if (topic.contains ("vst3")) format = "VST3";

    if (auto* items = json["items"].getArray())
        for (const auto& item : *items)
        {
            if ((bool) item["fork"] || (bool) item["archived"])
                continue;

            const auto spdx = item["license"]["spdx_id"].toString();

            if (! isOpenLicence (spdx))
                continue;

            IndexEntry e;
            e.repo = item["full_name"].toString();
            e.id = e.repo;
            e.name = item["name"].toString();
            e.source = "GitHub releases";
            e.formats.addIfNotAlreadyThere (format);
            applyRepoJson (e, item);

            for (const auto& t : toStrings (item["topics"]))
                if (t != topic)
                    e.tags.add (t);

            const auto text = (e.name + " " + e.description + " " + e.tags.joinIntoString (" ")).toLowerCase();
            e.kind = text.contains ("synth") || text.contains ("instrument") || text.contains ("sampler") ? "Instrument" : "Effect";
            e.category = kinds::categoryFromText (text);

            if (e.category.isEmpty())
                e.category = e.kind == "Instrument" ? "Synth" : "Other";

            if (e.name.isNotEmpty())
                found.push_back (std::move (e));
        }

    return found;
}

juce::String refreshEntry (IndexEntry& e)
{
    if (e.repo.isEmpty())
        return "This entry has no GitHub repository";

    // An entry with a release tag is a build made for the index (it may live in a repository that has
    // other releases), so its details are kept as written and only that release is read.
    if (e.releaseTag.isEmpty())
    {
        auto repo = githubGet ("/repos/" + e.repo);

        if (! repo.ok)
            return repo.error;

        applyRepoJson (e, repo.json);
    }

    auto release = githubGet ("/repos/" + e.repo + (e.releaseTag.isNotEmpty() ? "/releases/tags/" + juce::URL::addEscapeChars (e.releaseTag, false)
                                                                               : juce::String ("/releases/latest")));

    if (release.ok)
        e.release = parseRelease (release.json);
    else if (release.status != 404)
        return release.error;
    else
        e.release = {};

    e.refreshed = true;
    return {};
}

juce::String discover (Index& index, juce::StringArray& names)
{
    juce::String error;

    for (const auto* topic : { "clap-plugin", "lv2-plugin", "ladspa-plugins", "vst3-plugin" })
    {
        auto result = githubGet ("/search/repositories?q=topic:" + juce::String (topic)
                                 + "&sort=stars&order=desc&per_page=30");

        if (! result.ok)
        {
            error = result.error;
            break;
        }

        for (auto& e : parseSearch (result.json, topic))
        {
            if (auto* existing = index.find (e.id))
            {
                // Known already: only learn the format.
                for (const auto& f : e.formats)
                    existing->formats.addIfNotAlreadyThere (f);

                continue;
            }

            names.add (e.name);
            index.put (e);
        }
    }

    index.save();
    return error;
}

//==============================================================================
std::vector<AssetChoice> chooseAssets (const Release& release, const juce::StringArray& formats,
                                       const juce::String& os, bool arm)
{
    std::vector<AssetChoice> list;

    const juce::StringArray windowsWords { "win", "windows", "msvc", ".exe", ".msi" };
    const juce::StringArray macWords { "mac", "macos", "osx", "darwin", "universal" };
    const juce::StringArray linuxWords { "linux", "ubuntu", "debian", "appimage", "amd64", "x86_64-linux" };

    const auto hasWord = [] (const juce::String& name, const juce::StringArray& words)
    {
        for (const auto& w : words)
            if (name.containsIgnoreCase (w))
                return true;

        return false;
    };

    for (const auto& a : release.assets)
    {
        const auto name = a.name.toLowerCase();
        AssetChoice c;
        c.asset = a;

        const bool zip = name.endsWith (".zip");
        const bool tar = name.endsWith (".tar.gz") || name.endsWith (".tgz");
        const bool installer = name.endsWith (".exe") || name.endsWith (".msi") || name.endsWith (".pkg") || name.endsWith (".dmg")
                            || name.endsWith (".deb") || name.endsWith (".rpm") || name.endsWith (".appimage") || name.endsWith (".snap");

        if (name.contains ("source") || name.contains ("src") || name.endsWith (".sig") || name.endsWith (".sha256")
            || name.endsWith (".txt") || name.endsWith (".asc") || name.endsWith (".md5") || name.endsWith (".yml"))
            continue;

        if (! (zip || tar || installer))
            continue;

        const bool forWindows = hasWord (name, windowsWords);
        const bool forMac = hasWord (name, macWords);
        const bool forLinux = hasWord (name, linuxWords);
        const bool anyOs = ! forWindows && ! forMac && ! forLinux;

        const bool matches = os == "windows" ? forWindows : os == "macos" ? forMac : forLinux;

        if (! matches && ! anyOs)
            continue;   // another system's file

        const bool isArm = name.contains ("arm64") || name.contains ("aarch64") || name.contains ("arm-");

        if (isArm != arm && ! name.contains ("universal"))
        {
            if (isArm)
                continue;

            if (arm && ! anyOs && os != "macos")
                continue;
        }

        c.score = matches ? 20 : 0;
        c.score += (isArm == arm) ? 4 : 0;

        for (const auto& f : formats)
            if (name.contains (f.toLowerCase()))
                c.score += 6;

        if (installer)
        {
            c.isInstaller = true;
            c.installable = canRunInstaller (name, os);
            c.note = c.installable ? "installer: runs after you confirm"
                                   : "installer: open the page and run it yourself";
            c.score -= c.installable ? 2 : 10;
        }
        else
        {
            c.installable = true;
            c.note = zip ? "zip archive" : "tar.gz archive";
            c.score += 3;
        }

        list.push_back (std::move (c));
    }

    std::stable_sort (list.begin(), list.end(), [] (const AssetChoice& a, const AssetChoice& b) { return a.score > b.score; });
    return list;
}

juce::File userFolderFor (const juce::String& ext, const juce::String& os)
{
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    const auto e = ext.toLowerCase();

    if (os == "windows")
    {
        const auto localText = juce::SystemStats::getEnvironmentVariable ("LOCALAPPDATA", "");
        const auto local = localText.isNotEmpty() ? juce::File (localText) : juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getSiblingFile ("Local");
        const auto roaming = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);

        if (e == ".clap") return local.getChildFile ("Programs/Common/CLAP");
        if (e == ".vst3") return local.getChildFile ("Programs/Common/VST3");
        if (e == ".lv2")  return roaming.getChildFile ("LV2");
        return local.getChildFile ("LADSPA");
    }

    if (os == "macos")
    {
        const auto base = home.getChildFile ("Library/Audio/Plug-Ins");

        if (e == ".clap")      return base.getChildFile ("CLAP");
        if (e == ".vst3")      return base.getChildFile ("VST3");
        if (e == ".lv2")       return base.getChildFile ("LV2");
        if (e == ".component") return base.getChildFile ("Components");
        return base.getChildFile ("LADSPA");
    }

    if (e == ".clap") return home.getChildFile (".clap");
    if (e == ".vst3") return home.getChildFile (".vst3");
    if (e == ".lv2")  return home.getChildFile (".lv2");
    return home.getChildFile (".ladspa");
}

bool isAllowedDownloadUrl (const juce::String& urlText)
{
    const juce::URL url (urlText);
    const auto host = url.getDomain().toLowerCase();

    return urlText.startsWithIgnoreCase ("https://")
        && (host == "github.com" || host == "objects.githubusercontent.com" || host == "release-assets.githubusercontent.com");
}

//==============================================================================
namespace
{
    // Unpack a zip into `target`, refusing any entry that would land outside it.
    juce::String unzip (const juce::File& archive, const juce::File& target)
    {
        juce::ZipFile zip (archive);

        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* entry = zip.getEntry (i);

            if (entry == nullptr)
                continue;

            const auto name = entry->filename;

            if (name.startsWithChar ('/') || name.contains ("..") || name.contains (":") || name.contains ("\\"))
                return "The archive contains an unsafe path (" + name + ")";

            const auto out = target.getChildFile (name);

            if (! out.isAChildOf (target))
                return "The archive contains an unsafe path (" + name + ")";

            if (name.endsWithChar ('/'))
            {
                out.createDirectory();
                continue;
            }

            out.getParentDirectory().createDirectory();

            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            juce::FileOutputStream os (out);

            if (in == nullptr || ! os.openedOk())
                return "Could not unpack " + name;

            os.writeFromInputStream (*in, -1);
        }

        return {};
    }

    juce::String untar (const juce::File& archive, const juce::File& target)
    {
        juce::ChildProcess process;
        const auto cmd = juce::StringArray { "tar", "-xzf", archive.getFullPathName(), "-C", target.getFullPathName() };

        if (! process.start (cmd))
            return "tar is not available to unpack this archive";

        process.readAllProcessOutput();

        if (process.waitForProcessToFinish (120000) && process.getExitCode() == 0)
            return {};

        return "Could not unpack the archive";
    }

    void collect (const juce::File& dir, const juce::StringArray& extensions, bool ladspa, juce::Array<juce::File>& found)
    {
        for (const auto& entry : juce::RangedDirectoryIterator (dir, false, "*", juce::File::findFilesAndDirectories))
        {
            const auto f = entry.getFile();

            if (f.isSymbolicLink())
                continue;   // never follow links out of the archive

            const auto ext = f.getFileExtension().toLowerCase();

            if (extensions.contains (ext) && ext != ".so" && ext != ".dll" && ext != ".dylib")
            {
                found.add (f);       // a bundle: do not look inside
                continue;
            }

            if (f.isDirectory())
            {
                collect (f, extensions, ladspa, found);
            }
            else if (ladspa && (ext == ".so" || ext == ".dll" || ext == ".dylib") && looksLikeLadspaPlugin (f))
            {
                found.add (f);
            }
        }
    }
}

bool looksLikeLadspaPlugin (const juce::File& file)
{
    // A LADSPA plugin is a shared library that exports "ladspa_descriptor". Look for that name in
    // the file instead of loading it, so nothing from an unknown archive is run while installing.
    if (! file.existsAsFile() || file.getSize() > 128ll * 1024 * 1024)
        return false;

    juce::FileInputStream in (file);

    if (! in.openedOk())
        return false;

    static const char needle[] = "ladspa_descriptor";
    constexpr int needleLength = (int) sizeof (needle) - 1;
    juce::HeapBlock<char> buffer (1 << 20);
    int carry = 0;

    for (;;)
    {
        const auto got = in.read (buffer.get() + carry, (1 << 20) - carry);

        if (got <= 0)
            return false;

        const int total = carry + got;

        for (int i = 0; i + needleLength <= total; ++i)
            if (buffer[i] == 'l' && std::memcmp (buffer.get() + i, needle, (size_t) needleLength) == 0)
                return true;

        carry = juce::jmin (needleLength - 1, total);
        std::memmove (buffer.get(), buffer.get() + total - carry, (size_t) carry);
    }
}

InstallResult installArchive (const juce::File& archive, const juce::StringArray& wantedExtensions,
                              const std::function<juce::File (const juce::String&)>& folderFor, bool includeLadspa)
{
    InstallResult result;

    if (! archive.existsAsFile())
    {
        result.error = "The download is missing";
        return result;
    }

    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getNonexistentChildFile ("ultrapatcher-install", "", false);
    temp.createDirectory();

    const auto name = archive.getFileName().toLowerCase();
    const auto error = name.endsWith (".zip") ? unzip (archive, temp) : untar (archive, temp);

    if (error.isNotEmpty())
    {
        temp.deleteRecursively();
        result.error = error;
        return result;
    }

    juce::Array<juce::File> found;
    collect (temp, wantedExtensions, includeLadspa, found);

    // Windows plugins usually need the DLLs that sit beside them (runtime and helper libraries),
    // so those go to the same folder.
    if (includeLadspa)
    {
        juce::Array<juce::File> companions;

        for (const auto& item : found)
            if (item.hasFileExtension ("dll"))
                for (const auto& sibling : item.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.dll"))
                    if (! found.contains (sibling) && ! companions.contains (sibling))
                        companions.add (sibling);

        found.addArray (companions);
    }

    for (const auto& item : found)
    {
        const auto ext = item.hasFileExtension ("so;dll;dylib") ? juce::String (".ladspa") : item.getFileExtension().toLowerCase();
        const auto folder = folderFor (ext);

        if (folder == juce::File())
            continue;

        folder.createDirectory();
        const auto dest = folder.getChildFile (item.getFileName());

        if (dest.exists())
            dest.deleteRecursively();

        const bool copied = item.isDirectory() ? item.copyDirectoryTo (dest) : item.copyFileTo (dest);

        if (copied)
            result.installed.add (dest.getFullPathName());
    }

    temp.deleteRecursively();

    if (result.installed.isEmpty())
        result.error = "No plugin this app can host was found in the archive";
    else
        result.ok = true;

    return result;
}

juce::String downloadAsset (const Asset& asset, const juce::File& destination,
                            const std::function<bool (double)>& progress)
{
    if (! isAllowedDownloadUrl (asset.url))
        return "Only https downloads from GitHub are allowed";

    constexpr juce::int64 maxBytes = 600ll * 1024 * 1024;

    if (asset.size > maxBytes)
        return "The file is larger than 600 MB";

    juce::URL url (asset.url);
    auto in = url.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                         .withExtraHeaders ("User-Agent: Ultrapatcher")
                                         .withConnectionTimeoutMs (15000)
                                         .withNumRedirectsToFollow (6));

    if (in == nullptr)
        return "Could not start the download";

    destination.deleteFile();
    juce::FileOutputStream out (destination);

    if (! out.openedOk())
        return "Could not write the download";

    juce::HeapBlock<char> buffer (64 * 1024);
    juce::int64 total = 0;

    for (;;)
    {
        const auto n = in->read (buffer, 64 * 1024);

        if (n < 0)
            return "The download failed";

        if (n == 0)
            break;

        total += n;

        if (total > maxBytes)
            return "The file is larger than 600 MB";

        out.write (buffer, (size_t) n);

        if (asset.size > 0 && ! progress ((double) total / (double) asset.size))
        {
            out.flush();
            destination.deleteFile();
            return "Cancelled";
        }
    }

    out.flush();

    if (total == 0)
        return "The download was empty";

    if (asset.sha256.isNotEmpty())
    {
        const auto got = juce::SHA256 (destination).toHexString().toLowerCase();

        if (got != asset.sha256)
        {
            destination.deleteFile();
            return "The download does not match GitHub's checksum";
        }
    }

    return {};
}

//==============================================================================
InstallerKind installerKindFor (const juce::File& file)
{
    const auto name = file.getFileName().toLowerCase();

    if (name.endsWith (".msi")) return InstallerKind::msi;
    if (name.endsWith (".pkg")) return InstallerKind::pkg;
    if (name.endsWith (".dmg")) return InstallerKind::dmg;

    if (! name.endsWith (".exe"))
        return InstallerKind::none;

    // Setup builders leave their name in the program; Inno Setup and NSIS are the common ones.
    juce::FileInputStream in (file);

    if (! in.openedOk())
        return InstallerKind::exe;

    juce::MemoryBlock block;
    in.readIntoMemoryBlock (block, 4 * 1024 * 1024);
    const juce::String text = juce::String::fromUTF8 ((const char*) block.getData(), (int) block.getSize());

    if (text.contains ("Inno Setup"))     return InstallerKind::innoSetup;
    if (text.contains ("Nullsoft"))       return InstallerKind::nsis;

    return InstallerKind::exe;
}

juce::String silentArguments (InstallerKind kind)
{
    switch (kind)
    {
        case InstallerKind::innoSetup: return "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-";
        case InstallerKind::nsis:      return "/S";
        default:                       break;
    }

    return {};
}

bool canRunInstaller (const juce::String& fileName, const juce::String& os)
{
    const auto n = fileName.toLowerCase();

    if (os == "windows") return n.endsWith (".exe") || n.endsWith (".msi");
    if (os == "macos")   return n.endsWith (".pkg") || n.endsWith (".dmg");

    return false;
}

juce::String sanitiseFileName (const juce::String& name)
{
    juce::String out;

    for (auto c : name)
        out << ((juce::CharacterFunctions::isLetterOrDigit (c) && c < 128) || c == '.' || c == '-' || c == '_' ? c : (juce::juce_wchar) '_');

    return out.isEmpty() ? juce::String ("installer") : out;
}

namespace
{
   #if JUCE_WINDOWS
    // Runs a program through the shell (so a setup asking for administrator rights shows its prompt) and waits.
    juce::String shellRun (const juce::String& program, const juce::String& parameters, bool elevate)
    {
        SHELLEXECUTEINFOW info {};
        info.cbSize = sizeof (info);
        info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        info.lpVerb = elevate ? L"runas" : L"open";
        const auto file = program.toWideCharPointer();
        const auto params = parameters.toWideCharPointer();
        info.lpFile = file;
        info.lpParameters = params;
        info.nShow = SW_SHOWNORMAL;

        if (! ShellExecuteExW (&info) || info.hProcess == nullptr)
            return "Could not start the installer (it may have been declined)";

        WaitForSingleObject (info.hProcess, 30 * 60 * 1000);
        DWORD code = 0;
        GetExitCodeProcess (info.hProcess, &code);
        CloseHandle (info.hProcess);

        if (code != 0 && code != 3010)    // 3010: done, restart needed
            return "The installer ended with code " + juce::String ((int) code);

        return {};
    }
   #endif

    juce::String runAndWait (const juce::StringArray& command, juce::String* output = nullptr, int timeoutMs = 30 * 60 * 1000)
    {
        juce::ChildProcess process;

        if (! process.start (command))
            return "Could not start " + command[0];

        const auto text = process.readAllProcessOutput();

        if (output != nullptr)
            *output = text;

        if (! process.waitForProcessToFinish (timeoutMs))
            return command[0] + " did not finish";

        if (process.getExitCode() != 0)
            return command[0] + " failed: " + text.trim().substring (0, 300);

        return {};
    }

    juce::String installPackage (const juce::File& pkg)
    {
        // The system installer needs administrator rights; the password prompt comes from macOS.
        const auto script = "do shell script \"/usr/sbin/installer -pkg '" + pkg.getFullPathName() + "' -target /\" with administrator privileges";
        return runAndWait ({ "osascript", "-e", script });
    }
}

juce::String runInstaller (const juce::File& installer, bool& usedWizard)
{
    usedWizard = false;

    if (! installer.existsAsFile())
        return "The downloaded installer is missing";

    const auto kind = installerKindFor (installer);

   #if JUCE_WINDOWS
    if (kind == InstallerKind::msi)
        return shellRun ("msiexec.exe", "/i \"" + installer.getFullPathName() + "\" /qn /norestart", true);

    if (kind == InstallerKind::innoSetup || kind == InstallerKind::nsis)
        return shellRun (installer.getFullPathName(), silentArguments (kind), false);

    if (kind == InstallerKind::exe)
    {
        usedWizard = true;
        return shellRun (installer.getFullPathName(), {}, false);
    }

    return "This kind of installer cannot be run on Windows";
   #elif JUCE_MAC
    if (kind == InstallerKind::pkg)
        return installPackage (installer);

    if (kind == InstallerKind::dmg)
    {
        const auto mount = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("ultrapatcher-dmg", "", false);
        mount.createDirectory();

        auto error = runAndWait ({ "hdiutil", "attach", "-nobrowse", "-readonly", "-mountpoint", mount.getFullPathName(), installer.getFullPathName() }, nullptr, 120000);

        if (error.isNotEmpty())
            return error;

        const auto packages = mount.findChildFiles (juce::File::findFiles, false, "*.pkg");

        if (! packages.isEmpty())
        {
            error = installPackage (packages.getFirst());
            runAndWait ({ "hdiutil", "detach", "-force", mount.getFullPathName() }, nullptr, 60000);
            return error;
        }

        // No package inside: show the disk so the plugin or app can be dragged where it belongs.
        usedWizard = true;
        mount.startAsProcess();
        return {};
    }

    return "This kind of installer cannot be run on macOS";
   #else
    juce::ignoreUnused (kind);
    return "Installers are not run on Linux; install the downloaded file with your package manager";
   #endif
}
}
