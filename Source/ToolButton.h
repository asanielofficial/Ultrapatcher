#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Icons.h"

// A toolbar button that shows an icon, its text, or both. The editor picks the
// style (View > Buttons); an icon-only button keeps its name as a tooltip.
class ToolButton : public juce::TextButton
{
public:
    enum Style { iconAndText = 0, iconOnly = 1, textOnly = 2 };

    explicit ToolButton (const juce::String& label, const juce::String& iconName = {}, const juce::String& tip = {})
        : juce::TextButton (label), icon (iconName)
    {
        setTooltip (tip.isNotEmpty() ? tip : label);
    }

    void setStyle (int newStyle)
    {
        newStyle = icon.isEmpty() ? (int) textOnly : newStyle;

        if (style != newStyle)
        {
            style = newStyle;
            repaint();
        }
    }

    // The width this button wants for a text of the given width.
    int widthFor (int textWidth) const
    {
        if (style == iconOnly)  return 30;
        if (style == textOnly)  return textWidth;
        return textWidth + 24;
    }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto& lf = getLookAndFeel();

        if (style == textOnly)
        {
            TextButton::paintButton (g, over, down);
            return;
        }

        lf.drawButtonBackground (g, *this,
                                 findColour (getToggleState() ? buttonOnColourId : buttonColourId), over, down);

        const auto colour = findColour (getToggleState() ? textColourOnId : textColourOffId)
                                .withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f);

        IconSpec spec;
        spec.name = icon;
        spec.size = 16;
        spec.place = style == iconOnly ? 2 : 0;

        icons::drawWithText (g, spec, style == iconOnly ? juce::String() : getButtonText(),
                             getLocalBounds().reduced (4, 3), lf.getTextButtonFont (*this, getHeight()),
                             colour, juce::Justification::centred);
    }

private:
    juce::String icon;
    int style = iconAndText;
};
