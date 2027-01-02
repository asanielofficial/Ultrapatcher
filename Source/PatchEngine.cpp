#include "PluginProcessor.h"
#include "Modules.h"
#include "MissingPlugin.h"
#include "PoolParameter.h"

using UpdateKind = juce::AudioProcessorGraph::UpdateKind;

//==============================================================================
// Lookup and port capabilities.
UltrapatcherProcessor::NodeRecord* UltrapatcherProcessor::findNode (NodeUid uid)
{
    for (auto& n : nodes)
        if (n.uid == uid)
            return &n;

    return nullptr;
}

const UltrapatcherProcessor::NodeRecord* UltrapatcherProcessor::findNode (NodeUid uid) const
{
    for (auto& n : nodes)
        if (n.uid == uid)
            return &n;

    return nullptr;
}

int UltrapatcherProcessor::audioInputsOf (NodeUid uid) const
{
    if (uid == kInputUid)  return 0;
    if (uid == kOutputUid) return 2 * outPairs;

    if (auto* n = findNode (uid))
        return n->graphNode->getProcessor()->getTotalNumInputChannels();

    return 0;
}

int UltrapatcherProcessor::audioOutputsOf (NodeUid uid) const
{
    if (uid == kInputUid)  return 2 * inPairs;
    if (uid == kOutputUid) return 0;

    if (auto* n = findNode (uid))
        return n->graphNode->getProcessor()->getTotalNumOutputChannels();

    return 0;
}

bool UltrapatcherProcessor::midiInOf (NodeUid uid) const
{
    if (uid == kInputUid)  return false;
    if (uid == kOutputUid) return true;

    auto* n = findNode (uid);
    return n != nullptr && n->graphNode->getProcessor()->acceptsMidi();
}

bool UltrapatcherProcessor::midiOutOf (NodeUid uid) const
{
    if (uid == kInputUid)  return true;
    if (uid == kOutputUid) return false;

    auto* n = findNode (uid);
    return n != nullptr && n->graphNode->getProcessor()->producesMidi();
}

juce::AudioProcessor* UltrapatcherProcessor::getNodeProcessor (NodeUid uid) const
{
    if (uid >= kModUidBase && uid < kModUidBase + (NodeUid) modCount.load())
        return mods[(size_t) (uid - kModUidBase)].get();

    auto* n = findNode (uid);
    return n != nullptr ? n->graphNode->getProcessor() : nullptr;
}

juce::String UltrapatcherProcessor::getNodeName (NodeUid uid) const
{
    if (uid == kInputUid)  return "Input";
    if (uid == kOutputUid) return "Output";

    if (uid >= kModUidBase && uid < kModUidBase + (NodeUid) modCount.load())
        return "Modulator " + juce::String ((int) (uid - kModUidBase) + 1);

    auto* n = findNode (uid);
    return n != nullptr ? n->name : juce::String();
}

juce::Array<PatchNodeInfo> UltrapatcherProcessor::getPatchNodes() const
{
    juce::Array<PatchNodeInfo> list;

    PatchNodeInfo in;
    in.uid = kInputUid; in.name = "Input"; in.isIO = true; in.pos = inputPos;
    in.audioOuts = 2 * inPairs; in.outputPorts = inPairs; in.producesMidi = true;
    list.add (in);

    PatchNodeInfo out;
    out.uid = kOutputUid; out.name = "Output"; out.isIO = true; out.pos = outputPos;
    out.audioIns = 2 * outPairs; out.inputPorts = outPairs; out.acceptsMidi = true;
    list.add (out);

    for (const auto& n : nodes)
    {
        PatchNodeInfo info;
        info.uid = n.uid;
        info.name = n.name;
        info.subtitle = n.desc.manufacturerName;
        info.missing = n.missing;
        info.isContainer = n.isContainer;
        info.latency = n.graphNode->getProcessor()->getLatencySamples();

        if (auto* mp = dynamic_cast<ModuleProcessor*> (n.graphNode->getProcessor()))
            info.cpu = mp->getCpuMeter().load();
        else if (auto* up = dynamic_cast<UltrapatcherProcessor*> (n.graphNode->getProcessor()))
            info.cpu = up->getCpuMeter().load();

        if (n.isMaster)
            info.subtitle = "Rack master";
        else if (n.isStrip)
            info.subtitle = "Chain mixer";
        else if (n.missing)
            info.subtitle = "Not installed";
        else if (n.builtIn.startsWith ("mod."))
            info.subtitle = ModuleProcessor::info ((ModuleProcessor::Type) ModuleProcessor::typeFromKind (n.builtIn)).family;
        else if (n.builtIn.isNotEmpty())
            info.subtitle = "Built in";
        else if (n.isContainer)
            info.subtitle = "Nested " + juce::String (dynamic_cast<UltrapatcherProcessor*> (n.graphNode->getProcessor()) != nullptr
                                                          && dynamic_cast<UltrapatcherProcessor*> (n.graphNode->getProcessor())->getMode() == RackMode::rack
                                                          ? "rack" : "patch");
        info.bypassed = n.bypassed;
        info.pos = n.pos;

        auto* p = n.graphNode->getProcessor();
        info.audioIns = p->getTotalNumInputChannels();
        info.audioOuts = p->getTotalNumOutputChannels();
        info.acceptsMidi = p->acceptsMidi();
        info.producesMidi = p->producesMidi();

        if (auto* mixer = dynamic_cast<MixerProcessor*> (p))
        {
            info.inputPorts = mixer->getNumChannels();
            info.growingInputs = true;
        }
        else if (n.builtIn.isEmpty() && ! n.isMaster && ! n.isStrip)
        {
            info.inputPorts  = juce::jmax (1, (info.audioIns  + 1) / 2);
            info.outputPorts = juce::jmax (1, (info.audioOuts + 1) / 2);
        }

        list.add (info);
    }

    return list;
}

//==============================================================================
// Graph wiring.
juce::AudioProcessorGraph::NodeID UltrapatcherProcessor::graphIdFor (NodeUid uid, bool midi) const
{
    if (uid == kInputUid)  return midi ? midiInNode->nodeID  : audioInNode->nodeID;
    if (uid == kOutputUid) return midi ? midiOutNode->nodeID : audioOutNode->nodeID;

    return findNode (uid)->graphNode->nodeID;
}

// An audio cord is a stereo pair. Mono outputs feed both inputs, and stereo
// outputs sum into a mono input.
std::vector<UltrapatcherProcessor::Conn> UltrapatcherProcessor::connectionsFor (const Cord& c) const
{
    std::vector<Conn> out;
    const auto s = graphIdFor (c.src, c.midi);
    const auto d = graphIdFor (c.dst, c.midi);

    if (c.midi)
    {
        out.push_back ({ { s, juce::AudioProcessorGraph::midiChannelIndex },
                         { d, juce::AudioProcessorGraph::midiChannelIndex } });
        return out;
    }

    const int srcFirst = 2 * c.srcPort;
    const int ns = juce::jmin (2, audioOutputsOf (c.src) - srcFirst);
    const int first = 2 * c.port;
    const int nd = juce::jmin (2, audioInputsOf (c.dst) - first);

    if (ns <= 0 || nd <= 0)
        return out;

    if (ns == 1)
        for (int ch = 0; ch < nd; ++ch) out.push_back ({ { s, srcFirst }, { d, first + ch } });
    else if (nd == 1)
        for (int ch = 0; ch < ns; ++ch) out.push_back ({ { s, srcFirst + ch }, { d, first } });
    else
        for (int ch = 0; ch < juce::jmin (ns, nd); ++ch) out.push_back ({ { s, srcFirst + ch }, { d, first + ch } });

    return out;
}

bool UltrapatcherProcessor::closesLoop (const Cord& c) const
{
    std::vector<NodeUid> pending { c.dst }, seen;

    while (! pending.empty())
    {
        const auto current = pending.back();
        pending.pop_back();

        if (current == c.src)
            return true;

        if (std::find (seen.begin(), seen.end(), current) != seen.end())
            continue;

        seen.push_back (current);

        for (const auto& existing : cords)
            if (existing.src == current && ! isFeedbackCord (existing))
                pending.push_back (existing.dst);
    }

    return false;
}

bool UltrapatcherProcessor::isFeedbackCord (const Cord& c) const
{
    for (const auto& f : feedbackLinks)
        if (f.cord == c)
            return true;

    return false;
}

bool UltrapatcherProcessor::cordWouldLoop (const Cord& c) const
{
    juce::String why;
    return cordIsValid (c, why, true) && closesLoop (c) && ! c.midi;
}

bool UltrapatcherProcessor::cordIsValid (const Cord& c, juce::String& why, bool allowFeedback) const
{
    if (c.src == c.dst)
    {
        why = "A node cannot connect to itself";
        return false;
    }

    if (c.src == kOutputUid || c.dst == kInputUid)
    {
        why = "Cords run from an output port to an input port";
        return false;
    }

    if ((c.src != kInputUid && findNode (c.src) == nullptr) || (c.dst != kOutputUid && findNode (c.dst) == nullptr))
    {
        why = "That node no longer exists";
        return false;
    }

    if (std::find (cords.begin(), cords.end(), c) != cords.end())
    {
        why = "Those ports are already connected";
        return false;
    }

    // Loops are only made by ordinary cords; a feedback cord already goes around through its hidden delay.
    if (closesLoop (c) && (! allowFeedback || c.midi))
    {
        why = c.midi ? "MIDI cords cannot form a feedback loop" : "That connection would create a feedback loop";
        return false;
    }

    if (c.midi)
    {
        if (! midiOutOf (c.src) || ! midiInOf (c.dst))
        {
            why = "MIDI cords need a MIDI output and a MIDI input";
            return false;
        }
    }
    else if (audioOutputsOf (c.src) <= 0 || audioInputsOf (c.dst) <= 0 || c.port < 0 || 2 * c.port >= audioInputsOf (c.dst)
             || c.srcPort < 0 || 2 * c.srcPort >= audioOutputsOf (c.src))
    {
        why = "Audio cords need an audio output and an audio input";
        return false;
    }

    return true;
}

bool UltrapatcherProcessor::addCordInternal (const Cord& c, bool allowFeedback)
{
    juce::String why;

    if (! cordIsValid (c, why, allowFeedback))
    {
        lastError = why;
        return false;
    }

    if (closesLoop (c))   // allowed above only for audio when feedback was asked for
    {
        auto channel = std::make_shared<FeedbackChannel>();
        auto sink = graph.addNode (std::make_unique<FeedbackSinkProcessor> (channel), std::nullopt, UpdateKind::none);
        auto source = graph.addNode (std::make_unique<FeedbackSourceProcessor> (channel), std::nullopt, UpdateKind::none);
        bool ok = sink != nullptr && source != nullptr;
        int k = 0;

        if (ok)
            for (const auto& conn : connectionsFor (c))
            {
                ok = graph.addConnection ({ conn.source, { sink->nodeID, k } }, UpdateKind::none)
                  && graph.addConnection ({ { source->nodeID, k }, conn.destination }, UpdateKind::none) && ok;
                ++k;
            }

        if (! ok || k == 0)
        {
            if (sink != nullptr) graph.removeNode (sink->nodeID, UpdateKind::none);
            if (source != nullptr) graph.removeNode (source->nodeID, UpdateKind::none);
            lastError = "That connection would create a feedback loop";
            return false;
        }

        feedbackLinks.push_back ({ c, sink->nodeID, source->nodeID });
        cords.push_back (c);
        return true;
    }

    std::vector<Conn> added;

    for (const auto& conn : connectionsFor (c))
    {
        if (graph.addConnection (conn, UpdateKind::none))
        {
            added.push_back (conn);
        }
        else
        {
            for (const auto& a : added)
                graph.removeConnection (a, UpdateKind::none);

            lastError = "That connection would create a feedback loop";
            return false;
        }
    }

    if (added.empty())
    {
        lastError = "Nothing to connect";
        return false;
    }

    cords.push_back (c);
    return true;
}

void UltrapatcherProcessor::removeCordInternal (const Cord& c)
{
    auto it = std::find (cords.begin(), cords.end(), c);

    if (it == cords.end())
        return;

    if (isFeedbackCord (c))
        removeFeedbackLink (c);
    else
        for (const auto& conn : connectionsFor (c))
            graph.removeConnection (conn, UpdateKind::none);

    cords.erase (it);
}

void UltrapatcherProcessor::removeFeedbackLink (const Cord& c)
{
    for (auto it = feedbackLinks.begin(); it != feedbackLinks.end(); ++it)
        if (it->cord == c)
        {
            graph.removeNode (it->sink, UpdateKind::none);      // their connections go with them
            graph.removeNode (it->source, UpdateKind::none);
            feedbackLinks.erase (it);
            return;
        }
}

void UltrapatcherProcessor::createDefaultCords()
{
    addCordInternal ({ kInputUid, kOutputUid, false });
    addCordInternal ({ kInputUid, kOutputUid, true });
    graph.rebuild();
}

void UltrapatcherProcessor::setError (const juce::String& message)
{
    lastError = message;
    sendChangeMessage();
}

// Rebuilds the render sequence (which also recomputes latency compensation
// between parallel branches) and tells the UI and the host.
void UltrapatcherProcessor::patchChanged (bool userEdit)
{
    if (userEdit)
        markDirty();

    ++patchGeneration;
    graph.rebuild();
    setLatencySamples (graph.getLatencySamples());
    updateHostDisplay (ChangeDetails().withLatencyChanged (true));
    sendChangeMessage();
}

void UltrapatcherProcessor::beginStructureChange (NodeUid uid)
{
    changingUid = uid;
    structureChanging = true;
    sendSynchronousChangeMessage();
}

void UltrapatcherProcessor::endStructureChange()
{
    structureChanging = false;
    changingUid = 0;
}

//==============================================================================
// Public cord editing.
bool UltrapatcherProcessor::addCord (const Cord& c, bool allowFeedback)
{
    lastError.clear();

    if (mode == RackMode::rack)
    {
        setError ("The rack wires itself. Switch to Patcher mode to connect cords by hand.");
        return false;
    }

    if (addCordInternal (c, allowFeedback))
    {
        patchChanged();
        return true;
    }

    sendChangeMessage();
    return false;
}

void UltrapatcherProcessor::removeCord (const Cord& c)
{
    if (mode == RackMode::rack)
        return;

    if (std::find (cords.begin(), cords.end(), c) == cords.end())
        return;

    removeCordInternal (c);
    patchChanged();
}

// The Grid's insert gesture: drop a module on a cord and it is spliced in.
bool UltrapatcherProcessor::insertNodeOnCord (NodeUid uid, const Cord& cord)
{
    lastError.clear();

    if (mode == RackMode::rack)
        return false;

    if (std::find (cords.begin(), cords.end(), cord) == cords.end() || findNode (uid) == nullptr)
        return false;

    const bool capable = cord.midi ? (midiInOf (uid) && midiOutOf (uid))
                                   : (audioInputsOf (uid) > 0 && audioOutputsOf (uid) > 0);

    if (! capable)
    {
        setError (cord.midi ? "That node has no MIDI input and output to splice into a MIDI cord"
                            : "That node has no audio input and output to splice into an audio cord");
        return false;
    }

    removeCordInternal (cord);

    const Cord a { cord.src, uid, cord.midi, 0, cord.srcPort };
    const Cord b { uid, cord.dst, cord.midi, cord.port };

    if (addCordInternal (a) && addCordInternal (b))
    {
        patchChanged();
        return true;
    }

    const auto reason = lastError;
    removeCordInternal (a);
    removeCordInternal (b);
    addCordInternal (cord);
    lastError = reason;
    patchChanged();
    return false;
}

//==============================================================================
// Nodes.
void UltrapatcherProcessor::enableAllBuses (juce::AudioProcessor& p)
{
    for (bool input : { true, false })
        for (int i = 0; i < p.getBusCount (input); ++i)
            if (auto* bus = p.getBus (input, i); bus != nullptr && ! bus->isEnabled())
            {
                if (! bus->enable (true))
                    bus->setCurrentLayoutWithoutEnabling (bus->getDefaultLayout());
            }
}

NodeUid UltrapatcherProcessor::installNode (std::unique_ptr<juce::AudioProcessor> processor,
                                            const juce::PluginDescription& desc,
                                            NodeUid fixedUid, juce::Point<float> pos,
                                            bool bypassed, bool autoWire)
{
    NodeRecord rec;
    rec.uid = fixedUid != 0 ? fixedUid : nextUid;
    nextUid = juce::jmax (nextUid, rec.uid + 1);
    rec.name = desc.name.isNotEmpty() ? desc.name : processor->getName();
    rec.desc = desc;
    rec.bypassed = bypassed;

    const int n = (int) nodes.size();
    rec.pos = pos.x < 0.0f ? juce::Point<float> (200.0f + 180.0f * (float) (n % 2), 24.0f + 110.0f * (float) (n / 2))
                           : pos;

    // Sidechain and extra output buses are off by default in most formats;
    // switch them on so they get ports on the node.
    if (dynamic_cast<BuiltInProcessor*> (processor.get()) == nullptr && dynamic_cast<UltrapatcherProcessor*> (processor.get()) == nullptr)
        enableAllBuses (*processor);

    rec.graphNode = graph.addNode (std::move (processor), std::nullopt, UpdateKind::none);

    if (rec.graphNode == nullptr)
    {
        setError ("Could not add " + rec.name);
        return 0;
    }

    rec.graphNode->setBypassed (bypassed);
    rec.graphNode->getProcessor()->addListener (nodeWatcher.get());

    // known before wiring, which depends on it
    if (auto* own = dynamic_cast<BuiltInProcessor*> (rec.graphNode->getProcessor()))
    {
        rec.builtIn = own->kind();

        if (auto* mixer = dynamic_cast<MixerProcessor*> (own))
            rec.channels = mixer->getNumChannels();
    }

    nodes.push_back (rec);

    if (autoWire && mode == RackMode::patcher)
        autoWireNode (rec.uid);

    patchChanged();
    return rec.uid;
}

// New plugins slot in before the Output where that is unambiguous: if exactly
// one audio cord feeds the Output, the plugin is spliced into it.
void UltrapatcherProcessor::autoWireNode (NodeUid uid)
{
    const bool audioIn = audioInputsOf (uid) > 0, audioOut = audioOutputsOf (uid) > 0;

    std::vector<Cord> feeding;

    for (const auto& c : cords)
        if (! c.midi && c.dst == kOutputUid)
            feeding.push_back (c);

    const auto* rec = findNode (uid);

    // A keyboard plays whatever the incoming MIDI plays, without doubling it.
    if (rec != nullptr && rec->builtIn == "keyboard")
    {
        for (const auto& c : std::vector<Cord> (cords))
            if (c.midi && c.src == kInputUid && c.dst != uid)
                addCordInternal ({ uid, c.dst, true });

        lastError.clear();
        return;
    }

    // A mixer takes over everything that was feeding the Output.
    if (rec != nullptr && rec->builtIn == "mixer" && feeding.size() > 1)
    {
        int port = 0;

        for (const auto& c : feeding)
        {
            if (port >= MixerProcessor::kChannels || c.src == uid)
                break;

            removeCordInternal (c);
            addCordInternal ({ c.src, uid, false, port++ });
        }

        addCordInternal ({ uid, kOutputUid, false });
        lastError.clear();
        return;
    }

    if (audioIn && audioOut && feeding.size() == 1)
        insertNodeOnCord (uid, feeding.front());
    else if (! audioIn && audioOut)
        addCordInternal ({ uid, kOutputUid, false });

    const bool midiIn = midiInOf (uid), midiOut = midiOutOf (uid);
    const Cord thru { kInputUid, kOutputUid, true };

    if (midiIn && midiOut)
    {
        if (std::find (cords.begin(), cords.end(), thru) != cords.end())
        {
            insertNodeOnCord (uid, thru);
        }
        else
        {
            addCordInternal ({ kInputUid, uid, true });
            addCordInternal ({ uid, kOutputUid, true });
        }
    }
    else if (midiIn)  addCordInternal ({ kInputUid, uid, true });
    else if (midiOut) addCordInternal ({ uid, kOutputUid, true });

    lastError.clear();
}

void UltrapatcherProcessor::addPlugin (const juce::PluginDescription& desc, const juce::MemoryBlock& state)
{
    juce::WeakReference<UltrapatcherProcessor> weak (this);

    juce::MessageManager::callAsync ([weak, desc, state]
    {
        if (weak != nullptr)
            weak->doAddPlugin (desc, state);
    });
}

void UltrapatcherProcessor::doAddPlugin (const juce::PluginDescription& desc, const juce::MemoryBlock& state)
{
    lastError.clear();

    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    const int    bs = getBlockSize()  > 0 ? getBlockSize()  : 512;

    juce::WeakReference<UltrapatcherProcessor> weak (this);

    formatManager.createPluginInstanceAsync (desc, sr, bs,
        [weak, desc, state] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& error)
        {
            if (weak == nullptr)
                return;

            if (instance == nullptr)
            {
                weak->setError (error.isNotEmpty() ? error : "Could not load " + desc.name);
                return;
            }

            if (state.getSize() > 0)
                instance->setStateInformation (state.getData(), (int) state.getSize());

            if (weak->mode == RackMode::rack)
                weak->installIntoChain (std::move (instance), desc, weak->activeChainId);
            else
                weak->installNode (std::move (instance), desc, 0, { -1.0f, -1.0f }, false, true);
        });
}

void UltrapatcherProcessor::duplicateNodes (std::vector<NodeUid> originals, std::vector<juce::Point<float>> where,
                                            std::function<void (std::vector<NodeUid>)> done, bool keepMappings)
{
    struct Run
    {
        std::vector<NodeUid> originals, copies;
        std::vector<juce::Point<float>> where;
        std::function<void (std::vector<NodeUid>)> done;
        juce::WeakReference<UltrapatcherProcessor> self;
        std::function<void (size_t)> next;
        bool keepMappings = false;
    };

    auto run = std::make_shared<Run>();
    run->originals = std::move (originals);
    run->where = std::move (where);
    run->done = std::move (done);
    run->self = this;
    run->keepMappings = keepMappings;

    run->next = [run] (size_t index)
    {
        if (run->self == nullptr)
            return;

        if (index >= run->originals.size())
        {
            auto finished = run->done;
            auto copies = run->copies;
            run->next = nullptr;   // breaks the cycle

            if (finished)
                finished (copies);

            return;
        }

        const auto pos = index < run->where.size() ? run->where[index] : juce::Point<float> (-1.0f, -1.0f);

        run->self->duplicateOne (run->originals[index], pos, run->keepMappings, [run, index] (NodeUid copy)
        {
            run->copies.push_back (copy);

            if (run->next)
                run->next (index + 1);
        });
    };

    run->next (0);
}

// Joins the copy to the patch: the original's outgoing cords leave the copy instead, and the
// original feeds the copy, so a serial chain stays serial with the copy right after it.
void UltrapatcherProcessor::wireCopyAfter (NodeUid original, NodeUid copy)
{
    if (mode != RackMode::patcher)
        return;

    bool anyAudio = false, anyMidi = false;

    for (const auto& c : cords)
        if (c.src == original || c.dst == original)
            (c.midi ? anyMidi : anyAudio) = true;

    for (const auto& c : std::vector<Cord> (cords))
    {
        if (c.src != original)
            continue;

        const bool fits = c.midi ? midiOutOf (copy) : audioOutputsOf (copy) > c.srcPort;

        if (! fits)
            continue;

        removeCordInternal (c);
        addCordInternal ({ copy, c.dst, c.midi, c.port, c.srcPort });
    }

    if (anyAudio && audioOutputsOf (original) > 0 && audioInputsOf (copy) > 0)
        addCordInternal ({ original, copy, false, 0, 0 });

    if (anyMidi && midiOutOf (original) && midiInOf (copy))
        addCordInternal ({ original, copy, true });

    lastError.clear();
}

// Gives the copy the same macro and modulator mappings as the original (same parameter, range and curve).
void UltrapatcherProcessor::copyMappings (NodeUid original, NodeUid copy)
{
    for (int slot = 0; slot < kTotalSlots; ++slot)
        for (const auto& t : getSlotTargets (slot))
            if (t.uid == original && addTarget (slot, copy, t.paramIndex))
            {
                const auto now = getSlotTargets (slot);

                for (int i = (int) now.size() - 1; i >= 0; --i)
                    if (now[(size_t) i].uid == copy && now[(size_t) i].paramIndex == t.paramIndex)
                    {
                        setTargetRange (slot, i, t.rangeMin, t.rangeMax);
                        setTargetCurve (slot, i, t.curve);
                        break;
                    }
            }
}

void UltrapatcherProcessor::duplicateOne (NodeUid uid, juce::Point<float> pos, bool keepMappings, std::function<void (NodeUid)> done)
{
    const auto* rec = findNode (uid);

    if (rec == nullptr || rec->isStrip || rec->isMaster || uid == kInputUid || uid == kOutputUid || rec->graphNode == nullptr)
    {
        done (0);
        return;
    }

    lastError.clear();
    const auto desc = rec->desc;
    const auto name = rec->name;
    const auto kind = rec->builtIn;
    const int channels = rec->channels;
    const bool container = rec->isContainer;
    const bool bypassed = rec->bypassed;
    const auto here = rec->pos;
    juce::MemoryBlock state;
    rec->graphNode->getProcessor()->getStateInformation (state);

    auto* chain = chainOfDevice (uid);
    const int chainId = chain != nullptr ? chain->id : 0;
    int after = 0;

    if (chain != nullptr)
        after = (int) (std::find (chain->devices.begin(), chain->devices.end(), uid) - chain->devices.begin()) + 1;

    if (pos.x < 0.0f)
        pos = { here.x < 0.0f ? 24.0f : here.x + 30.0f, here.y + 30.0f };

    juce::WeakReference<UltrapatcherProcessor> weak (this);

    auto finish = [weak, uid, chainId, after, bypassed, keepMappings, done] (NodeUid copy)
    {
        if (weak == nullptr)
            return;

        if (copy != 0)
        {
            if (chainId != 0)
                weak->moveDevice (copy, chainId, after);
            else
                weak->wireCopyAfter (uid, copy);

            if (bypassed)
                weak->setNodeBypassed (copy, true);

            if (keepMappings)
                weak->copyMappings (uid, copy);

            weak->patchChanged();
        }

        done (copy);
    };

    if (container)
    {
        auto* nested = dynamic_cast<UltrapatcherProcessor*> (rec->graphNode->getProcessor());
        const auto nestedMode = nested != nullptr ? nested->getMode() : RackMode::patcher;
        const auto saved = activeChainId;
        activeChainId = chainId != 0 ? chainId : activeChainId;
        const auto copy = installContainer (nestedMode, name, state, 0, pos, false, chainId != 0, false);
        activeChainId = saved;
        finish (copy);
        return;
    }

    if (kind.isNotEmpty())
    {
        const auto saved = activeChainId;
        activeChainId = chainId != 0 ? chainId : activeChainId;
        const auto copy = installBuiltIn (kind, channels, state, 0, pos, false, chainId != 0);
        activeChainId = saved;
        finish (copy);
        return;
    }

    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    const int    bs = getBlockSize()  > 0 ? getBlockSize()  : 512;

    formatManager.createPluginInstanceAsync (desc, sr, bs,
        [weak, desc, state, pos, chainId, finish] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String& error)
        {
            if (weak == nullptr)
                return;

            if (instance == nullptr)
            {
                weak->setError (error.isNotEmpty() ? error : "Could not copy " + desc.name);
                finish (0);
                return;
            }

            if (state.getSize() > 0)
                instance->setStateInformation (state.getData(), (int) state.getSize());

            const auto copy = chainId != 0 ? weak->installIntoChain (std::move (instance), desc, chainId)
                                           : weak->installNode (std::move (instance), desc, 0, pos, false, false);
            finish (copy);
        });
}

// Removes a node and everything that points at it, with no signalling.
void UltrapatcherProcessor::removeNodeCore (NodeUid uid)
{
    auto* rec = findNode (uid);

    if (rec == nullptr)
        return;

    dropTargetsForNode (uid);

    for (const auto& c : std::vector<Cord> (cords))
        if (c.src == uid || c.dst == uid)
            removeCordInternal (c);

    rec->graphNode->getProcessor()->removeListener (nodeWatcher.get());

    if (! restoring)
        rec->graphNode->getProcessor()->getStateInformation (graveyard[uid]);   // undo can bring it back as it was

    graph.removeNode (rec->graphNode->nodeID, UpdateKind::none);
    nodes.erase (std::remove_if (nodes.begin(), nodes.end(),
                                 [uid] (const NodeRecord& n) { return n.uid == uid; }),
                 nodes.end());
}

void UltrapatcherProcessor::removeNode (NodeUid uid)
{
    auto* rec = findNode (uid);

    if (rec == nullptr)
        return;

    // A rack's mixer strips go with their chain, never on their own.
    if (mode == RackMode::rack && rec->isStrip)
        return;

    beginStructureChange (uid);

    if (mode == RackMode::rack)
    {
        if (auto* chain = chainOfDevice (uid))
            chain->devices.erase (std::remove (chain->devices.begin(), chain->devices.end(), uid), chain->devices.end());
    }
    else
    {
        // Keep the signal flowing: whatever fed this node now feeds whatever it fed.
        for (bool midi : { false, true })
        {
            std::vector<Cord> ins, outs;

            for (const auto& c : cords)
            {
                if (c.midi != midi) continue;
                if (c.dst == uid) ins.push_back (c);
                if (c.src == uid) outs.push_back (c);
            }

            for (const auto& i : ins)
                for (const auto& o : outs)
                    addCordInternal ({ i.src, o.dst, midi, o.port, i.srcPort });
        }

        lastError.clear();
    }

    removeNodeCore (uid);

    if (mode == RackMode::rack)
        rebuildRackWiring();

    endStructureChange();
    patchChanged();
}

void UltrapatcherProcessor::setNodeBypassed (NodeUid uid, bool shouldBypass)
{
    if (auto* rec = findNode (uid))
    {
        markDirty();
        rec->bypassed = shouldBypass;
        rec->graphNode->setBypassed (shouldBypass);
        sendChangeMessage();
    }
}

void UltrapatcherProcessor::setNodePosition (NodeUid uid, juce::Point<float> pos)
{
    markDirty();
    if (uid == kInputUid)        inputPos = pos;
    else if (uid == kOutputUid)  outputPos = pos;
    else if (auto* rec = findNode (uid)) rec->pos = pos;
}

//==============================================================================
// Loading a plugin from a file path (browse, or drag and drop).
void UltrapatcherProcessor::loadPluginFromFile (const juce::File& file)
{
    juce::WeakReference<UltrapatcherProcessor> weak (this);

    juce::MessageManager::callAsync ([weak, file]
    {
        if (weak != nullptr)
            weak->doLoadFromFile (file);
    });
}

void UltrapatcherProcessor::doLoadFromFile (const juce::File& file)
{
    lastError.clear();

    const auto path = file.getFullPathName();
    juce::OwnedArray<juce::PluginDescription> found;

    if (file.exists())
    {
        for (int i = 0; i < formatManager.getNumFormats() && found.isEmpty(); ++i)
        {
            auto* format = formatManager.getFormat (i);

            if (format->fileMightContainThisPluginType (path))
                knownPlugins.scanAndAddFile (path, true, found, *format);
        }
    }

    if (found.isEmpty())
    {
        setError ("Could not load " + file.getFileName() + " as a plugin");
        return;
    }

    savePluginList();
    doAddPlugin (*found.getFirst(), {});
}

//==============================================================================
// Project state. Version 3 stores the whole patch; versions 1 and 2 stored a
// single hosted plugin and still load, wired automatically.
void UltrapatcherProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto* mm = juce::MessageManager::getInstance();

    if (! mm->isThisTheMessageThread())
    {
        struct Ctx { UltrapatcherProcessor* self; juce::MemoryBlock* dest; } ctx { this, &destData };

        mm->callFunctionOnMessageThread ([] (void* p) -> void*
        {
            auto* c = static_cast<Ctx*> (p);
            c->self->getStateInformation (*c->dest);
            return nullptr;
        }, &ctx);

        return;
    }

    copyXmlToBinary (*createStateXml(), destData);
}

// The whole instance as XML: what the host saves in a project and what a preset
// file holds. Message thread.
std::unique_ptr<juce::XmlElement> UltrapatcherProcessor::createStateXml (bool withStates)
{
    auto xmlPtr = std::make_unique<juce::XmlElement> ("Ultrapatcher");
    auto& xml = *xmlPtr;
    xml.setAttribute ("version", 4);
    xml.setAttribute ("presetName", presetName);
    xml.setAttribute ("presetPath", presetFile.getFullPathName());
    xml.setAttribute ("modified", isModified());
    xml.setAttribute ("view", panelViewActive ? "panel" : "patch");
    if (patchScroll.x != 0 || patchScroll.y != 0) { xml.setAttribute ("scrollX", patchScroll.x); xml.setAttribute ("scrollY", patchScroll.y); }
    if (! nodeWindowSizes.empty())
    {
        juce::StringArray parts;

        for (auto& [u, sz] : nodeWindowSizes)
            parts.add (juce::String ((juce::int64) u) + ":" + juce::String (sz.x) + ":" + juce::String (sz.y));

        xml.setAttribute ("winsizes", parts.joinIntoString (","));
    }

    if (presetTheme != nullptr)
        xml.addChildElement (new juce::XmlElement (*presetTheme));

    {
        // saved files keep the numbering of the first versions for slots (see slotToStored)
        auto stored = panel;

        for (auto& w : stored.widgets)
        {
            w.slot = slotToStored (w.slot);
            w.slot2 = slotToStored (w.slot2);
        }

        for (auto& l : stored.links)
            if (l.property == LinkProperty::source)
                l.value = juce::String (slotToStored (l.value.getIntValue()));

        panelToXml (stored, xml);
    }

    writeMidiMap (xml);

    {
        juce::StringArray macrosShown, modsShown;

        for (int slot : getShownMacros())
            if (slot >= kKnobs)
                macrosShown.add (juce::String (slot));

        for (int index : getShownModulators())
            if (index >= kMods)
                modsShown.add (juce::String (index));

        if (macrosShown.size() > 0)
            xml.setAttribute ("shownMacros", macrosShown.joinIntoString (","));

        if (modCount.load() > kMods)
            xml.setAttribute ("modCount", modCount.load());

        if (modsShown.size() > 0)
            xml.setAttribute ("shownMods", modsShown.joinIntoString (","));
    }

    xml.setAttribute ("mode", mode == RackMode::rack ? "rack" : "patcher");
    xml.setAttribute ("nextUid", (int) nextUid);

    if (inPairs != 1)   xml.setAttribute ("inPairs", inPairs);
    if (outPairs != 1)  xml.setAttribute ("outPairs", outPairs);

    auto* io = xml.createNewChildElement ("IO");
    auto* in = io->createNewChildElement ("INPUT");
    in->setAttribute ("x", (double) inputPos.x);
    in->setAttribute ("y", (double) inputPos.y);
    auto* out = io->createNewChildElement ("OUTPUT");
    out->setAttribute ("x", (double) outputPos.x);
    out->setAttribute ("y", (double) outputPos.y);

    auto* nodesXml = xml.createNewChildElement ("NODES");

    for (const auto& n : nodes)
    {
        auto* e = nodesXml->createNewChildElement ("NODE");
        e->setAttribute ("uid", (int) n.uid);
        e->setAttribute ("bypassed", n.bypassed);
        e->setAttribute ("x", (double) n.pos.x);
        e->setAttribute ("y", (double) n.pos.y);

        if (withStates)
        {
            juce::MemoryBlock state;
            n.graphNode->getProcessor()->getStateInformation (state);
            e->setAttribute ("state", state.toBase64Encoding());
        }

        if (n.isStrip)
        {
            e->setAttribute ("kind", n.isMaster ? "master" : "strip");
        }
        else if (n.builtIn.isNotEmpty())
        {
            e->setAttribute ("kind", n.builtIn);
            e->setAttribute ("channels", n.channels);
        }
        else if (n.isContainer)
        {
            e->setAttribute ("kind", "container");
            e->setAttribute ("name", n.name);
        }
        else
        {
            e->addChildElement (n.desc.createXml().release());
        }
    }

    auto* rackXml = xml.createNewChildElement ("RACK");
    rackXml->setAttribute ("nextChainId", nextChainId);

    for (const auto& chain : chains)
    {
        auto* ce = rackXml->createNewChildElement ("CHAIN");
        ce->setAttribute ("id", chain.id);
        ce->setAttribute ("name", chain.name);
        ce->setAttribute ("strip", (int) chain.stripUid);

        for (auto device : chain.devices)
            ce->createNewChildElement ("DEVICE")->setAttribute ("uid", (int) device);
    }

    auto* cordsXml = xml.createNewChildElement ("CORDS");

    for (const auto& c : cords)
    {
        auto* e = cordsXml->createNewChildElement ("CORD");
        e->setAttribute ("src", (int) c.src);
        e->setAttribute ("dst", (int) c.dst);
        e->setAttribute ("midi", c.midi);

        if (c.port != 0)
            e->setAttribute ("port", c.port);

        if (c.srcPort != 0)
            e->setAttribute ("srcPort", c.srcPort);
    }

    auto* surface = xml.createNewChildElement ("SURFACE");

    for (int slot = 0; slot < kTotalSlots; ++slot)
    {
        const auto& k = knobs[(size_t) slot];

        // a knob the panel uses keeps its value too, even with nothing mapped
        if (k.targets.empty() && k.orphans.empty() && k.customName.isEmpty() && k.steps == 0 && ! k.icon.isSet() && k.look.isDefault()
            && ! (isMacroSlot (slot) && panelUsesKnob (slot)))
            continue;

        auto* e = surface->createNewChildElement ("KNOB");
        e->setAttribute ("slot", slotToStored (slot));
        e->setAttribute ("name", k.customName);

        if (k.steps > 0)
        {
            e->setAttribute ("steps", k.steps);
            e->setAttribute ("stepNames", k.stepNames);
        }

        k.icon.toXml (*e);
        k.look.toXml (*e);

        if (isMacroSlot (slot))
            e->setAttribute ("value", (double) pool[(size_t) slot]->get());

        auto allTargets = k.targets;
        allTargets.insert (allTargets.end(), k.orphans.begin(), k.orphans.end());

        for (const auto& t : allTargets)
        {
            auto* te = e->createNewChildElement ("TARGET");
            te->setAttribute ("uid", (int) t.uid);
            te->setAttribute ("index", t.paramIndex);
            te->setAttribute ("name", t.paramName);
            te->setAttribute ("min", (double) t.rangeMin);
            te->setAttribute ("max", (double) t.rangeMax);

            if (! juce::approximatelyEqual (t.curve, 0.0f))
                te->setAttribute ("curve", (double) t.curve);
        }
    }

    auto* modsXml = xml.createNewChildElement ("MODULATORS");

    for (int i = 0; i < modCount.load(); ++i)
    {
        juce::MemoryBlock state;
        mods[(size_t) i]->getStateInformation (state);
        auto* me = modsXml->createNewChildElement ("MOD");
        me->setAttribute ("index", i);
        me->setAttribute ("state", state.toBase64Encoding());
    }

    return xmlPtr;
}

UltrapatcherProcessor::SavedPatch UltrapatcherProcessor::parsePatch (const juce::XmlElement& xml)
{
    SavedPatch p;
    const int version = xml.getIntAttribute ("version", 1);
    p.presetName = xml.getStringAttribute ("presetName");
    p.presetPath = xml.getStringAttribute ("presetPath");
    p.modified = xml.getBoolAttribute ("modified", false);
    p.panel = panelFromXml (xml.getChildByName ("PANEL"));

    for (auto& w : p.panel.widgets)
    {
        w.slot = slotFromStored (w.slot);
        w.slot2 = slotFromStored (w.slot2);
    }

    for (auto& l : p.panel.links)
        if (l.property == LinkProperty::source)
            l.value = juce::String (slotFromStored (l.value.getIntValue()));

    p.modCount = juce::jlimit (kMods, kMaxMods, xml.getIntAttribute ("modCount", kMods));
    readMidiMap (xml, p.midi);

    for (const auto& t : juce::StringArray::fromTokens (xml.getStringAttribute ("shownMacros"), ",", {}))
        if (t.isNotEmpty() && juce::isPositiveAndBelow (t.getIntValue(), kMaxMacros))
            p.shownMacros.push_back (t.getIntValue());

    for (const auto& t : juce::StringArray::fromTokens (xml.getStringAttribute ("shownMods"), ",", {}))
        if (t.isNotEmpty() && juce::isPositiveAndBelow (t.getIntValue(), kMaxMods))
            p.shownMods.push_back (t.getIntValue());
    p.panelView = xml.getStringAttribute ("view") == "panel";
    p.scroll = { xml.getIntAttribute ("scrollX", 0), xml.getIntAttribute ("scrollY", 0) };
    p.windowSizes = xml.getStringAttribute ("winsizes");

    if (auto* themeXml = xml.getChildByName ("THEME"))
        p.theme = std::make_shared<juce::XmlElement> (*themeXml);

    auto readPoint = [] (const juce::XmlElement* e, juce::Point<float> fallback)
    {
        return e != nullptr ? juce::Point<float> ((float) e->getDoubleAttribute ("x", fallback.x),
                                                  (float) e->getDoubleAttribute ("y", fallback.y))
                            : fallback;
    };

    if (version >= 3)
    {
        p.nextUid = (NodeUid) juce::jmax ((int) kFirstPluginUid, xml.getIntAttribute ("nextUid", (int) kFirstPluginUid));

        if (auto* io = xml.getChildByName ("IO"))
        {
            p.inputPos  = readPoint (io->getChildByName ("INPUT"),  p.inputPos);
            p.outputPos = readPoint (io->getChildByName ("OUTPUT"), p.outputPos);
        }

        if (auto* nodesXml = xml.getChildByName ("NODES"))
        {
            for (auto* e : nodesXml->getChildWithTagNameIterator ("NODE"))
            {
                SavedNode sn;
                sn.uid = (NodeUid) e->getIntAttribute ("uid", 0);
                const auto kind = e->getStringAttribute ("kind");
                sn.isMaster = kind == "master";
                sn.isStrip = kind == "strip" || sn.isMaster;

                if (kind == "mixer" || kind == "keyboard" || ModuleProcessor::typeFromKind (kind) >= 0)
                {
                    sn.builtIn = kind;
                    sn.channels = e->getIntAttribute ("channels", 0);
                }
                sn.isContainer = e->getStringAttribute ("kind") == "container";
                sn.desc.name = e->getStringAttribute ("name");
                auto* pluginXml = e->getChildByName ("PLUGIN");

                if (sn.uid < kFirstPluginUid)
                    continue;

                if (! sn.isStrip && ! sn.isContainer && sn.builtIn.isEmpty() && (pluginXml == nullptr || ! sn.desc.loadFromXml (*pluginXml)))
                    continue;

                sn.state.fromBase64Encoding (e->getStringAttribute ("state"));
                sn.bypassed = e->getBoolAttribute ("bypassed", false);
                sn.pos = readPoint (e, { -1.0f, -1.0f });
                p.nodes.push_back (std::move (sn));
            }
        }

        p.mode = xml.getStringAttribute ("mode") == "rack" ? RackMode::rack : RackMode::patcher;

        if (auto* rackXml = xml.getChildByName ("RACK"))
        {
            p.nextChainId = juce::jmax (1, rackXml->getIntAttribute ("nextChainId", 1));

            for (auto* ce : rackXml->getChildWithTagNameIterator ("CHAIN"))
            {
                SavedChain chain;
                chain.id = ce->getIntAttribute ("id", 0);
                chain.name = ce->getStringAttribute ("name");
                chain.stripUid = (NodeUid) ce->getIntAttribute ("strip", 0);

                for (auto* de : ce->getChildWithTagNameIterator ("DEVICE"))
                    chain.devices.push_back ((NodeUid) de->getIntAttribute ("uid", 0));

                if (chain.id > 0)
                    p.chains.push_back (std::move (chain));
            }
        }

        if (auto* cordsXml = xml.getChildByName ("CORDS"))
            for (auto* e : cordsXml->getChildWithTagNameIterator ("CORD"))
                p.cords.push_back ({ (NodeUid) e->getIntAttribute ("src"), (NodeUid) e->getIntAttribute ("dst"),
                                     e->getBoolAttribute ("midi", false), e->getIntAttribute ("port", 0),
                                     e->getIntAttribute ("srcPort", 0) });

        if (auto* surface = xml.getChildByName ("SURFACE"))
        {
            for (auto* e : surface->getChildWithTagNameIterator ("KNOB"))
            {
                SavedKnob k;
                k.slot = slotFromStored (e->getIntAttribute ("slot", -1));
                k.name = e->getStringAttribute ("name");
                k.value = (float) e->getDoubleAttribute ("value", -1.0);
                k.steps = juce::jlimit (0, 128, e->getIntAttribute ("steps", 0));
                k.stepNames = e->getStringAttribute ("stepNames");
                k.icon = IconSpec::fromXml (*e);
                k.look = MacroLook::fromXml (*e);

                for (auto* te : e->getChildWithTagNameIterator ("TARGET"))
                {
                    MapTarget t;
                    t.uid = (NodeUid) te->getIntAttribute ("uid");
                    t.paramIndex = te->getIntAttribute ("index", -1);
                    t.paramName = te->getStringAttribute ("name");
                    t.rangeMin = (float) te->getDoubleAttribute ("min", 0.0);
                    t.rangeMax = (float) te->getDoubleAttribute ("max", 1.0);
                    t.curve = (float) te->getDoubleAttribute ("curve", 0.0);
                    k.targets.push_back (t);
                }

                if (juce::isPositiveAndBelow (k.slot, kTotalSlots))
                    p.knobs.push_back (std::move (k));
            }
        }

        if (auto* modsXml = xml.getChildByName ("MODULATORS"))
        {
            for (auto* me : modsXml->getChildWithTagNameIterator ("MOD"))
            {
                juce::MemoryBlock state;
                state.fromBase64Encoding (me->getStringAttribute ("state"));
                p.mods.emplace_back (me->getIntAttribute ("index", -1), std::move (state));
            }
        }

        return p;
    }

    // Version 1 or 2: one hosted plugin plus optional pool mappings.
    p.migrated = true;

    if (auto* pluginXml = xml.getChildByName ("PLUGIN"))
    {
        SavedNode sn;
        sn.uid = kFirstPluginUid;

        if (sn.desc.loadFromXml (*pluginXml))
        {
            sn.state.fromBase64Encoding (xml.getStringAttribute ("pluginState"));
            sn.pos = { -1.0f, -1.0f };
            p.nodes.push_back (std::move (sn));
            p.nextUid = kFirstPluginUid + 1;

            if (auto* maps = xml.getChildByName ("MAPS"))
            {
                for (auto* m : maps->getChildWithTagNameIterator ("MAP"))
                {
                    SavedKnob k;
                    k.slot = m->getIntAttribute ("slot", -1);

                    MapTarget t;
                    t.uid = kFirstPluginUid;
                    t.paramIndex = m->getIntAttribute ("index", -1);
                    t.paramName = m->getStringAttribute ("name");
                    k.targets.push_back (t);

                    if (juce::isPositiveAndBelow (k.slot, kPoolSize))
                        p.knobs.push_back (std::move (k));
                }
            }
        }
    }

    return p;
}

void UltrapatcherProcessor::captureSnapshot (int which)
{
    if (which == 0 || which == 1)
        snapshots[(size_t) which] = createStateXml (true);
}

void UltrapatcherProcessor::recallSnapshot (int which)
{
    if ((which != 0 && which != 1) || snapshots[(size_t) which] == nullptr)
        return;

    auto patch = parsePatch (*snapshots[(size_t) which]);
    patch.modified = true;
    patch.panelView = panelViewActive;
    patch.scroll = patchScroll;
    patch.nextUid = (NodeUid) juce::jmax ((int) patch.nextUid, (int) nextUid);
    patch.nextChainId = juce::jmax (patch.nextChainId, nextChainId);
    patch.presetName = presetName;
    patch.presetPath = presetFile.getFullPathName();
    restorePatch (patch);
}

void UltrapatcherProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName ("Ultrapatcher"))
        return;

    juce::WeakReference<UltrapatcherProcessor> weak (this);

    juce::MessageManager::callAsync ([weak, patch = parsePatch (*xml)]
    {
        if (weak != nullptr)
            weak->restorePatch (patch);
    });
}

//==============================================================================
// Restoring: plugins load asynchronously, then cords and mappings are applied.
struct UltrapatcherProcessor::RestoreJob
{
    SavedPatch patch;
    std::map<NodeUid, std::unique_ptr<juce::AudioPluginInstance>> instances;
    int remaining = 0;
    int generation = 0;
};

void UltrapatcherProcessor::clearMappings()
{
    for (int i = 0; i < kTotalSlots; ++i)
        knobs[(size_t) i] = {};

    for (int i = 0; i < kPoolSize; ++i)
        hostMacro (i)->setMappedName ({});

    for (int i = 0; i < kMaxMacros; ++i)
        macroShown[(size_t) i] = i < kKnobs;

    for (int i = 0; i < kMaxMods; ++i)
        modShown[(size_t) i] = i < kMods;

    resetModulators();

    const juce::SpinLock::ScopedLockType sl (mappingLock);

    for (auto& s : slots)
        s = {};
}

void UltrapatcherProcessor::clearCords()
{
    for (const auto& conn : graph.getConnections())
        graph.removeConnection (conn, UpdateKind::none);

    for (const auto& f : feedbackLinks)
    {
        graph.removeNode (f.sink, UpdateKind::none);
        graph.removeNode (f.source, UpdateKind::none);
    }

    feedbackLinks.clear();
    cords.clear();
    chains.clear();
}

void UltrapatcherProcessor::clearPatch (bool addDefaultCords)
{
    beginStructureChange (0);
    clearMappings();

    for (auto& n : nodes)
    {
        n.graphNode->getProcessor()->removeListener (nodeWatcher.get());
        graph.removeNode (n.graphNode->nodeID, UpdateKind::none);
    }

    nodes.clear();
    clearCords();
    mode = RackMode::patcher;
    nextChainId = 1;
    activeChainId = 0;

    if (addDefaultCords)
        createDefaultCords();

    endStructureChange();
    patchChanged();
}

void UltrapatcherProcessor::restorePatch (SavedPatch patch, bool fromHistory)
{
    lastError.clear();
    restoring = true;   // loading is not an edit, here or in a nested instance
    historyApplying = fromHistory;

    if (! fromHistory)
        forgetHistory();

    clearPatch (false);
    const int keepPanelId = panel.nextId;
    panel = patch.panel;

    if (fromHistory)
        panel.nextId = juce::jmax (panel.nextId, keepPanelId);

    panelViewActive = patch.panelView;
    patchScroll = patch.scroll;
    nodeWindowSizes.clear();

    for (auto& part : juce::StringArray::fromTokens (patch.windowSizes, ",", ""))
    {
        auto f = juce::StringArray::fromTokens (part, ":", "");

        if (f.size() == 3)
            nodeWindowSizes[(NodeUid) f[0].getLargeIntValue()] = { f[1].getIntValue(), f[2].getIntValue() };
    }

    ++patchScrollRevision;

    if (! fromHistory)
    {
        presetTheme = patch.theme;
        ++presetThemeRevision;
    }

    inputPos = patch.inputPos;
    outputPos = patch.outputPos;
    nextUid = juce::jmax (kFirstPluginUid, patch.nextUid);

    const int generation = ++restoreGeneration;

    auto job = std::make_shared<RestoreJob>();
    job->patch = std::move (patch);
    job->remaining = (int) std::count_if (job->patch.nodes.begin(), job->patch.nodes.end(),
                                          [] (const SavedNode& n) { return ! n.isStrip && ! n.isContainer && n.builtIn.isEmpty(); });
    job->generation = generation;

    if (job->remaining == 0)
    {
        finishRestore (job->patch, job->instances);
        return;
    }

    const double sr = getSampleRate() > 0 ? getSampleRate() : 44100.0;
    const int    bs = getBlockSize()  > 0 ? getBlockSize()  : 512;

    juce::WeakReference<UltrapatcherProcessor> weak (this);

    for (auto& sn : job->patch.nodes)
    {
        if (sn.isStrip || sn.isContainer || sn.builtIn.isNotEmpty())
            continue;

        sn.desc = resolvePlugin (sn.desc);   // the same plugin even when it lives somewhere else, or in another format, here

        formatManager.createPluginInstanceAsync (sn.desc, sr, bs,
            [weak, job, uid = sn.uid] (std::unique_ptr<juce::AudioPluginInstance> instance, const juce::String&)
            {
                if (weak == nullptr || weak->restoreGeneration != job->generation)
                    return;

                job->instances[uid] = std::move (instance);

                if (--job->remaining == 0)
                    weak->finishRestore (job->patch, job->instances);
            });
    }
}

void UltrapatcherProcessor::applyWiring (SavedPatch& patch)
{
    if (patch.mode == RackMode::rack)
    {
        // The rack regenerates its own cords. Keep only chains whose mixer
        // survived, and only devices that loaded.
        mode = RackMode::rack;
        nextChainId = juce::jmax (1, patch.nextChainId);

        for (const auto& sc : patch.chains)
        {
            const auto* strip = findNode (sc.stripUid);

            if (strip == nullptr || ! strip->isStrip)
                continue;

            ChainRecord chain;
            chain.id = sc.id;
            chain.name = sc.name.isNotEmpty() ? sc.name : "Chain " + juce::String (sc.id);
            chain.stripUid = sc.stripUid;

            for (auto device : sc.devices)
                if (findNode (device) != nullptr)
                    chain.devices.push_back (device);

            nextChainId = juce::jmax (nextChainId, chain.id + 1);
            chains.push_back (std::move (chain));
        }

        activeChainId = chains.empty() ? 0 : chains.front().id;
        rebuildRackWiring();
    }
    else
    {
        for (const auto& c : patch.cords)
            addCordInternal (c, true);
    }

    {
        const juce::SpinLock::ScopedLockType l (midiLock);
        midiBindings = patch.midi;
    }

    while (modCount.load() < patch.modCount)
    {
        const int n = modCount.load();
        mods[(size_t) n] = std::make_unique<ModulatorProcessor>();
        mods[(size_t) n]->addListener (paramWatcher.get());
        modCount = n + 1;
    }

    for (int slot : patch.shownMacros)
        macroShown[(size_t) slot] = true;

    for (int index : patch.shownMods)
        if (index < modCount.load())
            modShown[(size_t) index] = true;

    for (const auto& [index, state] : patch.mods)
        if (juce::isPositiveAndBelow (index, modCount.load()) && state.getSize() > 0)
            mods[(size_t) index]->setStateInformation (state.getData(), (int) state.getSize());

    // Mappings: match by uid, then by parameter name, then by index.
    for (const auto& k : patch.knobs)
    {
        knobs[(size_t) k.slot].customName = k.name;
        knobs[(size_t) k.slot].steps = k.steps;
        knobs[(size_t) k.slot].stepNames = k.stepNames;
        knobs[(size_t) k.slot].icon = k.icon;
        knobs[(size_t) k.slot].look = k.look;
        rebuildSlot (k.slot);

        for (const auto& t : k.targets)
        {
            auto* proc = getNodeProcessor (t.uid);
            const auto* placeholder = findNode (t.uid);

            if (placeholder != nullptr && placeholder->missing)
            {
                knobs[(size_t) k.slot].orphans.push_back (t);   // waits for the plugin to be installed
                continue;
            }

            if (proc == nullptr)
                continue;

            const auto& params = proc->getParameters();
            int index = -1;
            const auto* targetNode = findNode (t.uid);

            if (targetNode != nullptr && targetNode->isContainer)   // a nested rack's macro names change as it restores
                index = juce::isPositiveAndBelow (t.paramIndex, params.size()) ? t.paramIndex : -1;
            else if (juce::isPositiveAndBelow (t.paramIndex, params.size()) && params[t.paramIndex]->getName (64) == t.paramName)
                index = t.paramIndex;
            else
                for (int i = 0; i < params.size(); ++i)
                    if (params[i]->getName (64) == t.paramName) { index = i; break; }

            if (index >= 0 && addTarget (k.slot, t.uid, index))
            {
                const int ti = (int) knobs[(size_t) k.slot].targets.size() - 1;
                setTargetRange (k.slot, ti, t.rangeMin, t.rangeMax);
                setTargetCurve (k.slot, ti, t.curve);
            }
        }

        refreshSlotName (k.slot);

        // Put macro-style knobs back where they were. A lone identity mapping is two-way,
        // so its knob already follows the plugin's restored value.
        if (isMacroSlot (k.slot) && k.value >= 0.0f)
        {
            bool twoWay = false;

            {
                const juce::SpinLock::ScopedLockType sl (mappingLock);
                twoWay = slots[(size_t) k.slot].twoWay;
            }

            if (! twoWay)
            {
                pool[(size_t) k.slot]->setValueNotifyingHost (k.value);

                const juce::SpinLock::ScopedLockType sl (mappingLock);
                slots[(size_t) k.slot].lastPoolApplied = pool[(size_t) k.slot]->get();   // restored plugin states already hold the result
            }
        }
    }
}

void UltrapatcherProcessor::finishRestore (SavedPatch& patch,
                                           std::map<NodeUid, std::unique_ptr<juce::AudioPluginInstance>>& instances)
{
    if (patch.migrated)
        createDefaultCords();

    int missing = 0;
    missingPlugins.clear();

    for (const auto& sn : patch.nodes)
    {
        if (sn.isStrip)
        {
            const auto uid = installStrip (sn.uid, sn.state);

            if (auto* rec = findNode (uid))
            {
                rec->isMaster = sn.isMaster;

                if (sn.isMaster)
                    rec->name = "Master";

                rec->pos = sn.pos.x < 0.0f ? rec->pos : sn.pos;
            }

            continue;
        }

        if (sn.builtIn.isNotEmpty())
        {
            installBuiltIn (sn.builtIn, sn.channels, sn.state, sn.uid, sn.pos, sn.bypassed, false);
            continue;
        }

        if (sn.isContainer)
        {
            installContainer (RackMode::patcher, sn.desc.name, sn.state, sn.uid, sn.pos, sn.bypassed, false, false);
            continue;
        }

        auto it = instances.find (sn.uid);

        if (it == instances.end() || it->second == nullptr)
        {
            // Not installed here: keep the node, its wires, mappings and saved state so nothing is lost.
            ++missing;
            missingPlugins.push_back (sn.desc);
            const auto uid = installNode (std::make_unique<MissingPluginProcessor> (sn.desc, sn.state), sn.desc, sn.uid, sn.pos, sn.bypassed, patch.migrated);

            if (auto* rec = findNode (uid))
                rec->missing = true;

            continue;
        }

        auto instance = std::move (it->second);

        if (sn.state.getSize() > 0)
            instance->setStateInformation (sn.state.getData(), (int) sn.state.getSize());

        installNode (std::move (instance), sn.desc, sn.uid, sn.pos, sn.bypassed, patch.migrated);
    }

    applyWiring (patch);

    lastError = missing > 0 ? juce::String (missing) + (missing == 1 ? " plugin is" : " plugins are") + " not installed (kept as placeholders)"
                            : juce::String();

    if (reportMissing && missing > 0)
        ++missingRevision;

    reportMissing = false;
    patchChanged();

    presetName = patch.presetName;
    presetFile = patch.presetPath.isNotEmpty() ? juce::File (patch.presetPath) : juce::File();
    restoring = false;

    if (patch.modified)
        dirty = true;
    else
        markClean();

    historyApplying = false;
    resetBaseline();
    sendChangeMessage();
}

//==============================================================================
// Nesting. A container is a whole Ultrapatcher instance, in Rack or Patcher
// mode, used as one node. Its 128 knob parameters are what the outside sees,
// so a parent knob can drive a nested rack's macros, and its own state saves
// and restores through the parent. This is also how Bitwig's container
// devices work: a closed unit with a few controls on the outside.
void UltrapatcherProcessor::Watcher::audioProcessorChanged (juce::AudioProcessor*,
                                                            const juce::AudioProcessor::ChangeDetails& details)
{
    if (! watchLatency || ! details.latencyChanged)
        return;

    juce::WeakReference<UltrapatcherProcessor> weak (&owner);

    juce::MessageManager::callAsync ([weak]
    {
        if (weak != nullptr)
            weak->patchChanged (false);   // a node's latency moved: rebuild, but nothing was edited
    });
}

void UltrapatcherProcessor::markContainer (NodeUid uid)
{
    if (auto* rec = findNode (uid))
    {
        rec->isContainer = true;
    }
}

NodeUid UltrapatcherProcessor::installContainer (RackMode nestedMode, const juce::String& name,
                                                 const juce::MemoryBlock& state, NodeUid fixedUid,
                                                 juce::Point<float> pos, bool bypassed, bool placeInChain, bool autoWire)
{
    int ins = 1, outs = 1;

    if (state.getSize() > 0)
        if (auto xml = getXmlFromBinary (state.getData(), (int) state.getSize()))
        {
            ins = juce::jlimit (1, 4, xml->getIntAttribute ("inPairs", 1));
            outs = juce::jlimit (1, 4, xml->getIntAttribute ("outPairs", 1));
        }

    auto nested = std::make_unique<UltrapatcherProcessor> (ins, outs);

    // The nested browser starts with everything this instance already knows.
    if (auto knownXml = knownPlugins.createXml())
        nested->knownPlugins.recreateFromXml (*knownXml);

    if (state.getSize() > 0)
        nested->setStateInformation (state.getData(), (int) state.getSize());   // restores itself asynchronously
    else if (nestedMode == RackMode::rack)
        nested->setMode (RackMode::rack);

    juce::PluginDescription desc;
    desc.name = name;

    const auto uid = (placeInChain && mode == RackMode::rack)
                       ? installIntoChain (std::move (nested), desc, activeChainId)
                       : installNode (std::move (nested), desc, fixedUid, pos, bypassed, autoWire);

    if (uid != 0)
        markContainer (uid);

    return uid;
}

NodeUid UltrapatcherProcessor::groupNodes (std::vector<NodeUid> uids, const juce::String& name)
{
    if (mode != RackMode::patcher)
        return 0;

    std::set<NodeUid> chosen;

    for (auto uid : uids)
        if (auto* rec = findNode (uid))
            if (! rec->isStrip && ! rec->isMaster && uid != kInputUid && uid != kOutputUid)
                chosen.insert (uid);

    if (chosen.empty())
        return 0;

    const auto whole = createStateXml (true);
    auto inner = std::make_unique<juce::XmlElement> ("Ultrapatcher");

    for (int i = 0; i < whole->getNumAttributes(); ++i)
        inner->setAttribute (whole->getAttributeName (i), whole->getAttributeValue (i));

    auto* innerNodes = inner->createNewChildElement ("NODES");
    juce::Point<float> sum;

    if (auto* nodesXml = whole->getChildByName ("NODES"))
        for (auto* e : nodesXml->getChildWithTagNameIterator ("NODE"))
            if (chosen.count ((NodeUid) e->getIntAttribute ("uid")) > 0)
                innerNodes->addChildElement (new juce::XmlElement (*e));

    for (auto uid : chosen)
        sum += findNode (uid)->pos;

    const auto centre = sum / (float) chosen.size();
    auto* innerCords = inner->createNewChildElement ("CORDS");
    auto writeCord = [innerCords] (NodeUid src, NodeUid dst, bool midi, int port, int srcPort)
    {
        auto* e = innerCords->createNewChildElement ("CORD");
        e->setAttribute ("src", (int) src);
        e->setAttribute ("dst", (int) dst);
        e->setAttribute ("midi", midi);

        if (port != 0)    e->setAttribute ("port", port);
        if (srcPort != 0) e->setAttribute ("srcPort", srcPort);
    };

    // Each different signal that comes in gets its own stereo input of the module, and each different
    // signal that goes out its own output (up to four of each).
    std::vector<std::pair<NodeUid, int>> inKeys, outKeys;
    auto indexOf = [] (std::vector<std::pair<NodeUid, int>>& keys, NodeUid node, int port)
    {
        const auto key = std::make_pair (node, port);
        const auto it = std::find (keys.begin(), keys.end(), key);

        if (it != keys.end())
            return (int) (it - keys.begin());

        if (keys.size() < 4)
        {
            keys.push_back (key);
            return (int) keys.size() - 1;
        }

        return 3;
    };

    std::vector<Cord> outer;
    auto addOuter = [&outer] (const Cord& c)
    {
        if (std::find (outer.begin(), outer.end(), c) == outer.end())
            outer.push_back (c);
    };
    std::vector<std::pair<Cord, int>> crossing;   // the cord, and the module port it goes through

    for (const auto& c : cords)
    {
        const bool srcIn = chosen.count (c.src) > 0, dstIn = chosen.count (c.dst) > 0;

        if (srcIn && dstIn)
        {
            writeCord (c.src, c.dst, c.midi, c.port, c.srcPort);
        }
        else if (dstIn)
        {
            const int idx = c.midi ? 0 : indexOf (inKeys, c.src, c.srcPort);
            writeCord (kInputUid, c.dst, c.midi, c.port, idx);
            crossing.push_back ({ c, idx });
        }
        else if (srcIn)
        {
            const int idx = c.midi ? 0 : indexOf (outKeys, c.src, c.srcPort);
            writeCord (c.src, kOutputUid, c.midi, idx, c.srcPort);
            crossing.push_back ({ c, idx });
        }
    }

    const int newIns = juce::jmax (1, (int) inKeys.size()), newOuts = juce::jmax (1, (int) outKeys.size());
    inner->removeAttribute ("inPairs");
    inner->removeAttribute ("outPairs");

    if (newIns != 1)  inner->setAttribute ("inPairs", newIns);
    if (newOuts != 1) inner->setAttribute ("outPairs", newOuts);

    // Macros that moved nodes now drive a macro inside the module, which the outer macro drives.
    struct Rerouted { int slot, innerSlot; float value; std::vector<MapTarget> moved; };
    std::vector<Rerouted> rerouted;
    auto* surface = inner->getChildByName ("SURFACE");

    if (surface != nullptr)
        surface->deleteAllChildElements();
    else
        surface = inner->createNewChildElement ("SURFACE");

    for (int slot = 0; slot < kMaxMacros && (int) rerouted.size() < kPoolSize; ++slot)
    {
        Rerouted r { slot, (int) rerouted.size(), pool[(size_t) juce::jmin (slot, kMaxMacros - 1)]->get(), {} };

        for (const auto& t : knobs[(size_t) slot].targets)
            if (chosen.count (t.uid) > 0)
                r.moved.push_back (t);

        if (r.moved.empty())
            continue;

        auto* e = surface->createNewChildElement ("KNOB");
        e->setAttribute ("slot", slotToStored (r.innerSlot));
        e->setAttribute ("name", knobs[(size_t) slot].customName.isNotEmpty() ? knobs[(size_t) slot].customName : r.moved.front().paramName);
        e->setAttribute ("value", (double) r.value);

        for (const auto& t : r.moved)
        {
            auto* te = e->createNewChildElement ("TARGET");
            te->setAttribute ("uid", (int) t.uid);
            te->setAttribute ("index", t.paramIndex);
            te->setAttribute ("name", t.paramName);
            te->setAttribute ("min", (double) t.rangeMin);
            te->setAttribute ("max", (double) t.rangeMax);

            if (! juce::approximatelyEqual (t.curve, 0.0f))
                te->setAttribute ("curve", (double) t.curve);
        }

        rerouted.push_back (std::move (r));
    }

    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (*inner, state);

    beginStructureChange (0);

    for (auto uid : chosen)
        removeNodeCore (uid);

    const auto group = installContainer (RackMode::patcher, name, state, 0, centre, false, false, false);
    endStructureChange();

    if (group == 0)
        return 0;

    for (const auto& [c, idx] : crossing)
    {
        if (chosen.count (c.dst) > 0)
            addOuter ({ c.src, group, c.midi, idx, c.srcPort });
        else
            addOuter ({ group, c.dst, c.midi, c.port, idx });
    }

    for (const auto& c : outer)
        addCordInternal (c);

    for (const auto& r : rerouted)
    {
        if (addTarget (r.slot, group, r.innerSlot))
            pool[(size_t) r.slot]->setValueNotifyingHost (r.value);   // the first mapping would pull the macro to the module's value
    }

    patchChanged();
    return group;
}

NodeUid UltrapatcherProcessor::groupRackDevices (std::vector<NodeUid> uids, const juce::String& name)
{
    if (mode != RackMode::rack)
        return 0;

    const ChainRecord* found = nullptr;

    for (const auto& c : chains)
        if (std::find (c.devices.begin(), c.devices.end(), uids.empty() ? 0 : uids.front()) != c.devices.end())
            found = &c;

    if (found == nullptr)
        return 0;

    const int chainId = found->id;
    std::vector<NodeUid> ordered;
    int firstIndex = -1;

    for (int i = 0; i < (int) found->devices.size(); ++i)
        if (std::find (uids.begin(), uids.end(), found->devices[(size_t) i]) != uids.end())
        {
            if (firstIndex < 0) firstIndex = i;
            ordered.push_back (found->devices[(size_t) i]);
        }

    if (ordered.empty())
        return 0;

    const std::set<NodeUid> chosen (ordered.begin(), ordered.end());
    const auto whole = createStateXml (true);
    auto inner = std::make_unique<juce::XmlElement> ("Ultrapatcher");

    for (int i = 0; i < whole->getNumAttributes(); ++i)
        inner->setAttribute (whole->getAttributeName (i), whole->getAttributeValue (i));

    inner->setAttribute ("mode", "patcher");
    inner->removeAttribute ("inPairs");
    inner->removeAttribute ("outPairs");
    auto* innerNodes = inner->createNewChildElement ("NODES");
    float x = 200.0f;

    if (auto* nodesXml = whole->getChildByName ("NODES"))
        for (auto uid : ordered)
            for (auto* e : nodesXml->getChildWithTagNameIterator ("NODE"))
                if ((NodeUid) e->getIntAttribute ("uid") == uid)
                {
                    auto* copy = new juce::XmlElement (*e);
                    copy->setAttribute ("x", (double) x);
                    copy->setAttribute ("y", 160.0);
                    x += 190.0f;
                    innerNodes->addChildElement (copy);
                }

    auto* innerCords = inner->createNewChildElement ("CORDS");
    auto cord = [innerCords] (NodeUid a, NodeUid b, bool midi)
    {
        auto* e = innerCords->createNewChildElement ("CORD");
        e->setAttribute ("src", (int) a);
        e->setAttribute ("dst", (int) b);
        e->setAttribute ("midi", midi);
    };

    for (size_t i = 0; i <= ordered.size(); ++i)
    {
        const NodeUid a = i == 0 ? kInputUid : ordered[i - 1];
        const NodeUid b = i == ordered.size() ? kOutputUid : ordered[i];
        const bool aAudio = a == kInputUid || audioOutputsOf (a) > 0, bAudio = b == kOutputUid || audioInputsOf (b) > 0;
        const bool aMidi = a == kInputUid || midiOutOf (a), bMidi = b == kOutputUid || midiInOf (b);

        if (aAudio && bAudio) cord (a, b, false);
        if (aMidi && bMidi)   cord (a, b, true);
    }

    // macros that drove these devices drive a macro inside the new device instead
    struct Rerouted { int slot, innerSlot; float value; std::vector<MapTarget> moved; };
    std::vector<Rerouted> rerouted;
    auto* surface = inner->getChildByName ("SURFACE");

    if (surface != nullptr)
        surface->deleteAllChildElements();
    else
        surface = inner->createNewChildElement ("SURFACE");

    for (int slot = 0; slot < kMaxMacros && (int) rerouted.size() < kPoolSize; ++slot)
    {
        Rerouted r { slot, (int) rerouted.size(), pool[(size_t) slot]->get(), {} };

        for (const auto& t : knobs[(size_t) slot].targets)
            if (chosen.count (t.uid) > 0)
                r.moved.push_back (t);

        if (r.moved.empty())
            continue;

        auto* e = surface->createNewChildElement ("KNOB");
        e->setAttribute ("slot", slotToStored (r.innerSlot));
        e->setAttribute ("name", knobs[(size_t) slot].customName.isNotEmpty() ? knobs[(size_t) slot].customName : r.moved.front().paramName);
        e->setAttribute ("value", (double) r.value);

        for (const auto& t : r.moved)
        {
            auto* te = e->createNewChildElement ("TARGET");
            te->setAttribute ("uid", (int) t.uid);
            te->setAttribute ("index", t.paramIndex);
            te->setAttribute ("name", t.paramName);
            te->setAttribute ("min", (double) t.rangeMin);
            te->setAttribute ("max", (double) t.rangeMax);

            if (! juce::approximatelyEqual (t.curve, 0.0f))
                te->setAttribute ("curve", (double) t.curve);
        }

        rerouted.push_back (std::move (r));
    }

    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (*inner, state);

    const int savedActive = activeChainId;
    activeChainId = chainId;
    beginStructureChange (0);

    for (auto uid : ordered)
    {
        if (auto* chain = chainOfDevice (uid))
            chain->devices.erase (std::remove (chain->devices.begin(), chain->devices.end(), uid), chain->devices.end());

        removeNodeCore (uid);
    }

    const auto group = installContainer (RackMode::patcher, name, state, 0, { 0.0f, 0.0f }, false, true, false);
    endStructureChange();
    activeChainId = savedActive;

    if (group == 0)
        return 0;

    moveDevice (group, chainId, firstIndex);

    for (const auto& r : rerouted)
        if (addTarget (r.slot, group, r.innerSlot))
            pool[(size_t) r.slot]->setValueNotifyingHost (r.value);

    patchChanged();
    return group;
}

bool UltrapatcherProcessor::ungroupNode (NodeUid group)
{
    auto* rec = findNode (group);

    if (rec == nullptr || ! rec->isContainer)
        return false;

    juce::MemoryBlock innerState;
    rec->graphNode->getProcessor()->getStateInformation (innerState);
    auto innerXml = getXmlFromBinary (innerState.getData(), (int) innerState.getSize());

    if (innerXml == nullptr)
        return false;

    auto whole = createStateXml (true);
    NodeUid next = nextUid;
    std::map<NodeUid, NodeUid> renamed;
    juce::Point<float> middle (rec->pos);

    // inner nodes into the outer NODES, with new ids, around where the module sat
    auto* outerNodes = whole->getChildByName ("NODES");
    juce::XmlElement* groupNodeXml = nullptr;

    for (auto* e : outerNodes->getChildWithTagNameIterator ("NODE"))
        if ((NodeUid) e->getIntAttribute ("uid") == group)
            groupNodeXml = e;

    if (groupNodeXml == nullptr)
        return false;

    juce::Point<float> sum;
    int count = 0;

    if (auto* innerNodesXml = innerXml->getChildByName ("NODES"))
        for (auto* e : innerNodesXml->getChildWithTagNameIterator ("NODE"))
        {
            sum += { (float) e->getDoubleAttribute ("x"), (float) e->getDoubleAttribute ("y") };
            ++count;
        }

    const auto offset = count > 0 ? middle - sum / (float) count : juce::Point<float>();

    if (auto* innerNodesXml = innerXml->getChildByName ("NODES"))
        for (auto* e : innerNodesXml->getChildWithTagNameIterator ("NODE"))
        {
            auto* copy = new juce::XmlElement (*e);
            const auto old = (NodeUid) e->getIntAttribute ("uid");
            renamed[old] = next;
            copy->setAttribute ("uid", (int) next++);
            copy->setAttribute ("x", e->getDoubleAttribute ("x") + offset.x);
            copy->setAttribute ("y", e->getDoubleAttribute ("y") + offset.y);
            outerNodes->addChildElement (copy);
        }

    outerNodes->removeChildElement (groupNodeXml, true);

    // rack mode: the module's slot in its chain is taken by the devices, left to right as they sat inside
    if (mode == RackMode::rack)
    {
        std::vector<std::pair<double, NodeUid>> inOrder;

        if (auto* innerNodesXml = innerXml->getChildByName ("NODES"))
            for (auto* e : innerNodesXml->getChildWithTagNameIterator ("NODE"))
                inOrder.push_back ({ e->getDoubleAttribute ("x"), renamed[(NodeUid) e->getIntAttribute ("uid")] });

        std::sort (inOrder.begin(), inOrder.end());

        if (auto* rackXml = whole->getChildByName ("RACK"))
            for (auto* ce : rackXml->getChildWithTagNameIterator ("CHAIN"))
                for (auto* de : ce->getChildWithTagNameIterator ("DEVICE"))
                    if ((NodeUid) de->getIntAttribute ("uid") == group)
                    {
                        // rebuild the chain's list with the devices in place of the module
                        std::vector<NodeUid> order;

                        for (auto* d : ce->getChildWithTagNameIterator ("DEVICE"))
                        {
                            const auto u = (NodeUid) d->getIntAttribute ("uid");

                            if (u == group)
                                for (const auto& item : inOrder)
                                    order.push_back (item.second);
                            else
                                order.push_back (u);
                        }

                        ce->deleteAllChildElements();

                        for (auto u : order)
                            ce->createNewChildElement ("DEVICE")->setAttribute ("uid", (int) u);

                        break;
                    }
    }

    // cords
    struct C { NodeUid src, dst; bool midi; int port, srcPort; };
    std::vector<C> innerCords, outerCords;

    if (auto* ic = innerXml->getChildByName ("CORDS"))
        for (auto* e : ic->getChildWithTagNameIterator ("CORD"))
            innerCords.push_back ({ (NodeUid) e->getIntAttribute ("src"), (NodeUid) e->getIntAttribute ("dst"), e->getBoolAttribute ("midi"),
                                    e->getIntAttribute ("port"), e->getIntAttribute ("srcPort") });

    auto* outerCordsXml = whole->getChildByName ("CORDS");

    for (auto* e : outerCordsXml->getChildWithTagNameIterator ("CORD"))
        outerCords.push_back ({ (NodeUid) e->getIntAttribute ("src"), (NodeUid) e->getIntAttribute ("dst"), e->getBoolAttribute ("midi"),
                                e->getIntAttribute ("port"), e->getIntAttribute ("srcPort") });

    std::vector<C> result;

    for (const auto& c : outerCords)
        if (c.src != group && c.dst != group)
            result.push_back (c);

    for (const auto& c : innerCords)
    {
        const bool fromInput = c.src == kInputUid, toOutput = c.dst == kOutputUid;

        if (! fromInput && ! toOutput)
        {
            result.push_back ({ renamed[c.src], renamed[c.dst], c.midi, c.port, c.srcPort });
        }
        else if (fromInput && ! toOutput)
        {
            for (const auto& o : outerCords)
                if (o.dst == group && o.midi == c.midi && (c.midi || o.port == c.srcPort))
                    result.push_back ({ o.src, renamed[c.dst], c.midi, c.port, o.srcPort });
        }
        else if (toOutput && ! fromInput)
        {
            for (const auto& o : outerCords)
                if (o.src == group && o.midi == c.midi && (c.midi || o.srcPort == c.port))
                    result.push_back ({ renamed[c.src], o.dst, c.midi, o.port, c.srcPort });
        }
        else   // straight through
        {
            for (const auto& i : outerCords)
                for (const auto& o : outerCords)
                    if (i.dst == group && o.src == group && i.midi == c.midi && o.midi == c.midi
                        && (c.midi || (i.port == c.srcPort && o.srcPort == c.port)))
                        result.push_back ({ i.src, o.dst, c.midi, o.port, i.srcPort });
        }
    }

    outerCordsXml->deleteAllChildElements();

    for (const auto& c : result)
    {
        auto* e = outerCordsXml->createNewChildElement ("CORD");
        e->setAttribute ("src", (int) c.src);
        e->setAttribute ("dst", (int) c.dst);
        e->setAttribute ("midi", c.midi);

        if (c.port != 0)    e->setAttribute ("port", c.port);
        if (c.srcPort != 0) e->setAttribute ("srcPort", c.srcPort);
    }

    // macros that went through the module drive the inner nodes again
    if (auto* surface = whole->getChildByName ("SURFACE"))
    {
        auto* innerSurface = innerXml->getChildByName ("SURFACE");

        for (auto* knob : surface->getChildWithTagNameIterator ("KNOB"))
        {
            std::vector<juce::XmlElement*> toRemove;
            std::vector<juce::XmlElement*> toAdd;

            for (auto* t : knob->getChildWithTagNameIterator ("TARGET"))
            {
                if ((NodeUid) t->getIntAttribute ("uid") != group)
                    continue;

                toRemove.push_back (t);

                if (innerSurface != nullptr)
                    for (auto* ik : innerSurface->getChildWithTagNameIterator ("KNOB"))
                        if (ik->getIntAttribute ("slot") == t->getIntAttribute ("index"))
                            for (auto* it : ik->getChildWithTagNameIterator ("TARGET"))
                            {
                                const auto mapped = renamed.find ((NodeUid) it->getIntAttribute ("uid"));

                                if (mapped == renamed.end())
                                    continue;

                                auto* copy = new juce::XmlElement (*it);
                                copy->setAttribute ("uid", (int) mapped->second);
                                toAdd.push_back (copy);
                            }
            }

            for (auto* t : toRemove)
                knob->removeChildElement (t, true);

            for (auto* t : toAdd)
                knob->addChildElement (t);
        }
    }

    whole->setAttribute ("nextUid", (int) next);
    restorePatch (parsePatch (*whole));
    patchChanged();
    return true;
}

bool UltrapatcherProcessor::setModulePorts (NodeUid uid, int inputPairs, int outputPairs)
{
    auto* rec = findNode (uid);

    if (rec == nullptr || ! rec->isContainer)
        return false;

    inputPairs = juce::jlimit (1, 4, inputPairs);
    outputPairs = juce::jlimit (1, 4, outputPairs);

    juce::MemoryBlock state;
    rec->graphNode->getProcessor()->getStateInformation (state);
    auto xml = getXmlFromBinary (state.getData(), (int) state.getSize());

    if (xml == nullptr)
        return false;

    xml->removeAttribute ("inPairs");
    xml->removeAttribute ("outPairs");

    if (inputPairs != 1)   xml->setAttribute ("inPairs", inputPairs);
    if (outputPairs != 1)  xml->setAttribute ("outPairs", outputPairs);

    juce::MemoryBlock fresh;
    copyXmlToBinary (*xml, fresh);

    const auto name = rec->name;
    const auto pos = rec->pos;
    const bool bypassed = rec->bypassed;
    const auto touching = [this, uid]
    {
        std::vector<Cord> list;

        for (const auto& c : cords)
            if (c.src == uid || c.dst == uid)
                list.push_back (c);

        return list;
    }();

    // macros mapped to the module keep their mappings (removing the node would drop them)
    struct Kept { int slot; MapTarget target; float value; };
    std::vector<Kept> kept;

    for (int slot = 0; slot < kMaxMacros; ++slot)
        for (const auto& t : knobs[(size_t) slot].targets)
            if (t.uid == uid)
                kept.push_back ({ slot, t, pool[(size_t) slot]->get() });

    beginStructureChange (0);
    removeNodeCore (uid);
    const auto again = installContainer (RackMode::patcher, name, fresh, uid, pos, bypassed, false, false);
    endStructureChange();

    if (again == 0)
        return false;

    for (const auto& c : touching)   // cords to ports that are gone fail here and are dropped
        addCordInternal (c);

    for (const auto& k : kept)
        if (addTarget (k.slot, uid, k.target.paramIndex))
        {
            const int ti = (int) knobs[(size_t) k.slot].targets.size() - 1;
            setTargetRange (k.slot, ti, k.target.rangeMin, k.target.rangeMax);
            setTargetCurve (k.slot, ti, k.target.curve);
            pool[(size_t) k.slot]->setValueNotifyingHost (k.value);
        }

    patchChanged();
    return true;
}

bool UltrapatcherProcessor::saveNodeAsModule (NodeUid uid, const juce::String& name)
{
    auto* rec = findNode (uid);
    const auto fileName = juce::File::createLegalFileName (name.trim());

    if (rec == nullptr || ! rec->isContainer || fileName.isEmpty())
        return false;

    juce::MemoryBlock state;
    rec->graphNode->getProcessor()->getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());

    if (xml == nullptr)
        return false;

    xml->setAttribute ("moduleName", name.trim());
    getModulesFolder().createDirectory();
    return xml->writeTo (getModulesFolder().getChildFile (fileName + ".upmodule"));
}

NodeUid UltrapatcherProcessor::addSavedModule (const juce::File& file)
{
    auto xml = juce::parseXML (file);

    if (xml == nullptr)
        return 0;

    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (*xml, state);
    lastError.clear();
    return installContainer (RackMode::patcher, xml->getStringAttribute ("moduleName", file.getFileNameWithoutExtension()),
                             state, 0, { -1.0f, -1.0f }, false, false, true);
}

NodeUid UltrapatcherProcessor::addFactoryModule (int index)
{
    int count = 0;
    const auto* list = ModuleProcessor::composites (count);

    if (index < 0 || index >= count)
        return 0;

    auto xml = juce::parseXML (juce::String::fromUTF8 (list[index].xml));

    if (xml == nullptr)
        return 0;

    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary (*xml, state);
    lastError.clear();
    return installContainer (RackMode::patcher, list[index].name, state, 0, { -1.0f, -1.0f }, false, false, true);
}

void UltrapatcherProcessor::addContainer (RackMode nestedMode)
{
    juce::WeakReference<UltrapatcherProcessor> weak (this);

    juce::MessageManager::callAsync ([weak, nestedMode]
    {
        if (weak != nullptr)
            weak->doAddContainer (nestedMode);
    });
}

void UltrapatcherProcessor::doAddContainer (RackMode nestedMode)
{
    lastError.clear();
    installContainer (nestedMode, nestedMode == RackMode::rack ? "Rack" : "Patcher", {}, 0, { -1.0f, -1.0f },
                      false, true, true);
}

//==============================================================================
// Built-in nodes.
std::vector<NodeUid> UltrapatcherProcessor::getKeyboardNodes() const
{
    std::vector<NodeUid> found;

    for (const auto& n : nodes)
        if (n.builtIn == "keyboard")
            found.push_back (n.uid);

    return found;
}

NodeUid UltrapatcherProcessor::getKeyboardUid (int link) const
{
    if (link < 0)
        return 0;

    for (const auto uid : getKeyboardNodes())
        if (link == 0 || uid == (NodeUid) link)
            return uid;

    return 0;
}

std::shared_ptr<KeyboardBus> UltrapatcherProcessor::getKeyboardBus (int link) const
{
    if (const auto uid = getKeyboardUid (link))
        if (auto* k = dynamic_cast<KeyboardProcessor*> (getNodeProcessor (uid)))
            return k->bus;

    return panelBus;
}

NodeUid UltrapatcherProcessor::installBuiltIn (const juce::String& kind, int channels, const juce::MemoryBlock& state,
                                               NodeUid fixedUid, juce::Point<float> pos, bool bypassed, bool placeAsNew)
{
    std::unique_ptr<juce::AudioProcessor> processor;

    if (kind == "mixer")
        processor = std::make_unique<MixerProcessor> (channels == 1 ? 1 : MixerProcessor::kChannels);
    else if (kind == "keyboard")
        processor = std::make_unique<KeyboardProcessor>();
    else if (auto module = ModuleProcessor::create (kind))
        processor = std::move (module);
    else
        return 0;

    if (state.getSize() > 0)
        processor->setStateInformation (state.getData(), (int) state.getSize());

    juce::PluginDescription desc;
    desc.name = processor->getName();

    if (placeAsNew && mode == RackMode::rack)
        return installIntoChain (std::move (processor), desc, activeChainId);

    return installNode (std::move (processor), desc, fixedUid, pos, bypassed, placeAsNew);
}

void UltrapatcherProcessor::addBuiltIn (const juce::String& kind)
{
    juce::WeakReference<UltrapatcherProcessor> weak (this);

    juce::MessageManager::callAsync ([weak, kind]
    {
        if (weak == nullptr)
            return;

        weak->lastError.clear();

        // a rack chain has one signal path, so its mixer has one channel
        weak->installBuiltIn (kind, weak->mode == RackMode::rack ? 1 : MixerProcessor::kChannels,
                              {}, 0, { -1.0f, -1.0f }, false, true);
    });
}

//==============================================================================
// Presets and the modified mark.
void UltrapatcherProcessor::markDirty()
{
    if (restoring)
        return;

    dirty = true;
    ++changeCount;
    historyTouched = juce::Time::getMillisecondCounter();
    historyPending = true;
}

int UltrapatcherProcessor::nestedChangeSum() const
{
    int sum = 0;

    for (const auto& n : nodes)
        if (n.isContainer)
            if (auto* nested = dynamic_cast<UltrapatcherProcessor*> (n.graphNode->getProcessor()))
                sum += nested->changeCount.load() + nested->nestedChangeSum();

    return sum;
}

void UltrapatcherProcessor::markClean()
{
    dirty = false;
    cleanNestedSum = nestedChangeSum();
}

// A nested rack counts too: editing one marks the parent, even after the nested
// rack saved itself as its own preset.
bool UltrapatcherProcessor::isModified() const
{
    return dirty.load() || nestedChangeSum() != cleanNestedSum;
}

juce::File UltrapatcherProcessor::getPresetFolder() const
{
    return settings.presetFolder.isNotEmpty() ? juce::File (settings.presetFolder)
                                              : getSupportDirectory().getChildFile ("presets");
}

void UltrapatcherProcessor::setPresetFolder (const juce::File& folder)
{
    settings.presetFolder = folder == getSupportDirectory().getChildFile ("presets") ? juce::String()
                                                                                    : folder.getFullPathName();
    saveSettings();
    sendChangeMessage();
}

bool UltrapatcherProcessor::savePreset (const juce::File& file)
{
    const auto previousName = presetName;
    const auto previousFile = presetFile;
    const bool wasDirty = dirty.load();

    // The saved file should say it is unmodified, so clean first and undo on failure.
    presetName = file.getFileNameWithoutExtension();
    presetFile = file;
    markClean();

    file.getParentDirectory().createDirectory();
    juce::TemporaryFile temp (file);
    const auto xml = createStateXml();

    if (xml == nullptr || ! xml->writeTo (temp.getFile()) || ! temp.overwriteTargetFileWithTemporary())
    {
        presetName = previousName;
        presetFile = previousFile;
        dirty = wasDirty;
        setError ("Could not save " + file.getFileName());
        return false;
    }

    lastError.clear();
    sendChangeMessage();
    return true;
}

bool UltrapatcherProcessor::loadPreset (const juce::File& file)
{
    auto xml = juce::parseXML (file);

    if (xml == nullptr || ! xml->hasTagName ("Ultrapatcher"))
    {
        setError ("Could not read " + file.getFileName() + " as a preset");
        return false;
    }

    auto patch = parsePatch (*xml);
    patch.presetName = file.getFileNameWithoutExtension();
    patch.presetPath = file.getFullPathName();
    patch.modified = false;

    // knobs the preset does not mention start at zero rather than keeping the last preset's positions
    for (auto* p : pool)
        p->setValueNotifyingHost (0.0f);

    reportMissing = true;
    restorePatch (std::move (patch));
    return true;
}

void UltrapatcherProcessor::newPreset()
{
    restoring = true;
    clearPatch (true);

    for (auto* p : pool)
        p->setValueNotifyingHost (0.0f);

    presetName = juce::String();
    presetFile = juce::File();
    presetTheme = nullptr;
    ++presetThemeRevision;
    panel = PanelLayout();
    forgetHistory();
    restoring = false;
    markClean();
    resetBaseline();
    sendChangeMessage();
}

void UltrapatcherProcessor::setCurrentPresetFile (const juce::File& file)
{
    presetFile = file;

    if (file != juce::File())
        presetName = file.getFileNameWithoutExtension();

    sendChangeMessage();
}
