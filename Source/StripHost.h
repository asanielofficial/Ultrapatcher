#pragma once

#include "PluginProcessor.h"
#include "Theme.h"

// The row of macros or modulators at the bottom: the cells scroll sideways and a small + stays pinned at the
// far right to add another. Cells are children of `content`.
class StripHost : public juce::Component
{
    struct PlusButton : juce::TextButton
    {
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), over, down);
            const auto c = getLocalBounds().toFloat().getCentre();
            const float r = juce::jmin (8.0f, (float) getWidth() * 0.3f);
            g.setColour (findColour (juce::TextButton::textColourOffId));
            g.drawLine (c.x - r, c.y, c.x + r, c.y, 2.0f);
            g.drawLine (c.x, c.y - r, c.x, c.y + r, 2.0f);
        }
    };

public:
    explicit StripHost (int minimumCellWidth) : minCell (minimumCellWidth)
    {
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (false, true);
        viewport.setScrollBarThickness (8);
        addAndMakeVisible (viewport);

        plus.setTooltip ("Add another");
        plus.setMouseCursor (juce::MouseCursor::PointingHandCursor);
        plus.onClick = [this] { if (onAdd) onAdd(); };
        addAndMakeVisible (plus);
    }

    void layoutCells (const std::vector<juce::Component*>& cells)
    {
        auto area = getLocalBounds().reduced (4);
        plus.setBounds (area.removeFromRight (28).reduced (0, 6));
        area.removeFromRight (4);
        viewport.setBounds (area);

        const int n = (int) juce::jmax<size_t> (1, cells.size());
        const int w = juce::jmax (minCell, area.getWidth() / n);
        const bool overflows = w * n > area.getWidth();
        const int h = area.getHeight() - (overflows ? viewport.getScrollBarThickness() : 0);

        content.setBounds (0, 0, w * n, h);

        int x = 0;

        for (auto* c : cells)
        {
            c->setBounds (x, 0, w, h);
            x += w;
        }
    }

    void scrollToEnd() { viewport.setViewPosition (juce::jmax (0, content.getWidth() - viewport.getWidth()), 0); }

    juce::Component content;
    PlusButton plus;
    std::function<void()> onAdd;

private:
    int minCell;
    juce::Viewport viewport;
};

// What removing a macro or modulator will undo: shown before it is done, and only when something uses it.
inline void confirmRemoveSource (UltrapatcherProcessor& proc, int slot, const juce::String& what, std::function<void()> remove)
{
    const auto use = proc.getSlotUse (slot);

    if (! use.any())
    {
        juce::MessageManager::callAsync (std::move (remove));   // the button that asked is about to go away
        return;
    }

    juce::StringArray parts;

    if (use.mappings > 0) parts.add (juce::String (use.mappings) + (use.mappings == 1 ? " mapping" : " mappings"));
    if (use.widgets > 0)  parts.add (juce::String (use.widgets) + (use.widgets == 1 ? " panel control" : " panel controls"));
    if (use.links > 0)    parts.add (juce::String (use.links) + (use.links == 1 ? " link" : " links"));

    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Remove " + what + "?",
                                        what.substring (0, 1).toUpperCase() + what.substring (1) + " is in use by " + parts.joinIntoString (", ")
                                            + ". Removing it clears those too. You can undo this.",
                                        "Remove", "Cancel", nullptr,
                                        juce::ModalCallbackFunction::create ([remove = std::move (remove)] (int result)
                                        {
                                            if (result == 1)
                                                remove();
                                        }));
}
