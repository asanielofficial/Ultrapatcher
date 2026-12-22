#pragma once

#include <juce_data_structures/juce_data_structures.h>

// How the interface is arranged and how it opens. Kept in ui.settings, apart
// from presets, and read again before every change so instances do not undo
// each other. Message thread only.
struct UiOptions
{
    enum StartView { asSaved, patchView, panelView };

    int zoom = 100;                     // percent
    int leftWidth = 290, bottomHeight = 190;
    bool showLeft = true, showBottom = true;

    int startView = asSaved;
    bool startOnParameters = false, startOnModulators = false;
    bool rememberSize = true;
    int width = 1240, height = 700;     // the last window size, before zoom

    bool snap = true, showGrid = true;
    int grid = 8;

    bool cleanWires = false;            // patcher cords run in tidy right-angle lanes
    int buttonStyle = 0;                // toolbar buttons: 0 icon and text, 1 icon only, 2 text only

    static UiOptions load (const juce::File& file)
    {
        juce::PropertiesFile f (file, juce::PropertiesFile::Options());
        UiOptions o;
        o.zoom = juce::jlimit (50, 200, f.getIntValue ("zoom", o.zoom));
        o.leftWidth = juce::jlimit (220, 480, f.getIntValue ("leftWidth", o.leftWidth));
        o.bottomHeight = juce::jlimit (180, 420, f.getIntValue ("bottomHeight", o.bottomHeight));
        o.showLeft = f.getBoolValue ("showLeft", o.showLeft);
        o.showBottom = f.getBoolValue ("showBottom", o.showBottom);
        o.startView = juce::jlimit (0, 2, f.getIntValue ("startView", o.startView));
        o.startOnParameters = f.getBoolValue ("startOnParameters", o.startOnParameters);
        o.startOnModulators = f.getBoolValue ("startOnModulators", o.startOnModulators);
        o.rememberSize = f.getBoolValue ("rememberSize", o.rememberSize);
        o.width = juce::jlimit (1120, 2200, f.getIntValue ("width", o.width));
        o.height = juce::jlimit (580, 1400, f.getIntValue ("height", o.height));
        o.snap = f.getBoolValue ("snap", o.snap);
        o.showGrid = f.getBoolValue ("showGrid", o.showGrid);
        o.grid = juce::jlimit (4, 32, f.getIntValue ("grid", o.grid));
        o.buttonStyle = juce::jlimit (0, 2, f.getIntValue ("buttonStyle", o.buttonStyle));
        o.cleanWires = f.getBoolValue ("cleanWires", o.cleanWires);
        return o;
    }

    void save (const juce::File& file) const
    {
        juce::PropertiesFile f (file, juce::PropertiesFile::Options());
        f.setValue ("zoom", zoom);
        f.setValue ("leftWidth", leftWidth);
        f.setValue ("bottomHeight", bottomHeight);
        f.setValue ("showLeft", showLeft);
        f.setValue ("showBottom", showBottom);
        f.setValue ("startView", startView);
        f.setValue ("startOnParameters", startOnParameters);
        f.setValue ("startOnModulators", startOnModulators);
        f.setValue ("rememberSize", rememberSize);
        f.setValue ("width", width);
        f.setValue ("height", height);
        f.setValue ("snap", snap);
        f.setValue ("showGrid", showGrid);
        f.setValue ("grid", grid);
        f.setValue ("buttonStyle", buttonStyle);
        f.setValue ("cleanWires", cleanWires);
        f.saveIfNeeded();
    }

    // load, change, save
    template <typename Change>
    static UiOptions update (const juce::File& file, Change&& change)
    {
        auto o = load (file);
        change (o);
        o.save (file);
        return o;
    }
};
