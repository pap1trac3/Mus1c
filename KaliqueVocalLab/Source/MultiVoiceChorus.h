#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>

namespace KVL
{
/**
    A chorus with a controllable number of voices, spread and feedback.

    This replaces juce::dsp::Chorus, which is a single modulated tap with no
    way to add voices or place them in the stereo field - the two things
    that separate a chorus that thickens a vocal from one that just makes it
    wobble.

    Each voice is a tap on the same delay line with its LFO phase offset by
    an equal share of a cycle, so the voices never line up and the result
    averages out to a steady thickness rather than a pulse. Spread pans them
    alternately left and right; at zero they all sit centre and the effect
    is mono-compatible.

    Nothing is allocated after prepare.
*/
class MultiVoiceChorus
{
public:
    static constexpr int maxVoices = 4;

    void prepare (const juce::dsp::ProcessSpec& spec);
    void reset();

    void setRate (float hz) noexcept          { rateHz = juce::jlimit (0.01f, 10.0f, hz); }
    void setDepth (float percent) noexcept    { depth = juce::jlimit (0.0f, 1.0f, percent * 0.01f); }
    void setVoices (int count) noexcept       { voices = juce::jlimit (2, maxVoices, count); }
    void setFeedback (float percent) noexcept { feedback = juce::jlimit (0.0f, 0.95f, percent * 0.01f); }
    void setSpread (float percent) noexcept   { spread = juce::jlimit (0.0f, 1.0f, percent * 0.01f); }

    /** Below this frequency the chorus is not mixed in at all. */
    void setLowCut (float hz);

    /**
        Writes the wet signal into `wet`, reading from `input`.

        Wet only: the caller mixes, which is what lets the low cut apply to
        the chorus without also thinning the voice it is thickening.
    */
    void process (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& wet);

private:
    using Coefficients = juce::dsp::IIR::Coefficients<float>;

    float readTap (int channel, float delaySamples) const noexcept;

    double sampleRate = 44100.0;
    int numChannels = 2;
    int ringLength = 0;
    int writeIndex = 0;

    juce::AudioBuffer<float> ring;
    float masterPhase = 0.0f;

    std::array<juce::dsp::IIR::Filter<float>, 2> lowCut;
    float cachedLowCutHz = -1.0f;

    float rateHz = 1.2f;
    float depth = 0.3f;
    float feedback = 0.0f;
    float spread = 0.5f;
    int voices = 2;

    // 7 ms centre with up to 6 ms of swing: the range a chorus lives in.
    // Below about 1 ms it is a flanger, above about 25 ms it is a doubler,
    // and both of those are separate controls in this plug-in already.
    static constexpr float centreMs = 7.0f;
    static constexpr float swingMs = 6.0f;

    JUCE_LEAK_DETECTOR (MultiVoiceChorus)
};
} // namespace KVL
