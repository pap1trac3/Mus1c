#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

namespace KVL
{
/**
    The four-band EQ response, drawn from the filters themselves.

    The magnitude comes from the live coefficients rather than from a formula
    duplicated here, so the curve cannot disagree with what the audio is
    doing - which is the only thing that makes a display like this worth
    having.
*/
class EQCurve final : public juce::Component
{
public:
    EQCurve();

    void setSource (std::function<float (float)> magnitudeAtHz) { source = std::move (magnitudeAtHz); }

    /** Called from the editor's timer; repaints only when the curve moved. */
    void refresh();

    void paint (juce::Graphics&) override;

private:
    static constexpr int numPoints = 120;
    static constexpr float minHz = 30.0f;
    static constexpr float maxHz = 18000.0f;
    static constexpr float rangeDb = 15.0f;

    static float frequencyAt (int index);

    std::function<float (float)> source;
    std::array<float, (size_t) numPoints> magnitudes {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EQCurve)
};
} // namespace KVL
