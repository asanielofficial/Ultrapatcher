#include "SurfacePanel.h"
#include "MappingEditor.h"
#include "Dialogs.h"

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

        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        nameLabel.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        nameLabel.addMouseListener (this, false);
        knob.setMouseCursor (juce::MouseCursor::NormalCursor);
        mappingsButton.setMouseCursor (juce::MouseCursor::NormalCursor);

        knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        knob.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        knob.setNumDecimalPlacesToDisplay (2);
        knob.setColour (juce::Slider::rotarySliderFillColourId, colour);
        knob.setColour (juce::Slider::thumbColourId, colour);
        attach();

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
        nameLabel.setColour (juce::Label::textColourId, name.isNotEmpty() ? theme::pal().text : theme::muted());

        const int count = (int) proc.getSlotTargets (slot).size();
        mappingsButton.setButtonText (count == 0 ? "Not mapped" : juce::String (count) + (count == 1 ? " target" : " targets"));

        if (proc.getSlotSteps (slot) != steps || proc.getSlotStepNames (slot) != stepNames)
            attach();

        icon = proc.getSlotIcon (slot);
        nameLabel.setAlpha (icon.isSet() && icon.place == 2 ? 0.0f : 1.0f);   // still double-click to rename
        resized();
        repaint();
    }

    void lookAndFeelChanged() override { refresh(); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().reduced (3);
        theme::panel (g, b);

        // the strip is the drag handle
        g.setColour (colour.withAlpha (hover ? 1.0f : 0.85f));
        g.fillRect (b.reduced (2).removeFromTop (hover ? 8 : 4));

        if (icon.isSet())
            icons::draw (g, icon, iconArea.toFloat(), theme::pal().text);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            showMenu();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (6, 6);
        area.removeFromTop (4);
        mappingsButton.setBounds (area.removeFromBottom (22));
        area.removeFromBottom (4);
        auto nameRow = area.removeFromBottom (20);
        iconArea = {};

        if (icon.isSet())
        {
            // a large icon takes room from the knob, but never all of it
            const int side = juce::jmin (icons::heightFor (icon, 18), area.getHeight() / 2 + 20, nameRow.getWidth());

            if (icon.place == 0)
            {
                const int text = juce::jmin (nameRow.getWidth() - side - 4,
                                             juce::GlyphArrangement::getStringWidthInt (nameLabel.getFont(), nameLabel.getText()) + 12);
                nameRow = nameRow.withSizeKeepingCentre (side + 4 + text, nameRow.getHeight());
                iconArea = nameRow.removeFromLeft (side).withSizeKeepingCentre (side, juce::jmin (side, 24));
                nameRow.removeFromLeft (4);
            }
            else if (icon.place == 1)
            {
                iconArea = area.removeFromBottom (side).withSizeKeepingCentre (side, side);
            }
            else
            {
                const int extra = juce::jmax (0, side - nameRow.getHeight());
                iconArea = area.removeFromBottom (extra).getUnion (nameRow).withSizeKeepingCentre (side, side);

                if (extra == 0)
                    iconArea = nameRow.withSizeKeepingCentre (side, side);
            }
        }

        nameLabel.setBounds (nameRow);
        knob.setBounds (area.withSizeKeepingCentre (juce::jlimit (60, juce::jmax (60, area.getWidth() - 34), area.getHeight() - 14),
                                                    area.getHeight()));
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
    juce::String defaultName() const { return "Knob " + juce::String (slot + 1); }

    // the attachment sets the slider's range, so steps go on after it
    void attach()
    {
        attachment.reset();
        knob.getProperties().remove ("steps");
        knob.textFromValueFunction = nullptr;
        knob.valueFromTextFunction = nullptr;
        attachment = std::make_unique<juce::SliderParameterAttachment> (*proc.getPoolParameter (slot), knob, nullptr);
        steps = proc.getSlotSteps (slot);
        stepNames = proc.getSlotStepNames (slot);
        makeStepped (knob, steps, stepNames);
        knob.updateText();
        knob.repaint();
    }

    void editSteps()
    {
        juce::Component::SafePointer<KnobCell> safe (this);

        Overlay::show (*this, std::make_unique<StepsEditor> (steps, stepNames,
            "The knob's targets snap to these positions, from the mouse, automation and modulation alike.",
            [safe] (int n, const juce::String& names)
            {
                if (safe != nullptr)
                    safe->proc.setSlotSteps (safe->slot, n, names);
            }), "Ticks");
    }

    void editIcon()
    {
        juce::Component::SafePointer<KnobCell> safe (this);

        Overlay::show (*this, std::make_unique<IconBrowser> (icon, proc.getIconFolder(), [safe] (const IconSpec& chosen)
        {
            if (safe != nullptr)
                safe->proc.setSlotIcon (safe->slot, chosen);
        }), "Icon");
    }

    void setHover (bool h)
    {
        if (h != hover)
        {
            hover = h;
            repaint();
        }
    }

    void showMenu()
    {
        juce::PopupMenu menu;
        const bool mapped = ! proc.getSlotTargets (slot).empty();
        menu.addItem (4, "Ticks...");
        menu.addItem (5, "Icon...");
        menu.addSeparator();
        menu.addItem (1, "Edit mappings...", mapped);
        menu.addItem (2, "Clear mappings", mapped);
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
            else if (result == 4)  safeThis->editSteps();
            else if (result == 5)  safeThis->editIcon();
        });
    }

    UltrapatcherProcessor& proc;
    int slot;
    juce::Colour colour;
    bool hover = false;
    int steps = 0;
    juce::String stepNames;
    IconSpec icon;
    juce::Rectangle<int> iconArea;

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
    g.fillAll (theme::pal().face);
}

void SurfacePanel::resized()
{
    auto area = getLocalBounds().reduced (4);
    const int w = area.getWidth() / juce::jmax (1, cells.size());

    for (auto* c : cells)
        c->setBounds (area.removeFromLeft (w));
}
