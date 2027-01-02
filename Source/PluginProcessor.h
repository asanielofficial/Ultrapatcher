#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_osc/juce_osc.h>
#include "Settings.h"
#include "ChainStrip.h"
#include "CpuMeter.h"
#include "ModulatorProcessor.h"
#include "PanelModel.h"
#include "AudioTap.h"
#include "BuiltIns.h"

class PoolParameter;

// Ids for patch nodes. 1 and 2 are the fixed Input and Output nodes.
using NodeUid = uint32_t;
constexpr NodeUid kInputUid = 1;
constexpr NodeUid kOutputUid = 2;
constexpr NodeUid kFirstPluginUid = 3;

// Modulators are not graph nodes, but their parameters are addressed like any
// node's, so a knob or another modulator can modulate them.
constexpr NodeUid kModUidBase = 1000000;

// What the canvas needs to draw one node.
struct PatchNodeInfo
{
    int latency = 0;          // samples this node delays the sound by
    float cpu = -1.0f;        // share of the block time this node used (modules and nested patches); below 0 when not measured
    NodeUid uid = 0;
    juce::String name, subtitle;
    bool isIO = false, bypassed = false;
    juce::Point<float> pos;
    int audioIns = 0, audioOuts = 0;
    bool acceptsMidi = false, producesMidi = false;
    int inputPorts = 1;       // stereo audio inputs: the mixer's, or a plugin's sidechain buses
    int outputPorts = 1;      // stereo audio outputs: more than one on multi-out plugins
    bool missing = false;         // the plugin is not installed here; a pass-through stands in
    bool growingInputs = false;   // mixer: shows the ports in use plus one spare
    bool isContainer = false;     // a nested patch or rack
};

// A cable from one node's output to another node's input. Audio cords carry
// the stereo pair (like the Grid's stereo signals); MIDI cords carry notes and
// control messages.
struct Cord
{
    NodeUid src = 0, dst = 0;
    bool midi = false;
    int port = 0;   // which stereo input of the destination (mixer channels, sidechains)
    int srcPort = 0;   // which stereo output of the source (multi-out plugins)

    bool operator== (const Cord& o) const noexcept
    { return src == o.src && dst == o.dst && midi == o.midi && port == o.port && srcPort == o.srcPort; }
};

// One parameter a knob drives. The knob's 0..1 maps to rangeMin..rangeMax,
// so a reversed range (min > max) inverts the control.
struct MapTarget
{
    NodeUid uid = 0;
    int paramIndex = -1;
    juce::String nodeName, paramName;
    float rangeMin = 0.0f, rangeMax = 1.0f;
    float curve = 0.0f;   // -1..1: 0 is straight, above 0 starts slowly, below 0 starts quickly
};

// What the rack view needs to draw one chain.
struct ChainInfo
{
    int id = 0;
    juce::String name;
    NodeUid stripUid = 0;
    std::vector<NodeUid> devices;   // in signal order
};

// Patcher mode: any number of hosted plugins wired with cords. Eight Surface
// knobs (out of a pool of 128 DAW parameters) can each drive many hosted
// parameters, each with its own range. Learn mode maps by touch.
// Rack mode: the same plugins arranged as parallel chains of serial devices,
// each chain ending in a mixer strip (volume, pan, mute, solo). The rack
// generates the cords itself. Converting to Patcher mode keeps the graph.
enum class RackMode { patcher, rack };

class UltrapatcherProcessor : public juce::AudioProcessor,
                              public juce::ChangeBroadcaster,
                              private juce::Timer,
                              private juce::OSCReceiver::Listener<juce::OSCReceiver::MessageLoopCallback>
{
public:
    // Macros: the first kPoolSize are parameters the host can automate; the rest work everywhere inside the
    // plugin but are not shown to the host. Modulators likewise start at kMods and can be added up to kMaxMods.
    static constexpr int kPoolSize = 128;     // macros the host can automate
    static constexpr int kMaxMacros = 1024;   // every macro, host-automatable or not
    static constexpr int kKnobs = 8;          // macros shown to begin with
    static constexpr int kMods = 8;           // modulators shown to begin with
    static constexpr int kMaxMods = 256;
    static constexpr int kTotalSlots = kMaxMacros + kMaxMods;   // macros first, then modulators
    static constexpr int modSlot (int modulator) { return kMaxMacros + modulator; }
    static constexpr bool isMacroSlot (int slot) { return slot >= 0 && slot < kMaxMacros; }
    static constexpr bool isModSlot (int slot) { return slot >= kMaxMacros && slot < kTotalSlots; }
    static constexpr int modIndexOf (int slot) { return slot - kMaxMacros; }

    // A panel control can also be bound to one parameter of a modulator (rate, shape, ...).
    static constexpr int kModParamBase = kTotalSlots, kModParamsEach = 24, kLegacyParams = 16;
    static constexpr int modParamSlot (int modulator, int param) { return kModParamBase + modulator * kModParamsEach + param; }
    static constexpr bool isModParamSlot (int slot) { return slot >= kModParamBase; }
    static constexpr int modOfParamSlot (int slot) { return (slot - kModParamBase) / kModParamsEach; }
    static constexpr int paramOfParamSlot (int slot) { return (slot - kModParamBase) % kModParamsEach; }

    // Slots in saved files keep the numbering of the first versions (macros 0-127, modulators 128-135, their
    // parameters from 1000) and put the newer ones above it, so old files open unchanged.
    static int slotToStored (int slot)
    {
        if (isMacroSlot (slot))   return slot < kPoolSize ? slot : 10000 + (slot - kPoolSize);
        if (isModSlot (slot))     { const int m = modIndexOf (slot); return m < 8 ? 128 + m : 30000 + (m - 8); }
        if (isModParamSlot (slot)) { const int m = modOfParamSlot (slot), p = paramOfParamSlot (slot); if (p >= kLegacyParams) return 100000 + m * 8 + (p - kLegacyParams); return m < 8 ? 1000 + m * kLegacyParams + p : 50000 + (m - 8) * kLegacyParams + p; }
        return slot;
    }

    static int slotFromStored (int stored)
    {
        if (stored < 0)        return stored;
        if (stored < kPoolSize) return stored;
        if (stored < 136)      return modSlot (stored - 128);
        if (stored >= 1000 && stored < 1000 + 8 * kLegacyParams) return modParamSlot ((stored - 1000) / kLegacyParams, (stored - 1000) % kLegacyParams);
        if (stored >= 100000 && stored < 100000 + kMaxMods * 8) return modParamSlot ((stored - 100000) / 8, kLegacyParams + (stored - 100000) % 8);
        if (stored >= 10000 && stored < 10000 + (kMaxMacros - kPoolSize)) return kPoolSize + (stored - 10000);
        if (stored >= 30000 && stored < 30000 + (kMaxMods - 8)) return modSlot (8 + (stored - 30000));
        if (stored >= 50000 && stored < 50000 + (kMaxMods - 8) * kLegacyParams) { const int o = stored - 50000; return modParamSlot (8 + o / kLegacyParams, o % kLegacyParams); }
        return -1;
    }

    // A module node can have more than one stereo input and output (pairs of channels).
    explicit UltrapatcherProcessor (int inputPairs = 1, int outputPairs = 1);
    ~UltrapatcherProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Ultrapatcher"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    // Patch. Message thread, except where noted.
    juce::Array<PatchNodeInfo> getPatchNodes() const;   // Input, Output, then plugins
    std::vector<Cord> getCords() const { return cords; }
    int getPatchGeneration() const { return patchGeneration.load(); }

    void addPlugin (const juce::PluginDescription&, const juce::MemoryBlock& state = {}); // any thread
    void loadPluginFromFile (const juce::File&);                                          // any thread
    void removeNode (NodeUid);
    void addContainer (RackMode);   // a new nested rack or patch, as a node (any thread)
    void addBuiltIn (const juce::String& kind);   // "mixer" or "keyboard" (any thread)

    // What the panel's keyboards play. It joins the MIDI coming in.
    std::shared_ptr<KeyboardBus> panelBus = std::make_shared<KeyboardBus>();
    juce::MidiKeyboardState& panelKeys = panelBus->keys;

    // A panel keyboard's link: 0 follows the first keyboard node, a node's id
    // follows that one, and -1 (or a node that is gone) plays on its own.
    NodeUid getKeyboardUid (int link) const;
    std::shared_ptr<KeyboardBus> getKeyboardBus (int link) const;
    std::vector<NodeUid> getKeyboardNodes() const;
    // A cord that would close a loop is refused unless allowFeedback is set (the UI asks the person first).
    // Loops work through a hidden one-block delay, so the signal comes back a moment later.
    bool addCord (const Cord&, bool allowFeedback = false);
    bool cordWouldLoop (const Cord&) const;
    bool isFeedbackCord (const Cord&) const;
    void removeCord (const Cord&);
    bool insertNodeOnCord (NodeUid, const Cord&);
    void setNodeBypassed (NodeUid, bool);
    void setNodePosition (NodeUid, juce::Point<float>);

    // Copies nodes with their settings. In a patch each copy is wired in series straight after its
    // original (the original's outgoing cords now leave the copy); in a rack it joins the chain
    // right after the original. `where` gives each copy's position in a patch (x < 0: beside the
    // original). With `keepMappings` the macros and modulators that move an original's parameters move
    // the copy's too. `done` receives the copies' ids, in the same order (0 for one that could not be made).
    void duplicateNodes (std::vector<NodeUid> originals, std::vector<juce::Point<float>> where,
                         std::function<void (std::vector<NodeUid>)> done = {}, bool keepMappings = false);

    // Turns the chosen nodes into one Patcher node: they and the cords between them move inside, the
    // cords that crossed the edge now reach the new node, and macros mapped to them are dropped.
    // Returns the new node, or 0 when nothing could be grouped (patcher mode only).
    bool isContainerNode (NodeUid uid) const { auto* r = findNode (uid); return r != nullptr && r->isContainer; }
    NodeUid groupRackDevices (std::vector<NodeUid> devices, const juce::String& name);   // rack mode: devices of one chain become one nested patch device
    NodeUid groupNodes (std::vector<NodeUid>, const juce::String& name = "Module");

    // The reverse: the module's nodes and cords come back into this patch, and macros that went through
    // the module point at the nodes again. The patch reloads. Returns false when it is not a module.
    bool ungroupNode (NodeUid);

    // How many stereo inputs and outputs a module node has (1 to 4 each).
    bool setModulePorts (NodeUid, int inputPairs, int outputPairs);
    int getInputPairs() const { return inPairs; }
    int getOutputPairs() const { return outPairs; }

    // Saved modules: a group kept in the data folder to drop into any patch.
    juce::File getModulesFolder() const { return getDataFolder().getChildFile ("modules"); }
    bool saveNodeAsModule (NodeUid, const juce::String& name);
    NodeUid addSavedModule (const juce::File&);
    NodeUid addFactoryModule (int index);   // one of ModuleProcessor::composites

    juce::AudioProcessor* getNodeProcessor (NodeUid) const;  // null for Input/Output
    juce::String getNodeName (NodeUid) const;

    // True while nodes are about to be removed. Editors holding a node's
    // plugin window must destroy it when they see this. A uid of 0 means all.
    bool isStructureChanging() const { return structureChanging.load(); }
    NodeUid getChangingUid() const { return changingUid.load(); }
    juce::String getLastError() const { return lastError; }

    //==========================================================================
    // Modes and racks (message thread).
    RackMode getMode() const { return mode; }
    void setMode (RackMode);      // both directions keep the plugins; see planRack

    // How a patch would become a rack: each serial run of plugins between the Input and the Output
    // is a chain (parallel runs are separate chains). Nodes that cannot be arranged that way
    // (forks, merges into more plugins, nodes with no route) go bypassed into an "Unplaced" chain.
    struct RackPlan { std::vector<std::vector<NodeUid>> chains; std::vector<NodeUid> strips; std::vector<NodeUid> unplaced; };
    RackPlan planRack() const;

    std::vector<ChainInfo> getChains() const;
    int addChain();                                   // returns the new chain's id
    void removeChain (int chainId);
    void renameChain (int chainId, const juce::String&);
    void moveDevice (NodeUid, int chainId, int index);  // index counts devices left in the chain
    void setActiveChain (int chainId) { activeChainId = chainId; }
    int getActiveChain() const { return activeChainId; }
    ChainStripProcessor* getChainStrip (int chainId) const;
    void updateSoloSuppression();                     // also runs on the 30 Hz timer
    ChainStripProcessor* getRackMaster() const;       // the strip every chain sums into
    NodeUid getRackMasterUid() const;

    //==========================================================================
    // Knob mappings.
    juce::RangedAudioParameter* getPoolParameter (int slot) const;   // knob slots only
    juce::RangedAudioParameter* getPanelParameter (int slot) const;  // a knob, or a modulator's parameter (modParamSlot)
    juce::String getPanelParameterName (int slot) const;             // "Mod 2 Rate"
    static int modParamCount() { return 8; }
    std::vector<MapTarget> getSlotTargets (int slot) const;
    juce::String getSlotDisplayName (int slot) const;   // a knob's own name, or empty
    juce::String getSourceName (int slot) const;        // always something to show: "Macro 3", "Mod 2 LFO"

    // Modulators (message thread, except output).
    ModulatorProcessor* getModulator (int index) const;
    int getNumModulators() const { return modCount.load(); }   // created so far, shown or not

    // The strips at the top show the first eight macros and modulators plus any that were added with the + button.
    std::vector<int> getShownMacros() const;       // macro slots
    std::vector<int> getShownModulators() const;   // modulator indices
    int addMacro();            // shows the next free macro; returns its slot, or -1
    int addModulator();        // shows the next free modulator; returns its index, or -1
    struct SlotUse { int mappings = 0, widgets = 0, links = 0; bool any() const { return mappings + widgets + links > 0; } };
    SlotUse getSlotUse (int slot) const;
    void removeMacro (int slot);          // slots from 8 up: clears everything that used it, then hides it
    void removeModulator (int index);     // indices from 8 up

    // Every source mapped to one parameter, for the parameter browser's rings.
    struct ParamMapping { int slot = 0; int targetIndex = 0; float rangeMin = 0.0f, rangeMax = 1.0f; float curve = 0.0f; };
    std::vector<ParamMapping> getMappingsForParam (NodeUid, int paramIndex) const;
    void clearMappingsForParam (NodeUid, int paramIndex);
    void setSlotCustomName (int slot, const juce::String&);

    // A stepped knob has this many positions (0 turns smoothly); its targets
    // snap to them too, whatever moves the knob.
    int getSlotSteps (int slot) const;
    juce::String getSlotStepNames (int slot) const;
    void setSlotSteps (int slot, int steps, const juce::String& names);
    IconSpec getSlotIcon (int slot) const;
    void setSlotIcon (int slot, const IconSpec&);
    MacroLook getSlotLook (int slot) const;
    void setSlotLook (int slot, const MacroLook&);

    // The latest audio for the panel's visualizers. They count themselves in, so
    // nothing is copied while none are open.
    AudioTap inputTap, outputTap;
    std::atomic<int> tapUsers { 0 };
    double getTapSampleRate() const { return currentSampleRate; }
    // A modulator starts with a narrow swing around the parameter's value; fullRange (Ctrl held) covers 0 to 100% instead.
    bool addTarget (int slot, NodeUid, int paramIndex, bool fullRange = false);
    void removeTarget (int slot, int targetIndex);
    void setTargetRange (int slot, int targetIndex, float rangeMin, float rangeMax);
    void setTargetCurve (int slot, int targetIndex, float curve);

    // Modulator housekeeping: name, colour, copy to the next free modulator, swap two (assignments follow).
    juce::Colour getSourceColour (int slot) const;
    void setModulatorName (int index, const juce::String& name);
    void setModulatorColour (int index, juce::uint32 argb);
    int duplicateModulator (int index);                 // the index of the copy, or -1 when none is free
    void swapModulators (int a, int b);
    void clearSlot (int slot);

    //==========================================================================
    // The front panel (message thread). Widgets are bound to sources by slot.
    PanelLayout getPanel() const { return panel; }
    int addWidget (PanelWidget);                       // returns the new id; the id field is ignored
    void updateWidget (const PanelWidget&);            // by id
    void setWidgetBounds (int id, juce::Rectangle<int>);   // quiet: no broadcast, for dragging
    void setWidgetGuiAspect (int id, float aspect, juce::Rectangle<int>);   // quiet: a measured plugin window shape and the box that follows it
    void removeWidget (int id);
    int duplicateWidget (int id);                      // returns the copy's id, or 0
    void reorderWidget (int id, bool toFront);
    void moveWidgetBy (int id, int steps);   // one step toward the front is +1

    void setPanelHideLabels (bool);
    void setPanelLinks (std::vector<PanelLink>);
    bool panelUsesKnob (int slot) const;
    void setPanelSize (int width, int height);
    void setPanelBackground (juce::uint32 colour, const juce::String& image, int fit);
    void setPanelGradient (juce::uint32 colour2, int direction);
    void setPanelGuides (std::vector<int> x, std::vector<int> y);

    // MIDI learn: a controller message (CC or note) drives a macro. Mapped CCs are used up; notes also go on to the patch.
    struct MidiBinding
    {
        int slot = 0;
        int kind = 0;               // 0 CC, 1 note
        int channel = 0;            // 0 any, else 1-16
        int number = 0;
        float low = 0.0f, high = 1.0f;
        int mode = 0;               // 0 absolute, 1 relative (offset binary), 2 toggle, 3 momentary
        bool invert = false;
    };

    std::vector<MidiBinding> getMidiBindings() const;
    void setMidiBinding (const MidiBinding&);            // one binding per macro
    void removeMidiBinding (int slot);
    void startMidiLearn (int slot) { learnSlot = slot; sendChangeMessage(); }
    void stopMidiLearn() { learnSlot = -1; sendChangeMessage(); }
    int getMidiLearnSlot() const { return learnSlot.load(); }
    juce::String describeMidi (const MidiBinding&) const;
    juce::String getLastMidiText() const { const juce::SpinLock::ScopedLockType l (midiLock); return lastMidiText; }
    void setGroupName (int group, const juce::String& name);

    // Pages: a panel can have several, switched with the tabs or a button. The page being shown is not saved.
    int getPanelPage() const { return juce::jlimit (0, panel.pageCount() - 1, panelPage); }
    void setPanelPage (int page);
    int addPanelPage();
    void removePanelPage (int page);
    void renamePanelPage (int page, const juce::String& name);
    void movePanelPage (int page, int by);
    void setPanelPageBackground (int page, juce::uint32 argb);
    juce::String getPanelPageName (int page) const { return juce::isPositiveAndBelow (page, (int) panel.pages.size()) && panel.pages[(size_t) page].name.isNotEmpty() ? panel.pages[(size_t) page].name : "Page " + juce::String (page + 1); }

    // Undo and redo: one history for the whole preset (patch, rack, mappings,
    // modulators and the panel). Edits are noticed through markDirty and settle into
    // one step after a short quiet moment, so a drag is one step. Plugin parameters
    // and macro knob positions are performances, not edits, and are not in it.
    bool canUndo();
    bool canRedo();
    void undo()  { undoSteps (1); }
    void redo()  { redoSteps (1); }
    void undoSteps (int count);
    void redoSteps (int count);
    juce::StringArray getUndoLabels();         // newest first
    juce::StringArray getRedoLabels();   // the next redo first

    // Kept so the panel code reads as before; history is automatic now.
    void rememberPanel (const juce::String& = {}) {}
    bool canUndoPanel() { return canUndo(); }
    bool canRedoPanel() { return canRedo(); }
    void undoPanel() { undo(); }
    void redoPanel() { redo(); }

    float getSourceValue (int slot) const;             // a knob's position or a modulator's output
    int findFreeKnobSlot() const;                      // a knob with no mappings and no widget, or -1

    // Binding by dropping a parameter. On empty panel space this makes a knob
    // widget on a free knob mapped to the parameter. On a widget it adds the
    // parameter to that widget's knob (giving it one if it had none).
    int bindParamToNewWidget (NodeUid, int paramIndex, juce::Point<int> position);   // widget id, or 0
    bool bindParamToWidget (int widgetId, NodeUid, int paramIndex);

    // Where the patch canvas was scrolled to; saved with the patch.
    // The theme this preset carries, as the editor writes it (a THEME element); empty when it has none.
    std::shared_ptr<const juce::XmlElement> getPresetTheme() const { return presetTheme; }
    void setPresetTheme (std::shared_ptr<const juce::XmlElement> t) { presetTheme = std::move (t); }
    int getPresetThemeRevision() const { return presetThemeRevision.load(); }   // bumps when loading a preset sets it
    // Records what the plugin outputs to a 24-bit WAV file, in real time. Stops by itself when the plugin is closed.
    bool startRecording (const juce::File&);
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    juce::File getRecordingFile() const { return recFile; }
    // A/B snapshots: keep two complete states of the patch and flip between them to compare.
    void captureSnapshot (int which);                // 0 = A, 1 = B
    void recallSnapshot (int which);
    bool hasSnapshot (int which) const { return snapshots[(size_t) which] != nullptr; }
    // Sizes of node windows, kept with the patch so they come back after a restart (uid -> width, height).
    std::map<NodeUid, juce::Point<int>> nodeWindowSizes;
    juce::Point<int> getPatchScroll() const { return patchScroll; }
    void setPatchScroll (juce::Point<int> p) { patchScroll = p; }
    int getPatchScrollRevision() const { return patchScrollRevision.load(); }   // bumps when a patch sets it
    bool isPanelViewActive() const { return panelViewActive; }
    void setPanelViewActive (bool active) { panelViewActive = active; }

    //==========================================================================
    // Presets. A preset is the whole instance: the patch or rack, nested racks,
    // mappings, modulators and every plugin's state, in a .upatch file.
    static constexpr const char* presetExtension = ".upatch";

    juce::File getPresetFolder() const;
    void setPresetFolder (const juce::File&);
    juce::String getPresetName() const { return presetName; }
    juce::File getPresetFile() const { return presetFile; }

    void setCurrentPresetFile (const juce::File&);   // after a rename or delete; an empty file keeps the name
    bool savePreset (const juce::File&);   // writes the file, makes it the current preset, clears the modified mark
    bool loadPreset (const juce::File&);   // plugins load asynchronously

    // Sharing: a bundle is one file holding the preset, the theme it uses if that is a custom one, and
    // a list of the plugins it needs.
    bool exportBundle (const juce::File& destination, juce::String& error);
    juce::File importBundle (const juce::File& bundle, juce::String& error);   // unpacks, then opens the preset
    juce::PluginDescription resolvePlugin (const juce::PluginDescription&) const;   // the same plugin as installed here, if it is
    std::vector<juce::PluginDescription> getMissingPlugins() const { return missingPlugins; }
    int getMissingRevision() const { return missingRevision.load(); }   // bumps when opening a preset finds plugins that are not installed
    void newPreset();                      // an empty patch and fresh modulators

    // True once the user has edited anything since the last save or load:
    // touching a control (including in a plugin's own window), or changing
    // the patch, mappings or names. Modulator motion does not count.
    bool isModified() const;
    void markDirty();

    //==========================================================================
    // Plugin scanning (background thread).
    void startScan (bool customFoldersOnly = false);
    bool isScanning() const { return scanning.load(); }

    // Settings (message thread). Changes are saved immediately.
    juce::StringArray getScanFolders() const { return settings.scanFolders; }
    void addScanFolder (const juce::File&);
    void removeScanFolder (int index);
    bool isWindowAlwaysOnTop() const { return settings.windowAlwaysOnTop; }
    void setWindowAlwaysOnTop (bool);
    bool isParameterStripShown() const { return settings.parameterStrip; }
    bool isMidiFeedback() const { return settings.midiFeedback; }
    void setMidiFeedback (bool on);
    int getOscPort() const { return settings.oscPort; }
    bool setOscPort (int port);               // false when the port could not be opened
    void startOscFromSettings();              // the top-level plugin only: nested patches never listen
    juce::String getLastOscText() const { return lastOscText; }
    bool isCardParamsShown() const { return settings.cardParams; }
    void setCardParamsShown (bool);
    bool isCpuShown() const { return settings.showCpu; }
    void setCpuShown (bool);
    const CpuMeter& getCpuMeter() const { return cpuMeter; }
    void setParameterStripShown (bool);
    bool getCheckUpdates() const { return settings.checkUpdates; }
    void setCheckUpdates (bool);
    juce::String getSkippedVersion() const { return settings.skippedVersion; }
    void setSkippedVersion (const juce::String&);
    juce::File getDataFolder() const { return getSupportDirectory(); }
    juce::File getUiFile() const     { return getSupportDirectory().getChildFile ("ui.settings"); }
    juce::File getThemeFolder() const { return getSupportDirectory().getChildFile ("themes"); }
    juce::File getIconFolder() const { return getSupportDirectory().getChildFile ("icons"); }
    // The theme has its own file, so instances saving other settings never overwrite it.
    juce::File getThemeFile() const { return getSupportDirectory().getChildFile ("theme.settings"); }

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;

private:
    using Node = juce::AudioProcessorGraph::Node;
    using Conn = juce::AudioProcessorGraph::Connection;

    class ScanThread;

    struct NodeRecord
    {
        NodeUid uid = 0;
        Node::Ptr graphNode;
        juce::PluginDescription desc;
        juce::String name;
        bool bypassed = false;
        bool isStrip = false;   // a rack chain's mixer, not a hosted plugin
        bool isContainer = false;   // a nested Ultrapatcher (a rack or a patch used as a node)
        bool isMaster = false;      // the rack's master strip (also a strip)
        bool missing = false;       // the plugin is not installed: a pass-through stands in for it
        juce::String builtIn;       // "mixer" or "keyboard"
        int channels = 0;           // of a built-in mixer
        juce::Point<float> pos;
    };

    struct ChainRecord
    {
        int id = 0;
        juce::String name;
        NodeUid stripUid = 0;
        std::vector<NodeUid> devices;
    };

    // A patch as stored in the project, before plugins are loaded.
    struct SavedNode { NodeUid uid = 0; juce::PluginDescription desc; juce::MemoryBlock state; bool bypassed = false; bool isStrip = false; bool isContainer = false; juce::Point<float> pos;
                       bool isMaster = false; juce::String builtIn; int channels = 0; };
    struct SavedChain { int id = 0; juce::String name; NodeUid stripUid = 0; std::vector<NodeUid> devices; };
    struct SavedKnob { int slot = 0; juce::String name; float value = -1.0f; std::vector<MapTarget> targets;
                       int steps = 0; juce::String stepNames; IconSpec icon; MacroLook look; };   // value < 0: not saved
    struct SavedPatch
    {
        std::vector<MidiBinding> midi;
        std::vector<SavedNode> nodes;
        std::vector<Cord> cords;
        std::vector<SavedKnob> knobs;
        juce::Point<float> inputPos { 24.0f, 40.0f }, outputPos { -1.0f, 40.0f };   // x < 0: right-aligned
        NodeUid nextUid = kFirstPluginUid;
        bool migrated = false;  // saved by an older version: wire automatically
        RackMode mode = RackMode::patcher;
        std::vector<SavedChain> chains;
        int nextChainId = 1;
        std::vector<std::pair<int, juce::MemoryBlock>> mods;   // modulator index and state
        int modCount = kMods;                                  // modulators saved (shown or not)
        std::vector<int> shownMacros, shownMods;               // those past the first eight that the strips show
        juce::String presetName, presetPath;
        bool modified = false;
        PanelLayout panel;
        bool panelView = false;
        juce::Point<int> scroll;
        juce::String windowSizes;
        std::shared_ptr<const juce::XmlElement> theme;
    };
    struct RestoreJob;

    // Live mapping state, shared with the audio thread under mappingLock.
    struct LiveTarget { juce::AudioProcessorParameter* param = nullptr; float rangeMin = 0.0f, rangeMax = 1.0f, curve = 0.0f; };
    struct SlotState
    {
        std::vector<LiveTarget> targets;
        bool twoWay = false;           // one identity target: hosted changes flow back to the knob
        int steps = 0;
        float lastPoolApplied = 0.0f;
        float lastHostedSeen = 0.0f;
    };
    struct KnobMeta { juce::String customName; std::vector<MapTarget> targets; std::vector<MapTarget> orphans; int steps = 0; juce::String stepNames; IconSpec icon; MacroLook look; };

    // patch (patch.cpp)
    NodeRecord* findNode (NodeUid);
    const NodeRecord* findNode (NodeUid) const;
    int audioInputsOf (NodeUid) const;
    int audioOutputsOf (NodeUid) const;
    bool midiInOf (NodeUid) const;
    bool midiOutOf (NodeUid) const;
    juce::AudioProcessorGraph::NodeID graphIdFor (NodeUid, bool midi) const;
    std::vector<Conn> connectionsFor (const Cord&) const;
    bool cordIsValid (const Cord&, juce::String& why, bool allowFeedback = false) const;
    bool addCordInternal (const Cord&, bool allowFeedback = false);
    bool closesLoop (const Cord&) const;   // would this cord lead back into its own source through ordinary cords
    void removeFeedbackLink (const Cord&);
    struct FeedbackLink { Cord cord; juce::AudioProcessorGraph::NodeID sink, source; };
    std::vector<FeedbackLink> feedbackLinks;
    static void enableAllBuses (juce::AudioProcessor&);
    void removeCordInternal (const Cord&);
    NodeUid installNode (std::unique_ptr<juce::AudioProcessor>, const juce::PluginDescription&,
                         NodeUid fixedUid, juce::Point<float> pos, bool bypassed, bool autoWire);
    void autoWireNode (NodeUid);
    void doAddPlugin (const juce::PluginDescription&, const juce::MemoryBlock&);
    void convertPatchToRack();
    void duplicateOne (NodeUid, juce::Point<float>, bool keepMappings, std::function<void (NodeUid)>);
    void copyMappings (NodeUid original, NodeUid copy);
    void wireCopyAfter (NodeUid original, NodeUid copy);
    void doLoadFromFile (const juce::File&);
    void clearPatch (bool addDefaultCords);
    void restorePatch (SavedPatch, bool fromHistory = false);
    void clearMappings();
    void clearCords();
    void applyWiring (SavedPatch&);
    void finishRestore (SavedPatch&, std::map<NodeUid, std::unique_ptr<juce::AudioPluginInstance>>&);
    static SavedPatch parsePatch (const juce::XmlElement&);
    void patchChanged (bool userEdit = true);   // false: an automatic rebuild, not something to save
    std::unique_ptr<juce::XmlElement> createStateXml (bool withStates = true);
    int nestedChangeSum() const;
    void markClean();
    void beginStructureChange (NodeUid);
    void endStructureChange();
    void setError (const juce::String&);
    void createDefaultCords();
    void removeNodeCore (NodeUid);

    // rack (RackEngine.cpp)
    ChainRecord* findChain (int chainId);
    ChainRecord* chainOfDevice (NodeUid);
    NodeUid installStrip (NodeUid fixedUid = 0, const juce::MemoryBlock& state = {});
    NodeUid installBuiltIn (const juce::String& kind, int channels, const juce::MemoryBlock& state, NodeUid fixedUid,
                            juce::Point<float> pos, bool bypassed, bool placeAsNew);
    NodeUid installIntoChain (std::unique_ptr<juce::AudioProcessor>, const juce::PluginDescription&, int chainId);

    // nesting (PatchEngine.cpp)
    void doAddContainer (RackMode);
    NodeUid installContainer (RackMode, const juce::String& name, const juce::MemoryBlock& state, NodeUid fixedUid,
                              juce::Point<float> pos, bool bypassed, bool placeInChain, bool autoWire);
    void markContainer (NodeUid);
    void rebuildRackWiring();
    void layoutRackAsPatch();

    // mapping (mapping.cpp)
    void rebuildSlot (int slot);
    void refreshSlotName (int slot);
    void dropTargetsForNode (NodeUid);
    void applyPoolToHosted();
    void timerCallback() override;
    void advanceModulators (const juce::AudioBuffer<float>&);
    void resetModulators();

    // scanning & settings (PluginProcessor.cpp)
    void scanFinished();
    void savePluginList();
    void saveSettings();
    juce::File getSupportDirectory() const;

    UltrapatcherSettings settings;

    // Watches processors for two things. A node that reports new latency makes this
    // graph rebuild, so delay compensation (and this instance's own reported
    // latency) stay right. Any control a person starts touching, in a plugin's own
    // window or ours, marks the preset modified. Automation and modulation move
    // parameters without a touch, so they never do.
    class Watcher : public juce::AudioProcessorListener
    {
    public:
        Watcher (UltrapatcherProcessor& o, bool latency) : owner (o), watchLatency (latency) {}
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const juce::AudioProcessor::ChangeDetails&) override;
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { owner.markDirty(); }

    private:
        UltrapatcherProcessor& owner;
        bool watchLatency;
    };

    std::unique_ptr<Watcher> nodeWatcher, paramWatcher;   // outlive the graph and its nodes

    juce::AudioProcessorGraph graph;
    Node::Ptr audioInNode, audioOutNode, midiInNode, midiOutNode;
    std::vector<NodeRecord> nodes;
    std::vector<Cord> cords;
    CpuMeter cpuMeter;
    juce::Point<float> inputPos { 24.0f, 40.0f }, outputPos { -1.0f, 40.0f };   // x < 0: right-aligned
    int inPairs = 1, outPairs = 1;   // stereo input and output pairs of this processor's main buses
    NodeUid nextUid = kFirstPluginUid;

    PanelLayout panel;
    bool panelViewActive = false;
    juce::Point<int> patchScroll;
    std::array<std::unique_ptr<juce::XmlElement>, 2> snapshots;
    std::atomic<int> patchScrollRevision { 0 };
    std::shared_ptr<const juce::XmlElement> presetTheme;
    std::atomic<int> presetThemeRevision { 0 };
    std::vector<juce::PluginDescription> missingPlugins;
    std::atomic<int> missingRevision { 0 };
    bool reportMissing = false;

    // History
    struct HistoryEntry { juce::String label, xml; };
    std::vector<HistoryEntry> undoStack, redoStack;
    std::unique_ptr<juce::XmlElement> baselineTree;   // the settled state the next step starts from
    std::atomic<bool> historyPending { false };
    std::atomic<juce::uint32> historyTouched { 0 };
    bool historyApplying = false;
    std::vector<float> lastModValues;
    std::map<NodeUid, juce::MemoryBlock> graveyard;   // states of removed nodes, so undo can bring them back
    std::unique_ptr<juce::XmlElement> snapshotTree();
    void settleHistory();
    void resetBaseline();
    void forgetHistory();
    void applyHistory (const juce::XmlElement&);
    void pollModulators();
    static juce::String describeChange (const juce::XmlElement& before, const juce::XmlElement& after);

    RackMode mode = RackMode::patcher;
    std::vector<ChainRecord> chains;
    int nextChainId = 1;
    int activeChainId = 0;

    std::array<juce::AudioParameterFloat*, kMaxMacros> pool {};            // the first kPoolSize are PoolParameters the host sees
    std::vector<std::unique_ptr<juce::AudioParameterFloat>> extraMacros;   // the rest are owned here and stay inside the plugin
    std::array<KnobMeta, kTotalSlots> knobs;
    std::array<SlotState, kTotalSlots> slots;
    std::array<std::unique_ptr<ModulatorProcessor>, kMaxMods> mods;
    std::atomic<int> modCount { kMods };                                  // created, always contiguous from 0
    std::array<std::atomic<bool>, kMaxMods> modShown;                     // the first kMods are always shown
    std::array<std::atomic<bool>, kMaxMacros> macroShown;
    PoolParameter* hostMacro (int slot) const;   // null for macros the host does not see
    juce::SpinLock mappingLock;

    void learnMidi (juce::MidiBuffer&);
    void sendMidiFeedback (juce::MidiBuffer&);
    void oscMessageReceived (const juce::OSCMessage&) override;
    juce::OSCReceiver oscReceiver;
    juce::String lastOscText;
    std::array<float, kMaxMacros> feedbackLast = [] { std::array<float, kMaxMacros> a; a.fill (-1.0f); return a; }();
    void writeMidiMap (juce::XmlElement&) const;
    static void readMidiMap (const juce::XmlElement&, std::vector<MidiBinding>&);
    mutable juce::SpinLock midiLock;
    std::vector<MidiBinding> midiBindings;
    std::atomic<int> learnSlot { -1 };
    int panelPage = 0;
    std::atomic<bool> midiLearned { false };
    juce::TimeSliceThread recThread { "Ultrapatcher recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> recWriter;
    juce::CriticalSection recLock;
    std::atomic<bool> recording { false };
    juce::File recFile;
    juce::String lastMidiText;
    int heldNotes = 0;

    double currentSampleRate = 44100.0;   // as last prepared, whatever the host reports

    std::atomic<bool> dirty { false };
    std::atomic<int> changeCount { 0 };
    int cleanNestedSum = 0;
    bool restoring = false;
    juce::String presetName;
    juce::File presetFile;
    std::atomic<int> patchGeneration { 0 };
    std::atomic<bool> structureChanging { false };
    std::atomic<NodeUid> changingUid { 0 };
    std::atomic<bool> scanning { false };
    int restoreGeneration = 0;
    juce::String lastError;
    std::unique_ptr<ScanThread> scanThread;

    JUCE_DECLARE_WEAK_REFERENCEABLE (UltrapatcherProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UltrapatcherProcessor)
};
