#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginKinds.h"

// The plugin database. Two halves, both plain data with no UI so they can be tested:
//   * the local catalogue: your tags, favourites, ratings and notes for installed plugins
//   * the open-source index: a list of free / open-source plugins and collections,
//     which can be refreshed from GitHub and installed from their release assets.
namespace library
{
    //==========================================================================
    inline juce::String thisPlatform()
    {
       #if JUCE_WINDOWS
        return "windows";
       #elif JUCE_MAC
        return "macos";
       #else
        return "linux";
       #endif
    }

    inline juce::StringArray allPlatforms() { return { "windows", "macos", "linux" }; }

    inline juce::String platformLabel (const juce::String& p)
    {
        return p == "windows" ? "Windows" : p == "macos" ? "macOS" : p == "linux" ? "Linux" : p;
    }

    // Formats Ultrapatcher can host on this system.
    inline juce::StringArray hostableFormats()
    {
        juce::StringArray f { "VST3", "CLAP", "LV2", "LADSPA" };
       #if JUCE_MAC
        f.add ("AU");
       #endif
        return f;
    }

    // Licences counted as open source for one-click installs.
    inline bool isOpenLicence (const juce::String& spdx)
    {
        const auto s = spdx.trim().toLowerCase();

        if (s.isEmpty() || s == "noassertion" || s == "other" || s == "unknown")
            return false;

        for (auto* prefix : { "gpl", "lgpl", "agpl", "mit", "bsd", "apache", "isc", "mpl", "zlib", "cc0", "unlicense",
                              "bsl", "artistic", "gfdl", "wtfpl", "mit-0", "0bsd" })
            if (s.startsWith (prefix))
                return true;

        return false;
    }

    //==========================================================================
    // Local catalogue
    struct UserMeta
    {
        bool favourite = false;
        int rating = 0;              // 0 = none, 1..5 stars
        juce::StringArray tags;
        juce::String notes;

        bool isEmpty() const { return ! favourite && rating == 0 && tags.isEmpty() && notes.isEmpty(); }
    };

    class Catalog
    {
    public:
        explicit Catalog (juce::File f = {}) : file (std::move (f)) { load(); }

        static juce::String keyFor (const juce::PluginDescription& d) { return d.createIdentifierString(); }

        UserMeta get (const juce::PluginDescription& d) const
        {
            auto it = entries.find (keyFor (d));
            return it != entries.end() ? it->second : UserMeta();
        }

        void set (const juce::PluginDescription& d, const UserMeta& m)
        {
            if (m.isEmpty())
                entries.erase (keyFor (d));
            else
                entries[keyFor (d)] = m;

            save();
        }

        juce::StringArray allTags() const
        {
            juce::StringArray tags;

            for (const auto& kv : entries)
                for (const auto& t : kv.second.tags)
                    tags.addIfNotAlreadyThere (t, true);

            tags.sort (true);
            return tags;
        }

        void load()
        {
            entries.clear();

            if (file == juce::File() || ! file.existsAsFile())
                return;

            const auto root = juce::JSON::parse (file);

            if (auto* plugins = root["plugins"].getDynamicObject())
                for (const auto& p : plugins->getProperties())
                {
                    UserMeta m;
                    m.favourite = (bool) p.value["favourite"];
                    m.rating = juce::jlimit (0, 5, (int) p.value["rating"]);
                    m.notes = p.value["notes"].toString();

                    if (auto* t = p.value["tags"].getArray())
                        for (const auto& tag : *t)
                            m.tags.add (tag.toString());

                    if (! m.isEmpty())
                        entries[p.name.toString()] = m;
                }
        }

        void save() const
        {
            if (file == juce::File())
                return;

            auto plugins = std::make_unique<juce::DynamicObject>();

            for (const auto& kv : entries)
            {
                auto* o = new juce::DynamicObject();
                o->setProperty ("favourite", kv.second.favourite);
                o->setProperty ("rating", kv.second.rating);
                o->setProperty ("notes", kv.second.notes);

                juce::Array<juce::var> tags;
                for (const auto& t : kv.second.tags) tags.add (t);
                o->setProperty ("tags", tags);
                plugins->setProperty (kv.first, juce::var (o));
            }

            auto* root = new juce::DynamicObject();
            root->setProperty ("version", 1);
            root->setProperty ("plugins", juce::var (plugins.release()));

            file.getParentDirectory().createDirectory();
            file.replaceWithText (juce::JSON::toString (juce::var (root)));
        }

    private:
        juce::File file;
        std::map<juce::String, UserMeta> entries;
    };

    //==========================================================================
    // Open-source index
    struct Asset
    {
        juce::String name, url, sha256;
        juce::int64 size = 0;
    };

    struct Release
    {
        juce::String tag, published;
        std::vector<Asset> assets;
    };

    struct IndexEntry
    {
        juce::String id, name, vendor, library, kind, category, licence, repo, homepage, description, source;
        juce::String releaseTag;     // read this release instead of the repository's latest
        juce::StringArray formats, platforms, tags;
        int stars = 0;
        juce::String updated;
        bool refreshed = false;
        Release release;

        juce::String pageUrl() const
        {
            if (homepage.isNotEmpty()) return homepage;
            return repo.isNotEmpty() ? "https://github.com/" + repo : juce::String();
        }

        bool openLicence() const { return isOpenLicence (licence); }
        bool runsOn (const juce::String& platform) const { return platforms.isEmpty() || platforms.contains (platform); }
    };

    inline juce::StringArray toStrings (const juce::var& v)
    {
        juce::StringArray out;

        if (auto* a = v.getArray())
            for (const auto& e : *a)
                out.add (e.toString());

        return out;
    }

    inline juce::var fromStrings (const juce::StringArray& s)
    {
        juce::Array<juce::var> a;
        for (const auto& e : s) a.add (e);
        return a;
    }

    inline IndexEntry entryFromVar (const juce::var& v)
    {
        IndexEntry e;
        e.id = v["id"].toString();
        e.name = v["name"].toString();
        e.vendor = v["vendor"].toString();
        e.library = v["library"].toString();
        e.kind = v["kind"].toString();
        e.category = v["category"].toString();
        e.licence = v["licence"].toString();
        e.repo = v["repo"].toString();
        e.releaseTag = v["releaseTag"].toString();
        e.homepage = v["homepage"].toString();
        e.description = v["description"].toString();
        e.source = v["source"].toString();
        e.formats = toStrings (v["formats"]);
        e.platforms = toStrings (v["platforms"]);
        e.tags = toStrings (v["tags"]);
        e.stars = (int) v["stars"];
        e.updated = v["updated"].toString();
        e.refreshed = (bool) v["refreshed"];

        const auto r = v["release"];
        e.release.tag = r["tag"].toString();
        e.release.published = r["published"].toString();

        if (auto* assets = r["assets"].getArray())
            for (const auto& a : *assets)
            {
                Asset asset;
                asset.name = a["name"].toString();
                asset.url = a["url"].toString();
                asset.sha256 = a["sha256"].toString();
                asset.size = (juce::int64) a["size"];
                e.release.assets.push_back (asset);
            }

        if (e.id.isEmpty())
            e.id = e.repo.isNotEmpty() ? e.repo : e.name.toLowerCase().retainCharacters ("abcdefghijklmnopqrstuvwxyz0123456789");

        return e;
    }

    inline juce::var entryToVar (const IndexEntry& e)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", e.id);
        o->setProperty ("name", e.name);
        o->setProperty ("vendor", e.vendor);
        o->setProperty ("library", e.library);
        o->setProperty ("kind", e.kind);
        o->setProperty ("category", e.category);
        o->setProperty ("licence", e.licence);
        o->setProperty ("repo", e.repo);
        if (e.releaseTag.isNotEmpty()) o->setProperty ("releaseTag", e.releaseTag);
        o->setProperty ("homepage", e.homepage);
        o->setProperty ("description", e.description);
        o->setProperty ("source", e.source);
        o->setProperty ("formats", fromStrings (e.formats));
        o->setProperty ("platforms", fromStrings (e.platforms));
        o->setProperty ("tags", fromStrings (e.tags));
        o->setProperty ("stars", e.stars);
        o->setProperty ("updated", e.updated);
        o->setProperty ("refreshed", e.refreshed);

        auto* r = new juce::DynamicObject();
        r->setProperty ("tag", e.release.tag);
        r->setProperty ("published", e.release.published);
        juce::Array<juce::var> assets;

        for (const auto& a : e.release.assets)
        {
            auto* ao = new juce::DynamicObject();
            ao->setProperty ("name", a.name);
            ao->setProperty ("url", a.url);
            ao->setProperty ("sha256", a.sha256);
            ao->setProperty ("size", a.size);
            assets.add (juce::var (ao));
        }

        r->setProperty ("assets", assets);
        o->setProperty ("release", juce::var (r));
        return juce::var (o);
    }

    // The bundled list (see IndexData.h) plus whatever the user refreshed or
    // discovered, which is cached in index.json next to the catalogue.
    class Index
    {
    public:
        Index (const juce::String& bundledJson, juce::File cacheFile) : cache (std::move (cacheFile))
        {
            entries.clear();
            merge (juce::JSON::parse (bundledJson));

            if (cache != juce::File() && cache.existsAsFile())
                merge (juce::JSON::parse (cache));
        }

        const std::vector<IndexEntry>& all() const { return entries; }

        IndexEntry* find (const juce::String& id)
        {
            for (auto& e : entries)
                if (e.id == id)
                    return &e;

            return nullptr;
        }

        // Update or add an entry (refresh results, discoveries).
        void put (const IndexEntry& e)
        {
            if (auto* existing = find (e.id))
                *existing = e;
            else
                entries.push_back (e);
        }

        void save() const
        {
            if (cache == juce::File())
                return;

            juce::Array<juce::var> list;
            for (const auto& e : entries) list.add (entryToVar (e));

            auto* root = new juce::DynamicObject();
            root->setProperty ("version", 1);
            root->setProperty ("entries", list);
            cache.getParentDirectory().createDirectory();
            cache.replaceWithText (juce::JSON::toString (juce::var (root)));
        }

        juce::StringArray values (std::function<juce::StringArray (const IndexEntry&)> pick) const
        {
            juce::StringArray out;

            for (const auto& e : entries)
                for (const auto& v : pick (e))
                    if (v.isNotEmpty())
                        out.addIfNotAlreadyThere (v, true);

            out.sort (true);
            return out;
        }

    private:
        void merge (const juce::var& root)
        {
            if (auto* list = root["entries"].getArray())
                for (const auto& v : *list)
                {
                    auto e = entryFromVar (v);

                    if (e.name.isNotEmpty())
                        put (e);
                }
        }

        juce::File cache;
        std::vector<IndexEntry> entries;
    };

    //==========================================================================
    // Filters, shared by both halves of the database view.
    struct Filter
    {
        juce::String search;
        int kind = -1;               // kinds::Kind or -1
        juce::String category, format, vendor, library, licence, tag, source;
        juce::String platform;       // index only; empty = any
        bool favouritesOnly = false; // installed only
        bool openOnly = false;       // index only: open-source licences
        int minRating = 0;           // installed only

        bool active() const
        {
            return search.isNotEmpty() || kind >= 0 || category.isNotEmpty() || format.isNotEmpty() || vendor.isNotEmpty()
                || library.isNotEmpty() || licence.isNotEmpty() || tag.isNotEmpty() || source.isNotEmpty()
                || platform.isNotEmpty() || favouritesOnly || openOnly || minRating > 0;
        }
    };

    inline bool containsAllTerms (const juce::String& haystack, const juce::String& search)
    {
        for (const auto& term : juce::StringArray::fromTokens (search, " ", "\""))
            if (term.isNotEmpty() && ! haystack.containsIgnoreCase (term))
                return false;

        return true;
    }

    // The collection an installed plugin belongs to: its file or bundle name.
    inline juce::String libraryOf (const juce::PluginDescription& d)
    {
        const juce::File f (d.fileOrIdentifier);
        auto name = f.getFileNameWithoutExtension();
        return name.isNotEmpty() ? name : d.pluginFormatName;
    }

    inline kinds::Kind kindFromName (const juce::String& s)
    {
        return s.equalsIgnoreCase ("Instrument") ? kinds::Kind::instrument
             : s.startsWithIgnoreCase ("MIDI")   ? kinds::Kind::midiEffect
                                                 : kinds::Kind::effect;
    }

    inline bool matchesInstalled (const juce::PluginDescription& d, const UserMeta& m, const juce::String& licence, const Filter& f)
    {
        const auto info = kinds::classify (d);

        if (f.kind >= 0 && (int) info.kind != f.kind) return false;
        if (f.category.isNotEmpty() && info.category != f.category) return false;
        if (f.format.isNotEmpty() && d.pluginFormatName != f.format) return false;
        if (f.vendor.isNotEmpty() && d.manufacturerName != f.vendor) return false;
        if (f.library.isNotEmpty() && libraryOf (d) != f.library) return false;
        if (f.licence.isNotEmpty() && ! licence.equalsIgnoreCase (f.licence)) return false;
        if (f.tag.isNotEmpty() && ! m.tags.contains (f.tag, true)) return false;
        if (f.favouritesOnly && ! m.favourite) return false;
        if (f.minRating > 0 && m.rating < f.minRating) return false;

        if (f.search.isNotEmpty())
        {
            const auto haystack = d.name + " " + d.manufacturerName + " " + d.pluginFormatName + " " + info.category + " "
                                + kinds::kindName (info.kind) + " " + libraryOf (d) + " " + m.tags.joinIntoString (" ")
                                + " " + m.notes + " " + licence + (info.sidechain ? " sidechain" : "");

            if (! containsAllTerms (haystack, f.search))
                return false;
        }

        return true;
    }

    inline bool matchesIndex (const IndexEntry& e, const Filter& f)
    {
        if (f.kind >= 0 && (int) kindFromName (e.kind) != f.kind) return false;
        if (f.category.isNotEmpty() && ! e.category.equalsIgnoreCase (f.category)) return false;
        if (f.format.isNotEmpty() && ! e.formats.contains (f.format, true)) return false;
        if (f.vendor.isNotEmpty() && e.vendor != f.vendor) return false;
        if (f.library.isNotEmpty() && e.library != f.library) return false;
        if (f.licence.isNotEmpty() && ! e.licence.equalsIgnoreCase (f.licence)) return false;
        if (f.tag.isNotEmpty() && ! e.tags.contains (f.tag, true)) return false;
        if (f.source.isNotEmpty() && e.source != f.source) return false;
        if (f.platform.isNotEmpty() && ! e.runsOn (f.platform)) return false;
        if (f.openOnly && ! e.openLicence()) return false;

        if (f.search.isNotEmpty())
        {
            const auto haystack = e.name + " " + e.vendor + " " + e.library + " " + e.kind + " " + e.category + " " + e.licence
                                + " " + e.description + " " + e.formats.joinIntoString (" ") + " " + e.tags.joinIntoString (" ");

            if (! containsAllTerms (haystack, f.search))
                return false;
        }

        return true;
    }
}
