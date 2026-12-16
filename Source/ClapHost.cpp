#include "ClapHost.h"

#include <clap/clap.h>

#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace
{
//==============================================================================
// A loaded .clap file. Shared by every plugin created from it; the entry point
// is deinitialised when the last user lets go.
struct ClapLibrary
{
    juce::DynamicLibrary library;
    const clap_plugin_entry_t* entry = nullptr;
    const clap_plugin_factory_t* factory = nullptr;
    bool initialised = false;

    ~ClapLibrary()
    {
        if (initialised && entry != nullptr)
            entry->deinit();
    }

    static juce::File binaryFor (const juce::File& file)
    {
        if (! file.isDirectory())
            return file;   // Linux and Windows: the .clap is the shared library

        // macOS bundle
        const auto macOS = file.getChildFile ("Contents/MacOS");
        auto binary = macOS.getChildFile (file.getFileNameWithoutExtension());

        if (binary.existsAsFile())
            return binary;

        const auto files = macOS.findChildFiles (juce::File::findFiles, false);
        return files.isEmpty() ? binary : files.getFirst();
    }
};

std::mutex libraryLock;
std::map<juce::String, std::weak_ptr<ClapLibrary>> libraryCache;

std::shared_ptr<ClapLibrary> loadLibrary (const juce::String& path)
{
    std::lock_guard<std::mutex> guard (libraryLock);

    if (auto it = libraryCache.find (path); it != libraryCache.end())
        if (auto existing = it->second.lock())
            return existing;

    const juce::File file (path);
    auto lib = std::make_shared<ClapLibrary>();

    if (! lib->library.open (ClapLibrary::binaryFor (file).getFullPathName()))
        return nullptr;

    lib->entry = static_cast<const clap_plugin_entry_t*> (lib->library.getFunction ("clap_entry"));

    if (lib->entry == nullptr || ! clap_version_is_compatible (lib->entry->clap_version))
        return nullptr;

    if (! lib->entry->init (file.getFullPathName().toRawUTF8()))
        return nullptr;

    lib->initialised = true;
    lib->factory = static_cast<const clap_plugin_factory_t*> (lib->entry->get_factory (CLAP_PLUGIN_FACTORY_ID));

    if (lib->factory == nullptr)
        return nullptr;

    libraryCache[path] = lib;
    return lib;
}

bool hasFeature (const clap_plugin_descriptor_t* d, const char* feature)
{
    if (d->features == nullptr)
        return false;

    for (auto f = d->features; *f != nullptr; ++f)
        if (juce::String (*f) == feature)
            return true;

    return false;
}

juce::AudioChannelSet setForChannels (uint32_t n)
{
    if (n == 1) return juce::AudioChannelSet::mono();
    if (n == 2) return juce::AudioChannelSet::stereo();
    return juce::AudioChannelSet::discreteChannels ((int) juce::jmax<uint32_t> (1u, n));
}

const char* nativeWindowApi()
{
   #if JUCE_WINDOWS
    return CLAP_WINDOW_API_WIN32;
   #elif JUCE_MAC
    return CLAP_WINDOW_API_COCOA;
   #else
    return CLAP_WINDOW_API_X11;
   #endif
}

class ClapInstance;

//==============================================================================
// What the plugin sees as "the host". One per plugin instance (also while
// scanning, where there is no instance and every callback is a no-op).
struct HostData
{
    std::atomic<ClapInstance*> instance { nullptr };
    clap_host_t host {};
    std::map<clap_id, std::unique_ptr<juce::Timer>> timers;
};

const clap_host_t* makeHost (HostData&);
}

//==============================================================================
namespace
{
class ClapParameter;

class ClapInstance final : public juce::AudioPluginInstance,
                           private juce::AsyncUpdater
{
public:
    static std::unique_ptr<ClapInstance> create (std::shared_ptr<ClapLibrary> lib, const juce::PluginDescription& desc,
                                                 juce::String& error);
    ~ClapInstance() override;

    //==========================================================================
    const juce::String getName() const override { return name; }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = description; }

    void prepareToPlay (double sampleRate, int maxBlock) override;
    void releaseResources() override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    bool isBusesLayoutSupported (const BusesLayout&) const override;
    double getTailLengthSeconds() const override;
    bool acceptsMidi() const override  { return acceptsNotes; }
    bool producesMidi() const override { return producesNotes; }

    bool hasEditor() const override { return guiAvailable; }
    juce::AudioProcessorEditor* createEditor() override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    // Called by the parameters / editor / host callbacks.
    void queueParameter (int index, double clapValue);
    juce::String valueToText (clap_id id, double value) const;
    bool textToValue (clap_id id, const juce::String& text, double& value) const;
    void showGui (bool show);

    bool isMainThread() const { return juce::MessageManager::getInstance()->isThisTheMessageThread(); }
    bool isAudioThread() const { return audioThreadId.load() == juce::Thread::getCurrentThreadId(); }

    // host callbacks (any thread)
    void requestCallback()   { callbackRequested = true; triggerAsyncUpdate(); }
    void latencyChanged()    { latencyDirty = true; triggerAsyncUpdate(); }
    void paramsRescanned()   { paramsDirty = true; triggerAsyncUpdate(); }
    void stateDirty()        { stateMarkedDirty = true; triggerAsyncUpdate(); }
    void guiClosed()         { guiShown = false; }
    void requestGui (bool show)  { guiRequest = show ? 1 : 2; triggerAsyncUpdate(); }

    const clap_plugin_t* plugin = nullptr;
    const clap_plugin_timer_support_t* timerExt = nullptr;
    bool applyingFromPlugin = false;

private:
    ClapInstance (std::shared_ptr<ClapLibrary>, std::unique_ptr<HostData>, const clap_plugin_t*,
                  const juce::PluginDescription&, const BusesProperties&);

    void handleAsyncUpdate() override;
    void readLatency();
    void readParameters();
    void refreshParameterValues();
    void deactivateLocked();

    struct Event
    {
        union
        {
            clap_event_header_t header;
            clap_event_note_t note;
            clap_event_midi_t midi;
            clap_event_param_value_t param;
            clap_event_transport_t transport;
        };
    };

    static uint32_t inSize (const clap_input_events_t*);
    static const clap_event_header_t* inGet (const clap_input_events_t*, uint32_t);
    static bool outPush (const clap_output_events_t*, const clap_event_header_t*);

    //==========================================================================
    std::shared_ptr<ClapLibrary> library;
    std::unique_ptr<HostData> hostData;
    juce::PluginDescription description;
    juce::String name;

    const clap_plugin_params_t* paramsExt = nullptr;
    const clap_plugin_state_t* stateExt = nullptr;
    const clap_plugin_latency_t* latencyExt = nullptr;
    const clap_plugin_tail_t* tailExt = nullptr;
    const clap_plugin_gui_t* guiExt = nullptr;
    const clap_plugin_note_ports_t* noteExt = nullptr;

    bool acceptsNotes = false, producesNotes = false;
    uint32_t inDialects = 0;
    bool guiAvailable = false, guiCreated = false, guiShown = false;

    std::vector<uint32_t> inPortChannels, outPortChannels;

    // audio thread state
    juce::SpinLock processLock;
    bool active = false, processing = false;
    double sampleRate = 44100.0;
    int maxFrames = 0;
    int64_t steadyTime = 0;
    std::atomic<juce::Thread::ThreadID> audioThreadId { nullptr };
    juce::AudioBuffer<float> scratchIn, scratchOut;
    std::vector<clap_audio_buffer_t> inBuffers, outBuffers;
    std::vector<float*> inPointers, outPointers;
    std::vector<Event> inEvents, outEvents;

    // parameters
    std::vector<ClapParameter*> parameters;
    std::map<clap_id, int> parameterIndex;
    std::unique_ptr<std::atomic<double>[]> pendingValue;
    std::unique_ptr<std::atomic<bool>[]> pendingDirty;
    std::unique_ptr<std::atomic<double>[]> reportedValue;
    std::unique_ptr<std::atomic<bool>[]> reportedDirty;
    int numParameters = 0;

    std::atomic<int> guiRequest { 0 };
    std::atomic<bool> callbackRequested { false }, latencyDirty { false }, paramsDirty { false }, stateMarkedDirty { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ClapInstance)
};

//==============================================================================
class ClapParameter final : public juce::AudioPluginInstance::HostedParameter
{
public:
    ClapParameter (ClapInstance& o, int i, const clap_param_info_t& in, double current)
        : info (in), owner (o), index (i), norm ((float) toNorm (current))
    {
        name = juce::String::fromUTF8 (info.name);

        if (juce::String::fromUTF8 (info.module).isNotEmpty())
            name = juce::String::fromUTF8 (info.module).replaceCharacter ('/', ' ') + " " + name;
    }

    double toNorm (double v) const
    {
        const double range = info.max_value - info.min_value;
        return range > 0.0 ? juce::jlimit (0.0, 1.0, (v - info.min_value) / range) : 0.0;
    }

    double toClap (double n) const { return info.min_value + n * (info.max_value - info.min_value); }

    float getValue() const override { return norm.load(); }

    void setValue (float newValue) override
    {
        norm = newValue;

        if (! owner.applyingFromPlugin)
            owner.queueParameter (index, toClap (newValue));
    }

    void setFromPlugin (double clapValue) { norm = (float) toNorm (clapValue); }

    float getDefaultValue() const override { return (float) toNorm (info.default_value); }
    juce::String getName (int maxLen) const override { return name.substring (0, maxLen); }
    juce::String getLabel() const override { return {}; }
    juce::String getParameterID() const override { return juce::String ((juce::int64) info.id); }
    bool isAutomatable() const override { return (info.flags & CLAP_PARAM_IS_AUTOMATABLE) != 0 && (info.flags & CLAP_PARAM_IS_READONLY) == 0; }
    bool isDiscrete() const override { return (info.flags & CLAP_PARAM_IS_STEPPED) != 0; }
    bool isBoolean() const override { return isDiscrete() && juce::approximatelyEqual (info.min_value, 0.0) && juce::approximatelyEqual (info.max_value, 1.0); }
    int getNumSteps() const override
    {
        return isDiscrete() ? (int) (info.max_value - info.min_value) + 1 : juce::AudioProcessorParameter::getNumSteps();
    }

    juce::String getText (float v, int maxLen) const override
    {
        return owner.valueToText (info.id, toClap (v)).substring (0, maxLen > 0 ? maxLen : 1000);
    }

    float getValueForText (const juce::String& text) const override
    {
        double v = 0.0;
        return owner.textToValue (info.id, text, v) ? (float) toNorm (v) : getValue();
    }

    const clap_param_info_t info;

private:
    ClapInstance& owner;
    const int index;
    juce::String name;
    std::atomic<float> norm;
};

//==============================================================================
// The floating plugin window belongs to the plugin; this editor is the panel in
// our own window that shows and hides it.
class ClapEditor final : public juce::AudioProcessorEditor
{
public:
    explicit ClapEditor (ClapInstance& inst)
        : juce::AudioProcessorEditor (inst), instance (inst)
    {
        label.setText (inst.getName() + " opens in its own window.", juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (label);

        showButton.onClick = [this] { instance.showGui (true); };
        hideButton.onClick = [this] { instance.showGui (false); };
        addAndMakeVisible (showButton);
        addAndMakeVisible (hideButton);

        setSize (340, 120);
        instance.showGui (true);
    }

    ~ClapEditor() override { instance.showGui (false); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        label.setBounds (r.removeFromTop (44));
        auto row = r.removeFromTop (28);
        showButton.setBounds (row.removeFromLeft (row.getWidth() / 2 - 4));
        row.removeFromLeft (8);
        hideButton.setBounds (row);
    }

private:
    ClapInstance& instance;
    juce::Label label;
    juce::TextButton showButton { "Show window" }, hideButton { "Hide window" };
};

//==============================================================================
// host extensions
ClapInstance* instanceOf (const clap_host_t* h)
{
    return h != nullptr ? static_cast<HostData*> (h->host_data)->instance.load() : nullptr;
}

const clap_host_thread_check_t threadCheckExt {
    [] (const clap_host_t* h) -> bool
    {
        if (auto* i = instanceOf (h)) return i->isMainThread();
        return juce::MessageManager::getInstance()->isThisTheMessageThread();
    },
    [] (const clap_host_t* h) -> bool { auto* i = instanceOf (h); return i != nullptr && i->isAudioThread(); } };

const clap_host_log_t logExt {
    [] (const clap_host_t*, clap_log_severity severity, const char* msg)
    {
        juce::ignoreUnused (severity, msg);
        DBG ("CLAP: " << msg);
    } };

const clap_host_params_t paramsHostExt {
    [] (const clap_host_t* h, clap_param_rescan_flags) { if (auto* i = instanceOf (h)) i->paramsRescanned(); },
    [] (const clap_host_t*, clap_id, clap_param_clear_flags) {},
    [] (const clap_host_t* h) { if (auto* i = instanceOf (h)) i->requestCallback(); } };

const clap_host_state_t stateHostExt {
    [] (const clap_host_t* h) { if (auto* i = instanceOf (h)) i->stateDirty(); } };

const clap_host_latency_t latencyHostExt {
    [] (const clap_host_t* h) { if (auto* i = instanceOf (h)) i->latencyChanged(); } };

const clap_host_gui_t guiHostExt {
    [] (const clap_host_t*) {},
    [] (const clap_host_t*, uint32_t, uint32_t) -> bool { return false; },
    [] (const clap_host_t* h) -> bool { if (auto* i = instanceOf (h)) { i->requestGui (true); return true; } return false; },
    [] (const clap_host_t* h) -> bool { if (auto* i = instanceOf (h)) { i->requestGui (false); return true; } return false; },
    [] (const clap_host_t* h, bool) { if (auto* i = instanceOf (h)) i->guiClosed(); } };

struct ClapTimer final : juce::Timer
{
    ClapTimer (HostData& h, clap_id i) : data (h), id (i) {}

    void timerCallback() override
    {
        if (auto* inst = data.instance.load())
            if (inst->timerExt != nullptr && inst->plugin != nullptr)
                inst->timerExt->on_timer (inst->plugin, id);
    }

    HostData& data;
    clap_id id;
};

clap_id nextTimerId = 1;

const clap_host_timer_support_t timerHostExt {
    [] (const clap_host_t* h, uint32_t periodMs, clap_id* id) -> bool
    {
        auto* data = static_cast<HostData*> (h->host_data);
        *id = nextTimerId++;
        auto timer = std::make_unique<ClapTimer> (*data, *id);
        timer->startTimer ((int) juce::jmax<uint32_t> (10u, periodMs));
        data->timers[*id] = std::move (timer);
        return true;
    },
    [] (const clap_host_t* h, clap_id id) -> bool
    {
        auto* data = static_cast<HostData*> (h->host_data);
        return data->timers.erase (id) > 0;
    } };

}   // namespace (continued below)

namespace
{
const void* hostExtension (const clap_host_t*, const char* id)
{
    const juce::String s (id);

    if (s == CLAP_EXT_THREAD_CHECK) return &threadCheckExt;
    if (s == CLAP_EXT_LOG)          return &logExt;
    if (s == CLAP_EXT_PARAMS)       return &paramsHostExt;
    if (s == CLAP_EXT_STATE)        return &stateHostExt;
    if (s == CLAP_EXT_LATENCY)      return &latencyHostExt;
    if (s == CLAP_EXT_GUI)          return &guiHostExt;
    if (s == CLAP_EXT_TIMER_SUPPORT) return &timerHostExt;
    return nullptr;
}

const clap_host_t* makeHost (HostData& data)
{
    data.host.clap_version = CLAP_VERSION;
    data.host.host_data = &data;
    data.host.name = "Ultrapatcher";
    data.host.vendor = "Ultrapatcher";
    data.host.url = "https://github.com/asanielofficial/Ultrapatcher";
    data.host.version = "1.0";
    data.host.get_extension = hostExtension;
    data.host.request_restart = [] (const clap_host_t*) {};
    data.host.request_process = [] (const clap_host_t*) {};
    data.host.request_callback = [] (const clap_host_t* h) { if (auto* i = instanceOf (h)) i->requestCallback(); };
    return &data.host;
}

//==============================================================================
struct PortCounts
{
    int audioIn = 0, audioOut = 0;
    bool noteIn = false, noteOut = false;
};

PortCounts probePorts (const clap_plugin_t* plugin)
{
    PortCounts counts;

    if (auto* ports = static_cast<const clap_plugin_audio_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS)))
        for (bool input : { true, false })
            for (uint32_t i = 0; i < ports->count (plugin, input); ++i)
            {
                clap_audio_port_info_t info {};

                if (ports->get (plugin, i, input, &info))
                    (input ? counts.audioIn : counts.audioOut) += (int) info.channel_count;
            }

    if (auto* notes = static_cast<const clap_plugin_note_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_NOTE_PORTS)))
    {
        counts.noteIn  = notes->count (plugin, true) > 0;
        counts.noteOut = notes->count (plugin, false) > 0;
    }

    return counts;
}

juce::PluginDescription describe (const clap_plugin_descriptor_t* d, const juce::String& path, const PortCounts* counts)
{
    juce::PluginDescription pd;
    pd.name = juce::String::fromUTF8 (d->name);
    pd.descriptiveName = juce::String::fromUTF8 (d->description != nullptr ? d->description : d->name);
    pd.pluginFormatName = ClapPluginFormat::getFormatName();
    pd.fileOrIdentifier = path;
    pd.manufacturerName = d->vendor != nullptr ? juce::String::fromUTF8 (d->vendor) : juce::String();
    pd.version = d->version != nullptr ? juce::String::fromUTF8 (d->version) : juce::String();
    pd.uniqueId = pd.deprecatedUid = (int) juce::String (d->id).hashCode();
    pd.isInstrument = hasFeature (d, CLAP_PLUGIN_FEATURE_INSTRUMENT);

    juce::StringArray features;

    if (d->features != nullptr)
        for (auto f = d->features; *f != nullptr; ++f)
            features.add (*f);

    pd.category = features.joinIntoString ("|");

    const bool noteEffect = hasFeature (d, CLAP_PLUGIN_FEATURE_NOTE_EFFECT);

    if (counts != nullptr)
    {
        pd.numInputChannels = counts->audioIn;
        pd.numOutputChannels = counts->audioOut;
    }
    else
    {
        pd.numInputChannels  = pd.isInstrument || noteEffect ? 0 : 2;
        pd.numOutputChannels = noteEffect ? 0 : 2;
    }

    const juce::File file (path);
    pd.lastFileModTime = file.getLastModificationTime();
    pd.lastInfoUpdateTime = juce::Time::getCurrentTime();
    return pd;
}

const clap_plugin_t* createClapPlugin (ClapLibrary& lib, HostData& host, const char* id)
{
    auto* plugin = lib.factory->create_plugin (lib.factory, makeHost (host), id);

    if (plugin == nullptr)
        return nullptr;

    if (! plugin->init (plugin))
    {
        plugin->destroy (plugin);
        return nullptr;
    }

    return plugin;
}

//==============================================================================
std::unique_ptr<ClapInstance> ClapInstance::create (std::shared_ptr<ClapLibrary> lib, const juce::PluginDescription& desc,
                                                    juce::String& error)
{
    const clap_plugin_descriptor_t* found = nullptr;

    for (uint32_t i = 0; i < lib->factory->get_plugin_count (lib->factory); ++i)
        if (auto* d = lib->factory->get_plugin_descriptor (lib->factory, i))
            if ((int) juce::String (d->id).hashCode() == desc.uniqueId || juce::String::fromUTF8 (d->name) == desc.name)
            {
                found = d;
                if ((int) juce::String (d->id).hashCode() == desc.uniqueId)
                    break;
            }

    if (found == nullptr)
    {
        error = "This CLAP file no longer contains " + desc.name;
        return nullptr;
    }

    auto host = std::make_unique<HostData>();
    auto* plugin = createClapPlugin (*lib, *host, found->id);

    if (plugin == nullptr)
    {
        error = "Could not create " + desc.name;
        return nullptr;
    }

    // buses from the audio-ports extension
    BusesProperties buses;
    std::vector<uint32_t> ins, outs;

    if (auto* ports = static_cast<const clap_plugin_audio_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS)))
        for (bool input : { true, false })
            for (uint32_t i = 0; i < ports->count (plugin, input); ++i)
            {
                clap_audio_port_info_t info {};

                if (! ports->get (plugin, i, input, &info) || info.channel_count == 0)
                    continue;

                const auto set = setForChannels (info.channel_count);
                const auto bname = juce::String::fromUTF8 (info.name).isNotEmpty() ? juce::String::fromUTF8 (info.name)
                                                                                    : juce::String (input ? "Input " : "Output ") + juce::String (i + 1);
                const bool isMain = (info.flags & CLAP_AUDIO_PORT_IS_MAIN) != 0 || i == 0;

                if (input) { buses = buses.withInput (bname, set, isMain); ins.push_back (info.channel_count); }
                else       { buses = buses.withOutput (bname, set, isMain); outs.push_back (info.channel_count); }
            }

    auto pd = describe (found, desc.fileOrIdentifier, nullptr);
    {
        const auto counts = probePorts (plugin);
        pd.numInputChannels = counts.audioIn;
        pd.numOutputChannels = counts.audioOut;
    }

    std::unique_ptr<ClapInstance> inst (new ClapInstance (lib, std::move (host), plugin, pd, buses));
    inst->inPortChannels = std::move (ins);
    inst->outPortChannels = std::move (outs);
    return inst;
}

ClapInstance::ClapInstance (std::shared_ptr<ClapLibrary> lib, std::unique_ptr<HostData> host, const clap_plugin_t* p,
                            const juce::PluginDescription& desc, const BusesProperties& buses)
    : juce::AudioPluginInstance (buses),
      plugin (p), library (std::move (lib)), hostData (std::move (host)), description (desc), name (desc.name)
{
    hostData->instance = this;

    paramsExt = static_cast<const clap_plugin_params_t*> (plugin->get_extension (plugin, CLAP_EXT_PARAMS));
    stateExt = static_cast<const clap_plugin_state_t*> (plugin->get_extension (plugin, CLAP_EXT_STATE));
    latencyExt = static_cast<const clap_plugin_latency_t*> (plugin->get_extension (plugin, CLAP_EXT_LATENCY));
    tailExt = static_cast<const clap_plugin_tail_t*> (plugin->get_extension (plugin, CLAP_EXT_TAIL));
    guiExt = static_cast<const clap_plugin_gui_t*> (plugin->get_extension (plugin, CLAP_EXT_GUI));
    timerExt = static_cast<const clap_plugin_timer_support_t*> (plugin->get_extension (plugin, CLAP_EXT_TIMER_SUPPORT));
    noteExt = static_cast<const clap_plugin_note_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_NOTE_PORTS));

    if (noteExt != nullptr)
    {
        for (uint32_t i = 0; i < noteExt->count (plugin, true); ++i)
        {
            clap_note_port_info_t info {};

            if (noteExt->get (plugin, i, true, &info))
            {
                acceptsNotes = true;
                if (i == 0) inDialects = info.supported_dialects;
            }
        }

        producesNotes = noteExt->count (plugin, false) > 0;
    }

    // Floating windows are the only kind of plugin GUI supported so far.
    if (guiExt != nullptr)
    {
        const char* api = nativeWindowApi();

        if (guiExt->is_api_supported (plugin, api, true))
            guiAvailable = true;
    }

    readParameters();
    readLatency();
}

ClapInstance::~ClapInstance()
{
    cancelPendingUpdate();
    hostData->instance = nullptr;
    hostData->timers.clear();

    {
        const juce::SpinLock::ScopedLockType lock (processLock);
        deactivateLocked();
    }

    if (guiCreated && guiExt != nullptr)
        guiExt->destroy (plugin);

    plugin->destroy (plugin);
}

void ClapInstance::readParameters()
{
    if (paramsExt == nullptr)
        return;

    numParameters = (int) paramsExt->count (plugin);
    pendingValue.reset (new std::atomic<double>[(size_t) juce::jmax (1, numParameters)]);
    pendingDirty.reset (new std::atomic<bool>[(size_t) juce::jmax (1, numParameters)]);
    reportedValue.reset (new std::atomic<double>[(size_t) juce::jmax (1, numParameters)]);
    reportedDirty.reset (new std::atomic<bool>[(size_t) juce::jmax (1, numParameters)]);

    for (int i = 0; i < numParameters; ++i)
    {
        pendingDirty[(size_t) i] = false;
        reportedDirty[(size_t) i] = false;

        clap_param_info_t info {};

        if (! paramsExt->get_info (plugin, (uint32_t) i, &info) || (info.flags & CLAP_PARAM_IS_HIDDEN) != 0)
        {
            parameterIndex[info.id] = -1;
            continue;
        }

        double current = info.default_value;
        paramsExt->get_value (plugin, info.id, &current);

        auto param = std::make_unique<ClapParameter> (*this, i, info, current);
        parameters.push_back (param.get());
        parameterIndex[info.id] = i;
        pendingValue[(size_t) i] = current;
        reportedValue[(size_t) i] = current;
        addHostedParameter (std::move (param));
    }
}

void ClapInstance::refreshParameterValues()
{
    if (paramsExt == nullptr)
        return;

    for (auto* p : parameters)
    {
        double v = p->info.default_value;

        if (paramsExt->get_value (plugin, p->info.id, &v))
        {
            applyingFromPlugin = true;
            p->setValueNotifyingHost ((float) p->toNorm (v));
            applyingFromPlugin = false;
        }
    }
}

void ClapInstance::readLatency()
{
    if (latencyExt != nullptr && active)
        setLatencySamples ((int) latencyExt->get (plugin));
}

void ClapInstance::queueParameter (int index, double clapValue)
{
    if (pendingValue == nullptr || ! juce::isPositiveAndBelow (index, numParameters))
        return;

    pendingValue[(size_t) index] = clapValue;
    pendingDirty[(size_t) index] = true;
}

juce::String ClapInstance::valueToText (clap_id id, double value) const
{
    char buffer[256] = {};

    if (paramsExt != nullptr && paramsExt->value_to_text != nullptr && paramsExt->value_to_text (plugin, id, value, buffer, sizeof (buffer)))
        return juce::String::fromUTF8 (buffer);

    return juce::String (value, 3);
}

bool ClapInstance::textToValue (clap_id id, const juce::String& text, double& value) const
{
    return paramsExt != nullptr && paramsExt->text_to_value != nullptr
        && paramsExt->text_to_value (plugin, id, text.toRawUTF8(), &value);
}

//==============================================================================
void ClapInstance::prepareToPlay (double sr, int expectedBlock)
{
    const juce::SpinLock::ScopedLockType lock (processLock);
    deactivateLocked();

    sampleRate = sr;
    maxFrames = juce::jmax (expectedBlock, 4096);

    int totalIn = 0, totalOut = 0;
    for (auto c : inPortChannels) totalIn += (int) c;
    for (auto c : outPortChannels) totalOut += (int) c;

    scratchIn.setSize (juce::jmax (1, totalIn), maxFrames);
    scratchOut.setSize (juce::jmax (1, totalOut), maxFrames);
    scratchIn.clear();
    scratchOut.clear();
    inBuffers.assign (inPortChannels.size(), {});
    outBuffers.assign (outPortChannels.size(), {});
    inPointers.assign ((size_t) juce::jmax (1, totalIn), nullptr);
    outPointers.assign ((size_t) juce::jmax (1, totalOut), nullptr);
    inEvents.reserve (2048);
    outEvents.reserve (2048);

    if (plugin->activate (plugin, sr, 1, (uint32_t) maxFrames))
    {
        active = true;
        steadyTime = 0;
        readLatency();
    }
}

void ClapInstance::deactivateLocked()
{
    if (processing)
    {
        plugin->stop_processing (plugin);
        processing = false;
    }

    if (active)
    {
        plugin->deactivate (plugin);
        active = false;
    }
}

void ClapInstance::releaseResources()
{
    const juce::SpinLock::ScopedLockType lock (processLock);
    deactivateLocked();
}

bool ClapInstance::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto check = [] (const juce::Array<juce::AudioChannelSet>& sets, const std::vector<uint32_t>& ports)
    {
        for (int i = 0; i < sets.size(); ++i)
            if (! sets.getReference (i).isDisabled()
                && (size_t) i < ports.size() && sets.getReference (i).size() != (int) ports[(size_t) i])
                return false;

        return true;
    };

    return check (layout.inputBuses, inPortChannels) && check (layout.outputBuses, outPortChannels);
}

double ClapInstance::getTailLengthSeconds() const
{
    if (tailExt == nullptr)
        return 0.0;

    const auto tail = tailExt->get (plugin);
    return tail == UINT32_MAX ? 3600.0 : (double) tail / juce::jmax (1.0, sampleRate);
}

//==============================================================================
uint32_t ClapInstance::inSize (const clap_input_events_t* l)
{
    return (uint32_t) static_cast<const std::vector<Event>*> (l->ctx)->size();
}

const clap_event_header_t* ClapInstance::inGet (const clap_input_events_t* l, uint32_t i)
{
    return &(*static_cast<const std::vector<Event>*> (l->ctx))[i].header;
}

bool ClapInstance::outPush (const clap_output_events_t* l, const clap_event_header_t* h)
{
    auto& list = *static_cast<std::vector<Event>*> (l->ctx);

    if (list.size() >= list.capacity() || h->size > sizeof (Event))
        return false;   // never allocate on the audio thread

    Event e {};
    std::memcpy (static_cast<void*> (&e), h, h->size);
    list.push_back (e);
    return true;
}

void ClapInstance::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    audioThreadId = juce::Thread::getCurrentThreadId();

    const juce::SpinLock::ScopedTryLockType lock (processLock);
    const int frames = buffer.getNumSamples();

    if (! lock.isLocked() || ! active || frames > maxFrames || frames <= 0)
    {
        buffer.clear();
        midi.clear();
        return;
    }

    if (! processing)
    {
        processing = plugin->start_processing == nullptr || plugin->start_processing (plugin);

        if (! processing)
        {
            buffer.clear();
            midi.clear();
            return;
        }
    }

    // --- audio in: copy every input bus into private buffers (CLAP wants
    // out-of-place; disabled buses are silent)
    int chan = 0;

    for (size_t b = 0; b < inPortChannels.size(); ++b)
    {
        const int n = (int) inPortChannels[b];
        auto* bus = getBus (true, (int) b);
        const bool enabled = bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == n;
        auto busBuffer = enabled ? getBusBuffer (buffer, true, (int) b) : juce::AudioBuffer<float>();

        for (int c = 0; c < n; ++c)
        {
            auto* dst = scratchIn.getWritePointer (chan + c);

            if (enabled)
                juce::FloatVectorOperations::copy (dst, busBuffer.getReadPointer (c), frames);
            else
                juce::FloatVectorOperations::clear (dst, frames);

            inPointers[(size_t) (chan + c)] = dst;
        }

        inBuffers[b] = {};
        inBuffers[b].channel_count = (uint32_t) n;
        inBuffers[b].data32 = &inPointers[(size_t) chan];
        chan += n;
    }

    chan = 0;

    for (size_t b = 0; b < outPortChannels.size(); ++b)
    {
        const int n = (int) outPortChannels[b];

        for (int c = 0; c < n; ++c)
        {
            auto* dst = scratchOut.getWritePointer (chan + c);
            juce::FloatVectorOperations::clear (dst, frames);
            outPointers[(size_t) (chan + c)] = dst;
        }

        outBuffers[b] = {};
        outBuffers[b].channel_count = (uint32_t) n;
        outBuffers[b].data32 = &outPointers[(size_t) chan];
        chan += n;
    }

    // --- events
    inEvents.clear();
    outEvents.clear();

    for (int i = 0; i < numParameters; ++i)
        if (pendingDirty[(size_t) i].exchange (false) && inEvents.size() < inEvents.capacity())
        {
            clap_param_info_t info {};

            if (! paramsExt->get_info (plugin, (uint32_t) i, &info))
                continue;

            Event e {};
            e.param.header = { sizeof (clap_event_param_value_t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, CLAP_EVENT_IS_LIVE };
            e.param.param_id = info.id;
            e.param.cookie = info.cookie;
            e.param.note_id = -1;
            e.param.port_index = -1;
            e.param.channel = -1;
            e.param.key = -1;
            e.param.value = pendingValue[(size_t) i].load();
            inEvents.push_back (e);
        }

    if (acceptsNotes)
        for (const auto meta : midi)
        {
            if (inEvents.size() >= inEvents.capacity())
                break;

            const auto m = meta.getMessage();
            const auto time = (uint32_t) juce::jlimit (0, frames - 1, meta.samplePosition);
            Event e {};

            if ((inDialects & CLAP_NOTE_DIALECT_CLAP) != 0 && (m.isNoteOn() || m.isNoteOff()))
            {
                e.note.header = { sizeof (clap_event_note_t), time, CLAP_CORE_EVENT_SPACE_ID,
                                  (uint16_t) (m.isNoteOn() ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), CLAP_EVENT_IS_LIVE };
                e.note.note_id = -1;
                e.note.port_index = 0;
                e.note.channel = (int16_t) (m.getChannel() - 1);
                e.note.key = (int16_t) m.getNoteNumber();
                e.note.velocity = m.isNoteOn() ? (double) m.getFloatVelocity() : (double) m.getFloatVelocity();
                inEvents.push_back (e);
            }
            else if ((inDialects & CLAP_NOTE_DIALECT_MIDI) != 0 && m.getRawDataSize() <= 3)
            {
                e.midi.header = { sizeof (clap_event_midi_t), time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, CLAP_EVENT_IS_LIVE };
                e.midi.port_index = 0;
                std::memcpy (e.midi.data, m.getRawData(), (size_t) m.getRawDataSize());
                inEvents.push_back (e);
            }
        }

    // keep the list ordered by time (parameters come first, at 0)
    std::stable_sort (inEvents.begin(), inEvents.end(),
                      [] (const Event& a, const Event& b) { return a.header.time < b.header.time; });

    // --- transport
    clap_event_transport_t transport {};
    bool haveTransport = false;

    if (auto* head = getPlayHead())
        if (auto pos = head->getPosition())
        {
            transport.header = { sizeof (clap_event_transport_t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0 };

            if (auto bpm = pos->getBpm())
            {
                transport.flags |= CLAP_TRANSPORT_HAS_TEMPO;
                transport.tempo = *bpm;
            }

            if (auto ppq = pos->getPpqPosition())
            {
                transport.flags |= CLAP_TRANSPORT_HAS_BEATS_TIMELINE;
                transport.song_pos_beats = (clap_beattime) (*ppq * (double) CLAP_BEATTIME_FACTOR);
            }

            if (auto sig = pos->getTimeSignature())
            {
                transport.flags |= CLAP_TRANSPORT_HAS_TIME_SIGNATURE;
                transport.tsig_num = (uint16_t) sig->numerator;
                transport.tsig_denom = (uint16_t) sig->denominator;
            }

            if (pos->getIsPlaying())
                transport.flags |= CLAP_TRANSPORT_IS_PLAYING;

            haveTransport = true;
        }

    const clap_input_events_t inList { &inEvents, &ClapInstance::inSize, &ClapInstance::inGet };
    const clap_output_events_t outList { &outEvents, &ClapInstance::outPush };

    clap_process_t process {};
    process.steady_time = steadyTime;
    process.frames_count = (uint32_t) frames;
    process.transport = haveTransport ? &transport : nullptr;
    process.audio_inputs = inBuffers.empty() ? nullptr : inBuffers.data();
    process.audio_outputs = outBuffers.empty() ? nullptr : outBuffers.data();
    process.audio_inputs_count = (uint32_t) inBuffers.size();
    process.audio_outputs_count = (uint32_t) outBuffers.size();
    process.in_events = &inList;
    process.out_events = &outList;

    steadyTime += frames;
    const auto status = plugin->process (plugin, &process);

    // --- audio out
    chan = 0;

    for (size_t b = 0; b < outPortChannels.size(); ++b)
    {
        const int n = (int) outPortChannels[b];
        auto* bus = getBus (false, (int) b);

        if (bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() == n)
        {
            auto busBuffer = getBusBuffer (buffer, false, (int) b);

            for (int c = 0; c < n; ++c)
            {
                if (status == CLAP_PROCESS_ERROR)
                    busBuffer.clear (c, 0, frames);
                else
                    juce::FloatVectorOperations::copy (busBuffer.getWritePointer (c), scratchOut.getReadPointer (chan + c), frames);
            }
        }

        chan += n;
    }

    // --- events out
    midi.clear();

    for (const auto& e : outEvents)
    {
        const int time = juce::jlimit (0, frames - 1, (int) e.header.time);

        if (e.header.space_id != CLAP_CORE_EVENT_SPACE_ID)
            continue;

        switch (e.header.type)
        {
            case CLAP_EVENT_NOTE_ON:
                midi.addEvent (juce::MidiMessage::noteOn (juce::jlimit (1, 16, e.note.channel + 1), e.note.key, (float) e.note.velocity), time);
                break;
            case CLAP_EVENT_NOTE_OFF:
                midi.addEvent (juce::MidiMessage::noteOff (juce::jlimit (1, 16, e.note.channel + 1), e.note.key, (float) e.note.velocity), time);
                break;
            case CLAP_EVENT_MIDI:
                midi.addEvent (juce::MidiMessage (e.midi.data[0], e.midi.data[1], e.midi.data[2]), time);
                break;
            case CLAP_EVENT_PARAM_VALUE:
                if (auto it = parameterIndex.find (e.param.param_id); it != parameterIndex.end() && it->second >= 0)
                {
                    reportedValue[(size_t) it->second] = e.param.value;
                    reportedDirty[(size_t) it->second] = true;
                    triggerAsyncUpdate();
                }
                break;
            default:
                break;
        }
    }
}

//==============================================================================
void ClapInstance::handleAsyncUpdate()
{
    if (callbackRequested.exchange (false) && plugin->on_main_thread != nullptr)
        plugin->on_main_thread (plugin);

    if (const auto g = guiRequest.exchange (0); g != 0)
        showGui (g == 1);

    if (latencyDirty.exchange (false))
        readLatency();

    if (stateMarkedDirty.exchange (false))
        updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true));

    if (paramsDirty.exchange (false))
        refreshParameterValues();

    for (auto* p : parameters)
    {
        // parameters are indexed in plugin order; find that index
        const auto it = parameterIndex.find (p->info.id);

        if (it == parameterIndex.end() || it->second < 0 || reportedDirty == nullptr)
            continue;

        if (reportedDirty[(size_t) it->second].exchange (false))
        {
            applyingFromPlugin = true;
            p->setValueNotifyingHost ((float) p->toNorm (reportedValue[(size_t) it->second].load()));
            applyingFromPlugin = false;
        }
    }
}

//==============================================================================
void ClapInstance::getStateInformation (juce::MemoryBlock& dest)
{
    if (stateExt == nullptr || stateExt->save == nullptr)
        return;

    clap_ostream_t stream {};
    stream.ctx = &dest;
    stream.write = [] (const clap_ostream_t* s, const void* data, uint64_t size) -> int64_t
    {
        static_cast<juce::MemoryBlock*> (s->ctx)->append (data, (size_t) size);
        return (int64_t) size;
    };

    dest.reset();

    // Values the audio thread has not delivered yet would be missing from the state.
    {
        const juce::SpinLock::ScopedLockType lock (processLock);

        if (paramsExt != nullptr && paramsExt->flush != nullptr)
        {
            std::vector<Event> events, none;
            events.reserve ((size_t) numParameters);
            none.reserve (1);

            for (int i = 0; i < numParameters; ++i)
                if (pendingDirty[(size_t) i].exchange (false))
                {
                    clap_param_info_t info {};

                    if (! paramsExt->get_info (plugin, (uint32_t) i, &info))
                        continue;

                    Event e {};
                    e.param.header = { sizeof (clap_event_param_value_t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
                    e.param.param_id = info.id;
                    e.param.cookie = info.cookie;
                    e.param.note_id = e.param.port_index = e.param.channel = e.param.key = -1;
                    e.param.value = pendingValue[(size_t) i].load();
                    events.push_back (e);
                }

            if (! events.empty())
            {
                const clap_input_events_t in { &events, &ClapInstance::inSize, &ClapInstance::inGet };
                const clap_output_events_t out { &none, &ClapInstance::outPush };
                paramsExt->flush (plugin, &in, &out);
            }
        }
    }

    stateExt->save (plugin, &stream);
}

void ClapInstance::setStateInformation (const void* data, int size)
{
    if (stateExt == nullptr || stateExt->load == nullptr || size <= 0)
        return;

    struct Reader { const char* data; size_t size, at; } reader { static_cast<const char*> (data), (size_t) size, 0 };

    clap_istream_t stream {};
    stream.ctx = &reader;
    stream.read = [] (const clap_istream_t* s, void* buffer, uint64_t n) -> int64_t
    {
        auto& r = *static_cast<Reader*> (s->ctx);
        const auto count = (size_t) juce::jmin<uint64_t> (n, r.size - r.at);
        std::memcpy (buffer, r.data + r.at, count);
        r.at += count;
        return (int64_t) count;
    };

    {
        const juce::SpinLock::ScopedLockType lock (processLock);
        stateExt->load (plugin, &stream);
    }

    refreshParameterValues();
}

//==============================================================================
juce::AudioProcessorEditor* ClapInstance::createEditor()
{
    return guiAvailable ? new ClapEditor (*this) : nullptr;
}

void ClapInstance::showGui (bool show)
{
    if (! guiAvailable || guiExt == nullptr)
        return;

    if (show)
    {
        if (! guiCreated)
        {
            if (! guiExt->create (plugin, nativeWindowApi(), true))
                return;

            guiCreated = true;

            if (guiExt->suggest_title != nullptr)
                guiExt->suggest_title (plugin, name.toRawUTF8());
        }

        if (! guiShown && guiExt->show (plugin))
            guiShown = true;
    }
    else if (guiCreated && guiShown)
    {
        guiExt->hide (plugin);
        guiShown = false;
    }
}

}   // namespace

//==============================================================================
ClapPluginFormat::ClapPluginFormat() = default;
ClapPluginFormat::~ClapPluginFormat() = default;

void ClapPluginFormat::findAllTypesForFile (juce::OwnedArray<juce::PluginDescription>& results, const juce::String& path)
{
    if (! fileMightContainThisPluginType (path))
        return;

    auto lib = loadLibrary (path);

    if (lib == nullptr)
        return;

    for (uint32_t i = 0; i < lib->factory->get_plugin_count (lib->factory); ++i)
    {
        const auto* d = lib->factory->get_plugin_descriptor (lib->factory, i);

        if (d == nullptr || d->id == nullptr || d->name == nullptr)
            continue;

        // Create it briefly to learn the audio and note ports.
        HostData host;
        PortCounts counts;
        bool probed = false;

        if (auto* plugin = createClapPlugin (*lib, host, d->id))
        {
            counts = probePorts (plugin);
            probed = true;
            plugin->destroy (plugin);
        }

        auto desc = describe (d, path, probed ? &counts : nullptr);
        results.add (new juce::PluginDescription (desc));
    }
}

bool ClapPluginFormat::fileMightContainThisPluginType (const juce::String& fileOrIdentifier)
{
    const juce::File f (fileOrIdentifier);
    return f.hasFileExtension (".clap") && (f.existsAsFile() || f.isDirectory());
}

juce::String ClapPluginFormat::getNameOfPluginFromIdentifier (const juce::String& fileOrIdentifier)
{
    return juce::File (fileOrIdentifier).getFileNameWithoutExtension();
}

bool ClapPluginFormat::pluginNeedsRescanning (const juce::PluginDescription& d)
{
    return juce::File (d.fileOrIdentifier).getLastModificationTime() != d.lastFileModTime;
}

bool ClapPluginFormat::doesPluginStillExist (const juce::PluginDescription& d)
{
    return fileMightContainThisPluginType (d.fileOrIdentifier);
}

juce::StringArray ClapPluginFormat::searchPathsForPlugins (const juce::FileSearchPath& paths, bool recursive, bool)
{
    juce::StringArray found;

    for (int i = 0; i < paths.getNumPaths(); ++i)
        for (const auto& entry : juce::RangedDirectoryIterator (paths[i], recursive, "*.clap", juce::File::findFilesAndDirectories))
            found.addIfNotAlreadyThere (entry.getFile().getFullPathName());

    return found;
}

juce::FileSearchPath ClapPluginFormat::getDefaultLocationsToSearch()
{
    juce::FileSearchPath paths;

   #if JUCE_WINDOWS
    paths.add (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getSiblingFile ("Common Files").getChildFile ("CLAP"));
    paths.add (juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Programs/Common/CLAP"));
   #elif JUCE_MAC
    paths.add (juce::File ("/Library/Audio/Plug-Ins/CLAP"));
    paths.add (juce::File ("~/Library/Audio/Plug-Ins/CLAP"));
   #else
    paths.add (juce::File ("~/.clap"));
    paths.add (juce::File ("/usr/lib/clap"));
    paths.add (juce::File ("/usr/local/lib/clap"));
   #endif

   #if JUCE_WINDOWS
    const char* sepChar = ";";
   #else
    const char* sepChar = ":";
   #endif

    for (const auto& extra : juce::StringArray::fromTokens (juce::SystemStats::getEnvironmentVariable ("CLAP_PATH", {}), sepChar, ""))
        if (extra.isNotEmpty())
            paths.add (juce::File (extra));

    return paths;
}

void ClapPluginFormat::createPluginInstance (const juce::PluginDescription& desc, double sampleRate, int blockSize,
                                             PluginCreationCallback callback)
{
    juce::String error;

    if (auto lib = loadLibrary (desc.fileOrIdentifier))
    {
        if (auto instance = ClapInstance::create (lib, desc, error))
        {
            instance->setRateAndBufferSizeDetails (sampleRate, blockSize);
            callback (std::move (instance), {});
            return;
        }
    }
    else
    {
        error = "Could not load " + juce::File (desc.fileOrIdentifier).getFileName();
    }

    callback (nullptr, error);
}
