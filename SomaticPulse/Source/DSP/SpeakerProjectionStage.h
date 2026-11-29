#pragma once

#include <juce_dsp/juce_dsp.h>

namespace SomaticPulse
{
/**
    Voices the finished mix for the system it is going to be played on.

    A 45 Hz sub is a different object on each of five playback systems, and
    the differences are not a matter of taste:

    - headphones reproduce the fundamental directly;
    - a studio monitor reproduces most of it;
    - a factory car door speaker reproduces almost none of it, and what it
      cannot turn into sound it turns into cone excursion and panel buzz;
    - a tactile transducer wants the fundamental and nothing else;
    - a phone or laptop speaker has no output at all below about 120 Hz.

    Three things happen here, in order.

    **1. A protective high-pass.** Content below what the target can
    reproduce is not quiet, it is expensive: it eats excursion, drives the
    driver into distortion, and on a car door it is what rattles the trim.
    The corner comes from the target, so there is no second control that can
    disagree with it.

    **2. Harmonic restoration.** The missing-fundamental effect: given the
    harmonics of a tone, pitch is perceived at a fundamental that is not
    physically present. A distorted copy of the low band is generated, its
    own fundamental filtered back out, and the remaining harmonics mixed in.
    A door speaker that cannot move air at 45 Hz reproduces 90 and 135 Hz
    perfectly well, and the listener hears the 45.

    **3. A rattle notch.** Panel and trim buzz is narrow-band and sits where
    the enclosure resonates, typically between 50 and 90 Hz in a car. A
    surgical dip there stops the buzz while leaving the rest of the low end
    intact, which is a trade worth making: a resonance you cannot hear past
    is worse than 6 dB less of one note.
*/
class SpeakerProjectionStage
{
public:
    enum class Target
    {
        Headphones = 0,
        StudioMonitors,
        CarSystem,
        TactileTransducer,
        PhoneLaptop
    };

    /** Protective high-pass corner for each target, in Hz. */
    static float highpassFor (Target target) noexcept;

    /** Human-readable reason, for the UI. */
    static const char* descriptionFor (Target target) noexcept;

    void prepare (const juce::dsp::ProcessSpec& spec);
    void reset() noexcept;

    void setEnabled (bool shouldProcess) noexcept { enabled = shouldProcess; }
    void setTarget (Target newTarget) noexcept;

    /** 0 = no restored harmonics, 1 = as much as the stage generates. */
    void setHarmonicAmount (float normalised) noexcept { harmonics.setTargetValue (normalised); }

    void setRattleFrequency (float hz) noexcept;
    void setRattleDepthDb (float decibels) noexcept;

    void snapToTargets() noexcept;

    inline void processFrame (float& left, float& right) noexcept
    {
        if (! enabled)
            return;

        // 1. Protective high-pass.
        auto l = protect.processSample (0, left);
        auto r = protect.processSample (1, right);

        // 2. Harmonic restoration.
        const auto amount = harmonics.getNextValue();

        if (amount > 1.0e-4f)
        {
            const auto srcL = source.processSample (0, l);
            const auto srcR = source.processSample (1, r);

            // tanh gives the odd harmonics and full-wave rectification the
            // even ones; a series with both is a far stronger cue for the
            // missing fundamental than odd harmonics alone. The DC the
            // rectifier introduces is removed by the high-pass that follows,
            // which is also what takes the rebuilt fundamental back out.
            const auto shapedL = 0.65f * std::tanh (srcL * harmonicDrive)
                               + 0.35f * (std::abs (srcL) * 2.0f - 1.0f);
            const auto shapedR = 0.65f * std::tanh (srcR * harmonicDrive)
                               + 0.35f * (std::abs (srcR) * 2.0f - 1.0f);

            auto genL = restoreHighpass.processSample (0, shapedL);
            auto genR = restoreHighpass.processSample (1, shapedR);

            genL = restoreLowpass.processSample (0, genL);
            genR = restoreLowpass.processSample (1, genR);

            l += genL * amount * harmonicTrim;
            r += genR * amount * harmonicTrim;
        }

        // 3. Rattle notch.
        if (notchActive)
        {
            l = notch[0].processSample (l);
            r = notch[1].processSample (r);
        }

        left = l;
        right = r;
    }

private:
    void updateNotch() noexcept;

    static constexpr float harmonicDrive = 4.0f;

    /** Keeps the restored harmonics a seasoning rather than a fuzz box. */
    static constexpr float harmonicTrim = 0.5f;

    juce::dsp::StateVariableTPTFilter<float> protect;
    juce::dsp::StateVariableTPTFilter<float> source;
    juce::dsp::StateVariableTPTFilter<float> restoreHighpass;
    juce::dsp::StateVariableTPTFilter<float> restoreLowpass;
    std::array<juce::dsp::IIR::Filter<float>, 2> notch;

    juce::SmoothedValue<float> harmonics { 0.0f };

    double sampleRate = 44100.0;
    float rattleHz = 70.0f;
    float rattleDepthDb = 0.0f;
    bool notchActive = false;
    bool enabled = false;
    Target target = Target::StudioMonitors;
};
} // namespace SomaticPulse
