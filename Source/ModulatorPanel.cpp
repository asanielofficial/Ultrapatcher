#include "ModulatorPanel.h"
#include "MappingEditor.h"
#include "ModulatorCurve.h"
#include "StripHost.h"

//==============================================================================
class ModulatorPanel::Cell : public juce::Component
{
public:
    Cell (ModulatorPanel& ownerPanel, UltrapatcherProcessor& p, int index)
        : owner (ownerPanel), proc (p), mod (*p.getModulator (index)), modIndex (index),
          slot (UltrapatcherProcessor::modSlot (index)), colour (p.getSourceColour (slot)),
          typeWatcher (*mod.type, [this] (float) { updateVisibility(); }),
          syncWatcher (*mod.sync, [this] (float) { updateVisibility(); }),
          shapeWatcher (*mod.shape, [this] (float) { updateVisibility(); })
    {
        typeWatcher.sendInitialUpdate();
        syncWatcher.sendInitialUpdate();
        shapeWatcher.sendInitialUpdate();

        for (auto* c : allControls())
            addAndMakeVisible (c);

        title.setText (proc.getSourceName (slot), juce::dontSendNotification);
        title.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        title.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        title.addMouseListener (this, false);

        for (auto* c : allControls())
            if (c != &title)
                c->setMouseCursor (juce::MouseCursor::NormalCursor);

        menuButton.onClick = [this] { showMenu(); };

        if (modIndex >= UltrapatcherProcessor::kMods)
        {
            removeButton.setButtonText ("x");
            removeButton.setTooltip ("Remove this modulator");
            removeButton.onClick = [this] { owner.removeRequested (modIndex); };
            addAndMakeVisible (removeButton);
        }

        typeBox.addItemList (mod.type->choices, 1);
        shapeBox.addItemList (mod.shape->choices, 1);
        divisionBox.addItemList (mod.division->choices, 1);

        for (auto* s : { &rateSlider, &attackSlider, &releaseSlider, &depthSlider, &offsetSlider, &smoothSlider, &followSlider, &stepsSlider, &widthSlider, &decaySlider, &sustainSlider, &seqLenSlider })
        {
            s->setSliderStyle (juce::Slider::LinearBar);
            s->setTextBoxIsEditable (true);
            s->setColour (juce::Slider::trackColourId, colour.withAlpha (0.35f));
        }

        for (auto* b : { &syncButton, &invertButton, &retriggerButton })
        {
            b->setClickingTogglesState (true);
            b->setColour (juce::TextButton::buttonOnColourId, colour);
            b->setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        }

        invertButton.setTooltip ("Flip the output upside down");
        retriggerButton.setTooltip ("Restart the cycle when the host starts playing");
        depthSlider.setTooltip ("Depth: how much of the range the modulator uses");
        offsetSlider.setTooltip ("Offset: moves the whole output up or down");
        smoothSlider.setTooltip ("Smoothing: slews the output so it can't jump");

        typeAttachment     = std::make_unique<juce::ComboBoxParameterAttachment> (*mod.type, typeBox, nullptr);
        shapeAttachment    = std::make_unique<juce::ComboBoxParameterAttachment> (*mod.shape, shapeBox, nullptr);
        divisionAttachment = std::make_unique<juce::ComboBoxParameterAttachment> (*mod.division, divisionBox, nullptr);
        rateAttachment     = std::make_unique<juce::SliderParameterAttachment> (*mod.rate, rateSlider, nullptr);
        attackAttachment   = std::make_unique<juce::SliderParameterAttachment> (*mod.attack, attackSlider, nullptr);
        releaseAttachment  = std::make_unique<juce::SliderParameterAttachment> (*mod.release, releaseSlider, nullptr);
        syncAttachment     = std::make_unique<juce::ButtonParameterAttachment> (*mod.sync, syncButton, nullptr);
        depthAttachment    = std::make_unique<juce::SliderParameterAttachment> (*mod.depth, depthSlider, nullptr);
        offsetAttachment   = std::make_unique<juce::SliderParameterAttachment> (*mod.offset, offsetSlider, nullptr);
        smoothAttachment   = std::make_unique<juce::SliderParameterAttachment> (*mod.smooth, smoothSlider, nullptr);
        followAttachment   = std::make_unique<juce::SliderParameterAttachment> (*mod.follow, followSlider, nullptr);
        stepsAttachment    = std::make_unique<juce::SliderParameterAttachment> (*mod.steps, stepsSlider, nullptr);
        widthAttachment    = std::make_unique<juce::SliderParameterAttachment> (*mod.width, widthSlider, nullptr);
        decayAttachment    = std::make_unique<juce::SliderParameterAttachment> (*mod.decay, decaySlider, nullptr);
        sustainAttachment  = std::make_unique<juce::SliderParameterAttachment> (*mod.sustain, sustainSlider, nullptr);
        seqLenAttachment   = std::make_unique<juce::SliderParameterAttachment> (*mod.seqLength, seqLenSlider, nullptr);
        seqLenSlider.setTooltip ("How many steps the sequence has");
        stepsButton.setTooltip ("Draw the level of each step");
        stepsButton.onClick = [this]
        {
            juce::CallOutBox::launchAsynchronously (std::make_unique<CurveEditor> (mod, colour), stepsButton.getScreenBounds(), nullptr);
        };
        addChildComponent (stepsButton);
        invertAttachment   = std::make_unique<juce::ButtonParameterAttachment> (*mod.invert, invertButton, nullptr);
        retriggerAttachment = std::make_unique<juce::ButtonParameterAttachment> (*mod.retrigger, retriggerButton, nullptr);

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
        if (title.getText() != proc.getSourceName (slot) || colour != proc.getSourceColour (slot))
            refresh();

        history[(size_t) head] = mod.output.load();
        head = (head + 1) % (int) history.size();
        repaint (scopeArea);
    }

    void refresh()
    {
        title.setText (proc.getSourceName (slot), juce::dontSendNotification);
        colour = proc.getSourceColour (slot);
        title.setColour (juce::Label::textColourId, theme::readableOn (colour, theme::pal().face, 4.5f));

        for (auto* b : { &syncButton, &invertButton, &retriggerButton })
            b->setColour (juce::TextButton::buttonOnColourId, colour);

        repaint();
    }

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
        layoutRows();
        repaint();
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

    std::vector<juce::Component*> allControls()
    {
        return { &title, &menuButton, &typeBox, &shapeBox, &divisionBox, &rateSlider, &attackSlider, &releaseSlider,
                 &depthSlider, &offsetSlider, &smoothSlider, &followSlider, &stepsSlider, &widthSlider,
                 &decaySlider, &sustainSlider, &seqLenSlider, &stepsButton,
                 &syncButton, &invertButton, &retriggerButton };
    }

    void updateVisibility() { layoutRows(); repaint(); }

    // Which controls show depends on the type (and the shape): each row is a list of components side by side.
    void layoutRows()
    {
        if (getWidth() < 10)
            return;

        const int t = mod.type->getIndex();
        const bool lfo = t == ModulatorProcessor::lfo, rnd = t == ModulatorProcessor::random;
        const bool seqr = t == ModulatorProcessor::sequencer, adsr = t == ModulatorProcessor::adsr;
        const bool periodic = lfo || rnd || seqr, env = t == ModulatorProcessor::envelope, fol = t == ModulatorProcessor::follower;
        const bool synced = mod.sync->get();
        const int shape = mod.shape->getIndex();

        for (auto* c : allControls())
            if (c != &title && c != &menuButton)
                c->setVisible (false);

        auto area = getLocalBounds().reduced (6, 6);
        area.removeFromTop (3);

        auto head1 = area.removeFromTop (20);
        menuButton.setBounds (head1.removeFromRight (24));

        if (removeButton.getParentComponent() != nullptr)
            removeButton.setBounds (head1.removeFromRight (20).reduced (1));

        title.setBounds (head1);
        area.removeFromTop (2);

        std::vector<std::vector<juce::Component*>> rows;
        rows.push_back ({ &typeBox });

        if (lfo)   rows.push_back ({ &shapeBox });
        if (fol)   rows.push_back ({ &followSlider });
        if (lfo && shape == ModulatorProcessor::steppedShape) rows.push_back ({ &stepsSlider });
        if (lfo && shape == ModulatorProcessor::square)       rows.push_back ({ &widthSlider });
        if (periodic) rows.push_back ({ synced ? (juce::Component*) &divisionBox : (juce::Component*) &rateSlider });
        if (env || adsr) rows.push_back ({ &attackSlider });
        if (adsr)     rows.push_back ({ &decaySlider }), rows.push_back ({ &sustainSlider });
        if (env || adsr) rows.push_back ({ &releaseSlider });
        if (seqr)     rows.push_back ({ &seqLenSlider }), rows.push_back ({ &stepsButton });
        if (t != ModulatorProcessor::off)
        {
            rows.push_back ({ &depthSlider });
            rows.push_back ({ &offsetSlider });
            rows.push_back ({ &smoothSlider });

            if (periodic) rows.push_back ({ &syncButton, &invertButton, &retriggerButton });
            else          rows.push_back ({ &invertButton });
        }

        for (auto& row : rows)
        {
            auto r = area.removeFromTop (22);
            area.removeFromTop (2);
            const int n = (int) row.size();

            for (int i = 0; i < n; ++i)
            {
                row[(size_t) i]->setBounds (i == n - 1 ? r : r.removeFromLeft (r.getWidth() / (n - i)).withTrimmedRight (2));
                row[(size_t) i]->setVisible (true);
            }
        }

        area.removeFromTop (2);
        scopeArea = area;
    }

    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Edit mappings...");
        menu.addItem (2, "Clear mappings");
        menu.addItem (3, "Show parameters");
        menu.addSeparator();
        addModulatorMenuItems (menu, 10);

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
            else if (result >= 10)
                handleModulatorMenu (safeThis->proc, safeThis->modIndex, result, 10, safeThis->menuButton);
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
    juce::TextButton removeButton;
    juce::ComboBox typeBox, shapeBox, divisionBox;
    juce::Slider rateSlider, attackSlider, releaseSlider, depthSlider, offsetSlider, smoothSlider, followSlider, stepsSlider, widthSlider,
                 decaySlider, sustainSlider, seqLenSlider;
    juce::TextButton stepsButton { "Edit steps..." };
    juce::TextButton syncButton { "Sync" }, invertButton { "Inv" }, retriggerButton { "Retrig" };
    juce::Rectangle<int> scopeArea;

    std::unique_ptr<juce::ComboBoxParameterAttachment> typeAttachment, shapeAttachment, divisionAttachment;
    std::unique_ptr<juce::SliderParameterAttachment> rateAttachment, attackAttachment, releaseAttachment,
                                                     depthAttachment, offsetAttachment, smoothAttachment, followAttachment, stepsAttachment, widthAttachment,
                                                     decayAttachment, sustainAttachment, seqLenAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> syncAttachment, invertAttachment, retriggerAttachment;
    juce::ParameterAttachment typeWatcher, syncWatcher, shapeWatcher;

    std::array<float, 72> history {};
    int head = 0;
};

//==============================================================================
ModulatorPanel::ModulatorPanel (UltrapatcherProcessor& p) : strip (std::make_unique<StripHost> (112)), proc (p)
{
    addAndMakeVisible (*strip);
    strip->onAdd = [this]
    {
        if (proc.addModulator() >= 0)
        {
            refresh();
            strip->scrollToEnd();
        }
    };

    refresh();
}

ModulatorPanel::~ModulatorPanel()
{
    stopTimer();
}

void ModulatorPanel::removeRequested (int index)
{
    confirmRemoveSource (proc, UltrapatcherProcessor::modSlot (index), "this modulator",
                         [this, index] { proc.removeModulator (index); refresh(); });
}

void ModulatorPanel::refresh()
{
    const auto shown = proc.getShownModulators();

    if (shown != shownIndices)
    {
        shownIndices = shown;
        cells.clear();

        for (int index : shownIndices)
            strip->content.addAndMakeVisible (cells.add (new Cell (*this, proc, index)));

        resized();
    }

    for (auto* c : cells)
        c->refresh();
}

void ModulatorPanel::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
}

void ModulatorPanel::resized()
{
    strip->setBounds (getLocalBounds());

    std::vector<juce::Component*> list;

    for (auto* c : cells)
        list.push_back (c);

    strip->layoutCells (list);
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
