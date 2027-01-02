#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include "SourceColours.h"
#include "MappingEditor.h"
#include "MidiLearnUi.h"
#include "Visualizer.h"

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

        // a visualizer module shows its picture here instead of a list of parameters
        if (auto* provider = dynamic_cast<TapProvider*> (proc.getNodeProcessor (uid)); provider != nullptr && provider->getTapSource() != nullptr)
        {
            viz = std::make_unique<Visualizer> (nullptr);
            viz->setSource (provider->getTapSource());
            viz->useModuleSettings (true);
            viz->configureColour (theme::pal().selection);
            addAndMakeVisible (*viz);
            search.setVisible (false);
            list.setVisible (false);
            startTimerHz (20);
            return;
        }

        rebuild();
        startTimerHz (8);
    }

    ~CardParams() override { list.setModel (nullptr); }

    NodeUid getNode() const { return uid; }

    void resized() override
    {
        auto r = getLocalBounds();

        if (viz != nullptr)
        {
            viz->setBounds (r);
            return;
        }

        search.setBounds (r.removeFromTop (kSearch));
        r.removeFromTop (2);
        list.setBounds (r);
    }

    static constexpr int kSearch = 22, kRow = 20;

private:
    // One slim row: a grip to drag the parameter onto the panel, the value bar, and a dot per source mapped to it.
    // Drop a macro or modulator on it to map; right-click for the same menu as the Parameters list.
    class Row : public juce::Component, public juce::DragAndDropTarget
    {
    public:
        explicit Row (UltrapatcherProcessor& p) : proc (p)
        {
            bar.setSliderStyle (juce::Slider::LinearBar);
            bar.setTextBoxIsEditable (false);
            bar.setRange (0.0, 1.0, 0.0);
            bar.setPopupDisplayEnabled (false, false, nullptr);
            bar.onDragStart = [this] { if (auto* q = param()) q->beginChangeGesture(); };
            bar.onDragEnd   = [this] { if (auto* q = param()) q->endChangeGesture(); };
            bar.onValueChange = [this]
            {
                if (auto* q = param(); q != nullptr && ! pulling)
                    q->setValueNotifyingHost ((float) bar.getValue());
            };
            bar.textFromValueFunction = [this] (double v)
            {
                auto* q = param();

                if (q == nullptr)
                    return juce::String();

                const auto value = q->getText ((float) v, 14).trim();
                return q->getName (24) + (value.isEmpty() ? juce::String() : "  " + value);
            };
            addAndMakeVisible (bar);
            bar.addMouseListener (this, false);   // right-click on the bar opens the menu too
        }

        void set (NodeUid u, int i)
        {
            uid = u;
            index = i;

            if (auto* q = param())
            {
                const int steps = q->getNumSteps();
                bar.setRange (0.0, 1.0, q->isDiscrete() && steps > 1 && steps < 1000 ? 1.0 / (steps - 1) : 0.0);
                bar.setDoubleClickReturnValue (true, q->getDefaultValue());
            }

            pull();
        }

        void pull()
        {
            if (auto* q = param(); q != nullptr && ! bar.isMouseButtonDown())
            {
                pulling = true;
                bar.setValue (q->getValue(), juce::dontSendNotification);
                bar.updateText();
                pulling = false;
            }

            auto now = proc.getMappingsForParam (uid, index);

            if (now.size() != mappings.size())
                repaint();

            mappings = std::move (now);
        }

        void resized() override { bar.setBounds (getLocalBounds().withTrimmedLeft (kGrip).reduced (1, 1)); }

        void paint (juce::Graphics& g) override
        {
            g.setColour (dragOver ? theme::pal().selection : theme::muted());

            for (int dy = 0; dy < 3; ++dy)
                for (int dx = 0; dx < 2; ++dx)
                    g.fillRect (3 + dx * 4, getHeight() / 2 - 5 + dy * 4, 2, 2);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            // a dot at the right for each macro or modulator that moves this parameter
            int x = getWidth() - 6;

            for (const auto& m : mappings)
            {
                g.setColour (theme::readableOn (sourceColour (m.slot), theme::pal().window, 2.0f));
                g.fillEllipse ((float) x - 3.0f, (float) getHeight() * 0.5f - 3.0f, 6.0f, 6.0f);
                x -= 8;
            }

            if (dragOver)
            {
                g.setColour (theme::pal().selection);
                g.drawRect (getLocalBounds(), 2);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
                showMenu();
        }

        // the bar takes the wheel; it must not also scroll the list behind it
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            if (e.originalComponent != &bar)
                juce::Component::mouseWheelMove (e, wheel);
        }

        // drag the grip to put the parameter on the front panel
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.eventComponent != this || e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6 || param() == nullptr)
                return;

            if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
                if (! container->isDragAndDropActive())
                    container->startDragging (makeParamDrag (uid, index), this,
                                              makeSourceDragImage (param()->getName (48), juce::Colour (0xffe8eaed)));
        }

        bool isInterestedInDragSource (const SourceDetails& d) override { return readSourceDrag (d.description) >= 0 && param() != nullptr; }
        void itemDragEnter (const SourceDetails&) override { dragOver = true; repaint(); }
        void itemDragExit (const SourceDetails&) override { dragOver = false; repaint(); }

        void itemDropped (const SourceDetails& d) override
        {
            dragOver = false;
            repaint();

            if (const int slot = readSourceDrag (d.description); slot >= 0)
                proc.addTarget (slot, uid, index, juce::ModifierKeys::currentModifiers.isCommandDown());
        }

    private:
        static constexpr int kGrip = 14;

        juce::AudioProcessorParameter* param() const
        {
            if (auto* pr = proc.getNodeProcessor (uid))
                if (juce::isPositiveAndBelow (index, pr->getParameters().size()))
                    return pr->getParameters()[index];

            return nullptr;
        }

        bool isMappedFrom (int slot) const
        {
            for (const auto& m : mappings)
                if (m.slot == slot)
                    return true;

            return false;
        }

        // MIDI drives macros, so learning a bar uses the macro already mapped to it, or makes a new one named after it
        void midiLearn()
        {
            int slot = -1;

            for (const auto& m : mappings)
                if (UltrapatcherProcessor::isMacroSlot (m.slot))
                {
                    slot = m.slot;
                    break;
                }

            if (slot < 0)
            {
                slot = proc.addMacro();

                if (slot < 0)
                    return;

                if (auto* q = param())
                    proc.setSlotCustomName (slot, q->getName (32));

                proc.addTarget (slot, uid, index, juce::ModifierKeys::currentModifiers.isCommandDown());
            }

            proc.startMidiLearn (slot);
            juce::CallOutBox::launchAsynchronously (std::make_unique<MidiBindingEditor> (proc, slot), getScreenBounds(), nullptr);
        }

        void showMenu()
        {
            juce::PopupMenu knobMenu, modMenu;
            const auto menuColour = getLookAndFeel().findColour (juce::PopupMenu::backgroundColourId);

            for (int k : proc.getShownMacros())
                knobMenu.addColouredItem (100 + k, proc.getSourceName (k), theme::readableOn (proc.getSourceColour (k), menuColour, 4.5f), true, isMappedFrom (k));

            for (int m : proc.getShownModulators())
                modMenu.addColouredItem (2000 + m, proc.getSourceName (UltrapatcherProcessor::modSlot (m)),
                                         theme::readableOn (proc.getSourceColour (UltrapatcherProcessor::modSlot (m)), menuColour, 4.5f), true,
                                         isMappedFrom (UltrapatcherProcessor::modSlot (m)));

            juce::PopupMenu menu;
            menu.addSubMenu ("Map to macro", knobMenu);
            menu.addSubMenu ("Map to modulator", modMenu);
            menu.addSeparator();
            menu.addItem (1, "Edit ranges...", ! mappings.empty());
            menu.addItem (2, "Clear mappings", ! mappings.empty());
            menu.addItem (3, "Put on the front panel");
            menu.addSeparator();
            menu.addItem (4, "MIDI learn...");

            juce::Component::SafePointer<Row> safe (this);

            menu.showMenuAsync (juce::PopupMenu::Options(), [safe] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;

                auto& self = *safe;

                if (result == 1)
                    juce::CallOutBox::launchAsynchronously (makeParamMappingEditor (self.proc, self.uid, self.index), self.getScreenBounds(), nullptr);
                else if (result == 2)
                    self.proc.clearMappingsForParam (self.uid, self.index);
                else if (result == 4)
                    self.midiLearn();
                else if (result == 3)
                    self.proc.bindParamToNewWidget (self.uid, self.index, { 40, 40 });
                else
                {
                    const int slot = result >= 2000 ? UltrapatcherProcessor::modSlot (result - 2000) : result - 100;

                    for (const auto& m : self.proc.getMappingsForParam (self.uid, self.index))
                        if (m.slot == slot)
                        {
                            self.proc.removeTarget (m.slot, m.targetIndex);   // picking a mapped source removes it
                            return;
                        }

                    self.proc.addTarget (slot, self.uid, self.index, juce::ModifierKeys::currentModifiers.isCommandDown());
                }
            });
        }

        UltrapatcherProcessor& proc;
        NodeUid uid = 0;
        int index = -1;
        bool pulling = false, dragOver = false;
        std::vector<UltrapatcherProcessor::ParamMapping> mappings;
        juce::Slider bar;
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
            r = new Row (proc);
        }

        r->set (uid, shown[(size_t) row]);
        return r;
    }

    void timerCallback() override
    {
        if (! isShowing())
            return;

        if (viz != nullptr)
        {
            viz->tick();
            return;
        }

        if (auto* pr = processor())
            if (pr->getParameters().size() != builtFor)
                rebuild();

        for (int i = 0; i < list.getNumRowsOnScreen() + 2; ++i)
            if (auto* r = dynamic_cast<Row*> (list.getComponentForRowNumber (list.getRowContainingPosition (0, 0) + i)))
                r->pull();
    }

    UltrapatcherProcessor& proc;
    NodeUid uid;
    std::unique_ptr<Visualizer> viz;
    juce::TextEditor search;
    juce::ListBox list { "cardparams", this };
    std::vector<int> shown;
    int builtFor = -1;
};
