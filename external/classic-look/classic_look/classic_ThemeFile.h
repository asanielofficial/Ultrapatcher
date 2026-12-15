// Loads themes from JSON, in the format of themes.json, so colours can change without rebuilding.
#pragma once

namespace classic
{
namespace detail
{
// "#rrggbb" or "#aarrggbb"
inline bool parseColour (const juce::var& value, juce::Colour& result)
{
    const auto text = value.toString();
    const auto hex = text.substring (1);
    if (! value.isString() || ! text.startsWithChar ('#') || (hex.length() != 6 && hex.length() != 8)
        || ! hex.containsOnly ("0123456789abcdefABCDEF"))
        return false;
    const auto number = (juce::uint32) hex.getHexValue64();
    result = juce::Colour (hex.length() == 6 ? 0xff000000u | number : number);
    return true;
}

inline juce::Result readColours (const juce::var& object, Palette& palette, const juce::String& where)
{
    if (object.isVoid()) return juce::Result::ok();
    auto* properties = object.getDynamicObject();
    if (properties == nullptr) return juce::Result::fail (where + " must be an object");

    for (auto& property : properties->getProperties())
    {
        const auto key = property.name.toString();
        if (key == "accent") continue;
        juce::Colour colour;
        if (! parseColour (property.value, colour))
            return juce::Result::fail (where + "." + key + ": expected \"#rrggbb\" or \"#aarrggbb\"");
        bool known = false;
        forEachColour (palette, [&] (const char* name, juce::Colour& member)
        {
            if (key == name) { member = colour; known = true; }
        });
        if (! known) return juce::Result::fail (where + ": unknown colour \"" + key + "\"");
    }
    return juce::Result::ok();
}
} // namespace detail

// Adds or replaces the themes, and any "colours", described by the JSON text. Anything a theme leaves out
// comes from its "base" theme: by default the theme with the same id, else "bevel".
// On an error nothing is changed and the result says what is wrong.
inline juce::Result loadThemes (const juce::String& json)
{
    juce::var root;
    const auto parsed = juce::JSON::parse (json, root);
    if (parsed.failed()) return parsed;
    if (root.hasProperty ("version") && (int) root["version"] != 1)
        return juce::Result::fail ("Unsupported theme file version");
    const auto themeList = root.hasProperty ("themes") || ! root.hasProperty ("colours") ? root["themes"]
                                                                                       : juce::var (juce::Array<juce::var>());
    const auto* list = themeList.getArray();
    if (list == nullptr) return juce::Result::fail ("Expected a \"themes\" array");

    std::vector<std::pair<Palette, Palette>> loaded; // light, dark
    std::vector<ColourChoice> loadedColours;
    if (root.hasProperty ("colours"))
    {
        const auto* entries = root["colours"].getArray();
        if (entries == nullptr) return juce::Result::fail ("\"colours\" must be an array");
        for (auto& entry : *entries)
        {
            ColourChoice c { entry["id"].toString(), entry["name"].toString(), {} };
            if (c.id.isEmpty() || c.id == "default")
                return juce::Result::fail ("Every colour needs an \"id\" other than \"default\"");
            if (c.name.isEmpty()) c.name = c.id;
            if (! detail::parseColour (entry["value"], c.colour))
                return juce::Result::fail (c.id + ": expected \"value\": \"#rrggbb\"");
            loadedColours.push_back (c);
        }
    }

    // Looks in this file first, so a theme can build on an earlier one.
    auto lookUp = [&loaded] (const juce::String& rawId, Palette& light, Palette& dark)
    {
        const auto id = canonicalId (rawId);
        for (auto it = loaded.rbegin(); it != loaded.rend(); ++it)
            if (it->first.id == id) { light = it->first; dark = it->second; return true; }
        if (! contains (id)) return false;
        light = find (id, false);
        dark = find (id, true);
        return true;
    };

    for (auto& entry : *list)
    {
        const auto id = canonicalId (entry["id"].toString());
        if (id.isEmpty()) return juce::Result::fail ("Every theme needs an \"id\"");

        Palette light, dark;
        const bool existing = lookUp (id, light, dark);
        if (entry.hasProperty ("base"))
        {
            if (! lookUp (entry["base"].toString(), light, dark))
                return juce::Result::fail (id + ": unknown base \"" + entry["base"].toString() + "\"");
        }
        else if (! existing)
            lookUp ("bevel", light, dark);

        const auto name = entry.hasProperty ("name") ? entry["name"].toString()
                          : existing ? find (id, false).name : id;
        auto style = light.style;
        if (entry.hasProperty ("style"))
        {
            const auto text = entry["style"].toString();
            if      (text == "bevel" || text == "classic") style = Style::bevel;
            else if (text == "gel" || text == "luna")  style = Style::gel;
            else if (text == "glass" || text == "aero")  style = Style::glass;
            else return juce::Result::fail (id + ": style must be bevel, gel or glass");
        }

        // "effects": any of the names in Effects; values left out keep the base theme's (or the style's) setting.
        Effects fx = light.fx;
        if (entry.hasProperty ("effects"))
        {
            auto* object = entry["effects"].getDynamicObject();
            if (object == nullptr) return juce::Result::fail (id + ".effects must be an object");
            for (auto& property : object->getProperties())
            {
                const auto key = property.name.toString();
                const double limit = key.endsWith ("adius") ? 32.0 : 1.0;
                const auto value = property.value;
                bool known = false, valid = false;
                forEachEffect (fx, [&] (const char* effectName, float& member)
                {
                    if (key != effectName) return;
                    known = true;
                    valid = (value.isInt() || value.isInt64() || value.isDouble()) && (double) value >= 0.0 && (double) value <= limit;
                    if (valid) member = (float) (double) value;
                });
                if (! known) return juce::Result::fail (id + ": unknown effect \"" + key + "\"");
                if (! valid) return juce::Result::fail (id + ".effects." + key + ": expected a number from 0 to " + juce::String (limit));
            }
        }

        for (auto* p : { &light, &dark })
        {
            p->fx = fx;
            p->id = id;
            p->name = name;
            p->style = style;
        }

        // "accent" applies first, so colours given by name win over it.
        for (bool darkMode : { false, true })
        {
            auto& palette = darkMode ? dark : light;
            const juce::String mode (darkMode ? "dark" : "light");
            const auto colours = entry[juce::Identifier (mode)];
            const auto accent = colours.hasProperty ("accent") ? colours["accent"] : entry["accent"];
            if (! accent.isVoid())
            {
                juce::Colour colour;
                if (! detail::parseColour (accent, colour))
                    return juce::Result::fail (id + ": bad accent colour");
                palette = withAccent (palette, colour);
            }
            const auto result = detail::readColours (colours, palette, id + "." + mode);
            if (result.failed()) return result;
        }
        loaded.push_back ({ light, dark });
    }

    for (auto& t : loaded) addTheme (t.first, t.second);
    for (auto& c : loadedColours) addColourChoice (c);
    return juce::Result::ok();
}

inline juce::Result loadThemes (const juce::File& file)
{
    if (! file.existsAsFile()) return juce::Result::fail ("No theme file at " + file.getFullPathName());
    return loadThemes (file.loadFileAsString());
}
} // namespace classic
