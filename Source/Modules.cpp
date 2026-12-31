#include "Modules.h"
#include "Visualizer.h"
#include "Theme.h"

namespace
{
    constexpr float kPi = juce::MathConstants<float>::pi;

    const ModuleProcessor::Info kInfo[] =
    {
        { "gain",        "Gain",          "Audio utilities",       "Level in dB, with mute and polarity invert." },
        { "pan",         "Pan",           "Audio utilities",       "Place a stereo signal: constant-power pan or balance." },
        { "channel",     "Channel tool",  "Audio utilities",       "Mono, swap, single side, and per-side invert." },
        { "width",       "Stereo width",  "Audio utilities",       "Mid/side width with separate mid and side levels." },
        { "crossfade",   "Crossfade",     "Audio utilities",       "Blend two stereo inputs. The first is A, the side input is B." },
        { "select",      "Selector",      "Audio utilities",       "Pick one of two stereo inputs (the side input is B)." },
        { "dcblock",     "DC blocker",    "Audio utilities",       "Removes DC offset with a high-pass at a few hertz." },
        { "filter",      "Filter",        "Filters and dynamics",  "Low, high, band, notch, shelves and peak." },
        { "compressor",  "Compressor",    "Filters and dynamics",  "Linked stereo compressor with makeup gain." },
        { "limiter",     "Limiter",       "Filters and dynamics",  "Holds the peak level under a ceiling." },
        { "gate",        "Gate",          "Filters and dynamics",  "Quiets the signal below a threshold." },
        { "saturator",   "Saturator",     "Filters and dynamics",  "Soft clip, hard clip or wavefold, with drive and mix." },
        { "delay",       "Delay",         "Time and generators",   "Feedback delay up to two seconds, optional ping-pong." },
        { "oscillator",  "Oscillator",    "Time and generators",   "Sine, triangle, saw or square. Can follow MIDI notes." },
        { "noise",       "Noise",         "Time and generators",   "White or pink noise." },
        { "bitcrusher",  "Bitcrusher",    "Time and generators",   "Reduces bit depth and sample rate." },
        { "sidechain",   "Sidechain compressor", "Filters and dynamics",  "Turns the sound down when the side input (the key) is loud. Good for ducking." },
        { "envfilter",   "Envelope filter", "Filters and dynamics", "A filter that opens when the sound is loud (auto-wah)." },
        { "sampler",     "Sampler",       "Time and generators",   "Plays a sound file from MIDI notes, pitched across the keyboard." },
        { "ringMod",     "Ring modulator","Time and generators",   "Multiplies the sound by a tone for metallic, bell-like timbres." },
        { "stepGate",    "Step gate",     "Time and generators",   "A step sequencer for volume: chops the sound with a 16 step pattern." },
        { "vocoder",     "Vocoder",       "Filters and dynamics",  "Gives the main sound the shape of the side input (a voice, say). Main input is the carrier, side input the modulator." },
        { "granular",    "Granular",      "Time and generators",   "Chops the sound into tiny grains and scatters them: clouds, freezes and pitch smears." },
        { "convolver",   "Convolution reverb", "Time and generators", "Reverb from an impulse response: a generated room, or load a recording of a real space." },
        { "visualizer",  "Visualizer",    "Meters and analysis",   "Shows the sound passing through: spectrum, spectrogram, waveform or stereo field. A side input can be compared." },
        { "transpose",   "Transpose",     "MIDI and control",      "Shifts notes by semitones." },
        { "channelmap",  "Channel map",   "MIDI and control",      "Moves MIDI from one channel to another." },
        { "keyrange",    "Key range",     "MIDI and control",      "Keeps or drops notes by key range." },
        { "velocity",    "Velocity",      "MIDI and control",      "Limits and reshapes note velocity." },
        { "arp",         "Arpeggiator",   "MIDI and control",      "Plays held notes one after another." },
        { "chord",       "Chord",         "MIDI and control",      "Turns each note into a chord." },
        { "scalelock",   "Scale lock",    "MIDI and control",      "Moves notes onto the nearest note of a scale." },
        { "randomise",   "Randomiser",    "MIDI and control",      "Drops notes by chance, and varies pitch and velocity." },
    };

    int audioIns (ModuleProcessor::Type t)
    {
        using T = ModuleProcessor;
        if (t == T::crossfade || t == T::select || t == T::sidechain || t == T::vocoder || t == T::visualizer) return 4;
        if (t == T::oscillator || t == T::noise || t == T::sampler || t >= T::transpose) return 0;
        return 2;
    }

    int audioOuts (ModuleProcessor::Type t) { return t >= ModuleProcessor::transpose ? 0 : 2; }

    float dbToGain (float db) { return juce::Decibels::decibelsToGain (db, -120.0f); }
    float msToCoef (float ms, double sr) { return 1.0f - std::exp (-1.0f / (juce::jmax (0.01f, ms) * 0.001f * (float) sr)); }
}

namespace
{
    const ModuleProcessor::Composite kComposites[] =
    {
#include "Composites.inc"
    };
}

const ModuleProcessor::Composite* ModuleProcessor::composites (int& count)
{
    count = (int) (sizeof (kComposites) / sizeof (kComposites[0]));
    return kComposites;
}

const ModuleProcessor::Info& ModuleProcessor::info (Type t) { return kInfo[(int) t]; }

int ModuleProcessor::typeFromKind (const juce::String& kind)
{
    if (! kind.startsWith ("mod."))
        return -1;

    const auto id = kind.substring (4);

    for (int i = 0; i < numTypes; ++i)
        if (id == kInfo[i].id)
            return i;

    return -1;
}

std::unique_ptr<ModuleProcessor> ModuleProcessor::create (const juce::String& kind)
{
    const int t = typeFromKind (kind);
    return t < 0 ? nullptr : std::make_unique<ModuleProcessor> ((Type) t);
}

std::vector<ModuleProcessor::Def> ModuleProcessor::defs (Type t)
{
    switch (t)
    {
        case gain:       return { { "gain", "Gain", 0, -60, 24, 0, " dB" }, { "mute", "Mute", 2, 0, 1, 0, "" }, { "invert", "Invert polarity", 2, 0, 1, 0, "" } };
        case pan:        return { { "pan", "Pan", 0, -1, 1, 0, "" }, { "mode", "Law", 1, 0, 1, 0, "", 0, "Pan|Balance" } };
        case channel:    return { { "mode", "Mode", 1, 0, 4, 0, "", 0, "Stereo|Mono sum|Left to both|Right to both|Swap sides" },
                                  { "invl", "Invert left", 2, 0, 1, 0, "" }, { "invr", "Invert right", 2, 0, 1, 0, "" } };
        case width:      return { { "width", "Width", 0, 0, 200, 100, " %" }, { "mid", "Mid level", 0, -24, 12, 0, " dB" }, { "side", "Side level", 0, -24, 12, 0, " dB" } };
        case crossfade:  return { { "mix", "A to B", 0, 0, 1, 0.5f, "" }, { "curve", "Curve", 1, 0, 1, 0, "", 0, "Equal power|Linear" } };
        case select:     return { { "input", "Input", 1, 0, 1, 0, "", 0, "A|B" } };
        case dcBlock:    return { { "freq", "Cutoff", 0, 5, 40, 20, " Hz" } };
        case filter:     return { { "type", "Type", 1, 0, 6, 0, "", 0, "Low pass|High pass|Band pass|Notch|Low shelf|High shelf|Peak" },
                                  { "freq", "Frequency", 0, 20, 20000, 1000, " Hz", 1000 }, { "q", "Resonance", 0, 0.1f, 18, 0.707f, "", 1.0f },
                                  { "gain", "Gain", 0, -24, 24, 0, " dB" } };
        case compressor: return { { "thresh", "Threshold", 0, -60, 0, -18, " dB" }, { "ratio", "Ratio", 0, 1, 20, 4, ":1", 4 },
                                  { "attack", "Attack", 0, 0.1f, 200, 10, " ms", 10 }, { "release", "Release", 0, 5, 1000, 120, " ms", 120 },
                                  { "makeup", "Makeup", 0, 0, 24, 0, " dB" } };
        case limiter:    return { { "ceiling", "Ceiling", 0, -24, 0, -1, " dB" }, { "release", "Release", 0, 5, 500, 80, " ms", 80 } };
        case gate:       return { { "thresh", "Threshold", 0, -80, 0, -50, " dB" }, { "attack", "Attack", 0, 0.1f, 50, 1, " ms", 3 },
                                  { "release", "Release", 0, 5, 1000, 100, " ms", 100 }, { "range", "Range", 0, -80, 0, -80, " dB" } };
        case saturator:  return { { "drive", "Drive", 0, 0, 36, 12, " dB" }, { "mode", "Shape", 1, 0, 2, 0, "", 0, "Soft|Hard clip|Fold" },
                                  { "mix", "Mix", 0, 0, 1, 1, "" }, { "out", "Output", 0, -24, 12, 0, " dB" },
                                  { "oversample", "Oversampling", 1, 0, 2, 0, "", 0, "Off|2x|4x" } };
        case delay:      return { { "time", "Time", 0, 1, 2000, 300, " ms", 300 }, { "feedback", "Feedback", 0, 0, 0.95f, 0.35f, "" },
                                  { "mix", "Mix", 0, 0, 1, 0.3f, "" }, { "pingpong", "Ping-pong", 2, 0, 1, 0, "" } };
        case oscillator: return { { "wave", "Waveform", 1, 0, 3, 0, "", 0, "Sine|Triangle|Saw|Square" }, { "freq", "Frequency", 0, 20, 20000, 220, " Hz", 1000 },
                                  { "level", "Level", 0, -60, 0, -12, " dB" }, { "midi", "Follow MIDI notes", 2, 0, 1, 0, "" } };
        case noise:      return { { "colour", "Colour", 1, 0, 1, 0, "", 0, "White|Pink" }, { "level", "Level", 0, -80, 0, -24, " dB" } };
        case sidechain:  return { { "thresh", "Threshold", 0, -60, 0, -30, " dB" }, { "ratio", "Ratio", 0, 1, 20, 6, ":1", 6 },
                                  { "attack", "Attack", 0, 0.1f, 200, 5, " ms", 5 }, { "release", "Release", 0, 5, 1000, 150, " ms", 150 },
                                  { "range", "Max reduction", 0, 0, 60, 24, " dB" } };
        case envFilter:  return { { "type", "Type", 1, 0, 1, 0, "", 0, "Low pass|Band pass" }, { "low", "Closed at", 0, 40, 4000, 200, " Hz", 400 },
                                  { "high", "Open at", 0, 200, 16000, 4000, " Hz", 2000 }, { "sens", "Sensitivity", 0, -40, 20, 0, " dB" },
                                  { "attack", "Attack", 0, 0.5f, 100, 5, " ms", 10 }, { "release", "Release", 0, 5, 1000, 150, " ms", 150 },
                                  { "q", "Resonance", 0, 0.5f, 10, 3, "" } };
        case sampler:    return { { "root", "Root note", 3, 0, 127, 60, "" }, { "gain", "Level", 0, -36, 12, 0, " dB" },
                                  { "loop", "Loop", 2, 0, 1, 0, "" }, { "release", "Release", 0, 5, 2000, 150, " ms", 200 },
                                  { "pitch", "Follow the key", 2, 0, 1, 1, "" } };
        case bitcrusher: return { { "bits", "Bits", 0, 1, 16, 8, " bit" }, { "down", "Downsample", 3, 1, 64, 1, "x" }, { "mix", "Mix", 0, 0, 1, 1, "" } };
        case ringMod:    return { { "freq", "Frequency", 0, 1, 5000, 220, " Hz", 300 }, { "shape", "Shape", 1, 0, 2, 0, "", 0, "Sine|Square|Triangle" },
                                  { "mix", "Mix", 0, 0, 1, 1, "" } };
        case stepGate:   return { { "rate", "Rate", 0, 0.25f, 32, 4, " Hz", 4 }, { "steps", "Steps", 3, 2, 16, 8, "" },
                                  { "pattern", "Pattern (bits)", 3, 0, 65535, 43690, "" }, { "smooth", "Smoothing", 0, 0.5f, 50, 5, " ms", 5 },
                                  { "depth", "Depth", 0, 0, 1, 1, "" } };
        case vocoder:    return { { "bands", "Bands", 3, 4, 16, 12, "" }, { "lo", "Low freq", 0, 40, 1000, 100, " Hz", 200 },
                                  { "hi", "High freq", 0, 2000, 16000, 8000, " Hz", 6000 }, { "release", "Release", 0, 1, 300, 25, " ms", 30 },
                                  { "q", "Sharpness", 0, 1, 12, 5, "" }, { "gain", "Gain", 0, 0, 30, 12, " dB" } };
        case granular:   return { { "size", "Grain size", 0, 10, 500, 80, " ms", 80 }, { "density", "Density", 0, 1, 100, 20, " /s", 20 },
                                  { "pitch", "Pitch", 0, -24, 24, 0, " st" }, { "spread", "Scatter", 0, 0, 1000, 150, " ms", 150 },
                                  { "mix", "Mix", 0, 0, 1, 1, "" } };
        case convolver:  return { { "size", "Room size", 0, 0.3f, 4, 1.5f, " s", 1.5f }, { "damping", "Damping", 0, 0, 1, 0.4f, "" },
                                  { "mix", "Mix", 0, 0, 1, 0.3f, "" }, { "trim", "Wet level", 0, -24, 12, 0, " dB" } };
        case visualizer: return { { "style", "Style", 1, 0, 3, 0, "", 0, "Spectrum|Spectrogram|Waveform|Stereo field" },
                                  { "speed", "Speed", 1, 0, 2, 1, "", 0, "Slow|Medium|Fast" },
                                  { "smooth", "Smoothing", 0, 0, 0.9f, 0.5f, "" }, { "range", "Range", 0, 24, 120, 72, " dB" } };
        case transpose:  return { { "semi", "Semitones", 3, -48, 48, 0, " st" } };
        case channelMap: return { { "from", "From channel", 1, 0, 16, 0, "", 0, "Any|1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16" },
                                  { "to", "To channel", 3, 1, 16, 1, "" } };
        case keyRange:   return { { "low", "Lowest note", 3, 0, 127, 0, "" }, { "high", "Highest note", 3, 0, 127, 127, "" },
                                  { "mode", "Keep", 1, 0, 1, 0, "", 0, "Inside the range|Outside the range" } };
        case velocity:   return { { "min", "Lowest", 3, 1, 127, 1, "" }, { "max", "Highest", 3, 1, 127, 127, "" }, { "curve", "Curve", 0, -1, 1, 0, "" } };
        case arpeggiator:return { { "bpm", "Tempo", 0, 40, 240, 120, " bpm" }, { "div", "Rate", 1, 0, 3, 2, "", 0, "1/4|1/8|1/16|1/32" },
                                  { "pattern", "Pattern", 1, 0, 4, 0, "", 0, "Up|Down|Up and down|Random|As played" },
                                  { "octaves", "Octaves", 3, 1, 4, 1, "" }, { "gate", "Gate", 0, 0.1f, 1, 0.6f, "" } };
        case chord:      return { { "chord", "Chord", 1, 0, 9, 0, "", 0, "Major|Minor|Seventh|Major 7th|Minor 7th|Sus 4|Sus 2|Power|Diminished|Augmented" },
                                  { "inversion", "Inversion", 3, 0, 3, 0, "" }, { "spread", "Spread octaves", 2, 0, 1, 0, "" } };
        case scaleLock:  return { { "root", "Root", 1, 0, 11, 0, "", 0, "C|C#|D|D#|E|F|F#|G|G#|A|A#|B" },
                                  { "scale", "Scale", 1, 0, 9, 0, "", 0, "Major|Minor|Dorian|Phrygian|Lydian|Mixolydian|Major pentatonic|Minor pentatonic|Blues|Harmonic minor" },
                                  { "dir", "Move", 1, 0, 2, 0, "", 0, "Nearest|Down|Up" } };
        case randomise:  return { { "chance", "Chance to play", 0, 0, 1, 1, "" }, { "pitch", "Pitch range", 3, 0, 24, 0, " st" },
                                  { "vel", "Velocity range", 3, 0, 63, 0, "" } };
        default: break;
    }

    return {};
}

ModuleProcessor::ModuleProcessor (Type t)
    : BuiltInProcessor ([t]
      {
          BusesProperties b;

          if (audioIns (t) > 0)
              b = b.withInput ("Input", audioIns (t) == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (audioIns (t)), true);

          if (audioOuts (t) > 0)
              b = b.withOutput ("Output", juce::AudioChannelSet::stereo(), true);

          return b;
      }()),
      type (t)
{
    for (const auto& d : defs (t))
    {
        const juce::ParameterID id { d.id, 1 };
        const juce::String unit (d.unit);
        juce::RangedAudioParameter* p = nullptr;

        if (d.kind == 1)
            p = new juce::AudioParameterChoice (id, d.name, juce::StringArray::fromTokens (d.choices, "|", ""), (int) d.def);
        else if (d.kind == 2)
            p = new juce::AudioParameterBool (id, d.name, d.def > 0.5f);
        else if (d.kind == 3)
            p = new juce::AudioParameterInt (id, d.name, (int) d.lo, (int) d.hi, (int) d.def, juce::AudioParameterIntAttributes().withLabel (unit.trim()));
        else
        {
            juce::NormalisableRange<float> range (d.lo, d.hi);

            if (d.centre > 0.0f)
                range.setSkewForCentre (d.centre);

            p = new juce::AudioParameterFloat (id, d.name, range, d.def,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction ([unit] (float v, int)
                {
                    return juce::String (v, std::abs (v) >= 100.0f ? 0 : std::abs (v) >= 10.0f ? 1 : 2) + unit;
                }));
        }

        addParameter (p);
        params.push_back (p);
    }
}

bool ModuleProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainInputChannelSet().size() == audioIns (type) && l.getMainOutputChannelSet().size() == audioOuts (type);
}

void ModuleProcessor::prepareToPlay (double rate, int)
{
    sampleRate = rate;
    first = true;
    std::fill (std::begin (z1), std::end (z1), 0.0f);
    std::fill (std::begin (z2), std::end (z2), 0.0f);
    envState = envState2 = 0.0f;
    phase = 0.0;
    heldNote = -1;
    oscAmp = 0.0f;
    holdCount = 0;
    heldNotes.clear();
    nextStep = offAt = 0.0;
    arpSounding = -1;
    std::memset (sounding, 0, sizeof (sounding));

    if (type == saturator)
    {
        for (int k = 0; k < 2; ++k)
        {
            satOversampler[k] = std::make_unique<juce::dsp::Oversampling<float>> (2, k + 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
            satOversampler[k]->initProcessing (8192);
        }

        satMode = -1;   // report the latency again
    }

    if (type == visualizer)
    {
        tapSource.rate = rate;
        tapSource.refresh = [this]
        {
            tapSource.style = (int) value (0);
            tapSource.speed = (int) value (1);
            tapSource.smoothing = value (2);
            tapSource.range = value (3);
        };
    }

    if (type == convolver)
    {
        conv.prepare ({ rate, 8192, 2 });
        convDry.setSize (2, 8192);
        convLastSize = convLastDamp = -1.0f;

        if (convFromFile)
            convUseSample();
        else
            convBuildGenerated();

        convTimer.startTimer (120);
    }

    if (type == vocoder)
    {
        for (int i = 0; i < 16; ++i)
        {
            vcMod[i].prepare ({ rate, 512, 1 }); vcCar[i].prepare ({ rate, 512, 1 });
            vcMod[i].setType (juce::dsp::StateVariableTPTFilterType::bandpass); vcCar[i].setType (juce::dsp::StateVariableTPTFilterType::bandpass);
            vcMod[i].reset(); vcCar[i].reset();
            vcEnv[i] = 0.0f;
        }
    }

    if (type == granular)
    {
        for (auto& b : grBuf)
            b.assign ((size_t) juce::jmax (4096.0, rate * 3.0), 0.0f);

        grWrite = 0;
        grNext = 0.0;

        for (auto& g : grains)
            g.on = false;
    }

    if (type == envFilter)
    {
        for (auto& fl : efFilter)
        {
            fl.prepare ({ rate, 512, 1 });
            fl.reset();
        }

        efEnv = 0.0f;
    }

    for (auto& v : voices)
        v = {};

    if (type == delay)
    {
        line.setSize (2, (int) (rate * 2.2) + 8);
        line.clear();
        writePos = 0;
        smoothedTime = value (0);
    }
}

void ModuleProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("MODULE");

    if ((type == sampler || type == convolver) && samplePath.isNotEmpty())
    {
        xml.setAttribute ("file", samplePath);

        // the sound travels inside the patch (up to 16 MB of file), so presets and bundles work on other computers
        if (sampleFileBytes.getSize() > 0 && sampleFileBytes.getSize() <= 16u * 1024u * 1024u)
            xml.setAttribute ("data", juce::Base64::toBase64 (sampleFileBytes.getData(), sampleFileBytes.getSize()));
    }

    if (layoutMode != 0)
        xml.setAttribute ("layout", layoutMode);

    for (auto* p : params)
        xml.setAttribute (p->paramID, (double) p->getValue());

    copyXmlToBinary (xml, dest);
}

void ModuleProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if ((type == sampler || type == convolver) && xml->getStringAttribute ("file").isNotEmpty())
        {
            const auto path = xml->getStringAttribute ("file");
            juce::MemoryBlock bytes;
            juce::MemoryOutputStream decoded (bytes, false);

            if (xml->hasAttribute ("data") && juce::Base64::convertFromBase64 (decoded, xml->getStringAttribute ("data")) && (decoded.flush(), true)
                && loadSampleFromMemory (bytes, juce::File (path).getFileName()))
                samplePath = path;
            else
                loadSample (juce::File (path));
        }

    if (auto xml = getXmlFromBinary (data, size))
        layoutMode = juce::jlimit (0, 2, xml->getIntAttribute ("layout", 0));

    if (auto xml = getXmlFromBinary (data, size))
        for (auto* p : params)
            if (xml->hasAttribute (p->paramID))
                p->setValueNotifyingHost ((float) xml->getDoubleAttribute (p->paramID));
}

//==============================================================================
void ModuleProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const CpuMeter::Scope cpuScope (cpuMeter, sampleRate, buffer.getNumSamples());

    if (isMidiModule())
    {
        doMidi (midi, buffer.getNumSamples());
        return;
    }

    if (buffer.getNumChannels() < 2)
        return;

    switch (type)
    {
        case gain:       doGain (buffer); break;
        case pan:        doPan (buffer); break;
        case channel:    doChannel (buffer); break;
        case width:      doWidth (buffer); break;
        case crossfade:
        case select:     doCrossfade (buffer); break;
        case dcBlock:    doDcBlock (buffer); break;
        case filter:     doFilter (buffer); break;
        case compressor: doCompressor (buffer); break;
        case limiter:    doLimiter (buffer); break;
        case gate:       doGate (buffer); break;
        case saturator:  doSaturator (buffer); break;
        case delay:      doDelay (buffer); break;
        case oscillator: doOscillator (buffer, midi); break;
        case noise:      doNoise (buffer); break;
        case bitcrusher: doBitcrusher (buffer); break;
        case sidechain:  doSidechain (buffer); break;
        case envFilter:  doEnvFilter (buffer); break;
        case sampler:    doSampler (buffer, midi); break;
        case visualizer: doVisualizer (buffer); break;
        case convolver:  doConvolver (buffer); break;
        case vocoder:    doVocoder (buffer); break;
        case granular:   doGranular (buffer); break;
        case ringMod:    doRingMod (buffer); break;
        case stepGate:   doStepGate (buffer); break;
        default: break;
    }

    first = false;
}

void ModuleProcessor::doGain (juce::AudioBuffer<float>& b)
{
    const float target = value (1) > 0.5f ? 0.0f : dbToGain (value (0)) * (value (2) > 0.5f ? -1.0f : 1.0f);

    if (first)
        lastA = target;

    for (int ch = 0; ch < 2; ++ch)
        b.applyGainRamp (ch, 0, b.getNumSamples(), lastA, target);

    lastA = target;
}

void ModuleProcessor::doPan (juce::AudioBuffer<float>& b)
{
    const float p = value (0);
    float l, r;

    if (value (1) < 0.5f)   // constant power, unity at the centre
    {
        const float angle = (p + 1.0f) * kPi * 0.25f;
        l = std::cos (angle) * 1.41421356f;
        r = std::sin (angle) * 1.41421356f;
    }
    else                    // balance: turn down the far side only
    {
        l = juce::jmin (1.0f, 1.0f - p);
        r = juce::jmin (1.0f, 1.0f + p);
    }

    if (first) { lastA = l; lastB = r; }

    b.applyGainRamp (0, 0, b.getNumSamples(), lastA, l);
    b.applyGainRamp (1, 0, b.getNumSamples(), lastB, r);
    lastA = l;
    lastB = r;
}

void ModuleProcessor::doChannel (juce::AudioBuffer<float>& b)
{
    const int mode = (int) value (0);
    const float il = value (1) > 0.5f ? -1.0f : 1.0f, ir = value (2) > 0.5f ? -1.0f : 1.0f;
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float a = l[i] * il, c = r[i] * ir;

        switch (mode)
        {
            case 1:  l[i] = r[i] = (a + c) * 0.5f; break;
            case 2:  l[i] = r[i] = a; break;
            case 3:  l[i] = r[i] = c; break;
            case 4:  l[i] = c; r[i] = a; break;
            default: l[i] = a; r[i] = c; break;
        }
    }
}

void ModuleProcessor::doWidth (juce::AudioBuffer<float>& b)
{
    const float w = value (0) * 0.01f, mid = dbToGain (value (1)), side = dbToGain (value (2));
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float m = (l[i] + r[i]) * 0.5f * mid, s = (l[i] - r[i]) * 0.5f * side * w;
        l[i] = m + s;
        r[i] = m - s;
    }
}

void ModuleProcessor::doCrossfade (juce::AudioBuffer<float>& b)
{
    if (b.getNumChannels() < 4)
        return;

    const bool isSelect = type == select;
    const float m = isSelect ? (value (0) > 0.5f ? 1.0f : 0.0f) : value (0);
    const bool linear = isSelect || value (1) > 0.5f;

    if (first)
        lastA = m;

    const int n = b.getNumSamples();

    for (int i = 0; i < n; ++i)
    {
        const float x = lastA + (m - lastA) * (float) (i + 1) / (float) n;
        const float ga = linear ? 1.0f - x : std::cos (x * kPi * 0.5f);
        const float gb = linear ? x : std::sin (x * kPi * 0.5f);

        for (int ch = 0; ch < 2; ++ch)
            b.getWritePointer (ch)[i] = b.getReadPointer (ch)[i] * ga + b.getReadPointer (ch + 2)[i] * gb;
    }

    lastA = m;
}

void ModuleProcessor::doDcBlock (juce::AudioBuffer<float>& b)
{
    const float R = 1.0f - 2.0f * kPi * value (0) / (float) sampleRate;

    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = b.getWritePointer (ch);
        float x1 = z1[ch], y1 = z2[ch];

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float x = d[i];
            y1 = x - x1 + R * y1;
            x1 = x;
            d[i] = y1;
        }

        z1[ch] = x1;
        z2[ch] = y1;
    }
}

void ModuleProcessor::doFilter (juce::AudioBuffer<float>& b)
{
    // RBJ cookbook biquad, direct form II transposed
    const int kindOf = (int) value (0);
    const float f = juce::jlimit (10.0f, (float) sampleRate * 0.49f, value (1));
    const float q = juce::jmax (0.05f, value (2)), gdb = value (3);
    const float w0 = 2.0f * kPi * f / (float) sampleRate, cw = std::cos (w0), sw = std::sin (w0);
    const float alpha = sw / (2.0f * q), A = std::pow (10.0f, gdb / 40.0f);
    float b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

    switch (kindOf)
    {
        case 0: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case 1: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case 2: b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case 3: b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
        case 4:
        {
            const float s = 2.0f * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
            a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s;
            break;
        }
        case 5:
        {
            const float s = 2.0f * std::sqrt (A) * alpha;
            b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
            a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s;
            break;
        }
        default:
            b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
            break;
    }

    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;

    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = b.getWritePointer (ch);
        float s1 = z1[ch], s2 = z2[ch];

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float x = d[i];
            const float y = b0 * x + s1;
            s1 = b1 * x - a1 * y + s2;
            s2 = b2 * x - a2 * y;
            d[i] = y;
        }

        z1[ch] = s1;
        z2[ch] = s2;
    }
}

void ModuleProcessor::doCompressor (juce::AudioBuffer<float>& b)
{
    const float th = value (0), ratio = value (1), makeup = value (4);
    const float att = msToCoef (value (2), sampleRate), rel = msToCoef (value (3), sampleRate);
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float level = juce::Decibels::gainToDecibels (juce::jmax (std::abs (l[i]), std::abs (r[i])), -120.0f);
        const float over = level - th;
        const float target = over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f;   // dB of reduction
        envState += (target - envState) * (target > envState ? att : rel);
        const float g = dbToGain (makeup - envState);
        l[i] *= g;
        r[i] *= g;
    }
}

void ModuleProcessor::doSidechain (juce::AudioBuffer<float>& b)
{
    if (b.getNumChannels() < 4)
        return;

    const float th = value (0), ratio = value (1), maxCut = value (4);
    const float att = msToCoef (value (2), sampleRate), rel = msToCoef (value (3), sampleRate);
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);
    auto* kl = b.getReadPointer (2);
    auto* kr = b.getReadPointer (3);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float level = juce::Decibels::gainToDecibels (juce::jmax (std::abs (kl[i]), std::abs (kr[i])), -120.0f);
        const float over = level - th;
        const float target = juce::jmin (maxCut, over > 0.0f ? over * (1.0f - 1.0f / ratio) : 0.0f);
        envState += (target - envState) * (target > envState ? att : rel);
        const float g = dbToGain (-envState);
        l[i] *= g;
        r[i] *= g;
    }
}

void ModuleProcessor::doEnvFilter (juce::AudioBuffer<float>& b)
{
    const bool band = value (0) > 0.5f;
    const float lo = value (1), hi = juce::jmax (lo + 1.0f, value (2)), sens = dbToGain (value (3));
    const float att = msToCoef (value (4), sampleRate), rel = msToCoef (value (5), sampleRate), q = value (6);
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    for (auto& fl : efFilter)
    {
        fl.setType (band ? juce::dsp::StateVariableTPTFilterType::bandpass : juce::dsp::StateVariableTPTFilterType::lowpass);
        fl.setResonance (q);
    }

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float level = juce::jlimit (0.0f, 1.0f, juce::jmax (std::abs (l[i]), std::abs (r[i])) * sens);
        efEnv += (level - efEnv) * (level > efEnv ? att : rel);
        // the cutoff moves along the envelope on a pitch-like (exponential) scale
        const float freq = lo * std::pow (hi / lo, efEnv);

        if ((i & 15) == 0)
            for (auto& fl : efFilter)
                fl.setCutoffFrequency (juce::jlimit (20.0f, (float) sampleRate * 0.45f, freq));

        l[i] = efFilter[0].processSample (0, l[i]);
        r[i] = efFilter[1].processSample (0, r[i]);
    }
}

bool ModuleProcessor::loadSample (const juce::File& file)
{
    juce::MemoryBlock bytes;

    if (! file.loadFileAsData (bytes) || ! loadSampleFromMemory (bytes, file.getFileName()))
        return false;

    samplePath = file.getFullPathName();
    return true;
}

bool ModuleProcessor::loadSampleFromMemory (const juce::MemoryBlock& bytes, const juce::String& name)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (std::make_unique<juce::MemoryInputStream> (bytes, false)));
    juce::ignoreUnused (name);

    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->lengthInSamples > 44100 * 600)
        return false;

    auto data = std::make_shared<juce::AudioBuffer<float>> (2, (int) reader->lengthInSamples);
    reader->read (data.get(), 0, (int) reader->lengthInSamples, 0, true, true);

    if (reader->numChannels < 2)
        data->copyFrom (1, 0, *data, 0, 0, data->getNumSamples());

    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        sampleData = data;
        sampleRateOfFile = reader->sampleRate;
    }

    sampleFileBytes = bytes;

    if (type == convolver)
        convUseSample();

    return true;
}

void ModuleProcessor::doSampler (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    std::shared_ptr<juce::AudioBuffer<float>> data;
    double fileRate;

    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);

        if (lock.isLocked())
        {
            data = sampleData;
            fileRate = sampleRateOfFile;
        }
        else
            return;
    }

    if (data == nullptr)
        return;

    const int root = (int) value (0);
    const float level = dbToGain (value (1));
    const bool loop = value (2) > 0.5f, follow = value (4) > 0.5f;
    const float relCoef = msToCoef (value (3), sampleRate);
    const int len = data->getNumSamples();
    int next = 0;

    auto startVoice = [&] (int note, float vel)
    {
        SampleVoice* pick = &voices[0];

        for (auto& v : voices)
        {
            if (v.note < 0) { pick = &v; break; }
            if (v.env < pick->env) pick = &v;
        }

        *pick = { note, 0.0, vel, true, 0.0f };
    };

    auto handle = [&] (const juce::MidiMessage& m)
    {
        if (m.isNoteOn())
            startVoice (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff())
        {
            for (auto& v : voices)
                if (v.note == m.getNoteNumber() && v.held)
                    v.held = false;
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            for (auto& v : voices)
                v.held = false;
    };

    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);
    const int n = b.getNumSamples();
    auto it = midi.begin();

    for (int i = 0; i < n; ++i)
    {
        while (it != midi.end() && (*it).samplePosition <= i)
        {
            handle ((*it).getMessage());
            ++it;
        }

        float sl = 0.0f, sr = 0.0f;

        for (auto& v : voices)
        {
            if (v.note < 0)
                continue;

            v.env += ((v.held ? 1.0f : 0.0f) - v.env) * (v.held ? 0.02f : relCoef);

            if (! v.held && v.env < 0.0005f)
            {
                v.note = -1;
                continue;
            }

            const int p0 = (int) v.pos;

            if (p0 >= len - 1)
            {
                if (loop) v.pos = 0.0;
                else      { v.note = -1; continue; }
            }

            const int p = (int) v.pos;
            const float frac = (float) (v.pos - p);
            const float a0 = data->getSample (0, p), a1 = data->getSample (0, juce::jmin (len - 1, p + 1));
            const float c0 = data->getSample (1, p), c1 = data->getSample (1, juce::jmin (len - 1, p + 1));
            const float g = v.gain * v.env * level;
            sl += (a0 + (a1 - a0) * frac) * g;
            sr += (c0 + (c1 - c0) * frac) * g;
            v.pos += (fileRate / sampleRate) * (follow ? std::pow (2.0, (v.note - root) / 12.0) : 1.0);
        }

        l[i] = sl;
        r[i] = sr;
    }

    (void) next;
}

void ModuleProcessor::doLimiter (juce::AudioBuffer<float>& b)
{
    const float ceiling = dbToGain (value (0)), rel = msToCoef (value (1), sampleRate);
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    if (first)
        envState = 1.0f;

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float peak = juce::jmax (std::abs (l[i]), std::abs (r[i]));
        const float want = peak > ceiling ? ceiling / peak : 1.0f;

        if (want < envState)
            envState = want;                       // instant attack, so nothing gets over
        else
            envState += (1.0f - envState) * rel;

        l[i] *= envState;
        r[i] *= envState;
    }
}

void ModuleProcessor::doGate (juce::AudioBuffer<float>& b)
{
    const float th = dbToGain (value (0)), range = dbToGain (value (3));
    const float att = msToCoef (value (1), sampleRate), rel = msToCoef (value (2), sampleRate), det = msToCoef (30.0f, sampleRate);
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float level = juce::jmax (std::abs (l[i]), std::abs (r[i]));
        envState2 = level > envState2 ? level : envState2 + (level - envState2) * det;
        const float target = envState2 >= th ? 1.0f : range;
        envState += (target - envState) * (target > envState ? att : rel);
        l[i] *= envState;
        r[i] *= envState;
    }
}

void ModuleProcessor::doSaturator (juce::AudioBuffer<float>& b)
{
    const float drive = dbToGain (value (0)), mix = value (2), out = dbToGain (value (3));
    const int shape = (int) value (1);
    const int mode = juce::jlimit (0, 2, (int) value (4));

    auto shapeSamples = [&] (float* d, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = d[i], v = x * drive;
            const float y = shape == 0 ? std::tanh (v)
                          : shape == 1 ? juce::jlimit (-1.0f, 1.0f, v)
                                       : std::asin (std::sin (v * kPi * 0.5f)) * 2.0f / kPi;
            d[i] = (x + (y - x) * mix) * out;
        }
    };

    if (mode != satMode)   // oversampling delays the sound a little; say so
    {
        satMode = mode;
        setLatencySamples (mode > 0 && satOversampler[mode - 1] != nullptr ? (int) std::lround (satOversampler[mode - 1]->getLatencyInSamples()) : 0);
    }

    if (mode > 0 && satOversampler[mode - 1] != nullptr)
    {
        auto& os = *satOversampler[mode - 1];

        for (int start = 0; start < b.getNumSamples(); start += 8192)
        {
            const int n = juce::jmin (8192, b.getNumSamples() - start);
            juce::dsp::AudioBlock<float> block (b.getArrayOfWritePointers(), 2, (size_t) start, (size_t) n);
            auto up = os.processSamplesUp (block);

            for (size_t ch = 0; ch < 2; ++ch)
                shapeSamples (up.getChannelPointer (ch), (int) up.getNumSamples());

            os.processSamplesDown (block);
        }

        return;
    }

    for (int ch = 0; ch < 2; ++ch)
        shapeSamples (b.getWritePointer (ch), b.getNumSamples());
}

void ModuleProcessor::doDelay (juce::AudioBuffer<float>& b)
{
    const int size = line.getNumSamples();

    if (size < 16)
        return;

    const float fb = value (1), mix = value (2);
    const bool ping = value (3) > 0.5f;
    const float target = value (0);
    const float glide = msToCoef (60.0f, sampleRate);
    float* ring[2] = { line.getWritePointer (0), line.getWritePointer (1) };

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        smoothedTime += (target - smoothedTime) * glide;
        const float delaySamples = juce::jlimit (1.0f, (float) size - 4.0f, smoothedTime * 0.001f * (float) sampleRate);
        float read = (float) writePos - delaySamples;

        if (read < 0.0f)
            read += (float) size;

        const int i0 = (int) read, i1 = (i0 + 1) % size;
        const float frac = read - (float) i0;
        float wet[2];

        for (int ch = 0; ch < 2; ++ch)
            wet[ch] = ring[ch][i0] * (1.0f - frac) + ring[ch][i1] * frac;

        const float in[2] = { b.getReadPointer (0)[i], b.getReadPointer (1)[i] };

        if (ping)   // each side feeds the other; the input enters on the left
        {
            ring[0][writePos] = (in[0] + in[1]) * 0.5f + wet[1] * fb;
            ring[1][writePos] = wet[0] * fb;
        }
        else
        {
            ring[0][writePos] = in[0] + wet[0] * fb;
            ring[1][writePos] = in[1] + wet[1] * fb;
        }

        for (int ch = 0; ch < 2; ++ch)
            b.getWritePointer (ch)[i] = in[ch] * (1.0f - mix * 0.5f) + wet[ch] * mix;

        writePos = (writePos + 1) % size;
    }
}

namespace
{
    float polyBlep (double t, double dt)
    {
        if (t < dt)       { t /= dt;           return (float) (t + t - t * t - 1.0); }
        if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
        return 0.0f;
    }
}

void ModuleProcessor::doOscillator (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi)
{
    // MIDI arrives at the start of the block: close enough for a basic voice
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();

        if (m.isNoteOn())
            heldNote = m.getNoteNumber();
        else if (m.isNoteOff() && m.getNoteNumber() == heldNote)
            heldNote = -1;
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            heldNote = -1;
    }

    const bool follow = value (3) > 0.5f;
    const double freq = follow && heldNote >= 0 ? juce::MidiMessage::getMidiNoteInHertz (heldNote) : (double) value (1);
    const double dt = freq / sampleRate;
    const float level = dbToGain (value (2));
    const int wave = (int) value (0);
    const float target = follow ? (heldNote >= 0 ? 1.0f : 0.0f) : 1.0f;
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        oscAmp += (target - oscAmp) * 0.01f;
        float y = 0.0f;

        switch (wave)
        {
            case 0: y = std::sin ((float) (phase * 2.0 * juce::MathConstants<double>::pi)); break;
            case 1: y = (float) (4.0 * std::abs (phase - 0.5) - 1.0); break;
            case 2: y = (float) (2.0 * phase - 1.0) - polyBlep (phase, dt); break;
            default:
                y = phase < 0.5 ? 1.0f : -1.0f;
                y += polyBlep (phase, dt);
                y -= polyBlep (std::fmod (phase + 0.5, 1.0), dt);
                break;
        }

        l[i] = r[i] = y * level * oscAmp;
        phase += dt;

        if (phase >= 1.0)
            phase -= 1.0;
    }
}

void ModuleProcessor::doNoise (juce::AudioBuffer<float>& b)
{
    const float level = dbToGain (value (1));
    const bool pinkNoise = value (0) > 0.5f;
    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float w = rng.nextFloat() * 2.0f - 1.0f;
        float y = w;

        if (pinkNoise)   // Paul Kellet's economy filter
        {
            pink[0] = 0.99886f * pink[0] + w * 0.0555179f;
            pink[1] = 0.99332f * pink[1] + w * 0.0750759f;
            pink[2] = 0.96900f * pink[2] + w * 0.1538520f;
            pink[3] = 0.86650f * pink[3] + w * 0.3104856f;
            pink[4] = 0.55000f * pink[4] + w * 0.5329522f;
            pink[5] = -0.7616f * pink[5] - w * 0.0168980f;
            y = (pink[0] + pink[1] + pink[2] + pink[3] + pink[4] + pink[5] + pink[6] + w * 0.5362f) * 0.11f;
            pink[6] = w * 0.115926f;
        }

        l[i] = y * level;
        r[i] = (pinkNoise ? y : rng.nextFloat() * 2.0f - 1.0f) * level;
    }
}

// The sound passes through untouched; what the picture needs is copied aside while someone is looking.
void ModuleProcessor::doVisualizer (juce::AudioBuffer<float>& b)
{
    if (! tapSource.wanted())
        return;

    tapSource.a.push (b, 2);

    if (b.getNumChannels() >= 4)
    {
        const float* side[2] = { b.getReadPointer (2), b.getReadPointer (3) };
        juce::AudioBuffer<float> view (const_cast<float**> (side), 2, b.getNumSamples());
        tapSource.b.push (view, 2);

        if (view.getMagnitude (0, 0, b.getNumSamples()) > 1.0e-5f || view.getMagnitude (1, 0, b.getNumSamples()) > 1.0e-5f)
            tapSource.sideBlocks = 60;
        else if (tapSource.sideBlocks.load() > 0)
            --tapSource.sideBlocks;
    }
}

// scales an impulse response so that noise comes out as loud as it went in
static void unitEnergy (juce::AudioBuffer<float>& ir)
{
    double sum = 0.0;

    for (int ch = 0; ch < ir.getNumChannels(); ++ch)
        sum += std::pow (ir.getRMSLevel (ch, 0, ir.getNumSamples()), 2.0) * ir.getNumSamples();

    sum /= juce::jmax (1, ir.getNumChannels());

    if (sum > 1.0e-12)
        ir.applyGain ((float) (1.0 / std::sqrt (sum)));
}

void ModuleProcessor::convBuildGenerated()
{
    const double sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    const float size = value (0), damp = value (1);
    const int len = juce::jmax (256, (int) (size * sr));
    const float fc = 16000.0f * std::pow (0.1f, damp);
    const float a = std::exp (-juce::MathConstants<float>::twoPi * fc / (float) sr);
    juce::AudioBuffer<float> ir (2, len);

    for (int ch = 0; ch < 2; ++ch)
    {
        juce::Random rnd (1234 + ch * 77);
        float y = 0.0f;
        auto* d = ir.getWritePointer (ch);

        for (int i = 0; i < len; ++i)
        {
            const float t = (float) i / (float) sr;
            const float env = std::exp (-6.9078f * t / size) * juce::jmin (1.0f, (float) i / (0.003f * (float) sr));   // -60 dB at the set time, 3 ms fade in
            y = (1.0f - a) * (rnd.nextFloat() * 2.0f - 1.0f) * env + a * y;
            d[i] = y;
        }
    }

    convLastSize = size;
    convLastDamp = damp;
    unitEnergy (ir);
    conv.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
}

void ModuleProcessor::convUseSample()
{
    std::shared_ptr<juce::AudioBuffer<float>> data;
    double fileRate;

    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        data = sampleData;
        fileRate = sampleRateOfFile;
    }

    if (data == nullptr || data->getNumSamples() == 0)
        return;

    convFromFile = true;
    juce::AudioBuffer<float> ir (*data);
    unitEnergy (ir);
    conv.loadImpulseResponse (std::move (ir), fileRate, juce::dsp::Convolution::Stereo::yes,
                              juce::dsp::Convolution::Trim::yes, juce::dsp::Convolution::Normalise::no);
}

void ModuleProcessor::convPoll()   // on the message thread: rebuild the generated room when its knobs move
{
    if (type != convolver || convFromFile || sampleRate <= 0.0)
        return;

    if (std::abs (value (0) - convLastSize) > 0.01f || std::abs (value (1) - convLastDamp) > 0.005f)
        convBuildGenerated();
}

void ModuleProcessor::doConvolver (juce::AudioBuffer<float>& b)
{
    const float mix = value (2), wetGain = dbToGain (value (3));

    for (int start = 0; start < b.getNumSamples(); start += 8192)
    {
        const int n = juce::jmin (8192, b.getNumSamples() - start);

        for (int ch = 0; ch < 2; ++ch)
            convDry.copyFrom (ch, 0, b, ch, start, n);

        juce::dsp::AudioBlock<float> block (b.getArrayOfWritePointers(), 2, (size_t) start, (size_t) n);
        conv.process (juce::dsp::ProcessContextReplacing<float> (block));

        for (int ch = 0; ch < 2; ++ch)
        {
            auto* w = b.getWritePointer (ch) + start;
            const auto* d = convDry.getReadPointer (ch);

            for (int i = 0; i < n; ++i)
                w[i] = d[i] * (1.0f - mix) + w[i] * wetGain * mix;
        }
    }
}

void ModuleProcessor::doVocoder (juce::AudioBuffer<float>& b)
{
    if (b.getNumChannels() < 4)
        return;

    const int bands = juce::jlimit (4, 16, (int) value (0));
    const float lo = value (1), hi = juce::jmax (lo * 1.5f, value (2));
    const float rel = msToCoef (value (3), sampleRate), q = value (4), gain = dbToGain (value (5));
    float freq[16];

    for (int k = 0; k < bands; ++k)
    {
        freq[k] = lo * std::pow (hi / lo, (float) k / (float) (bands - 1));
        vcMod[k].setCutoffFrequency (freq[k]); vcCar[k].setCutoffFrequency (freq[k]);
        vcMod[k].setResonance (q); vcCar[k].setResonance (q);
    }

    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);
    auto* ml = b.getReadPointer (2);
    auto* mr = b.getReadPointer (3);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const float car = 0.5f * (l[i] + r[i]), mod = 0.5f * (ml[i] + mr[i]);
        float sum = 0.0f;

        for (int k = 0; k < bands; ++k)
        {
            const float e = std::abs (vcMod[k].processSample (0, mod)) / q;
            vcEnv[k] += (e - vcEnv[k]) * (e > vcEnv[k] ? 0.2f : rel);
            sum += vcCar[k].processSample (0, car) / q * vcEnv[k];
        }

        l[i] = r[i] = sum * gain * 2.0f;
    }
}

void ModuleProcessor::doGranular (juce::AudioBuffer<float>& b)
{
    const int n = (int) grBuf[0].size();

    if (n < 4096)
        return;

    const double sr = juce::jmax (1.0, sampleRate);
    const int len = juce::jmax (64, (int) (value (0) * 0.001 * sr));
    const double interval = sr / juce::jmax (1.0f, value (1));
    const double inc = std::pow (2.0, (double) value (2) / 12.0);
    const int scatter = (int) (value (3) * 0.001 * sr);
    const float mix = value (4);
    const float norm = 1.0f / juce::jmax (1.0f, std::sqrt (value (1) * value (0) * 0.001f));
    auto* d0 = b.getWritePointer (0);
    auto* d1 = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        grBuf[0][(size_t) grWrite] = d0[i];
        grBuf[1][(size_t) grWrite] = d1[i];

        if ((grNext -= 1.0) <= 0.0)
        {
            grNext += interval;

            for (auto& g : grains)
                if (! g.on)
                {
                    // start far enough back that a faster read never catches the write head
                    const int back = juce::jmin (n - 8, (int) (len * juce::jmax (1.0, inc)) + 8 + (int) (grRand.nextFloat() * (float) scatter));
                    g.pos = (double) (grWrite - back + n);
                    g.inc = inc;
                    g.len = len;
                    g.age = 0;
                    g.on = true;
                    break;
                }
        }

        float wl = 0.0f, wr = 0.0f;

        for (auto& g : grains)
        {
            if (! g.on)
                continue;

            const double p = std::fmod (g.pos, (double) n);
            const int i0 = (int) p, i1 = (i0 + 1) % n;
            const float fr = (float) (p - i0);
            const float win = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) g.age / (float) g.len);
            wl += (grBuf[0][(size_t) i0] + (grBuf[0][(size_t) i1] - grBuf[0][(size_t) i0]) * fr) * win;
            wr += (grBuf[1][(size_t) i0] + (grBuf[1][(size_t) i1] - grBuf[1][(size_t) i0]) * fr) * win;
            g.pos += g.inc;

            if (++g.age >= g.len)
                g.on = false;
        }

        d0[i] += (wl * norm - d0[i]) * mix;
        d1[i] += (wr * norm - d1[i]) * mix;
        grWrite = (grWrite + 1) % n;
    }
}

void ModuleProcessor::doRingMod (juce::AudioBuffer<float>& b)
{
    const double inc = (double) value (0) / juce::jmax (1.0, sampleRate);
    const int shape = (int) value (1);
    const float mix = value (2);
    auto* d0 = b.getWritePointer (0);
    auto* d1 = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        float m;

        if (shape == 0)      m = std::sin ((float) (rmPhase * juce::MathConstants<double>::twoPi));
        else if (shape == 1) m = rmPhase < 0.5 ? 1.0f : -1.0f;
        else                 m = (float) (rmPhase < 0.5 ? 4.0 * rmPhase - 1.0 : 3.0 - 4.0 * rmPhase);

        rmPhase += inc;
        rmPhase -= std::floor (rmPhase);
        d0[i] += (d0[i] * m - d0[i]) * mix;
        d1[i] += (d1[i] * m - d1[i]) * mix;
    }
}

void ModuleProcessor::doStepGate (juce::AudioBuffer<float>& b)
{
    const int steps = juce::jlimit (2, 16, (int) value (1));
    const int pattern = (int) value (2);
    const double inc = (double) value (0) / juce::jmax (1.0, sampleRate);   // rate is whole patterns per second
    const float coef = 1.0f - std::exp (-1.0f / (juce::jmax (0.1f, value (3)) * 0.001f * (float) sampleRate));
    const float depth = value (4);
    auto* d0 = b.getWritePointer (0);
    auto* d1 = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const int step = juce::jlimit (0, steps - 1, (int) (sgPhase * steps));
        const float target = ((pattern >> step) & 1) != 0 ? 1.0f : 1.0f - depth;
        sgGain += (target - sgGain) * coef;
        sgPhase += inc;
        sgPhase -= std::floor (sgPhase);
        d0[i] *= sgGain;
        d1[i] *= sgGain;
    }
}

void ModuleProcessor::doBitcrusher (juce::AudioBuffer<float>& b)
{
    const float steps = std::pow (2.0f, value (0) - 1.0f);
    const int down = juce::jmax (1, (int) value (1));
    const float mix = value (2);
    auto* d0 = b.getWritePointer (0);
    auto* d1 = b.getWritePointer (1);

    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        if (holdCount <= 0)
        {
            held[0] = std::round (d0[i] * steps) / steps;
            held[1] = std::round (d1[i] * steps) / steps;
            holdCount = down;
        }

        --holdCount;
        d0[i] += (held[0] - d0[i]) * mix;
        d1[i] += (held[1] - d1[i]) * mix;
    }
}

//==============================================================================
void ModuleProcessor::doMidi (juce::MidiBuffer& midi, int numSamples)
{
    juce::MidiBuffer out;

    switch (type)
    {
        case transpose:
        {
            const int semi = (int) value (0);

            for (const auto meta : midi)
            {
                auto m = meta.getMessage();

                if (m.isNoteOn())
                {
                    const int note = juce::jlimit (0, 127, m.getNoteNumber() + semi);
                    sounding[m.getChannel() - 1][m.getNoteNumber()] = note - m.getNoteNumber();
                    m.setNoteNumber (note);
                }
                else if (m.isNoteOff())
                {
                    const int note = juce::jlimit (0, 127, m.getNoteNumber() + sounding[m.getChannel() - 1][m.getNoteNumber()]);
                    m.setNoteNumber (note);
                }

                out.addEvent (m, meta.samplePosition);
            }

            break;
        }

        case channelMap:
        {
            const int from = (int) value (0), to = (int) value (1);

            for (const auto meta : midi)
            {
                auto m = meta.getMessage();

                if (m.getChannel() > 0 && (from == 0 || m.getChannel() == from))
                    m.setChannel (to);

                out.addEvent (m, meta.samplePosition);
            }

            break;
        }

        case keyRange:
        {
            const int lo = juce::jmin ((int) value (0), (int) value (1)), hi = juce::jmax ((int) value (0), (int) value (1));
            const bool inside = value (2) < 0.5f;

            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();

                if (m.isNoteOnOrOff() && ((m.getNoteNumber() >= lo && m.getNoteNumber() <= hi) != inside))
                    continue;

                out.addEvent (m, meta.samplePosition);
            }

            break;
        }

        case velocity:
        {
            const int lo = juce::jmin ((int) value (0), (int) value (1)), hi = juce::jmax ((int) value (0), (int) value (1));
            const float curve = value (2);
            const float exponent = std::pow (2.0f, -curve * 2.0f);   // above 0 raises soft notes

            for (const auto meta : midi)
            {
                auto m = meta.getMessage();

                if (m.isNoteOn())
                {
                    const float x = std::pow (m.getFloatVelocity(), exponent);
                    m = juce::MidiMessage::noteOn (m.getChannel(), m.getNoteNumber(), (juce::uint8) juce::jlimit (1, 127, juce::roundToInt ((float) lo + x * (float) (hi - lo))));
                }

                out.addEvent (m, meta.samplePosition);
            }

            break;
        }

        case arpeggiator:
        {
            for (const auto meta : midi)
            {
                const auto m = meta.getMessage();

                if (m.isNoteOn())
                {
                    heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), m.getNoteNumber()), heldNotes.end());
                    heldNotes.push_back (m.getNoteNumber());
                    lastVelocity = m.getVelocity();
                }
                else if (m.isNoteOff())
                {
                    heldNotes.erase (std::remove (heldNotes.begin(), heldNotes.end(), m.getNoteNumber()), heldNotes.end());
                }
                else if (m.isAllNotesOff() || m.isAllSoundOff())
                {
                    heldNotes.clear();
                }
                else
                {
                    out.addEvent (m, meta.samplePosition);
                }
            }

            static const double divisions[] = { 1.0, 2.0, 4.0, 8.0 };   // steps per quarter note
            const double stepLength = sampleRate * 60.0 / (double) value (0) / divisions[(int) value (1)];
            const int pattern = (int) value (2), octaves = (int) value (3);
            const double gate = (double) value (4);

            for (;;)
            {
                const double tOff = arpSounding >= 0 ? offAt : 1.0e18;
                const double t = juce::jmin (nextStep, tOff);

                if (t >= (double) numSamples)
                    break;

                const int pos = juce::jlimit (0, juce::jmax (0, numSamples - 1), (int) t);

                if (tOff <= nextStep)
                {
                    out.addEvent (juce::MidiMessage::noteOff (1, arpSounding), pos);
                    arpSounding = -1;
                    continue;
                }

                // a step
                nextStep += stepLength;

                if (heldNotes.empty())
                {
                    arpIndex = 0;
                    arpDirection = 1;
                    continue;
                }

                auto notes = heldNotes;

                if (pattern != 4)
                    std::sort (notes.begin(), notes.end());

                std::vector<int> seq;

                for (int o = 0; o < octaves; ++o)
                    for (int n : notes)
                        seq.push_back (juce::jmin (127, n + 12 * o));

                const int size = (int) seq.size();
                int pick = 0;

                switch (pattern)
                {
                    case 1:  arpIndex = (arpIndex + size - 1) % size; pick = arpIndex; break;
                    case 2:
                        if (size == 1) { pick = 0; break; }
                        arpIndex = juce::jlimit (0, size - 1, arpIndex + arpDirection);
                        if (arpIndex >= size - 1) arpDirection = -1;
                        if (arpIndex <= 0)        arpDirection = 1;
                        pick = arpIndex;
                        break;
                    case 3:  pick = rng.nextInt (size); break;
                    default: arpIndex = (arpIndex + 1) % size; pick = arpIndex; break;
                }

                if (arpSounding >= 0)
                    out.addEvent (juce::MidiMessage::noteOff (1, arpSounding), pos);

                arpSounding = seq[(size_t) juce::jlimit (0, size - 1, pick)];
                out.addEvent (juce::MidiMessage::noteOn (1, arpSounding, (juce::uint8) lastVelocity), pos);
                offAt = t + stepLength * gate;
            }

            nextStep -= numSamples;

            if (arpSounding >= 0)
                offAt -= numSamples;

            if (heldNotes.empty() && arpSounding < 0)
                nextStep = juce::jmax (0.0, nextStep);

            break;
        }

        case chord:
        case scaleLock:
        case randomise:
        {
            static const int chords[10][4] = { { 0, 4, 7, 0 }, { 0, 3, 7, 0 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 }, { 0, 3, 7, 10 },
                                               { 0, 5, 7, 0 }, { 0, 2, 7, 0 }, { 0, 7, 12, 0 }, { 0, 3, 6, 0 }, { 0, 4, 8, 0 } };
            static const int counts[10] = { 3, 3, 4, 4, 4, 3, 3, 3, 3, 3 };
            static const std::vector<std::vector<int>> scales = {
                { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 },
                { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 }, { 0, 2, 4, 7, 9 }, { 0, 3, 5, 7, 10 },
                { 0, 3, 5, 6, 7, 10 }, { 0, 2, 3, 5, 7, 8, 11 } };

            for (const auto meta : midi)
            {
                auto m = meta.getMessage();
                const int ch = juce::jlimit (0, 15, m.getChannel() - 1);

                if (m.isNoteOn())
                {
                    const int note = m.getNoteNumber();

                    if (type == chord)
                    {
                        const int c = (int) value (0), inv = (int) value (1);
                        std::vector<int> iv (chords[c], chords[c] + counts[c]);

                        for (int i = 0; i < inv && i < (int) iv.size() - 1; ++i)
                            iv[(size_t) i] += 12;

                        if (value (2) > 0.5f && iv.size() > 2)
                            iv[1] += 12;

                        std::sort (iv.begin(), iv.end());
                        chordOut[ch][note].clear();

                        for (int i : iv)
                        {
                            const int n = note + i;

                            if (n > 127) continue;
                            chordOut[ch][note].push_back (n);
                            out.addEvent (juce::MidiMessage::noteOn (m.getChannel(), n, m.getVelocity()), meta.samplePosition);
                        }

                        continue;
                    }

                    if (type == scaleLock)
                    {
                        const auto& sc = scales[(size_t) juce::jlimit (0, 9, (int) value (1))];
                        const int root = (int) value (0), dir = (int) value (2);
                        int best = note, bestDist = 1000;

                        for (int d = -6; d <= 6; ++d)
                        {
                            const int n = note + d;

                            if (n < 0 || n > 127) continue;
                            const int degree = ((n - root) % 12 + 12) % 12;

                            if (std::find (sc.begin(), sc.end(), degree) == sc.end()) continue;
                            if ((dir == 1 && d > 0) || (dir == 2 && d < 0)) continue;

                            const int dist = std::abs (d) * 2 + (d > 0 ? 1 : 0);

                            if (dist < bestDist) { bestDist = dist; best = n; }
                        }

                        sounding[ch][note] = best - note;
                        m.setNoteNumber (best);
                    }
                    else   // randomise
                    {
                        if (rng.nextFloat() > value (0))
                        {
                            sounding[ch][note] = -1000;
                            continue;
                        }

                        const int pr = (int) value (1), vr = (int) value (2);
                        const int shift = pr > 0 ? rng.nextInt (pr * 2 + 1) - pr : 0;
                        const int n = juce::jlimit (0, 127, note + shift);
                        const int v = juce::jlimit (1, 127, (int) m.getVelocity() + (vr > 0 ? rng.nextInt (vr * 2 + 1) - vr : 0));
                        sounding[ch][note] = n - note;
                        m = juce::MidiMessage::noteOn (m.getChannel(), n, (juce::uint8) v);
                    }
                }
                else if (m.isNoteOff())
                {
                    const int note = m.getNoteNumber();

                    if (type == chord)
                    {
                        for (int n : chordOut[ch][note])
                            out.addEvent (juce::MidiMessage::noteOff (m.getChannel(), n), meta.samplePosition);

                        chordOut[ch][note].clear();
                        continue;
                    }

                    const int off = sounding[ch][note];

                    if (off == -1000) { sounding[ch][note] = 0; continue; }

                    m.setNoteNumber (juce::jlimit (0, 127, note + off));
                    sounding[ch][note] = 0;
                }

                out.addEvent (m, meta.samplePosition);
            }

            break;
        }

        default:
            return;
    }

    midi.swapWith (out);
}

//==============================================================================
// The editor: one control per parameter, laid out in rows.
namespace
{
    class ModuleEditor : public juce::AudioProcessorEditor
    {
    public:
        explicit ModuleEditor (ModuleProcessor& m) : juce::AudioProcessorEditor (m), module (m)
        {
            blurb.setText (ModuleProcessor::info (m.getType()).blurb, juce::dontSendNotification);
            blurb.setFont (juce::FontOptions (12.5f));
            blurb.setColour (juce::Label::textColourId, theme::muted());
            addAndMakeVisible (blurb);

            for (int i = 0; i < m.numParams(); ++i)
            {
                auto& p = *m.param (i);
                auto* cell = cells.add (new Cell());
                cell->label.setText (p.getName (64), juce::dontSendNotification);
                cell->label.setJustificationType (juce::Justification::centred);
                cell->label.setFont (juce::FontOptions (12.0f));
                addAndMakeVisible (cell->label);

                if (dynamic_cast<juce::AudioParameterChoice*> (&p) != nullptr)
                {
                    cell->kind = Cell::comboKind;
                    cell->combo.addItemList (static_cast<juce::AudioParameterChoice&> (p).choices, 1);
                    cell->comboAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (p, cell->combo);
                    addAndMakeVisible (cell->combo);
                }
                else if (dynamic_cast<juce::AudioParameterBool*> (&p) != nullptr)
                {
                    cell->kind = Cell::toggleKind;
                    cell->toggle.setButtonText (p.getName (64));
                    cell->label.setVisible (false);
                    cell->buttonAttachment = std::make_unique<juce::ButtonParameterAttachment> (p, cell->toggle);
                    addAndMakeVisible (cell->toggle);
                }
                else
                {
                    cell->kind = Cell::knobKind;
                    cell->knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                    cell->knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 16);
                    cell->sliderAttachment = std::make_unique<juce::SliderParameterAttachment> (p, cell->knob);
                    addAndMakeVisible (cell->knob);
                }
            }

            addAndMakeVisible (content);

            for (auto* c : cells)
                for (auto* part : c->parts())
                    content.addAndMakeVisible (*part);

            content.addAndMakeVisible (blurb);
            content.addAndMakeVisible (presetsButton);
            content.addAndMakeVisible (sampleButton);

            if (module.getType() == ModuleProcessor::convolver)
                sampleButton.setButtonText ("Load impulse...");

            sampleButton.onClick = [this]
            {
                chooser = std::make_shared<juce::FileChooser> ("Choose a sound file", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
                juce::Component::SafePointer<ModuleEditor> safe (this);
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
                {
                    if (safe == nullptr || fc.getResult() == juce::File())
                        return;

                    if (safe->module.loadSample (fc.getResult()))
                        safe->blurb.setText (fc.getResult().getFileName(), juce::dontSendNotification);
                    else
                        safe->blurb.setText ("Could not read that file", juce::dontSendNotification);
                });
            };
            presetsButton.onClick = [this] { showPresets(); };

            for (auto* c : cells)
                if (c->kind == Cell::toggleKind)
                    c->label.setVisible (false);

            getProperties().set ("flexible", true);   // a panel's plugin GUI box resizes this editor instead of scaling it
            setResizable (true, false);
            setResizeLimits (200, 90, 1600, 1200);
            setSize (440, 270);
        }

        void paint (juce::Graphics& g) override
        {
            if (! (bool) getProperties().getWithDefault ("inPanel", false))
                g.fillAll (theme::pal().face);
        }

        // The controls flow to the width given; when that is too tall for the height, everything is
        // drawn smaller (and so wider) until it fits.
        void resized() override
        {
            float scale = 1.0f;
            int contentWidth = getWidth(), contentHeight = flow (contentWidth);

            if (neededWidth > getWidth())   // a single row is wider than the window: draw it smaller
            {
                scale = juce::jmax (0.35f, (float) getWidth() / (float) neededWidth);
                contentWidth = juce::roundToInt ((float) getWidth() / scale);
                contentHeight = flow (contentWidth);
            }

            for (int i = 0; i < 6 && (float) contentHeight * scale > (float) getHeight() + 1.0f && scale > 0.35f; ++i)
            {
                scale = juce::jmax (0.35f, (float) getHeight() / (float) contentHeight);
                contentWidth = juce::roundToInt ((float) getWidth() / scale);
                contentHeight = flow (contentWidth);
            }

            content.setBounds (0, 0, contentWidth, contentHeight);
            content.setTransform (juce::AffineTransform::scale (scale));
            place();
        }

    private:
        // Presets: the knob settings of this kind of module, kept by name in the data folder.
        juce::File presetFolder() const
        {
            return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Ultrapatcher").getChildFile ("module-presets").getChildFile (ModuleProcessor::info (module.getType()).id);
        }

        void showPresets()
        {
            juce::PopupMenu menu, remove;
            juce::Component::SafePointer<ModuleEditor> safe (this);
            const auto files = presetFolder().findChildFiles (juce::File::findFiles, false, "*.xml");

            menu.addItem ("Reset to defaults", [safe]
            {
                if (safe == nullptr) return;
                for (int i = 0; i < safe->module.numParams(); ++i)
                    if (auto* p = safe->module.param (i)) p->setValueNotifyingHost (p->getDefaultValue());
            });
            juce::PopupMenu layout;

            for (int i = 0; i < 3; ++i)
                layout.addItem (i == 0 ? "Wrap to the window" : i == 1 ? "One row" : "One column", true, module.layoutMode == i, [safe, i]
                {
                    if (safe == nullptr) return;
                    safe->module.layoutMode = i;
                    safe->resized();
                });

            menu.addSubMenu ("Layout", layout);
            menu.addSeparator();

            for (const auto& f : files)
            {
                menu.addItem (f.getFileNameWithoutExtension(), [safe, f] { if (safe != nullptr) safe->loadPreset (f); });
                remove.addItem (f.getFileNameWithoutExtension(), [f] { f.deleteFile(); });
            }

            if (files.isEmpty())
                menu.addItem ("(no presets saved yet)", false, false, nullptr);

            menu.addSeparator();
            menu.addItem ("Save these settings as a preset...", [safe]
            {
                if (safe == nullptr) return;
                auto* w = new juce::AlertWindow ("Save preset", "Name this preset", juce::MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", {}, "Name");
                w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
                {
                    const auto name = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());

                    if (r == 1 && name.isNotEmpty() && safe != nullptr)
                        safe->savePreset (name);
                }), true);
            });
            menu.addSubMenu ("Delete a preset", remove, ! files.isEmpty());
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetsButton));
        }

        void savePreset (const juce::String& name)
        {
            juce::XmlElement xml ("ModulePreset");

            for (int i = 0; i < module.numParams(); ++i)
                if (auto* p = module.param (i))
                    xml.setAttribute (p->paramID, (double) p->getValue());

            presetFolder().createDirectory();
            xml.writeTo (presetFolder().getChildFile (name + ".xml"));
        }

        void loadPreset (const juce::File& f)
        {
            if (auto xml = juce::parseXML (f))
                for (int i = 0; i < module.numParams(); ++i)
                    if (auto* p = module.param (i); p != nullptr && xml->hasAttribute (p->paramID))
                        p->setValueNotifyingHost ((float) xml->getDoubleAttribute (p->paramID));
        }

        struct Cell
        {
            enum Kind { knobKind, comboKind, toggleKind } kind = knobKind;
            juce::Label label;
            juce::Slider knob;
            juce::ComboBox combo;
            juce::ToggleButton toggle;
            std::unique_ptr<juce::SliderParameterAttachment> sliderAttachment;
            std::unique_ptr<juce::ComboBoxParameterAttachment> comboAttachment;
            std::unique_ptr<juce::ButtonParameterAttachment> buttonAttachment;
            juce::Rectangle<int> bounds;

            std::vector<juce::Component*> parts()
            {
                return { &label, kind == knobKind ? static_cast<juce::Component*> (&knob) : kind == comboKind ? static_cast<juce::Component*> (&combo)
                                                                                                           : static_cast<juce::Component*> (&toggle) };
            }
        };

        static juce::Point<int> sizeOf (const Cell& c)
        {
            return c.kind == Cell::knobKind ? juce::Point<int> (92, 108) : c.kind == Cell::comboKind ? juce::Point<int> (170, 52) : juce::Point<int> (170, 28);
        }

        int neededWidth = 0;

        int flow (int width)
        {
            int x = 8, y = 36, rowHeight = 0;
            const int mode = module.layoutMode;
            neededWidth = 0;

            for (auto* c : cells)
            {
                const auto s = sizeOf (*c);

                if (mode != 1 && (mode == 2 || x + s.x > width - 8) && x > 8)
                {
                    x = 8;
                    y += rowHeight + 6;
                    rowHeight = 0;
                }

                c->bounds = { x, y, s.x, s.y };
                x += s.x + 6;
                neededWidth = juce::jmax (neededWidth, x + 2);
                rowHeight = juce::jmax (rowHeight, s.y);
            }

            return y + rowHeight + 12;
        }

        void place()
        {
            presetsButton.setBounds (content.getWidth() - 88, 8, 80, 22);
            const bool sampler = module.getType() == ModuleProcessor::sampler;
            sampleButton.setVisible (sampler || module.getType() == ModuleProcessor::convolver);
            sampleButton.setBounds (content.getWidth() - 208, 8, 112, 22);
            blurb.setBounds (8, 8, content.getWidth() - (sampler ? 220 : 100), 22);

            for (auto* c : cells)
            {
                auto r = c->bounds;

                if (c->kind == Cell::knobKind)
                {
                    c->label.setBounds (r.removeFromTop (16));
                    c->knob.setBounds (r);
                }
                else if (c->kind == Cell::comboKind)
                {
                    c->label.setBounds (r.removeFromTop (18));
                    c->combo.setBounds (r.reduced (2, 2));
                }
                else
                {
                    c->toggle.setBounds (r);
                }
            }
        }

        ModuleProcessor& module;
        juce::Label blurb;
        juce::TextButton presetsButton { "Presets" }, sampleButton { "Load sample..." };
        std::shared_ptr<juce::FileChooser> chooser;
        juce::Component content;
        juce::OwnedArray<Cell> cells;
    };
}

namespace
{
    // The visualizer module's window: the picture takes the window, with its few controls in a strip below.
    class VisualizerEditor : public juce::AudioProcessorEditor, private juce::Timer
    {
    public:
        explicit VisualizerEditor (ModuleProcessor& m) : juce::AudioProcessorEditor (m), module (m), view (nullptr)
        {
            view.setSource (m.getTapSource());
            view.useModuleSettings (true);
            view.configureColour (theme::pal().selection);
            addAndMakeVisible (view);

            auto* style = dynamic_cast<juce::AudioParameterChoice*> (m.param (0));
            auto* speed = dynamic_cast<juce::AudioParameterChoice*> (m.param (1));
            styleBox.addItemList (style->choices, 1);
            speedBox.addItemList (speed->choices, 1);
            styleAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*style, styleBox);
            speedAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*speed, speedBox);

            for (auto* sl : { &smoothSlider, &rangeSlider })
            {
                sl->setSliderStyle (juce::Slider::LinearHorizontal);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 18);
            }

            smoothAttachment = std::make_unique<juce::SliderParameterAttachment> (*m.param (2), smoothSlider);
            rangeAttachment = std::make_unique<juce::SliderParameterAttachment> (*m.param (3), rangeSlider);
            smoothLabel.setText ("Smoothing", juce::dontSendNotification);
            rangeLabel.setText ("Range", juce::dontSendNotification);

            for (auto* c : std::initializer_list<juce::Component*> { &styleBox, &speedBox, &smoothSlider, &rangeSlider, &smoothLabel, &rangeLabel })
                addAndMakeVisible (*c);

            getProperties().set ("flexible", true);
            setResizable (true, false);
            setResizeLimits (260, 160, 1600, 1200);
            setSize (520, 320);
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            if (! (bool) getProperties().getWithDefault ("inPanel", false))
                g.fillAll (theme::pal().face);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (6);
            auto strip = area.removeFromBottom (area.getWidth() > 420 ? 28 : 56);
            view.setBounds (area.withTrimmedBottom (6));

            if (strip.getHeight() > 30)
            {
                auto top = strip.removeFromTop (28);
                styleBox.setBounds (top.removeFromLeft (top.getWidth() / 2 - 3));
                top.removeFromLeft (6);
                speedBox.setBounds (top);
                auto lower = strip;
                smoothLabel.setBounds (lower.removeFromLeft (70));
                smoothSlider.setBounds (lower.removeFromLeft (lower.getWidth() / 2 - 4));
                rangeLabel.setBounds (lower.removeFromLeft (46));
                rangeSlider.setBounds (lower);
            }
            else
            {
                styleBox.setBounds (strip.removeFromLeft (110));
                speedBox.setBounds (strip.removeFromLeft (84).withTrimmedLeft (4));
                smoothLabel.setBounds (strip.removeFromLeft (66).withTrimmedLeft (6));
                smoothSlider.setBounds (strip.removeFromLeft (juce::jmax (60, (strip.getWidth() - 46) / 2)));
                rangeLabel.setBounds (strip.removeFromLeft (46).withTrimmedLeft (6));
                rangeSlider.setBounds (strip);
            }
        }

    private:
        void timerCallback() override { view.tick(); }

        ModuleProcessor& module;
        Visualizer view;
        juce::ComboBox styleBox, speedBox;
        juce::Slider smoothSlider, rangeSlider;
        juce::Label smoothLabel, rangeLabel;
        std::unique_ptr<juce::ComboBoxParameterAttachment> styleAttachment, speedAttachment;
        std::unique_ptr<juce::SliderParameterAttachment> smoothAttachment, rangeAttachment;
    };
}

juce::AudioProcessorEditor* ModuleProcessor::createEditor()
{
    if (type == visualizer)
        return new VisualizerEditor (*this);

    return new ModuleEditor (*this);
}
