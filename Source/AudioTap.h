#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// The last stretch of a stereo signal, written by the audio thread and read by
// the visualizers. Neither side ever waits: a reader may see a block that is
// half new, which does not matter for a picture.
class AudioTap
{
public:
    static constexpr int kSize = 1 << 14;

    void push (const juce::AudioBuffer<float>& buffer, int channels)
    {
        const int count = buffer.getNumSamples();
        const float* left = channels > 0 && buffer.getNumChannels() > 0 ? buffer.getReadPointer (0) : nullptr;
        const float* right = channels > 1 && buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : left;
        auto at = written.load (std::memory_order_relaxed);

        for (int i = 0; i < count; ++i, ++at)
        {
            const auto slot = (size_t) (at & (kSize - 1));
            samples[0][slot].store (left != nullptr ? left[i] : 0.0f, std::memory_order_relaxed);
            samples[1][slot].store (right != nullptr ? right[i] : 0.0f, std::memory_order_relaxed);
        }

        written.store (at, std::memory_order_release);
    }

    // The newest `count` samples (at most kSize) of both channels, oldest first.
    void read (float* left, float* right, int count) const
    {
        const auto end = written.load (std::memory_order_acquire);

        for (int i = 0; i < count; ++i)
        {
            const auto slot = (size_t) ((end - (juce::uint32) count + (juce::uint32) i) & (kSize - 1));
            left[i] = samples[0][slot].load (std::memory_order_relaxed);
            right[i] = samples[1][slot].load (std::memory_order_relaxed);
        }
    }

    juce::uint32 position() const { return written.load (std::memory_order_acquire); }

private:
    std::array<std::array<std::atomic<float>, kSize>, 2> samples {};
    std::atomic<juce::uint32> written { 0 };
};
