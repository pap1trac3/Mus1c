#include "VocalChain.h"

#include <cmath>

namespace KVL
{
namespace
{
    constexpr float sibilanceCentreHz = 6000.0f;   // the 5-7 kHz band the brief asks for
    constexpr float sibilanceQ = 1.1f;
    constexpr float exciterCornerHz = 8000.0f;
    constexpr float reverbLowCutHz = 300.0f;
    constexpr float delayLowCutHz = 400.0f;
    constexpr float delayHighCutHz = 6000.0f;
    constexpr float maxDelayFeedback = 0.5f;       // hard cap, whatever the knob says
    constexpr float autoGainTargetDb = -12.0f;

    // --- Dynamic EQ ---------------------------------------------------------
    //
    // The detector compares a fast envelope of the band against a slow one
    // of the same band, so "loud" means loud for this voice on this take
    // rather than loud against some absolute number. That is what lets one
    // Dynamic control work on the 200 Hz band and the 11 kHz band at once:
    // a vocal has perhaps 25 dB less energy up there, and any shared
    // absolute threshold would have left the Air band dead.
    constexpr float dynFastAttackMs = 8.0f;
    constexpr float dynFastReleaseMs = 140.0f;
    constexpr float dynSlowMs = 1500.0f;

    /** Decibels above the running average at which the band acts in full. */
    constexpr float dynFullScaleDb = 12.0f;

    inline float dbToGain (float db) { return juce::Decibels::decibelsToGain (db); }

    /** One-pole coefficient for a time constant in milliseconds. */
    inline float coefficientFor (float ms, double sampleRate)
    {
        const auto seconds = juce::jmax (1.0e-4f, ms * 0.001f);
        return (float) std::exp (-1.0 / (seconds * sampleRate));
    }
}

namespace
{
    /**
        What each detector listens to.

        It has to match the shape of the band it drives, or the band reacts
        to energy it is not touching: the shelves are wide, so their
        detectors are a low pass and a high pass at the same corner, and the
        two peaks are narrow, so theirs are band passes at the same Q.
    */
    juce::dsp::IIR::Coefficients<float>::Ptr detectorCoefficientsFor (int band, double sampleRate)
    {
        using Coefficients = juce::dsp::IIR::Coefficients<float>;

        const auto hz = juce::jlimit (20.0, sampleRate * 0.45,
                                      (double) VocalChain::bandFrequency (band));

        switch (band)
        {
            case VocalChain::Low:      return Coefficients::makeLowPass (sampleRate, hz, 0.7071f);
            case VocalChain::LowMid:   return Coefficients::makeBandPass (sampleRate, hz, 1.0f);
            case VocalChain::Presence: return Coefficients::makeBandPass (sampleRate, hz, 1.0f);
            case VocalChain::Air:      return Coefficients::makeHighPass (sampleRate, hz, 0.7071f);
            default:                   return Coefficients::makeBandPass (sampleRate, hz, 1.0f);
        }
    }
}

double VocalChain::beatsPerRepeat (DelayDivision division) noexcept
{
    switch (division)
    {
        case DelayDivision::Quarter:        return 1.0;
        case DelayDivision::QuarterTriplet: return 2.0 / 3.0;
        case DelayDivision::DottedEighth:   return 0.75;
        case DelayDivision::Eighth:         return 0.5;
        case DelayDivision::EighthTriplet:  return 1.0 / 3.0;
        case DelayDivision::Sixteenth:      return 0.25;
        case DelayDivision::Free:           return 0.0;
    }

    return 0.75;
}

float VocalChain::bandFrequency (int band) noexcept
{
    switch (band)
    {
        case Low:      return 200.0f;
        case LowMid:   return 350.0f;
        case Presence: return 4000.0f;
        case Air:      return 11000.0f;
        default:       return 1000.0f;
    }
}

// ---------------------------------------------------------------------------
VocalChain::VocalChain()
{
    // Valid coefficients from the moment the object exists.
    //
    // A ProcessorDuplicator starts out holding a default-constructed
    // Coefficients, whose taps are all zero - a filter that outputs silence
    // and whose magnitude response reads as nothing at every frequency. A
    // host is allowed to build the editor before it calls prepareToPlay, and
    // the standalone build does exactly that when no audio device opens, so
    // waiting until prepare to fill them in leaves the EQ display pinned at
    // its floor and the chain ready to silence the first block.
    updateFixedCoefficients();

    for (int band = 0; band < numBands; ++band)
        detector[(size_t) band].coefficients = detectorCoefficientsFor (band, sampleRate);

    for (int band = 0; band < numBands; ++band)
        appliedGain[(size_t) band] = 0.0f;

    updateFilters (true);
}

void VocalChain::prepare (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    maxBlock = (int) spec.maximumBlockSize;
    numChannels = (int) spec.numChannels;

    gate.prepare (spec);
    gate.setRatio (10.0f);
    gate.setAttack (1.0f);
    gate.setRelease (100.0f);

    inputGain.prepare (spec);
    inputGain.setRampDurationSeconds (0.02);

    highPass.prepare (spec);
    sibilanceBand.prepare (spec);
    lowShelf.prepare (spec);
    lowMidPeak.prepare (spec);
    presencePeak.prepare (spec);
    airShelf.prepare (spec);
    exciterHighPass.prepare (spec);
    reverbLowCut.prepare (spec);
    reverbHighCut.prepare (spec);
    delayLowCut.prepare (spec);
    delayHighCut.prepare (spec);

    updateFixedCoefficients();

    // The detectors run on the mono sum, so one channel each.
    juce::dsp::ProcessSpec monoSpec { spec.sampleRate, spec.maximumBlockSize, 1 };

    for (int band = 0; band < numBands; ++band)
    {
        detector[(size_t) band].prepare (monoSpec);
        detector[(size_t) band].coefficients = detectorCoefficientsFor (band, sampleRate);
    }

    compressor.prepare (spec);
    parallelCompressor.prepare (spec);

    // New York compression: fixed and deliberately brutal. The blend knob,
    // not the ratio, is the control the user is given.
    parallelCompressor.setThreshold (-24.0f);
    parallelCompressor.setRatio (10.0f);
    parallelCompressor.setAttack (1.0f);
    parallelCompressor.setRelease (100.0f);

    chorus.prepare (spec);

    reverb.prepare (spec);

    delayLine.prepare (spec);
    delayLine.setMaximumDelayInSamples ((int) (sampleRate * 1.0) + 8);

    // Doubler: a crossfaded two-head fractional delay gives a true constant
    // detune. A modulated single-tap delay would only wobble around the
    // original pitch, which is a chorus, not a double-track.
    doublerWindow = sampleRate * 0.05;
    doublerBuffer.setSize (juce::jmax (2, numChannels),
                           (int) (sampleRate * 0.1) + (int) doublerWindow + 8, false, true, false);

    preDelayBuffer.setSize (juce::jmax (2, numChannels),
                            (int) (sampleRate * 0.25) + 8, false, true, false);

    scratchA.setSize (juce::jmax (2, numChannels), maxBlock, false, true, false);
    scratchB.setSize (juce::jmax (2, numChannels), maxBlock, false, true, false);
    scratchC.setSize (juce::jmax (2, numChannels), maxBlock, false, true, false);

    cachedReverbDecay = -1.0f;
    cachedReverbDamping = cachedReverbWidth = -999.0f;
    cachedReverbLowCut = cachedReverbHighCut = -1.0f;
    cachedReverbType = -1;
    cachedDelayTone = -999.0f;
    updateFilters (true);
    updateDelayFilters();

    reset();
}

void VocalChain::reset()
{
    gate.reset();
    inputGain.reset();
    highPass.reset();
    sibilanceBand.reset();
    lowShelf.reset();
    lowMidPeak.reset();
    presencePeak.reset();
    airShelf.reset();
    exciterHighPass.reset();
    reverbLowCut.reset();
    delayLowCut.reset();
    delayHighCut.reset();
    compressor.reset();
    parallelCompressor.reset();
    chorus.reset();
    reverb.reset();
    delayLine.reset();

    doublerBuffer.clear();
    preDelayBuffer.clear();
    scratchA.clear();
    scratchB.clear();
    scratchC.clear();

    doublerRead = 0.0;
    doublerWrite = 0;
    doublerOffset = 0.0;
    preDelayWrite = 0;
    delayFeedbackState[0] = delayFeedbackState[1] = 0.0f;
    duckEnvelope = 0.0f;
    deEsserEnvelope = 0.0f;
    reverbModPhase = 0.0f;
    delayWobblePhase = 0.0f;
    chorus.reset();
    autoGainSmoothed = 1.0f;
    gainReductionDb.store (0.0f);

    for (int band = 0; band < numBands; ++band)
    {
        detector[(size_t) band].reset();
        detectorFast[(size_t) band] = 0.0f;
        detectorSlow[(size_t) band] = 0.0f;
        bandExcess[(size_t) band].store (0.0f, std::memory_order_relaxed);
    }
}

// ---------------------------------------------------------------------------
void VocalChain::updateFixedCoefficients()
{
    // *state = *make...(), not state = make...().
    //
    // ProcessorDuplicator hands the one coefficient object it holds to each
    // of its mono filters when it is prepared. Replacing the pointer here
    // would leave every filter still pointing at the object it was given, so
    // the new coefficients would never take effect - which silences the
    // signal rather than filtering it, because the object the filters still
    // hold is the default-constructed one.
    *sibilanceBand.state = *Coefficients::makeBandPass (sampleRate, sibilanceCentreHz, sibilanceQ);
    *exciterHighPass.state = *Coefficients::makeHighPass (sampleRate, exciterCornerHz, 0.7071f);
    *reverbLowCut.state = *Coefficients::makeHighPass (sampleRate, reverbLowCutHz, 0.7071f);
    // The delay's band limits and the reverb's are no longer fixed: see
    // updateDelayFilters and updateReverb.
}

void VocalChain::updateFilters (bool force)
{
    updateHighPass (force);
    updateEqBands (force);
}

void VocalChain::updateHighPass (bool force)
{
    if (force || std::abs (params.highPassHz - cachedHighPass) > 0.01f)
    {
        cachedHighPass = params.highPassHz;
        *highPass.state = *Coefficients::makeHighPass (sampleRate, cachedHighPass, 0.7071f);
    }
}

void VocalChain::updateEqBands (bool force)
{
    // The EQ bands are built from appliedGain, not from the knobs: with a
    // Dynamic control up, the knob is the ceiling and appliedGain is what
    // the band is doing this block. The 0.05 dB deadband keeps a static
    // band from rebuilding its coefficients on detector noise.
    const auto rebuild = [this, force] (int band, float& cached) -> bool
    {
        const auto wanted = appliedGain[(size_t) band];

        if (! force && std::abs (wanted - cached) <= 0.05f)
            return false;

        cached = wanted;
        return true;
    };

    if (rebuild (Low, cachedBandGain[Low]))
        *lowShelf.state = *Coefficients::makeLowShelf (
            sampleRate, bandFrequency (Low), 0.7f, dbToGain (cachedBandGain[Low]));

    if (rebuild (LowMid, cachedBandGain[LowMid]))
        *lowMidPeak.state = *Coefficients::makePeakFilter (
            sampleRate, bandFrequency (LowMid), 1.0f, dbToGain (cachedBandGain[LowMid]));

    if (rebuild (Presence, cachedBandGain[Presence]))
        *presencePeak.state = *Coefficients::makePeakFilter (
            sampleRate, bandFrequency (Presence), 1.0f, dbToGain (cachedBandGain[Presence]));

    if (rebuild (Air, cachedBandGain[Air]))
        *airShelf.state = *Coefficients::makeHighShelf (
            sampleRate, bandFrequency (Air), 0.7f, dbToGain (cachedBandGain[Air]));
}

// ---------------------------------------------------------------------------
void VocalChain::updateDynamicGains (const juce::AudioBuffer<float>& buffer)
{
    const float knobs[numBands] = { params.lowGainDb, params.lowMidGainDb,
                                    params.presenceGainDb, params.airGainDb };
    const float amounts[numBands] = { params.dynLow, params.dynLowMid,
                                      params.dynPresence, params.dynAir };

    auto anyDynamic = false;

    for (const auto amount : amounts)
        anyDynamic = anyDynamic || amount > 0.5f;

    if (! anyDynamic)
    {
        // Nothing to detect, so nothing is spent detecting it. This is the
        // default state and the state every factory preset is in, so the
        // feature costs those users no CPU at all.
        for (int band = 0; band < numBands; ++band)
        {
            appliedGain[(size_t) band] = knobs[band];
            appliedGainDb[(size_t) band].store (knobs[band], std::memory_order_relaxed);
            bandExcess[(size_t) band].store (0.0f, std::memory_order_relaxed);
        }

        return;
    }

    const auto numSamples = buffer.getNumSamples();
    const auto channels = juce::jmax (1, buffer.getNumChannels());
    const auto scale = 1.0f / (float) channels;

    const auto fastAttack = coefficientFor (dynFastAttackMs, sampleRate);
    const auto fastRelease = coefficientFor (dynFastReleaseMs, sampleRate);
    const auto slowCoefficient = coefficientFor (dynSlowMs, sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        auto mono = 0.0f;

        for (int channel = 0; channel < channels; ++channel)
            mono += buffer.getSample (channel, i);

        mono *= scale;

        for (int band = 0; band < numBands; ++band)
        {
            if (amounts[band] <= 0.5f)
                continue;

            const auto magnitude = std::abs (detector[(size_t) band].processSample (mono));

            auto& fast = detectorFast[(size_t) band];
            auto& slow = detectorSlow[(size_t) band];

            const auto coefficient = magnitude > fast ? fastAttack : fastRelease;
            fast = magnitude + coefficient * (fast - magnitude);

            // The slow envelope follows the fast one, not the rectified
            // signal. Following the signal would make the two measure
            // different statistics - the fast one settles near a steady
            // tone's peak and a slow average settles at its mean, which for
            // a sine is 3.9 dB lower - so a band would sit a third of the
            // way into its range on a signal that never changes. Tracking
            // the fast envelope makes the ratio exactly 1 when nothing is
            // happening, which is what "above its own recent average" has
            // to mean.
            slow = fast + slowCoefficient * (slow - fast);
        }
    }

    for (int band = 0; band < numBands; ++band)
    {
        const auto knob = knobs[band];
        const auto amount = juce::jlimit (0.0f, 1.0f, amounts[band] * 0.01f);

        if (amount <= 0.005f)
        {
            appliedGain[(size_t) band] = knob;
            appliedGainDb[(size_t) band].store (knob, std::memory_order_relaxed);
            bandExcess[(size_t) band].store (0.0f, std::memory_order_relaxed);
            continue;
        }

        const auto fast = juce::jmax (1.0e-6f, detectorFast[(size_t) band]);
        const auto slow = juce::jmax (1.0e-6f, detectorSlow[(size_t) band]);

        const auto excessDb = juce::jlimit (0.0f, dynFullScaleDb,
                                            juce::Decibels::gainToDecibels (fast / slow));
        const auto excess = excessDb / dynFullScaleDb;

        // One rule covers both directions, because both mean the same
        // thing: let the band act on the loud moments and leave the rest
        // alone. A cut deepens as the band gets loud; a boost withdraws as
        // the band gets loud, so an air lift stops feeding sibilance and a
        // 350 Hz cut stops hollowing out the quiet lines.
        const auto shape = knob < 0.0f ? excess : 1.0f - excess;
        const auto applied = knob * ((1.0f - amount) + amount * shape);

        appliedGain[(size_t) band] = applied;
        appliedGainDb[(size_t) band].store (applied, std::memory_order_relaxed);
        bandExcess[(size_t) band].store (excess, std::memory_order_relaxed);
    }
}

void VocalChain::updateReverb()
{
    const auto type = (int) params.reverbType;

    if (std::abs (params.reverbLowCutHz - cachedReverbLowCut) > 0.5f)
    {
        cachedReverbLowCut = params.reverbLowCutHz;
        *reverbLowCut.state = *Coefficients::makeHighPass (
            sampleRate, juce::jlimit (20.0f, 1000.0f, cachedReverbLowCut), 0.7071f);
    }

    if (std::abs (params.reverbHighCutHz - cachedReverbHighCut) > 0.5f)
    {
        cachedReverbHighCut = params.reverbHighCutHz;
        *reverbHighCut.state = *Coefficients::makeLowPass (
            sampleRate,
            juce::jlimit (1000.0, sampleRate * 0.45, (double) cachedReverbHighCut), 0.7071f);
    }

    if (std::abs (params.reverbDecaySec - cachedReverbDecay) < 0.001f
        && type == cachedReverbType
        && std::abs (params.reverbDamping - cachedReverbDamping) < 0.1f
        && std::abs (params.reverbWidth - cachedReverbWidth) < 0.1f)
        return;

    cachedReverbDecay = params.reverbDecaySec;
    cachedReverbType = type;
    cachedReverbDamping = params.reverbDamping;
    cachedReverbWidth = params.reverbWidth;

    // Decay maps to room size across the range the brief gives.
    const auto decayNorm = juce::jlimit (0.0f, 1.0f, (params.reverbDecaySec - 0.3f) / 4.7f);

    juce::Reverb::Parameters p;
    p.dryLevel = 0.0f;       // the wet copy is mixed back by hand
    p.wetLevel = 1.0f;
    p.freezeMode = 0.0f;

    switch (params.reverbType)
    {
        case ReverbType::Hall:   // large, long, dark
            p.roomSize = juce::jmap (decayNorm, 0.55f, 0.95f);
            p.damping = 0.35f;
            p.width = 1.0f;
            break;

        case ReverbType::Plate:  // bright and dense
            p.roomSize = juce::jmap (decayNorm, 0.45f, 0.8f);
            p.damping = 0.10f;
            p.width = 0.9f;
            break;

        case ReverbType::Room:   // small, short, drier
            p.roomSize = juce::jmap (decayNorm, 0.2f, 0.5f);
            p.damping = 0.55f;
            p.width = 0.7f;
            break;

        case ReverbType::Spring: // see the note in README: an approximation
            p.roomSize = juce::jmap (decayNorm, 0.2f, 0.45f);
            p.damping = 0.15f;
            p.width = 0.5f;
            break;
    }

    // Damping and Width are offsets from whatever the type chose, not
    // absolute values, so leaving them at zero keeps every type exactly as
    // it was and a plate stays brighter than a hall at the same setting.
    p.damping = juce::jlimit (0.0f, 1.0f, p.damping + params.reverbDamping * 0.005f);
    p.width = juce::jlimit (0.0f, 1.0f, p.width + params.reverbWidth * 0.005f);

    reverb.setParameters (p);
}

void VocalChain::updateDelayFilters()
{
    if (std::abs (params.delayTone - cachedDelayTone) < 0.1f)
        return;

    cachedDelayTone = params.delayTone;

    // One knob tilts both ends in opposite directions: left is a telephone
    // in the next room, right is a repeat that still has air on it. Zero is
    // the 400 Hz / 6 kHz pair the delay has always used.
    const auto tilt = juce::jlimit (-1.0f, 1.0f, cachedDelayTone * 0.01f);
    const auto lowHz = delayLowCutHz * std::pow (2.0f, -tilt);
    const auto highHz = delayHighCutHz * std::pow (2.0f, tilt * 1.4f);

    *delayLowCut.state = *Coefficients::makeHighPass (
        sampleRate, juce::jlimit (60.0f, 2000.0f, lowHz), 0.7071f);
    *delayHighCut.state = *Coefficients::makeLowPass (
        sampleRate, juce::jlimit (1000.0, sampleRate * 0.45, (double) highHz), 0.7071f);
}

void VocalChain::eqMagnitudesDb (const float* frequencies, float* magnitudesDb, int count,
                                 double sampleRate, const EqSettings& eq)
{
    const Coefficients::Ptr bands[] = {
        Coefficients::makeHighPass (sampleRate, juce::jmax (10.0f, eq.highPassHz), 0.7071f),
        Coefficients::makeLowShelf (sampleRate, bandFrequency (Low), 0.7f, dbToGain (eq.lowGainDb)),
        Coefficients::makePeakFilter (sampleRate, bandFrequency (LowMid), 1.0f, dbToGain (eq.lowMidGainDb)),
        Coefficients::makePeakFilter (sampleRate, bandFrequency (Presence), 1.0f, dbToGain (eq.presenceGainDb)),
        Coefficients::makeHighShelf (sampleRate, bandFrequency (Air), 0.7f, dbToGain (eq.airGainDb))
    };

    for (int i = 0; i < count; ++i)
    {
        auto magnitude = 1.0;

        for (const auto& band : bands)
            if (band != nullptr)
                magnitude *= band->getMagnitudeForFrequency (frequencies[i], sampleRate);

        magnitudesDb[i] = (float) juce::Decibels::gainToDecibels (magnitude, -36.0);
    }
}

float VocalChain::eqMagnitudeDb (float frequency, double sampleRate, const EqSettings& eq)
{
    float result = 0.0f;
    eqMagnitudesDb (&frequency, &result, 1, sampleRate, eq);
    return result;
}

// ---------------------------------------------------------------------------
void VocalChain::processGate (juce::AudioBuffer<float>& buffer)
{
    gate.setThreshold (params.gateThresholdDb);

    juce::dsp::AudioBlock<float> block (buffer);
    gate.process (juce::dsp::ProcessContextReplacing<float> (block));
}

// ---------------------------------------------------------------------------
// Stage 2: auto gain, then input gain
// ---------------------------------------------------------------------------
void VocalChain::processAutoGain (juce::AudioBuffer<float>& buffer)
{
    if (! params.autoGain)
    {
        autoGainSmoothed = 1.0f;
        return;
    }

    const auto rms = juce::jmax (1.0e-6f, buffer.getRMSLevel (0, 0, buffer.getNumSamples()));
    const auto wanted = juce::jlimit (0.25f, 4.0f, dbToGain (autoGainTargetDb) / rms);

    // Deliberately slow: a rider that reacts within a syllable is a
    // compressor, and there is already one of those downstream.
    const auto coefficient = coefficientFor (1500.0f, sampleRate / juce::jmax (1, buffer.getNumSamples()));
    autoGainSmoothed = wanted + coefficient * (autoGainSmoothed - wanted);

    buffer.applyGain (autoGainSmoothed);
}

// ---------------------------------------------------------------------------
// Stage 4: split-band de-esser
// ---------------------------------------------------------------------------
void VocalChain::processDeEsser (juce::AudioBuffer<float>& buffer)
{
    if (params.deesserAmount < 0.5f)
        return;

    const auto numSamples = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();

    // Work on a band-passed copy, reduce only that, and subtract the excess
    // from the full signal. The rest of the vocal is untouched, which is the
    // difference between a de-esser and a dull vocal.
    for (int channel = 0; channel < channels; ++channel)
        scratchA.copyFrom (channel, 0, buffer, channel, 0, numSamples);

    juce::dsp::AudioBlock<float> sibBlock (scratchA.getArrayOfWritePointers(),
                                           (size_t) channels, (size_t) numSamples);
    sibilanceBand.process (juce::dsp::ProcessContextReplacing<float> (sibBlock));

    const auto amount = params.deesserAmount * 0.01f;
    const auto thresholdDb = juce::jmap (amount, -12.0f, -36.0f);
    const auto threshold = dbToGain (thresholdDb);
    const auto attack = coefficientFor (1.0f, sampleRate);
    const auto release = coefficientFor (60.0f, sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        auto peak = 0.0f;

        for (int channel = 0; channel < channels; ++channel)
            peak = juce::jmax (peak, std::abs (scratchA.getSample (channel, i)));

        const auto coefficient = peak > deEsserEnvelope ? attack : release;
        deEsserEnvelope = peak + coefficient * (deEsserEnvelope - peak);

        auto reduction = 1.0f;

        if (deEsserEnvelope > threshold)
        {
            // 4:1 above the threshold, which is firm without lisping.
            const auto overDb = juce::Decibels::gainToDecibels (deEsserEnvelope / threshold);
            reduction = dbToGain (-overDb * 0.75f);
        }

        for (int channel = 0; channel < channels; ++channel)
        {
            const auto band = scratchA.getSample (channel, i);
            buffer.setSample (channel, i, buffer.getSample (channel, i) - band * (1.0f - reduction));
        }
    }
}

// ---------------------------------------------------------------------------
// Stages 6 and 7: serial compressor, then the parallel blend
// ---------------------------------------------------------------------------
void VocalChain::processCompressors (juce::AudioBuffer<float>& buffer)
{
    const auto numSamples = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();

    const auto inputPeak = buffer.getMagnitude (0, numSamples);

    // Keep a clean copy for the parallel path before the serial comp runs.
    for (int channel = 0; channel < channels; ++channel)
        scratchB.copyFrom (channel, 0, buffer, channel, 0, numSamples);

    compressor.setThreshold (params.compThresholdDb);
    compressor.setRatio (juce::jmax (1.0f, params.compRatio));
    compressor.setAttack (params.compAttackMs);
    compressor.setRelease (params.compReleaseMs);

    juce::dsp::AudioBlock<float> block (buffer);
    compressor.process (juce::dsp::ProcessContextReplacing<float> (block));

    const auto outputPeak = buffer.getMagnitude (0, numSamples);

    if (inputPeak > 1.0e-5f)
    {
        const auto reduction = juce::Decibels::gainToDecibels (outputPeak / inputPeak);
        const auto previous = gainReductionDb.load (std::memory_order_relaxed);

        // Fast to show reduction, slow to release, so the meter is readable.
        gainReductionDb.store (reduction < previous ? reduction
                                                    : previous + (reduction - previous) * 0.2f,
                               std::memory_order_relaxed);
    }

    const auto mix = params.parallelCompMix * 0.01f;

    if (mix < 0.001f)
        return;

    juce::dsp::AudioBlock<float> parallelBlock (scratchB.getArrayOfWritePointers(),
                                                (size_t) channels, (size_t) numSamples);
    parallelCompressor.process (juce::dsp::ProcessContextReplacing<float> (parallelBlock));

    for (int channel = 0; channel < channels; ++channel)
        buffer.addFrom (channel, 0, scratchB, channel, 0, numSamples, mix);
}

// ---------------------------------------------------------------------------
// Stage 8: saturation
// ---------------------------------------------------------------------------
void VocalChain::processSaturation (juce::AudioBuffer<float>& buffer)
{
    const auto amount = params.saturation * 0.01f;

    if (amount < 0.001f)
        return;

    // The brief's curve is tanh(x * drive) / tanh(drive). Taken literally it
    // is not unity at zero saturation - its small-signal gain is
    // drive/tanh(drive), about +2.4 dB at drive 1 - so it is blended by
    // amount instead. At 0 % the signal is untouched and at 100 % the curve
    // is exactly as specified.
    const auto drive = 1.0f + amount * 3.0f;
    const auto normalise = 1.0f / std::tanh (drive);

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        auto* data = buffer.getWritePointer (channel);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const auto shaped = std::tanh (data[i] * drive) * normalise;
            data[i] = data[i] + amount * (shaped - data[i]);
        }
    }
}

// ---------------------------------------------------------------------------
// Stage 9: air exciter
// ---------------------------------------------------------------------------
void VocalChain::processExciter (juce::AudioBuffer<float>& buffer)
{
    const auto amount = params.exciterAmount * 0.01f;

    if (amount < 0.001f)
        return;

    const auto numSamples = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();

    for (int channel = 0; channel < channels; ++channel)
        scratchA.copyFrom (channel, 0, buffer, channel, 0, numSamples);

    juce::dsp::AudioBlock<float> topBlock (scratchA.getArrayOfWritePointers(),
                                           (size_t) channels, (size_t) numSamples);
    exciterHighPass.process (juce::dsp::ProcessContextReplacing<float> (topBlock));

    // Harmonics generated from the top band only. An EQ boost lifts what is
    // already there; this makes something that was not.
    for (int channel = 0; channel < channels; ++channel)
    {
        auto* top = scratchA.getWritePointer (channel);
        auto* out = buffer.getWritePointer (channel);

        for (int i = 0; i < numSamples; ++i)
            out[i] += amount * 0.6f * std::tanh (top[i] * 4.0f);
    }
}
// ---------------------------------------------------------------------------
// Stage 12: doubler
// ---------------------------------------------------------------------------
void VocalChain::processDoubler (juce::AudioBuffer<float>& buffer)
{
    const auto mix = params.doublingMix * 0.01f;

    if (mix < 0.001f)
        return;

    const auto numSamples = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();
    const auto ringLength = doublerBuffer.getNumSamples();
    const auto baseDelay = juce::jlimit (0.0, 40.0, (double) params.doublingDelayMs) * sampleRate * 0.001;
    const auto cents = juce::jlimit (0.0, 30.0, (double) params.doublingDetuneCents);

    // One side up by the detune, the other down: two takes that drift apart
    // and never phase-lock, which is what a real double-track does.
    const double ratios[2] = { std::pow (2.0, cents / 1200.0), std::pow (2.0, -cents / 1200.0) };
    const double extraDelay[2] = { 0.0, sampleRate * 0.004 };   // 4 ms apart
    double* offsets[2] = { &doublerOffset, &doublerRead };

    const auto readHead = [this, ringLength] (int channel, double delaySamples) -> float
    {
        auto position = (double) doublerWrite - delaySamples;

        while (position < 0.0)
            position += (double) ringLength;

        const auto index = (int) position;
        const auto fraction = (float) (position - (double) index);
        const auto* data = doublerBuffer.getReadPointer (channel);

        const auto a = data[index % ringLength];
        const auto b = data[(index + 1) % ringLength];

        return a + fraction * (b - a);
    };

    for (int i = 0; i < numSamples; ++i)
    {
        for (int channel = 0; channel < juce::jmin (channels, doublerBuffer.getNumChannels()); ++channel)
            doublerBuffer.setSample (channel, doublerWrite, buffer.getSample (channel, i));

        for (int side = 0; side < juce::jmin (2, channels); ++side)
        {
            auto& offset = *offsets[side];

            // Two heads half a window apart, Hann-crossfaded, so each head's
            // gain is zero exactly where its read position wraps.
            auto headA = offset;
            auto headB = offset + doublerWindow * 0.5;

            if (headB >= doublerWindow)
                headB -= doublerWindow;

            const auto tA = (float) (headA / doublerWindow);
            const auto tB = (float) (headB / doublerWindow);
            const auto gA = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * tA);
            const auto gB = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * tB);

            const auto source = juce::jmin (side, doublerBuffer.getNumChannels() - 1);
            const auto doubled = gA * readHead (source, baseDelay + extraDelay[side] + headA)
                               + gB * readHead (source, baseDelay + extraDelay[side] + headB);

            buffer.setSample (side, i, buffer.getSample (side, i) + mix * doubled);

            offset += (1.0 - ratios[side]);

            while (offset < 0.0)
                offset += doublerWindow;
            while (offset >= doublerWindow)
                offset -= doublerWindow;
        }

        if (++doublerWrite >= ringLength)
            doublerWrite = 0;
    }
}

// ---------------------------------------------------------------------------
// Shared duck envelope
// ---------------------------------------------------------------------------
float VocalChain::duckGainFor (const juce::AudioBuffer<float>& dry)
{
    const auto peak = dry.getMagnitude (0, dry.getNumSamples());
    const auto attack = coefficientFor (10.0f, sampleRate / juce::jmax (1, dry.getNumSamples()));
    const auto release = coefficientFor (250.0f, sampleRate / juce::jmax (1, dry.getNumSamples()));
    const auto coefficient = peak > duckEnvelope ? attack : release;

    duckEnvelope = peak + coefficient * (duckEnvelope - peak);

    const auto normalised = juce::jlimit (0.0f, 1.0f, duckEnvelope * 4.0f);

    // The knob is in per cent of a 12 dB range, so its default of 25 lands
    // on the 3 dB the chain has always ducked by.
    const auto floorGain = dbToGain (-juce::jlimit (0.0f, 100.0f, params.effectDuck) * 0.12f);

    return 1.0f - (1.0f - floorGain) * normalised;
}

// ---------------------------------------------------------------------------
// Stage 13: reverb
// ---------------------------------------------------------------------------
void VocalChain::processReverb (juce::AudioBuffer<float>& buffer)
{
    const auto mix = params.reverbMix * 0.01f;

    if (mix < 0.001f)
        return;

    updateReverb();

    const auto numSamples = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();
    const auto duck = duckGainFor (buffer);

    // Pre-delay: the wet send is delayed, not the dry, so the word lands
    // before the room does.
    const auto preDelaySamples = juce::jlimit (0, preDelayBuffer.getNumSamples() - 1,
                                               (int) (params.reverbPreDelayMs * 0.001 * sampleRate));
    const auto ringLength = preDelayBuffer.getNumSamples();

    // Modulation moves the reverb's input a fraction of a millisecond back
    // and forth, which detunes each reflection slightly against the last
    // and turns a static tail into one that breathes. Done on the way in
    // rather than on the tail, so it costs one interpolated read.
    const auto modulation = juce::jlimit (0.0f, 1.0f, params.reverbModulation * 0.01f);
    const auto modDepth = modulation * 0.0025 * sampleRate;
    const auto modStep = (float) (0.37 / sampleRate);

    for (int i = 0; i < numSamples; ++i)
    {
        reverbModPhase += modStep;

        if (reverbModPhase >= 1.0f)
            reverbModPhase -= 1.0f;

        const auto offset = modDepth
                            * (1.0 + std::sin (juce::MathConstants<double>::twoPi
                                               * (double) reverbModPhase));

        auto readPosition = (double) preDelayWrite - (double) preDelaySamples - offset;

        while (readPosition < 0.0)
            readPosition += (double) ringLength;

        const auto readIndex = (int) readPosition % ringLength;
        const auto nextIndex = (readIndex + 1) % ringLength;
        const auto fraction = (float) (readPosition - std::floor (readPosition));

        for (int channel = 0; channel < juce::jmin (channels, preDelayBuffer.getNumChannels()); ++channel)
        {
            const auto a = preDelayBuffer.getSample (channel, readIndex);
            const auto b = preDelayBuffer.getSample (channel, nextIndex);

            scratchC.setSample (channel, i, a + fraction * (b - a));
            preDelayBuffer.setSample (channel, preDelayWrite, buffer.getSample (channel, i));
        }

        if (++preDelayWrite >= ringLength)
            preDelayWrite = 0;
    }

    juce::dsp::AudioBlock<float> wetBlock (scratchC.getArrayOfWritePointers(),
                                           (size_t) channels, (size_t) numSamples);
    reverb.process (juce::dsp::ProcessContextReplacing<float> (wetBlock));

    // Band limits on the wet only: a reverb that keeps the bottom of a
    // voice turns to mud, and one that keeps all the top hisses.
    reverbLowCut.process (juce::dsp::ProcessContextReplacing<float> (wetBlock));
    reverbHighCut.process (juce::dsp::ProcessContextReplacing<float> (wetBlock));

    const auto wetGain = mix * 0.6f * duck;

    for (int channel = 0; channel < channels; ++channel)
        buffer.addFrom (channel, 0, scratchC, juce::jmin (channel, scratchC.getNumChannels() - 1),
                        0, numSamples, wetGain);
}

// ---------------------------------------------------------------------------
// Stage 14: tempo-synced delay
// ---------------------------------------------------------------------------
void VocalChain::processDelay (juce::AudioBuffer<float>& buffer)
{
    const auto mix = params.delayMix * 0.01f;

    if (mix < 0.001f)
        return;

    updateDelayFilters();

    const auto numSamples = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();
    const auto bpm = params.bpm > 1.0 ? params.bpm : 120.0;
    const auto beatSeconds = 60.0 / bpm;
    const auto beats = beatsPerRepeat (params.delayDivision);

    // Free runs off the millisecond control; everything else off the host
    // tempo. The right side carries the chosen division and, in ping-pong,
    // the left sits two thirds of it earlier - which turns a dotted eighth
    // into a straight eighth, the pairing the delay has always used.
    const auto baseSeconds = beats > 0.0 ? beatSeconds * beats
                                         : (double) params.delayTimeMs * 0.001;

    const auto pingPong = params.delayRouting == DelayRouting::PingPong
                          || (params.delayRouting == DelayRouting::Auto && params.width > 50.0f);

    const auto leftSeconds = pingPong ? baseSeconds * (2.0 / 3.0) : baseSeconds;
    const auto rightSeconds = baseSeconds;

    const auto maxSamples = (double) delayLine.getMaximumDelayInSamples() - 8.0;
    const double delaySamples[2] = {
        juce::jlimit (1.0, maxSamples, leftSeconds * sampleRate),
        juce::jlimit (1.0, maxSamples, rightSeconds * sampleRate)
    };

    const auto feedback = juce::jmin (maxDelayFeedback, params.delayFeedback * 0.01f);
    const auto duck = duckGainFor (buffer);

    // Tape flutter: two slow sines well off each other's harmonics, so the
    // wobble never settles into a pitch of its own. Up to about 3 ms, which
    // is a few cents on a repeat and nothing at all on the first one.
    const auto wobble = juce::jlimit (0.0f, 1.0f, params.delayWobble * 0.01f);
    const auto wobbleDepth = wobble * 0.003 * sampleRate;
    const auto wobbleStep = (float) (1.0 / sampleRate);

    const auto drive = juce::jlimit (0.0f, 1.0f, params.delayDrive * 0.01f);
    const auto driveGain = 1.0f + drive * 5.0f;
    const auto driveNormalise = drive > 0.001f ? 1.0f / std::tanh (driveGain) : 1.0f;

    for (int channel = 0; channel < channels; ++channel)
        scratchA.clear (channel, 0, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        delayWobblePhase += wobbleStep;

        if (delayWobblePhase >= 1000.0f)
            delayWobblePhase -= 1000.0f;

        const auto flutter = wobbleDepth
                             * (0.6 * std::sin (juce::MathConstants<double>::twoPi * 0.71
                                                * (double) delayWobblePhase)
                                + 0.4 * std::sin (juce::MathConstants<double>::twoPi * 1.37
                                                  * (double) delayWobblePhase));

        float taps[2] = { 0.0f, 0.0f };

        for (int channel = 0; channel < juce::jmin (2, channels); ++channel)
        {
            const auto wanted = juce::jlimit (1.0, maxSamples, delaySamples[channel] + flutter);
            taps[channel] = delayLine.popSample (channel, (float) wanted, true);
        }

        for (int channel = 0; channel < juce::jmin (2, channels); ++channel)
        {
            // Ping-pong crosses the feedback between the two sides.
            auto source = (pingPong && channels > 1) ? taps[1 - channel] : taps[channel];

            // Saturation inside the loop, so each pass through is dirtier
            // than the last rather than the whole delay being distorted
            // once on the way in.
            if (drive > 0.001f)
                source = std::tanh (source * driveGain) * driveNormalise;

            const auto input = buffer.getSample (channel, i) + source * feedback;

            delayLine.pushSample (channel, input);
            scratchA.setSample (channel, i, taps[channel]);
        }
    }

    juce::dsp::AudioBlock<float> tapBlock (scratchA.getArrayOfWritePointers(),
                                           (size_t) channels, (size_t) numSamples);
    delayLowCut.process (juce::dsp::ProcessContextReplacing<float> (tapBlock));
    delayHighCut.process (juce::dsp::ProcessContextReplacing<float> (tapBlock));

    for (int channel = 0; channel < channels; ++channel)
        buffer.addFrom (channel, 0, scratchA, channel, 0, numSamples, mix * duck);
}

// ---------------------------------------------------------------------------
void VocalChain::processWidth (juce::AudioBuffer<float>& buffer)
{
    if (buffer.getNumChannels() < 2)
        return;

    const auto amount = params.width * 0.01f;
    const auto sideGain = 1.0f + amount * 1.5f;

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (1);

    // A centred dry vocal has no side content, so widening cannot move it.
    // What widens is the reverb, delay and doubler already mixed in.
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const auto mid = 0.5f * (left[i] + right[i]);
        const auto side = 0.5f * (left[i] - right[i]) * sideGain;

        left[i] = mid + side;
        right[i] = mid - side;
    }
}

// ---------------------------------------------------------------------------
// Stage 16: output gain and the soft ceiling
// ---------------------------------------------------------------------------
void VocalChain::processOutput (juce::AudioBuffer<float>& buffer)
{
    const auto gain = dbToGain (params.outputGainDb);
    const auto ceiling = juce::jmax (0.02f, dbToGain (params.limiterCeilingDb));

    // The curve is flat up to a knee 3 dB below the ceiling and soft above
    // it. A plain ceiling * tanh (x / ceiling) would have been simpler, but
    // it distorts everywhere: at a -1 dB ceiling and a -12 dB signal its
    // third harmonic is about -31 dB, which is audible on a sustained note
    // and showed up as 2.6 % THD when this was measured. Below the knee the
    // signal is now returned bit for bit.
    const auto knee = ceiling * 0.708f;          // -3 dB relative to the ceiling
    const auto range = ceiling - knee;

    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        auto* data = buffer.getWritePointer (channel);

        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const auto scaled = data[i] * gain;
            const auto magnitude = std::abs (scaled);

            if (magnitude <= knee)
            {
                data[i] = scaled;
                continue;
            }

            // tanh of the excess, scaled by the remaining headroom: the
            // derivative is 1 at the knee, so there is no corner, and the
            // result approaches the ceiling without ever reaching it.
            const auto excess = (magnitude - knee) / range;
            const auto limited = knee + range * std::tanh (excess);

            data[i] = scaled < 0.0f ? -limited : limited;
        }
    }
}

// ---------------------------------------------------------------------------
void VocalChain::processPreTune (juce::AudioBuffer<float>& buffer)
{
    juce::dsp::AudioBlock<float> block (buffer);

    // The high pass is rebuilt before it runs; the EQ bands are rebuilt
    // further down, after their detectors have seen the signal that is
    // about to reach them.
    processGate (buffer);                                                       // 1
    processAutoGain (buffer);                                                   // 2a

    inputGain.setGainDecibels (params.inputGainDb);                             // 2b
    inputGain.process (juce::dsp::ProcessContextReplacing<float> (block));

    updateHighPass();
    highPass.process (juce::dsp::ProcessContextReplacing<float> (block));       // 3
    processDeEsser (buffer);                                                    // 4

    updateDynamicGains (buffer);                                                // 5a
    updateEqBands();                                                            // 5b

    lowShelf.process (juce::dsp::ProcessContextReplacing<float> (block));       // 5c
    lowMidPeak.process (juce::dsp::ProcessContextReplacing<float> (block));
    presencePeak.process (juce::dsp::ProcessContextReplacing<float> (block));
    airShelf.process (juce::dsp::ProcessContextReplacing<float> (block));

    // Tapped here, not at the output: the analyser sits behind the EQ curve,
    // so it should show what the curve has just done, without the
    // compressor, saturation and reverb that come after it redrawing the
    // picture.
    if (spectrumTap != nullptr)
        spectrumTap->push (buffer);

    processCompressors (buffer);                                                // 6, 7
    processSaturation (buffer);                                                 // 8
    processExciter (buffer);                                                    // 9
}

void VocalChain::processPostTune (juce::AudioBuffer<float>& buffer)
{
    const auto chorusMix = params.chorusMix * 0.01f;

    if (chorusMix > 0.001f)                                                     // 11
    {
        chorus.setRate (params.chorusRateHz);
        chorus.setDepth (params.chorusDepth);
        chorus.setVoices (params.chorusVoices);
        chorus.setFeedback (params.chorusFeedback);
        chorus.setSpread (params.chorusSpread);
        chorus.setLowCut (params.chorusLowCutHz);

        chorus.process (buffer, scratchB);

        for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
            buffer.addFrom (channel, 0, scratchB,
                            juce::jmin (channel, scratchB.getNumChannels() - 1),
                            0, buffer.getNumSamples(), chorusMix);
    }

    processDoubler (buffer);                                                    // 12
    processReverb (buffer);                                                     // 13
    processDelay (buffer);                                                      // 14
    processWidth (buffer);                                                      // 15
    processOutput (buffer);                                                     // 16
}
} // namespace KVL
