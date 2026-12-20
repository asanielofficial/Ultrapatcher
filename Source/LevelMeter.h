#pragma once

#include "PluginProcessor.h"
#include "Theme.h"
#include <deque>

// How loud the instance's input or output is. Peak and RMS follow the signal;
// the loudness modes measure it the way broadcast meters do (ITU-R BS.1770: a
// K-weighted filter, 400 ms momentary and 3 s short-term windows, and an
// integrated value over the whole run with the two gates). It reads the same
// audio tap as the visualizer and does its sums on the message thread.
class LevelMeter : public juce::Component
{
public:
    enum Mode { peak, rms, momentary, shortTerm, integrated };
    enum Style { bars, leds, analog, numeric };

    static juce::StringArray modeNames()  { return { "Peak", "RMS", "Loudness (momentary)", "Loudness (short-term)", "Loudness (integrated)" }; }
    static juce::StringArray modeShort()  { return { "PEAK", "RMS", "LUFS M", "LUFS S", "LUFS I" }; }

    explicit LevelMeter (UltrapatcherProcessor& p) : proc (p)
    {
        ++proc.tapUsers;
        setOpaque (false);
    }

    ~LevelMeter() override { --proc.tapUsers; }

    // Called when a click on the mode name asks for the next mode.
    std::function<void (int)> onModeChange;

    void configure (int newMode, int newStyle, bool useInput, float rangeDb, bool hold, juce::Colour custom)
    {
        const bool fresh = newMode != mode || useInput != input;
        mode = juce::jlimit (0, 4, newMode);
        style = juce::jlimit (0, 3, newStyle);
        input = useInput;
        range = juce::jmax (12.0f, rangeDb);
        holdPeaks = hold;
        customColour = custom;

        if (fresh)
            clearHolds();

        repaint();
    }

    // Advances the meter by the time since the last call. The panel calls this about 30 times a second.
    void tick()
    {
        if (! isShowing())
            return;

        const auto& tap = input ? proc.inputTap : proc.outputTap;
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const float dt = lastTick > 0.0 ? (float) juce::jlimit (0.001, 0.25, (now - lastTick) * 0.001) : 0.033f;
        lastTick = now;

        const auto position = tap.position();
        const double sampleRate = juce::jmax (8000.0, proc.getTapSampleRate());
        prepare (sampleRate);

        const int fresh = (int) juce::jmin ((juce::uint32) AudioTap::kSize, position - seen);
        seen = position;

        if (fresh > 0)
        {
            left.resize ((size_t) fresh);
            right.resize ((size_t) fresh);
            tap.read (left.data(), right.data(), fresh);
            feed (left.data(), right.data(), fresh);
            silent = 0.0f;
        }
        else
        {
            silent += dt;   // the host stopped: let everything fall away
        }

        update (dt);
        repaint();
    }

    // What the meter shows now, in dB or LUFS.
    float getValue() const { return mode >= momentary ? loudnessValue() : juce::jmax (level[0], level[1]); }

    void resetIntegrated()
    {
        blocks.clear();
        integratedLufs = -200.0f;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& pal = theme::pal();
        auto area = getLocalBounds();
        theme::field (g, area);
        area.reduce (3, 3);

        auto header = area.removeFromTop (14);
        g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        g.setColour (theme::muted());
        modeArea = header.withWidth (juce::jmin (header.getWidth(), 76));
        g.drawText (modeShort()[mode], modeArea, juce::Justification::centredLeft, true);

        if (header.getWidth() > 110)
        {
            g.setFont (11.0f);
            g.drawText (input ? "input" : "output", header, juce::Justification::centredRight, true);
        }

        const bool loudness = mode >= momentary;
        const int channels = loudness ? 1 : 2;
        const float lo = -range, hi = style == analog ? 3.0f : 0.0f;
        const float shown[2] = { loudness ? loudnessValue() : level[0], loudness ? loudnessValue() : level[1] };

        if (style == numeric)
        {
            paintNumeric (g, area, loudness);
            return;
        }

        if (style == analog)
        {
            paintAnalog (g, area, lo, hi, loudness);
            return;
        }

        const bool horizontal = area.getWidth() > area.getHeight() * 1.25f;
        const bool tiny = getWidth() < 70 || getHeight() < 60;
        auto readout = tiny ? juce::Rectangle<int>()
                            : horizontal ? area.removeFromRight (juce::jmin (60, area.getWidth() / 3))
                                         : area.removeFromBottom (14);

        g.setFont (12.0f);
        g.setColour (pal.text);
        g.drawText (readoutText (loudness), readout, juce::Justification::centred, true);

        // the scale: marks every 6, 12 or 20 dB
        const float step = range <= 36.0f ? 6.0f : range <= 72.0f ? 12.0f : 24.0f;
        const int scaleSize = tiny ? 0 : horizontal ? 12 : 26;
        auto scale = horizontal ? area.removeFromBottom (scaleSize) : area.removeFromLeft (scaleSize);
        auto barArea = area.reduced (horizontal ? 0 : 2, horizontal ? 2 : 0);

        if (! horizontal)       // the end labels are centred on their marks, so leave them room
            barArea.reduce (0, 5);

        g.setFont (10.0f);

        for (float db = 0.0f; db >= lo && ! tiny; db -= step)
        {
            const float at = fraction (db, lo, hi);
            g.setColour (pal.text.withAlpha (0.6f));

            if (horizontal)
            {
                const float x = barArea.getX() + at * (float) barArea.getWidth();
                g.fillRect (x - 0.5f, (float) scale.getY(), 1.0f, 4.0f);
                g.drawText (juce::String ((int) db), juce::Rectangle<float> (x - 14.0f, (float) scale.getY() + 3.0f, 28.0f, 10.0f),
                            juce::Justification::centred, false);
            }
            else
            {
                const float y = barArea.getBottom() - at * (float) barArea.getHeight();
                g.fillRect ((float) scale.getRight() - 4.0f, y - 0.5f, 4.0f, 1.0f);
                g.drawText (juce::String ((int) db), juce::Rectangle<float> ((float) scale.getX(), y - 5.0f, (float) scale.getWidth() - 5.0f, 10.0f),
                            juce::Justification::centredRight, false);
            }
        }

        const int gap = 2;
        const int each = horizontal ? (barArea.getHeight() - gap * (channels - 1)) / channels
                                    : (barArea.getWidth() - gap * (channels - 1)) / channels;

        for (int ch = 0; ch < channels; ++ch)
        {
            auto bar = horizontal ? juce::Rectangle<int> (barArea.getX(), barArea.getY() + ch * (each + gap), barArea.getWidth(), each)
                                  : juce::Rectangle<int> (barArea.getX() + ch * (each + gap), barArea.getY(), each, barArea.getHeight());
            paintBar (g, bar, horizontal, shown[ch], loudness ? -200.0f : held[ch], lo, hi, loudness, style == leds);

            if (! loudness && clipped[ch] && holdPeaks)
            {
                g.setColour (juce::Colour (0xffe5484d));
                g.fillRect (horizontal ? juce::Rectangle<int> (bar.getRight() - 5, bar.getY(), 5, bar.getHeight())
                                       : juce::Rectangle<int> (bar.getX(), bar.getY(), bar.getWidth(), 5));
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (modeArea.contains (e.getPosition()) && onModeChange)
        {
            onModeChange ((mode + 1) % 5);
            return;
        }

        clearHolds();

        if (mode == integrated)
            resetIntegrated();
    }

private:
    //==========================================================================
    // The sums

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

        double run (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    // The two filters of BS.1770: a high shelf and a high pass, for any sample rate.
    void prepare (double sampleRate)
    {
        if (juce::exactlyEqual (sampleRate, preparedRate))
            return;

        preparedRate = sampleRate;
        const double pi = juce::MathConstants<double>::pi;

        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / sampleRate);
            const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;

            for (auto& f : shelf)
            {
                f.b0 = (Vh + Vb * K / Q + K * K) / a0;
                f.b1 = 2.0 * (K * K - Vh) / a0;
                f.b2 = (Vh - Vb * K / Q + K * K) / a0;
                f.a1 = 2.0 * (K * K - 1.0) / a0;
                f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }

        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / sampleRate);
            const double a0 = 1.0 + K / Q + K * K;

            for (auto& f : highpass)
            {
                f.b0 = 1.0; f.b1 = -2.0; f.b2 = 1.0;
                f.a1 = 2.0 * (K * K - 1.0) / a0;
                f.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }

        blockLength = (int) (sampleRate * 0.1);   // loudness is gathered in 100 ms pieces
        rmsCoefficient = 1.0 - std::exp (-1.0 / (0.3 * sampleRate));
    }

    void feed (const float* l, const float* r, int count)
    {
        const float* channel[2] = { l, r };

        for (int i = 0; i < count; ++i)
        {
            double weighted = 0.0;

            for (int ch = 0; ch < 2; ++ch)
            {
                const double x = (double) channel[ch][i];
                peakNow[ch] = juce::jmax (peakNow[ch], (float) std::abs (x));
                meanSquare[(size_t) ch] += rmsCoefficient * (x * x - meanSquare[(size_t) ch]);
                const double k = highpass[(size_t) ch].run (shelf[(size_t) ch].run (x));
                weighted += k * k;
            }

            blockSum += weighted;

            if (++blockCount >= blockLength)
            {
                pieces.push_back (blockSum / (double) blockCount);   // both channels added, as BS.1770 asks for L and R
                blockSum = 0.0;
                blockCount = 0;

                if (pieces.size() > 30)
                    pieces.pop_front();

                if (pieces.size() >= 4)
                {
                    double sum = 0.0;

                    for (size_t k = pieces.size() - 4; k < pieces.size(); ++k)
                        sum += pieces[k];

                    blocks.push_back (sum / 4.0);   // a 400 ms block, one every 100 ms (75% overlap)

                    if (blocks.size() > 36000)       // an hour
                        blocks.pop_front();

                    integrate();
                }
            }
        }
    }

    static float toLufs (double meanSquareSum)   { return meanSquareSum > 0.0 ? (float) (-0.691 + 10.0 * std::log10 (meanSquareSum)) : -200.0f; }
    static float toDb (double ms)                { return ms > 0.0 ? (float) (10.0 * std::log10 (ms)) : -200.0f; }

    void integrate()
    {
        // absolute gate at -70 LUFS, then a gate 10 LU below what passed the first
        double sum = 0.0;
        int count = 0;

        for (double b : blocks)
            if (toLufs (b) > -70.0f) { sum += b; ++count; }

        if (count == 0)
        {
            integratedLufs = -200.0f;
            return;
        }

        const float relative = toLufs (sum / count) - 10.0f;
        double gated = 0.0;
        int kept = 0;

        for (double b : blocks)
            if (toLufs (b) > -70.0f && toLufs (b) > relative) { gated += b; ++kept; }

        integratedLufs = kept > 0 ? toLufs (gated / kept) : -200.0f;
    }

    float momentaryLufs() const
    {
        if (pieces.size() < 4)
            return -200.0f;

        double sum = 0.0;

        for (size_t k = pieces.size() - 4; k < pieces.size(); ++k)
            sum += pieces[k];

        return toLufs (sum / 4.0);
    }

    float shortTermLufs() const
    {
        if (pieces.empty())
            return -200.0f;

        double sum = 0.0;

        for (double p : pieces)
            sum += p;

        return toLufs (sum / (double) pieces.size());
    }

    float loudnessValue() const
    {
        return mode == momentary ? momentaryNow : mode == shortTerm ? shortNow : integratedLufs;
    }

    // Moves the displayed values: peaks fall at a steady rate, holds time out.
    void update (float dt)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            const float dbPeak = peakNow[ch] > 0.0f ? juce::Decibels::gainToDecibels (peakNow[ch], -200.0f) : -200.0f;
            const float fall = silent > 0.2f ? 90.0f : 24.0f;   // dB per second
            const float dbRms = silent > 0.2f ? -200.0f : toDb (meanSquare[(size_t) ch]);
            const float source = mode == rms ? dbRms : dbPeak;
            level[ch] = source > level[ch] ? source : juce::jmax (source, level[ch] - fall * dt);

            if (dbPeak >= held[ch])
            {
                held[ch] = dbPeak;
                holdAge[ch] = 0.0f;
            }
            else if ((holdAge[ch] += dt) > 1.6f)
            {
                held[ch] = juce::jmax (dbPeak, held[ch] - 20.0f * dt);
            }

            if (dbPeak >= -0.05f)
                clipped[ch] = true;

            peakNow[ch] = 0.0f;
        }

        if (silent > 0.5f)
            for (auto& m : meanSquare)
                m *= 0.8;

        momentaryNow = silent > 0.5f ? juce::jmax (-200.0f, momentaryNow - 30.0f * dt) : momentaryLufs();
        shortNow = silent > 3.0f ? juce::jmax (-200.0f, shortNow - 20.0f * dt) : shortTermLufs();
    }

    void clearHolds()
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            held[ch] = -200.0f;
            clipped[ch] = false;
        }
    }

    //==========================================================================
    // The pictures

    static float fraction (float db, float lo, float hi) { return juce::jlimit (0.0f, 1.0f, (db - lo) / (hi - lo)); }

    // Green to amber to red for peaks and RMS; one steady colour for loudness.
    juce::Colour zone (float db, bool loudness) const
    {
        if (customColour != juce::Colour())
            return customColour;

        if (loudness)
            return theme::pal().wave;

        return db > -3.0f ? juce::Colour (0xffe5484d) : db > -12.0f ? juce::Colour (0xfff5a524) : juce::Colour (0xff46c37b);
    }

    void paintBar (juce::Graphics& g, juce::Rectangle<int> bar, bool horizontal, float value, float holdValue,
                   float lo, float hi, bool loudness, bool segmented) const
    {
        g.setColour (theme::pal().face.interpolatedWith (theme::pal().window, 0.5f));
        g.fillRect (bar);

        const float at = fraction (value, lo, hi);
        const float length = (float) (horizontal ? bar.getWidth() : bar.getHeight());

        if (segmented)
        {
            const int cells = juce::jlimit (8, 40, (int) (length / 7.0f));
            const float cell = length / (float) cells;

            for (int i = 0; i < cells; ++i)
            {
                const float cellDb = lo + ((float) (i + 1) / (float) cells) * (hi - lo);
                const bool lit = (float) (i + 1) / (float) cells <= at + 0.001f;
                g.setColour (zone (cellDb, loudness).withMultipliedAlpha (lit ? 1.0f : 0.14f));
                const float p = (float) i * cell;
                g.fillRect (horizontal ? juce::Rectangle<float> ((float) bar.getX() + p + 1.0f, (float) bar.getY() + 1.0f, cell - 2.0f, (float) bar.getHeight() - 2.0f)
                                       : juce::Rectangle<float> ((float) bar.getX() + 1.0f, (float) bar.getBottom() - p - cell + 1.0f, (float) bar.getWidth() - 2.0f, cell - 2.0f));
            }
        }
        else if (at > 0.0f)
        {
            // the colour changes with level, so draw it in bands
            const int bands = 24;

            for (int i = 0; i < bands; ++i)
            {
                const float a = (float) i / (float) bands, b = (float) (i + 1) / (float) bands;

                if (a >= at)
                    break;

                const float cut = juce::jmin (b, at);
                g.setColour (zone (lo + ((a + cut) * 0.5f) * (hi - lo), loudness));

                if (horizontal)
                    g.fillRect ((float) bar.getX() + a * length, (float) bar.getY(), (cut - a) * length + 0.5f, (float) bar.getHeight());
                else
                    g.fillRect ((float) bar.getX(), (float) bar.getBottom() - cut * length, (float) bar.getWidth(), (cut - a) * length + 0.5f);
            }
        }

        if (holdPeaks && holdValue > lo)
        {
            const float h = fraction (holdValue, lo, hi) * length;
            g.setColour (theme::pal().text);

            if (horizontal)
                g.fillRect ((float) bar.getX() + h - 1.0f, (float) bar.getY(), 2.0f, (float) bar.getHeight());
            else
                g.fillRect ((float) bar.getX(), (float) bar.getBottom() - h - 1.0f, (float) bar.getWidth(), 2.0f);
        }
    }

    juce::String readoutText (bool loudness) const
    {
        auto text = [] (float v) { return v <= -150.0f ? juce::String ("-inf") : juce::String (v, 1); };

        if (loudness)
            return text (loudnessValue()) + " LUFS";

        const float v = juce::jmax (mode == peak && holdPeaks ? juce::jmax (held[0], held[1]) : -200.0f,
                                    juce::jmax (level[0], level[1]));
        return text (v) + " dB";
    }

    void paintNumeric (juce::Graphics& g, juce::Rectangle<int> area, bool loudness) const
    {
        auto value = readoutText (loudness);
        g.setColour (customColour != juce::Colour() ? customColour : zone (loudness ? 0.0f : juce::jmax (level[0], level[1]), loudness));
        g.setFont (juce::Font (juce::FontOptions ((float) juce::jlimit (12, 80, juce::jmin (area.getHeight() - 8, area.getWidth() / 5)),
                                                  juce::Font::bold)));
        g.drawText (value.upToFirstOccurrenceOf (" ", false, false), area, juce::Justification::centred, true);
        g.setColour (theme::muted());
        g.setFont (12.0f);
        g.drawText (value.fromFirstOccurrenceOf (" ", false, false), area.removeFromBottom (14), juce::Justification::centredRight, true);
    }

    void paintAnalog (juce::Graphics& g, juce::Rectangle<int> area, float lo, float hi, bool loudness) const
    {
        const auto& pal = theme::pal();
        const float value = loudness ? loudnessValue() : juce::jmax (level[0], level[1]);

        auto dial = area.toFloat().reduced (4.0f);
        const float radius = juce::jmin (dial.getWidth() * 0.5f, dial.getHeight() * 0.92f);
        const juce::Point<float> pivot (dial.getCentreX(), dial.getBottom() - 6.0f);
        const float start = juce::degreesToRadians (-58.0f), end = juce::degreesToRadians (58.0f);
        auto angleOf = [=] (float db) { return start + fraction (db, lo, hi) * (end - start); };

        g.setColour (pal.window.interpolatedWith (pal.face, 0.2f));
        g.fillRect (dial.withHeight (pivot.y - dial.getY() + 6.0f));

        const float step = range <= 36.0f ? 6.0f : range <= 72.0f ? 12.0f : 24.0f;
        g.setFont (10.0f);

        for (float db = 0.0f; db >= lo; db -= step)
        {
            const float a = angleOf (db);
            const auto outer = pivot.getPointOnCircumference (radius * 0.98f, a);
            const auto inner = pivot.getPointOnCircumference (radius * 0.9f, a);
            g.setColour (pal.text.withAlpha (0.8f));
            g.drawLine ({ inner, outer }, 1.2f);
            g.drawText (juce::String ((int) db), juce::Rectangle<float> (26.0f, 11.0f).withCentre (pivot.getPointOnCircumference (radius * 0.78f, a)),
                        juce::Justification::centred, false);
        }

        // the red zone above 0
        if (! loudness && hi > 0.0f)
        {
            juce::Path zonePath;
            zonePath.addCentredArc (pivot.x, pivot.y, radius * 0.94f, radius * 0.94f, 0.0f, angleOf (0.0f), end, true);
            g.setColour (juce::Colour (0xffe5484d));
            g.strokePath (zonePath, juce::PathStrokeType (3.0f));
        }

        const float needle = angleOf (juce::jmax (lo, juce::jmin (hi, value)));
        g.setColour (customColour != juce::Colour() ? customColour : pal.text);
        g.drawLine ({ pivot, pivot.getPointOnCircumference (radius * 0.92f, needle) }, 2.0f);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (pivot));

        g.setColour (theme::muted());
        g.setFont (11.0f);
        g.drawText (readoutText (loudness), dial.toNearestInt().removeFromTop (14), juce::Justification::centredRight, true);
    }

    //==========================================================================
    UltrapatcherProcessor& proc;
    int mode = peak, style = bars;
    bool input = false, holdPeaks = true;
    float range = 60.0f;
    juce::Colour customColour;

    double preparedRate = 0.0, rmsCoefficient = 0.0, blockSum = 0.0;
    int blockLength = 4410, blockCount = 0;
    std::array<Biquad, 2> shelf, highpass;
    std::array<double, 2> meanSquare { 0.0, 0.0 };
    std::deque<double> pieces, blocks;   // 100 ms pieces of weighted energy; 400 ms blocks for the gates
    float integratedLufs = -200.0f, momentaryNow = -200.0f, shortNow = -200.0f;

    float peakNow[2] { 0, 0 }, level[2] { -200, -200 }, held[2] { -200, -200 }, holdAge[2] { 0, 0 };
    bool clipped[2] { false, false };
    float silent = 0.0f;
    juce::uint32 seen = 0;
    double lastTick = 0.0;
    std::vector<float> left, right;
    mutable juce::Rectangle<int> modeArea;
};
