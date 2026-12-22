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
    enum Type { off = 0, lfo, random, envelope };

    ModulatorProcessor() : AudioProcessor (BusesProperties())
    {
        addParameter (type = new juce::AudioParameterChoice ({ "type", 1 }, "Type",
                                                             juce::StringArray { "Off", "LFO", "Random", "Envelope" }, 0));
        addParameter (shape = new juce::AudioParameterChoice ({ "shape", 1 }, "Shape",
                                                              juce::StringArray { "Sine", "Triangle", "Saw up", "Saw down", "Square" }, 0));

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

        if (t == off)
        {
            output.store (0.0f);
            return;
        }

        const double seconds = (double) numSamples / juce::jmax (1.0, sampleRate);

        if (t == envelope)
        {
            const float target = juce::jlimit (0.0f, 1.0f, inputLevel);
            const float ms = target > env ? attack->get() : release->get();
            env += (target - env) * (1.0f - std::exp ((float) (-seconds * 1000.0 / juce::jmax (1.0f, ms))));
            output.store (env);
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

        if (t == random)
        {
            if (p < lastPhase)   // the cycle wrapped: pick a new value
                held = rng.nextFloat();

            lastPhase = p;
            phaseOut.store ((float) p);
            output.store (held);
            return;
        }

        lastPhase = p;
        phaseOut.store ((float) p);
        output.store (shapeValue (shape->getIndex(), (float) p));
    }

    static float shapeValue (int shapeIndex, float p)
    {
        switch (shapeIndex)
        {
            case 0:  return 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * p);   // sine, starts at 0
            case 1:  return p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;                           // triangle
            case 2:  return p;                                                               // saw up
            case 3:  return 1.0f - p;                                                        // saw down
            default: return p < 0.5f ? 1.0f : 0.0f;                                          // square
        }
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

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::MemoryOutputStream out (dest, false);
        out.writeInt (getParameters().size());

        for (auto* p : getParameters())
            out.writeFloat (p->getValue());
    }

    void setStateInformation (const void* data, int size) override
    {
        juce::MemoryInputStream in (data, (size_t) size, false);
        const int count = in.readInt();

        for (int i = 0; i < count && i < getParameters().size() && ! in.isExhausted(); ++i)
            getParameters()[i]->setValue (in.readFloat());
    }

    void resetToDefaults()
    {
        for (auto* p : getParameters())
            p->setValue (p->getDefaultValue());

        freePhase = lastPhase = 0.0;
        env = 0.0f;
        held = 0.0f;
    }

    juce::AudioParameterChoice* type = nullptr;
    juce::AudioParameterChoice* shape = nullptr;
    juce::AudioParameterFloat* rate = nullptr;
    juce::AudioParameterBool* sync = nullptr;
    juce::AudioParameterChoice* division = nullptr;
    juce::AudioParameterFloat* phase = nullptr;
    juce::AudioParameterFloat* attack = nullptr;
    juce::AudioParameterFloat* release = nullptr;

    std::atomic<float> output { 0.0f };   // read by the mapping code and drawn by the UI
    std::atomic<float> phaseOut { 0.0f }; // where in its cycle an LFO or random modulator is, for the panel's displays

private:
    double freePhase = 0.0, lastPhase = 0.0;
    float env = 0.0f, held = 0.0f;
    juce::Random rng;
};
