#include "SurfacePanel.h"
#include "MappingEditor.h"

//==============================================================================
class SurfacePanel::KnobCell : public juce::Component
{
public:
    KnobCell (UltrapatcherProcessor& p, int slotIndex)
        : proc (p), slot (slotIndex), colour (sourceColour (slotIndex))
    {
        addAndMakeVisible (knob);
        addAndMakeVisible (nameLabel);
        addAndMakeVisible (mappingsButton);

        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        knob.setNumDecimalPlacesToDisplay (2);
        knob.setColour (juce::Slider::rotarySliderFillColourId, colour);
        knob.setColour (juce::Slider::thumbColourId, colour);
        attachment = std::make_unique<juce::SliderParameterAttachment> (*proc.getPoolParameter (slot), knob, nullptr);

        nameLabel.setJustificationType (juce::Justification::centred);
        nameLabel.setEditable (false, true);
        nameLabel.setFont (juce::Font (juce::FontOptions (12.5f)));
        nameLabel.onTextChange = [this]
        {
            const auto text = nameLabel.getText().trim();

            // Unchanged auto names are not stored as custom names.
            if (text != proc.getSlotDisplayName (slot) && text != defaultName())
                proc.setSlotCustomName (slot, text);
            else if (text.isEmpty())
                proc.setSlotCustomName (slot, {});

            refresh();
        };

        mappingsButton.onClick = [this] { showMenu(); };
        refresh();
    }

    void refresh()
    {
        const auto name = proc.getSlotDisplayName (slot);
        nameLabel.setText (name.isNotEmpty() ? name : defaultName(), juce::dontSendNotification);
        nameLabel.setColour (juce::Label::textColourId, name.isNotEmpty() ? juce::Colours::white : juce::Colours::grey);

        const int count = (int) proc.getSlotTargets (slot).size();
        mappingsButton.setButtonText (count == 0 ? "Not mapped" : juce::String (count) + (count == 1 ? " target" : " targets"));
        mappingsButton.setEnabled (count > 0);
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (3.0f);
        g.setColour (juce::Colour (0xff23262b));
        g.fillRoundedRectangle (b, 6.0f);

        // the strip is the drag handle
        g.setColour (colour.withAlpha (hover ? 1.0f : 0.85f));
        g.fillRoundedRectangle (b.removeFromTop (hover ? 8.0f : 3.0f), 1.5f);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6, 6);
        area.removeFromTop (4);
        mappingsButton.setBounds (area.removeFromBottom (22));
        area.removeFromBottom (4);
        nameLabel.setBounds (area.removeFromBottom (20));
        knob.setBounds (area);
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.y < 14); }
    void mouseExit (const juce::MouseEvent&) override { setHover (false); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getMouseDownY() >= 14 || e.getDistanceFromDragStart() < 6)
            return;

        if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
            if (! container->isDragAndDropActive())
                container->startDragging (makeSourceDrag (slot), this, makeSourceDragImage (proc.getSourceName (slot), colour));
    }

private:
    juce::String defaultName() const { return "Knob " + juce::String (slot + 1); }

    void setHover (bool h)
    {
        if (h != hover)
        {
            hover = h;
            setMouseCursor (h ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void showMenu()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Edit mappings...");
        menu.addItem (2, "Clear mappings");
        menu.addItem (3, "Reset name");

        juce::Component::SafePointer<KnobCell> safeThis (this);

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&mappingsButton), [safeThis] (int result)
        {
            if (safeThis == nullptr)
                return;

            if (result == 1)
            {
                juce::CallOutBox::launchAsynchronously (makeSlotMappingEditor (safeThis->proc, safeThis->slot),
                                                        safeThis->mappingsButton.getScreenBounds(), nullptr);
            }
            else if (result == 2)  safeThis->proc.clearSlot (safeThis->slot);
            else if (result == 3)  safeThis->proc.setSlotCustomName (safeThis->slot, {});
        });
    }

    UltrapatcherProcessor& proc;
    int slot;
    juce::Colour colour;
    bool hover = false;

    juce::Slider knob;
    juce::Label nameLabel;
    juce::TextButton mappingsButton { "Not mapped" };
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
};

//==============================================================================
SurfacePanel::SurfacePanel (UltrapatcherProcessor& p) : proc (p)
{
    for (int i = 0; i < UltrapatcherProcessor::kKnobs; ++i)
        addAndMakeVisible (cells.add (new KnobCell (proc, i)));
}

SurfacePanel::~SurfacePanel() = default;

void SurfacePanel::refresh()
{
    for (auto* c : cells)
        c->refresh();
}

void SurfacePanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1c1e22));
}

void SurfacePanel::resized()
{
    auto area = getLocalBounds().reduced (4);
    const int w = area.getWidth() / juce::jmax (1, cells.size());

    for (auto* c : cells)
        c->setBounds (area.removeFromLeft (w));
}
