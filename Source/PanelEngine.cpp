#include "PluginProcessor.h"
#include "PoolParameter.h"

//==============================================================================
// The front panel's model. Widgets keep their order (back to front); every
// edit marks the preset modified. Moving and resizing is "quiet": it does not
// broadcast, so dragging stays cheap.
namespace
{
    juce::Rectangle<int> clampToPanel (juce::Rectangle<int> b, const PanelLayout& panel)
    {
        b.setSize (juce::jlimit (16, panel.width, b.getWidth()), juce::jlimit (16, panel.height, b.getHeight()));
        b.setPosition (juce::jlimit (0, panel.width - b.getWidth(), b.getX()),
                       juce::jlimit (0, panel.height - b.getHeight(), b.getY()));
        return b;
    }
}

int UltrapatcherProcessor::addWidget (PanelWidget w)
{
    w.id = panel.nextId++;

    if (w.page >= 0)
        w.page = getPanelPage();

    w.bounds = clampToPanel (w.bounds, panel);
    panel.widgets.push_back (w);
    markDirty();
    sendChangeMessage();
    return w.id;
}

void UltrapatcherProcessor::updateWidget (const PanelWidget& w)
{
    for (auto& existing : panel.widgets)
    {
        if (existing.id == w.id)
        {
            existing = w;
            existing.bounds = clampToPanel (w.bounds, panel);
            markDirty();
            sendChangeMessage();
            return;
        }
    }
}

void UltrapatcherProcessor::setWidgetBounds (int id, juce::Rectangle<int> bounds)
{
    for (auto& w : panel.widgets)
    {
        if (w.id == id)
        {
            w.bounds = clampToPanel (bounds, panel);
            markDirty();
            return;
        }
    }
}

void UltrapatcherProcessor::setWidgetGuiAspect (int id, float aspect, juce::Rectangle<int> bounds)
{
    for (auto& w : panel.widgets)
    {
        if (w.id == id)
        {
            w.guiAspect = aspect;
            w.bounds = clampToPanel (bounds, panel);
            markDirty();
            return;
        }
    }
}

void UltrapatcherProcessor::removeWidget (int id)
{
    const auto before = panel.widgets.size();

    panel.widgets.erase (std::remove_if (panel.widgets.begin(), panel.widgets.end(),
                                         [id] (const PanelWidget& w) { return w.id == id; }),
                         panel.widgets.end());

    if (panel.widgets.size() != before)
    {
        panel.links.erase (std::remove_if (panel.links.begin(), panel.links.end(),
                                           [id] (const PanelLink& l) { return l.driver == id || l.target == id; }),
                           panel.links.end());

        markDirty();
        sendChangeMessage();
    }
}

int UltrapatcherProcessor::duplicateWidget (int id)
{
    for (const auto& w : panel.widgets)
    {
        if (w.id == id)
        {
            auto copy = w;
            copy.bounds = copy.bounds.translated (16, 16);
            return addWidget (copy);
        }
    }

    return 0;
}

void UltrapatcherProcessor::reorderWidget (int id, bool toFront)
{
    auto it = std::find_if (panel.widgets.begin(), panel.widgets.end(), [id] (const PanelWidget& w) { return w.id == id; });

    if (it == panel.widgets.end())
        return;

    const auto w = *it;
    panel.widgets.erase (it);

    if (toFront)
        panel.widgets.push_back (w);
    else
        panel.widgets.insert (panel.widgets.begin(), w);

    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::moveWidgetBy (int id, int steps)
{
    auto it = std::find_if (panel.widgets.begin(), panel.widgets.end(), [id] (const PanelWidget& w) { return w.id == id; });

    if (it == panel.widgets.end() || steps == 0)
        return;

    const int from = (int) (it - panel.widgets.begin());
    const int to = juce::jlimit (0, (int) panel.widgets.size() - 1, from + steps);

    if (to == from)
        return;

    const auto w = *it;
    panel.widgets.erase (it);
    panel.widgets.insert (panel.widgets.begin() + to, w);
    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setPanelSize (int width, int height)
{
    panel.width = juce::jlimit (200, 4000, width);
    panel.height = juce::jlimit (150, 3000, height);

    for (auto& w : panel.widgets)
        w.bounds = clampToPanel (w.bounds, panel);

    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setPanelBackground (juce::uint32 colour, const juce::String& image, int fit)
{
    panel.background = colour;
    panel.backgroundImage = image;
    panel.backgroundFit = fit;
    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setPanelPage (int page)
{
    panelPage = juce::jlimit (0, panel.pageCount() - 1, page);
    sendChangeMessage();
}

// Pages are created as a pair the first time, so the original content is page 1.
int UltrapatcherProcessor::addPanelPage()
{
    if (panel.pages.empty())
        panel.pages.push_back ({ "Page 1", 0 });

    panel.pages.push_back ({ "Page " + juce::String ((int) panel.pages.size() + 1), 0 });
    panelPage = (int) panel.pages.size() - 1;
    markDirty();
    sendChangeMessage();
    return panelPage;
}

void UltrapatcherProcessor::removePanelPage (int page)
{
    if (panel.pageCount() <= 1 || ! juce::isPositiveAndBelow (page, panel.pageCount()))
        return;

    // what was on it moves to the page before; later pages close the gap
    const int into = juce::jmax (0, page - 1);

    for (auto& w : panel.widgets)
    {
        if (w.page == page)     w.page = into;
        else if (w.page > page) --w.page;

        if (w.gotoPage == page)     w.gotoPage = -1;
        else if (w.gotoPage > page) --w.gotoPage;
    }

    panel.pages.erase (panel.pages.begin() + page);

    if (panel.pages.size() <= 1)
        panel.pages.clear();

    panelPage = juce::jlimit (0, panel.pageCount() - 1, juce::jmin (panelPage, into));
    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::renamePanelPage (int page, const juce::String& name)
{
    if (juce::isPositiveAndBelow (page, (int) panel.pages.size()))
    {
        panel.pages[(size_t) page].name = name;
        markDirty();
        sendChangeMessage();
    }
}

void UltrapatcherProcessor::movePanelPage (int page, int by)
{
    const int to = page + by;

    if (! juce::isPositiveAndBelow (page, (int) panel.pages.size()) || ! juce::isPositiveAndBelow (to, (int) panel.pages.size()))
        return;

    std::swap (panel.pages[(size_t) page], panel.pages[(size_t) to]);

    for (auto& w : panel.widgets)
    {
        if (w.page == page)     w.page = to;
        else if (w.page == to)  w.page = page;

        if (w.gotoPage == page)     w.gotoPage = to;
        else if (w.gotoPage == to)  w.gotoPage = page;
    }

    if (panelPage == page)     panelPage = to;
    else if (panelPage == to)  panelPage = page;

    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setPanelPageBackground (int page, juce::uint32 argb)
{
    if (juce::isPositiveAndBelow (page, (int) panel.pages.size()))
    {
        panel.pages[(size_t) page].background = argb;
        markDirty();
        sendChangeMessage();
    }
}

void UltrapatcherProcessor::setPanelGradient (juce::uint32 colour2, int direction)
{
    panel.background2 = colour2;
    panel.gradientDirection = juce::jlimit (0, 3, direction);
    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setPanelGuides (std::vector<int> x, std::vector<int> y)
{
    panel.guidesX = std::move (x);
    panel.guidesY = std::move (y);
    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setGroupName (int group, const juce::String& name)
{
    auto& names = panel.groupNames;
    names.erase (std::remove_if (names.begin(), names.end(), [group] (const auto& n) { return n.first == group; }), names.end());

    if (name.isNotEmpty())
        names.emplace_back (group, name);

    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setPanelHideLabels (bool shouldHide)
{
    panel.hideLabels = shouldHide;
    markDirty();
    sendChangeMessage();
}

void UltrapatcherProcessor::setPanelLinks (std::vector<PanelLink> links)
{
    panel.links = std::move (links);
    markDirty();
    sendChangeMessage();
}

bool UltrapatcherProcessor::panelUsesKnob (int slot) const
{
    for (const auto& w : panel.widgets)
        if (w.slot == slot || w.slot2 == slot)
            return true;

    for (const auto& l : panel.links)
        if (l.property == LinkProperty::source && l.value.getIntValue() == slot)
            return true;

    return false;
}

float UltrapatcherProcessor::getSourceValue (int slot) const
{
    if (isMacroSlot (slot))
        return pool[(size_t) slot]->get();

    if (isModSlot (slot) && modIndexOf (slot) < modCount.load())
        return mods[(size_t) modIndexOf (slot)]->output.load();

    return 0.0f;
}

int UltrapatcherProcessor::findFreeKnobSlot() const
{
    for (int i = 0; i < kMaxMacros; ++i)
    {
        const auto& k = knobs[(size_t) i];

        if (k.targets.empty() && k.customName.isEmpty() && k.steps == 0 && ! k.icon.isSet() && ! panelUsesKnob (i))
            return i;
    }

    return -1;
}

int UltrapatcherProcessor::bindParamToNewWidget (NodeUid uid, int paramIndex, juce::Point<int> position)
{
    auto* proc = getNodeProcessor (uid);

    if (proc == nullptr || ! juce::isPositiveAndBelow (paramIndex, proc->getParameters().size()))
        return 0;

    const int slot = findFreeKnobSlot();

    if (slot < 0)
    {
        setError ("All " + juce::String (kMaxMacros) + " macros are in use");
        return 0;
    }

    if (! addTarget (slot, uid, paramIndex))
        return 0;

    PanelWidget w;
    w.type = WidgetType::knob;
    w.slot = slot;
    w.caption = proc->getParameters()[paramIndex]->getName (64);

    const auto size = defaultWidgetSize (WidgetType::knob);
    w.bounds = { position.x - size.x / 2, position.y - size.y / 2, size.x, size.y };
    return addWidget (w);
}

bool UltrapatcherProcessor::bindParamToWidget (int widgetId, NodeUid uid, int paramIndex)
{
    for (auto& w : panel.widgets)
    {
        if (w.id != widgetId)
            continue;

        if (! widgetHasSource (w.type))
            return false;

        auto* proc = getNodeProcessor (uid);

        if (proc == nullptr || ! juce::isPositiveAndBelow (paramIndex, proc->getParameters().size()))
            return false;

        // meters and readouts only watch a source; they do not drive anything
        if (widgetOnlyWatches (w.type))
            return false;

        int slot = w.slot;

        if (! isMacroSlot (slot))
        {
            slot = findFreeKnobSlot();

            if (slot < 0)
            {
                setError ("All " + juce::String (kMaxMacros) + " macros are in use");
                return false;
            }
        }

        if (! addTarget (slot, uid, paramIndex))
            return false;

        w.slot = slot;

        if (w.caption.isEmpty())
            w.caption = proc->getParameters()[paramIndex]->getName (64);

        markDirty();
        sendChangeMessage();
        return true;
    }

    return false;
}
