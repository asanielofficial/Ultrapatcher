#include "PluginProcessor.h"

//==============================================================================
// Rack mode.
//
// A rack is a list of chains. Each chain is a serial list of devices ending in
// a mixer strip, and chains run in parallel and sum at the Output. The rack is
// only a model: rebuildRackWiring() turns it into the same nodes and cords the
// Patcher uses, so mapping, learn, windows, latency compensation and state all
// work unchanged. Converting to Patcher mode just stops regenerating the cords.
UltrapatcherProcessor::ChainRecord* UltrapatcherProcessor::findChain (int chainId)
{
    for (auto& c : chains)
        if (c.id == chainId)
            return &c;

    return nullptr;
}

UltrapatcherProcessor::ChainRecord* UltrapatcherProcessor::chainOfDevice (NodeUid uid)
{
    for (auto& c : chains)
        if (std::find (c.devices.begin(), c.devices.end(), uid) != c.devices.end())
            return &c;

    return nullptr;
}

std::vector<ChainInfo> UltrapatcherProcessor::getChains() const
{
    std::vector<ChainInfo> list;

    for (const auto& c : chains)
        list.push_back ({ c.id, c.name, c.stripUid, c.devices });

    return list;
}

ChainStripProcessor* UltrapatcherProcessor::getChainStrip (int chainId) const
{
    for (const auto& c : chains)
        if (c.id == chainId)
            return dynamic_cast<ChainStripProcessor*> (getNodeProcessor (c.stripUid));

    return nullptr;
}

NodeUid UltrapatcherProcessor::getRackMasterUid() const
{
    for (const auto& n : nodes)
        if (n.isMaster)
            return n.uid;

    return 0;
}

ChainStripProcessor* UltrapatcherProcessor::getRackMaster() const
{
    return dynamic_cast<ChainStripProcessor*> (getNodeProcessor (getRackMasterUid()));
}

NodeUid UltrapatcherProcessor::installStrip (NodeUid fixedUid, const juce::MemoryBlock& state)
{
    auto strip = std::make_unique<ChainStripProcessor>();

    if (state.getSize() > 0)
        strip->setStateInformation (state.getData(), (int) state.getSize());

    juce::PluginDescription desc;
    desc.name = "Chain mixer";

    const auto uid = installNode (std::move (strip), desc, fixedUid, { -1.0f, -1.0f }, false, false);

    if (auto* rec = findNode (uid))
        rec->isStrip = true;

    return uid;
}

int UltrapatcherProcessor::addChain()
{
    if (mode != RackMode::rack)
        return 0;

    ChainRecord chain;
    chain.id = nextChainId++;
    chain.name = "Chain " + juce::String (chain.id);
    chain.stripUid = installStrip();

    chains.push_back (chain);
    activeChainId = chain.id;

    rebuildRackWiring();
    patchChanged();
    return chain.id;
}

void UltrapatcherProcessor::removeChain (int chainId)
{
    auto* chain = findChain (chainId);

    if (chain == nullptr)
        return;

    const auto devices = chain->devices;
    const auto strip = chain->stripUid;

    beginStructureChange (0);

    for (auto uid : devices)
        removeNodeCore (uid);

    removeNodeCore (strip);

    chains.erase (std::remove_if (chains.begin(), chains.end(),
                                  [chainId] (const ChainRecord& c) { return c.id == chainId; }),
                  chains.end());

    if (activeChainId == chainId)
        activeChainId = chains.empty() ? 0 : chains.back().id;

    rebuildRackWiring();
    endStructureChange();
    patchChanged();
}

void UltrapatcherProcessor::renameChain (int chainId, const juce::String& name)
{
    if (auto* chain = findChain (chainId))
    {
        markDirty();
        chain->name = name.trim().isNotEmpty() ? name.trim() : "Chain " + juce::String (chainId);
        sendChangeMessage();
    }
}

void UltrapatcherProcessor::moveDevice (NodeUid uid, int chainId, int index)
{
    if (mode != RackMode::rack)
        return;

    auto* from = chainOfDevice (uid);
    auto* to = findChain (chainId);

    if (from == nullptr || to == nullptr)
        return;

    from->devices.erase (std::remove (from->devices.begin(), from->devices.end(), uid), from->devices.end());
    to->devices.insert (to->devices.begin() + juce::jlimit (0, (int) to->devices.size(), index), uid);
    activeChainId = chainId;

    rebuildRackWiring();
    patchChanged();
}

NodeUid UltrapatcherProcessor::installIntoChain (std::unique_ptr<juce::AudioProcessor> processor,
                                                const juce::PluginDescription& desc, int chainId)
{
    if (findChain (chainId) == nullptr)
        chainId = chains.empty() ? addChain() : chains.back().id;

    const auto uid = installNode (std::move (processor), desc, 0, { -1.0f, -1.0f }, false, false);

    if (uid == 0)
        return 0;

    if (auto* chain = findChain (chainId))
        chain->devices.push_back (uid);

    activeChainId = chainId;
    rebuildRackWiring();
    patchChanged();
    return uid;
}

// Generates the cords for the whole rack.
//  - Audio runs Input, device, device, ..., mixer strip, Output, per chain.
//    An instrument (no audio input) replaces the audio before it, like an
//    Instrument Rack in Ableton or Bitwig.
//  - MIDI reaches every device that takes it and passes through MIDI effects.
//    The Input to Output MIDI thru is always kept.
void UltrapatcherProcessor::rebuildRackWiring()
{
    for (const auto& c : std::vector<Cord> (cords))
        removeCordInternal (c);

    addCordInternal ({ kInputUid, kOutputUid, true });

    // Every chain sums into the master. Racks saved before it existed get one.
    auto master = getRackMasterUid();

    if (master == 0)
    {
        master = installStrip();

        if (auto* rec = findNode (master))
        {
            rec->isMaster = true;
            rec->name = "Master";
        }
    }

    addCordInternal ({ master, kOutputUid, false });

    for (const auto& chain : chains)
    {
        NodeUid audioSrc = kInputUid, midiSrc = kInputUid;

        for (auto uid : chain.devices)
        {
            const bool audioIn = audioInputsOf (uid) > 0, audioOut = audioOutputsOf (uid) > 0;

            if (audioIn && audioOut)
            {
                addCordInternal ({ audioSrc, uid, false });
                audioSrc = uid;
            }
            else if (! audioIn && audioOut)
            {
                audioSrc = uid;
            }

            const bool midiIn = midiInOf (uid), midiOut = midiOutOf (uid);

            if (midiIn)
                addCordInternal ({ midiSrc, uid, true });

            if (midiIn && midiOut)
                midiSrc = uid;
        }

        addCordInternal ({ audioSrc, chain.stripUid, false });
        addCordInternal ({ chain.stripUid, master, false });

        if (midiSrc != kInputUid)
            addCordInternal ({ midiSrc, kOutputUid, true });
    }

    lastError.clear();
}

//==============================================================================
UltrapatcherProcessor::RackPlan UltrapatcherProcessor::planRack() const
{
    RackPlan plan;
    std::map<NodeUid, std::vector<NodeUid>> succ, pred;

    for (const auto& c : cords)
    {
        if (c.midi)
            continue;

        auto addOnce = [] (std::vector<NodeUid>& list, NodeUid uid) { if (std::find (list.begin(), list.end(), uid) == list.end()) list.push_back (uid); };
        addOnce (succ[c.src], c.dst);
        addOnce (pred[c.dst], c.src);
    }

    const auto isStrip = [this] (NodeUid uid) { const auto* r = findNode (uid); return r != nullptr && r->isStrip && ! r->isMaster; };
    const auto isMaster = [this] (NodeUid uid) { const auto* r = findNode (uid); return r != nullptr && r->isMaster; };
    const auto isMixer = [this] (NodeUid uid) { const auto* r = findNode (uid); return r != nullptr && r->builtIn == "mixer"; };
    const auto endsHere = [&] (NodeUid uid) { return uid == kOutputUid || isMaster (uid); };

    std::set<NodeUid> seen;
    std::vector<NodeUid> heads, midiOnly;

    for (auto uid : succ[kInputUid])
        if (uid != kOutputUid && ! isMaster (uid))
            heads.push_back (uid);

    for (const auto& n : nodes)
    {
        if (n.isMaster || n.isStrip)
            continue;

        if (audioInputsOf (n.uid) == 0 && audioOutputsOf (n.uid) == 0)
            midiOnly.push_back (n.uid);
        else if (pred[n.uid].empty() && audioOutputsOf (n.uid) > 0 && ! succ[n.uid].empty()
                 && std::find (heads.begin(), heads.end(), n.uid) == heads.end())
            heads.push_back (n.uid);   // an instrument with nothing feeding it
    }

    for (auto head : heads)
    {
        if (seen.count (head) > 0)
            continue;

        std::vector<NodeUid> run;
        NodeUid strip = 0;
        bool ok = false;
        auto cur = head;

        while (true)
        {
            if (isStrip (cur))                   { strip = cur; seen.insert (cur); ok = true; break; }
            if (endsHere (cur))                  { ok = true; break; }
            if (seen.count (cur) > 0)            break;

            const bool merges = pred[cur].size() > 1 && cur != head;
            const auto& next = succ[cur];

            if (merges && isMixer (cur) && std::all_of (next.begin(), next.end(), [&] (NodeUid n) { return endsHere (n) || isStrip (n); }))
            {
                seen.insert (cur);   // a mixer that only joins parallel runs: the rack's chains sum anyway
                ok = true;
                break;
            }

            if (merges)
                break;

            seen.insert (cur);
            run.push_back (cur);

            if (next.size() != 1)
                break;

            cur = next.front();
        }

        if (ok)
        {
            plan.chains.push_back (run);
            plan.strips.push_back (strip);
        }
        else
        {
            plan.unplaced.insert (plan.unplaced.end(), run.begin(), run.end());
        }
    }

    for (auto uid : midiOnly)
        if (seen.count (uid) == 0)
        {
            seen.insert (uid);

            if (plan.chains.empty())
            {
                plan.chains.push_back ({ uid });
                plan.strips.push_back (0);
            }
            else
            {
                plan.chains.front().insert (plan.chains.front().begin(), uid);   // MIDI sources lead the first chain
            }
        }

    for (const auto& n : nodes)
        if (! n.isMaster && ! n.isStrip && seen.count (n.uid) == 0
            && std::find (plan.unplaced.begin(), plan.unplaced.end(), n.uid) == plan.unplaced.end())
            plan.unplaced.push_back (n.uid);

    return plan;
}

// Patcher to Rack keeps every plugin: serial runs become chains (see planRack). Cords are
// regenerated from the chains, and mappings, the panel and plugin states are untouched.
void UltrapatcherProcessor::convertPatchToRack()
{
    const auto plan = planRack();

    for (const auto& c : std::vector<Cord> (cords))
        removeCordInternal (c);

    mode = RackMode::rack;
    chains.clear();
    std::set<NodeUid> claimed;

    for (size_t i = 0; i < plan.chains.size(); ++i)
    {
        ChainRecord chain;
        chain.id = nextChainId++;
        chain.devices = plan.chains[i];
        chain.name = "Chain " + juce::String (chain.id);

        if (plan.strips[i] != 0 && findNode (plan.strips[i]) != nullptr)
        {
            chain.stripUid = plan.strips[i];
            claimed.insert (chain.stripUid);

            if (auto* rec = findNode (chain.stripUid); rec != nullptr && rec->name.endsWith (" mixer") && rec->name.length() > 6)
                chain.name = rec->name.dropLastCharacters (6);
        }
        else
        {
            chain.stripUid = installStrip();
        }

        chains.push_back (chain);
    }

    if (! plan.unplaced.empty())
    {
        ChainRecord chain;
        chain.id = nextChainId++;
        chain.name = "Unplaced";
        chain.devices = plan.unplaced;
        chain.stripUid = installStrip();
        chains.push_back (chain);

        for (auto uid : plan.unplaced)
            setNodeBypassed (uid, true);
    }

    // mixers from an earlier rack that no chain uses any more
    beginStructureChange (0);

    for (const auto& n : std::vector<NodeRecord> (nodes))
        if (n.isStrip && ! n.isMaster && claimed.count (n.uid) == 0
            && std::none_of (chains.begin(), chains.end(), [&n] (const ChainRecord& c) { return c.stripUid == n.uid; }))
            removeNodeCore (n.uid);

    endStructureChange();

    if (chains.empty())
        addChain();

    activeChainId = chains.front().id;
    rebuildRackWiring();
    patchChanged();
}

void UltrapatcherProcessor::setMode (RackMode newMode)
{
    if (newMode == mode)
        return;

    if (newMode == RackMode::rack)
        convertPatchToRack();
    else
    {
        layoutRackAsPatch();
        mode = RackMode::patcher;
        chains.clear();
        activeChainId = 0;
        patchChanged();
    }
}

// Rack to Patcher is lossless: the nodes and cords are already there, so they
// only need positions, laid out one chain per row.
void UltrapatcherProcessor::layoutRackAsPatch()
{
    inputPos = { 24.0f, 40.0f };
    outputPos = { -1.0f, 40.0f };

    for (size_t i = 0; i < chains.size(); ++i)
    {
        const float y = 24.0f + 110.0f * (float) i;
        float x = 200.0f;

        for (auto uid : chains[i].devices)
        {
            setNodePosition (uid, { x, y });
            x += 170.0f;
        }

        setNodePosition (chains[i].stripUid, { x, y });

        if (auto* rec = findNode (chains[i].stripUid))
            rec->name = chains[i].name + " mixer";
    }

    if (const auto master = getRackMasterUid(); master != 0)
    {
        float right = 200.0f;

        for (const auto& chain : chains)
            right = juce::jmax (right, 200.0f + 170.0f * (float) (chain.devices.size() + 1));

        setNodePosition (master, { right, 40.0f });
        outputPos = { right + 170.0f, 40.0f };   // past the last mixer, not under it
    }
}

// Solo is rack-wide: while any strip is soloed, every other strip is muted.
void UltrapatcherProcessor::updateSoloSuppression()
{
    bool anySolo = false;

    for (const auto& n : nodes)
        if (n.isStrip && ! n.isMaster)
            if (auto* strip = dynamic_cast<ChainStripProcessor*> (n.graphNode->getProcessor()))
                anySolo = anySolo || strip->solo->get();

    for (const auto& n : nodes)
        if (n.isStrip && ! n.isMaster)
            if (auto* strip = dynamic_cast<ChainStripProcessor*> (n.graphNode->getProcessor()))
                strip->suppressed = anySolo && ! strip->solo->get();
}
