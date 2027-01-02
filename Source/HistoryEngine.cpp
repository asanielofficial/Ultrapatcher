#include "PluginProcessor.h"
#include "Modules.h"

//==============================================================================
// Undo and redo.
//
// The history holds the structure of the preset (nodes, cords, rack chains,
// mappings, modulators, panel) as XML without plugin state. Edits reach it through
// markDirty: once things have been quiet for a moment, the new state is compared
// with the last settled one and, if different, the old one becomes an undo step.
// Going back leaves hosted plugins alone when the same nodes exist, and only
// reloads them when an undo adds or removes a node.
namespace
{
    constexpr size_t kMaxSteps = 200;
    constexpr size_t kMaxChars = 64u * 1024u * 1024u;
    constexpr juce::uint32 kQuietMs = 450;

    juce::String toText (const juce::XmlElement& x)
    {
        return x.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
    }

    const juce::XmlElement* child (const juce::XmlElement& x, const char* name)
    {
        return x.getChildByName (name);
    }

    bool sectionDiffers (const juce::XmlElement& a, const juce::XmlElement& b, const char* name)
    {
        const auto* ea = child (a, name);
        const auto* eb = child (b, name);

        if (ea == nullptr || eb == nullptr)
            return ea != eb;

        return ! ea->isEquivalentTo (eb, true);
    }

    juce::String nodeLabel (const juce::XmlElement& node)
    {
        if (auto* plugin = node.getChildByName ("PLUGIN"))
            return plugin->getStringAttribute ("name", "plugin");

        const auto kind = node.getStringAttribute ("kind");

        if (kind == "mixer")      return "mixer";
        if (kind == "keyboard")   return "keyboard";

        if (const int t = ModuleProcessor::typeFromKind (kind); t >= 0)
            return ModuleProcessor::info ((ModuleProcessor::Type) t).name;
        if (kind == "container")  return node.getStringAttribute ("name", "container");
        if (kind == "master")     return "master";
        return "mixer strip";
    }

    const juce::XmlElement* findNodeXml (const juce::XmlElement& nodes, int uid)
    {
        for (auto* n : nodes.getChildWithTagNameIterator ("NODE"))
            if (n->getIntAttribute ("uid") == uid)
                return n;

        return nullptr;
    }
}

juce::String UltrapatcherProcessor::describeChange (const juce::XmlElement& before, const juce::XmlElement& after)
{
    const auto* nb = child (before, "NODES");
    const auto* na = child (after, "NODES");

    if (nb != nullptr && na != nullptr && sectionDiffers (before, after, "NODES"))
    {
        for (auto* n : na->getChildWithTagNameIterator ("NODE"))
            if (findNodeXml (*nb, n->getIntAttribute ("uid")) == nullptr)
                return "Add " + nodeLabel (*n);

        for (auto* n : nb->getChildWithTagNameIterator ("NODE"))
            if (findNodeXml (*na, n->getIntAttribute ("uid")) == nullptr)
                return "Remove " + nodeLabel (*n);

        for (auto* n : na->getChildWithTagNameIterator ("NODE"))
            if (auto* old = findNodeXml (*nb, n->getIntAttribute ("uid")))
                if (old->getBoolAttribute ("bypassed") != n->getBoolAttribute ("bypassed"))
                    return juce::String (n->getBoolAttribute ("bypassed") ? "Bypass " : "Enable ") + nodeLabel (*n);

        return "Move node";
    }

    if (before.getStringAttribute ("mode") != after.getStringAttribute ("mode"))
        return after.getStringAttribute ("mode") == "rack" ? "Switch to Rack" : "Switch to Patcher";

    if (sectionDiffers (before, after, "IO"))     return "Move node";

    if (sectionDiffers (before, after, "CORDS"))
    {
        const auto* cb = child (before, "CORDS");
        const auto* ca = child (after, "CORDS");
        const int countBefore = cb != nullptr ? cb->getNumChildElements() : 0;
        const int countAfter  = ca != nullptr ? ca->getNumChildElements() : 0;
        return countAfter > countBefore ? "Add cord" : countAfter < countBefore ? "Remove cord" : "Change cord";
    }

    if (sectionDiffers (before, after, "RACK"))        return "Edit rack";
    if (sectionDiffers (before, after, "SURFACE"))     return "Edit mappings";
    if (sectionDiffers (before, after, "MODULATORS"))  return "Edit modulator";
    if (sectionDiffers (before, after, "PANEL"))       return "Edit panel";
    return "Edit";
}

std::unique_ptr<juce::XmlElement> UltrapatcherProcessor::snapshotTree()
{
    auto x = createStateXml (false);
    x->removeAttribute ("modified");
    x->removeAttribute ("view");

    if (auto* surface = x->getChildByName ("SURFACE"))
        for (auto* k : surface->getChildIterator())
            k->removeAttribute ("value");   // knob positions are played, not edited

    return x;
}

void UltrapatcherProcessor::resetBaseline()
{
    baselineTree = snapshotTree();
    historyPending = false;
    pollModulators();
}

void UltrapatcherProcessor::forgetHistory()
{
    undoStack.clear();
    redoStack.clear();
    graveyard.clear();
    historyPending = false;
}

void UltrapatcherProcessor::pollModulators()
{
    std::vector<float> values;

    for (int i = 0; i < modCount.load(); ++i)
        for (auto* p : mods[(size_t) i]->getParameters())
            values.push_back (p->getValue());

    if (values == lastModValues)
        return;

    const bool first = lastModValues.empty();
    lastModValues = std::move (values);

    if (! first && ! restoring && ! historyApplying)
        markDirty();   // a modulator edit is an edit like any other
}

void UltrapatcherProcessor::settleHistory()
{
    historyPending = false;

    if (restoring || historyApplying)
        return;

    auto current = snapshotTree();

    if (baselineTree == nullptr)
    {
        baselineTree = std::move (current);
        return;
    }

    if (current->isEquivalentTo (baselineTree.get(), true))
        return;

    undoStack.push_back ({ describeChange (*baselineTree, *current), toText (*baselineTree) });
    redoStack.clear();
    baselineTree = std::move (current);

    size_t chars = 0;

    for (const auto& e : undoStack)
        chars += (size_t) e.xml.length();

    while (! undoStack.empty() && (undoStack.size() > kMaxSteps || chars > kMaxChars))
    {
        chars -= (size_t) undoStack.front().xml.length();
        undoStack.erase (undoStack.begin());
    }
}

bool UltrapatcherProcessor::canUndo()
{
    if (historyPending && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        settleHistory();   // not while a node or control is still being dragged

    return ! undoStack.empty();
}

juce::StringArray UltrapatcherProcessor::getUndoLabels()
{
    if (historyPending && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        settleHistory();   // not while a node or control is still being dragged

    juce::StringArray labels;

    for (auto it = undoStack.rbegin(); it != undoStack.rend(); ++it)
        labels.add (it->label);

    return labels;
}

bool UltrapatcherProcessor::canRedo()
{
    if (historyPending && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        settleHistory();   // not while a node or control is still being dragged

    return ! redoStack.empty();
}

juce::StringArray UltrapatcherProcessor::getRedoLabels()
{
    if (historyPending && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        settleHistory();   // not while a node or control is still being dragged

    juce::StringArray labels;

    for (auto it = redoStack.rbegin(); it != redoStack.rend(); ++it)
        labels.add (it->label);

    return labels;
}

void UltrapatcherProcessor::undoSteps (int count)
{
    settleHistory();

    if (historyApplying || restoring || baselineTree == nullptr)
        return;

    count = juce::jmin (count, (int) undoStack.size());

    if (count <= 0)
        return;

    for (int i = 0; i < count; ++i)
    {
        auto entry = std::move (undoStack.back());
        undoStack.pop_back();
        redoStack.push_back ({ entry.label, toText (*baselineTree) });
        baselineTree = juce::XmlDocument::parse (entry.xml);

        if (baselineTree == nullptr)   // cannot happen; the text came from toString
        {
            undoStack.clear();
            redoStack.clear();
            return;
        }
    }

    applyHistory (*baselineTree);
}

void UltrapatcherProcessor::redoSteps (int count)
{
    settleHistory();

    if (historyApplying || restoring || baselineTree == nullptr)
        return;

    count = juce::jmin (count, (int) redoStack.size());

    if (count <= 0)
        return;

    for (int i = 0; i < count; ++i)
    {
        auto entry = std::move (redoStack.back());
        redoStack.pop_back();
        undoStack.push_back ({ entry.label, toText (*baselineTree) });
        baselineTree = juce::XmlDocument::parse (entry.xml);

        if (baselineTree == nullptr)
        {
            undoStack.clear();
            redoStack.clear();
            return;
        }
    }

    applyHistory (*baselineTree);
}

// Make the live preset match a snapshot.
void UltrapatcherProcessor::applyHistory (const juce::XmlElement& xml)
{
    auto patch = parsePatch (xml);
    patch.modified = true;
    patch.panelView = panelViewActive;
    patch.scroll = patchScroll;
    patch.nextUid = (NodeUid) juce::jmax ((int) patch.nextUid, (int) nextUid);
    patch.nextChainId = juce::jmax (patch.nextChainId, nextChainId);
    patch.presetName = presetName;
    patch.presetPath = presetFile.getFullPathName();

    for (auto& k : patch.knobs)
        k.value = -1.0f;

    // The same nodes are already running: move, rewire and leave the plugins alone.
    bool sameNodes = patch.mode == mode && patch.nodes.size() == nodes.size();

    for (const auto& sn : patch.nodes)
    {
        if (! sameNodes)
            break;

        const auto* rec = findNode (sn.uid);
        sameNodes = rec != nullptr && rec->isStrip == sn.isStrip && rec->isMaster == sn.isMaster
                 && rec->isContainer == sn.isContainer && rec->builtIn == sn.builtIn
                 && rec->channels == sn.channels
                 && (sn.isStrip || sn.isContainer || sn.builtIn.isNotEmpty() || rec->desc.isDuplicateOf (sn.desc));
    }

    lastError.clear();

    if (! sameNodes)
    {
        // Nodes appear or go: remember what is running now, then rebuild with
        // every node's current state, so only the structure moves.
        for (const auto& n : nodes)
            n.graphNode->getProcessor()->getStateInformation (graveyard[n.uid]);

        for (auto& sn : patch.nodes)
            if (auto it = graveyard.find (sn.uid); it != graveyard.end())
                sn.state = it->second;

        while (graveyard.size() > 256)   // oldest first; ids only grow
            graveyard.erase (graveyard.begin());

        restorePatch (std::move (patch), true);
        return;
    }

    restoring = true;
    historyApplying = true;

    for (const auto& sn : patch.nodes)
    {
        auto* rec = findNode (sn.uid);

        if (sn.pos.x >= 0.0f || ! sn.isStrip)
            rec->pos = sn.pos;

        if (rec->bypassed != sn.bypassed)
        {
            rec->bypassed = sn.bypassed;
            rec->graphNode->setBypassed (sn.bypassed);
        }
    }

    inputPos = patch.inputPos;
    outputPos = patch.outputPos;

    const int keepPanelId = panel.nextId;
    panel = patch.panel;
    panel.nextId = juce::jmax (panel.nextId, keepPanelId);

    const int keepChain = activeChainId;
    beginStructureChange (0);
    clearMappings();
    clearCords();
    endStructureChange();

    nextChainId = patch.nextChainId;
    applyWiring (patch);

    if (std::any_of (chains.begin(), chains.end(), [keepChain] (const ChainRecord& c) { return c.id == keepChain; }))
        activeChainId = keepChain;

    patchChanged();
    restoring = false;
    dirty = true;
    ++changeCount;
    historyApplying = false;
    resetBaseline();
    sendChangeMessage();
}
