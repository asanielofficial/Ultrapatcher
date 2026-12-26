#pragma once

#include "Skin.h"
#include "Theme.h"

// Shows a skin at a chosen position; dragging across it scrubs through the frames.
class SkinPreview : public juce::Component
{
public:
    void setSkin (const SkinSpec& spec)
    {
        key = skins::keyFor (spec);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (theme::pal().text.withAlpha (0.08f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);

        if (const auto skin = skins::find (key))
        {
            skins::draw (g, getLocalBounds().reduced (4).toFloat(), *skin, position);
            g.setColour (theme::pal().text.withAlpha (0.7f));
            g.setFont (11.0f);
            g.drawText (skin->mode == 2 ? juce::String ("turns by value")
                                        : "frame " + juce::String (juce::roundToInt (position * (float) (skin->frames - 1)) + 1) + " of " + juce::String (skin->frames),
                        getLocalBounds().reduced (6, 2), juce::Justification::bottomRight);
        }
        else
        {
            g.setColour (theme::muted());
            g.setFont (12.0f);
            g.drawText ("No picture", getLocalBounds(), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { scrub (e); }
    void mouseDrag (const juce::MouseEvent& e) override { scrub (e); }

private:
    void scrub (const juce::MouseEvent& e)
    {
        position = juce::jlimit (0.0f, 1.0f, (float) e.x / (float) juce::jmax (1, getWidth()));
        repaint();
    }

    juce::String key;
    float position = 0.5f;
};

// Picking and tuning an image skin: a filmstrip (frames in one picture) or a rotating picture.
class SkinEditor : public juce::Component
{
public:
    using Getter = std::function<SkinSpec()>;
    using Setter = std::function<void (const SkinSpec&)>;

    SkinEditor (juce::File dataFolderToUse, Getter getter, Setter setter)
        : dataFolder (std::move (dataFolderToUse)), get (std::move (getter)), set (std::move (setter))
    {
        modeBox.addItemList ({ "No picture", "Filmstrip (frames in one picture)", "Rotating picture" }, 1);
        directionBox.addItemList ({ "Automatic", "Frames stacked vertically", "Frames side by side" }, 1);
        framesSlider.setRange (0, 512, 1);
        framesSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, 20);
        framesSlider.setTextValueSuffix (" frames");
        framesSlider.setTooltip ("0 counts the frames from the picture's shape (square frames)");
        sweepSlider.setRange (30, 360, 1);
        sweepSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 90, 20);
        sweepSlider.setTextValueSuffix (" deg");
        sweepSlider.setTooltip ("A rotating picture turns this far from the lowest to the highest value");

        for (auto* s : { &framesSlider, &sweepSlider })
            s->setSliderStyle (juce::Slider::LinearHorizontal);

        chooseButton.setButtonText ("Choose picture...");
        libraryButton.setButtonText ("Library...");
        clearButton.setButtonText ("Remove");
        info.setFont (juce::FontOptions (12.0f));
        info.setColour (juce::Label::textColourId, theme::muted());

        struct R { juce::Label* label; const char* text; };

        for (auto r : { R { &modeLabel, "Image skin" }, R { &framesLabel, "Frames" }, R { &directionLabel, "Direction" }, R { &sweepLabel, "Turn range" } })
        {
            r.label->setText (r.text, juce::dontSendNotification);
            r.label->setFont (juce::FontOptions (12.5f));
            addAndMakeVisible (*r.label);
        }

        for (auto* c : std::initializer_list<juce::Component*> { &modeBox, &directionBox, &framesSlider, &sweepSlider, &chooseButton, &libraryButton, &clearButton, &info, &preview })
            addAndMakeVisible (*c);

        modeBox.onChange = [this] { edit ([this] (SkinSpec& s) { s.mode = modeBox.getSelectedId() - 1; }); };
        directionBox.onChange = [this] { edit ([this] (SkinSpec& s) { s.direction = directionBox.getSelectedId() - 1; }); };
        framesSlider.onValueChange = [this] { const int v = (int) framesSlider.getValue(); edit ([v] (SkinSpec& s) { s.frames = v; }); };
        sweepSlider.onValueChange = [this] { const int v = (int) sweepSlider.getValue(); edit ([v] (SkinSpec& s) { s.sweep = v; }); };
        clearButton.onClick = [this] { edit ([] (SkinSpec& s) { s = SkinSpec(); }); };
        chooseButton.onClick = [this] { choose(); };
        libraryButton.onClick = [this] { showLibrary(); };

        setSize (380, 258);
        load (get());
    }

    // Shows what the control currently has (call when the selection changes).
    void load (const SkinSpec& spec)
    {
        if (shown && *shown == spec)
            return;

        shown = spec;
        const juce::ScopedValueSetter<bool> guard (loading, true);
        modeBox.setSelectedId (spec.mode + 1, juce::dontSendNotification);
        directionBox.setSelectedId (spec.direction + 1, juce::dontSendNotification);
        framesSlider.setValue (spec.frames, juce::dontSendNotification);
        sweepSlider.setValue (spec.sweep, juce::dontSendNotification);
        preview.setSkin (spec);

        const bool picture = spec.image.isNotEmpty();
        const bool film = spec.mode == 1;
        framesSlider.setEnabled (film);
        directionBox.setEnabled (film);
        sweepSlider.setEnabled (spec.mode == 2);
        clearButton.setEnabled (picture || spec.mode != 0);

        if (const auto skin = skins::find (skins::keyFor (spec)))
            info.setText (spec.mode == 2 ? "Picture " + juce::String (skin->img.getWidth()) + " x " + juce::String (skin->img.getHeight())
                                         : juce::String (skin->frames) + " frames, " + (skin->vertical ? "stacked vertically" : "side by side")
                                               + ", " + juce::String (skin->frameRect (0).getWidth()) + " x " + juce::String (skin->frameRect (0).getHeight()) + " each",
                          juce::dontSendNotification);
        else
            info.setText (picture ? "That picture could not be read." : "Choose a picture to dress this control in.", juce::dontSendNotification);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (4, 2);
        auto row = [&area] (juce::Label& label, juce::Component& control)
        {
            auto r = area.removeFromTop (24);
            label.setBounds (r.removeFromLeft (100));
            control.setBounds (r);
            area.removeFromTop (4);
        };

        row (modeLabel, modeBox);
        auto buttons = area.removeFromTop (26);
        const int third = buttons.getWidth() / 3;
        chooseButton.setBounds (buttons.removeFromLeft (third).reduced (2, 0));
        libraryButton.setBounds (buttons.removeFromLeft (third).reduced (2, 0));
        clearButton.setBounds (buttons.reduced (2, 0));
        area.removeFromTop (4);
        row (framesLabel, framesSlider);
        row (directionLabel, directionBox);
        row (sweepLabel, sweepSlider);
        info.setBounds (area.removeFromTop (20));
        area.removeFromTop (4);
        preview.setBounds (area.removeFromTop (juce::jmax (40, area.getHeight())));
    }

private:
    template <typename Fn>
    void edit (Fn&& fn)
    {
        if (loading)
            return;

        auto spec = get();
        fn (spec);

        if (spec.image.isEmpty())
            spec.mode = 0;

        set (spec);
        load (spec);
    }

    // A picked picture becomes a filmstrip when it is long, otherwise a rotating picture.
    void adopt (const juce::String& data)
    {
        const auto picture = skins::decode (data);

        if (picture.isNull())
            return;

        const bool strip = juce::jmax (picture.getWidth(), picture.getHeight()) >= 2 * juce::jmin (picture.getWidth(), picture.getHeight());
        edit ([&] (SkinSpec& s) { s.image = data; s.mode = strip ? 1 : 2; s.frames = 0; s.direction = 0; });
    }

    void choose()
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a knob picture or filmstrip", juce::File(), "*.png;*.jpg;*.jpeg;*.gif");
        juce::Component::SafePointer<SkinEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr || ! fc.getResult().existsAsFile())
                                      return;

                                  const auto data = skins::encode (fc.getResult());

                                  if (data.isNotEmpty())
                                      safe->adopt (data);
                              });
    }

    void showLibrary()
    {
        juce::PopupMenu menu, samples, mine;
        juce::Component::SafePointer<SkinEditor> safe (this);
        const auto names = skins::sampleNames();

        for (int i = 0; i < names.size(); ++i)
            samples.addItem (names[i], [safe, i]
            {
                if (safe == nullptr)
                    return;

                const auto spec = skins::sample (i);
                safe->edit ([&spec] (SkinSpec& s) { s = spec; });
            });

        const auto folder = skins::libraryFolder (dataFolder);
        const auto files = folder.findChildFiles (juce::File::findFiles, false, "*.png;*.jpg;*.jpeg;*.gif");

        for (const auto& f : files)
            mine.addItem (f.getFileNameWithoutExtension(), [safe, f]
            {
                if (safe == nullptr)
                    return;

                const auto data = skins::encode (f);

                if (data.isNotEmpty())
                    safe->adopt (data);
            });

        if (files.isEmpty())
            mine.addItem ("(none yet: put PNGs in the skins folder)", false, false, nullptr);

        menu.addSubMenu ("Samples", samples);
        menu.addSubMenu ("My skins", mine);
        menu.addSeparator();
        menu.addItem ("Save this picture to My skins...", shown.has_value() && shown->image.isNotEmpty(), false, [safe] { if (safe != nullptr) safe->saveToLibrary(); });
        menu.addItem ("Open the skins folder", [folder] { folder.createDirectory(); folder.revealToUser(); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&libraryButton));
    }

    void saveToLibrary()
    {
        auto* w = new juce::AlertWindow ("Save skin", "Name this skin", juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", {}, "Name");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<SkinEditor> safe (this);

        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int r)
        {
            const auto name = juce::File::createLegalFileName (w->getTextEditorContents ("name").trim());
            delete w;

            if (r != 1 || safe == nullptr || name.isEmpty() || ! safe->shown.has_value())
                return;

            const auto folder = skins::libraryFolder (safe->dataFolder);
            folder.createDirectory();
            juce::MemoryOutputStream bytes;

            if (juce::Base64::convertFromBase64 (bytes, safe->shown->image))
                folder.getChildFile (name + ".png").replaceWithData (bytes.getData(), bytes.getDataSize());
        }));
    }

    juce::File dataFolder;
    Getter get;
    Setter set;
    std::optional<SkinSpec> shown;
    bool loading = false;
    juce::Label modeLabel, framesLabel, directionLabel, sweepLabel, info;
    juce::ComboBox modeBox, directionBox;
    juce::Slider framesSlider, sweepSlider;
    juce::TextButton chooseButton, libraryButton, clearButton;
    SkinPreview preview;
    std::unique_ptr<juce::FileChooser> chooser;
};
