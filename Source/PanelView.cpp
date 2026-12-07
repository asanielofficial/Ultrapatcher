#include "PanelView.h"
#include "SourceColours.h"

namespace
{
    constexpr int kGrid = 8;
    constexpr int kHandle = 14;

    const juce::Colour kSwatches[] = {
        juce::Colour (0xffe5484d), juce::Colour (0xfff5a524), juce::Colour (0xffe6d84a), juce::Colour (0xff46c37b),
        juce::Colour (0xff35c1d6), juce::Colour (0xff4c8dff), juce::Colour (0xffb35cf0), juce::Colour (0xffff6ec7),
        juce::Colour (0xffe8eaed), juce::Colour (0xff8a919b) };

    const char* kSwatchNames[] = { "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Violet", "Pink", "White", "Grey" };

    juce::Font fontOf (float h, int style = juce::Font::plain) { return juce::Font (juce::FontOptions (h, style)); }
}

//==============================================================================
// A pad with two axes, each bound to a knob.
class XYPad : public juce::Component
{
public:
    XYPad (UltrapatcherProcessor& p, int slotX, int slotY, juce::Colour c) : proc (p), sx (slotX), sy (slotY), colour (c)
    {
        if (auto* px = proc.getPoolParameter (sx))
            ax = std::make_unique<juce::ParameterAttachment> (*px, [this] (float) { repaint(); });

        if (auto* py = proc.getPoolParameter (sy))
            ay = std::make_unique<juce::ParameterAttachment> (*py, [this] (float) { repaint(); });
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        theme::field (g, getLocalBounds());
        g.setColour (theme::pal().text.withAlpha (0.1f));

        for (int i = 1; i < 4; ++i)
        {
            g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
            g.drawHorizontalLine ((int) (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());
        }

        const float x = r.getX() + r.getWidth() * value (sx);
        const float y = r.getBottom() - r.getHeight() * value (sy);

        g.setColour (colour.withAlpha (0.45f));
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        g.setColour (colour);
        g.fillEllipse (x - 8.0f, y - 8.0f, 16.0f, 16.0f);
        g.setColour (theme::pal().text.withAlpha (0.8f));
        g.drawEllipse (x - 8.0f, y - 8.0f, 16.0f, 16.0f, 1.2f);
    }

    void setColourOfThumb (juce::Colour c) { colour = c; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int s : { sx, sy })
            if (auto* p = proc.getPoolParameter (s))
                p->beginChangeGesture();

        set (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override { set (e); }

    void mouseUp (const juce::MouseEvent&) override
    {
        for (int s : { sx, sy })
            if (auto* p = proc.getPoolParameter (s))
                p->endChangeGesture();
    }

private:
    float value (int slot) const { return slot >= 0 && slot < UltrapatcherProcessor::kPoolSize ? proc.getSourceValue (slot) : 0.5f; }

    void set (const juce::MouseEvent& e)
    {
        const float px = juce::jlimit (0.0f, 1.0f, (float) e.x / (float) juce::jmax (1, getWidth()));
        const float py = juce::jlimit (0.0f, 1.0f, 1.0f - (float) e.y / (float) juce::jmax (1, getHeight()));

        if (auto* p = proc.getPoolParameter (sx)) p->setValueNotifyingHost (px);
        if (auto* p = proc.getPoolParameter (sy)) p->setValueNotifyingHost (py);
        repaint();
    }

    UltrapatcherProcessor& proc;
    int sx, sy;
    juce::Colour colour;
    std::unique_ptr<juce::ParameterAttachment> ax, ay;
};

//==============================================================================
// One panel control. In play mode it hosts a real JUCE control bound to its
// knob; in edit mode it is only drawn, and the PanelContent handles the mouse.
class WidgetView : public juce::Component
{
public:
    WidgetView (UltrapatcherProcessor& p, const PanelWidget& w) : proc (p), widget (w)
    {
        rebuildChildren();
        setBounds (w.bounds);
    }

    void update (const PanelWidget& w)
    {
        const bool rebuild = w.type != widget.type || w.slot != widget.slot || w.slot2 != widget.slot2;
        widget = w;

        if (rebuild)
            rebuildChildren();

        if (captionLabel != nullptr)
            captionLabel->setText (widget.caption, juce::dontSendNotification);

        if (button != nullptr)
            button->setButtonText (widget.caption.isNotEmpty() ? widget.caption : "Button");

        applyColour();
        setBounds (w.bounds);
        resized();
        repaint();
    }

    void setEditing (bool shouldEdit)
    {
        editing = shouldEdit;
        setInterceptsMouseClicks (false, ! editing);
        repaint();
    }

    void tick()
    {
        if (widget.type == WidgetType::meter)
            repaint();
    }

    const PanelWidget& getWidget() const { return widget; }

    juce::Colour colour() const
    {
        if (widget.colour != 0)
            return juce::Colour (widget.colour);

        return widget.slot >= 0 ? sourceColour (widget.slot) : theme::pal().wave;
    }

    void lookAndFeelChanged() override
    {
        applyColour();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();

        switch (widget.type)
        {
            case WidgetType::box:
            {
                // a group box in the widget's colour
                classic::bevel (g, getLocalBounds().reduced (1), true);
                g.setColour (colour().withAlpha (0.55f));
                g.drawRect (getLocalBounds().reduced (3), 1);
                g.setColour (theme::readableOn (colour(), theme::pal().face, 4.5f));
                g.setFont (fontOf (13.0f, juce::Font::bold));
                g.drawText (widget.caption, getLocalBounds().reduced (12, 6).removeFromTop (20), juce::Justification::centredLeft, true);
                break;
            }

            case WidgetType::label:
            {
                g.setColour (widget.colour != 0 ? theme::readableOn (colour(), theme::pal().face) : theme::pal().text);
                g.setFont (fontOf ((float) juce::jlimit (10, 48, getHeight() - 8), juce::Font::bold));
                g.drawText (widget.caption.isNotEmpty() ? widget.caption : "Label", getLocalBounds().reduced (4, 0),
                            juce::Justification::centredLeft, true);
                break;
            }

            case WidgetType::meter:
            {
                auto area = getLocalBounds().reduced (2);
                const auto cap = area.removeFromBottom (widget.caption.isNotEmpty() && getHeight() > 36 ? 16 : 0);
                const float v = juce::jlimit (0.0f, 1.0f, widget.slot >= 0 ? proc.getSourceValue (widget.slot) : 0.0f);
                auto track = area.toFloat();

                theme::field (g, area);
                track = track.reduced (2.0f);
                g.setColour (colour());

                if (getWidth() >= getHeight())
                    g.fillRect (track.withWidth (juce::jmax (4.0f, track.getWidth() * v)));
                else
                    g.fillRect (track.withTop (track.getBottom() - juce::jmax (4.0f, track.getHeight() * v)));

                g.setFont (fontOf (12.0f));

                if (cap.isEmpty())
                {
                    // too short for a caption underneath: put it inside the bar
                    g.setColour (juce::Colour (0xcc000000));
                    g.drawText (widget.caption, track.reduced (9.0f, 0.0f).translated (1.0f, 1.0f), juce::Justification::centredLeft, true);
                    g.setColour (juce::Colours::white);
                    g.drawText (widget.caption, track.reduced (9.0f, 0.0f), juce::Justification::centredLeft, true);
                }
                else
                {
                    g.setColour (theme::pal().text);
                    g.drawText (widget.caption, cap, juce::Justification::centred, true);
                }

                break;
            }

            case WidgetType::knob:
            case WidgetType::sliderV:
            case WidgetType::sliderH:
            case WidgetType::button:
            case WidgetType::xy:
                break;   // drawn by their child controls
        }

        if (editing)
        {
            g.setColour (theme::pal().text.withAlpha (0.25f));
            g.drawRect (getLocalBounds(), 1);

            // an interactive control with nothing behind it
            if (widgetHasSource (widget.type) && widget.slot < 0)
            {
                g.setColour (juce::Colour (0xfff5a524));
                g.fillEllipse (4.0f, 4.0f, 8.0f, 8.0f);
            }
        }
    }

    void resized() override
    {
        auto area = getLocalBounds();

        switch (widget.type)
        {
            case WidgetType::knob:
            case WidgetType::sliderV:
                if (captionLabel != nullptr) captionLabel->setBounds (area.removeFromBottom (20));
                if (slider != nullptr)       slider->setBounds (area);
                break;

            case WidgetType::sliderH:
                if (captionLabel != nullptr) captionLabel->setBounds (area.removeFromTop (20));
                if (slider != nullptr)       slider->setBounds (area);
                break;

            case WidgetType::button:
                if (button != nullptr) button->setBounds (area.reduced (2));
                break;

            case WidgetType::xy:
                if (captionLabel != nullptr) captionLabel->setBounds (area.removeFromBottom (20));
                if (xy != nullptr)           xy->setBounds (area);
                break;

            case WidgetType::label:
            case WidgetType::box:
            case WidgetType::meter:
                break;   // no child controls
        }
    }

private:
    void clearChildren()
    {
        sliderAttachment.reset();
        buttonAttachment.reset();
        slider.reset();
        button.reset();
        xy.reset();
        captionLabel.reset();
    }

    void applyColour()
    {
        const auto c = colour();

        if (slider != nullptr)
        {
            slider->setColour (juce::Slider::rotarySliderFillColourId, c);
            slider->setColour (juce::Slider::thumbColourId, c);
            slider->setColour (juce::Slider::trackColourId, c.withAlpha (0.55f));
        }

        if (button != nullptr)
        {
            button->setColour (juce::TextButton::buttonOnColourId, c);
            button->setColour (juce::TextButton::textColourOnId, theme::blackOrWhiteOn (c));
        }

        if (captionLabel != nullptr)
            captionLabel->setColour (juce::Label::textColourId, theme::pal().text);

        if (xy != nullptr)
            xy->setColourOfThumb (c);
    }

    void rebuildChildren()
    {
        clearChildren();
        auto* param = proc.getPoolParameter (widget.slot);   // null for no source or a modulator

        auto makeCaption = [this]
        {
            captionLabel = std::make_unique<juce::Label>();
            captionLabel->setJustificationType (juce::Justification::centred);
            captionLabel->setFont (fontOf (13.0f));
            captionLabel->setText (widget.caption, juce::dontSendNotification);
            captionLabel->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*captionLabel);
        };

        switch (widget.type)
        {
            case WidgetType::knob:
            case WidgetType::sliderV:
            case WidgetType::sliderH:
            {
                slider = std::make_unique<juce::Slider>();
                slider->setSliderStyle (widget.type == WidgetType::knob    ? juce::Slider::RotaryHorizontalVerticalDrag
                                        : widget.type == WidgetType::sliderV ? juce::Slider::LinearVertical
                                                                             : juce::Slider::LinearHorizontal);
                slider->setTextBoxStyle (widget.type == WidgetType::sliderH ? juce::Slider::TextBoxRight : juce::Slider::TextBoxBelow,
                                         false, 60, 16);
                slider->setNumDecimalPlacesToDisplay (2);
                addAndMakeVisible (*slider);
                makeCaption();

                if (param != nullptr)
                    sliderAttachment = std::make_unique<juce::SliderParameterAttachment> (*param, *slider, nullptr);
                else
                    slider->setEnabled (false);

                break;
            }

            case WidgetType::button:
            {
                button = std::make_unique<juce::TextButton> (widget.caption.isNotEmpty() ? widget.caption : "Button");
                button->setClickingTogglesState (true);
                addAndMakeVisible (*button);

                if (param != nullptr)
                    buttonAttachment = std::make_unique<juce::ButtonParameterAttachment> (*param, *button, nullptr);
                else
                    button->setEnabled (false);

                break;
            }

            case WidgetType::xy:
                xy = std::make_unique<XYPad> (proc, widget.slot, widget.slot2, colour());
                addAndMakeVisible (*xy);
                makeCaption();
                break;

            case WidgetType::label:
            case WidgetType::box:
            case WidgetType::meter:
                break;   // drawn directly, no child controls
        }

        applyColour();
        setEditing (editing);
        resized();
    }

    UltrapatcherProcessor& proc;
    PanelWidget widget;
    bool editing = false;

    std::unique_ptr<juce::Slider> slider;
    std::unique_ptr<juce::TextButton> button;
    std::unique_ptr<XYPad> xy;
    std::unique_ptr<juce::Label> captionLabel;
    std::unique_ptr<juce::SliderParameterAttachment> sliderAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> buttonAttachment;
};

//==============================================================================
// The design surface: the widgets at their real size, scaled to fit by the PanelView.
class PanelContent : public juce::Component,
                     public juce::DragAndDropTarget,
                     private juce::Timer
{
public:
    explicit PanelContent (UltrapatcherProcessor& p) : proc (p)
    {
        setWantsKeyboardFocus (true);
        startTimerHz (30);
        refresh();
    }

    std::function<void()> onSelectionChanged;
    bool snap = true;

    void refresh()
    {
        const auto layout = proc.getPanel();
        designW = layout.width;
        designH = layout.height;

        std::vector<std::unique_ptr<WidgetView>> ordered;

        for (const auto& w : layout.widgets)
        {
            auto it = std::find_if (views.begin(), views.end(),
                                    [&] (const std::unique_ptr<WidgetView>& v) { return v != nullptr && v->getWidget().id == w.id; });

            if (it != views.end())
            {
                (*it)->update (w);
                ordered.push_back (std::move (*it));
            }
            else
            {
                auto v = std::make_unique<WidgetView> (proc, w);
                v->setEditing (editing);
                addAndMakeVisible (*v);
                ordered.push_back (std::move (v));
            }
        }

        views = std::move (ordered);   // anything left in the old list is destroyed here

        for (auto& v : views)
            v->toFront (false);        // z order follows the model

        for (auto it = selection.begin(); it != selection.end();)
            it = findView (*it) == nullptr ? selection.erase (it) : std::next (it);

        repaint();
    }

    void setEditing (bool shouldEdit)
    {
        editing = shouldEdit;

        for (auto& v : views)
            v->setEditing (editing);

        if (! editing)
            selection.clear();

        repaint();
    }

    int getDesignWidth() const  { return designW; }
    int getDesignHeight() const { return designH; }
    std::vector<int> getSelection() const { return { selection.begin(), selection.end() }; }
    bool isSelected (int id) const { return selection.count (id) > 0; }
    WidgetView* findView (int id) const
    {
        for (auto& v : views)
            if (v->getWidget().id == id)
                return v.get();

        return nullptr;
    }

    void selectOnly (int id)
    {
        selection.clear();

        if (id != 0)
            selection.insert (id);

        changed();
    }

    void selectAll()
    {
        selection.clear();

        for (auto& v : views)
            selection.insert (v->getWidget().id);

        changed();
    }

    void selectInRect (juce::Rectangle<int> area, bool additive)
    {
        if (! additive)
            selection.clear();

        for (auto& v : views)
            if (area.intersects (v->getBounds()))
                selection.insert (v->getWidget().id);

        changed();
    }

    void deleteSelection()
    {
        const auto doomed = getSelection();
        selection.clear();

        for (int id : doomed)
            proc.removeWidget (id);

        refresh();
        changed();
    }

    void duplicateSelection()
    {
        const auto source = getSelection();
        selection.clear();

        for (int id : source)
            if (const int copy = proc.duplicateWidget (id); copy != 0)
                selection.insert (copy);

        refresh();
        changed();
    }

    void paint (juce::Graphics& g) override
    {
        theme::panel (g, getLocalBounds());

        if (editing)
        {
            g.setColour (theme::pal().text.withAlpha (0.3f));

            for (int x = kGrid * 4; x < getWidth(); x += kGrid * 4)
                for (int y = kGrid * 4; y < getHeight(); y += kGrid * 4)
                    g.fillRect (x, y, 1, 1);
        }

    }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! editing)
            return;

        for (auto& v : views)
        {
            const int id = v->getWidget().id;

            if (isSelected (id))
            {
                g.setColour (theme::readableOn (theme::pal().selection, theme::pal().face));
                g.drawRect (v->getBounds().expanded (1), 2);

                if (selection.size() == 1)
                {
                    g.fillRect (resizeHandle (v->getBounds()));
                }
            }

            if (id == dropTarget)
            {
                g.setColour (juce::Colour (0xff46c37b));
                g.drawRect (v->getBounds().expanded (2), 3);
            }
        }

        if (marquee)
        {
            const auto r = juce::Rectangle<int> (marqueeStart, marqueeEnd);
            g.setColour (theme::pal().selection.withAlpha (0.18f));
            g.fillRect (r);
            g.setColour (theme::readableOn (theme::pal().selection, theme::pal().face));
            g.drawRect (r, 1);
        }

        if (dropTarget == 0 && dropActive)
        {
            g.setColour (juce::Colour (0xff46c37b));
            g.drawRect (getLocalBounds().reduced (1), 2);
        }
    }

    //==========================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! editing)
            return;

        if (isShowing())
            grabKeyboardFocus();

        const auto p = e.getPosition();
        const bool additive = e.mods.isShiftDown() || e.mods.isCommandDown() || e.mods.isCtrlDown();
        moved = false;

        // the corner handle of a lone selected widget
        if (selection.size() == 1)
            if (auto* v = findView (*selection.begin()); v != nullptr && resizeHandle (v->getBounds()).contains (p))
            {
                mode = Mode::resize;
                active = v->getWidget().id;
                startBounds[active] = v->getBounds();
                mouseStart = p;
                return;
            }

        if (auto* v = hitWidget (p))
        {
            const int id = v->getWidget().id;
            wasSelected = isSelected (id);
            clickAdditive = additive;

            if (additive)
            {
                if (wasSelected)
                {
                    selection.erase (id);
                    changed();
                    return;
                }

                selection.insert (id);
                changed();
            }
            else if (! wasSelected)
            {
                selectOnly (id);
            }

            mode = Mode::move;
            active = id;
            mouseStart = p;
            startBounds.clear();

            for (int sel : selection)
                if (auto* sv = findView (sel))
                    startBounds[sel] = sv->getBounds();

            return;
        }

        marqueeBase = additive ? selection : std::set<int>();
        mode = Mode::marquee;
        marquee = true;
        marqueeStart = marqueeEnd = p;

        if (! additive)
        {
            selection.clear();
            changed();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! editing)
            return;

        const auto p = e.getPosition();

        if (mode == Mode::marquee)
        {
            marqueeEnd = p;
            selection = marqueeBase;

            for (auto& v : views)
                if (juce::Rectangle<int> (marqueeStart, marqueeEnd).intersects (v->getBounds()))
                    selection.insert (v->getWidget().id);

            changed();
            return;
        }

        if (mode == Mode::none || (! moved && p.getDistanceFrom (mouseStart) < 3))
            return;

        moved = true;
        auto delta = p - mouseStart;

        if (mode == Mode::resize)
        {
            auto b = startBounds[active];
            auto w = juce::jmax (16, b.getWidth() + delta.x);
            auto h = juce::jmax (16, b.getHeight() + delta.y);

            if (snap)
            {
                w = juce::jmax (kGrid * 2, (w + kGrid / 2) / kGrid * kGrid);
                h = juce::jmax (kGrid * 2, (h + kGrid / 2) / kGrid * kGrid);
            }

            applyBounds (active, { b.getX(), b.getY(), juce::jmin (w, designW - b.getX()), juce::jmin (h, designH - b.getY()) });
            return;
        }

        // moving: snap the widget you grabbed, and move the rest by the same amount
        if (snap)
        {
            const auto origin = startBounds[active].getPosition();
            const auto target = origin + delta;
            delta = juce::Point<int> ((target.x + kGrid / 2) / kGrid * kGrid, (target.y + kGrid / 2) / kGrid * kGrid) - origin;
        }

        int minX = 1 << 30, minY = 1 << 30, maxR = 0, maxB = 0;

        for (auto& [id, b] : startBounds)
        {
            minX = juce::jmin (minX, b.getX());      minY = juce::jmin (minY, b.getY());
            maxR = juce::jmax (maxR, b.getRight());  maxB = juce::jmax (maxB, b.getBottom());
        }

        delta.x = juce::jlimit (-minX, juce::jmax (-minX, designW - maxR), delta.x);
        delta.y = juce::jlimit (-minY, juce::jmax (-minY, designH - maxB), delta.y);

        for (auto& [id, b] : startBounds)
            applyBounds (id, b.translated (delta.x, delta.y));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! editing)
            return;

        const bool collapse = mode == Mode::move && ! moved && ! clickAdditive && wasSelected && selection.size() > 1;
        const int id = active;

        mode = Mode::none;
        marquee = false;
        active = 0;
        startBounds.clear();

        if (collapse)
            selectOnly (id);

        repaint();
        changed();   // the inspector shows the new geometry
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (! editing)
            return false;

        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        {
            deleteSelection();
            return true;
        }

        const bool command = key.getModifiers().isCommandDown() || key.getModifiers().isCtrlDown();

        const auto letter = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

        if (command && letter == 'A') { selectAll(); return true; }
        if (command && letter == 'D') { duplicateSelection(); return true; }

        if (key == juce::KeyPress::escapeKey)
        {
            selectOnly (0);
            return true;
        }

        const int step = key.getModifiers().isShiftDown() ? kGrid : 1;
        juce::Point<int> nudge;

        if (key == juce::KeyPress::leftKey)       nudge = { -step, 0 };
        else if (key == juce::KeyPress::rightKey) nudge = { step, 0 };
        else if (key == juce::KeyPress::upKey)    nudge = { 0, -step };
        else if (key == juce::KeyPress::downKey)  nudge = { 0, step };
        else return false;

        for (int sel : selection)
            if (auto* v = findView (sel))
                applyBounds (sel, v->getBounds().translated (nudge.x, nudge.y));

        changed();
        return true;
    }

    //==========================================================================
    // A parameter dragged from the Parameters list.
    bool isInterestedInDragSource (const SourceDetails& details) override
    {
        NodeUid uid; int index;
        return editing && readParamDrag (details.description, uid, index);
    }

    void itemDragEnter (const SourceDetails& details) override { dropActive = true; itemDragMove (details); }

    void itemDragMove (const SourceDetails& details) override
    {
        auto* v = hitWidget (details.localPosition);
        const int target = v != nullptr && widgetHasSource (v->getWidget().type) && v->getWidget().type != WidgetType::meter
                               ? v->getWidget().id : 0;

        if (target != dropTarget)
        {
            dropTarget = target;
            repaint();
        }
    }

    void itemDragExit (const SourceDetails&) override
    {
        dropActive = false;
        dropTarget = 0;
        repaint();
    }

    void itemDropped (const SourceDetails& details) override
    {
        NodeUid uid; int index;
        const bool ok = readParamDrag (details.description, uid, index);
        const int target = dropTarget;

        dropActive = false;
        dropTarget = 0;

        if (! ok)
            return;

        if (target != 0)
        {
            proc.bindParamToWidget (target, uid, index);
            refresh();
            selectOnly (target);
        }
        else if (hitWidget (details.localPosition) == nullptr)
        {
            const int id = proc.bindParamToNewWidget (uid, index, details.localPosition);
            refresh();

            if (id != 0)
                selectOnly (id);
        }

        repaint();
    }

private:
    enum class Mode { none, move, resize, marquee };

    static juce::Rectangle<int> resizeHandle (juce::Rectangle<int> b)
    {
        return { b.getRight() - kHandle, b.getBottom() - kHandle, kHandle, kHandle };
    }

    WidgetView* hitWidget (juce::Point<int> p) const
    {
        for (int i = (int) views.size(); --i >= 0;)
            if (views[(size_t) i]->getBounds().contains (p))
                return views[(size_t) i].get();

        return nullptr;
    }

    void applyBounds (int id, juce::Rectangle<int> b)
    {
        proc.setWidgetBounds (id, b);

        if (auto* v = findView (id))
        {
            for (const auto& w : proc.getPanel().widgets)
                if (w.id == id)
                    b = w.bounds;   // the model's clamped result

            v->setBounds (b);
        }

        repaint();
    }

    void changed()
    {
        repaint();

        if (onSelectionChanged)
            onSelectionChanged();
    }

    void timerCallback() override
    {
        for (auto& v : views)
            v->tick();
    }

    UltrapatcherProcessor& proc;
    std::vector<std::unique_ptr<WidgetView>> views;
    std::set<int> selection;
    int designW = 900, designH = 520;
    bool editing = false;

    Mode mode = Mode::none;
    int active = 0;
    std::map<int, juce::Rectangle<int>> startBounds;
    juce::Point<int> mouseStart;
    bool moved = false, wasSelected = false, clickAdditive = false;

    bool marquee = false;
    std::set<int> marqueeBase;
    juce::Point<int> marqueeStart, marqueeEnd;

    int dropTarget = 0;
    bool dropActive = false;
};

//==============================================================================
// Properties of the selected widget, or of the panel when nothing is selected.
class PanelInspector : public juce::Component
{
public:
    PanelInspector (UltrapatcherProcessor& p, PanelContent& c) : proc (p), content (c)
    {
        for (auto* l : { &title, &captionL, &sourceL, &source2L, &colourL, &xL, &yL, &wL, &hL })
        {
            addAndMakeVisible (l);
            l->setFont (fontOf (12.5f));
        }

        title.setFont (fontOf (14.0f, juce::Font::bold));
        captionL.setText ("Caption", juce::dontSendNotification);
        sourceL.setText ("Source", juce::dontSendNotification);
        source2L.setText ("Vertical source", juce::dontSendNotification);
        colourL.setText ("Colour", juce::dontSendNotification);
        xL.setText ("X", juce::dontSendNotification);
        yL.setText ("Y", juce::dontSendNotification);
        wL.setText ("W", juce::dontSendNotification);
        hL.setText ("H", juce::dontSendNotification);

        for (auto* c2 : std::initializer_list<juce::Component*> { &caption, &source, &source2, &colourBox, &xEdit, &yEdit, &wEdit, &hEdit,
                                                                   &duplicateButton, &deleteButton, &frontButton, &backButton })
            addAndMakeVisible (c2);

        for (auto* t : { &xEdit, &yEdit, &wEdit, &hEdit })
        {
            t->setInputRestrictions (5, "0123456789");
            t->onReturnKey = [this] { apply(); };
            t->onFocusLost = [this] { apply(); };
        }

        caption.onTextChange = [this] { apply(); };
        source.onChange = [this] { apply(); };
        source2.onChange = [this] { apply(); };
        colourBox.onChange = [this] { apply(); };

        duplicateButton.onClick = [this] { content.duplicateSelection(); };
        deleteButton.onClick    = [this] { content.deleteSelection(); };
        frontButton.onClick     = [this] { for (int id : content.getSelection()) proc.reorderWidget (id, true);  content.refresh(); };
        backButton.onClick      = [this] { for (int id : content.getSelection()) proc.reorderWidget (id, false); content.refresh(); };

        colourBox.addItem ("Auto (follow the source)", 1);

        for (int i = 0; i < 10; ++i)
            colourBox.addItem (kSwatchNames[i], 2 + i);

        refresh();
    }

    void lookAndFeelChanged() override
    {
        for (auto* t : { &caption, &xEdit, &yEdit, &wEdit, &hEdit })
            theme::refreshEditor (*t);
    }

    void refresh()
    {
        const juce::ScopedValueSetter<bool> guard (refreshing, true);
        const auto selection = content.getSelection();
        const auto layout = proc.getPanel();

        current = {};
        mode = selection.empty() ? Mode::panel : selection.size() == 1 ? Mode::single : Mode::multi;

        if (mode == Mode::single)
            for (const auto& w : layout.widgets)
                if (w.id == selection.front())
                    current = w;

        if (current.id == 0 && mode == Mode::single)
            mode = Mode::panel;

        // sources: knobs by name, and modulators for a meter
        source.clear (juce::dontSendNotification);
        source2.clear (juce::dontSendNotification);
        source.addItem ("(none)", 1);
        source2.addItem ("(none)", 1);

        for (int i = 0; i < UltrapatcherProcessor::kPoolSize; ++i)
        {
            const auto name = "Knob " + juce::String (i + 1) + ": " + proc.getSourceName (i);
            source.addItem (name, 2 + i);
            source2.addItem (name, 2 + i);
        }

        if (mode == Mode::single && current.type == WidgetType::meter)
            for (int m = 0; m < UltrapatcherProcessor::kMods; ++m)
                source.addItem (proc.getSourceName (UltrapatcherProcessor::modSlot (m)), 2 + UltrapatcherProcessor::modSlot (m));

        if (mode == Mode::single)
        {
            title.setText (widgetTypeLabel (current.type), juce::dontSendNotification);
            caption.setText (current.caption, juce::dontSendNotification);
            source.setSelectedId (current.slot < 0 ? 1 : 2 + current.slot, juce::dontSendNotification);
            source2.setSelectedId (current.slot2 < 0 ? 1 : 2 + current.slot2, juce::dontSendNotification);

            int colourId = 1;

            for (int i = 0; i < 10; ++i)
                if (current.colour == kSwatches[i].getARGB())
                    colourId = 2 + i;

            colourBox.setSelectedId (colourId, juce::dontSendNotification);
            xEdit.setText (juce::String (current.bounds.getX()), false);
            yEdit.setText (juce::String (current.bounds.getY()), false);
            wEdit.setText (juce::String (current.bounds.getWidth()), false);
            hEdit.setText (juce::String (current.bounds.getHeight()), false);
        }
        else if (mode == Mode::panel)
        {
            title.setText ("Panel", juce::dontSendNotification);
            wEdit.setText (juce::String (layout.width), false);
            hEdit.setText (juce::String (layout.height), false);
        }
        else
        {
            title.setText (juce::String ((int) selection.size()) + " widgets selected", juce::dontSendNotification);
        }

        const bool single = mode == Mode::single;
        const bool hasSource = single && widgetHasSource (current.type);

        captionL.setVisible (single);    caption.setVisible (single);
        sourceL.setVisible (hasSource);  source.setVisible (hasSource);
        source2L.setVisible (single && current.type == WidgetType::xy);
        source2.setVisible (single && current.type == WidgetType::xy);
        colourL.setVisible (single);     colourBox.setVisible (single);
        xL.setVisible (single);          xEdit.setVisible (single);
        yL.setVisible (single);          yEdit.setVisible (single);
        wL.setVisible (single || mode == Mode::panel);  wEdit.setVisible (single || mode == Mode::panel);
        hL.setVisible (single || mode == Mode::panel);  hEdit.setVisible (single || mode == Mode::panel);
        duplicateButton.setVisible (mode != Mode::panel);  deleteButton.setVisible (mode != Mode::panel);
        frontButton.setVisible (mode != Mode::panel);      backButton.setVisible (mode != Mode::panel);
        resized();
    }

    void paint (juce::Graphics& g) override { theme::panel (g, getLocalBounds()); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (10);
        title.setBounds (area.removeFromTop (24));
        area.removeFromTop (6);

        auto row = [&] (juce::Label& l, juce::Component& c)
        {
            if (! l.isVisible())
                return;

            l.setBounds (area.removeFromTop (18));
            c.setBounds (area.removeFromTop (26));
            area.removeFromTop (6);
        };

        row (captionL, caption);
        row (sourceL, source);
        row (source2L, source2);
        row (colourL, colourBox);

        if (xL.isVisible())
        {
            auto r1 = area.removeFromTop (18);
            xL.setBounds (r1.removeFromLeft (r1.getWidth() / 2));
            yL.setBounds (r1);
            auto r2 = area.removeFromTop (26);
            xEdit.setBounds (r2.removeFromLeft (r2.getWidth() / 2 - 3));
            r2.removeFromLeft (6);
            yEdit.setBounds (r2);
            area.removeFromTop (6);
        }

        if (wL.isVisible())
        {
            auto r1 = area.removeFromTop (18);
            wL.setBounds (r1.removeFromLeft (r1.getWidth() / 2));
            hL.setBounds (r1);
            auto r2 = area.removeFromTop (26);
            wEdit.setBounds (r2.removeFromLeft (r2.getWidth() / 2 - 3));
            r2.removeFromLeft (6);
            hEdit.setBounds (r2);
            area.removeFromTop (10);
        }

        if (duplicateButton.isVisible())
        {
            auto r1 = area.removeFromTop (28);
            duplicateButton.setBounds (r1.removeFromLeft (r1.getWidth() / 2 - 3));
            r1.removeFromLeft (6);
            deleteButton.setBounds (r1);
            area.removeFromTop (6);
            auto r2 = area.removeFromTop (28);
            frontButton.setBounds (r2.removeFromLeft (r2.getWidth() / 2 - 3));
            r2.removeFromLeft (6);
            backButton.setBounds (r2);
        }
    }

private:
    enum class Mode { panel, single, multi };

    void apply()
    {
        if (refreshing)
            return;

        if (mode == Mode::panel)
        {
            proc.setPanelSize (wEdit.getText().getIntValue(), hEdit.getText().getIntValue());
            content.refresh();
            return;
        }

        if (mode != Mode::single)
            return;

        auto w = current;
        w.caption = caption.getText();
        w.slot = source.getSelectedId() <= 1 ? -1 : source.getSelectedId() - 2;
        w.slot2 = source2.getSelectedId() <= 1 ? -1 : source2.getSelectedId() - 2;
        w.colour = colourBox.getSelectedId() <= 1 ? 0 : kSwatches[colourBox.getSelectedId() - 2].getARGB();
        w.bounds = { xEdit.getText().getIntValue(), yEdit.getText().getIntValue(),
                     juce::jmax (16, wEdit.getText().getIntValue()), juce::jmax (16, hEdit.getText().getIntValue()) };

        // an interactive control can only be bound to a knob, never a modulator
        if (widgetIsInteractive (w.type) && w.slot >= UltrapatcherProcessor::kPoolSize)
            w.slot = -1;

        proc.updateWidget (w);
        current = w;
        content.refresh();
    }

    UltrapatcherProcessor& proc;
    PanelContent& content;
    PanelWidget current;
    Mode mode = Mode::panel;
    bool refreshing = false;

    juce::Label title, captionL, sourceL, source2L, colourL, xL, yL, wL, hL;
    juce::TextEditor caption, xEdit, yEdit, wEdit, hEdit;
    juce::ComboBox source, source2, colourBox;
    juce::TextButton duplicateButton { "Duplicate" }, deleteButton { "Delete" },
                     frontButton { "To front" }, backButton { "To back" };
};

//==============================================================================
PanelView::PanelView (UltrapatcherProcessor& p) : proc (p)
{
    content = std::make_unique<PanelContent> (proc);
    inspector = std::make_unique<PanelInspector> (proc, *content);

    addAndMakeVisible (*content);
    addAndMakeVisible (*inspector);
    addAndMakeVisible (editButton);
    addAndMakeVisible (snapButton);
    addAndMakeVisible (hint);

    editButton.setClickingTogglesState (false);
    editButton.onClick = [this] { setEditing (! editing); };

    snapButton.setClickingTogglesState (true);
    snapButton.setToggleState (true, juce::dontSendNotification);
    snapButton.onClick = [this] { content->snap = snapButton.getToggleState(); };

    hint.setFont (fontOf (12.5f));
    hint.setMinimumHorizontalScale (1.0f);

    for (auto type : { WidgetType::knob, WidgetType::sliderV, WidgetType::sliderH, WidgetType::button,
                       WidgetType::xy, WidgetType::label, WidgetType::box, WidgetType::meter })
    {
        auto* b = paletteButtons.add (new juce::TextButton (widgetTypeLabel (type)));
        b->onClick = [this, type] { addWidgetOfType (type); };
        addAndMakeVisible (b);
    }

    content->onSelectionChanged = [this] { inspector->refresh(); };
    setEditing (false);
    lookAndFeelChanged();
}

PanelView::~PanelView() = default;

void PanelView::lookAndFeelChanged()
{
    hint.setColour (juce::Label::textColourId, theme::muted());
}

void PanelView::setEditing (bool shouldEdit)
{
    editing = shouldEdit;
    content->setEditing (editing);
    inspector->setVisible (editing);
    snapButton.setVisible (editing);

    for (auto* b : paletteButtons)
        b->setVisible (editing);

    editButton.setToggleState (editing, juce::dontSendNotification);
    hint.setText (editing ? "Drop a parameter from the Parameters list to make a knob for it."
                          : "Press Edit to design this panel.", juce::dontSendNotification);

    inspector->refresh();
    resized();

    if (onEditingChanged)
        onEditingChanged();
}

void PanelView::refresh()
{
    content->refresh();
    inspector->refresh();
    layoutContent();
}

void PanelView::addWidgetOfType (WidgetType type)
{
    const auto size = defaultWidgetSize (type);
    const auto layout = proc.getPanel();
    const int offset = ((int) layout.widgets.size() % 8) * 24;

    PanelWidget w;
    w.type = type;
    w.bounds = { 32 + offset, 32 + offset, size.x, size.y };

    if (type == WidgetType::label)
        w.caption = "Label";

    const int id = proc.addWidget (w);
    content->refresh();
    content->selectOnly (id);
}

void PanelView::paint (juce::Graphics& g)
{
    g.fillAll (theme::pal().face);
}

void PanelView::resized()
{
    auto area = getLocalBounds().reduced (6);
    auto bar = area.removeFromTop (28);

    editButton.setBounds (bar.removeFromLeft (64));
    bar.removeFromLeft (8);

    if (editing)
    {
        snapButton.setBounds (bar.removeFromLeft (56));
        bar.removeFromLeft (8);

        const int w = juce::jmax (52, juce::jmin (112, (bar.getWidth() - 7 * 4) / 8));

        for (auto* b : paletteButtons)
        {
            b->setBounds (bar.removeFromLeft (w));
            bar.removeFromLeft (4);
        }
    }
    else
    {
        hint.setBounds (bar);
    }

    area.removeFromTop (6);

    if (editing)
    {
        inspector->setBounds (area.removeFromRight (250));
        area.removeFromRight (8);
        hint.setBounds (bar);
    }

    contentArea = area;
    layoutContent();
}

// The panel keeps its design size and is scaled to fit what room there is.
void PanelView::layoutContent()
{
    const int dw = content->getDesignWidth(), dh = content->getDesignHeight();

    if (contentArea.isEmpty() || dw <= 0 || dh <= 0)
        return;

    const float scale = juce::jlimit (0.2f, 2.0f, juce::jmin ((float) contentArea.getWidth() / (float) dw,
                                                               (float) contentArea.getHeight() / (float) dh));

    content->setBounds (0, 0, dw, dh);
    content->setTransform (juce::AffineTransform::scale (scale)
                               .translated ((float) contentArea.getX() + ((float) contentArea.getWidth() - scale * (float) dw) * 0.5f,
                                            (float) contentArea.getY() + ((float) contentArea.getHeight() - scale * (float) dh) * 0.5f));
}
