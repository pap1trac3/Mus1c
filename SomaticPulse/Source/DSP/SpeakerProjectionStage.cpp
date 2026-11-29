#include "SpeakerProjectionStage.h"

namespace SomaticPulse
{
namespace
{
    constexpr double smoothingSeconds = 0.02;

    /** Where the distorted copy is taken from, and where it is kept. */
    constexpr float sourceCornerHz = 150.0f;
    constexpr float restoreCeilingHz = 1200.0f;
    constexpr float rattleQ = 4.0f;
}

float SpeakerProjectionStage::highpassFor (Target target) noexcept
{
    switch (target)
    {
        // Reproduce everything; the filter is only here to stop DC and
        // infrasonic rumble reaching the driver.
        case Target::Headphones:        return 15.0f;

        // A typical nearfield is honest to about 40 Hz and useless below 30.
        case Target::StudioMonitors:    return 30.0f;

        // Factory door speakers roll off hard under 60 Hz. Everything below
        // 45 is excursion and trim buzz, not sound.
        case Target::CarSystem:         return 45.0f;

        // A shaker wants the lowest content there is; take only DC.
        case Target::TactileTransducer: return 10.0f;

        // Nothing exists below about 120 Hz on a phone or a laptop, and
        // asking for it just makes the driver distort what is above it.
        case Target::PhoneLaptop:       return 120.0f;
    }

    return 30.0f;
}

const char* SpeakerProjectionStage::descriptionFor (Target target) noexcept
{
    switch (target)
    {
        case Target::Headphones:        return "15 Hz - full range kept";
        case Target::StudioMonitors:    return "30 Hz - nearfield safe";
        case Target::CarSystem:         return "45 Hz - door-speaker safe";
        case Target::TactileTransducer: return "10 Hz - fundamental kept";
        case Target::PhoneLaptop:       return "120 Hz - small-driver safe";
    }

    return "";
}

void SpeakerProjectionStage::prepare (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;

    protect.prepare (spec);
    protect.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    protect.setResonance (0.7071f);

    source.prepare (spec);
    source.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    source.setResonance (0.7071f);
    source.setCutoffFrequency (sourceCornerHz);

    restoreHighpass.prepare (spec);
    restoreHighpass.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    restoreHighpass.setResonance (0.7071f);

    restoreLowpass.prepare (spec);
    restoreLowpass.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    restoreLowpass.setResonance (0.7071f);
    restoreLowpass.setCutoffFrequency (juce::jmin (restoreCeilingHz,
                                                   static_cast<float> (sampleRate * 0.45)));

    for (auto& f : notch)
        f.prepare (spec);

    harmonics.reset (sampleRate, smoothingSeconds);

    setTarget (target);
    updateNotch();
    reset();
}

void SpeakerProjectionStage::reset() noexcept
{
    protect.reset();
    source.reset();
    restoreHighpass.reset();
    restoreLowpass.reset();

    for (auto& f : notch)
        f.reset();
}

void SpeakerProjectionStage::snapToTargets() noexcept
{
    harmonics.setCurrentAndTargetValue (harmonics.getTargetValue());
}

void SpeakerProjectionStage::setTarget (Target newTarget) noexcept
{
    target = newTarget;

    const auto corner = highpassFor (target);
    protect.setCutoffFrequency (corner);

    // The restored harmonics start where the target's own response does.
    // Below that corner they would be as inaudible as the fundamental they
    // are standing in for.
    restoreHighpass.setCutoffFrequency (juce::jmax (60.0f, corner * 1.6f));
}

void SpeakerProjectionStage::setRattleFrequency (float hz) noexcept
{
    const auto clamped = juce::jlimit (30.0f, 200.0f, hz);

    if (std::abs (clamped - rattleHz) > 1.0e-3f)
    {
        rattleHz = clamped;
        updateNotch();
    }
}

void SpeakerProjectionStage::setRattleDepthDb (float decibels) noexcept
{
    const auto clamped = juce::jlimit (-18.0f, 0.0f, decibels);

    if (std::abs (clamped - rattleDepthDb) > 1.0e-3f)
    {
        rattleDepthDb = clamped;
        updateNotch();
    }
}

void SpeakerProjectionStage::updateNotch() noexcept
{
    // A 0 dB dip is an expensive way to do nothing, so skip the filter
    // entirely rather than run a unity-gain biquad per sample.
    notchActive = rattleDepthDb < -0.05f;

    if (! notchActive)
        return;

    const auto coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (
        sampleRate,
        juce::jlimit (20.0f, static_cast<float> (sampleRate * 0.45), rattleHz),
        rattleQ,
        juce::Decibels::decibelsToGain (rattleDepthDb));

    for (auto& f : notch)
        f.coefficients = coefficients;
}
} // namespace SomaticPulse
