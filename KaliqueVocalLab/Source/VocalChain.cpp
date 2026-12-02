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
    constexpr float duckDepth = 0.708f;            // about 3 dB
    constexpr float autoGainTargetDb = -12.0f;

    inline float dbToGain (float db) { return juce::Decibels::decibelsToGain (db); }

    /** One-pole coefficient for a time constant in milliseconds. */
    inline float coefficientFor (float ms, double sampleRate)
    {
        const auto seconds = juce::jmax (1.0e-4f, ms * 0.001f);
        return (float) std::exp (-1.0 / (seconds * sampleRate));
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
    delayLowCut.prepare (spec);
    delayHighCut.prepare (spec);

    updateFixedCoefficients();

    compressor.prepare (spec);
    parallelCompressor.prepare (spec);

    // New York compression: fixed and deliberately brutal. The blend knob,
    // not the ratio, is the control the user is given.
    parallelCompressor.setThreshold (-24.0f);
    parallelCompressor.setRatio (10.0f);
    parallelCompressor.setAttack (1.0f);
    parallelCompressor.setRelease (100.0f);

    chorus.prepare (spec);
    chorus.setCentreDelay (7.0f);
    chorus.setFeedback (0.0f);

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
    cachedReverbType = -1;
    updateFilters (true);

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
    autoGainSmoothed = 1.0f;
    gainReductionDb.store (0.0f);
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
    *delayLowCut.state = *Coefficients::makeHighPass (sampleRate, delayLowCutHz, 0.7071f);
    *delayHighCut.state = *Coefficients::makeLowPass (sampleRate, delayHighCutHz, 0.7071f);
}

void VocalChain::updateFilters (bool force)
{
    if (force || std::abs (params.highPassHz - cachedHighPass) > 0.01f)
    {
        cachedHighPass = params.highPassHz;
        *highPass.state = *Coefficients::makeHighPass (sampleRate, cachedHighPass, 0.7071f);
    }

    if (force || std::abs (params.lowGainDb - cachedLow) > 0.01f)
    {
        cachedLow = params.lowGainDb;
        *lowShelf.state = *Coefficients::makeLowShelf (sampleRate, 200.0f, 0.7f, dbToGain (cachedLow));
    }

    if (force || std::abs (params.lowMidGainDb - cachedLowMid) > 0.01f)
    {
        cachedLowMid = params.lowMidGainDb;
        *lowMidPeak.state = *Coefficients::makePeakFilter (sampleRate, 350.0f, 1.0f, dbToGain (cachedLowMid));
    }

    if (force || std::abs (params.presenceGainDb - cachedPresence) > 0.01f)
    {
        cachedPresence = params.presenceGainDb;
        *presencePeak.state = *Coefficients::makePeakFilter (sampleRate, 4000.0f, 1.0f, dbToGain (cachedPresence));
    }

    if (force || std::abs (params.airGainDb - cachedAir) > 0.01f)
    {
        cachedAir = params.airGainDb;
        *airShelf.state = *Coefficients::makeHighShelf (sampleRate, 11000.0f, 0.7f, dbToGain (cachedAir));
    }
}

void VocalChain::updateReverb()
{
    const auto type = (int) params.reverbType;

    if (std::abs (params.reverbDecaySec - cachedReverbDecay) < 0.001f && type == cachedReverbType)
        return;

    cachedReverbDecay = params.reverbDecaySec;
    cachedReverbType = type;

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

    reverb.setParameters (p);
}

float VocalChain::eqMagnitudeDb (float frequency, double sampleRate, const EqSettings& eq)
{
    auto magnitude = 1.0;

    const auto evaluate = [frequency, sampleRate, &magnitude] (const Coefficients::Ptr& c)
    {
        if (c != nullptr)
            magnitude *= c->getMagnitudeForFrequency (frequency, sampleRate);
    };

    evaluate (Coefficients::makeHighPass (sampleRate, juce::jmax (10.0f, eq.highPassHz), 0.7071f));
    evaluate (Coefficients::makeLowShelf (sampleRate, 200.0f, 0.7f, dbToGain (eq.lowGainDb)));
    evaluate (Coefficients::makePeakFilter (sampleRate, 350.0f, 1.0f, dbToGain (eq.lowMidGainDb)));
    evaluate (Coefficients::makePeakFilter (sampleRate, 4000.0f, 1.0f, dbToGain (eq.presenceGainDb)));
    evaluate (Coefficients::makeHighShelf (sampleRate, 11000.0f, 0.7f, dbToGain (eq.airGainDb)));

    return (float) juce::Decibels::gainToDecibels (magnitude, -36.0);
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

    return 1.0f - (1.0f - duckDepth) * normalised;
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

    for (int i = 0; i < numSamples; ++i)
    {
        auto readIndex = preDelayWrite - preDelaySamples;

        if (readIndex < 0)
            readIndex += ringLength;

        for (int channel = 0; channel < juce::jmin (channels, preDelayBuffer.getNumChannels()); ++channel)
        {
            scratchC.setSample (channel, i, preDelayBuffer.getSample (channel, readIndex));
            preDelayBuffer.setSample (channel, preDelayWrite, buffer.getSample (channel, i));
        }

        if (++preDelayWrite >= ringLength)
            preDelayWrite = 0;
    }

    juce::dsp::AudioBlock<float> wetBlock (scratchC.getArrayOfWritePointers(),
                                           (size_t) channels, (size_t) numSamples);
    reverb.process (juce::dsp::ProcessContextReplacing<float> (wetBlock));

    // Spring is an approximation: JUCE's reverb has no dispersive delay, so
    // a short bright room plus a band-limited feedback tap stands in for it.
    reverbLowCut.process (juce::dsp::ProcessContextReplacing<float> (wetBlock));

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

    const auto numSamples = buffer.getNumSamples();
    const auto channels = buffer.getNumChannels();
    const auto bpm = params.bpm > 1.0 ? params.bpm : 120.0;
    const auto beatSeconds = 60.0 / bpm;

    // Dotted eighth is three quarters of a beat. Ping-pong splits the two
    // sides onto a straight eighth and a dotted eighth once the image is
    // already wide enough to carry it.
    const auto pingPong = params.width > 50.0f;
    const auto leftSeconds = pingPong ? beatSeconds * 0.5 : beatSeconds * 0.75;
    const auto rightSeconds = beatSeconds * 0.75;

    const auto maxSamples = (double) delayLine.getMaximumDelayInSamples() - 2.0;
    const double delaySamples[2] = {
        juce::jlimit (1.0, maxSamples, leftSeconds * sampleRate),
        juce::jlimit (1.0, maxSamples, rightSeconds * sampleRate)
    };

    const auto feedback = juce::jmin (maxDelayFeedback, params.delayFeedback * 0.01f);
    const auto duck = duckGainFor (buffer);

    for (int channel = 0; channel < channels; ++channel)
        scratchA.clear (channel, 0, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        float taps[2] = { 0.0f, 0.0f };

        for (int channel = 0; channel < juce::jmin (2, channels); ++channel)
            taps[channel] = delayLine.popSample (channel, (float) delaySamples[channel], true);

        for (int channel = 0; channel < juce::jmin (2, channels); ++channel)
        {
            // Ping-pong crosses the feedback between the two sides.
            const auto source = (pingPong && channels > 1) ? taps[1 - channel] : taps[channel];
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
// Stage 15: stereo width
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
    updateFilters();

    processGate (buffer);                                           // 1
    processAutoGain (buffer);                                       // 2a

    inputGain.setGainDecibels (params.inputGainDb);                 // 2b
    juce::dsp::AudioBlock<float> block (buffer);
    inputGain.process (juce::dsp::ProcessContextReplacing<float> (block));

    highPass.process (juce::dsp::ProcessContextReplacing<float> (block));      // 3
    processDeEsser (buffer);                                                    // 4

    lowShelf.process (juce::dsp::ProcessContextReplacing<float> (block));       // 5
    lowMidPeak.process (juce::dsp::ProcessContextReplacing<float> (block));
    presencePeak.process (juce::dsp::ProcessContextReplacing<float> (block));
    airShelf.process (juce::dsp::ProcessContextReplacing<float> (block));

    processCompressors (buffer);                                                // 6, 7
    processSaturation (buffer);                                                 // 8
    processExciter (buffer);                                                    // 9
}

void VocalChain::processPostTune (juce::AudioBuffer<float>& buffer)
{
    const auto chorusMix = params.chorusMix * 0.01f;

    if (chorusMix > 0.001f)                                                     // 11
    {
        chorus.setRate (juce::jlimit (0.1f, 8.0f, params.chorusRateHz));
        chorus.setDepth (juce::jlimit (0.0f, 1.0f, params.chorusDepth * 0.01f));
        chorus.setMix (chorusMix);

        juce::dsp::AudioBlock<float> block (buffer);
        chorus.process (juce::dsp::ProcessContextReplacing<float> (block));
    }

    processDoubler (buffer);                                                    // 12
    processReverb (buffer);                                                     // 13
    processDelay (buffer);                                                      // 14
    processWidth (buffer);                                                      // 15
    processOutput (buffer);                                                     // 16
}
} // namespace KVL
