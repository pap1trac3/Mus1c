#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace KVL
{
/**
    A vertical level meter.

    Fed by a callback rather than by push, so the editor's single 30 Hz timer
    drives every meter and nothing on the audio thread knows the UI exists.
    The ballistics are display-only: instant rise, 20 dB per second fall,
    which is roughly what a hardware VU does and is slow enough to read.
*/
class LevelMeter final : public juce::Component
{
public:
    enum class Direction { Upwards, Downwards };

    LevelMeter (juce::String labelText, Direction direction);

    void setSource (std::function<float()> getDecibels) { source = std::move (getDecibels); }

    /** Called from the editor's timer. */
    void refresh (double secondsSinceLastRefresh);

    void paint (juce::Graphics&) override;

private:
    float normalise (float db) const;

    juce::String label;
    Direction direction;
    std::function<float()> source;

    float displayedDb = -100.0f;
    float peakHoldDb = -100.0f;
    double peakHoldSeconds = 0.0;

    static constexpr float floorDb = -60.0f;
    static constexpr float ceilingDb = 6.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeter)
};
} // namespace KVL
