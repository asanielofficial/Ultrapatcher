#include "SurfacePanel.h"
#include "MappingEditor.h"
#include "Dialogs.h"
#include "PanelView.h"
#include "MacroLookEditor.h"
#include "StripHost.h"
#include "MidiLearnUi.h"

//==============================================================================
class SurfacePanel::KnobCell : public juce::Component
{
public:
    KnobCell (UltrapatcherProcessor& p, int slotIndex)
        : proc (p), slot (slotIndex), colour (p.getSourceColour (slotIndex))
    {
        addAndMakeVisible (nameLabel);
        addAndMakeVisible (mappingsButton);

        if (slot >= UltrapatcherProcessor::kKnobs)
        {
            removeButton.setButtonText ("x");
            removeButton.setTooltip ("Remove this macro");
            removeButton.onClick = [this] { if (onRemove) onRemove (slot); };
            addAndMakeVisible (removeButton);
        }

        setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        nameLabel.setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        nameLabel.addMouseListener (this, false);
        mappingsButton.setMouseCursor (juce::MouseCursor::NormalCursor);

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

        if (proc.getSlotSteps (slot) != steps || proc.getSlotStepNames (slot) != stepNames || ! (proc.getSlotLook (slot) == look))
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
        removeButton.setBounds (getLocalBounds().reduced (6).removeFromTop (16).removeFromRight (16));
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
        if (control != nullptr)
        {
            // a knob stays round; the others use the room
            control->setBounds (look.type == 0 ? area.withSizeKeepingCentre (juce::jlimit (60, juce::jmax (60, area.getWidth() - 34), area.getHeight() - 14),
                                                                              area.getHeight())
                                               : area.reduced (2, 0));
        }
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
    juce::String defaultName() const { return "Macro " + juce::String (slot + 1); }

    // The control is the same one a panel would use, so it follows the macro's steps, type and style.
    void attach()
    {
        steps = proc.getSlotSteps (slot);
        stepNames = proc.getSlotStepNames (slot);
        const auto previous = look;
        look = proc.getSlotLook (slot);
        const auto widget = macroAsWidget (slot, look, steps, stepNames);

        if (control != nullptr && previous.type == look.type)
        {
            updateMacroControl (*control, widget);
        }
        else
        {
            control = makeMacroControl (proc, widget);
            addAndMakeVisible (*control);
            control->toBack();
        }
    }

    // Copies this macro's name, targets and ranges, steps, icon and look into the first macro with nothing mapped.
    void duplicateToEmpty()
    {
        for (int other : proc.getShownMacros())
        {
            if (other == slot || ! proc.getSlotTargets (other).empty() || proc.getSlotDisplayName (other).isNotEmpty()
                || ! (proc.getSlotLook (other) == MacroLook()))
                continue;

            proc.setSlotCustomName (other, proc.getSlotDisplayName (slot));
            const auto targets = proc.getSlotTargets (slot);

            for (size_t i = 0; i < targets.size(); ++i)
                if (proc.addTarget (other, targets[i].uid, targets[i].paramIndex))
                    { const int ti = (int) proc.getSlotTargets (other).size() - 1; proc.setTargetRange (other, ti, targets[i].rangeMin, targets[i].rangeMax); proc.setTargetCurve (other, ti, targets[i].curve); }

            proc.setSlotSteps (other, proc.getSlotSteps (slot), proc.getSlotStepNames (slot));
            proc.setSlotIcon (other, proc.getSlotIcon (slot));
            proc.setSlotLook (other, proc.getSlotLook (slot));
            return;
        }

        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "No empty macro", "Every macro on the strip is in use. Add another with the + button.");
    }

    void editSteps()
    {
        juce::Component::SafePointer<KnobCell> safe (this);

        Overlay::show (*this, std::make_unique<StepsEditor> (steps, stepNames,
            "The macro's targets snap to these positions, from the mouse, automation and modulation alike.",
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
        menu.addItem (7, "Duplicate to the next empty macro");
        menu.addItem (6, "Look...");
        menu.addItem (4, "Ticks...");
        menu.addItem (5, "Icon...");
        menu.addSeparator();
        menu.addItem (1, "Edit mappings...", mapped);
        menu.addItem (2, "Clear mappings", mapped);
        menu.addItem (3, "Reset name");
        menu.addSeparator();
        addMidiMenuItems (menu, proc, slot, 20);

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
            else if (result >= 20 && result <= 22) handleMidiMenu (safeThis->proc, safeThis->slot, result, 20, safeThis->mappingsButton.getScreenBounds());
            else if (result == 7)  safeThis->duplicateToEmpty();
            else if (result == 6)  Overlay::show (*safeThis, std::make_unique<MacroLookEditor> (safeThis->proc, safeThis->slot, false), "Macro look");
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

    MacroLook look;
    std::unique_ptr<juce::Component> control;
    juce::Label nameLabel;
    juce::TextButton mappingsButton { "Not mapped" };
    juce::TextButton removeButton;

public:
    std::function<void (int)> onRemove;
};

//==============================================================================
SurfacePanel::SurfacePanel (UltrapatcherProcessor& p) : strip (std::make_unique<StripHost> (120)), proc (p)
{
    addAndMakeVisible (*strip);
    strip->onAdd = [this]
    {
        if (proc.addMacro() >= 0)
        {
            refresh();
            strip->scrollToEnd();
        }
    };

    refresh();
}

SurfacePanel::~SurfacePanel() = default;

void SurfacePanel::refresh()
{
    const auto shown = proc.getShownMacros();

    if (shown != shownSlots)
    {
        shownSlots = shown;
        cells.clear();

        for (int slot : shownSlots)
        {
            auto* c = cells.add (new KnobCell (proc, slot));
            strip->content.addAndMakeVisible (c);
            c->onRemove = [this] (int s)
            {
                confirmRemoveSource (proc, s, "this macro", [this, s] { proc.removeMacro (s); refresh(); });
            };
        }

        resized();
    }

    for (auto* c : cells)
        c->refresh();
}

void SurfacePanel::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
}

void SurfacePanel::resized()
{
    strip->setBounds (getLocalBounds());

    std::vector<juce::Component*> list;

    for (auto* c : cells)
        list.push_back (c);

    strip->layoutCells (list);
}
