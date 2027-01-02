#include "ParameterBrowser.h"
#include "MappingEditor.h"
#include "PluginSearch.h"

namespace
{
    constexpr float kRotaryStart = juce::MathConstants<float>::pi * 1.25f;
    constexpr float kRotaryEnd   = juce::MathConstants<float>::pi * 2.75f;
}

//==============================================================================
class ParameterBrowser::Row : public juce::Component,
                              public juce::DragAndDropTarget
{
public:
    explicit Row (ParameterBrowser& ownerBrowser) : owner (ownerBrowser), proc (ownerBrowser.proc)
    {
        addAndMakeVisible (knob);
        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        knob.setRange (0.0, 1.0, 0.0);
        knob.setRotaryParameters (kRotaryStart, kRotaryEnd, true);

        knob.onDragStart = [this] { if (auto* p = param()) p->beginChangeGesture(); };
        knob.onDragEnd   = [this] { if (auto* p = param()) p->endChangeGesture(); };
        knob.onValueChange = [this]
        {
            if (updating)
                return;

            if (auto* p = param())
                p->setValueNotifyingHost ((float) knob.getValue());
        };
    }

    void bind (NodeUid newUid, int newIndex)
    {
        uid = newUid;
        index = newIndex;

        if (auto* p = param())
        {
            name = p->getName (64);
            knob.setDoubleClickReturnValue (true, p->getDefaultValue());
        }

        update (true);
    }

    // Keeps the row in step with the plugin: values move on their own when a
    // modulator or the plugin's own window changes them.
    void update (bool force)
    {
        auto* p = param();

        if (p == nullptr)
            return;

        const float value = p->getValue();
        const auto text = p->getText (value, 24);
        const auto current = proc.getMappingsForParam (uid, index);

        bool mappingsChanged = current.size() != mappings.size();

        for (size_t i = 0; i < current.size() && ! mappingsChanged; ++i)
            mappingsChanged = current[i].slot != mappings[i].slot
                           || ! juce::approximatelyEqual (current[i].rangeMin, mappings[i].rangeMin)
                           || ! juce::approximatelyEqual (current[i].rangeMax, mappings[i].rangeMax);

        if (! force && ! mappingsChanged && text == valueText && juce::approximatelyEqual (value, shownValue))
            return;

        shownValue = value;
        valueText = text;
        mappings = current;

        if (! knob.isMouseButtonDown())
        {
            const juce::ScopedValueSetter<bool> guard (updating, true);
            knob.setValue (value, juce::dontSendNotification);
        }

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f, 1.0f);

        const auto& p = theme::pal();
        g.fillAll (p.window);
        g.setColour (p.text.withAlpha (0.12f));
        g.fillRect (0, getHeight() - 1, getWidth(), 1);

        if (dragOver)
        {
            g.setColour (p.selection.withAlpha (0.25f));
            g.fillRect (r);
            g.setColour (theme::readableOn (p.selection, p.window));
            g.drawRect (r, 1.5f);
        }

        auto text = getLocalBounds().reduced (8, 4);
        text.removeFromLeft (kKnobSize + 16);

        g.setColour (p.text);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.drawText (name, text.removeFromTop (20), juce::Justification::centredLeft, true);

        g.setColour (p.text.interpolatedWith (p.window, 0.2f));
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawText (valueText, text.removeFromTop (18), juce::Justification::centredLeft, true);
    }

    // The rings: one arc around the knob for each source, covering the range
    // that source sweeps the parameter through.
    void paintOverChildren (juce::Graphics& g) override
    {
        const auto kb = knob.getBounds().toFloat();
        const auto centre = kb.getCentre();
        const float baseRadius = kb.getWidth() * 0.5f + 1.0f;

        for (size_t i = 0; i < mappings.size() && i < 4; ++i)
        {
            const auto& m = mappings[i];
            const float lo = juce::jmin (m.rangeMin, m.rangeMax), hi = juce::jmax (m.rangeMin, m.rangeMax);
            const float a0 = kRotaryStart + lo * (kRotaryEnd - kRotaryStart);
            const float a1 = kRotaryStart + hi * (kRotaryEnd - kRotaryStart);
            const float radius = baseRadius + 2.5f * (float) i;

            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, a0, juce::jmax (a1, a0 + 0.04f), true);
            g.setColour (theme::readableOn (sourceColour (m.slot), theme::pal().window, 2.0f));
            g.strokePath (arc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void resized() override
    {
        knob.setBounds (14, (getHeight() - kKnobSize) / 2, kKnobSize, kKnobSize);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showMenu();
    }

    // Drag the row itself (not its knob) to put the parameter on the front panel.
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.getDistanceFromDragStart() < 6 || param() == nullptr)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! container->isDragAndDropActive())
                container->startDragging (makeParamDrag (uid, index), this,
                                          makeSourceDragImage (name, juce::Colour (0xffe8eaed)));
    }

    // DragAndDropTarget: a knob or modulator dropped here is mapped.
    bool isInterestedInDragSource (const SourceDetails& details) override
    {
        return readSourceDrag (details.description) >= 0 && param() != nullptr;
    }

    void itemDragEnter (const SourceDetails&) override { setDragOver (true); }
    void itemDragExit (const SourceDetails&) override { setDragOver (false); }

    void itemDropped (const SourceDetails& details) override
    {
        setDragOver (false);

        if (const int slot = readSourceDrag (details.description); slot >= 0)
            proc.addTarget (slot, uid, index, juce::ModifierKeys::currentModifiers.isCommandDown());
    }

private:
    static constexpr int kKnobSize = 30;

    juce::AudioProcessorParameter* param() const
    {
        if (auto* p = proc.getNodeProcessor (uid))
            if (juce::isPositiveAndBelow (index, p->getParameters().size()))
                return p->getParameters()[index];

        return nullptr;
    }

    void setDragOver (bool over)
    {
        dragOver = over;
        repaint();
    }

    bool isMappedFrom (int slot) const
    {
        for (const auto& m : mappings)
            if (m.slot == slot)
                return true;

        return false;
    }

    void showMenu()
    {
        juce::PopupMenu knobMenu, modMenu;
        const auto menuColour = getLookAndFeel().findColour (juce::PopupMenu::backgroundColourId);

        for (int k : proc.getShownMacros())
            knobMenu.addColouredItem (100 + k, proc.getSourceName (k), theme::readableOn (proc.getSourceColour (k), menuColour, 4.5f),
                                      true, isMappedFrom (k));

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

        juce::Component::SafePointer<Row> safeThis (this);

        menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis] (int result)
        {
            if (safeThis == nullptr || result == 0)
                return;

            auto& self = *safeThis;

            if (result == 1)
            {
                juce::CallOutBox::launchAsynchronously (makeParamMappingEditor (self.proc, self.uid, self.index),
                                                        self.getScreenBounds(), nullptr);
            }
            else if (result == 2)
            {
                self.proc.clearMappingsForParam (self.uid, self.index);
            }
            else
            {
                const int slot = result >= 2000 ? UltrapatcherProcessor::modSlot (result - 2000) : result - 100;

                // picking a source that is already mapped removes it
                bool removed = false;

                for (const auto& m : self.proc.getMappingsForParam (self.uid, self.index))
                    if (m.slot == slot)
                    {
                        self.proc.removeTarget (m.slot, m.targetIndex);
                        removed = true;
                        break;
                    }

                if (! removed)
                    self.proc.addTarget (slot, self.uid, self.index, juce::ModifierKeys::currentModifiers.isCommandDown());
            }
        });
    }

    ParameterBrowser& owner;
    UltrapatcherProcessor& proc;
    NodeUid uid = 0;
    int index = -1;
    juce::String name, valueText;
    float shownValue = -1.0f;
    bool updating = false, dragOver = false;
    std::vector<UltrapatcherProcessor::ParamMapping> mappings;
    juce::Slider knob;
};

//==============================================================================
ParameterBrowser::ParameterBrowser (UltrapatcherProcessor& p) : proc (p)
{
    addAndMakeVisible (title);
    addAndMakeVisible (nodeBox);
    addAndMakeVisible (searchBox);
    addAndMakeVisible (listBox);

    title.setFont (juce::Font (juce::FontOptions (13.0f)));
    title.setJustificationType (juce::Justification::centredRight);
    title.setMinimumHorizontalScale (1.0f);

    nodeBox.setTextWhenNothingSelected ("Choose a node...");
    nodeBox.onChange = [this]
    {
        const int id = nodeBox.getSelectedId();
        setNode (id <= 1 ? 0 : (NodeUid) (id - 10));
    };

    searchBox.setFont (juce::Font (juce::FontOptions (15.0f)));
    searchBox.onTextChange = [this] { rebuild(); listBox.scrollToEnsureRowIsOnscreen (0); };
    searchBox.onEscapeKey  = [this] { searchBox.clear(); };

    listBox.setRowHeight (52);
    listBox.setOutlineThickness (1);

    rebuild();
    lookAndFeelChanged();
}

void ParameterBrowser::lookAndFeelChanged()
{
    title.setColour (juce::Label::textColourId, theme::muted());
    theme::refreshEditor (searchBox, "Search parameters...");
}

ParameterBrowser::~ParameterBrowser()
{
    stopTimer();
}

void ParameterBrowser::setNode (NodeUid uid)
{
    if (uid == node)
        return;

    node = uid;
    builtForGeneration = -1;
    populateNodes();
    rebuild();
    listBox.scrollToEnsureRowIsOnscreen (0);
}

void ParameterBrowser::setSearchText (const juce::String& text)
{
    searchBox.setText (text, false);
    rebuild();
    listBox.scrollToEnsureRowIsOnscreen (0);
}

void ParameterBrowser::refresh()
{
    populateNodes();
    auto* processor = proc.getNodeProcessor (node);

    if (node != 0 && processor == nullptr)
    {
        node = 0;
        rebuild();
        return;
    }

    // Plugins keep their parameter list; a nested rack's knob names change as
    // it is edited, so it is read again every time.
    const int count = processor != nullptr ? processor->getParameters().size() : 0;
    const bool nested = dynamic_cast<UltrapatcherProcessor*> (processor) != nullptr;

    if (nested || count != builtForCount || proc.getPatchGeneration() != builtForGeneration)
        rebuild();
}

void ParameterBrowser::rebuild()
{
    all.clear();
    shown.clear();

    auto* processor = proc.getNodeProcessor (node);

    if (processor != nullptr)
    {
        const auto& params = processor->getParameters();

        for (int i = 0; i < params.size(); ++i)
            if (params[i]->isAutomatable())
                all.push_back ({ i, params[i]->getName (64) });

        builtForCount = params.size();
    }
    else
    {
        builtForCount = 0;
    }

    builtForGeneration = proc.getPatchGeneration();

    const auto terms = splitSearchTerms (searchBox.getText());

    for (const auto& e : all)
    {
        bool hit = true;

        for (const auto& term : terms)
            hit = hit && e.name.containsIgnoreCase (term);

        if (hit)
            shown.push_back (e);
    }

    title.setText (processor == nullptr ? juce::String()
                                        : juce::String ((int) shown.size()) + (terms.isEmpty() ? juce::String() : " of " + juce::String ((int) all.size())),
                   juce::dontSendNotification);

    searchBox.setEnabled (processor != nullptr);
    listBox.updateContent();
    listBox.repaint();
}

juce::Component* ParameterBrowser::refreshComponentForRow (int row, bool, juce::Component* existing)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size()))
    {
        delete existing;
        return nullptr;
    }

    auto* r = dynamic_cast<Row*> (existing);

    if (r == nullptr)
    {
        delete existing;
        r = new Row (*this);
    }

    r->bind (node, shown[(size_t) row].index);
    return r;
}

void ParameterBrowser::paintOverChildren (juce::Graphics& g)
{
    if (node == 0)
    {
        g.setColour (theme::pal().text.interpolatedWith (theme::pal().window, 0.35f));
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.drawFittedText ("Pick a node above, or click one in the patch, to see its parameters.",
                          listBox.getBounds().reduced (24), juce::Justification::centred, 4);
    }
}

void ParameterBrowser::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
    theme::frame (g, listBox);
}

void ParameterBrowser::setEmbedded (bool shouldEmbed)
{
    embedded = shouldEmbed;
    nodeBox.setVisible (! embedded);
    resized();
}

void ParameterBrowser::resized()
{
    auto area = getLocalBounds();
    auto head = area.removeFromTop (embedded ? 0 : 26);
    title.setBounds (head.removeFromRight (60));
    nodeBox.setBounds (head);
    area.removeFromTop (embedded ? 0 : 4);
    auto searchRow = area.removeFromTop (28);

    if (embedded)
        title.setBounds (searchRow.removeFromRight (64));

    searchBox.setBounds (searchRow);
    area.removeFromTop (6);
    listBox.setBounds (area.reduced (2));
}

void ParameterBrowser::visibilityChanged()
{
    if (isVisible())
        startTimerHz (15);
    else
        stopTimer();
}

void ParameterBrowser::timerCallback()
{
    const int first = listBox.getRowContainingPosition (0, 0);

    if (first < 0)
        return;

    int last = listBox.getRowContainingPosition (0, listBox.getHeight() - 1);

    if (last < 0)
        last = (int) shown.size() - 1;

    for (int row = first; row <= last; ++row)
        if (auto* r = dynamic_cast<Row*> (listBox.getComponentForRowNumber (row)))
            r->update (false);
}

// The picker lists every node with parameters, and the modulators. Rebuilt only
// when that list changes.
void ParameterBrowser::populateNodes()
{
    const auto chains = proc.getChains();
    juce::String signature;
    std::vector<std::pair<int, juce::String>> items;

    for (const auto& n : proc.getPatchNodes())
    {
        if (n.isIO)
            continue;

        auto label = n.name;

        if (n.subtitle == "Chain mixer")
            for (const auto& c : chains)
                if (c.stripUid == n.uid)
                    label = c.name + " mixer";

        items.emplace_back ((int) n.uid + 10, label);
    }

    for (int m : proc.getShownModulators())
        items.emplace_back ((int) (kModUidBase + (NodeUid) m) + 10, "Modulator " + juce::String (m + 1));

    for (const auto& [id, label] : items)
        signature << id << ":" << label << ";";

    if (signature != nodeSignature)
    {
        nodeSignature = signature;
        nodeBox.clear (juce::dontSendNotification);

        for (const auto& [id, label] : items)
            nodeBox.addItem (label, id);
    }

    nodeBox.setSelectedId (node == 0 ? 0 : (int) node + 10, juce::dontSendNotification);
}
