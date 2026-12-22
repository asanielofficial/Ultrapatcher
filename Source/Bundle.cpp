#include "PluginProcessor.h"

//==============================================================================
// Sharing presets. A bundle (.upbundle) is a zip with the preset, the custom theme it uses and a
// manifest naming the plugins it needs. Icons and pictures already live inside the preset itself.
namespace
{
    juce::String pluginKey (const juce::PluginDescription& d)
    {
        return d.pluginFormatName + "|" + d.manufacturerName + "|" + d.name;
    }

    bool sameText (const juce::String& a, const juce::String& b) { return a.trim().equalsIgnoreCase (b.trim()); }

    void addText (juce::ZipFile::Builder& zip, const juce::String& path, const juce::String& text)
    {
        zip.addEntry (new juce::MemoryInputStream (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 9, path, juce::Time::getCurrentTime());
    }
}

// The plugin as installed on this computer: the same file when it is there, otherwise the same name and
// maker, preferring the same format and then the formats most hosts have.
juce::PluginDescription UltrapatcherProcessor::resolvePlugin (const juce::PluginDescription& wanted) const
{
    for (const auto& t : knownPlugins.getTypes())
        if (t.pluginFormatName == wanted.pluginFormatName && t.fileOrIdentifier == wanted.fileOrIdentifier && t.name == wanted.name)
            return t;

    const juce::StringArray order { "VST3", "AudioUnit", "LV2", "CLAP", "VST", "LADSPA" };
    const juce::PluginDescription* best = nullptr;
    int bestScore = 0;

    for (const auto& t : knownPlugins.getTypes())
    {
        if (! sameText (t.name, wanted.name))
            continue;

        if (t.manufacturerName.isNotEmpty() && wanted.manufacturerName.isNotEmpty() && ! sameText (t.manufacturerName, wanted.manufacturerName))
            continue;

        int score = 10;

        if (t.pluginFormatName == wanted.pluginFormatName)  score += 100;
        if (wanted.uniqueId != 0 && t.uniqueId == wanted.uniqueId) score += 50;
        if (t.isInstrument == wanted.isInstrument)          score += 20;

        const int rank = order.indexOf (t.pluginFormatName);
        score += rank >= 0 ? 6 - rank : 0;

        if (score > bestScore)
        {
            bestScore = score;
            best = &t;
        }
    }

    return best != nullptr ? *best : wanted;
}

bool UltrapatcherProcessor::exportBundle (const juce::File& destination, juce::String& error)
{
    auto xml = createStateXml();

    if (xml == nullptr)
    {
        error = "Nothing to export";
        return false;
    }

    juce::ZipFile::Builder zip;
    addText (zip, "preset.upatch", xml->toString());

    // who needs what
    juce::Array<juce::var> plugins;
    juce::StringArray seen;

    for (const auto& n : nodes)
    {
        if (n.isStrip || n.isContainer || n.builtIn.isNotEmpty() || seen.contains (pluginKey (n.desc)))
            continue;

        seen.add (pluginKey (n.desc));
        auto* o = new juce::DynamicObject();
        o->setProperty ("name", n.desc.name);
        o->setProperty ("vendor", n.desc.manufacturerName);
        o->setProperty ("format", n.desc.pluginFormatName);
        o->setProperty ("category", n.desc.category);
        o->setProperty ("version", n.desc.version);
        o->setProperty ("instrument", n.desc.isInstrument);
        o->setProperty ("uniqueId", n.desc.uniqueId);
        o->setProperty ("missingHere", n.missing);
        plugins.add (juce::var (o));
    }

    // a custom theme travels as its file; the built-in ones need nothing
    juce::String themeId;

    if (presetTheme != nullptr)
        themeId = presetTheme->getStringAttribute ("id");

    juce::String themeFileName;

    if (themeId.isNotEmpty())
    {
        for (const auto& f : getThemeFolder().findChildFiles (juce::File::findFiles, false, "*.json"))
        {
            const auto text = f.loadFileAsString();

            if (text.contains ("\"" + themeId + "\""))
            {
                addText (zip, "themes/" + f.getFileName(), text);
                themeFileName = f.getFileName();
                break;
            }
        }
    }

    auto* manifest = new juce::DynamicObject();
    manifest->setProperty ("bundleVersion", 1);
    manifest->setProperty ("app", "Ultrapatcher");
    manifest->setProperty ("appVersion", juce::String (JucePlugin_VersionString));
    manifest->setProperty ("name", presetName.isNotEmpty() ? presetName : juce::String ("Untitled"));
    manifest->setProperty ("plugins", plugins);
    manifest->setProperty ("theme", themeId);
    manifest->setProperty ("themeFile", themeFileName);
    addText (zip, "manifest.json", juce::JSON::toString (juce::var (manifest)));

    destination.getParentDirectory().createDirectory();
    juce::TemporaryFile temp (destination);

    {
        juce::FileOutputStream out (temp.getFile());

        if (! out.openedOk() || ! zip.writeToStream (out, nullptr))
        {
            error = "Could not write " + destination.getFileName();
            return false;
        }
    }

    if (! temp.overwriteTargetFileWithTemporary())
    {
        error = "Could not write " + destination.getFileName();
        return false;
    }

    return true;
}

juce::File UltrapatcherProcessor::importBundle (const juce::File& bundle, juce::String& error)
{
    juce::ZipFile zip (bundle);
    const int presetIndex = zip.getIndexOfFileName ("preset.upatch");

    if (zip.getNumEntries() == 0 || presetIndex < 0)
    {
        error = bundle.getFileName() + " is not an Ultrapatcher bundle";
        return {};
    }

    auto readText = [&zip] (int index)
    {
        std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (index));
        return in != nullptr ? in->readEntireStreamAsString() : juce::String();
    };

    // themes come first so the preset can name them; an existing file of the same name is left alone
    for (int i = 0; i < zip.getNumEntries(); ++i)
    {
        const auto* entry = zip.getEntry (i);

        if (entry == nullptr || ! entry->filename.startsWith ("themes/") || ! entry->filename.endsWithIgnoreCase (".json"))
            continue;

        const auto target = getThemeFolder().getChildFile (juce::File::createLegalFileName (entry->filename.fromLastOccurrenceOf ("/", false, false)));

        if (! target.existsAsFile())
        {
            target.getParentDirectory().createDirectory();
            target.replaceWithText (readText (i));
        }
    }

    juce::String name = bundle.getFileNameWithoutExtension();
    const auto manifest = juce::JSON::parse (zip.getIndexOfFileName ("manifest.json") >= 0 ? readText (zip.getIndexOfFileName ("manifest.json")) : juce::String());

    if (manifest.hasProperty ("name") && manifest["name"].toString().isNotEmpty())
        name = manifest["name"].toString();

    const auto folder = getPresetFolder();
    folder.createDirectory();
    auto target = folder.getChildFile (juce::File::createLegalFileName (name) + ".upatch").getNonexistentSibling();

    if (! target.replaceWithText (readText (presetIndex)))
    {
        error = "Could not save the preset from " + bundle.getFileName();
        return {};
    }

    return target;
}
