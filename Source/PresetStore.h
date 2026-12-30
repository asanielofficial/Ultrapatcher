#pragma once

#include <juce_core/juce_core.h>

// Preset files: one .upatch file per preset, in a folder you can organise
// with subfolders. Plain helpers, no processor needed.
struct PresetEntry
{
    juce::File file;
    juce::String name;     // file name without the extension
    juce::String folder;   // path relative to the preset folder, "" for the top level
    bool favourite = false;
    juce::StringArray tags;

    juce::String key() const { return folder.isEmpty() ? name : folder + "/" + name; }
};

// Favourites and tags, kept in one small file beside the presets ("preset-tags.json").
// Keys are the preset's path without the extension, so renaming a preset outside the app loses its tags.
class PresetTags
{
public:
    explicit PresetTags (const juce::File& root) : file (root.getChildFile ("preset-tags.json"))
    {
        const auto parsed = juce::JSON::parse (file);

        if (auto* o = parsed.getDynamicObject())
            for (const auto& prop : o->getProperties())
            {
                Item item;
                item.favourite = (bool) prop.value.getProperty ("fav", false);

                if (auto* arr = prop.value.getProperty ("tags", {}).getArray())
                    for (const auto& t : *arr)
                        item.tags.add (t.toString());

                items[prop.name.toString()] = item;
            }
    }

    void apply (PresetEntry& e) const
    {
        if (auto it = items.find (e.key()); it != items.end())
        {
            e.favourite = it->second.favourite;
            e.tags = it->second.tags;
        }
    }

    void set (const PresetEntry& e, bool favourite, const juce::StringArray& tags)
    {
        items[e.key()] = { favourite, tags };
        save();
    }

    bool save() const
    {
        auto* o = new juce::DynamicObject();

        for (const auto& [k, item] : items)
        {
            if (! item.favourite && item.tags.isEmpty())
                continue;

            auto* entry = new juce::DynamicObject();
            entry->setProperty ("fav", item.favourite);
            juce::Array<juce::var> arr;

            for (const auto& t : item.tags)
                arr.add (t);

            entry->setProperty ("tags", arr);
            o->setProperty (k, juce::var (entry));
        }

        return file.replaceWithText (juce::JSON::toString (juce::var (o)));
    }

private:
    struct Item { bool favourite = false; juce::StringArray tags; };
    juce::File file;
    std::map<juce::String, Item> items;
};

inline std::vector<PresetEntry> scanPresets (const juce::File& root)
{
    std::vector<PresetEntry> list;

    if (! root.isDirectory())
        return list;

    for (const auto& f : root.findChildFiles (juce::File::findFiles, true, "*.upatch"))
    {
        PresetEntry e;
        e.file = f;
        e.name = f.getFileNameWithoutExtension();

        const auto parent = f.getParentDirectory();
        e.folder = parent == root ? juce::String() : parent.getRelativePathFrom (root).replaceCharacter ('\\', '/');
        list.push_back (std::move (e));
    }

    const PresetTags tagStore (root);

    for (auto& e : list)
        tagStore.apply (e);

    // favourites first, then the top level, then folders alphabetically, then by name
    std::sort (list.begin(), list.end(), [] (const PresetEntry& a, const PresetEntry& b)
    {
        if (a.favourite != b.favourite)
            return a.favourite;

        if (a.folder.isEmpty() != b.folder.isEmpty())
            return a.folder.isEmpty();

        const int folderOrder = a.folder.compareIgnoreCase (b.folder);
        return folderOrder != 0 ? folderOrder < 0 : a.name.compareIgnoreCase (b.name) < 0;
    });

    return list;
}

inline juce::String cleanPresetName (const juce::String& text)
{
    return juce::File::createLegalFileName (text.trim()).trim();
}

// root / folder / name.upatch, with every folder segment made safe. A folder
// may be nested ("Leads/Bright"); empty, "." and ".." segments are dropped.
inline juce::File presetFileFor (const juce::File& root, const juce::String& folder, const juce::String& name)
{
    auto dir = root;

    for (const auto& part : juce::StringArray::fromTokens (folder.replaceCharacter ('\\', '/'), "/", ""))
    {
        const auto clean = juce::File::createLegalFileName (part.trim()).trim();

        if (clean.isNotEmpty() && clean != "." && clean != "..")
            dir = dir.getChildFile (clean);
    }

    return dir.getChildFile (cleanPresetName (name) + ".upatch");
}

// The folder a file sits in, relative to the preset folder ("" if it is outside it).
inline juce::String folderWithin (const juce::File& root, const juce::File& file)
{
    if (file == juce::File() || ! file.isAChildOf (root))
        return {};

    const auto parent = file.getParentDirectory();
    return parent == root ? juce::String() : parent.getRelativePathFrom (root).replaceCharacter ('\\', '/');
}

// Renames a preset file in place. False if the name is empty or taken.
inline bool renamePresetFile (const juce::File& file, const juce::String& newName, juce::File& result)
{
    const auto clean = cleanPresetName (newName);
    result = file;

    if (clean.isEmpty())
        return false;

    const auto target = file.getParentDirectory().getChildFile (clean + ".upatch");

    if (target == file)
        return true;

    if (target.exists() || ! file.moveFileTo (target))
        return false;

    result = target;
    return true;
}
