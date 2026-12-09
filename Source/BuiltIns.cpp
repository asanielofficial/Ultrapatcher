#include "BuiltIns.h"
#include "BuiltInViews.h"

namespace
{
    class MixerEditor : public juce::AudioProcessorEditor
    {
    public:
        explicit MixerEditor (MixerProcessor& m) : juce::AudioProcessorEditor (m)
        {
            for (int i = 0; i < m.getNumChannels(); ++i)
            {
                auto& c = m.channels[(size_t) i];
                addAndMakeVisible (strips.add (new StripView (m.getNumChannels() > 1 ? "In " + juce::String (i + 1) : "Channel",
                                                              *c.volume, *c.pan, *c.mute, c.solo)));
            }

            if (m.master != nullptr)
            {
                masterLabel.setText ("Master", juce::dontSendNotification);
                masterLabel.setJustificationType (juce::Justification::centred);
                masterLabel.setFont (classic::font (true));
                masterFader.setSliderStyle (juce::Slider::LinearVertical);
                masterFader.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 18);
                addAndMakeVisible (masterLabel);
                addAndMakeVisible (masterFader);
                masterAttachment = std::make_unique<juce::SliderParameterAttachment> (*m.master, masterFader);
            }

            const int masterWidth = m.master != nullptr ? StripView::kWidth + 8 : 0;
            setSize (juce::jmax (140, m.getNumChannels() * StripView::kWidth + masterWidth + 12), 330);
        }

        void paint (juce::Graphics& g) override { g.fillAll (theme::pal().face); }

        void resized() override
        {
            auto area = getLocalBounds().reduced (6);

            if (masterAttachment != nullptr)
            {
                auto side = area.removeFromRight (StripView::kWidth);
                area.removeFromRight (8);
                masterLabel.setBounds (side.removeFromTop (22));
                side.removeFromTop (54);
                side.removeFromBottom (30);
                masterFader.setBounds (side);
            }

            if (strips.size() == 1)
                strips[0]->setBounds (area.withSizeKeepingCentre (StripView::kWidth, area.getHeight()));
            else
                for (auto* s : strips)
                    s->setBounds (area.removeFromLeft (StripView::kWidth));
        }

    private:
        juce::OwnedArray<StripView> strips;
        juce::Label masterLabel;
        juce::Slider masterFader;
        std::unique_ptr<juce::SliderParameterAttachment> masterAttachment;
    };

    class KeyboardEditor : public juce::AudioProcessorEditor
    {
    public:
        explicit KeyboardEditor (KeyboardProcessor& k) : juce::AudioProcessorEditor (k), keys (k.bus, 3, 4), bar (k.bus)
        {
            addAndMakeVisible (keys);
            addAndMakeVisible (bar);
            setResizable (true, false);
            setResizeLimits (360, 90 + LatchBar::kHeight, 1400, 320);
            setSize (660, 130 + LatchBar::kHeight);
        }

        void resized() override
        {
            auto area = getLocalBounds();
            bar.setBounds (area.removeFromTop (LatchBar::kHeight));
            keys.setBounds (area);
        }

    private:
        PlayKeys keys;
        LatchBar bar;
    };
}

juce::AudioProcessorEditor* MixerProcessor::createEditor()    { return new MixerEditor (*this); }
juce::AudioProcessorEditor* KeyboardProcessor::createEditor() { return new KeyboardEditor (*this); }
