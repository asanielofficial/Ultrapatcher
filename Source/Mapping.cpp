#include "PluginProcessor.h"
#include "PoolParameter.h"
#include "SourceColours.h"

//==============================================================================
// Sources and mappings.
//
// A source is a knob (a pool parameter the DAW can automate) or a modulator.
// Each source can drive any number of plugin parameters, each with its own
// range; a reversed range (min > max) inverts the control. A knob with a
// single full-range target is two-way, so turning the knob in the plugin's
// own window moves the knob back. Everything else is one-way, like a macro or
// a modulator: the source drives the plugins.
//
//  - Audio thread (applyPoolToHosted): a changed source value is pushed to its
//    targets at block rate. It never blocks: if the message thread holds the
//    lock, that block skips the update and the next block catches up.
//  - Message thread (timerCallback, 30 Hz): hosted changes flow back for
//    two-way knobs.
namespace
{
    constexpr float kEpsilon = 1.0e-6f;
}

juce::RangedAudioParameter* UltrapatcherProcessor::getPoolParameter (int slot) const
{
    return juce::isPositiveAndBelow (slot, kPoolSize) ? pool[(size_t) slot] : nullptr;
}

juce::RangedAudioParameter* UltrapatcherProcessor::getPanelParameter (int slot) const
{
    if (! isModParamSlot (slot))
        return getPoolParameter (slot);

    const int m = (slot - kModParamBase) / kModParamsEach, p = (slot - kModParamBase) % kModParamsEach;

    if (auto* mod = getModulator (m))
        if (juce::isPositiveAndBelow (p, mod->getParameters().size()))
            return dynamic_cast<juce::RangedAudioParameter*> (mod->getParameters()[p]);

    return nullptr;
}

juce::String UltrapatcherProcessor::getPanelParameterName (int slot) const
{
    if (! isModParamSlot (slot))
        return getSourceName (slot);

    if (auto* p = getPanelParameter (slot))
        return "Mod " + juce::String ((slot - kModParamBase) / kModParamsEach + 1) + " " + p->getName (40);

    return {};
}

ModulatorProcessor* UltrapatcherProcessor::getModulator (int index) const
{
    return juce::isPositiveAndBelow (index, kMods) ? mods[(size_t) index].get() : nullptr;
}

std::vector<MapTarget> UltrapatcherProcessor::getSlotTargets (int slot) const
{
    return juce::isPositiveAndBelow (slot, kTotalSlots) ? knobs[(size_t) slot].targets : std::vector<MapTarget>();
}

juce::String UltrapatcherProcessor::getSlotDisplayName (int slot) const
{
    if (! juce::isPositiveAndBelow (slot, kPoolSize))
        return {};

    const auto& k = knobs[(size_t) slot];

    if (k.customName.isNotEmpty())
        return k.customName;

    if (k.targets.empty())
        return {};

    return k.targets.front().paramName + (k.targets.size() > 1 ? " +" + juce::String (k.targets.size() - 1) : juce::String());
}

juce::String UltrapatcherProcessor::getSourceName (int slot) const
{
    if (slot < kPoolSize)
    {
        const auto name = getSlotDisplayName (slot);
        return name.isNotEmpty() ? name : "Macro " + juce::String (slot + 1);
    }

    const int m = slot - kPoolSize;

    if (! juce::isPositiveAndBelow (m, kMods))
        return {};

    if (mods[(size_t) m]->customName.isNotEmpty())
        return mods[(size_t) m]->customName;

    static const char* typeNames[] = { "off", "LFO", "random", "envelope", "follower" };
    return "Mod " + juce::String (m + 1) + " " + typeNames[mods[(size_t) m]->type->getIndex()];
}

void UltrapatcherProcessor::refreshSlotName (int slot)
{
    if (! juce::isPositiveAndBelow (slot, kPoolSize))
        return;

    const auto& k = knobs[(size_t) slot];

    pool[(size_t) slot]->setMappedName (k.customName.isNotEmpty() ? k.customName
                                        : k.targets.empty()       ? juce::String()
                                                                  : k.targets.front().paramName);
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void UltrapatcherProcessor::setSlotCustomName (int slot, const juce::String& name)
{
    if (! juce::isPositiveAndBelow (slot, kPoolSize))
        return;

    markDirty();
    knobs[(size_t) slot].customName = name.trim();
    refreshSlotName (slot);
    sendChangeMessage();
}

int UltrapatcherProcessor::getSlotSteps (int slot) const
{
    return juce::isPositiveAndBelow (slot, kPoolSize) ? knobs[(size_t) slot].steps : 0;
}

juce::String UltrapatcherProcessor::getSlotStepNames (int slot) const
{
    return juce::isPositiveAndBelow (slot, kPoolSize) ? knobs[(size_t) slot].stepNames : juce::String();
}

void UltrapatcherProcessor::setSlotSteps (int slot, int steps, const juce::String& names)
{
    if (! juce::isPositiveAndBelow (slot, kPoolSize))
        return;

    markDirty();
    knobs[(size_t) slot].steps = steps < 2 ? 0 : juce::jmin (steps, 128);
    knobs[(size_t) slot].stepNames = steps < 2 ? juce::String() : names;
    rebuildSlot (slot);

    if (knobs[(size_t) slot].steps > 1)
    {
        const juce::SpinLock::ScopedLockType sl (mappingLock);
        slots[(size_t) slot].lastPoolApplied = -1.0f;   // push the snapped value now
    }

    sendChangeMessage();
}

IconSpec UltrapatcherProcessor::getSlotIcon (int slot) const
{
    return juce::isPositiveAndBelow (slot, kPoolSize) ? knobs[(size_t) slot].icon : IconSpec();
}

void UltrapatcherProcessor::setSlotIcon (int slot, const IconSpec& icon)
{
    if (! juce::isPositiveAndBelow (slot, kPoolSize))
        return;

    markDirty();
    knobs[(size_t) slot].icon = icon;
    sendChangeMessage();
}

MacroLook UltrapatcherProcessor::getSlotLook (int slot) const
{
    return juce::isPositiveAndBelow (slot, kPoolSize) ? knobs[(size_t) slot].look : MacroLook();
}

void UltrapatcherProcessor::setSlotLook (int slot, const MacroLook& look)
{
    if (! juce::isPositiveAndBelow (slot, kPoolSize) || knobs[(size_t) slot].look == look)
        return;

    markDirty();
    knobs[(size_t) slot].look = look;
    sendChangeMessage();
}

// Resolves a slot's targets to live parameter pointers for the audio thread.
// Pointers stay valid because a node's targets are dropped before the node is
// removed (see dropTargetsForNode).
void UltrapatcherProcessor::rebuildSlot (int slot)
{
    const auto& k = knobs[(size_t) slot];
    std::vector<LiveTarget> live;

    for (const auto& t : k.targets)
    {
        if (auto* proc = getNodeProcessor (t.uid))
        {
            const auto& params = proc->getParameters();

            if (juce::isPositiveAndBelow (t.paramIndex, params.size()))
                live.push_back ({ params[t.paramIndex], t.rangeMin, t.rangeMax, t.curve });
        }
    }

    const bool twoWay = slot < kPoolSize && k.targets.size() == 1 && live.size() == 1
                     && juce::approximatelyEqual (k.targets.front().rangeMin, 0.0f)
                     && juce::approximatelyEqual (k.targets.front().rangeMax, 1.0f);

    {
        const juce::SpinLock::ScopedLockType sl (mappingLock);
        std::swap (slots[(size_t) slot].targets, live);
        slots[(size_t) slot].twoWay = twoWay && k.steps < 2;   // a stepped knob keeps its own positions
        slots[(size_t) slot].steps = k.steps;
    }
    // the old vector is freed here, outside the lock
}

bool UltrapatcherProcessor::addTarget (int slot, NodeUid uid, int paramIndex)
{
    if (! juce::isPositiveAndBelow (slot, kTotalSlots))
        return false;

    auto* proc = getNodeProcessor (uid);

    if (proc == nullptr)
        return false;

    const auto& params = proc->getParameters();

    if (! juce::isPositiveAndBelow (paramIndex, params.size()))
        return false;

    auto& k = knobs[(size_t) slot];

    for (const auto& t : k.targets)
        if (t.uid == uid && t.paramIndex == paramIndex)
            return false;

    auto* param = params[paramIndex];
    const bool isKnob = slot < kPoolSize;
    const bool first = k.targets.empty();

    // The first target sets a knob to the parameter's current value, so mapping
    // never makes a parameter jump. Later targets are left alone until the knob
    // next moves.
    if (isKnob && first)
        pool[(size_t) slot]->setValueNotifyingHost (param->getValue());

    MapTarget t;
    t.uid = uid;
    t.paramIndex = paramIndex;
    t.nodeName = getNodeName (uid);
    t.paramName = param->getName (64);

    // A modulator swings the parameter around where it is now, not across its
    // whole range.
    if (! isKnob)
    {
        const float v = param->getValue();
        t.rangeMin = juce::jlimit (0.0f, 1.0f, v - 0.25f);
        t.rangeMax = juce::jlimit (0.0f, 1.0f, v + 0.25f);
    }

    markDirty();
    k.targets.push_back (t);
    rebuildSlot (slot);

    {
        const juce::SpinLock::ScopedLockType sl (mappingLock);
        auto& s = slots[(size_t) slot];

        // A knob stays where it is; a modulator takes over straight away.
        s.lastPoolApplied = isKnob ? pool[(size_t) slot]->get() : -1.0f;

        if (isKnob && first)
            s.lastHostedSeen = param->getValue();
    }

    refreshSlotName (slot);
    sendChangeMessage();
    return true;
}

void UltrapatcherProcessor::removeTarget (int slot, int targetIndex)
{
    if (! juce::isPositiveAndBelow (slot, kTotalSlots))
        return;

    auto& k = knobs[(size_t) slot];

    if (! juce::isPositiveAndBelow (targetIndex, (int) k.targets.size()))
        return;

    markDirty();
    k.targets.erase (k.targets.begin() + targetIndex);
    rebuildSlot (slot);
    refreshSlotName (slot);
    sendChangeMessage();
}

void UltrapatcherProcessor::setTargetCurve (int slot, int targetIndex, float curve)
{
    if (! juce::isPositiveAndBelow (slot, kTotalSlots))
        return;

    auto& k = knobs[(size_t) slot];

    if (! juce::isPositiveAndBelow (targetIndex, (int) k.targets.size()))
        return;

    markDirty();
    k.targets[(size_t) targetIndex].curve = juce::jlimit (-1.0f, 1.0f, curve);
    rebuildSlot (slot);

    {
        const juce::SpinLock::ScopedLockType sl (mappingLock);
        slots[(size_t) slot].lastPoolApplied = -1.0f;
    }

    sendChangeMessage();
}

juce::Colour UltrapatcherProcessor::getSourceColour (int slot) const
{
    const int m = slot - kPoolSize;

    if (juce::isPositiveAndBelow (m, kMods) && mods[(size_t) m]->customColour != 0)
        return juce::Colour (mods[(size_t) m]->customColour);

    return sourceColour (slot);
}

void UltrapatcherProcessor::setModulatorName (int index, const juce::String& name)
{
    if (auto* m = getModulator (index))
    {
        markDirty();
        m->customName = name.trim();
        sendChangeMessage();
    }
}

void UltrapatcherProcessor::setModulatorColour (int index, juce::uint32 argb)
{
    if (auto* m = getModulator (index))
    {
        markDirty();
        m->customColour = argb;
        sendChangeMessage();
    }
}

// Copies a modulator (settings, curve and everything it drives) into the first one that is off and drives nothing.
int UltrapatcherProcessor::duplicateModulator (int index)
{
    auto* src = getModulator (index);

    if (src == nullptr)
        return -1;

    int to = -1;

    for (int i = 0; i < kMods && to < 0; ++i)
        if (i != index && mods[(size_t) i]->type->getIndex() == ModulatorProcessor::off
            && knobs[(size_t) modSlot (i)].targets.empty())
            to = i;

    if (to < 0)
        return -1;

    markDirty();
    juce::MemoryBlock state;
    src->getStateInformation (state);
    mods[(size_t) to]->setStateInformation (state.getData(), (int) state.getSize());

    if (src->customName.isNotEmpty())
        mods[(size_t) to]->customName = src->customName + " copy";

    auto& dst = knobs[(size_t) modSlot (to)];
    const auto& from = knobs[(size_t) modSlot (index)];
    dst.targets = from.targets;
    dst.orphans = from.orphans;
    dst.steps = from.steps;
    rebuildSlot (modSlot (to));
    refreshSlotName (modSlot (to));
    sendChangeMessage();
    return to;
}

void UltrapatcherProcessor::swapModulators (int a, int b)
{
    auto* ma = getModulator (a);
    auto* mb = getModulator (b);

    if (ma == nullptr || mb == nullptr || a == b)
        return;

    markDirty();
    juce::MemoryBlock sa, sb;
    ma->getStateInformation (sa);
    mb->getStateInformation (sb);
    ma->setStateInformation (sb.getData(), (int) sb.getSize());
    mb->setStateInformation (sa.getData(), (int) sa.getSize());

    std::swap (knobs[(size_t) modSlot (a)].targets, knobs[(size_t) modSlot (b)].targets);
    std::swap (knobs[(size_t) modSlot (a)].orphans, knobs[(size_t) modSlot (b)].orphans);
    rebuildSlot (modSlot (a));
    rebuildSlot (modSlot (b));

    // panel controls that show or bind to either one follow it
    auto panel = getPanel();

    for (auto w : panel.widgets)
    {
        auto changed = w;

        auto swapIndex = [a, b] (int m) { return m == a ? b : m == b ? a : m; };

        if (w.type == WidgetType::modulator)
            changed.slot = swapIndex (w.slot);
        else if (isModParamSlot (w.slot))
        {
            const int m = (w.slot - kModParamBase) / kModParamsEach, p = (w.slot - kModParamBase) % kModParamsEach;
            changed.slot = modParamSlot (swapIndex (m), p);
        }
        else if (w.slot >= modSlot (0) && w.slot < modSlot (kMods))
            changed.slot = modSlot (swapIndex (w.slot - kPoolSize));

        if (changed.slot != w.slot)
            updateWidget (changed);
    }

    sendChangeMessage();
}

void UltrapatcherProcessor::setTargetRange (int slot, int targetIndex, float rangeMin, float rangeMax)
{
    if (! juce::isPositiveAndBelow (slot, kTotalSlots))
        return;

    auto& k = knobs[(size_t) slot];

    if (! juce::isPositiveAndBelow (targetIndex, (int) k.targets.size()))
        return;

    markDirty();
    k.targets[(size_t) targetIndex].rangeMin = juce::jlimit (0.0f, 1.0f, rangeMin);
    k.targets[(size_t) targetIndex].rangeMax = juce::jlimit (0.0f, 1.0f, rangeMax);
    rebuildSlot (slot);

    {
        // let the new range take effect even if the source is not moving
        const juce::SpinLock::ScopedLockType sl (mappingLock);
        slots[(size_t) slot].lastPoolApplied = -1.0f;
    }

    sendChangeMessage();
}

void UltrapatcherProcessor::clearSlot (int slot)
{
    if (! juce::isPositiveAndBelow (slot, kTotalSlots))
        return;

    markDirty();
    knobs[(size_t) slot].customName.clear();
    knobs[(size_t) slot].targets.clear();
    knobs[(size_t) slot].orphans.clear();
    rebuildSlot (slot);
    refreshSlotName (slot);
    sendChangeMessage();
}

void UltrapatcherProcessor::dropTargetsForNode (NodeUid uid)
{
    for (int slot = 0; slot < kTotalSlots; ++slot)
    {
        auto& orphans = knobs[(size_t) slot].orphans;
        orphans.erase (std::remove_if (orphans.begin(), orphans.end(), [uid] (const MapTarget& t) { return t.uid == uid; }), orphans.end());

        auto& targets = knobs[(size_t) slot].targets;
        const auto before = targets.size();

        targets.erase (std::remove_if (targets.begin(), targets.end(),
                                       [uid] (const MapTarget& t) { return t.uid == uid; }),
                       targets.end());

        if (targets.size() != before)
        {
            rebuildSlot (slot);
            refreshSlotName (slot);
        }
    }
}

std::vector<UltrapatcherProcessor::ParamMapping> UltrapatcherProcessor::getMappingsForParam (NodeUid uid, int paramIndex) const
{
    std::vector<ParamMapping> found;

    for (int slot = 0; slot < kTotalSlots; ++slot)
    {
        const auto& targets = knobs[(size_t) slot].targets;

        for (int i = 0; i < (int) targets.size(); ++i)
            if (targets[(size_t) i].uid == uid && targets[(size_t) i].paramIndex == paramIndex)
                found.push_back ({ slot, i, targets[(size_t) i].rangeMin, targets[(size_t) i].rangeMax, targets[(size_t) i].curve });
    }

    return found;
}

void UltrapatcherProcessor::clearMappingsForParam (NodeUid uid, int paramIndex)
{
    auto found = getMappingsForParam (uid, paramIndex);

    // later targets first, so earlier indices stay valid
    std::sort (found.begin(), found.end(), [] (const ParamMapping& a, const ParamMapping& b)
               { return a.slot != b.slot ? a.slot < b.slot : a.targetIndex > b.targetIndex; });

    for (const auto& m : found)
        removeTarget (m.slot, m.targetIndex);
}

//==============================================================================
// Modulators run once per block, before the sources are applied.
void UltrapatcherProcessor::advanceModulators (const juce::AudioBuffer<float>& buffer)
{
    bool anyOn = false;

    for (auto& m : mods)
        anyOn = anyOn || m->type->getIndex() != ModulatorProcessor::off;

    if (! anyOn)
    {
        // the last modulator may just have been switched off: leave its output at zero
        for (auto& m : mods)
            m->output.store (0.0f);

        return;
    }

    double bpm = 120.0, ppq = -1.0;

    if (auto* head = getPlayHead())
    {
        if (auto position = head->getPosition())
        {
            if (auto b = position->getBpm())
                bpm = *b;

            if (position->getIsPlaying())
                if (auto q = position->getPpqPosition())
                    ppq = *q;
        }
    }

    float level = 0.0f;

    for (int ch = 0; ch < juce::jmin (2, buffer.getNumChannels()); ++ch)
        level = juce::jmax (level, buffer.getMagnitude (ch, 0, buffer.getNumSamples()));

    for (auto& m : mods)
    {
        if (m->type->getIndex() == ModulatorProcessor::follower)
            m->followValue.store (pool[(size_t) juce::jlimit (0, kPoolSize - 1, m->follow->get() - 1)]->get());

        m->advance (buffer.getNumSamples(), currentSampleRate, bpm, ppq, level);
    }
}

void UltrapatcherProcessor::resetModulators()
{
    for (auto& m : mods)
        m->resetToDefaults();
}

void UltrapatcherProcessor::applyPoolToHosted()
{
    const juce::SpinLock::ScopedTryLockType lock (mappingLock);

    if (! lock.isLocked())
        return;

    for (size_t i = 0; i < (size_t) kTotalSlots; ++i)
    {
        auto& s = slots[i];

        if (s.targets.empty())
            continue;

        const float value = i < (size_t) kPoolSize ? pool[i]->get()
                                                   : mods[i - (size_t) kPoolSize]->output.load();

        if (std::abs (value - s.lastPoolApplied) <= kEpsilon)
            continue;

        s.lastPoolApplied = value;
        const float last = (float) (s.steps - 1);
        const float snapped = s.steps > 1 ? std::round (value * last) / last : value;

        for (auto& t : s.targets)
        {
            float x = snapped;

            if (t.curve > 0.001f)       x = std::pow (x, 1.0f + t.curve * 3.0f);
            else if (t.curve < -0.001f) x = std::pow (x, 1.0f / (1.0f + -t.curve * 3.0f));

            t.param->setValue (juce::jlimit (0.0f, 1.0f, t.rangeMin + x * (t.rangeMax - t.rangeMin)));
        }

        if (s.twoWay)
            s.lastHostedSeen = s.targets.front().param->getValue(); // read back: stepped params may snap
    }
}

void UltrapatcherProcessor::timerCallback()
{
    updateSoloSuppression();
    pollModulators();

    if (historyPending && juce::Time::getMillisecondCounter() - historyTouched.load() > 450)
        settleHistory();

    std::vector<std::pair<int, float>> updates;

    {
        const juce::SpinLock::ScopedLockType sl (mappingLock);

        for (size_t i = 0; i < (size_t) kPoolSize; ++i)
        {
            auto& s = slots[i];

            if (! s.twoWay || s.targets.empty())
                continue;

            const float hosted = s.targets.front().param->getValue();

            if (std::abs (hosted - s.lastHostedSeen) <= kEpsilon)
                continue;

            s.lastHostedSeen = hosted;

            if (std::abs (hosted - pool[i]->get()) > kEpsilon)
            {
                s.lastPoolApplied = hosted; // the knob is about to take this value
                updates.emplace_back ((int) i, hosted);
            }
        }
    }

    // Call into the host outside the lock.
    for (const auto& u : updates)
    {
        auto* p = pool[(size_t) u.first];
        p->beginChangeGesture();
        p->setValueNotifyingHost (u.second);
        p->endChangeGesture();
    }
}
