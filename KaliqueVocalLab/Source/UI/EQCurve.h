#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <vector>

namespace KVL
{
class KaliqueVocalLabProcessor;

/**
    The EQ display: analyser, curve, and the handles you drag to set it.

    Three things are drawn on one log-frequency axis.

    The **analyser** is the signal as it leaves the EQ, so it shows what the
    curve has just done rather than what the compressor and reverb did
    afterwards. It falls at 24 dB per second, which is slow enough to read a
    syllable and fast enough to follow a line.

    The **curve** is drawn twice when any band is dynamic: a dim one for what
    the knobs say, and a bright one for what the EQ is applying this instant.
    When nothing is dynamic the two are the same and only one is drawn, so
    the second line appears exactly when it means something.

    The **handles** sit at each band's fixed frequency. Dragging one sets
    that band's gain, with proper begin and end gestures so a host records
    the move as automation; double-clicking returns the band to flat.

    Everything here runs on the message thread. The audio thread's only
    involvement is filling the analyser's window, which it does without
    locking or waiting.
*/
class EQCurve final : public juce::Component,
                      private juce::SettableTooltipClient
{
public:
    explicit EQCurve (KaliqueVocalLabProcessor&);
    ~EQCurve() override;

    /** Called from the editor's 30 Hz timer. */
    void refresh();

    void paint (juce::Graphics&) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    static constexpr int numPoints = 160;
    static constexpr int numBands = 4;
    static constexpr float minHz = 30.0f;
    static constexpr float maxHz = 18000.0f;
    static constexpr float rangeDb = 15.0f;

    static float frequencyAt (int index);
    static float proportionOfHz (float hz);

    juce::Rectangle<float> plotArea() const;
    float xForHz (float hz) const;
    float yForDb (float db) const;
    float dbForY (float y) const;
    juce::Point<float> handleCentre (int band) const;
    int bandUnderMouse (juce::Point<float>) const;

    juce::RangedAudioParameter* gainParameterFor (int band) const;

    KaliqueVocalLabProcessor& processor;

    std::array<float, (size_t) numPoints> staticCurve {};
    std::array<float, (size_t) numPoints> liveCurve {};
    std::array<float, (size_t) numPoints> analyser {};
    std::array<float, (size_t) numBands> bandGainDb {};
    std::array<float, (size_t) numBands> bandExcess {};

    bool dynamic = false;
    bool analyserHasSignal = false;

    int hoveredBand = -1;
    int draggedBand = -1;
    float dragStartDb = 0.0f;

    double lastRefreshSeconds = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EQCurve)
};
} // namespace KVL
