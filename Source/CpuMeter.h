#pragma once

#include <juce_core/juce_core.h>
#include <atomic>

// How much of the time available for a block a processor spent on it (0 to 1, smoothed). Cheap enough
// to leave on: two clock reads per block. Read it from any thread.
class CpuMeter
{
public:
    class Scope
    {
    public:
        Scope (CpuMeter& m, double sampleRate, int numSamples)
            : meter (m), start (juce::Time::getHighResolutionTicks()),
              available (sampleRate > 0.0 ? (double) numSamples / sampleRate : 0.0) {}

        ~Scope()
        {
            if (available <= 0.0)
                return;

            const double used = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
            const float load = (float) juce::jmin (4.0, used / available);
            const float old = meter.smoothed.load (std::memory_order_relaxed);
            meter.smoothed.store (old + (load - old) * 0.1f, std::memory_order_relaxed);
            meter.peakValue.store (juce::jmax (load, meter.peakValue.load (std::memory_order_relaxed) * 0.995f), std::memory_order_relaxed);
        }

    private:
        CpuMeter& meter;
        juce::int64 start;
        double available;
    };

    float load() const { return smoothed.load (std::memory_order_relaxed); }
    float peak() const { return peakValue.load (std::memory_order_relaxed); }
    void reset() { smoothed.store (0.0f); peakValue.store (0.0f); }

private:
    std::atomic<float> smoothed { 0.0f }, peakValue { 0.0f };
};
