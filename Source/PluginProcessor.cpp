#include "PluginProcessor.h"
#include "PluginFormats.h"
#include "PluginEditor.h"
#include "PoolParameter.h"
#include <juce_audio_processors/format/juce_AudioPluginFormatManagerHelpers.h>

using IOProcessor = juce::AudioProcessorGraph::AudioGraphIOProcessor;

//==============================================================================
// Scans the default plugin folders on a background thread.
class UltrapatcherProcessor::ScanThread : public juce::Thread
{
public:
    ScanThread (UltrapatcherProcessor& o, bool customOnly, juce::StringArray extraFolders)
        : juce::Thread ("Ultrapatcher plugin scan"), owner (o),
          customFoldersOnly (customOnly), folders (std::move (extraFolders)) {}
    ~ScanThread() override { stopThread (20000); }

    void run() override
    {
        const auto scanner = findScanner();

        for (int i = 0; i < owner.formatManager.getNumFormats() && ! threadShouldExit(); ++i)
        {
            auto* format = owner.formatManager.getFormat (i);

            juce::FileSearchPath searchPath;

            if (! customFoldersOnly)
                searchPath = format->getDefaultLocationsToSearch();

            for (const auto& folder : folders)
                searchPath.add (juce::File (folder));

            if (scanner.existsAsFile())
                scanOutOfProcess (*format, searchPath, scanner);
            else
                scanInProcess (*format, searchPath);
        }

        juce::WeakReference<UltrapatcherProcessor> weak (&owner);
        juce::MessageManager::callAsync ([weak] { if (weak != nullptr) weak->scanFinished(); });
    }

private:
    static juce::File findScanner()
    {
        const auto overridePath = juce::SystemStats::getEnvironmentVariable ("ULTRAPATCHER_SCANNER", {});

        if (overridePath.isNotEmpty())
            return juce::File (overridePath);

        // Next to the app, or next to the plugin's own binary.
        const auto here = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
       #if JUCE_WINDOWS
        return here.getSiblingFile ("UltrapatcherScanner.exe");
       #else
        return here.getSiblingFile ("UltrapatcherScanner");
       #endif
    }

    // Used when the helper is missing; a crashing plugin still takes the app down.
    void scanInProcess (juce::AudioPluginFormat& format, const juce::FileSearchPath& searchPath)
    {
        const auto deadMans = owner.getSupportDirectory().getChildFile ("scan-deadmans.txt");
        juce::PluginDirectoryScanner scanner (owner.knownPlugins, format, searchPath, true, deadMans, false);
        juce::String name;
        while (! threadShouldExit() && scanner.scanNextFile (true, name)) {}
    }

    void scanOutOfProcess (juce::AudioPluginFormat& format, const juce::FileSearchPath& searchPath, const juce::File& scanner)
    {
        auto& known = owner.knownPlugins;
        juce::StringArray pending;

        for (const auto& file : format.searchPathsForPlugins (searchPath, true, true))
            if (! known.isListingUpToDate (file, format) && ! known.getBlacklistedFiles().contains (file))
                pending.add (file);

        if (pending.isEmpty())
            return;

        const auto timeoutText = juce::SystemStats::getEnvironmentVariable ("ULTRAPATCHER_SCAN_TIMEOUT_MS", {});
        const int timeoutMs = timeoutText.getIntValue() > 0 ? timeoutText.getIntValue() : 90000;

        const auto work = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getNonexistentChildFile ("ultrapatcher-scan", "", false);

        int start = 0;

        while (start < pending.size() && ! threadShouldExit())
        {
            work.deleteRecursively();
            work.createDirectory();

            const auto list = work.getChildFile ("list.txt");
            list.replaceWithText (juce::StringArray (pending.begin() + start, pending.size() - start).joinIntoString ("\n"));

            juce::ChildProcess process;

            if (! process.start (juce::StringArray { scanner.getFullPathName(), format.getName(), list.getFullPathName(), work.getFullPathName() }, 0))
            {
                // The helper will not start: scan the rest here.
                scanInProcess (format, searchPath);
                break;
            }

            int done = 0;
            auto lastProgress = juce::Time::getMillisecondCounter();

            const auto count = [&]
            {
                while (work.getChildFile (juce::String (done) + ".xml").existsAsFile())
                    ++done;
            };

            while (process.isRunning())
            {
                if (threadShouldExit())
                {
                    process.kill();
                    break;
                }

                wait (100);
                const auto before = done;
                count();

                if (done != before)
                    lastProgress = juce::Time::getMillisecondCounter();
                else if (juce::Time::getMillisecondCounter() - lastProgress > (juce::uint32) timeoutMs)
                {
                    process.kill();    // hung on one plugin
                    break;
                }
            }

            process.waitForProcessToFinish (3000);
            count();

            for (int i = 0; i < done; ++i)
                if (auto xml = juce::parseXML (work.getChildFile (juce::String (i) + ".xml")))
                    for (auto* e : xml->getChildIterator())
                    {
                        juce::PluginDescription d;

                        if (d.loadFromXml (*e))
                            known.addType (d);
                    }

            start += done;

            // Died or was killed before finishing the next one: that is the culprit.
            if (start < pending.size() && ! threadShouldExit())
            {
                known.addToBlacklist (pending[start]);
                ++start;
            }
        }

        work.deleteRecursively();
    }

    UltrapatcherProcessor& owner;
    const bool customFoldersOnly;
    const juce::StringArray folders;
};

//==============================================================================
namespace
{
    juce::AudioChannelSet pairsToSet (int pairs)
    {
        return pairs <= 1 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (pairs * 2);
    }
}

UltrapatcherProcessor::UltrapatcherProcessor (int inputPairs, int outputPairs)
    : AudioProcessor (juce::AudioProcessor::BusesProperties()
                          .withInput  ("Input",  pairsToSet (juce::jlimit (1, 4, inputPairs)), true)
                          .withOutput ("Output", pairsToSet (juce::jlimit (1, 4, outputPairs)), true)),
      inPairs (juce::jlimit (1, 4, inputPairs)), outPairs (juce::jlimit (1, 4, outputPairs))
{
    registerHostedFormats (formatManager);

    getSupportDirectory().createDirectory();
    settings.load (getSupportDirectory().getChildFile ("settings.xml"));

    if (auto xml = juce::parseXML (getSupportDirectory().getChildFile ("plugins.xml")))
        knownPlugins.recreateFromXml (*xml);

    nodeWatcher = std::make_unique<Watcher> (*this, true);
    paramWatcher = std::make_unique<Watcher> (*this, false);

    for (int i = 0; i < kMods; ++i)
    {
        mods[(size_t) i] = std::make_unique<ModulatorProcessor>();
        mods[(size_t) i]->addListener (paramWatcher.get());
    }

    for (int i = 0; i < kMaxMods; ++i)
        modShown[(size_t) i] = i < kMods;

    for (int i = 0; i < kMaxMacros; ++i)
        macroShown[(size_t) i] = i < kKnobs;

    // The graph needs a channel configuration before connections are legal.
    graph.setPlayConfigDetails (2, 2, 44100.0, 512);
    graph.clear();

    audioInNode  = graph.addNode (std::make_unique<IOProcessor> (IOProcessor::audioInputNode));
    audioOutNode = graph.addNode (std::make_unique<IOProcessor> (IOProcessor::audioOutputNode));
    midiInNode   = graph.addNode (std::make_unique<IOProcessor> (IOProcessor::midiInputNode));
    midiOutNode  = graph.addNode (std::make_unique<IOProcessor> (IOProcessor::midiOutputNode));

    for (int i = 0; i < kPoolSize; ++i)
    {
        pool[(size_t) i] = new PoolParameter (i);
        addParameter (pool[(size_t) i]); // the AudioProcessor owns it
    }

    // Macros past the host's list: the same kind of parameter, kept inside the plugin. Panel controls bind to them
    // like any other, and the mapping code reads them every block.
    for (int i = kPoolSize; i < kMaxMacros; ++i)
    {
        extraMacros.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID ("macro" + juce::String (i + 1), 1),
                                                                            "Macro " + juce::String (i + 1),
                                                                            juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f));
        pool[(size_t) i] = extraMacros.back().get();
    }

    createDefaultCords();
    addListener (paramWatcher.get());   // knobs touched in the host or in this window
    markClean();
    resetBaseline();
    startTimerHz (30);
}

UltrapatcherProcessor::~UltrapatcherProcessor()
{
    stopRecording();
    oscReceiver.removeListener (this);
    oscReceiver.disconnect();
    stopTimer();
    removeListener (paramWatcher.get());
    scanThread.reset();
    masterReference.clear();
}

juce::File UltrapatcherProcessor::getSupportDirectory() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Ultrapatcher");
}

//==============================================================================
void UltrapatcherProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    graph.setPlayConfigDetails (getMainBusNumInputChannels(), getMainBusNumOutputChannels(),
                                sampleRate, samplesPerBlock);
    graph.prepareToPlay (sampleRate, samplesPerBlock);
    setLatencySamples (graph.getLatencySamples());
}

void UltrapatcherProcessor::releaseResources()
{
    graph.releaseResources();
    panelKeys.reset();
}

bool UltrapatcherProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in  = layouts.getMainInputChannelSet();

    if (inPairs != 1 || outPairs != 1)   // a module with extra ports keeps the layout it was made with
        return out == pairsToSet (outPairs) && in == pairsToSet (inPairs);

    return out == juce::AudioChannelSet::stereo()
        && (in == out || in.isDisabled());
}

void UltrapatcherProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const CpuMeter::Scope cpuScope (cpuMeter, getSampleRate(), buffer.getNumSamples());
    panelKeys.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    // notes held count as the gate for ADSR modulators
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();

        if (m.isNoteOn())            ++heldNotes;
        else if (m.isNoteOff())      heldNotes = juce::jmax (0, heldNotes - 1);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) heldNotes = 0;
    }

    for (int i = 0; i < modCount.load(); ++i)
        mods[(size_t) i]->gateNotes.store (heldNotes);

    learnMidi (midi);
    advanceModulators (buffer);
    applyPoolToHosted();

    const bool watched = tapUsers.load (std::memory_order_relaxed) > 0;

    if (watched)
        inputTap.push (buffer, getMainBusNumInputChannels());

    graph.processBlock (buffer, midi);
    sendMidiFeedback (midi);

    if (watched)
        outputTap.push (buffer, getMainBusNumOutputChannels());

    if (recording.load (std::memory_order_relaxed))
    {
        const juce::ScopedTryLock lock (recLock);

        if (lock.isLocked() && recWriter != nullptr)
            recWriter->write (buffer.getArrayOfReadPointers(), buffer.getNumSamples());
    }
}

bool UltrapatcherProcessor::startRecording (const juce::File& file)
{
    stopRecording();
    const int channels = juce::jlimit (1, 2, getMainBusNumOutputChannels());
    file.deleteFile();
    auto stream = file.createOutputStream();

    if (stream == nullptr || getSampleRate() <= 0.0)
        return false;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (stream.get(), getSampleRate(), (unsigned int) channels, 24, {}, 0));

    if (writer == nullptr)
        return false;

    stream.release();
    recThread.startThread();
    const juce::ScopedLock lock (recLock);
    recWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), recThread, 32768);
    recFile = file;
    recording = true;
    return true;
}

void UltrapatcherProcessor::stopRecording()
{
    recording = false;
    {
        const juce::ScopedLock lock (recLock);
        recWriter.reset();   // flushes and closes the file
    }
    recThread.stopThread (2000);
}

juce::AudioProcessorEditor* UltrapatcherProcessor::createEditor()
{
    return new UltrapatcherShell (*this);
}

//==============================================================================
void UltrapatcherProcessor::startScan (bool customFoldersOnly)
{
    if (scanning.load())
        return;

    if (customFoldersOnly && settings.scanFolders.isEmpty())
    {
        lastError = "Add a scan folder in Settings first";
        sendChangeMessage();
        return;
    }

    lastError.clear();
    scanning = true;

    scanThread = std::make_unique<ScanThread> (*this, customFoldersOnly, settings.scanFolders);
    scanThread->startThread();
    sendChangeMessage();
}

void UltrapatcherProcessor::scanFinished()
{
    savePluginList();
    scanning = false;
    sendChangeMessage();
}

void UltrapatcherProcessor::savePluginList()
{
    if (auto xml = knownPlugins.createXml())
        xml->writeTo (getSupportDirectory().getChildFile ("plugins.xml"));
}

void UltrapatcherProcessor::saveSettings()
{
    settings.save (getSupportDirectory().getChildFile ("settings.xml"));
}

void UltrapatcherProcessor::addScanFolder (const juce::File& folder)
{
    if (! folder.isDirectory())
        return;

    settings.scanFolders.addIfNotAlreadyThere (folder.getFullPathName());
    saveSettings();
    sendChangeMessage();
}

void UltrapatcherProcessor::removeScanFolder (int index)
{
    if (! juce::isPositiveAndBelow (index, settings.scanFolders.size()))
        return;

    settings.scanFolders.remove (index);
    saveSettings();
    sendChangeMessage();
}

void UltrapatcherProcessor::setCheckUpdates (bool shouldCheck)
{
    settings.checkUpdates = shouldCheck;
    saveSettings();
}

void UltrapatcherProcessor::setSkippedVersion (const juce::String& tag)
{
    settings.skippedVersion = tag;
    saveSettings();
}

void UltrapatcherProcessor::setWindowAlwaysOnTop (bool shouldBeOnTop)
{
    if (settings.windowAlwaysOnTop == shouldBeOnTop)
        return;

    settings.windowAlwaysOnTop = shouldBeOnTop;
    saveSettings();
    sendChangeMessage();
}

void UltrapatcherProcessor::setCardParamsShown (bool shown)
{
    if (settings.cardParams == shown)
        return;

    settings.cardParams = shown;
    saveSettings();
    sendChangeMessage();
}

void UltrapatcherProcessor::setCpuShown (bool shown)
{
    if (settings.showCpu == shown)
        return;

    settings.showCpu = shown;
    saveSettings();
    sendChangeMessage();
}

void UltrapatcherProcessor::setParameterStripShown (bool shown)
{
    if (settings.parameterStrip == shown)
        return;

    settings.parameterStrip = shown;
    saveSettings();
    sendChangeMessage();
}

// Loads a plugin from a file path. The file is probed through the same JUCE

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    auto* p = new UltrapatcherProcessor();
    p->startOscFromSettings();
    return p;
}
