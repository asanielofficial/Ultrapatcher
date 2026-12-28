#pragma once

#include <juce_core/juce_core.h>

// User settings, persisted as settings.xml in the support directory.
// Message thread only.
struct UltrapatcherSettings
{
    juce::StringArray scanFolders;     // extra folders scanned for plugins
    bool windowAlwaysOnTop = false;    // keep the hosted plugin's window pinned on top
    juce::String presetFolder;         // empty: the default folder in the support directory
    bool midiFeedback = false;         // send the value of MIDI-mapped macros back out as CC messages
    int oscPort = 0;                   // listen for OSC on this UDP port; 0 is off
    bool cardParams = true;            // a searchable parameter list on every rack card and patch node
    bool showCpu = true;               // CPU load on the patch (the whole patch, and each module or nested patch)
    bool parameterStrip = true;        // a searchable parameter list under module and plugin windows
    bool checkUpdates = true;          // look for a newer Ultrapatcher when it starts
    juce::String skippedVersion;       // an update the user chose not to be asked about again

    void load (const juce::File& file)
    {
        auto xml = juce::parseXML (file);

        if (xml == nullptr || ! xml->hasTagName ("UltrapatcherSettings"))
            return;

        scanFolders.clear();

        if (auto* folders = xml->getChildByName ("SCAN_FOLDERS"))
            for (auto* e : folders->getChildWithTagNameIterator ("FOLDER"))
                if (auto path = e->getStringAttribute ("path"); path.isNotEmpty())
                    scanFolders.addIfNotAlreadyThere (path);

        windowAlwaysOnTop = xml->getBoolAttribute ("windowAlwaysOnTop", false);
        presetFolder = xml->getStringAttribute ("presetFolder");
        checkUpdates = xml->getBoolAttribute ("checkUpdates", true);
        parameterStrip = xml->getBoolAttribute ("parameterStrip", true);
        showCpu = xml->getBoolAttribute ("showCpu", true);
        cardParams = xml->getBoolAttribute ("cardParams", true);
        midiFeedback = xml->getBoolAttribute ("midiFeedback", false);
        oscPort = xml->getIntAttribute ("oscPort", 0);
        skippedVersion = xml->getStringAttribute ("skippedVersion");
    }

    bool save (const juce::File& file) const
    {
        juce::XmlElement xml ("UltrapatcherSettings");
        xml.setAttribute ("version", 1);
        xml.setAttribute ("windowAlwaysOnTop", windowAlwaysOnTop);
        xml.setAttribute ("presetFolder", presetFolder);
        xml.setAttribute ("checkUpdates", checkUpdates);
        xml.setAttribute ("parameterStrip", parameterStrip);
        xml.setAttribute ("showCpu", showCpu);
        xml.setAttribute ("cardParams", cardParams);
        xml.setAttribute ("midiFeedback", midiFeedback);
        xml.setAttribute ("oscPort", oscPort);
        xml.setAttribute ("skippedVersion", skippedVersion);

        auto* folders = xml.createNewChildElement ("SCAN_FOLDERS");

        for (const auto& path : scanFolders)
            folders->createNewChildElement ("FOLDER")->setAttribute ("path", path);

        return xml.writeTo (file);
    }
};
