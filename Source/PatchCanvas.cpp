#include <numeric>
#include <functional>
#include "PatchCanvas.h"
#include "Keybinds.h"

namespace
{
    const juce::Colour kAudioColour (0xff4aa3ff);
    const juce::Colour kMidiColour  (0xffe8a33d);
    constexpr float kPortRadius = 6.0f;
}

PatchCanvas::PatchCanvas (UltrapatcherProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    refresh();
}

void PatchCanvas::refresh()
{
    infos = proc.getPatchNodes();
    cords = proc.getCords();

    for (auto it = selected.begin(); it != selected.end();)
        it = infoFor (*it) == nullptr ? selected.erase (it) : std::next (it);

    if (primary != 0 && selected.count (primary) == 0)
        primary = selected.empty() ? 0 : *selected.begin();

    if (selectedCord >= (int) cords.size())
        selectedCord = -1;

    fitToContent();
    syncCardParams();

    // a loaded patch remembers where the canvas was scrolled to
    if (const int revision = proc.getPatchScrollRevision(); revision != seenScrollRevision)
    {
        seenScrollRevision = revision;

        if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        {
            const auto want = proc.getPatchScroll();
            vp->setViewPosition (want.x, want.y);
        }
    }

    repaint();
}

float PatchCanvas::baseWidth() const
{
    if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        return (float) vp->getMaximumVisibleWidth();

    return (float) getWidth();
}

// Space is unlimited to the right and down: the canvas grows past the furthest node, so there is
// always room to place the next one.
void PatchCanvas::fitToContent()
{
    auto* vp = findParentComponentOfClass<juce::Viewport>();

    if (vp == nullptr || fitting)
        return;

    const juce::ScopedValueSetter<bool> guard (fitting, true);
    float right = 0.0f, bottom = 0.0f;

    for (const auto& i : infos)
    {
        if (i.pos.x < 0.0f)      // the Output at its default place sits inside the view
            continue;

        const auto b = boundsOf (i);
        right = juce::jmax (right, b.getRight());
        bottom = juce::jmax (bottom, b.getBottom());
    }

    // room to keep going once a node gets close to the edge; no scrollbars while everything fits
    const int viewW = vp->getMaximumVisibleWidth(), viewH = vp->getMaximumVisibleHeight();
    const int w = right + 40.0f > (float) viewW ? (int) std::ceil (right) + 360 : viewW;
    const int h = bottom + 40.0f > (float) viewH ? (int) std::ceil (bottom) + 280 : viewH;

    if (w != getWidth() || h != getHeight())
        setSize (w, h);
}

//==============================================================================
const PatchNodeInfo* PatchCanvas::infoFor (NodeUid uid) const
{
    for (const auto& i : infos)
        if (i.uid == uid)
            return &i;

    return nullptr;
}

// The mixer shows the inputs in use and one spare; a plugin shows all of its
// stereo buses (main input, then sidechains).
int PatchCanvas::portsShown (const PatchNodeInfo& i, bool output) const
{
    if (output)
        return juce::jmax (1, i.outputPorts);

    if (i.inputPorts <= 1)
        return 1;

    if (! i.growingInputs)
        return i.inputPorts;

    int highest = -1;

    for (const auto& c : cords)
        if (c.dst == i.uid && ! c.midi)
            highest = juce::jmax (highest, c.port);

    return juce::jlimit (2, i.inputPorts, highest + 2);
}

int PatchCanvas::freePort (NodeUid uid) const
{
    const auto* info = infoFor (uid);
    const int ports = info != nullptr ? info->inputPorts : 1;

    for (int port = 0; port < ports; ++port)
        if (std::none_of (cords.begin(), cords.end(), [uid, port] (const Cord& c) { return c.dst == uid && ! c.midi && c.port == port; }))
            return port;

    return 0;
}

bool PatchCanvas::hasCardParams (const PatchNodeInfo& i) const
{
    if (! proc.isCardParamsShown() || i.uid == kInputUid || i.uid == kOutputUid)
        return false;

    auto* p = proc.getNodeProcessor (i.uid);
    return p != nullptr && ! p->getParameters().isEmpty();
}

// One parameter list per node that has parameters, sitting along the bottom of its card.
void PatchCanvas::syncCardParams()
{
    std::set<NodeUid> wanted;

    for (const auto& i : infos)
        if (hasCardParams (i))
        {
            auto& slot = cardParams[i.uid];

            if (slot == nullptr)
            {
                slot = std::make_unique<CardParams> (proc, i.uid);
                addAndMakeVisible (*slot);
            }

            const auto b = boundsOf (i);
            slot->setBounds (juce::Rectangle<int> ((int) b.getX() + 6, (int) (b.getBottom() - kParamsH) + 2, (int) b.getWidth() - 12, (int) kParamsH - 8));
            wanted.insert (i.uid);
        }

    for (auto it = cardParams.begin(); it != cardParams.end();)
        it = wanted.count (it->first) > 0 ? std::next (it) : cardParams.erase (it);
}

float PatchCanvas::heightOf (const PatchNodeInfo& i) const
{
    const int rows = juce::jmax (portsShown (i, false), portsShown (i, true));
    const bool midiRow = i.acceptsMidi || i.producesMidi;
    const float base = juce::jmax (kNodeH, 58.0f + 16.0f * (float) rows + (midiRow && rows > 1 ? 16.0f : 0.0f));
    return base + (hasCardParams (i) ? kParamsH : 0.0f);
}

// A negative x means "right-aligned" (the Output node until it is moved).
// Positions are only clamped for display, so resizing never rewrites a layout.
juce::Rectangle<float> PatchCanvas::boundsOf (const PatchNodeInfo& i) const
{
    const float x = i.pos.x < 0.0f ? juce::jmax (0.0f, baseWidth() - kNodeW - 20.0f) : i.pos.x;
    return { x, juce::jmax (0.0f, i.pos.y), kNodeW, heightOf (i) };
}

bool PatchCanvas::hasPort (const PatchNodeInfo& i, bool midi, bool output) const
{
    if (midi)
        return output ? i.producesMidi : i.acceptsMidi;

    return output ? i.audioOuts > 0 : i.audioIns > 0;
}

juce::Point<float> PatchCanvas::portPos (const PatchNodeInfo& i, bool midi, bool output, int port) const
{
    const auto b = boundsOf (i);
    const int rows = juce::jmax (portsShown (i, false), portsShown (i, true));
    return { output ? b.getRight() : b.getX(),
             b.getY() + (midi ? 50.0f + 16.0f * (float) rows : 50.0f + 16.0f * (float) port) };
}

PatchCanvas::PortHit PatchCanvas::hitPort (juce::Point<float> p) const
{
    for (int n = infos.size(); --n >= 0;)
    {
        const auto& i = infos.getReference (n);

        for (bool midi : { false, true })
            for (bool output : { false, true })
            {
                if (! hasPort (i, midi, output))
                    continue;

                const int ports = ! midi ? portsShown (i, output) : 1;

                for (int port = 0; port < ports; ++port)
                {
                    const auto pos = portPos (i, midi, output, port);

                    if (pos.getDistanceFrom (p) <= (ports > 1 ? kPortRadius + 2.0f : kPortRadius + 4.0f))
                        return { true, i.uid, midi, output, pos, port };
                }
            }
    }

    return {};
}

NodeUid PatchCanvas::hitNode (juce::Point<float> p) const
{
    for (int n = infos.size(); --n >= 0;)
        if (boundsOf (infos.getReference (n)).contains (p))
            return infos.getReference (n).uid;

    return 0;
}

juce::Path PatchCanvas::cordPath (juce::Point<float> from, juce::Point<float> to) const
{
    const float dx = juce::jmax (40.0f, std::abs (to.x - from.x) * 0.5f);
    juce::Path path;
    path.startNewSubPath (from);
    path.cubicTo (from.translated (dx, 0.0f), to.translated (-dx, 0.0f), to);
    return path;
}

juce::Path PatchCanvas::routedPath (juce::Point<float> a, juce::Point<float> b, float shift) const
{
    const float stub = 18.0f;
    std::vector<juce::Point<float>> pts { a };

    if (b.x - a.x >= 2.0f * stub + 4.0f)
    {
        const float xm = juce::jlimit (a.x + stub, b.x - stub, (a.x + b.x) * 0.5f + shift);

        if (std::abs (a.y - b.y) > 0.5f)
        {
            pts.push_back ({ xm, a.y });
            pts.push_back ({ xm, b.y });
        }
    }
    else
    {
        const float below = juce::jmax (a.y, b.y) + 70.0f + shift;   // goes round underneath
        pts.push_back ({ a.x + stub, a.y });
        pts.push_back ({ a.x + stub, below });
        pts.push_back ({ b.x - stub, below });
        pts.push_back ({ b.x - stub, b.y });
    }

    pts.push_back (b);

    juce::Path path;
    path.startNewSubPath (pts.front());

    for (size_t i = 1; i + 1 < pts.size(); ++i)
    {
        const auto prev = pts[i - 1], at = pts[i], next = pts[i + 1];
        const float r = juce::jmin (8.0f, prev.getDistanceFrom (at) * 0.5f, at.getDistanceFrom (next) * 0.5f);
        const auto in = (at - prev) / juce::jmax (0.001f, prev.getDistanceFrom (at));
        const auto out = (next - at) / juce::jmax (0.001f, at.getDistanceFrom (next));
        path.lineTo (at - in * r);
        path.quadraticTo (at, at + out * r);
    }

    path.lineTo (pts.back());
    return path;
}

juce::Path PatchCanvas::cordPathFor (int c) const
{
    const auto& cord = cords[(size_t) c];
    const auto* s = infoFor (cord.src);
    const auto* d = infoFor (cord.dst);

    if (s == nullptr || d == nullptr)
        return {};

    const auto a = portPos (*s, cord.midi, true, cord.srcPort);
    const auto b = portPos (*d, cord.midi, false, cord.port);

    if (! cleanWires)
        return cordPath (a, b);

    // Cords into the same node run in side-by-side lanes, ordered by where they start, so they do not overlap.
    int count = 0, rank = 0;

    for (int j = 0; j < (int) cords.size(); ++j)
    {
        const auto& other = cords[(size_t) j];

        if (other.dst != cord.dst)
            continue;

        ++count;

        if (j == c)
            continue;

        const auto* os = infoFor (other.src);
        const float oy = os != nullptr ? portPos (*os, other.midi, true, other.srcPort).y : 0.0f;

        if (oy < a.y || (oy == a.y && j < c))
            ++rank;
    }

    return routedPath (a, b, ((float) rank - (float) (count - 1) * 0.5f) * 10.0f);
}

void PatchCanvas::setCleanWires (bool clean)
{
    if (cleanWires != clean)
    {
        cleanWires = clean;
        repaint();
    }
}

int PatchCanvas::hitCord (juce::Point<float> p, float tolerance) const
{
    int best = -1;
    float bestDistance = tolerance;

    for (int c = 0; c < (int) cords.size(); ++c)
    {
        const auto path = cordPathFor (c);

        if (path.isEmpty())
            continue;

        juce::PathFlatteningIterator it (path, {}, 0.8f);

        while (it.next())
        {
            const juce::Line<float> seg (it.x1, it.y1, it.x2, it.y2);
            juce::Point<float> nearest;
            const float dist = seg.getDistanceFromPoint (p, nearest);

            if (dist < bestDistance)
            {
                bestDistance = dist;
                best = c;
            }
        }
    }

    return best;
}

// Lays the selected nodes (or all of them) out left to right in the order the signal flows,
// with branches stacked and ordered to keep cords from crossing where it can.
void PatchCanvas::tidyNodes()
{
    std::vector<NodeUid> ids;

    for (const auto& i : infos)
        if (selected.empty() || selected.count (i.uid) > 0)
            ids.push_back (i.uid);

    const int n = (int) ids.size();

    if (n < 2)
        return;

    std::map<NodeUid, int> index;

    for (int k = 0; k < n; ++k)
        index[ids[(size_t) k]] = k;

    std::vector<std::vector<int>> out ((size_t) n), in ((size_t) n);

    for (const auto& cord : cords)
    {
        auto a = index.find (cord.src), b = index.find (cord.dst);

        if (a == index.end() || b == index.end() || a->second == b->second)
            continue;

        if (std::find (out[(size_t) a->second].begin(), out[(size_t) a->second].end(), b->second) == out[(size_t) a->second].end())
        {
            out[(size_t) a->second].push_back (b->second);
            in[(size_t) b->second].push_back (a->second);
        }
    }

    // current positions give the starting order, and the origin
    std::vector<juce::Rectangle<float>> bounds;
    juce::Rectangle<float> all;

    for (auto uid : ids)
    {
        bounds.push_back (boundsOf (*infoFor (uid)));
        all = all.isEmpty() ? bounds.back() : all.getUnion (bounds.back());
    }

    const juce::Point<float> origin = selected.empty() ? juce::Point<float> (24.0f, 40.0f) : all.getPosition();

    // find the loops' back edges so they do not push things to the right forever
    std::vector<int> visit ((size_t) n, 0);
    std::set<std::pair<int, int>> back;
    std::vector<int> roots ((size_t) n);
    std::iota (roots.begin(), roots.end(), 0);
    std::stable_sort (roots.begin(), roots.end(), [&] (int x, int y)
    {
        if (in[(size_t) x].empty() != in[(size_t) y].empty())
            return in[(size_t) x].empty();

        return bounds[(size_t) x].getX() < bounds[(size_t) y].getX();
    });

    std::function<void (int)> dfs = [&] (int u)
    {
        visit[(size_t) u] = 1;

        for (int v : out[(size_t) u])
        {
            if (visit[(size_t) v] == 1)
                back.insert ({ u, v });
            else if (visit[(size_t) v] == 0)
                dfs (v);
        }

        visit[(size_t) u] = 2;
    };

    for (int r : roots)
        if (visit[(size_t) r] == 0)
            dfs (r);

    std::vector<int> layer ((size_t) n, 0);

    for (int pass = 0; pass < n; ++pass)
    {
        bool changed = false;

        for (int u = 0; u < n; ++u)
            for (int v : out[(size_t) u])
                if (back.count ({ u, v }) == 0 && layer[(size_t) v] < layer[(size_t) u] + 1)
                {
                    layer[(size_t) v] = layer[(size_t) u] + 1;
                    changed = true;
                }

        if (! changed)
            break;
    }

    const int layers = *std::max_element (layer.begin(), layer.end()) + 1;
    std::vector<std::vector<int>> column ((size_t) layers);

    for (int k = 0; k < n; ++k)
        column[(size_t) layer[(size_t) k]].push_back (k);

    for (auto& col : column)
        std::stable_sort (col.begin(), col.end(), [&] (int x, int y) { return bounds[(size_t) x].getY() < bounds[(size_t) y].getY(); });

    // a few sweeps ordering each column by the average place of its neighbours
    std::vector<float> rank ((size_t) n, 0.0f);

    auto rankAll = [&]
    {
        for (auto& col : column)
            for (size_t k = 0; k < col.size(); ++k)
                rank[(size_t) col[k]] = (float) k;
    };

    auto sweep = [&] (int from, int to, int step, bool useInputs)
    {
        for (int l = from; l != to; l += step)
        {
            auto& col = column[(size_t) l];
            std::vector<std::pair<float, int>> keyed;

            for (int node : col)
            {
                float sum = 0.0f;
                int count = 0;

                for (int other : (useInputs ? in : out)[(size_t) node])
                    if (back.count (useInputs ? std::make_pair (other, node) : std::make_pair (node, other)) == 0)
                    {
                        sum += rank[(size_t) other];
                        ++count;
                    }

                keyed.push_back ({ count > 0 ? sum / (float) count : rank[(size_t) node], node });
            }

            std::stable_sort (keyed.begin(), keyed.end(), [] (const auto& x, const auto& y) { return x.first < y.first; });

            for (size_t k = 0; k < col.size(); ++k)
                col[k] = keyed[k].second;

            rankAll();
        }
    };

    rankAll();

    for (int round = 0; round < 3; ++round)
    {
        sweep (1, layers, 1, true);
        sweep (layers - 2, -1, -1, false);
    }

    // stack each column, centred on the tallest
    const float gap = 28.0f, across = kNodeW + 100.0f;
    std::vector<float> heights ((size_t) layers, 0.0f);
    float tallest = 0.0f;

    for (int l = 0; l < layers; ++l)
    {
        for (int node : column[(size_t) l])
            heights[(size_t) l] += bounds[(size_t) node].getHeight() + gap;

        heights[(size_t) l] -= gap;
        tallest = juce::jmax (tallest, heights[(size_t) l]);
    }

    for (int l = 0; l < layers; ++l)
    {
        float y = origin.y + (tallest - heights[(size_t) l]) * 0.5f;

        for (int node : column[(size_t) l])
        {
            proc.setNodePosition (ids[(size_t) node], { std::round (origin.x + (float) l * across), std::round (y) });
            y += bounds[(size_t) node].getHeight() + gap;
        }
    }

    refresh();
    fitToContent();
}

bool PatchCanvas::nodeIsConnected (NodeUid uid) const
{
    for (const auto& c : cords)
        if (c.src == uid || c.dst == uid)
            return true;

    return false;
}

void PatchCanvas::selectionChanged()
{
    repaint();

    if (onSelectionChanged)
        onSelectionChanged();
}

void PatchCanvas::select (NodeUid node, int cordIndex)
{
    selected.clear();

    if (node != 0)
        selected.insert (node);

    primary = node;
    selectedCord = cordIndex;
    selectionChanged();
}

std::vector<NodeUid> PatchCanvas::getSelectedNodes() const
{
    return { selected.begin(), selected.end() };
}

void PatchCanvas::selectAll()
{
    selected.clear();

    for (const auto& i : infos)
        selected.insert (i.uid);

    primary = selected.empty() ? 0 : *selected.begin();
    selectedCord = -1;
    selectionChanged();
}

void PatchCanvas::clearSelection()
{
    select (0, -1);
}

// Selects every node the rectangle touches. Additive keeps the selection that
// is already there.
void PatchCanvas::selectInRect (juce::Rectangle<float> area, bool additive)
{
    if (! additive)
        selected.clear();

    for (const auto& i : infos)
        if (area.intersects (boundsOf (i)))
            selected.insert (i.uid);

    primary = selected.empty() ? 0 : *selected.rbegin();
    selectedCord = -1;
    selectionChanged();
}

void PatchCanvas::deleteSelection()
{
    std::vector<NodeUid> doomed;

    for (auto uid : selected)
        if (uid != kInputUid && uid != kOutputUid)
            doomed.push_back (uid);

    selected.clear();
    primary = 0;
    selectionChanged();

    for (auto uid : doomed)
        proc.removeNode (uid);
}

juce::Rectangle<float> PatchCanvas::marqueeRect() const
{
    return juce::Rectangle<float> (marqueeStart, marqueeEnd);
}

//==============================================================================
void PatchCanvas::paint (juce::Graphics& g)
{
    syncCardParams();   // cards move while dragged; their lists follow
    const auto& p = theme::pal();
    g.fillAll (p.window);
    const auto audioColour = theme::readableOn (kAudioColour, p.window);
    const auto midiColour = theme::readableOn (kMidiColour, p.window);

    // faint grid
    g.setColour (p.text.withAlpha (0.07f));
    for (float x = 0.0f; x < (float) getWidth(); x += 32.0f) g.drawVerticalLine ((int) x, 0.0f, (float) getHeight());
    for (float y = 0.0f; y < (float) getHeight(); y += 32.0f) g.drawHorizontalLine ((int) y, 0.0f, (float) getWidth());

    // cords
    for (int c = 0; c < (int) cords.size(); ++c)
    {
        const auto& cord = cords[(size_t) c];
        const auto* s = infoFor (cord.src);
        const auto* d = infoFor (cord.dst);

        if (s == nullptr || d == nullptr)
            continue;

        const auto path = cordPathFor (c);
        const bool cordSelected = c == selectedCord, hinted = c == insertHint;
        auto colour = cord.midi ? midiColour : audioColour;

        if (hinted)
            colour = p.text;

        g.setColour (colour.withAlpha (cordSelected || hinted ? 1.0f : 0.8f));
        const float width = (cord.midi ? 1.8f : 2.6f) + (cordSelected || hinted ? 1.6f : 0.0f);

        if (proc.isFeedbackCord (cord))   // a feedback loop is drawn dashed
        {
            juce::Path dashedCord;
            const float dashes[] = { 9.0f, 5.0f };
            juce::PathStrokeType (width).createDashedStroke (dashedCord, path, dashes, 2);
            g.fillPath (dashedCord);
        }
        else
        {
            g.strokePath (path, juce::PathStrokeType (width));
        }
    }

    // cord being dragged
    if (dragMode == DragMode::cord && cordFrom.valid)
    {
        juce::Path path = cordPath (cordFrom.pos, cordEnd);
        juce::Path dashed;
        const float dashes[] = { 6.0f, 5.0f };
        juce::PathStrokeType (2.0f).createDashedStroke (dashed, path, dashes, 2);
        g.setColour ((cordFrom.midi ? midiColour : audioColour).withAlpha (0.9f));
        g.fillPath (dashed);
    }

    // nodes
    for (const auto& i : infos)
    {
        const auto b = boundsOf (i);
        const bool isSelected = selected.count (i.uid) > 0;
        const float alpha = i.bypassed ? 0.55f : 1.0f;

        // each node is a small window: a caption bar over a raised body
        const auto box = b.toNearestInt();
        g.beginTransparencyLayer (alpha);
        classic::raised (g, box, false, false);

        auto inside = box.reduced (3);
        const auto bar = inside.removeFromTop (19);
        theme::caption (g, bar, isSelected);
        g.setColour (p.titleText);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (i.name, bar.reduced (6, 0), juce::Justification::centredLeft, true);

        g.setColour (theme::muted());
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        auto subtitleRow = inside.removeFromTop (16).reduced (7, 0);

        if (i.latency > 0 && ! i.bypassed && proc.isCpuShown() && proc.getSampleRate() > 0.0)
        {
            g.setColour (theme::muted());
            g.drawText (juce::String (i.latency * 1000.0 / proc.getSampleRate(), 1) + " ms delay",
                        subtitleRow.removeFromRight (80), juce::Justification::centredRight, false);
        }

        if (i.cpu >= 0.0f && ! i.bypassed && proc.isCpuShown())
        {
            const auto text = i.cpu < 0.001f ? juce::String ("<0.1%") : juce::String (i.cpu * 100.0f, i.cpu < 0.1f ? 1 : 0) + "%";
            const auto cpuArea = subtitleRow.removeFromRight (44);
            g.setColour (i.cpu > 0.5f ? juce::Colours::red.withAlpha (0.9f) : i.cpu > 0.2f ? juce::Colours::orange : theme::muted());
            g.drawText (text, cpuArea, juce::Justification::centredRight, false);
            g.setColour (theme::muted());
        }

        g.drawText (i.bypassed ? "bypassed" : i.subtitle, subtitleRow, juce::Justification::centredLeft, true);
        g.endTransparencyLayer();

        if (isSelected)
        {
            g.setColour (theme::readableOn (p.selection, p.window));
            g.drawRect (box.expanded (2), 2);
        }
        else if (i.uid == hoverUid && dragMode == DragMode::none)
        {
            g.setColour (p.text.withAlpha (0.35f));
            g.drawRect (box.expanded (2), 1);
        }

        // port labels
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.setColour (theme::muted());

        for (bool midi : { false, true })
        {
            if (hasPort (i, midi, false) && ! midi && i.inputPorts > 1)
            {
                for (int port = 0; port < portsShown (i); ++port)
                {
                    const auto label = i.growingInputs ? "in " + juce::String (port + 1)
                                     : port == 0 ? juce::String ("in")
                                     : (i.inputPorts > 2 ? "side " + juce::String (port) : juce::String ("side"));
                    g.drawText (label,
                                juce::Rectangle<float> (b.getX() + 10.0f, portPos (i, false, false, port).y - 6.0f, 40.0f, 12.0f),
                                juce::Justification::centredLeft);
                }
            }
            else if (hasPort (i, midi, false))
                g.drawText (midi ? "midi" : "audio",
                            juce::Rectangle<float> (b.getX() + 10.0f, portPos (i, midi, false).y - 6.0f, 40.0f, 12.0f),
                            juce::Justification::centredLeft);

            if (hasPort (i, midi, true))
            {
                const int outs = midi ? 1 : portsShown (i, true);

                for (int port = 0; port < outs; ++port)
                    g.drawText (midi ? "midi" : outs > 1 ? "out " + juce::String (port + 1) : juce::String ("audio"),
                                juce::Rectangle<float> (b.getRight() - 50.0f, portPos (i, midi, true, port).y - 6.0f, 40.0f, 12.0f),
                                juce::Justification::centredRight);
            }
        }

        // ports
        for (bool midi : { false, true })
            for (bool output : { false, true })
            {
                if (! hasPort (i, midi, output))
                    continue;

                const auto colour = midi ? midiColour : audioColour;
                bool compatible = false;

                if (dragMode == DragMode::cord && cordFrom.valid)
                    compatible = ! output && midi == cordFrom.midi && i.uid != cordFrom.uid;

                const int ports = ! midi ? portsShown (i, output) : 1;

                for (int port = 0; port < ports; ++port)
                {
                    const auto pos = portPos (i, midi, output, port);
                    g.setColour (p.dark);
                    g.fillEllipse (pos.x - kPortRadius - 1.5f, pos.y - kPortRadius - 1.5f, (kPortRadius + 1.5f) * 2, (kPortRadius + 1.5f) * 2);
                    g.setColour (compatible ? p.text : colour);
                    g.fillEllipse (pos.x - kPortRadius, pos.y - kPortRadius, kPortRadius * 2, kPortRadius * 2);
                }
            }
    }

    if (dragMode == DragMode::marquee)
    {
        const auto r = marqueeRect();
        g.setColour (p.selection.withAlpha (0.18f));
        g.fillRect (r);
        g.setColour (theme::readableOn (p.selection, p.window));
        g.drawRect (r, 1.0f);
    }

    if (infos.size() <= 2)
    {
        g.setColour (p.text.interpolatedWith (p.window, 0.35f));
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawFittedText ("Pick a plugin in the list and press Add, or drop a plugin here.\n"
                          "Drag from a port to connect. Drop a node on a cord to splice it in.",
                          getLocalBounds().reduced (60), juce::Justification::centred, 3);
    }

    classic::bevel (g, getLocalBounds(), true);

    if (proc.isCpuShown() && proc.getMode() == RackMode::patcher)
    {
        const float load = proc.getCpuMeter().load();
        auto text = "CPU " + juce::String (load * 100.0f, load < 0.1f ? 1 : 0) + "%";

        if (proc.getLatencySamples() > 0 && proc.getSampleRate() > 0.0)
            text += "   Latency " + juce::String (proc.getLatencySamples() * 1000.0 / proc.getSampleRate(), 1) + " ms";

        const auto area = getLocalBounds().removeFromBottom (22).removeFromRight (230).reduced (6, 2);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.setColour (load > 0.7f ? juce::Colours::red : load > 0.4f ? juce::Colours::orange : theme::muted());
        g.drawText (text, area, juce::Justification::centredRight, false);
    }
}

//==============================================================================
void PatchCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (isShowing())
        grabKeyboardFocus();
    const auto p = e.position;
    const bool additive = e.mods.isShiftDown() || e.mods.isCommandDown();
    const bool copyKey = (e.mods.isCtrlDown() || e.mods.isAltDown()) && ! e.mods.isShiftDown();

    if (e.mods.isPopupMenu())
    {
        if (auto node = hitNode (p))
        {
            if (selected.count (node) == 0)
                select (node, -1);
            else
                primary = node;

            showNodeMenu (node);
        }
        else if (auto cord = hitCord (p, 8.0f); cord >= 0)
        {
            select (0, cord);
            showCordMenu (cord);
        }
        else if (onContextMenu)
        {
            onContextMenu();
        }

        return;
    }

    beginDragAutoRepeat (30);
    dragMoved = false;
    dragAdditive = additive;
    dragCopy = copyStarted = copyPending = false;

    if (auto port = hitPort (p); port.valid && port.output)
    {
        dragMode = DragMode::cord;
        cordFrom = port;
        cordEnd = p;
        select (0, -1);
        return;
    }

    if (auto node = hitNode (p))
    {
        dragWasSelected = selected.count (node) > 0;

        if (copyKey && ! additive)
        {
            // Ctrl or Alt: a drag from here pulls out copies; a plain click just selects
            if (! dragWasSelected)
                select (node, -1);
            else
            {
                primary = node;
                selectedCord = -1;
                repaint();
            }

            dragCopy = node != kInputUid && node != kOutputUid;
        }
        else if (additive)
        {
            if (dragWasSelected)
            {
                selected.erase (node);
                primary = selected.empty() ? 0 : *selected.rbegin();
                selectedCord = -1;
                selectionChanged();
                return;   // toggled off: nothing to drag
            }

            selected.insert (node);
            primary = node;
            selectedCord = -1;
            selectionChanged();
        }
        else if (! dragWasSelected)
        {
            select (node, -1);
        }
        else
        {
            primary = node;
            selectedCord = -1;
            repaint();
        }

        dragMode = DragMode::node;
        dragUid = node;
        dragMouseStart = p;
        dragStart.clear();

        for (auto uid : selected)
            if (const auto* info = infoFor (uid))
                dragStart[uid] = boundsOf (*info).getPosition();

        dragStartedUnconnected = selected.size() == 1 && ! nodeIsConnected (node) && ! dragCopy
                                   && node != kInputUid && node != kOutputUid;
        return;
    }

    if (auto cord = hitCord (p, 8.0f); cord >= 0)
    {
        select (0, cord);
        return;
    }

    // Empty space: start a selection rectangle.
    marqueeBase = additive ? selected : std::set<NodeUid>();
    dragMode = DragMode::marquee;
    marqueeStart = marqueeEnd = p;

    if (! additive)
        select (0, -1);
}

void PatchCanvas::mouseDrag (const juce::MouseEvent& e)
{
    const auto p = e.position;

    if (dragMode == DragMode::cord)
    {
        cordEnd = p;
        repaint();
    }
    else if (dragMode == DragMode::marquee)
    {
        marqueeEnd = p;
        selected = marqueeBase;

        for (const auto& i : infos)
            if (marqueeRect().intersects (boundsOf (i)))
                selected.insert (i.uid);

        primary = selected.empty() ? 0 : *selected.rbegin();
        selectedCord = -1;
        selectionChanged();
    }
    else if (dragMode == DragMode::node)
    {
        if (! dragMoved && p.getDistanceFrom (dragMouseStart) < 3.0f)
            return;

        dragMoved = true;

        if (dragCopy && ! copyStarted)
        {
            copyStarted = copyPending = true;
            std::vector<NodeUid> originals;
            std::vector<juce::Point<float>> where;

            for (const auto& [uid, start] : dragStart)
                if (uid != kInputUid && uid != kOutputUid)
                {
                    originals.push_back (uid);
                    where.push_back (start);
                }

            dragStart.clear();
            const int generation = ++copyGeneration;
            juce::Component::SafePointer<PatchCanvas> safeThis (this);

            proc.duplicateNodes (originals, where, [safeThis, originals, where, generation] (std::vector<NodeUid> copies)
            {
                if (safeThis == nullptr)
                    return;

                auto& self = *safeThis;
                self.infos = self.proc.getPatchNodes();
                self.selected.clear();

                for (size_t i = 0; i < copies.size(); ++i)
                    if (copies[i] != 0)
                    {
                        self.selected.insert (copies[i]);

                        if (generation == self.copyGeneration && self.dragMode == DragMode::node)
                            self.dragStart[copies[i]] = where[i];
                    }

                if (self.selected.empty())   // nothing could be copied: keep the originals selected
                    for (auto uid : originals)
                        self.selected.insert (uid);

                self.primary = self.selected.empty() ? 0 : *self.selected.rbegin();
                self.copyPending = false;
                self.selectionChanged();
                self.refresh();
            }, ! juce::ModifierKeys::currentModifiers.isShiftDown());
        }

        if (copyPending)
            return;

        auto delta = p - dragMouseStart;

        // Keep the whole group inside the canvas.
        float minX = 1.0e9f, minY = 1.0e9f, maxX = -1.0e9f, maxY = -1.0e9f, bottom = -1.0e9f;

        for (const auto& [uid, start] : dragStart)
        {
            minX = juce::jmin (minX, start.x);  maxX = juce::jmax (maxX, start.x);
            minY = juce::jmin (minY, start.y);  maxY = juce::jmax (maxY, start.y);

            if (const auto* info = infoFor (uid))
                bottom = juce::jmax (bottom, start.y + heightOf (*info));
        }

        juce::ignoreUnused (maxX, bottom);
        delta.x = juce::jmax (-minX, delta.x);   // nothing limits the right or the bottom
        delta.y = juce::jmax (-minY, delta.y);

        for (const auto& [uid, start] : dragStart)
            proc.setNodePosition (uid, start + delta);

        infos = proc.getPatchNodes();
        fitToContent();

        if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        {
            const auto inView = e.getEventRelativeTo (vp);
            vp->autoScroll (inView.x, inView.y, 24, 14);
        }

        // Dragging a lone unconnected node over a cord previews the splice.
        insertHint = -1;

        if (dragStartedUnconnected)
            if (const auto* info = infoFor (dragUid))
                insertHint = hitCord (boundsOf (*info).getCentre(), 14.0f);

        repaint();
    }
}

void PatchCanvas::mouseUp (const juce::MouseEvent& e)
{
    const auto p = e.position;

    if (dragMode == DragMode::cord)
    {
        NodeUid targetUid = 0;
        int targetPort = 0;
        const auto port = hitPort (p);

        if (port.valid && ! port.output && port.midi == cordFrom.midi)
        {
            targetUid = port.uid;
            targetPort = port.port;
        }
        else if (auto node = hitNode (p))
        {
            if (const auto* info = infoFor (node); info != nullptr && hasPort (*info, cordFrom.midi, false))
            {
                targetUid = node;
                targetPort = cordFrom.midi ? 0 : freePort (node);
            }
        }

        const auto from = cordFrom;
        dragMode = DragMode::none;
        cordFrom = {};

        if (targetUid != 0 && targetUid != from.uid)
        {
            const Cord cord { from.uid, targetUid, from.midi, targetPort, from.midi ? 0 : from.port };

            if (proc.cordWouldLoop (cord))
            {
                // A loop feeds the sound back into itself; ask before making one.
                juce::Component::SafePointer<PatchCanvas> safe (this);
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle ("Create a feedback loop?")
                                                  .withMessage ("This cord leads back into its own source, so the sound will feed back on itself. "
                                                                "Each trip around the loop is delayed by one audio block, and the level is limited, "
                                                                "but a loop with more than unity gain still gets loud very quickly. "
                                                                "Turn your volume down before you try it.")
                                                  .withButton ("Create loop")
                                                  .withButton ("Cancel")
                                                  .withAssociatedComponent (this),
                                              [safe, cord] (int result)
                {
                    if (result == 1 && safe != nullptr)
                    {
                        safe->proc.addCord (cord, true);
                        safe->refresh();
                    }
                });
            }
            else
            {
                proc.addCord (cord);
            }
        }

        refresh();
        return;
    }

    if (dragMode == DragMode::marquee)
    {
        dragMode = DragMode::none;
        repaint();
        return;
    }

    if (dragMode == DragMode::node)
    {
        const auto uid = dragUid;
        const bool splice = dragMoved && dragStartedUnconnected && insertHint >= 0 && insertHint < (int) cords.size();
        const Cord target = splice ? cords[(size_t) insertHint] : Cord();
        const bool collapse = ! dragMoved && ! dragAdditive && dragWasSelected && selected.size() > 1;

        dragMode = DragMode::none;
        dragUid = 0;
        insertHint = -1;
        dragStart.clear();

        if (collapse)
            select (uid, -1);   // a plain click inside a group selects just that node

        if (splice)
            proc.insertNodeOnCord (uid, target);

        refresh();
    }
}

// The wheel scrolls up and down; with Shift it scrolls sideways.
void PatchCanvas::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (auto* vp = findParentComponentOfClass<juce::Viewport>())
    {
        auto details = wheel;

        if (e.mods.isShiftDown() && details.deltaX == 0.0f)
        {
            details.deltaX = details.deltaY;
            details.deltaY = 0.0f;
        }

        vp->mouseWheelMove (e.getEventRelativeTo (vp), details);
    }
}

void PatchCanvas::mouseMove (const juce::MouseEvent& e)
{
    const auto over = hitNode (e.position);

    if (over != hoverUid)
    {
        hoverUid = over;
        repaint();
    }
}

void PatchCanvas::mouseExit (const juce::MouseEvent&)
{
    if (hoverUid != 0)
    {
        hoverUid = 0;
        repaint();
    }
}

void PatchCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (auto node = hitNode (e.position); node != 0 && node != kInputUid && node != kOutputUid && onOpenNode)
        onOpenNode (node);
}

bool PatchCanvas::keyPressed (const juce::KeyPress& key)
{
    const auto& kb = keys::Bindings::get();

    if (kb.matches ("delete", key) || kb.matches ("deleteAlt", key))
    {
        if (selectedCord >= 0 && selectedCord < (int) cords.size())
        {
            const auto cord = cords[(size_t) selectedCord];
            selectedCord = -1;
            proc.removeCord (cord);
            return true;
        }

        if (! selected.empty())
        {
            deleteSelection();
            return true;
        }
    }

    if (kb.matches ("tidy", key))           { tidyNodes();               return true; }
    if (kb.matches ("duplicate", key))      { duplicateSelection (true);  return true; }
    if (kb.matches ("duplicatePlain", key)) { duplicateSelection (false); return true; }
    if (kb.matches ("group", key))          { groupSelection();          return true; }
    if (kb.matches ("selectAll", key))      { selectAll();               return true; }

    if (key == juce::KeyPress::escapeKey)
    {
        clearSelection();
        return true;
    }

    return false;
}

//==============================================================================
void PatchCanvas::groupSelection()
{
    std::vector<NodeUid> chosen;

    for (auto n : selected)
        if (n != kInputUid && n != kOutputUid)
            chosen.push_back (n);

    if (chosen.empty() || proc.getMode() != RackMode::patcher)
        return;

    auto* w = new juce::AlertWindow ("Group into a module", "Name the module", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", "Module", "Name");
    w->addButton ("Group", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PatchCanvas> safeThis (this);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, w, chosen] (int r)
    {
        const auto name = w->getTextEditorContents ("name").trim();
        delete w;

        if (r != 1 || safeThis == nullptr)
            return;

        const auto group = safeThis->proc.groupNodes (chosen, name.isEmpty() ? "Module" : name);
        safeThis->clearSelection();

        if (group != 0)
            safeThis->select (group, -1);
    }));
}

void PatchCanvas::ungroupSelection()
{
    for (auto n : std::vector<NodeUid> (selected.begin(), selected.end()))
        if (const auto* info = infoFor (n); info != nullptr && info->isContainer)
        {
            clearSelection();
            proc.ungroupNode (n);
            return;
        }
}

void PatchCanvas::editModulePorts()
{
    NodeUid container = 0;
    int ins = 1, outs = 1;

    for (auto n : selected)
        if (const auto* info = infoFor (n); info != nullptr && info->isContainer)
        {
            container = n;
            ins = info->inputPorts;
            outs = info->outputPorts;
        }

    if (container == 0)
        return;

    auto* w = new juce::AlertWindow ("Module ports", "How many stereo inputs and outputs does the module have?", juce::MessageBoxIconType::NoIcon);
    w->addComboBox ("ins", { "1 input", "2 inputs", "3 inputs", "4 inputs" }, "Inputs");
    w->addComboBox ("outs", { "1 output", "2 outputs", "3 outputs", "4 outputs" }, "Outputs");
    w->getComboBoxComponent ("ins")->setSelectedItemIndex (juce::jlimit (0, 3, ins - 1));
    w->getComboBoxComponent ("outs")->setSelectedItemIndex (juce::jlimit (0, 3, outs - 1));
    w->addButton ("Apply", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PatchCanvas> safeThis (this);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, w, container] (int r)
    {
        const int newIns = w->getComboBoxComponent ("ins")->getSelectedItemIndex() + 1;
        const int newOuts = w->getComboBoxComponent ("outs")->getSelectedItemIndex() + 1;
        delete w;

        if (r == 1 && safeThis != nullptr)
        {
            safeThis->clearSelection();
            safeThis->proc.setModulePorts (container, newIns, newOuts);
        }
    }));
}

void PatchCanvas::saveSelectionAsModule()
{
    NodeUid container = 0;

    for (auto n : selected)
        if (const auto* info = infoFor (n); info != nullptr && info->isContainer)
            container = n;

    if (container == 0)
        return;

    auto* w = new juce::AlertWindow ("Save as module", "The module goes in your modules folder and can be added from the New node menu.", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", proc.getNodeName (container), "Name");
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PatchCanvas> safeThis (this);

    w->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, w, container] (int r)
    {
        const auto name = w->getTextEditorContents ("name").trim();
        delete w;

        if (r == 1 && safeThis != nullptr)
            safeThis->proc.saveNodeAsModule (container, name);
    }));
}

void PatchCanvas::duplicateSelection (bool keepMappings)
{
    std::vector<NodeUid> originals;

    for (auto n : selected)
        if (n != kInputUid && n != kOutputUid)
            originals.push_back (n);

    if (originals.empty())
        return;

    juce::Component::SafePointer<PatchCanvas> safeThis (this);

    proc.duplicateNodes (originals, {}, [safeThis] (std::vector<NodeUid> copies)
    {
        if (safeThis == nullptr)
            return;

        auto& self = *safeThis;
        self.infos = self.proc.getPatchNodes();
        std::set<NodeUid> made;

        for (auto c : copies)
            if (c != 0)
                made.insert (c);

        if (! made.empty())
        {
            self.selected = made;
            self.primary = *made.rbegin();
            self.selectedCord = -1;
        }

        self.selectionChanged();
        self.refresh();
    }, keepMappings);
}

void PatchCanvas::showNodeMenu (NodeUid)
{
    std::vector<NodeUid> targets;

    for (auto n : selected)
        if (n != kInputUid && n != kOutputUid)
            targets.push_back (n);

    juce::PopupMenu menu;

    if (targets.empty())
    {
        menu.addItem (4, "Input and Output stay in the patch", false);
    }
    else
    {
        bool allBypassed = true;

        for (auto n : targets)
            if (const auto* info = infoFor (n))
                allBypassed = allBypassed && info->bypassed;

        const auto count = juce::String (targets.size());
        menu.addItem (1, targets.size() == 1 ? "Open plugin window" : "Open " + count + " plugin windows");
        menu.addItem (2, "Bypass", true, allBypassed);
        menu.addSeparator();
        menu.addItem (5, "Duplicate  (Ctrl+D)");
        menu.addItem (6, "Group into a module  (Ctrl+G)", proc.getMode() == RackMode::patcher);

        bool oneContainer = false;

        if (targets.size() == 1)
            if (const auto* info = infoFor (targets[0]))
                oneContainer = info->isContainer;

        menu.addItem (7, "Save as module...", oneContainer);
        menu.addItem (8, "Ungroup module", oneContainer && proc.getMode() == RackMode::patcher);
        menu.addItem (9, "Module ports...", oneContainer);
        menu.addItem (3, targets.size() == 1 ? "Remove" : "Remove " + count + " nodes");

        juce::Component::SafePointer<PatchCanvas> safeThis (this);

        menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis, targets, allBypassed] (int result)
        {
            if (safeThis == nullptr)
                return;

            if (result == 1 && safeThis->onOpenNode)
                for (auto n : targets)
                    safeThis->onOpenNode (n);
            else if (result == 2)
                for (auto n : targets)
                    safeThis->proc.setNodeBypassed (n, ! allBypassed);
            else if (result == 3)
                safeThis->deleteSelection();
            else if (result == 5)
                safeThis->duplicateSelection (true);
            else if (result == 6)
                safeThis->groupSelection();
            else if (result == 7)
                safeThis->saveSelectionAsModule();
            else if (result == 8)
                safeThis->ungroupSelection();
            else if (result == 9)
                safeThis->editModulePorts();
        });

        return;
    }

    menu.showMenuAsync (juce::PopupMenu::Options(), nullptr);
}

void PatchCanvas::showCordMenu (int cordIndex)
{
    if (cordIndex < 0 || cordIndex >= (int) cords.size())
        return;

    const auto cord = cords[(size_t) cordIndex];

    juce::PopupMenu menu;
    menu.addItem (1, "Delete cord");

    juce::Component::SafePointer<PatchCanvas> safeThis (this);

    menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis, cord] (int result)
    {
        if (safeThis != nullptr && result == 1)
            safeThis->proc.removeCord (cord);
    });
}
