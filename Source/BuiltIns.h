#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

// Nodes that come with Ultrapatcher: a mixer and a keyboard. They are ordinary
// processors, so cords, mappings, bypass and presets treat them like plugins.
class BuiltInProcessor : public juce::AudioProcessor
{
public:
    using juce::AudioProcessor::AudioProcessor;

    virtual juce::String kind() const = 0;   // how a patch file names it

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

//==============================================================================
// A mixer with one stereo input pair per channel. With eight channels it is the
// Patcher's mixer and has solo and a master level; with one it is the channel
// mixer that sits inside a rack chain.
class MixerProcessor : public BuiltInProcessor
{
public:
    static constexpr int kChannels = 8;

    struct Channel
    {
        juce::AudioParameterFloat* volume = nullptr;
        juce::AudioParameterFloat* pan = nullptr;
        juce::AudioParameterBool* mute = nullptr;
        juce::AudioParameterBool* solo = nullptr;   // null with one channel
        float lastL = 0.0f, lastR = 0.0f;
    };

    explicit MixerProcessor (int numChannels)
        : BuiltInProcessor (BusesProperties()
                                .withInput  ("Inputs", numChannels > 1 ? juce::AudioChannelSet::discreteChannels (numChannels * 2)
                                                                       : juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
          channels ((size_t) numChannels)
    {
        for (int i = 0; i < numChannels; ++i)
        {
            auto& c = channels[(size_t) i];
            const auto prefix = numChannels > 1 ? "In " + juce::String (i + 1) + " " : juce::String();
            const auto id = "c" + juce::String (i);

            addParameter (c.volume = level (id + "volume", prefix + "Volume"));
            addParameter (c.pan = new juce::AudioParameterFloat (
                { id + "pan", 1 }, prefix + "Pan", juce::NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                {
                    const int pct = juce::roundToInt (std::abs (v) * 100.0f);
                    return pct == 0 ? juce::String ("C") : juce::String (pct) + (v < 0.0f ? " L" : " R");
                })));
            addParameter (c.mute = new juce::AudioParameterBool ({ id + "mute", 1 }, prefix + "Mute", false));

            if (numChannels > 1)
                addParameter (c.solo = new juce::AudioParameterBool ({ id + "solo", 1 }, prefix + "Solo", false));
        }

        if (numChannels > 1)
            addParameter (master = level ("master", "Master"));
    }

    juce::String kind() const override { return "mixer"; }
    const juce::String getName() const override { return channels.size() > 1 ? "Mixer" : "Channel mixer"; }
    int getNumChannels() const { return (int) channels.size(); }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainInputChannelSet().size() == getNumChannels() * 2
            && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void prepareToPlay (double, int samples) override
    {
        sum.setSize (2, juce::jmax (1, samples));
        first = true;
    }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        const int n = buffer.getNumSamples();

        if (buffer.getNumChannels() < 2)
            return;

        sum.setSize (2, n, false, false, true);
        sum.clear();

        bool anySolo = false;

        for (const auto& c : channels)
            anySolo = anySolo || (c.solo != nullptr && c.solo->get());

        const float out = master != nullptr ? master->get() : 1.0f;

        for (int i = 0; i < getNumChannels() && i * 2 + 1 < buffer.getNumChannels(); ++i)
        {
            auto& c = channels[(size_t) i];
            const bool silent = c.mute->get() || (anySolo && ! (c.solo != nullptr && c.solo->get()));
            const float v = silent ? 0.0f : c.volume->get() * out;
            const float angle = (c.pan->get() + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            const float l = v * std::cos (angle) * 1.41421356f;   // unity at the centre,
            const float r = v * std::sin (angle) * 1.41421356f;   // constant power across the field

            if (first)
            {
                c.lastL = l;
                c.lastR = r;
            }

            sum.addFromWithRamp (0, 0, buffer.getReadPointer (i * 2),     n, c.lastL, l);
            sum.addFromWithRamp (1, 0, buffer.getReadPointer (i * 2 + 1), n, c.lastR, r);
            c.lastL = l;
            c.lastR = r;
        }

        first = false;
        buffer.copyFrom (0, 0, sum, 0, 0, n);
        buffer.copyFrom (1, 0, sum, 1, 0, n);
    }

    // Bypassed, everything still comes through, at unity.
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        for (int ch = 2; ch < juce::jmin (buffer.getNumChannels(), getNumChannels() * 2); ++ch)
            buffer.addFrom (ch % 2, 0, buffer, ch, 0, buffer.getNumSamples());
    }

    juce::AudioProcessorEditor* createEditor() override;

    // Saved by parameter id, as normalised values.
    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::XmlElement xml ("MIXER");

        for (auto* p : getParameters())
            if (auto* with = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                xml.setAttribute (with->paramID, (double) p->getValue());

        copyXmlToBinary (xml, dest);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
            for (auto* p : getParameters())
                if (auto* with = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                    if (xml->hasAttribute (with->paramID))
                        p->setValueNotifyingHost ((float) xml->getDoubleAttribute (with->paramID));
    }

    std::vector<Channel> channels;
    juce::AudioParameterFloat* master = nullptr;

private:
    static juce::AudioParameterFloat* level (const juce::String& id, const juce::String& name)
    {
        return new juce::AudioParameterFloat (
            { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 2.0f), 1.0f,
            juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
            {
                return v <= 0.0001f ? juce::String ("-inf dB")
                                    : juce::String (juce::Decibels::gainToDecibels (v), 1) + " dB";
            }));
    }

    juce::AudioBuffer<float> sum;
    bool first = true;
};

//==============================================================================
// What a keyboard plays and whether it holds. Shared, so a panel keyboard
// linked to a keyboard node plays the same keys and shares its hold setting.
struct KeyboardBus
{
    juce::MidiKeyboardState keys;
    std::atomic<bool> latch { false };

    void releaseAll() { keys.allNotesOff (0); }

    void setLatch (bool on)
    {
        if (latch.exchange (on) && ! on)
            releaseAll();   // turning hold off lets go of what it held
    }
};

// A keyboard in the patch: what you play on it joins the MIDI passing through.
class KeyboardProcessor : public BuiltInProcessor
{
public:
    KeyboardProcessor() = default;

    juce::String kind() const override { return "keyboard"; }
    const juce::String getName() const override { return "Keyboard"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        bus->keys.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    }

    void releaseResources() override { if (! bus->latch.load()) bus->keys.reset(); }

    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation (juce::MemoryBlock& dest) override
    {
        juce::XmlElement xml ("KEYBOARD");
        xml.setAttribute ("latch", bus->latch.load());
        copyXmlToBinary (xml, dest);
    }

    void setStateInformation (const void* data, int size) override
    {
        if (auto xml = getXmlFromBinary (data, size))
            bus->latch = xml->getBoolAttribute ("latch", false);
    }

    std::shared_ptr<KeyboardBus> bus = std::make_shared<KeyboardBus>();
};


//==============================================================================
// A feedback loop in the patcher: the cord that would close the loop goes into a hidden "sink", and a
// hidden "source" plays the sound back one block later into the cord's destination. Neither node has
// both an input and an output, so the graph stays free of cycles.
struct FeedbackChannel
{
    juce::AudioBuffer<float> slot[2] { juce::AudioBuffer<float> (2, 16384), juce::AudioBuffer<float> (2, 16384) };
    int length[2] { 0, 0 };
};

class FeedbackSinkProcessor : public BuiltInProcessor
{
public:
    explicit FeedbackSinkProcessor (std::shared_ptr<FeedbackChannel> c)
        : BuiltInProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)), channel (std::move (c)) {}

    juce::String kind() const override { return "feedback.sink"; }
    const juce::String getName() const override { return "Feedback in"; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        auto& s = channel->slot[count & 1];
        const int n = juce::jmin (b.getNumSamples(), s.getNumSamples());

        for (int ch = 0; ch < juce::jmin (2, b.getNumChannels()); ++ch)
            s.copyFrom (ch, 0, b, ch, 0, n);

        channel->length[count & 1] = n;
        ++count;
    }

private:
    std::shared_ptr<FeedbackChannel> channel;
    unsigned count = 0;
};

class FeedbackSourceProcessor : public BuiltInProcessor
{
public:
    explicit FeedbackSourceProcessor (std::shared_ptr<FeedbackChannel> c)
        : BuiltInProcessor (BusesProperties().withOutput ("Out", juce::AudioChannelSet::stereo(), true)), channel (std::move (c)) {}

    juce::String kind() const override { return "feedback.source"; }
    const juce::String getName() const override { return "Feedback out"; }
    bool hasEditor() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override
    {
        const int slotIndex = (int) ((count + 1) & 1);   // the block the sink wrote last time round
        auto& s = channel->slot[slotIndex];
        const int have = juce::jmin (channel->length[slotIndex], b.getNumSamples());

        for (int ch = 0; ch < b.getNumChannels(); ++ch)
        {
            auto* d = b.getWritePointer (ch);
            const auto* r = s.getReadPointer (juce::jmin (ch, 1));

            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const float v = i < have ? r[i] : 0.0f;
                d[i] = std::isfinite (v) ? juce::jlimit (-4.0f, 4.0f, v) : 0.0f;   // a loop may get loud, never endless or broken
            }
        }

        ++count;
    }

private:
    std::shared_ptr<FeedbackChannel> channel;
    unsigned count = 0;
};
