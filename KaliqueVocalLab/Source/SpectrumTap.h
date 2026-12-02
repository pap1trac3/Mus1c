#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>

namespace KVL
{
/**
    A one-way window onto the audio, for the spectrum display.

    The audio thread fills a fixed buffer a sample at a time and raises a
    flag when it is full; the message thread takes the buffer, transforms it
    and lowers the flag. Nothing is allocated after construction, nothing is
    locked, and the audio thread never waits: if the display has not caught
    up, the audio side simply overwrites and moves on. A dropped frame of a
    30 Hz analyser is not worth a single blocked audio callback.

    The FFT object itself allocates when it is constructed, so it is
    constructed once here and only ever used from the message thread.
*/
class SpectrumTap
{
public:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;      // 2048
    static constexpr int numBins = fftSize / 2;

    // Explicit: declaring the deleted copy constructor below suppresses
    // the implicit default one.
    SpectrumTap() = default;

    /**
        Switched on by the editor and off again when it closes.

        With no window open nobody can see the analyser, and summing every
        sample to feed it cost about two and a half per cent of a core -
        real CPU spent on a picture of nothing.
    */
    void setActive (bool shouldBeActive) noexcept
    {
        active.store (shouldBeActive, std::memory_order_relaxed);
    }

    bool isActive() const noexcept { return active.load (std::memory_order_relaxed); }

    /** Mono-sums one block into the window. Audio thread. */
    void push (const juce::AudioBuffer<float>& buffer) noexcept
    {
        if (! active.load (std::memory_order_relaxed))
            return;

        const auto numSamples = buffer.getNumSamples();
        const auto channels = juce::jmax (1, buffer.getNumChannels());
        const auto scale = 1.0f / (float) channels;

        for (int i = 0; i < numSamples; ++i)
        {
            auto sum = 0.0f;

            for (int channel = 0; channel < channels; ++channel)
                sum += buffer.getSample (channel, i);

            if (writeIndex == fftSize)
            {
                if (! blockReady.load (std::memory_order_acquire))
                {
                    std::copy (window.begin(), window.end(), pending.begin());
                    blockReady.store (true, std::memory_order_release);
                }

                writeIndex = 0;
            }

            window[(size_t) writeIndex++] = sum * scale;
        }
    }

    /** True if a new frame was transformed into `magnitudes`. Message thread. */
    bool pull() noexcept
    {
        if (! blockReady.load (std::memory_order_acquire))
            return false;

        std::copy (pending.begin(), pending.end(), scratch.begin());
        std::fill (scratch.begin() + fftSize, scratch.end(), 0.0f);
        blockReady.store (false, std::memory_order_release);

        hann.multiplyWithWindowingTable (scratch.data(), (size_t) fftSize);
        fft.performFrequencyOnlyForwardTransform (scratch.data());

        // The Hann window halves the coherent gain, and the transform is not
        // normalised, so both are taken out here. A 0 dBFS sine then reads
        // as 0 dB in its own bin rather than as some arbitrary large number.
        constexpr auto normalise = 4.0f / (float) fftSize;

        for (int bin = 0; bin < numBins; ++bin)
            magnitudes[(size_t) bin] = scratch[(size_t) bin] * normalise;

        return true;
    }

    /** Linear magnitude of one bin from the last pull. Message thread. */
    float getMagnitude (int bin) const noexcept
    {
        return juce::isPositiveAndBelow (bin, numBins) ? magnitudes[(size_t) bin] : 0.0f;
    }

    static double frequencyOfBin (int bin, double sampleRate) noexcept
    {
        return (double) bin * sampleRate / (double) fftSize;
    }

private:
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> hann { (size_t) fftSize,
                                               juce::dsp::WindowingFunction<float>::hann,
                                               false };

    std::array<float, (size_t) fftSize> window {};        // audio thread writes
    std::array<float, (size_t) fftSize> pending {};       // handed over
    std::array<float, (size_t) fftSize * 2> scratch {};   // message thread only
    std::array<float, (size_t) numBins> magnitudes {};

    int writeIndex = 0;
    std::atomic<bool> blockReady { false };
    std::atomic<bool> active { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectrumTap)
};
} // namespace KVL
