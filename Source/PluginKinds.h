#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

// Automatic categorising of scanned plugins. Everything is derived from the
// description the format handed us, so it works the same for VST3, AU, LV2,
// LADSPA and CLAP: the Kind from the channel / instrument flags, the Category
// from whatever category text the format provides (VST3 "Fx|Reverb", an LV2
// class such as "Reverb Plugin", an AU type, CLAP features, ...) and, failing
// that, from the plugin's name.
namespace kinds
{
    enum class Kind { instrument, effect, midiEffect };

    inline const char* kindName (Kind k)
    {
        switch (k)
        {
            case Kind::instrument: return "Instrument";
            case Kind::effect:     return "Effect";
            case Kind::midiEffect: return "MIDI effect";
        }
        return "Effect";
    }

    inline const juce::StringArray& categoryNames()
    {
        static const juce::StringArray names {
            "Reverb", "Delay", "Dynamics", "EQ / Filter", "Distortion", "Modulation", "Pitch",
            "Spatial", "Synth", "Sampler", "Analyzer", "Utility", "Generator", "MIDI", "Other" };
        return names;
    }

    struct Info
    {
        Kind kind = Kind::effect;
        juce::String category = "Other";
        bool sidechain = false;      // more than one stereo pair of inputs
        bool multiOut = false;       // more than one stereo pair of outputs
    };

    inline bool hasAny (const juce::String& text, std::initializer_list<const char*> words)
    {
        const auto padded = " " + text + " ";

        for (auto* w : words)
            if (padded.containsIgnoreCase (w))
                return true;

        return false;
    }

    inline juce::String categoryFromText (const juce::String& t)
    {
        if (hasAny (t, { "reverb", "room", "hall", "plate", "spring" }))                                   return "Reverb";
        if (hasAny (t, { "delay", "echo" }))                                                                return "Delay";
        if (hasAny (t, { "compress", "limiter", "gate", "expander", "dynamics", "envelope", "transient",
                         "deesser", "de-esser", "clipper" }))                                               return "Dynamics";
        if (hasAny (t, { "equaliz", "equalis", " eq ", "filter", "crossover", "x-over", "lowpass", "highpass", "bandpass",
                         "formant", "vocoder" }))                                                           return "EQ / Filter";
        if (hasAny (t, { "distort", "saturat", "overdrive", "waveshap", "bitcrush", "fuzz", "amp sim",
                         "simulator", "tape", "tube", "crusher", "aliasing" }))                             return "Distortion";
        if (hasAny (t, { "chorus", "flang", "phas", "modulat", "tremolo", "vibrato", "rotary", "ring mod",
                         "pulsator", "wah", "lfo" }))                                                       return "Modulation";
        if (hasAny (t, { "pitch", "tuner", "harmoniz", "shifter" }))                                        return "Pitch";
        if (hasAny (t, { "spatial", "stereo", "panner", "pan ", "surround", "widen", "haas", "binaural",
                         "spread", "mid/side" }))                                                           return "Spatial";
        if (hasAny (t, { "analy", "spectrum", "scope", "meter", "loudness" }))                              return "Analyzer";
        if (hasAny (t, { "sampler", "drum", "rompler" }))                                                   return "Sampler";
        if (hasAny (t, { "synth", "organ", "piano", "oscillat", "instrument" }))                            return "Synth";
        if (hasAny (t, { "generator", "noise", "tone", "signal" }))                                         return "Generator";
        if (hasAny (t, { "midi", "arpegg", "note", "chord" }))                                              return "MIDI";
        if (hasAny (t, { "utility", "gain", "tool", "mixer", "mono", "volume", "amplifier", "router",
                         "delay line" }))                                                                   return "Utility";
        return {};
    }

    inline Info classify (const juce::PluginDescription& d)
    {
        Info info;

        const bool noAudioIn  = d.numInputChannels  <= 0;
        const bool noAudioOut = d.numOutputChannels <= 0;

        if (d.isInstrument || (noAudioIn && ! noAudioOut))
            info.kind = Kind::instrument;
        else if (noAudioOut)
            info.kind = Kind::midiEffect;
        else
            info.kind = Kind::effect;

        // A MIDI processor that declared a stereo bus it never uses is still one.
        if (hasAny (d.category, { "midi", "note effect", "note-effect", "arpeggiator" })
            && ! hasAny (d.category, { "instrument", "synth" }))
            info.kind = Kind::midiEffect;

        info.sidechain = d.numInputChannels  > 2 && info.kind == Kind::effect;
        info.multiOut  = d.numOutputChannels > 2;

        auto cat = categoryFromText (d.category);

        if (cat.isEmpty() && info.kind == Kind::instrument)
            cat = categoryFromText (d.name);

        if (cat.isEmpty())
            cat = categoryFromText (d.name);

        if (info.kind == Kind::midiEffect && (cat.isEmpty() || cat == "Utility"))
            cat = "MIDI";

        if (info.kind == Kind::instrument && (cat.isEmpty() || cat == "Utility" || cat == "Other"))
            cat = "Synth";

        info.category = cat.isEmpty() ? juce::String ("Other") : cat;
        return info;
    }

    // Filters used by the list.
    struct Filter
    {
        int kind = -1;               // -1 any, otherwise a Kind
        juce::String format;         // empty = any
        juce::String category;       // empty = any
        bool sidechainOnly = false;

        bool active() const { return kind >= 0 || format.isNotEmpty() || category.isNotEmpty() || sidechainOnly; }

        bool accepts (const juce::PluginDescription& d) const
        {
            const auto info = classify (d);

            if (kind >= 0 && (int) info.kind != kind) return false;
            if (format.isNotEmpty() && d.pluginFormatName != format) return false;
            if (category.isNotEmpty() && info.category != category) return false;
            if (sidechainOnly && ! info.sidechain) return false;
            return true;
        }
    };

    // Search terms may also hit the kind and category ("instrument", "reverb").
    inline bool matchesSearch (const juce::PluginDescription& d, const juce::StringArray& terms)
    {
        const auto info = classify (d);

        for (const auto& term : terms)
        {
            const bool hit = d.name.containsIgnoreCase (term)
                          || d.manufacturerName.containsIgnoreCase (term)
                          || d.pluginFormatName.containsIgnoreCase (term)
                          || info.category.containsIgnoreCase (term)
                          || juce::String (kindName (info.kind)).containsIgnoreCase (term)
                          || (info.sidechain && juce::String ("sidechain").containsIgnoreCase (term));

            if (! hit)
                return false;
        }

        return true;
    }
}
