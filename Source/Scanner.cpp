// UltrapatcherScanner: probes plugin files in a process of its own, so a plugin
// that crashes or hangs while it is being scanned cannot take Ultrapatcher down.
//
//   UltrapatcherScanner <format name> <list file> <output folder>
//
// The list file holds one file (or LV2 URI) per line. For line N the result is
// written to <output folder>/N.xml, even when it is empty, so the app can tell
// how far we got if this process dies.

#include "PluginFormats.h"

int main (int argc, char** argv)
{
    if (argc < 4)
        return 2;

    juce::ScopedJuceInitialiser_GUI init;

    juce::AudioPluginFormatManager formats;
    registerHostedFormats (formats);

    juce::AudioPluginFormat* format = nullptr;

    for (auto* f : formats.getFormats())
        if (f->getName() == argv[1])
            format = f;

    if (format == nullptr)
        return 3;

    juce::StringArray items;
    items.addLines (juce::File (juce::String::fromUTF8 (argv[2])).loadFileAsString());
    const juce::File out (juce::String::fromUTF8 (argv[3]));

    for (int i = 0; i < items.size(); ++i)
    {
        juce::OwnedArray<juce::PluginDescription> found;

        if (items[i].isNotEmpty())
            format->findAllTypesForFile (found, items[i]);

        juce::XmlElement root ("SCAN");

        for (auto* d : found)
            root.addChildElement (d->createXml().release());

        const auto tmp = out.getChildFile (juce::String (i) + ".tmp");
        const auto done = out.getChildFile (juce::String (i) + ".xml");
        tmp.replaceWithText (root.toString());
        tmp.moveFileTo (done);
    }

    return 0;
}
