#include "PluginProcessor.h"

//==============================================================================
// MIDI learn and controller mapping.

std::vector<UltrapatcherProcessor::MidiBinding> UltrapatcherProcessor::getMidiBindings() const
{
    const juce::SpinLock::ScopedLockType l (midiLock);
    return midiBindings;
}

void UltrapatcherProcessor::setMidiBinding (const MidiBinding& b)
{
    {
        const juce::SpinLock::ScopedLockType l (midiLock);
        midiBindings.erase (std::remove_if (midiBindings.begin(), midiBindings.end(), [&b] (const MidiBinding& x) { return x.slot == b.slot; }), midiBindings.end());
        midiBindings.push_back (b);
    }

    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::removeMidiBinding (int slot)
{
    {
        const juce::SpinLock::ScopedLockType l (midiLock);
        midiBindings.erase (std::remove_if (midiBindings.begin(), midiBindings.end(), [slot] (const MidiBinding& x) { return x.slot == slot; }), midiBindings.end());
    }

    markDirty();
    sendChangeMessage();
}

juce::String UltrapatcherProcessor::describeMidi (const MidiBinding& b) const
{
    static const char* modes[] = { "", ", relative", ", toggle", ", momentary" };
    return (b.kind == 0 ? "CC " + juce::String (b.number) : "Note " + juce::MidiMessage::getMidiNoteName (b.number, true, true, 3))
           + (b.channel == 0 ? ", any channel" : ", channel " + juce::String (b.channel)) + modes[juce::jlimit (0, 3, b.mode)];
}

// Audio thread.
void UltrapatcherProcessor::learnMidi (juce::MidiBuffer& midi)
{
    if (midi.isEmpty())
        return;

    const juce::SpinLock::ScopedTryLockType lock (midiLock);

    if (! lock.isLocked())
        return;

    juce::MidiBuffer kept;
    bool changed = false;

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const bool isCC = m.isController(), isNote = m.isNoteOn() || m.isNoteOff();
        bool used = false;

        if (isCC || isNote)
        {
            const int kind = isCC ? 0 : 1;
            const int number = isCC ? m.getControllerNumber() : m.getNoteNumber();

            lastMidiText = (kind == 0 ? "CC " + juce::String (number) : "Note " + juce::String (number)) + " ch " + juce::String (m.getChannel());

            const int learning = learnSlot.load();

            if (learning >= 0 && (isCC || m.isNoteOn()))
            {
                MidiBinding b;
                b.slot = learning;
                b.kind = kind;
                b.channel = m.getChannel();
                b.number = number;
                b.mode = kind == 1 ? 3 : 0;
                midiBindings.erase (std::remove_if (midiBindings.begin(), midiBindings.end(), [learning] (const MidiBinding& x) { return x.slot == learning; }), midiBindings.end());
                midiBindings.push_back (b);
                learnSlot = -1;
                changed = true;
            }

            for (const auto& b : midiBindings)
            {
                if (b.kind != kind || b.number != number || (b.channel != 0 && b.channel != m.getChannel()) || ! isMacroSlot (b.slot))
                    continue;

                auto* p = pool[(size_t) b.slot];
                float target = p->get();

                if (isCC)
                {
                    const int v = m.getControllerValue();

                    if (b.mode == 1)
                    {
                        const int d = v < 64 ? v : v - 128;
                        target = juce::jlimit (0.0f, 1.0f, p->get() + (float) d * 0.01f);
                    }
                    else if (b.mode == 2)
                    {
                        if (v > 63) target = p->get() > 0.5f ? 0.0f : 1.0f;
                    }
                    else
                    {
                        float x = (float) v / 127.0f;
                        if (b.invert) x = 1.0f - x;
                        target = b.low + (b.high - b.low) * x;
                    }
                }
                else if (b.mode == 2)
                {
                    if (m.isNoteOn()) target = p->get() > 0.5f ? 0.0f : 1.0f;
                }
                else
                {
                    const bool on = m.isNoteOn();
                    target = (on != b.invert) ? b.high : b.low;
                }

                p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, target));
                feedbackLast[(size_t) b.slot] = p->get();   // no echo back to the controller that moved it
                used = isCC;   // notes still play the patch
            }
        }

        if (! used)
            kept.addEvent (m, meta.samplePosition);
    }

    if (kept.getNumEvents() != midi.getNumEvents())
        midi.swapWith (kept);

    if (changed)
        midiLearned = true;
}

void UltrapatcherProcessor::writeMidiMap (juce::XmlElement& xml) const
{
    const juce::SpinLock::ScopedLockType l (midiLock);

    if (midiBindings.empty())
        return;

    auto* map = xml.createNewChildElement ("MIDIMAP");

    for (const auto& b : midiBindings)
    {
        auto* e = map->createNewChildElement ("B");
        e->setAttribute ("slot", slotToStored (b.slot));
        e->setAttribute ("kind", b.kind);
        e->setAttribute ("channel", b.channel);
        e->setAttribute ("number", b.number);
        e->setAttribute ("low", (double) b.low);
        e->setAttribute ("high", (double) b.high);
        e->setAttribute ("mode", b.mode);
        e->setAttribute ("invert", b.invert);
    }
}

void UltrapatcherProcessor::readMidiMap (const juce::XmlElement& xml, std::vector<MidiBinding>& out)
{
    if (auto* map = xml.getChildByName ("MIDIMAP"))
        for (auto* e : map->getChildWithTagNameIterator ("B"))
        {
            MidiBinding b;
            b.slot = slotFromStored (e->getIntAttribute ("slot", -1));
            b.kind = juce::jlimit (0, 1, e->getIntAttribute ("kind"));
            b.channel = juce::jlimit (0, 16, e->getIntAttribute ("channel"));
            b.number = juce::jlimit (0, 127, e->getIntAttribute ("number"));
            b.low = (float) e->getDoubleAttribute ("low", 0.0);
            b.high = (float) e->getDoubleAttribute ("high", 1.0);
            b.mode = juce::jlimit (0, 3, e->getIntAttribute ("mode"));
            b.invert = e->getBoolAttribute ("invert");

            if (isMacroSlot (b.slot))
                out.push_back (b);
        }
}

// Audio thread: tell controllers (motorised faders, LED rings) where a mapped macro now is.
void UltrapatcherProcessor::sendMidiFeedback (juce::MidiBuffer& midi)
{
    if (! settings.midiFeedback)
        return;

    const juce::SpinLock::ScopedTryLockType lock (midiLock);

    if (! lock.isLocked())
        return;

    for (const auto& b : midiBindings)
    {
        if (b.kind != 0 || b.mode == 1 || ! isMacroSlot (b.slot))
            continue;

        const float v = pool[(size_t) b.slot]->get();
        auto& last = feedbackLast[(size_t) b.slot];

        if (std::abs (v - last) < 0.004f)
            continue;

        last = v;
        float x = b.mode == 2 ? (v > 0.5f ? 1.0f : 0.0f) : (v - b.low) / juce::jmax (0.0001f, b.high - b.low);
        x = juce::jlimit (0.0f, 1.0f, b.invert ? 1.0f - x : x);
        midi.addEvent (juce::MidiMessage::controllerEvent (b.channel > 0 ? b.channel : 1, b.number, juce::roundToInt (x * 127.0f)), 0);
    }
}

void UltrapatcherProcessor::setMidiFeedback (bool on)
{
    if (settings.midiFeedback == on)
        return;

    settings.midiFeedback = on;
    feedbackLast.fill (-1.0f);
    saveSettings();
    sendChangeMessage();
}

// OSC: /macro/N takes 0 to 1 (N counts from 1); /macro/N/toggle flips it.
void UltrapatcherProcessor::oscMessageReceived (const juce::OSCMessage& message)
{
    const auto address = message.getAddressPattern().toString();
    lastOscText = address;
    auto parts = juce::StringArray::fromTokens (address, "/", "");
    parts.removeEmptyStrings();

    if (parts.size() < 2 || parts[0] != "macro" || ! parts[1].containsOnly ("0123456789"))
        return;

    const int slot = parts[1].getIntValue() - 1;

    if (! isMacroSlot (slot) || pool[(size_t) slot] == nullptr)
        return;

    auto* p = pool[(size_t) slot];

    if (parts.size() > 2 && parts[2] == "toggle")
    {
        p->setValueNotifyingHost (p->get() > 0.5f ? 0.0f : 1.0f);
        return;
    }

    if (message.isEmpty())
        return;

    const auto& a = message[0];
    float v = a.isFloat32() ? a.getFloat32() : a.isInt32() ? (float) a.getInt32() : 0.0f;
    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, v));
}

bool UltrapatcherProcessor::setOscPort (int port)
{
    oscReceiver.removeListener (this);
    oscReceiver.disconnect();
    settings.oscPort = juce::jlimit (0, 65535, port);
    saveSettings();
    bool ok = true;

    if (settings.oscPort > 0)
    {
        ok = oscReceiver.connect (settings.oscPort);

        if (ok)
            oscReceiver.addListener (this);
    }

    sendChangeMessage();
    return ok;
}

void UltrapatcherProcessor::startOscFromSettings()
{
    if (settings.oscPort > 0)
        setOscPort (settings.oscPort);
}
