#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

// A small scrollable parameter list with a search box, for sitting on a rack card or a patch node:
// one slim bar per parameter showing its name and value, drag to change, double-click for the default.
class CardParams : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    CardParams (UltrapatcherProcessor& p, NodeUid u) : proc (p), uid (u)
    {
        search.setTextToShowWhenEmpty ("Search parameters", theme::muted());
        search.setFont (juce::FontOptions (12.0f));
        search.setIndents (4, 2);
        search.onTextChange = [this] { rebuild(); };
        addAndMakeVisible (search);

        list.setRowHeight (kRow);
        list.setOutlineThickness (0);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.getVerticalScrollBar().setAutoHide (true);
        addAndMakeVisible (list);

        rebuild();
        startTimerHz (8);
    }

    ~CardParams() override { list.setModel (nullptr); }

    NodeUid getNode() const { return uid; }

    void resized() override
    {
        auto r = getLocalBounds();
        search.setBounds (r.removeFromTop (kSearch));
        r.removeFromTop (2);
        list.setBounds (r);
    }

    static constexpr int kSearch = 22, kRow = 20;

private:
    class Row : public juce::Component
    {
    public:
        Row()
        {
            bar.setSliderStyle (juce::Slider::LinearBar);
            bar.setTextBoxIsEditable (false);
            bar.setRange (0.0, 1.0, 0.0);
            bar.setPopupDisplayEnabled (false, false, nullptr);
            bar.onDragStart = [this] { if (param != nullptr) param->beginChangeGesture(); };
            bar.onDragEnd   = [this] { if (param != nullptr) param->endChangeGesture(); };
            bar.onValueChange = [this]
            {
                if (param != nullptr && ! pulling)
                    param->setValueNotifyingHost ((float) bar.getValue());
            };
            bar.textFromValueFunction = [this] (double v)
            {
                if (param == nullptr)
                    return juce::String();

                const auto value = param->getText ((float) v, 14).trim();
                return param->getName (24) + (value.isEmpty() ? juce::String() : "  " + value);
            };
            addAndMakeVisible (bar);
        }

        void set (juce::AudioProcessorParameter* p)
        {
            param = p;

            if (p != nullptr)
            {
                const int steps = p->getNumSteps();
                bar.setRange (0.0, 1.0, p->isDiscrete() && steps > 1 && steps < 1000 ? 1.0 / (steps - 1) : 0.0);
                bar.setDoubleClickReturnValue (true, p->getDefaultValue());
            }

            pull();
        }

        void pull()
        {
            if (param == nullptr || bar.isMouseButtonDown())
                return;

            pulling = true;
            bar.setValue (param->getValue(), juce::dontSendNotification);
            bar.updateText();
            pulling = false;
        }

        void resized() override { bar.setBounds (getLocalBounds().reduced (1, 1)); }

    private:
        juce::Slider bar;
        juce::AudioProcessorParameter* param = nullptr;
        bool pulling = false;
    };

    juce::AudioProcessor* processor() const { return proc.getNodeProcessor (uid); }

    void rebuild()
    {
        shown.clear();

        if (auto* pr = processor())
        {
            const auto& params = pr->getParameters();
            const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), " ", "");

            for (int i = 0; i < params.size(); ++i)
            {
                auto* p = params[i];

                if (p->getName (48).isEmpty() || (! p->isAutomatable() && words.isEmpty()))
                    continue;

                const auto name = p->getName (48).toLowerCase();
                bool match = true;

                for (const auto& w : words)
                    if (! name.contains (w))
                        match = false;

                if (match)
                    shown.push_back (i);
            }

            builtFor = params.size();
        }

        list.setModel (this);
        list.updateContent();
        list.repaint();
    }

    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}

    juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override
    {
        auto* pr = processor();

        if (pr == nullptr || ! juce::isPositiveAndBelow (row, (int) shown.size()) || shown[(size_t) row] >= pr->getParameters().size())
        {
            delete existing;
            return nullptr;
        }

        auto* r = dynamic_cast<Row*> (existing);

        if (r == nullptr)
        {
            delete existing;
            r = new Row();
        }

        r->set (pr->getParameters()[shown[(size_t) row]]);
        return r;
    }

    void timerCallback() override
    {
        if (! isShowing())
            return;

        if (auto* pr = processor())
            if (pr->getParameters().size() != builtFor)
                rebuild();

        for (int i = 0; i < list.getNumRowsOnScreen() + 2; ++i)
            if (auto* r = dynamic_cast<Row*> (list.getComponentForRowNumber (list.getRowContainingPosition (0, 0) + i)))
                r->pull();
    }

    UltrapatcherProcessor& proc;
    NodeUid uid;
    juce::TextEditor search;
    juce::ListBox list { "cardparams", this };
    std::vector<int> shown;
    int builtFor = -1;
};
