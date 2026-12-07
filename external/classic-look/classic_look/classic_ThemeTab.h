// Theme preview and picker.
#pragma once

namespace classic
{
// A miniature window drawn in the theme being considered.
class ThemeSample : public juce::Component
{
public:
    juce::String theme;
    bool dark = false;
    juce::String colour { "default" };
    juce::StringArray rows { "First item", "Second item", "Third item" }; // up to three are shown

    void paint (juce::Graphics& g) override
    {
        const auto palette = makePalette (theme, dark, colour);
        const auto* p = &palette;
        const int line = juce::roundToInt (metrics().fontSize) + 3;

        auto r = getLocalBounds();
        g.setColour (p->face);
        g.fillRect (r);
        auto title = r.removeFromTop (22);
        g.setGradientFill (p->style == Style::bevel
                               ? juce::ColourGradient::horizontal (p->title1, 0.0f, p->title2, (float) getWidth())
                               : juce::ColourGradient::vertical (p->title1, 0.0f, p->title2, 22.0f));
        g.fillRect (title);
        g.setFont (font (true));
        g.setColour (p->titleText);
        g.drawText ("Sample window", title.reduced (6, 0), juce::Justification::centredLeft);

        r.reduce (8, 8);
        auto bottom = r.removeFromBottom (24);
        g.setColour (p->window);
        g.fillRect (r);
        bevel (g, r, true, *p);
        auto list = r.reduced (3);
        g.setFont (font());
        for (int i = 0; i < this->rows.size() && i < 3 && list.getHeight() >= line; ++i)
        {
            auto row = list.removeFromTop (line);
            if (i == 1) { g.setColour (p->selection); g.fillRect (row); }
            g.setColour (i == 1 ? p->selectionText : p->text);
            g.drawText (rows[i], row.reduced (4, 0),
                        juce::Justification::centredLeft);
        }
        const auto button = bottom.withTrimmedTop (4).removeFromLeft (70);
        raised (g, button, false, false, *p);
        g.setColour (p->text);
        g.drawText ("Button", button, juce::Justification::centred);
    }
};

// The "Themes" page of a Preferences window. It edits the choice it is given;
// call classic::apply() when the user presses OK or Apply.
class ThemeTab : public juce::Component
{
public:
    explicit ThemeTab (ThemeChoice& choiceToEdit, const juce::StringArray& sampleRows = {})
        : choice (choiceToEdit)
    {
        sample.theme = choice.theme;
        sample.dark = choice.darkMode;
        sample.colour = choice.colour;
        if (! sampleRows.isEmpty()) sample.rows = sampleRows;

        heading ("Mode");
        for (bool dark : { false, true })
        {
            auto& b = radio (dark ? "Dark" : "Light", 2, choice.darkMode == dark);
            b.onClick = [this, dark] { choice.darkMode = sample.dark = dark; sample.repaint(); };
        }
        heading ("Theme");
        if ((int) themes().size() <= maxRadioButtons)
        {
            for (auto& t : themes())
            {
                auto& b = radio (t.name, 1, choice.theme == t.id);
                const auto id = t.id;
                b.onClick = [this, id] { choice.theme = sample.theme = id; sample.repaint(); };
            }
        }
        else
        {
            auto* box = new juce::ComboBox();
            int item = 1;
            for (auto& t : themes())
            {
                box->addItem (t.name, item);
                if (choice.theme == t.id) box->setSelectedId (item, juce::dontSendNotification);
                ++item;
            }
            box->onChange = [this, box]
            {
                const int index = box->getSelectedId() - 1;
                if (index < 0 || index >= (int) themes().size()) return;
                choice.theme = sample.theme = themes()[(size_t) index].id;
                sample.repaint();
            };
            addAndMakeVisible (rows.add (box));
        }
        addColourRow();
        addAndMakeVisible (sample);
    }

    // The height at which everything fits. Set metrics() before creating the tab.
    int getPreferredHeight() const { return 20 + rows.size() * (rowHeight() + 2) + 130; }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 10);
        for (auto* c : rows)
        {
            c->setBounds (r.removeFromTop (rowHeight()));
            r.removeFromTop (2);
        }
        sample.setBounds (r.removeFromTop (130));
    }

private:
    static constexpr int maxRadioButtons = 6;
    static int rowHeight() { return juce::jmax (22, juce::roundToInt (metrics().fontSize) + 9); }

    struct LabelledBox : public juce::Component
    {
        LabelledBox() { addAndMakeVisible (label); addAndMakeVisible (box); }
        void resized() override
        {
            auto r = getLocalBounds();
            label.setBounds (r.removeFromLeft (70));
            box.setBounds (r.removeFromLeft (170));
        }
        juce::Label label;
        juce::ComboBox box;
    };

    void addColourRow()
    {
        auto* row = new LabelledBox();
        row->label.setText ("Color", juce::dontSendNotification);
        row->label.setFont (font (true));
        int item = 1;
        for (auto& c : colourChoices())
        {
            row->box.addItem (c.name, item);
            if (choice.colour == c.id) row->box.setSelectedId (item, juce::dontSendNotification);
            ++item;
        }
        if (row->box.getSelectedId() == 0) row->box.setSelectedId (1, juce::dontSendNotification);
        row->box.onChange = [this, row]
        {
            const int index = row->box.getSelectedId() - 1;
            if (index < 0 || index >= (int) colourChoices().size()) return;
            choice.colour = sample.colour = colourChoices()[(size_t) index].id;
            sample.repaint();
        };
        addAndMakeVisible (rows.add (row));
    }

    void heading (const juce::String& text)
    {
        auto* l = new juce::Label ({}, text);
        l->setFont (font (true));
        addAndMakeVisible (rows.add (l));
    }

    juce::ToggleButton& radio (const juce::String& text, int group, bool on)
    {
        auto* b = new juce::ToggleButton (text);
        b->setRadioGroupId (group);
        b->setToggleState (on, juce::dontSendNotification);
        addAndMakeVisible (rows.add (b));
        return *b;
    }

    ThemeChoice& choice;
    ThemeSample sample;
    juce::OwnedArray<juce::Component> rows;
};
} // namespace classic
