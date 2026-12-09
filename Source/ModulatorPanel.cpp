#include "ModulatorPanel.h"
#include "MappingEditor.h"

//==============================================================================
class ModulatorPanel::Cell : public juce::Component
{
public:
    Cell (ModulatorPanel& ownerPanel, UltrapatcherProcessor& p, int index)
        : owner (ownerPanel), proc (p), mod (*p.getModulator (index)), modIndex (index),
          slot (UltrapatcherProcessor::modSlot (index)), colour (sourceColour (slot)),
          typeWatcher (*mod.type, [this] (float) { updateVisibility(); }),
          syncWatcher (*mod.sync, [this] (float) { updateVisibility(); })
    {
        typeWatcher.sendInitialUpdate();
        syncWatcher.sendInitialUpdate();

        for (auto* c : std::initializer_list<juce::Component*> { &title, &menuButton, &typeBox, &shapeBox, &divisionBox,
                                                                  &rateSlider, &attackSlider, &releaseSlider, &syncButton })
            addAndMakeVisible (c);

        title.setText ("Mod " + juce::String (index + 1), juce::dontSendNotification);
        title.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        title.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        title.addMouseListener (this, false);

        for (auto* c : std::initializer_list<juce::Component*> { &menuButton, &typeBox, &shapeBox, &divisionBox,
                                                                  &rateSlider, &attackSlider, &releaseSlider, &syncButton })
            c->setMouseCursor (juce::MouseCursor::NormalCursor);

        menuButton.onClick = [this] { showMenu(); };

        typeBox.addItemList (mod.type->choices, 1);
        shapeBox.addItemList (mod.shape->choices, 1);
        divisionBox.addItemList (mod.division->choices, 1);

        for (auto* s : { &rateSlider, &attackSlider, &releaseSlider })
        {
            s->setSliderStyle (juce::Slider::LinearBar);
            s->setTextBoxIsEditable (true);
            s->setColour (juce::Slider::trackColourId, colour.withAlpha (0.35f));
        }

        syncButton.setClickingTogglesState (true);
        syncButton.setColour (juce::TextButton::buttonOnColourId, colour);
        syncButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);

        typeAttachment     = std::make_unique<juce::ComboBoxParameterAttachment> (*mod.type, typeBox, nullptr);
        shapeAttachment    = std::make_unique<juce::ComboBoxParameterAttachment> (*mod.shape, shapeBox, nullptr);
        divisionAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*mod.division, divisionBox, nullptr);
        rateAttachment     = std::make_unique<juce::SliderParameterAttachment> (*mod.rate, rateSlider, nullptr);
        attackAttachment   = std::make_unique<juce::SliderParameterAttachment> (*mod.attack, attackSlider, nullptr);
        releaseAttachment  = std::make_unique<juce::SliderParameterAttachment> (*mod.release, releaseSlider, nullptr);
        syncAttachment     = std::make_unique<juce::ButtonParameterAttachment> (*mod.sync, syncButton, nullptr);

        history.fill (0.0f);
        updateVisibility();
        lookAndFeelChanged();
    }

    void lookAndFeelChanged() override
    {
        title.setColour (juce::Label::textColourId, theme::readableOn (colour, theme::pal().face, 4.5f));
    }

    void pushValue()
    {
        history[(size_t) head] = mod.output.load();
        head = (head + 1) % (int) history.size();
        repaint (scopeArea);
    }

    void refresh() { repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().reduced (3);
        theme::panel (g, b);

        g.setColour (colour.withAlpha (hover ? 1.0f : 0.85f));
        g.fillRect (b.reduced (2).removeFromTop (hover ? 8 : 4));

        // output history
        const auto r = scopeArea.toFloat();
        theme::field (g, scopeArea);
        const auto trace = theme::readableOn (colour, theme::pal().window);

        if (mod.type->getIndex() != ModulatorProcessor::off)
        {
            juce::Path path;

            for (int i = 0; i < (int) history.size(); ++i)
            {
                const float v = history[(size_t) ((head + i) % (int) history.size())];
                const float x = r.getX() + r.getWidth() * (float) i / (float) (history.size() - 1);
                const float y = r.getBottom() - 3.0f - v * (r.getHeight() - 6.0f);

                if (i == 0) path.startNewSubPath (x, y);
                else        path.lineTo (x, y);
            }

            g.setColour (trace);
            g.strokePath (path, juce::PathStrokeType (1.6f));

            const float level = mod.output.load();
            g.fillEllipse (r.getRight() - 6.0f, r.getBottom() - 3.0f - level * (r.getHeight() - 6.0f) - 3.0f, 6.0f, 6.0f);
        }
        else
        {
            g.setColour (theme::muted());
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText ("off", r, juce::Justification::centred);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6, 6);
        area.removeFromTop (3);

        auto head1 = area.removeFromTop (20);
        menuButton.setBounds (head1.removeFromRight (24));
        title.setBounds (head1);

        area.removeFromTop (2);
        typeBox.setBounds (area.removeFromTop (22));
        area.removeFromTop (3);

        rowA = area.removeFromTop (22);
        area.removeFromTop (3);
        rowB = area.removeFromTop (22);
        area.removeFromTop (3);
        rowC = area.removeFromTop (22);
        area.removeFromTop (4);
        scopeArea = area;

        layoutRows();
    }

    // The card is a handle everywhere its controls are not, its name included.
    void mouseEnter (const juce::MouseEvent&) override { setHover (true); }
    void mouseExit (const juce::MouseEvent&) override { setHover (false); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() < 6)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! container->isDragAndDropActive())
                container->startDragging (makeSourceDrag (slot), this, makeSourceDragImage (proc.getSourceName (slot), colour));
    }

private:
    void setHover (bool h)
    {
        if (h != hover)
        {
            hover = h;
            repaint();
        }
    }

    // Which controls matter depends on the type.
    void updateVisibility()
    {
        const int t = mod.type->getIndex();
        const bool periodic = t == ModulatorProcessor::lfo || t == ModulatorProcessor::random;
        const bool env = t == ModulatorProcessor::envelope;
        const bool synced = mod.sync->get();

        shapeBox.setVisible (t == ModulatorProcessor::lfo);
        rateSlider.setVisible (periodic && ! synced);
        divisionBox.setVisible (periodic && synced);
        syncButton.setVisible (periodic);
        attackSlider.setVisible (env);
        releaseSlider.setVisible (env);
        layoutRows();
        repaint();
    }

    void layoutRows()
    {
        // row A: shape (LFO) or attack (envelope); row B: rate or division, or release; row C: sync
        shapeBox.setBounds (rowA);
        attackSlider.setBounds (rowA);
        rateSlider.setBounds (rowB);
        divisionBox.setBounds (rowB);
        releaseSlider.setBounds (rowB);
        syncButton.setBounds (rowC);
    }

    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Edit mappings...");
        menu.addItem (2, "Clear mappings");
        menu.addItem (3, "Show parameters");

        juce::Component::SafePointer<Cell> safeThis (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButton), [safeThis] (int result)
        {
            if (safeThis == nullptr)
                return;

            if (result == 1)
                juce::CallOutBox::launchAsynchronously (makeSlotMappingEditor (safeThis->proc, safeThis->slot),
                                                        safeThis->menuButton.getScreenBounds(), nullptr);
            else if (result == 2)
                safeThis->proc.clearSlot (safeThis->slot);
            else if (result == 3 && safeThis->owner.onShowParameters)
                safeThis->owner.onShowParameters (safeThis->modIndex);
        });
    }

    ModulatorPanel& owner;
    UltrapatcherProcessor& proc;
    ModulatorProcessor& mod;
    int modIndex, slot;
    juce::Colour colour;
    bool hover = false;

    juce::Label title;
    juce::TextButton menuButton { "..." };
    juce::ComboBox typeBox, shapeBox, divisionBox;
    juce::Slider rateSlider, attackSlider, releaseSlider;
    juce::TextButton syncButton { "Sync" };
    juce::Rectangle<int> rowA, rowB, rowC, scopeArea;

    std::unique_ptr<juce::ComboBoxParameterAttachment> typeAttachment, shapeAttachment, divisionAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> rateAttachment, attackAttachment, releaseAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment;
    juce::ParameterAttachment typeWatcher, syncWatcher;

    std::array<float, 72> history {};
    int head = 0;
};

//==============================================================================
ModulatorPanel::ModulatorPanel (UltrapatcherProcessor& p) : proc (p)
{
    for (int i = 0; i < UltrapatcherProcessor::kMods; ++i)
        addAndMakeVisible (cells.add (new Cell (*this, proc, i)));
}

ModulatorPanel::~ModulatorPanel()
{
    stopTimer();
}

void ModulatorPanel::refresh()
{
    for (auto* c : cells)
        c->refresh();
}

void ModulatorPanel::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
}

void ModulatorPanel::resized()
{
    auto area = getLocalBounds().reduced (4);
    const int w = area.getWidth() / juce::jmax (1, cells.size());

    for (auto* c : cells)
        c->setBounds (area.removeFromLeft (w));
}

// The scopes only need to run while the panel is on screen.
void ModulatorPanel::visibilityChanged()
{
    if (isVisible())
        startTimerHz (30);
    else
        stopTimer();
}

void ModulatorPanel::timerCallback()
{
    for (auto* c : cells)
        c->pushValue();
}
