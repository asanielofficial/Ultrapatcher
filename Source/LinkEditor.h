#pragma once

#include "PluginProcessor.h"
#include "Dialogs.h"

// The panel's links: "while this control is here, that one looks or behaves like
// so". Shows the links of one control, or all of them.
class LinkEditor : public juce::Component
{
public:
    LinkEditor (UltrapatcherProcessor& p, int onlyWidget, std::function<void()> changed)
        : proc (p), focus (onlyWidget), onChange (std::move (changed))
    {
        view.setViewedComponent (&list, false);
        view.setScrollBarsShown (true, false);

        const char* headings[] = { "While", "is", "change", "its", "to" };

        for (int i = 0; i < 5; ++i)
        {
            heading[i].setText (headings[i], juce::dontSendNotification);
            heading[i].setFont (classic::font (true));
            addAndMakeVisible (heading[i]);
        }

        addButton.onClick = [this] { add(); };
        fillButton.onClick = [this] { fillOptions(); };
        status.setMinimumHorizontalScale (1.0f);

        for (auto* c : std::initializer_list<juce::Component*> { &view, &addButton, &fillButton, &status })
            addAndMakeVisible (c);

        setSize (780, 340);
        rebuild();
    }

    void resized() override
    {
        auto area = getLocalBounds();
        auto top = area.removeFromTop (20);

        for (int i = 0; i < 5; ++i)
            heading[i].setBounds (top.removeFromLeft (kWidths[i] + 6));

        auto bottom = area.removeFromBottom (28);
        addButton.setBounds (bottom.removeFromLeft (100));  bottom.removeFromLeft (6);
        fillButton.setBounds (bottom.removeFromLeft (190)); bottom.removeFromLeft (8);
        status.setBounds (bottom);
        area.removeFromBottom (6);

        view.setBounds (area);
        layoutRows();
    }

    // Public for the tests.
    void add()
    {
        const auto layout = proc.getPanel();
        PanelLink link;
        const auto* focused = find (layout, focus);

        if (focused != nullptr && canDrive (*focused))
            link.driver = focus;
        else
            for (const auto& w : layout.widgets)
                if (canDrive (w) && link.driver == 0)
                    link.driver = w.id;

        if (link.driver == 0)
        {
            status.setText ("Add a knob, slider, button, switch or dropdown first.", juce::dontSendNotification);
            return;
        }

        if (focused != nullptr && focus != link.driver)
            link.target = focus;

        // a visualizer is the likeliest thing to want switching
        for (const auto& w : layout.widgets)
            if (link.target == 0 && w.type == WidgetType::visualizer)
                link.target = w.id;

        for (const auto& w : layout.widgets)
            if (link.target == 0 && w.id != link.driver)
                link.target = w.id;

        if (link.target == 0)
            link.target = link.driver;

        const auto* target = find (layout, link.target);

        if (target != nullptr && target->type == WidgetType::visualizer)
            link.property = LinkProperty::style;

        link.value = defaultValue (link.property, 0);

        // switches and buttons: start with "on"
        if (const auto* driver = find (layout, link.driver))
            link.option = driver->type == WidgetType::dropdown ? 0 : 1;

        auto links = layout.links;
        links.push_back (link);
        commit (std::move (links), link.driver);
    }

    // Repeats the last link shown for every choice of its dropdown (or off and
    // on), each with the next value along.
    void fillOptions()
    {
        const auto layout = proc.getPanel();
        int last = -1;

        for (int i = 0; i < (int) layout.links.size(); ++i)
            if (shows (layout.links[(size_t) i]))
                last = i;

        const auto* driver = last >= 0 ? find (layout, layout.links[(size_t) last].driver) : nullptr;

        if (driver == nullptr || ! linkDriverHasOptions (driver->type))
        {
            status.setText ("Make one link from a dropdown, switch or button first.", juce::dontSendNotification);
            return;
        }

        const auto model = layout.links[(size_t) last];
        const int options = driver->type == WidgetType::dropdown ? widgetChoices (*driver).size() : 2;
        const auto* target = find (layout, model.target);
        const int styles = target != nullptr ? juce::jmax (1, widgetStyleNames (target->type).size()) : 1;
        auto links = layout.links;

        for (int option = 0; option < options; ++option)
        {
            const bool exists = std::any_of (links.begin(), links.end(), [&] (const PanelLink& l)
            {
                return l.driver == model.driver && l.target == model.target && l.property == model.property && l.option == option;
            });

            if (exists)
                continue;

            auto copy = model;
            copy.option = option;

            if (model.property == LinkProperty::style)
                copy.value = juce::String (option % styles);
            else if (model.property == LinkProperty::colour || model.property == LinkProperty::textColour)
                copy.value = defaultValue (model.property, option);

            links.push_back (copy);
        }

        commit (std::move (links), model.driver);
    }

private:
    static constexpr int kWidths[] = { 150, 128, 150, 104, 170 };

    class Row : public juce::Component
    {
    public:
        Row (LinkEditor& o, int i, const PanelLayout& layout) : owner (o), index (i)
        {
            const auto link = layout.links[(size_t) index];
            const auto* driver = find (layout, link.driver);
            const auto* target = find (layout, link.target);

            for (const auto& w : layout.widgets)
            {
                if (canDrive (w))
                    driverBox.addItem (nameOf (w), w.id);

                targetBox.addItem (nameOf (w), w.id);
            }

            driverBox.setSelectedId (link.driver, juce::dontSendNotification);
            targetBox.setSelectedId (link.target, juce::dontSendNotification);
            driverBox.onChange = [this] { set ([this] (PanelLink& l) { l.driver = driverBox.getSelectedId(); l.option = 0; }); };
            targetBox.onChange = [this]
            {
                set ([this] (PanelLink& l)
                {
                    l.target = targetBox.getSelectedId();
                    l.property = LinkProperty::visibility;
                    l.value = defaultValue (l.property, 0);
                });
            };

            addAndMakeVisible (driverBox);
            addAndMakeVisible (targetBox);

            // when: an option, or a range in percent
            if (driver != nullptr && linkDriverHasOptions (driver->type))
            {
                const auto options = driver->type == WidgetType::dropdown ? widgetChoices (*driver)
                                                                          : juce::StringArray { "Off", "On" };
                whenBox.addItemList (options, 1);
                whenBox.setSelectedId (link.option + 1, juce::dontSendNotification);
                whenBox.onChange = [this] { set ([this] (PanelLink& l) { l.option = whenBox.getSelectedId() - 1; }); };
                addAndMakeVisible (whenBox);
            }
            else
            {
                usesRange = true;

                for (auto* t : { &from, &to })
                {
                    t->setInputRestrictions (3, "0123456789");
                    addAndMakeVisible (t);
                }

                from.setText (juce::String (juce::roundToInt (link.lo * 100.0f)), false);
                to.setText (juce::String (juce::roundToInt (link.hi * 100.0f)), false);
                from.onFocusLost = from.onReturnKey = [this] { setRange(); };
                to.onFocusLost = to.onReturnKey = [this] { setRange(); };
                dash.setText ("to", juce::dontSendNotification);
                percent.setText ("%", juce::dontSendNotification);
                addAndMakeVisible (dash);
                addAndMakeVisible (percent);
            }

            // what to change
            if (target != nullptr)
            {
                auto offer = [this] (LinkProperty p, const char* name) { propertyBox.addItem (name, (int) p + 1); };
                offer (LinkProperty::visibility, "Visibility");

                if (! widgetStyleNames (target->type).isEmpty())
                    offer (LinkProperty::style, target->type == WidgetType::visualizer ? "Type" : "Style");

                if (target->type != WidgetType::image)
                    offer (LinkProperty::colour, "Colour");

                if (widgetCanHaveIcon (target->type))
                {
                    offer (LinkProperty::textColour, "Text colour");
                    offer (LinkProperty::caption, "Text");
                }

                if (widgetHasSource (target->type))
                    offer (LinkProperty::source, "Controls");
            }

            propertyBox.setSelectedId ((int) link.property + 1, juce::dontSendNotification);
            propertyBox.onChange = [this]
            {
                set ([this] (PanelLink& l)
                {
                    l.property = (LinkProperty) (propertyBox.getSelectedId() - 1);
                    l.value = defaultValue (l.property, 0);
                });
            };
            addAndMakeVisible (propertyBox);

            // the new value
            switch (link.property)
            {
                case LinkProperty::visibility:
                    valueBox.addItem ("Shown", 2);
                    valueBox.addItem ("Hidden", 1);
                    valueBox.setSelectedId (link.value == "0" ? 1 : 2, juce::dontSendNotification);
                    valueBox.onChange = [this] { setValue (valueBox.getSelectedId() == 1 ? "0" : "1"); };
                    addAndMakeVisible (valueBox);
                    break;

                case LinkProperty::style:
                    if (target != nullptr)
                        valueBox.addItemList (widgetStyleNames (target->type), 1);

                    valueBox.setSelectedId (link.value.getIntValue() + 1, juce::dontSendNotification);
                    valueBox.onChange = [this] { setValue (juce::String (valueBox.getSelectedId() - 1)); };
                    addAndMakeVisible (valueBox);
                    break;

                case LinkProperty::colour:
                case LinkProperty::textColour:
                    swatches::setUp (valueBox, "Auto", [this] (juce::uint32 argb) { setValue (juce::String ((juce::int64) argb)); });
                    swatches::show (valueBox, (juce::uint32) link.value.getLargeIntValue());
                    addAndMakeVisible (valueBox);
                    break;

                case LinkProperty::caption:
                    text.setText (link.value, false);
                    text.onFocusLost = text.onReturnKey = [this]
                    {
                        owner.changeLink (index, [this] (PanelLink& l) { l.value = text.getText(); }, false);
                    };
                    addAndMakeVisible (text);
                    break;

                case LinkProperty::source:
                    for (int k = 0; k < UltrapatcherProcessor::kMaxMacros; ++k)
                        if (k < UltrapatcherProcessor::kPoolSize || k == link.value.getIntValue()
                            || owner.proc.getSlotUse (k).any() || owner.proc.getSourceName (k) != "Macro " + juce::String (k + 1))
                            valueBox.addItem ("Macro " + juce::String (k + 1) + ": " + owner.proc.getSourceName (k), k + 1);

                    valueBox.setSelectedId (link.value.getIntValue() + 1, juce::dontSendNotification);
                    valueBox.onChange = [this] { setValue (juce::String (valueBox.getSelectedId() - 1)); };
                    addAndMakeVisible (valueBox);
                    break;
            }

            remove.onClick = [this] { owner.removeLink (index); };
            addAndMakeVisible (remove);
        }

        void resized() override
        {
            auto area = getLocalBounds().withTrimmedBottom (4);
            auto cell = [&area] (int column)
            {
                auto r = area.removeFromLeft (kWidths[column]);
                area.removeFromLeft (6);
                return r;
            };

            driverBox.setBounds (cell (0));
            auto when = cell (1);

            if (usesRange)
            {
                from.setBounds (when.removeFromLeft (42));
                dash.setBounds (when.removeFromLeft (22));
                to.setBounds (when.removeFromLeft (42));
                percent.setBounds (when);
            }
            else
            {
                whenBox.setBounds (when);
            }

            targetBox.setBounds (cell (2));
            propertyBox.setBounds (cell (3));
            const auto value = cell (4);
            valueBox.setBounds (value);
            text.setBounds (value);
            remove.setBounds (area.removeFromLeft (28));
        }

    private:
        void set (const std::function<void (PanelLink&)>& change) { owner.changeLink (index, change, true); }
        void setValue (const juce::String& v) { set ([v] (PanelLink& l) { l.value = v; }); }

        void setRange()
        {
            const float a = (float) juce::jlimit (0, 100, from.getText().getIntValue()) / 100.0f;
            const float b = (float) juce::jlimit (0, 100, to.getText().getIntValue()) / 100.0f;
            from.setText (juce::String (juce::roundToInt (juce::jmin (a, b) * 100.0f)), false);
            to.setText (juce::String (juce::roundToInt (juce::jmax (a, b) * 100.0f)), false);
            owner.changeLink (index, [a, b] (PanelLink& l) { l.lo = juce::jmin (a, b); l.hi = juce::jmax (a, b); }, false);
        }

        LinkEditor& owner;
        const int index;
        bool usesRange = false;
        juce::ComboBox driverBox, whenBox, targetBox, propertyBox, valueBox;
        juce::TextEditor from, to, text;
        juce::Label dash, percent;
        juce::TextButton remove { "X" };
    };

    static bool canDrive (const PanelWidget& w) { return widgetHasSource (w.type); }

    static const PanelWidget* find (const PanelLayout& layout, int id)
    {
        for (const auto& w : layout.widgets)
            if (w.id == id)
                return &w;

        return nullptr;
    }

    static juce::String nameOf (const PanelWidget& w)
    {
        return widgetTypeLabel (w.type) + (w.caption.isNotEmpty() ? ": " + w.caption : " " + juce::String (w.id));
    }

    static juce::String defaultValue (LinkProperty p, int n)
    {
        if (p == LinkProperty::visibility)
            return "0";

        if (p == LinkProperty::colour || p == LinkProperty::textColour)
            return juce::String ((juce::int64) swatches::all[(n * 3) % swatches::kCount].argb);

        if (p == LinkProperty::caption)
            return {};

        return "0";
    }

    bool shows (const PanelLink& l) const { return focus == 0 || l.driver == focus || l.target == focus; }

    void changeLink (int index, const std::function<void (PanelLink&)>& change, bool refreshRows)
    {
        auto links = proc.getPanel().links;

        if (! juce::isPositiveAndBelow (index, (int) links.size()))
            return;

        const auto before = links[(size_t) index];
        change (links[(size_t) index]);

        if (! (links[(size_t) index] == before))
        {
            const int driver = links[(size_t) index].driver;
            commit (std::move (links), driver, refreshRows);
        }
    }

    void removeLink (int index)
    {
        auto links = proc.getPanel().links;

        if (juce::isPositiveAndBelow (index, (int) links.size()))
        {
            links.erase (links.begin() + index);
            commit (std::move (links), 0);
        }
    }

    // A driver needs a knob to hold its value; one is taken if it has none.
    void commit (std::vector<PanelLink> links, int driver, bool refreshRows = true)
    {
        proc.rememberPanel();
        status.setText ({}, juce::dontSendNotification);

        for (auto w : proc.getPanel().widgets)
        {
            if (w.id != driver || w.slot >= 0 || ! widgetIsInteractive (w.type))
                continue;

            w.slot = proc.findFreeKnobSlot();

            if (w.slot < 0)
                status.setText ("All macros are in use, so this control cannot hold a value.", juce::dontSendNotification);
            else
                proc.updateWidget (w);
        }

        proc.setPanelLinks (std::move (links));

        if (onChange)
            onChange();

        if (! refreshRows)
            return;

        // later, because the row that asked is one of those being replaced
        juce::Component::SafePointer<LinkEditor> safe (this);
        juce::MessageManager::callAsync ([safe]
        {
            if (safe != nullptr)
                safe->rebuild();
        });
    }

    void rebuild()
    {
        const auto layout = proc.getPanel();
        rows.clear();

        for (int i = 0; i < (int) layout.links.size(); ++i)
            if (shows (layout.links[(size_t) i]))
                list.addAndMakeVisible (rows.add (new Row (*this, i, layout)));

        if (rows.isEmpty() && status.getText().isEmpty())
            status.setText ("No links yet. Links work when you leave Edit.", juce::dontSendNotification);

        layoutRows();
    }

    void layoutRows()
    {
        list.setSize (view.getWidth() - view.getScrollBarThickness(), rows.size() * 30);

        for (int i = 0; i < rows.size(); ++i)
            rows[i]->setBounds (0, i * 30, list.getWidth(), 30);
    }

    UltrapatcherProcessor& proc;
    const int focus;
    std::function<void()> onChange;

    juce::Viewport view;
    juce::Component list;
    juce::OwnedArray<Row> rows;
    juce::Label heading[5], status;
    juce::TextButton addButton { "Add link" }, fillButton { "One for every option" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LinkEditor)
};
