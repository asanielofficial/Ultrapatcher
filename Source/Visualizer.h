#pragma once

#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "Theme.h"
#include "AudioTap.h"

// A picture of the sound: spectrum, spectrogram, waveform or stereo field of the
// instance's input or output. The panel calls tick() to move it along.
class Visualizer : public juce::Component
{
public:
    enum Kind { spectrum, spectrogram, waveform, stereoField };

    // `p` may be null for a visualizer that only ever shows a module's signal (see setSource).
    explicit Visualizer (UltrapatcherProcessor* p) : proc (p)
    {
        if (proc != nullptr)
            ++proc->tapUsers;

        setOpaque (false);
    }

    explicit Visualizer (UltrapatcherProcessor& p) : Visualizer (&p) {}

    ~Visualizer() override
    {
        if (proc != nullptr)
            --proc->tapUsers;
    }

    void configure (const PanelWidget& w, juce::Colour c)
    {
        const bool fresh = kind != w.style || input != w.vizInput || moduleUid != w.vizModule;
        kind = w.style;
        input = w.vizInput;
        moduleUid = w.vizModule;
        speed = w.vizSpeed;
        smoothing = (float) w.vizSmoothing / 100.0f;
        range = (float) w.vizRange;
        colour = c;

        if (fresh)
        {
            levels.fill (0.0f);
            history = {};
        }

        repaint();
    }

    // Show a visualizer module's signal (and its side signal) instead of the plugin's own input or output.
    void setSource (TapSource* source)
    {
        if (source != module)
        {
            module = source;
            levels.fill (0.0f);
            levelsB.fill (0.0f);
            history = {};
        }
    }

    void configureColour (juce::Colour c) { colour = c; }

    // Used by a module's own window and card, which take their settings from the module.
    void useModuleSettings (bool on) { ownSettings = on; }

    void tick()
    {
        if (! isShowing())
            return;

        TapSource* src = module;

        if (src == nullptr && moduleUid != 0 && proc != nullptr)
            if (auto* p = proc->getNodeProcessor ((NodeUid) moduleUid))
                if (auto* provider = dynamic_cast<TapProvider*> (p))
                    src = provider->getTapSource();

        if (src != nullptr)
        {
            src->markViewed();

            if (ownSettings)
            {
                if (src->refresh)
                    src->refresh();

                const int newKind = src->style.load();

                if (newKind != kind)
                {
                    kind = newKind;
                    levels.fill (0.0f);
                    levelsB.fill (0.0f);
                    history = {};
                }

                speed = src->speed.load();
                smoothing = src->smoothing.load();
                range = src->range.load();
            }
        }

        if (src == nullptr && proc == nullptr)
            return;

        const auto& tap = src != nullptr ? src->a : (input ? proc->inputTap : proc->outputTap);
        const AudioTap* side = src != nullptr && src->sideBlocks.load() > 0 && kind != spectrogram ? &src->b : nullptr;
        rate = src != nullptr ? src->rate.load() : proc->getTapSampleRate();

        // when the host stops processing, let the picture fall to silence
        const bool moving = tap.position() != seen;
        seen = tap.position();
        idle = moving ? 0 : juce::jmin (idle + 1, 1000);
        hasSide = side != nullptr;

        if (kind == spectrum || kind == spectrogram)
        {
            analyse (tap, levels);

            if (side != nullptr)
                analyse (*side, levelsB);

            if (kind == spectrogram)
                scroll();
        }
        else
        {
            const int count = kind == waveform ? (speed == 0 ? AudioTap::kSize : speed == 1 ? 4096 : 1024) : 1024;
            left.resize ((size_t) count);
            right.resize ((size_t) count);
            tap.read (left.data(), right.data(), count);

            if (side != nullptr)
            {
                leftB.resize ((size_t) count);
                rightB.resize ((size_t) count);
                side->read (leftB.data(), rightB.data(), count);
            }

            if (idle > 6)
            {
                std::fill (left.begin(), left.end(), 0.0f);
                std::fill (right.begin(), right.end(), 0.0f);
                std::fill (leftB.begin(), leftB.end(), 0.0f);
                std::fill (rightB.begin(), rightB.end(), 0.0f);
            }
        }

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        theme::field (g, getLocalBounds());
        const auto area = getLocalBounds().reduced (2);

        if (area.getWidth() < 4 || area.getHeight() < 4)
            return;

        const juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area);
        const auto line = theme::readableOn (colour, theme::pal().window, 2.0f);
        const auto grid = theme::pal().text.withAlpha (0.12f);

        if (kind == spectrum)
            paintSpectrum (g, area.toFloat(), line, grid);
        else if (kind == spectrogram)
        {
            if (history.isValid())
                g.drawImage (history, area.toFloat(), juce::RectanglePlacement::stretchToFit);
        }
        else if (kind == waveform)
            paintWaveform (g, area.toFloat(), line, grid);
        else
            paintStereo (g, area.toFloat(), line, grid);
    }

private:
    static constexpr int kOrder = 11, kFft = 1 << kOrder, kBands = 128;

    // levels[i] is 0..1 within the chosen decibel range, on a logarithmic
    // frequency axis from 20 Hz to 20 kHz.
    void analyse (const AudioTap& tap, std::array<float, kBands>& out)
    {
        std::array<float, kFft> l {}, r {};
        std::array<float, kFft * 2> data {};

        if (idle <= 6)
            tap.read (l.data(), r.data(), kFft);

        for (int i = 0; i < kFft; ++i)
            data[(size_t) i] = 0.5f * (l[(size_t) i] + r[(size_t) i]);

        window.multiplyWithWindowingTable (data.data(), kFft);
        fft.performFrequencyOnlyForwardTransform (data.data());

        const double rate = juce::jmax (8000.0, this->rate);
        const double top = juce::jmin (20000.0, rate * 0.5);
        const float fall = speed == 0 ? 0.015f : speed == 1 ? 0.035f : 0.08f;
        auto binAt = [&] (float band) { return (float) (20.0 * std::pow (top / 20.0, (double) band / kBands) * kFft / rate); };

        for (int b = 0; b < kBands; ++b)
        {
            const float from = binAt ((float) b), to = binAt ((float) b + 1.0f);
            float peak = 0.0f;

            if (to - from < 1.0f)   // low bands are narrower than a bin: interpolate
            {
                const float at = juce::jlimit (0.0f, (float) (kFft / 2 - 2), (from + to) * 0.5f);
                const int i = (int) at;
                peak = data[(size_t) i] + (at - (float) i) * (data[(size_t) i + 1] - data[(size_t) i]);
            }
            else
            {
                for (int i = (int) from; i <= juce::jmin ((int) to, kFft / 2 - 1); ++i)
                    peak = juce::jmax (peak, data[(size_t) i]);
            }

            // a full scale sine reads 0 dB through the Hann window
            const float db = juce::Decibels::gainToDecibels (peak * 4.0f / (float) kFft, -160.0f);
            const float now = juce::jlimit (0.0f, 1.0f, 1.0f + db / range);
            auto& held = out[(size_t) b];

            if (kind == spectrogram)
                held += (now - held) * (1.0f - smoothing * 0.85f);
            else
                held = now > held ? held + (now - held) * (1.0f - smoothing * 0.8f)
                                  : juce::jmax (now, held - fall * (1.5f - smoothing));
        }
    }

    void scroll()
    {
        const int width = 240;

        if (! history.isValid())
        {
            history = juce::Image (juce::Image::RGB, width, kBands, false);
            juce::Graphics g (history);
            g.fillAll (theme::pal().window);
        }

        const int step = speed + 1;
        history.moveImageSection (0, 0, step, 0, width - step, kBands);

        const auto quiet = theme::pal().window;
        const auto loud = theme::readableOn (colour, quiet, 3.0f);
        const auto peak = loud.interpolatedWith (theme::blackOrWhiteOn (quiet), 0.8f);

        for (int b = 0; b < kBands; ++b)
        {
            const float v = levels[(size_t) b];
            const auto c = v < 0.7f ? quiet.interpolatedWith (loud, v / 0.7f) : loud.interpolatedWith (peak, (v - 0.7f) / 0.3f);

            for (int x = width - step; x < width; ++x)
                history.setPixelAt (x, kBands - 1 - b, c);
        }
    }

    void paintSpectrum (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour line, juce::Colour grid)
    {
        g.setColour (grid);

        for (double hz : { 100.0, 1000.0, 10000.0 })
        {
            const double top = juce::jmin (20000.0, juce::jmax (8000.0, rate) * 0.5);
            g.drawVerticalLine ((int) (area.getX() + area.getWidth() * (float) (std::log (hz / 20.0) / std::log (top / 20.0))),
                                area.getY(), area.getBottom());
        }

        juce::Path curve;
        curve.startNewSubPath (area.getBottomLeft());

        for (int b = 0; b < kBands; ++b)
            curve.lineTo (area.getX() + area.getWidth() * (float) b / (float) (kBands - 1),
                          area.getBottom() - levels[(size_t) b] * area.getHeight());

        curve.lineTo (area.getBottomRight());
        curve.closeSubPath();
        g.setColour (line.withAlpha (0.3f));
        g.fillPath (curve);
        g.setColour (line);
        g.strokePath (curve, juce::PathStrokeType (1.2f));

        if (hasSide)
        {
            juce::Path other;

            for (int b = 0; b < kBands; ++b)
            {
                const float x = area.getX() + area.getWidth() * (float) b / (float) (kBands - 1);
                const float y = area.getBottom() - levelsB[(size_t) b] * area.getHeight();

                if (b == 0) other.startNewSubPath (x, y); else other.lineTo (x, y);
            }

            g.setColour (sideColour (line));
            g.strokePath (other, juce::PathStrokeType (1.2f));
        }
    }

    static juce::Colour sideColour (juce::Colour line) { return line.withRotatedHue (0.5f).withMultipliedSaturation (1.1f); }

    void paintWaveform (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour line, juce::Colour grid)
    {
        g.setColour (grid);
        g.drawHorizontalLine ((int) area.getCentreY(), area.getX(), area.getRight());

        const int count = (int) left.size();

        if (count == 0)
            return;

        // the level range sets how much a quiet signal is magnified
        const float gain = juce::Decibels::decibelsToGain ((range - 72.0f) * 0.5f);
        const int columns = juce::jmax (1, (int) area.getWidth());

        auto draw = [&] (const std::vector<float>& l, const std::vector<float>& r, juce::Colour c, float alpha)
        {
            if ((int) l.size() != count)
                return;

            g.setColour (c.withAlpha (alpha));

            for (int x = 0; x < columns; ++x)
            {
                const int from = (int) ((juce::int64) x * count / columns);
                const int to = juce::jmax (from + 1, (int) ((juce::int64) (x + 1) * count / columns));
                float low = 1.0f, high = -1.0f;

                for (int i = from; i < juce::jmin (to, count); ++i)
                {
                    const float v = juce::jlimit (-1.0f, 1.0f, 0.5f * (l[(size_t) i] + r[(size_t) i]) * gain);
                    low = juce::jmin (low, v);
                    high = juce::jmax (high, v);
                }

                const float half = area.getHeight() * 0.48f;
                const float y = area.getCentreY() - high * half;
                g.fillRect (area.getX() + (float) x, y, 1.0f, juce::jmax (1.0f, (high - low) * half));
            }
        };

        draw (left, right, line, 1.0f);

        if (hasSide)
            draw (leftB, rightB, sideColour (line), 0.8f);
    }

    // A goniometer: mono is vertical, out of phase is horizontal.
    void paintStereo (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour line, juce::Colour grid)
    {
        auto meter = area.removeFromBottom (juce::jmin (10.0f, area.getHeight() * 0.15f));
        const auto centre = area.getCentre();
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.48f;
        const float gain = juce::Decibels::decibelsToGain ((range - 72.0f) * 0.5f);

        g.setColour (grid);
        g.drawLine (centre.x - radius * 0.7f, centre.y - radius * 0.7f, centre.x + radius * 0.7f, centre.y + radius * 0.7f);
        g.drawLine (centre.x + radius * 0.7f, centre.y - radius * 0.7f, centre.x - radius * 0.7f, centre.y + radius * 0.7f);
        g.drawVerticalLine ((int) centre.x, centre.y - radius, centre.y + radius);

        double lr = 0.0, ll = 0.0, rr = 0.0;
        g.setColour (line.withAlpha (0.75f - smoothing * 0.5f));

        for (size_t i = 0; i < left.size(); ++i)
        {
            const float l = left[i], r = right[i];
            lr += (double) l * r;
            ll += (double) l * l;
            rr += (double) r * r;
            const float side = juce::jlimit (-1.0f, 1.0f, (r - l) * 0.7071f * gain);
            const float mid = juce::jlimit (-1.0f, 1.0f, (l + r) * 0.7071f * gain);
            g.fillRect (centre.x + side * radius, centre.y - mid * radius, 1.5f, 1.5f);
        }

        if (hasSide && leftB.size() == left.size())
        {
            g.setColour (sideColour (line).withAlpha (0.6f));

            for (size_t i = 0; i < leftB.size(); ++i)
            {
                const float side = juce::jlimit (-1.0f, 1.0f, (rightB[i] - leftB[i]) * 0.7071f * gain);
                const float mid = juce::jlimit (-1.0f, 1.0f, (leftB[i] + rightB[i]) * 0.7071f * gain);
                g.fillRect (centre.x + side * radius, centre.y - mid * radius, 1.5f, 1.5f);
            }
        }

        const double power = std::sqrt (ll * rr);
        const float now = power > 1.0e-9 ? (float) juce::jlimit (-1.0, 1.0, lr / power) : 0.0f;
        correlation += (now - correlation) * (1.0f - smoothing * 0.9f);

        meter = meter.reduced (meter.getWidth() * 0.1f, 2.0f);
        g.setColour (grid);
        g.fillRect (meter);
        g.setColour (line);
        g.fillRect (meter.getCentreX() + correlation * meter.getWidth() * 0.5f - 2.0f, meter.getY(), 4.0f, meter.getHeight());
    }

    UltrapatcherProcessor* proc = nullptr;
    int kind = spectrum, speed = 1, idle = 1000;
    bool input = false, ownSettings = false, hasSide = false;
    int moduleUid = 0;
    TapSource* module = nullptr;
    double rate = 44100.0;
    float smoothing = 0.5f, range = 72.0f, correlation = 0.0f;
    juce::Colour colour;
    juce::uint32 seen = 0;

    juce::dsp::FFT fft { kOrder };
    juce::dsp::WindowingFunction<float> window { kFft, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, kBands> levels {}, levelsB {};
    std::vector<float> left, right, leftB, rightB;
    juce::Image history;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Visualizer)
};
