#pragma once

#include "BuiltIns.h"
#include <juce_dsp/juce_dsp.h>
#include "CpuMeter.h"
#include "AudioTap.h"

// The native modules: small, single-purpose nodes (gain, filter, delay, arpeggiator...) meant to be wired
// together, or grouped into a larger module. They are ordinary processors with ordinary parameters, so
// macros, modulators, MIDI learn and panel controls work on them like on any plugin.
class ModuleProcessor : public BuiltInProcessor, public TapProvider
{
public:
    enum Type
    {
        gain, pan, channel, width, crossfade, select, dcBlock,                 // audio utilities
        filter, compressor, limiter, gate, saturator,                          // filters and dynamics
        delay, oscillator, noise, bitcrusher, sidechain, envFilter, sampler, ringMod, stepGate, vocoder, granular, convolver, visualizer,                                // time and generators
        transpose, channelMap, keyRange, velocity, arpeggiator,                // MIDI and control
        chord, scaleLock, randomise,
        numTypes
    };

    struct Info { const char* id; const char* name; const char* family; const char* blurb; };

    // One parameter of a module.
    struct Def
    {
        const char* id;
        const char* name;
        int kind;              // 0 float, 1 choice, 2 toggle, 3 whole number
        float lo, hi, def;
        const char* unit;      // shown after the number
        float centre = 0.0f;   // for a float: the value halfway along the control (0 is linear)
        const char* choices = "";   // for a choice: names separated by |
    };

    static const Info& info (Type);
    static std::vector<Def> defs (Type);
    // Modules made of modules (Chorus, Reverb, EQ...): a saved group of the small ones, built into the app.
    struct Composite { const char* name; const char* blurb; const char* xml; };
    static const Composite* composites (int& count);

    // sampler: the file to play (a WAV, AIFF, FLAC or MP3), kept in the module's state
    bool loadSample (const juce::File&);

    // how the module window lays its controls out: 0 wrapped, 1 one row, 2 one column
    int layoutMode = 0;
    bool loadSampleFromMemory (const juce::MemoryBlock&, const juce::String& name);
    juce::String getSamplePath() const { return samplePath; }

    static int typeFromKind (const juce::String& kind);   // -1 when it is not a module
    static std::unique_ptr<ModuleProcessor> create (const juce::String& kind);

    explicit ModuleProcessor (Type);

    Type getType() const { return type; }
    TapSource* getTapSource() override { return type == visualizer ? &tapSource : nullptr; }
    juce::String kind() const override { return juce::String ("mod.") + info (type).id; }
    const juce::String getName() const override { return info (type).name; }
    bool acceptsMidi() const override { return isMidiModule() || type == sampler; }
    bool producesMidi() const override { return isMidiModule(); }
    double getTailLengthSeconds() const override { return type == delay ? 2.0 : 0.0; }
    bool isBusesLayoutSupported (const BusesLayout&) const override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    const CpuMeter& getCpuMeter() const { return cpuMeter; }
    juce::RangedAudioParameter* param (int i) const { return params[(size_t) i]; }
    int numParams() const { return (int) params.size(); }

    bool isMidiModule() const { return type >= transpose; }

private:
    float value (int i) const { auto* p = params[(size_t) i]; return p->convertFrom0to1 (p->getValue()); }

    // processing, one per module type
    void doGain (juce::AudioBuffer<float>&);
    void doPan (juce::AudioBuffer<float>&);
    void doChannel (juce::AudioBuffer<float>&);
    void doWidth (juce::AudioBuffer<float>&);
    void doCrossfade (juce::AudioBuffer<float>&);
    void doDcBlock (juce::AudioBuffer<float>&);
    void doFilter (juce::AudioBuffer<float>&);
    void doCompressor (juce::AudioBuffer<float>&);
    void doLimiter (juce::AudioBuffer<float>&);
    void doGate (juce::AudioBuffer<float>&);
    void doSaturator (juce::AudioBuffer<float>&);
    void doDelay (juce::AudioBuffer<float>&);
    void doOscillator (juce::AudioBuffer<float>&, juce::MidiBuffer&);
    void doNoise (juce::AudioBuffer<float>&);
    void doVocoder (juce::AudioBuffer<float>&);
    void doGranular (juce::AudioBuffer<float>&);
    void doRingMod (juce::AudioBuffer<float>&);
    void doStepGate (juce::AudioBuffer<float>&);
    void doBitcrusher (juce::AudioBuffer<float>&);
    void doMidi (juce::MidiBuffer&, int numSamples);

    Type type;
    std::vector<juce::RangedAudioParameter*> params;
    double sampleRate = 44100.0;

    // state shared by several modules
    float lastA = 1.0f, lastB = 1.0f;
    float z1[2] {}, z2[2] {};              // filter / dc blocker memory
    float envState = 0.0f, envState2 = 0.0f;   // dynamics
    bool first = true;

    // delay
    juce::AudioBuffer<float> line;
    int writePos = 0;
    float smoothedTime = 0.0f;

    // oscillator / noise
    double phase = 0.0;
    int heldNote = -1;
    float oscAmp = 0.0f;
    juce::Random rng;
    float pink[7] {};

    void doSidechain (juce::AudioBuffer<float>&);
    void doEnvFilter (juce::AudioBuffer<float>&);
    void doSampler (juce::AudioBuffer<float>&, juce::MidiBuffer&);

    // envelope filter
    juce::dsp::StateVariableTPTFilter<float> efFilter[2];
    float efEnv = 0.0f;

    // sampler
    struct SampleVoice { int note = -1; double pos = 0.0; float gain = 0.0f; bool held = false; float env = 0.0f; };
    SampleVoice voices[8];
    std::shared_ptr<juce::AudioBuffer<float>> sampleData;
    double sampleRateOfFile = 44100.0;
    juce::String samplePath;
    juce::MemoryBlock sampleFileBytes;   // the file as loaded, kept so the patch and presets carry the sound
    juce::SpinLock sampleLock;
    TapSource tapSource;
    std::unique_ptr<juce::dsp::Oversampling<float>> satOversampler[2];   // 2x and 4x for the saturator
    int satMode = 0;
    void doVisualizer (juce::AudioBuffer<float>&);
    // convolution reverb: a generated room, or an impulse response loaded like a sampler's sound
    juce::dsp::Convolution conv;
    juce::AudioBuffer<float> convDry;
    float convLastSize = -1.0f, convLastDamp = -1.0f;
    bool convFromFile = false;
    struct ConvTimer : juce::Timer { ModuleProcessor& owner; explicit ConvTimer (ModuleProcessor& o) : owner (o) {} void timerCallback() override { owner.convPoll(); } };
    ConvTimer convTimer { *this };
    void convPoll();
    void convBuildGenerated();
    void convUseSample();
    void doConvolver (juce::AudioBuffer<float>&);
    // vocoder and granular
    juce::dsp::StateVariableTPTFilter<float> vcMod[16], vcCar[16];
    float vcEnv[16] {};
    struct Grain { bool on = false; double pos = 0.0, inc = 1.0; int age = 0, len = 1; };
    std::vector<float> grBuf[2];
    Grain grains[48];
    int grWrite = 0;
    double grNext = 0.0;
    juce::Random grRand;
    // ring modulator and step gate
    double rmPhase = 0.0, sgPhase = 0.0;
    float sgGain = 0.0f;
    // bitcrusher
    float held[2] {};
    int holdCount = 0;

    // MIDI
    CpuMeter cpuMeter;
    std::vector<int> chordOut[16][128];
    int sounding[16][128] {};              // transpose: what each note on went out as
    std::vector<int> heldNotes;            // arpeggiator
    double nextStep = 0.0, offAt = 0.0;
    int arpSounding = -1, arpIndex = 0, arpDirection = 1, lastVelocity = 100;
};
