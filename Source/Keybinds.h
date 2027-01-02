#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_data_structures/juce_data_structures.h>

// Every keyboard shortcut the plugin understands, with the key each one has by default and the key
// the user has chosen instead. Views ask `matches (id, key)` rather than testing keys themselves.
// Kept in ui.settings next to the other interface options. Message thread only.
namespace keys
{
    struct Action
    {
        const char* id;
        const char* group;
        const char* label;
        int code;
        int mods;   // 0 code: no default key
    };

    inline const std::vector<Action>& actions()
    {
        constexpr int cmd = juce::ModifierKeys::commandModifier;
        constexpr int shift = juce::ModifierKeys::shiftModifier;

        static const std::vector<Action> list
        {
            { "undo",          "Everywhere",   "Undo",                              'Z', cmd },
            { "redo",          "Everywhere",   "Redo",                              'Z', cmd | shift },
            { "redoAlt",       "Everywhere",   "Redo, second key",                  'Y', cmd },
            { "interface",     "Everywhere",   "Interface mode on and off",         juce::KeyPress::F11Key, 0 },
            { "selectAll",     "Patch, rack, panel", "Select all",                  'A', cmd },
            { "delete",        "Patch, rack, panel", "Delete the selection",        juce::KeyPress::deleteKey, 0 },
            { "deleteAlt",     "Patch, rack, panel", "Delete, second key",          juce::KeyPress::backspaceKey, 0 },
            { "duplicate",     "Patch, rack, panel", "Duplicate, keeping mappings", 'D', cmd },
            { "duplicatePlain","Patch, rack, panel", "Duplicate without mappings",  'D', cmd | shift },
            { "group",         "Patch, panel", "Group into a module",               'G', cmd },
            { "ungroup",       "Panel",        "Ungroup",                           'G', cmd | shift },
            { "tidy",          "Patch",        "Tidy the nodes",                    'T', cmd },
            { "copy",          "Panel",        "Copy",                              'C', cmd },
            { "cut",           "Panel",        "Cut",                               'X', cmd },
            { "paste",         "Panel",        "Paste",                             'V', cmd },
            { "zoomIn",        "Panel",        "Zoom in",                           '=', cmd },
            { "zoomOut",       "Panel",        "Zoom out",                          '-', cmd },
            { "zoomReset",     "Panel",        "Zoom to fit",                      '0', cmd },
        };

        return list;
    }

    class Bindings
    {
    public:
        static Bindings& get()
        {
            static Bindings instance;
            return instance;
        }

        static const Action* find (const juce::String& id)
        {
            for (const auto& a : actions())
                if (id == a.id)
                    return &a;

            return nullptr;
        }

        static juce::KeyPress defaultKey (const Action& a)
        {
            return a.code == 0 ? juce::KeyPress() : juce::KeyPress (a.code, juce::ModifierKeys (a.mods), 0);
        }

        juce::KeyPress keyFor (const juce::String& id) const
        {
            if (auto it = chosen.find (id); it != chosen.end())
                return it->second;

            if (auto* a = find (id))
                return defaultKey (*a);

            return {};
        }

        bool matches (const juce::String& id, const juce::KeyPress& pressed) const
        {
            const auto bound = keyFor (id);

            if (! bound.isValid())
                return false;

            if (same (bound, pressed))
                return true;

            // Zoom in is also reached with the plus sign, which needs Shift on many layouts.
            if (id == "zoomIn" && bound == defaultKey (*find (id)) && pressed.getTextCharacter() == '+'
                && (pressed.getModifiers().isCommandDown() || pressed.getModifiers().isCtrlDown()))
                return true;

            return false;
        }

        // The label of another action that already uses this key, or empty.
        juce::String conflictFor (const juce::String& id, const juce::KeyPress& key) const
        {
            if (! key.isValid())
                return {};

            for (const auto& a : actions())
                if (id != a.id && same (keyFor (a.id), key))
                    return a.label;

            return {};
        }

        // The id of the other action using this key, or empty.
        juce::String conflictIdFor (const juce::String& id, const juce::KeyPress& key) const
        {
            if (! key.isValid())
                return {};

            for (const auto& a : actions())
                if (id != a.id && same (keyFor (a.id), key))
                    return a.id;

            return {};
        }

        bool isDefault (const juce::String& id) const
        {
            auto* a = find (id);
            return a == nullptr || same (keyFor (id), defaultKey (*a)) && keyFor (id).isValid() == defaultKey (*a).isValid();
        }

        void set (const juce::String& id, const juce::KeyPress& key)
        {
            if (find (id) != nullptr)
                chosen[id] = key;
        }

        void reset (const juce::String& id) { chosen.erase (id); }
        void resetAll() { chosen.clear(); }

        static juce::String describe (const juce::KeyPress& key)
        {
            return key.isValid() ? key.getTextDescriptionWithIcons() : juce::String ("none");
        }

        void load (const juce::File& file)
        {
            chosen.clear();

            if (file == juce::File())
                return;

            juce::PropertiesFile f (file, juce::PropertiesFile::Options());

            for (const auto& a : actions())
            {
                const auto name = juce::String ("key_") + a.id;

                if (! f.containsKey (name))
                    continue;

                const auto text = f.getValue (name);
                chosen[a.id] = text == "none" ? juce::KeyPress() : juce::KeyPress::createFromDescription (text);
            }
        }

        void save (const juce::File& file) const
        {
            if (file == juce::File())
                return;

            juce::PropertiesFile f (file, juce::PropertiesFile::Options());

            for (const auto& a : actions())
            {
                const auto name = juce::String ("key_") + a.id;

                if (auto it = chosen.find (a.id); it != chosen.end())
                    f.setValue (name, it->second.isValid() ? it->second.getTextDescription() : juce::String ("none"));
                else
                    f.removeValue (name);
            }

            f.saveIfNeeded();
        }

    private:
        static int flags (const juce::KeyPress& k)
        {
            int raw = k.getModifiers().getRawFlags() & (juce::ModifierKeys::shiftModifier | juce::ModifierKeys::altModifier
                                                        | juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::commandModifier);

            if (raw & (juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::commandModifier))
                raw = (raw & ~juce::ModifierKeys::commandModifier) | juce::ModifierKeys::ctrlModifier;

            return raw;
        }

        // Command and Control count as the same, and letters ignore case.
        static bool same (const juce::KeyPress& a, const juce::KeyPress& b)
        {
            if (! a.isValid() || ! b.isValid() || flags (a) != flags (b))
                return false;

            const auto ca = a.getKeyCode(), cb = b.getKeyCode();
            return ca == cb || (ca < 256 && cb < 256
                                && juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) ca)
                                   == juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) cb));
        }

        std::map<juce::String, juce::KeyPress> chosen;
    };
}
