#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// One modulator: a source of a 0..1 value that can drive any parameter, the
// way a Bitwig modulator does. It is not an audio node: it owns parameters
// (so a knob or another modulator can modulate it) and is advanced once per
// block by the processor that owns it.
//
//  - LFO: sine, triangle, saw up, saw down or square, in Hz or locked to the
//    host tempo.
//  - Random: sample and hold, a new value each cycle.
//  - Envelope: follows the level of the audio coming into this instance.
class ModulatorProcessor : public juce::AudioProcessor
{
public:
    enum Type { off = 0, lfo, random, envelope, follower };
    enum Shape { sine = 0, triangle, sawUp, sawDown, square, smoothRandom, steppedShape, expUp, expDown, bounce, custom, numShapes };

    ModulatorProcessor() : AudioProcessor (BusesProperties())
    {
        addParameter (type = new juce::AudioParameterChoice ({ "type", 1 }, "Type",
                                                             juce::StringArray { "Off", "LFO", "Random", "Envelope", "Follower" }, 0));
        addParameter (shape = new juce::AudioParameterChoice ({ "shape", 1 }, "Shape",
                                                              juce::StringArray { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Smooth random", "Steps", "Exp up", "Exp down", "Bounce", "Custom" }, 0));

        addParameter (rate = new juce::AudioParameterFloat (
            { "rate", 1 }, "Rate", juce::NormalisableRange<float> (0.05f, 30.0f, 0.0f, 0.35f), 1.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
            {
                return juce::String (v, v < 10.0f ? 2 : 1) + " Hz";
            })));

        addParameter (sync = new juce::AudioParameterBool ({ "sync", 1 }, "Sync", false));
        addParameter (division = new juce::AudioParameterChoice ({ "division", 1 }, "Division",
                                                                 juce::StringArray { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32" }, 4));
        addParameter (phase = new juce::AudioParameterFloat ({ "phase", 1 }, "Phase", juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f));

        addParameter (attack = new juce::AudioParameterFloat (
            { "attack", 1 }, "Attack", juce::NormalisableRange<float> (1.0f, 500.0f, 0.0f, 0.4f), 10.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 0) + " ms"; })));

        addParameter (release = new juce::AudioParameterFloat (
            { "release", 1 }, "Release", juce::NormalisableRange<float> (1.0f, 2000.0f, 0.0f, 0.4f), 150.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 0) + " ms"; })));

        // Added later: they sit after the original eight so saved mappings to a modulator's parameters keep their index.
        addParameter (depth = new juce::AudioParameterFloat ({ "depth", 1 }, "Depth", juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f));
        addParameter (offset = new juce::AudioParameterFloat ({ "offset", 1 }, "Offset", juce::NormalisableRange<float> (-1.0f, 1.0f), 0.0f));
        addParameter (smooth = new juce::AudioParameterFloat (
            { "smooth", 1 }, "Smoothing", juce::NormalisableRange<float> (0.0f, 2000.0f, 0.0f, 0.4f), 0.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 0) + " ms"; })));
        addParameter (invert = new juce::AudioParameterBool ({ "invert", 1 }, "Invert", false));
        addParameter (retrigger = new juce::AudioParameterBool ({ "retrigger", 1 }, "Retrigger", false));
        addParameter (follow = new juce::AudioParameterInt ({ "follow", 1 }, "Follow macro", 1, 1024, 1));
        addParameter (steps = new juce::AudioParameterInt ({ "steps", 1 }, "Steps", 2, 16, 4));
        addParameter (width = new juce::AudioParameterFloat ({ "width", 1 }, "Pulse width", juce::NormalisableRange<float> (0.05f, 0.95f), 0.5f));

        for (int i = 0; i < kCurvePoints; ++i)
            curve[(size_t) i].store (defaultCurve (i));
    }

    static constexpr int kCurvePoints = 16;
    static float defaultCurve (int i)   // a rounded hump, so Custom starts as something usable
    {
        return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) kCurvePoints);
    }

    // Length of one cycle in beats for each division choice.
    static double beatsFor (int divisionIndex)
    {
        static const double beats[] = { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125 };
        return beats[juce::jlimit (0, 7, divisionIndex)];
    }

    // Audio thread. ppq < 0 means the host gave no position, so synced
    // modulators free-run at the given tempo.
    void advance (int numSamples, double sampleRate, double bpm, double ppq, float inputLevel)
    {
        const int t = type->getIndex();
        const double seconds = (double) numSamples / juce::jmax (1.0, sampleRate);

        if (t == off)
        {
            raw = 0.0f;
            output.store (0.0f);
            smoothed = 0.0f;
            lastPpq = ppq;
            return;
        }

        if (retrigger->get() && ppq >= 0.0 && (lastPpq < 0.0 || ppq < lastPpq - 1.0e-6))
        {
            freePhase = 0.0;
            lastPhase = 0.0;
            held = rng.nextFloat();
        }

        lastPpq = ppq;

        if (t == envelope)
        {
            const float target = juce::jlimit (0.0f, 1.0f, inputLevel);
            const float ms = target > env ? attack->get() : release->get();
            env += (target - env) * (1.0f - std::exp ((float) (-seconds * 1000.0 / juce::jmax (1.0f, ms))));
            finish (env, seconds);
            return;
        }

        if (t == follower)
        {
            finish (juce::jlimit (0.0f, 1.0f, followValue.load()), seconds);
            return;
        }

        double p;

        if (sync->get())
        {
            const double beats = beatsFor (division->getIndex());

            if (ppq >= 0.0)
            {
                p = ppq / beats;
            }
            else
            {
                freePhase += (bpm / 60.0) * seconds / beats;
                p = freePhase;
            }
        }
        else
        {
            freePhase += (double) rate->get() * seconds;
            p = freePhase;
        }

        p += (double) phase->get();
        p -= std::floor (p);

        if (p < lastPhase)   // the cycle wrapped: pick the next random value
        {
            previousHeld = held;
            held = rng.nextFloat();
        }

        lastPhase = p;
        phaseOut.store ((float) p);

        if (t == random)
        {
            finish (held, seconds);
            return;
        }

        finish (shapeAt ((float) p), seconds);
    }

    // The raw 0..1 value of the current shape at a point in the cycle.
    float shapeAt (float p) const
    {
        switch (shape->getIndex())
        {
            case sine:         return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * p);   // starts at 0
            case triangle:     return p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;
            case sawUp:        return p;
            case sawDown:      return 1.0f - p;
            case square:       return p < width->get() ? 1.0f : 0.0f;
            case smoothRandom: { const float s = p * p * (3.0f - 2.0f * p); return previousHeld + (held - previousHeld) * s; }
            case steppedShape: { const int n = steps->get(); return juce::jmin (1.0f, std::floor (p * (float) n) / (float) (n - 1)); }
            case expUp:        return p * p * p;
            case expDown:      { const float q = 1.0f - p; return q * q * q; }
            case bounce:       return std::abs (std::sin (juce::MathConstants<float>::pi * p * 2.0f));
            case custom:       return curveAt (p);
            default:           break;
        }

        return p;
    }

    // The same shapes for drawing, where there is no running state: random shapes use a fixed pattern.
    float drawShapeAt (float p) const
    {
        static const float pattern[] = { 0.2f, 0.75f, 0.45f, 0.95f, 0.1f, 0.6f, 0.35f, 0.85f };
        const int s = shape->getIndex();

        if (s == smoothRandom)
        {
            const float x = p * 4.0f;
            const int i = (int) x;
            const float f = x - (float) i, e = f * f * (3.0f - 2.0f * f);
            return pattern[i & 7] + (pattern[(i + 1) & 7] - pattern[i & 7]) * e;
        }

        return shapeAt (p);
    }

    // Linear between the curve points; it wraps from the last point to the first.
    float curveAt (float p) const
    {
        const float x = juce::jlimit (0.0f, 0.99999f, p) * (float) kCurvePoints;
        const int i = (int) x;
        const float f = x - (float) i;
        const float a = curve[(size_t) i].load(), b = curve[(size_t) ((i + 1) % kCurvePoints)].load();
        return a + (b - a) * f;
    }

    // Invert, depth and offset, then the slew. This is what the mappings read.
    void finish (float value, double seconds)
    {
        raw = juce::jlimit (0.0f, 1.0f, value);
        float v = invert->get() ? 1.0f - raw : raw;
        v = juce::jlimit (0.0f, 1.0f, offset->get() + depth->get() * v);
        const float ms = smooth->get();

        if (ms > 0.5f)
            smoothed += (v - smoothed) * (1.0f - std::exp ((float) (-seconds * 1000.0 / (double) ms)));
        else
            smoothed = v;

        output.store (smoothed);
    }

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }

    const juce::String getName() const override { return "Modulator"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // The parameters in order, then the custom curve, name and colour. The first version held only the first
    // eight parameters (with shorter lists of types and shapes); those are converted on load.
    static constexpr int kCurveMagic = 0x4d4f4443;

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::MemoryOutputStream out (dest, false);
        out.writeInt (getParameters().size());

        for (auto* p : getParameters())
            out.writeFloat (p->getValue());

        out.writeInt (kCurveMagic);

        for (auto& c : curve)
            out.writeFloat (c.load());

        out.writeString (customName);
        out.writeInt ((int) customColour);
    }

    void setStateInformation (const void* data, int size) override
    {
        juce::MemoryInputStream in (data, (size_t) size, false);
        const int count = in.readInt();
        const bool legacy = count <= 8;

        for (int i = 0; i < count && i < getParameters().size() && ! in.isExhausted(); ++i)
        {
            float v = in.readFloat();

            if (legacy && i == 0)  v = (float) juce::roundToInt (v * 3.0f) / 4.0f;     // 4 types became 5
            if (legacy && i == 1)  v = (float) juce::roundToInt (v * 4.0f) / (float) (numShapes - 1);   // 5 shapes became 11

            getParameters()[i]->setValue (v);
        }

        if (legacy)
        {
            for (int i = 8; i < getParameters().size(); ++i)
                getParameters()[i]->setValue (getParameters()[i]->getDefaultValue());
        }

        if (! in.isExhausted() && in.readInt() == kCurveMagic)
        {
            for (auto& c : curve)
                c.store (in.readFloat());

            customName = in.readString();
            customColour = (juce::uint32) in.readInt();
        }
    }

    void resetToDefaults()
    {
        for (auto* p : getParameters())
            p->setValue (p->getDefaultValue());

        freePhase = lastPhase = 0.0;
        env = 0.0f;
        held = previousHeld = 0.0f;
        smoothed = raw = 0.0f;
        lastPpq = -1.0;

        for (int i = 0; i < kCurvePoints; ++i)
            curve[(size_t) i].store (defaultCurve (i));

        customName = {};
        customColour = 0;
    }

    juce::AudioParameterChoice* type = nullptr;
    juce::AudioParameterChoice* shape = nullptr;
    juce::AudioParameterFloat* rate = nullptr;
    juce::AudioParameterBool* sync = nullptr;
    juce::AudioParameterChoice* division = nullptr;
    juce::AudioParameterFloat* phase = nullptr;
    juce::AudioParameterFloat* attack = nullptr;
    juce::AudioParameterFloat* release = nullptr;
    juce::AudioParameterFloat* depth = nullptr;
    juce::AudioParameterFloat* offset = nullptr;
    juce::AudioParameterFloat* smooth = nullptr;
    juce::AudioParameterBool* invert = nullptr;
    juce::AudioParameterBool* retrigger = nullptr;
    juce::AudioParameterInt* follow = nullptr;
    juce::AudioParameterInt* steps = nullptr;
    juce::AudioParameterFloat* width = nullptr;

    std::array<std::atomic<float>, kCurvePoints> curve;   // the Custom shape; edited from the UI
    std::atomic<float> followValue { 0.0f };               // set by the owner before advance: the macro a Follower watches
    juce::String customName;                               // message thread only
    juce::uint32 customColour = 0;                         // 0 follows the default colour for the slot

    std::atomic<float> output { 0.0f };   // read by the mapping code and drawn by the UI
    std::atomic<float> phaseOut { 0.0f }; // where in its cycle an LFO or random modulator is, for the panel's displays

private:
    double freePhase = 0.0, lastPhase = 0.0, lastPpq = -1.0;
    float env = 0.0f, held = 0.0f, previousHeld = 0.0f, smoothed = 0.0f, raw = 0.0f;
    juce::Random rng;
};
