#include "RackView.h"
#include "Keybinds.h"
#include "BuiltInViews.h"

//==============================================================================
// Every chain's strip side by side, then the master they all sum into.
class RackView::Mixer : public juce::Component
{
public:
    explicit Mixer (UltrapatcherProcessor& p) : proc (p) {}

    void refresh (const std::vector<ChainInfo>& chains)
    {
        std::vector<int> wanted;

        for (const auto& c : chains)
            wanted.push_back (c.id);

        auto* master = proc.getRackMaster();

        if (wanted != ids || (master != nullptr) != (masterStrip != nullptr))
        {
            release();
            ids = wanted;

            for (const auto& c : chains)
                if (auto* strip = proc.getChainStrip (c.id))
                    addAndMakeVisible (strips.add (new StripView (c.name, *strip->volume, *strip->pan, *strip->mute, strip->solo)));

            if (master != nullptr)
            {
                masterStrip = std::make_unique<StripView> ("Master", *master->volume, *master->pan, *master->mute, nullptr);
                addAndMakeVisible (*masterStrip);
            }
        }

        for (int i = 0; i < strips.size() && i < (int) chains.size(); ++i)
            strips[i]->setTitle (chains[(size_t) i].name);
    }

    // the strips are attached to parameters of nodes that may be about to go
    void release()
    {
        strips.clear();
        masterStrip.reset();
        ids.clear();
    }

    int idealWidth() const { return (strips.size() + 1) * StripView::kWidth + 28; }

    void paint (juce::Graphics& g) override { g.fillAll (theme::pal().window); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (8);

        for (auto* s : strips)
            s->setBounds (area.removeFromLeft (StripView::kWidth));

        area.removeFromLeft (12);

        if (masterStrip != nullptr)
            masterStrip->setBounds (area.removeFromLeft (StripView::kWidth));
    }

private:
    UltrapatcherProcessor& proc;
    std::vector<int> ids;
    juce::OwnedArray<StripView> strips;
    std::unique_ptr<StripView> masterStrip;
};

//==============================================================================
// The mixer header of one chain. Its controls bind straight to the chain
// strip's parameters, so they stay in step with Surface knob mappings.
class RackView::ChainRow : public juce::Component
{
public:
    ChainRow (UltrapatcherProcessor& p, int chainId) : proc (p), id (chainId)
    {
        setInterceptsMouseClicks (false, true);   // clicks on the cards go to the RackView

        for (auto* c : std::initializer_list<juce::Component*> { &nameLabel, &muteButton, &soloButton, &removeButton,
                                                                  &volSlider, &panSlider })
            addAndMakeVisible (c);

        nameLabel.setEditable (false, true);
        nameLabel.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        nameLabel.onTextChange = [this] { proc.renameChain (id, nameLabel.getText()); };

        muteButton.setClickingTogglesState (true);
        soloButton.setClickingTogglesState (true);
        muteButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe5a000));
        soloButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4c8dff));
        muteButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);
        soloButton.setColour (juce::TextButton::textColourOnId, juce::Colours::black);

        for (auto* s : { &volSlider, &panSlider })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20);
        }

        removeButton.onClick = [this]
        {
            // Removing the chain destroys this row, so do it after the click returns.
            juce::WeakReference<UltrapatcherProcessor> weak (&proc);
            const int idToRemove = id;

            juce::MessageManager::callAsync ([weak, idToRemove]
            {
                if (weak != nullptr)
                    weak->removeChain (idToRemove);
            });
        };

        if (auto* strip = proc.getChainStrip (id))
        {
            volAttachment  = std::make_unique<juce::SliderParameterAttachment> (*strip->volume, volSlider, nullptr);
            panAttachment  = std::make_unique<juce::SliderParameterAttachment> (*strip->pan, panSlider, nullptr);
            muteAttachment = std::make_unique<juce::ButtonParameterAttachment> (*strip->mute, muteButton, nullptr);
            soloAttachment = std::make_unique<juce::ButtonParameterAttachment> (*strip->solo, soloButton, nullptr);
        }
    }

    void setName (const juce::String& name)
    {
        if (! nameLabel.isBeingEdited() && nameLabel.getText() != name)
            nameLabel.setText (name, juce::dontSendNotification);
    }

    void resized() override
    {
        auto area = getLocalBounds().withWidth (kHeaderW).reduced (10, 10);

        auto top = area.removeFromTop (26);
        removeButton.setBounds (top.removeFromRight (26));
        top.removeFromRight (6);
        soloButton.setBounds (top.removeFromRight (28));
        top.removeFromRight (4);
        muteButton.setBounds (top.removeFromRight (28));
        top.removeFromRight (8);
        nameLabel.setBounds (top);

        area.removeFromTop (14);
        auto bottom = area.removeFromTop (26);
        volSlider.setBounds (bottom.removeFromLeft (150));
        bottom.removeFromLeft (8);
        panSlider.setBounds (bottom);
    }

private:
    UltrapatcherProcessor& proc;
    int id;

    juce::Label nameLabel;
    juce::TextButton muteButton { "M" }, soloButton { "S" }, removeButton { juce::String (juce::CharPointer_UTF8 ("\xc3\x97")) };
    juce::Slider volSlider, panSlider;
    std::unique_ptr<juce::SliderParameterAttachment> volAttachment, panAttachment;
    std::unique_ptr<juce::ButtonParameterAttachment> muteAttachment, soloAttachment;
};

//==============================================================================
RackView::RackView (UltrapatcherProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    addAndMakeVisible (addChainButton);
    addChainButton.onClick = [this] { proc.addChain(); };

    mixer = std::make_unique<Mixer> (proc);
    mixerView.setViewedComponent (mixer.get(), false);
    addChildComponent (mixerView);
    addAndMakeVisible (mixerButton);
    mixerButton.setClickingTogglesState (true);
    mixerButton.onClick = [this] { showMixer (mixerButton.getToggleState()); };
    refresh();
}

RackView::~RackView() = default;

void RackView::showMixer (bool show)
{
    mixerButton.setToggleState (show, juce::dontSendNotification);
    mixerView.setVisible (show);

    for (auto* r : rows)
        r->setVisible (! show);

    if (show && selectedDevice != 0)
        select (0, 0);

    refresh();
}

int RackView::cardH() const { return proc.isCardParamsShown() ? kCardH + kParamsH : kCardH; }
int RackView::rowH() const { return cardH() + 26; }

// One parameter list per device card, only while the setting is on and the card is on screen.
void RackView::syncCardParams()
{
    std::set<NodeUid> wanted;

    if (proc.isCardParamsShown() && ! isMixerShown())
        for (int c = 0; c < (int) chains.size(); ++c)
        {
            const auto row = rowRect (c);

            if (row.getBottom() < kTopBar || row.getY() > getHeight())
                continue;

            for (int d = 0; d < (int) chains[(size_t) c].devices.size(); ++d)
            {
                const auto uid = chains[(size_t) c].devices[(size_t) d];
                const auto card = cardRect (c, d);
                auto& slot = cardParams[uid];

                if (slot == nullptr)
                {
                    slot = std::make_unique<CardParams> (proc, uid);
                    addAndMakeVisible (*slot);
                }

                slot->setBounds (card.getX() + 5, card.getY() + kCardH - 4, card.getWidth() - 10, kParamsH - 2);
                wanted.insert (uid);
            }
        }

    for (auto it = cardParams.begin(); it != cardParams.end();)
        it = wanted.count (it->first) > 0 ? std::next (it) : cardParams.erase (it);
}

void RackView::releaseRows()
{
    mixer->release();
    cardParams.clear();
    rows.clear();
    rowIds.clear();
    dragUid = 0;
    dragging = false;
}

const PatchNodeInfo* RackView::infoFor (NodeUid uid) const
{
    for (const auto& i : infos)
        if (i.uid == uid)
            return &i;

    return nullptr;
}

void RackView::refresh()
{
    chains = proc.getChains();
    infos = proc.getPatchNodes();

    std::vector<int> ids;

    for (const auto& c : chains)
        ids.push_back (c.id);

    if (ids != rowIds)
    {
        rows.clear();

        for (const auto& c : chains)
            addChildComponent (rows.add (new ChainRow (proc, c.id)));

        rowIds = ids;
    }

    for (int i = 0; i < rows.size(); ++i)
    {
        rows[i]->setName (chains[(size_t) i].name);
        rows[i]->setVisible (! isMixerShown());
    }

    // nothing to attach to until the rack is showing: the view is also built in Patcher mode
    if (isMixerShown() && proc.getMode() == RackMode::rack)
        mixer->refresh (chains);

    if (selectedDevice != 0 && infoFor (selectedDevice) == nullptr)
        selectedDevice = 0;

    clampScroll();
    resized();
    repaint();
}

//==============================================================================
juce::Rectangle<int> RackView::rowRect (int chainIndex) const
{
    return { 0, kTopBar + chainIndex * rowH() - scrollY, getWidth(), rowH() - 4 };
}

// Cards shrink (down to a floor) so a longer chain still fits its row and
// keeps its "+" slot in view.
int RackView::cardWidth (int chainIndex) const
{
    const int count = (int) chains[(size_t) chainIndex].devices.size();

    if (count == 0)
        return kCardW;

    const int available = getWidth() - kHeaderW - 14 - kPlusW - kCardGap - 16;
    return juce::jlimit (88, kCardW, (available - (count - 1) * kCardGap) / count);
}

juce::Rectangle<int> RackView::cardRect (int chainIndex, int deviceIndex) const
{
    const auto r = rowRect (chainIndex);
    const int w = cardWidth (chainIndex);
    return { kHeaderW + 14 + deviceIndex * (w + kCardGap), r.getY() + 10, w, cardH() };
}

juce::Rectangle<int> RackView::plusRect (int chainIndex) const
{
    const int count = (int) chains[(size_t) chainIndex].devices.size();
    const auto c = cardRect (chainIndex, count);
    return { c.getX(), c.getY(), kPlusW, kCardH };
}

int RackView::rowAt (int y) const
{
    if (chains.empty())
        return -1;

    return juce::jlimit (0, (int) chains.size() - 1, (y - kTopBar + scrollY) / rowH());
}

RackView::CardHit RackView::hitCard (juce::Point<int> p) const
{
    for (int c = 0; c < (int) chains.size(); ++c)
        for (int d = 0; d < (int) chains[(size_t) c].devices.size(); ++d)
        {
            const auto r = cardRect (c, d);

            if (r.contains (p))
            {
                const juce::Rectangle<int> dot (r.getX() + 6, r.getY() + 6, 18, 18);
                return { c, d, dot.contains (p) };
            }
        }

    return {};
}

int RackView::hitPlus (juce::Point<int> p) const
{
    for (int c = 0; c < (int) chains.size(); ++c)
        if (plusRect (c).contains (p))
            return c;

    return -1;
}

void RackView::clampScroll()
{
    const int content = kTopBar + (int) chains.size() * rowH() + 8;
    scrollY = juce::jlimit (0, juce::jmax (0, content - getHeight()), scrollY);
}

void RackView::resized()
{
    addChainButton.setBounds (10, 8, 110, 28);
    mixerButton.setBounds (126, 8, 80, 28);

    mixerView.setBounds (getLocalBounds().withTrimmedTop (kTopBar).reduced (4, 2));
    mixer->setSize (juce::jmax (mixer->idealWidth(), mixerView.getMaximumVisibleWidth()),
                    juce::jmax (260, mixerView.getHeight() - (mixer->idealWidth() > mixerView.getWidth() ? mixerView.getScrollBarThickness() : 0)));
    mixer->resized();   // strips may be new even when the size is not
    clampScroll();
    syncCardParams();

    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, rowRect (i).getY(), getWidth(), rowH() - 4);
}

//==============================================================================
void RackView::paint (juce::Graphics& g)
{
    const auto& p = theme::pal();
    g.fillAll (p.window);

    if (isMixerShown())
    {
        paintTopBar (g);
        return;
    }

    if (chains.empty())
    {
        g.setColour (p.text.interpolatedWith (p.window, 0.35f));
        g.setFont (juce::Font (juce::FontOptions (15.0f)));
        g.drawFittedText ("The rack is empty.\nPress Add chain, then add plugins to it.",
                          getLocalBounds().withTrimmedTop (kTopBar).reduced (40), juce::Justification::centred, 3);
        paintTopBar (g);
        return;
    }

    for (int c = 0; c < (int) chains.size(); ++c)
    {
        const auto row = rowRect (c);

        if (row.getBottom() < kTopBar || row.getY() > getHeight())
            continue;

        const bool active = chains[(size_t) c].id == proc.getActiveChain();

        theme::panel (g, row.reduced (4, 0));
        classic::bevel (g, row.reduced (4, 0).withWidth (kHeaderW), false);

        if (active)
        {
            g.setColour (theme::readableOn (p.selection, p.face));
            g.fillRect (juce::Rectangle<int> (7, row.getY() + 8, 4, row.getHeight() - 16));
        }

        const auto& devices = chains[(size_t) c].devices;

        for (int d = 0; d < (int) devices.size(); ++d)
        {
            const auto* info = infoFor (devices[(size_t) d]);

            if (info == nullptr)
                continue;

            const auto r = cardRect (c, d).toFloat();
            const bool selectedCard = devices[(size_t) d] == selectedDevice;
            const bool beingDragged = dragging && devices[(size_t) d] == dragUid;
            const float alpha = (info->bypassed ? 0.5f : 1.0f) * (beingDragged ? 0.35f : 1.0f);

            g.beginTransparencyLayer (alpha);
            classic::raised (g, cardRect (c, d), false, false);

            if (selectedCard)
            {
                g.setColour (theme::readableOn (p.selection, p.face));
                g.drawRect (cardRect (c, d).expanded (2), 2);
            }

            // power dot: lit when the device is active
            g.setColour (info->bypassed ? p.shadow : juce::Colour (0xff46c37b));
            g.fillEllipse (r.getX() + 9.0f, r.getY() + 9.0f, 12.0f, 12.0f);
            g.setColour (p.dark);
            g.drawEllipse (r.getX() + 9.0f, r.getY() + 9.0f, 12.0f, 12.0f, 1.0f);

            auto text = r.reduced (8.0f, 6.0f);
            text.removeFromLeft (20.0f);
            g.setColour (p.text);
            g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
            g.drawText (info->name, text.removeFromTop (18.0f), juce::Justification::centredLeft, true);

            auto sub = r.reduced (10.0f, 0.0f);
            sub.removeFromTop (30.0f);
            g.setColour (theme::muted());
            g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (info->bypassed ? "bypassed" : info->subtitle, sub.removeFromTop (16.0f),
                        juce::Justification::centredLeft, true);
            g.endTransparencyLayer();
        }

        // the "+" slot
        const auto plus = plusRect (c).toFloat();
        const float dashes[] = { 4.0f, 4.0f };
        juce::Path outline, dashed;
        outline.addRoundedRectangle (plus, 6.0f);
        juce::PathStrokeType (1.2f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (theme::muted());
        g.fillPath (dashed);
        g.setFont (juce::Font (juce::FontOptions (22.0f)));
        g.drawText ("+", plus, juce::Justification::centred);
    }

    paintTopBar (g);
}

// Painted last, so rows scrolled under it are covered.
void RackView::paintTopBar (juce::Graphics& g)
{
    const auto bar = juce::Rectangle<int> (0, 0, getWidth(), kTopBar - 2);
    theme::panel (g, bar);
    g.setColour (theme::muted());
    g.setFont (juce::Font (juce::FontOptions (13.0f)));
    g.drawText ("Chains run in parallel and sum at the output. Devices in a chain run in order.",
                juce::Rectangle<int> (218, 7, getWidth() - 228, 28), juce::Justification::centredLeft);
}

void RackView::paintOverChildren (juce::Graphics& g)
{
    classic::bevel (g, getLocalBounds(), true);

    if (! dragging || dragUid == 0)
        return;

    // drop marker
    if (dropChain >= 0 && dropChain < (int) chains.size())
    {
        const auto r = cardRect (dropChain, dropIndex);
        g.setColour (theme::readableOn (theme::pal().selection, theme::pal().face));
        g.fillRoundedRectangle ((float) r.getX() - 6.0f, (float) r.getY(), 3.0f, (float) r.getHeight(), 1.5f);
    }

    // card following the cursor
    if (const auto* info = infoFor (dragUid))
    {
        const auto r = juce::Rectangle<float> ((float) dragPos.x - kCardW * 0.5f, (float) dragPos.y - kCardH * 0.5f,
                                               (float) kCardW, (float) kCardH);
        classic::raised (g, r.toNearestInt(), false, true);
        g.setColour (theme::pal().text);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText (info->name, r.reduced (10.0f, 0.0f), juce::Justification::centredLeft, true);
    }
}

//==============================================================================
void RackView::select (NodeUid device, int chainId)
{
    selectedDevice = device;

    if (chainId != 0)
        proc.setActiveChain (chainId);

    repaint();

    if (onSelectionChanged)
        onSelectionChanged();
}

void RackView::mouseDown (const juce::MouseEvent& e)
{
    if (isShowing())
        grabKeyboardFocus();
    if (isMixerShown())
        return;

    const auto p = e.getPosition();
    const auto hit = hitCard (p);

    if (e.mods.isPopupMenu())
    {
        if (hit.chain >= 0)
        {
            const auto uid = chains[(size_t) hit.chain].devices[(size_t) hit.device];
            select (uid, chains[(size_t) hit.chain].id);
            showDeviceMenu (uid);
        }
        else if (onContextMenu)
        {
            onContextMenu();
        }

        return;
    }

    if (hit.chain >= 0)
    {
        const auto uid = chains[(size_t) hit.chain].devices[(size_t) hit.device];

        if (hit.power)
        {
            if (const auto* info = infoFor (uid))
                proc.setNodeBypassed (uid, ! info->bypassed);

            return;
        }

        select (uid, chains[(size_t) hit.chain].id);
        dragUid = uid;
        dragStartMouse = p;
        dragging = false;
        mouseHeld = true;
        dragCopy = e.mods.isCtrlDown() || e.mods.isAltDown();
        copyPending = false;
        return;
    }

    if (const int plus = hitPlus (p); plus >= 0)
    {
        select (0, chains[(size_t) plus].id);

        if (onAddToChain)
            onAddToChain (chains[(size_t) plus].id);

        return;
    }

    if (const int row = rowAt (p.y); row >= 0 && p.y >= kTopBar)
        select (0, chains[(size_t) row].id);
}

void RackView::updateDropTarget (juce::Point<int> p)
{
    dropChain = rowAt (p.y);
    dropIndex = 0;

    if (dropChain < 0)
        return;

    const auto& devices = chains[(size_t) dropChain].devices;
    int index = 0;

    // Where the card would land, counting the devices that stay put.
    for (int d = 0; d < (int) devices.size(); ++d)
    {
        if (devices[(size_t) d] == dragUid)
            continue;

        if (cardRect (dropChain, d).getCentreX() < p.x)
            ++index;
    }

    dropIndex = index;
}

void RackView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragUid == 0)
        return;

    const auto p = e.getPosition();

    if (! dragging && p.getDistanceFrom (dragStartMouse) < 6)
        return;

    if (dragCopy && ! copyPending && ! dragging)
    {
        // pull a copy out of the device: it appears after the original and follows the pointer
        copyPending = true;
        dragging = true;
        const auto original = dragUid;
        dragUid = 0;
        juce::Component::SafePointer<RackView> safeThis (this);

        proc.duplicateNodes ({ original }, {}, [safeThis, original] (std::vector<NodeUid> copies)
        {
            if (safeThis == nullptr)
                return;

            auto& self = *safeThis;
            self.copyPending = false;
            const auto copy = copies.empty() || copies.front() == 0 ? original : copies.front();
            int chainId = 0;

            for (const auto& c : self.proc.getChains())
                if (std::find (c.devices.begin(), c.devices.end(), copy) != c.devices.end())
                    chainId = c.id;

            self.select (copy, chainId);
            self.dragUid = self.mouseHeld ? copy : 0;
            self.dragging = self.mouseHeld;
            self.repaint();
        }, ! juce::ModifierKeys::currentModifiers.isShiftDown());

        return;
    }

    if (copyPending)
        return;

    dragging = true;
    dragPos = p;
    updateDropTarget (p);
    repaint();
}

void RackView::mouseUp (const juce::MouseEvent&)
{
    mouseHeld = false;
    const auto uid = dragUid;
    const bool wasDragging = dragging;
    const int chain = dropChain, index = dropIndex;

    dragUid = 0;
    dragging = false;
    dropChain = dropIndex = -1;

    if (wasDragging && uid != 0 && chain >= 0 && chain < (int) chains.size())
        proc.moveDevice (uid, chains[(size_t) chain].id, index);

    repaint();
}

void RackView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (isMixerShown())
        return;

    const auto hit = hitCard (e.getPosition());

    if (hit.chain >= 0 && ! hit.power && onOpenDevice)
        onOpenDevice (chains[(size_t) hit.chain].devices[(size_t) hit.device]);
}

void RackView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    scrollY -= (int) (wheel.deltaY * 120.0f);
    resized();
    repaint();
}

void RackView::duplicateSelected (bool keepMappings)
{
    if (selectedDevice == 0)
        return;

    juce::Component::SafePointer<RackView> safeThis (this);

    proc.duplicateNodes ({ selectedDevice }, {}, [safeThis] (std::vector<NodeUid> copies)
    {
        if (safeThis == nullptr || copies.empty() || copies.front() == 0)
            return;

        int chainId = 0;

        for (const auto& c : safeThis->proc.getChains())
            if (std::find (c.devices.begin(), c.devices.end(), copies.front()) != c.devices.end())
                chainId = c.id;

        safeThis->select (copies.front(), chainId);
    }, keepMappings);
}

bool RackView::keyPressed (const juce::KeyPress& key)
{
    const auto& kb = keys::Bindings::get();

    if (kb.matches ("duplicate", key))      { duplicateSelected (true);  return true; }
    if (kb.matches ("duplicatePlain", key)) { duplicateSelected (false); return true; }

    if ((kb.matches ("delete", key) || kb.matches ("deleteAlt", key)) && selectedDevice != 0)
    {
        const auto uid = selectedDevice;
        selectedDevice = 0;
        proc.removeNode (uid);

        if (onSelectionChanged)
            onSelectionChanged();

        return true;
    }

    return false;
}

void RackView::showDeviceMenu (NodeUid uid)
{
    const auto* info = infoFor (uid);

    if (info == nullptr)
        return;

    juce::PopupMenu menu;
    menu.addItem (1, "Open plugin window");
    menu.addItem (2, "Bypass", true, info->bypassed);
    menu.addSeparator();
    menu.addItem (4, "Duplicate  (Ctrl+D)");
    menu.addItem (3, "Remove");
    menu.addSeparator();

    // Devices of one chain can be folded into a single nested device.
    std::vector<NodeUid> chainDevices;
    int myIndex = -1;

    for (const auto& c : proc.getChains())
        for (int i = 0; i < (int) c.devices.size(); ++i)
            if (c.devices[(size_t) i] == uid)
            {
                chainDevices = c.devices;
                myIndex = i;
            }

    const bool hasNext = myIndex >= 0 && myIndex + 1 < (int) chainDevices.size();
    menu.addItem (5, "Group with the next device", hasNext);
    menu.addItem (6, "Group the whole chain into one device", chainDevices.size() > 1);
    menu.addItem (7, "Ungroup this device", proc.isContainerNode (uid));

    juce::Component::SafePointer<RackView> safeThis (this);
    const bool bypassed = info->bypassed;

    menu.showMenuAsync (juce::PopupMenu::Options(), [safeThis, uid, bypassed, chainDevices, myIndex] (int result)
    {
        if (safeThis == nullptr)
            return;

        if (result == 1 && safeThis->onOpenDevice)  safeThis->onOpenDevice (uid);
        else if (result == 2)                        safeThis->proc.setNodeBypassed (uid, ! bypassed);
        else if (result == 3)                        safeThis->proc.removeNode (uid);
        else if (result == 4)                        safeThis->duplicateSelected (true);
        else if (result == 5 && myIndex >= 0)        safeThis->proc.groupRackDevices ({ uid, chainDevices[(size_t) myIndex + 1] }, "Group");
        else if (result == 6)                        safeThis->proc.groupRackDevices (chainDevices, "Chain");
        else if (result == 7)                        safeThis->proc.ungroupNode (uid);
    });
}
