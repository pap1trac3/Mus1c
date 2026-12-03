#include "PitchCorrector.h"

#include "rubberband/RubberBandStretcher.h"

#include <cmath>
#include <cstring>

namespace KVL
{
namespace
{
    constexpr float antiAliasHz = 2000.0f;
    constexpr float maxCorrectionSemitones = 12.0f;
    constexpr float engagementRampPerBlock = 0.08f;
}

PitchCorrector::PitchCorrector() = default;
PitchCorrector::~PitchCorrector() = default;

juce::Array<int> PitchCorrector::scaleDegrees (Scale s)
{
    switch (s)
    {
        case Scale::Major:            return { 0, 2, 4, 5, 7, 9, 11 };
        case Scale::Minor:            return { 0, 2, 3, 5, 7, 8, 10 };
        case Scale::Chromatic:        return { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 };
        case Scale::MajorPentatonic:  return { 0, 2, 4, 7, 9 };
        case Scale::MinorPentatonic:  return { 0, 3, 5, 7, 10 };
    }

    return { 0, 2, 3, 5, 7, 8, 10 };
}

juce::StringArray PitchCorrector::keyNames()
{
    return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
}

juce::StringArray PitchCorrector::scaleNames()
{
    return { "Major", "Minor", "Chromatic", "Major Pentatonic", "Minor Pentatonic" };
}

juce::String PitchCorrector::noteName (float midiNote)
{
    if (midiNote <= 0.0f)
        return "--";

    const auto rounded = juce::roundToInt (midiNote);
    const auto octave = rounded / 12 - 1;

    return keyNames()[rounded % 12] + juce::String (octave);
}

// ---------------------------------------------------------------------------
void PitchCorrector::prepare (double sampleRate, int maximumBlockSize, int numChannels)
{
    hostSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    maxBlock = juce::jmax (1, maximumBlockSize);
    channels = juce::jlimit (1, 2, numChannels);

    // Aim for roughly 12 kHz: enough for a 1 kHz fundamental and a fifth of
    // the analysis cost of running YIN at the host rate.
    decimationFactor = juce::jmax (1, juce::roundToInt (hostSampleRate / 12000.0));
    decimatedRate = hostSampleRate / decimationFactor;

    tauMin = juce::jmax (2, (int) std::floor (decimatedRate / maxTrackedHz));
    tauMax = juce::jmin (analysisWindow, (int) std::ceil (decimatedRate / minTrackedHz));

    antiAlias.coefficients = juce::dsp::IIR::Coefficients<float>::makeLowPass (
        hostSampleRate, juce::jmin (antiAliasHz, (float) hostSampleRate * 0.4f), 0.7071f);
    antiAlias.reset();

    detectBuffer.assign ((size_t) (analysisWindow + tauMax + 8), 0.0f);
    yinDifference.assign ((size_t) (tauMax + 1), 0.0f);
    detectWrite = 0;
    decimateCounter = 0;
    samplesSinceDetection = 0;

    using namespace RubberBand;

    // OptionEngineFaster is the R2 engine: markedly cheaper than R3 and more
    // than good enough for a corrective shift of a semitone or two, which is
    // what a vocal tuner actually asks for.
    const int options = RubberBandStretcher::OptionProcessRealTime
                      | RubberBandStretcher::OptionEngineFaster
                      | RubberBandStretcher::OptionWindowShort
                      | RubberBandStretcher::OptionPitchHighConsistency
                      | RubberBandStretcher::OptionFormantPreserved;

    stretcher = std::make_unique<RubberBandStretcher> (hostSampleRate, (size_t) channels,
                                                       options, 1.0, 1.0);
    stretcher->setMaxProcessSize ((size_t) maxBlock);

    // 20 ms to cross between the engine path and straight through, the same
    // ramp every other audible change in this plug-in uses.
    lowLatencyRampPerSample = 1.0f / (float) juce::jmax (1.0, 0.02 * hostSampleRate);

    latencySamples = (int) stretcher->getStartDelay();

    retrieveBuffer.setSize (channels, maxBlock + 64, false, true, false);
    outputFifo.setSize (channels, maxBlock * 4 + latencySamples + 64, false, true, false);
    bypassDelay.setSize (channels, juce::jmax (1, latencySamples) + 1, false, true, false);
    dryDelayed.setSize (channels, maxBlock, false, true, false);
    primeSilence.setSize (channels, juce::jmax (1, (int) stretcher->getPreferredStartPad()),
                          false, true, false);

    lowLatencyGain = lowLatency ? 1.0f : 0.0f;
    stretcherIdle = lowLatency;

    reset();
}

void PitchCorrector::reset()
{
    antiAlias.reset();

    std::fill (detectBuffer.begin(), detectBuffer.end(), 0.0f);
    detectWrite = 0;
    decimateCounter = 0;
    samplesSinceDetection = 0;

    currentSemitones = 0.0f;
    targetSemitones = 0.0f;
    detectedHz.store (0.0f);
    targetHz.store (0.0f);
    centsOffset.store (0.0f);
    voiced.store (false);

    retrieveBuffer.clear();
    outputFifo.clear();
    bypassDelay.clear();
    dryDelayed.clear();
    fifoFill = 0;
    bypassWrite = 0;
    engagementGain = 0.0f;

    if (stretcher != nullptr)
    {
        stretcher->reset();
        stretcher->setPitchScale (1.0);

        // Pad the start so the first real sample lands where Rubber Band
        // says it will; the reported latency then describes the whole path.
        const auto pad = juce::jmin ((int) stretcher->getPreferredStartPad(),
                                     primeSilence.getNumSamples());

        if (pad > 0)
        {
            primeSilence.clear();

            const float* pointers[2] = { primeSilence.getReadPointer (0),
                                         channels > 1 ? primeSilence.getReadPointer (1) : nullptr };
            stretcher->process (pointers, (size_t) pad, false);
        }
    }
}

// ---------------------------------------------------------------------------
// Detection
// ---------------------------------------------------------------------------
void PitchCorrector::pushToDetector (const juce::AudioBuffer<float>& buffer)
{
    const auto numSamples = buffer.getNumSamples();
    const auto* left = buffer.getReadPointer (0);
    const auto* right = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const auto mono = right != nullptr ? 0.5f * (left[i] + right[i]) : left[i];
        const auto filtered = antiAlias.processSample (mono);

        if (++decimateCounter >= decimationFactor)
        {
            decimateCounter = 0;

            detectBuffer[(size_t) detectWrite] = filtered;

            if (++detectWrite >= (int) detectBuffer.size())
                detectWrite = 0;

            ++samplesSinceDetection;
        }
    }
}

float PitchCorrector::detectYin()
{
    const auto size = (int) detectBuffer.size();
    const auto needed = analysisWindow + tauMax;

    // Linearise the ring so the difference function reads contiguously.
    const auto start = (detectWrite - needed + size) % size;

    auto at = [this, size, start] (int index) -> float
    {
        return detectBuffer[(size_t) ((start + index) % size)];
    };

    // Step 1 and 2: difference function, then its cumulative mean normalisation.
    double runningSum = 0.0;
    yinDifference[0] = 1.0f;

    float bestValue = 1.0f;
    int bestTau = -1;

    for (int tau = 1; tau <= tauMax; ++tau)
    {
        double sum = 0.0;

        for (int j = 0; j < analysisWindow; ++j)
        {
            const auto diff = at (j) - at (j + tau);
            sum += diff * diff;
        }

        runningSum += sum;
        yinDifference[(size_t) tau] = runningSum > 0.0
                                        ? (float) (sum * tau / runningSum)
                                        : 1.0f;

        if (tau < tauMin)
            continue;

        // Step 3: first dip below the threshold wins, which is what stops
        // YIN from locking onto an octave above the true fundamental.
        if (yinDifference[(size_t) tau] < yinThreshold)
        {
            while (tau + 1 <= tauMax)
            {
                double next = 0.0;

                for (int j = 0; j < analysisWindow; ++j)
                {
                    const auto diff = at (j) - at (j + tau + 1);
                    next += diff * diff;
                }

                runningSum += next;
                yinDifference[(size_t) (tau + 1)] = runningSum > 0.0
                                                      ? (float) (next * (tau + 1) / runningSum)
                                                      : 1.0f;

                if (yinDifference[(size_t) (tau + 1)] >= yinDifference[(size_t) tau])
                    break;

                ++tau;
            }

            bestTau = tau;
            bestValue = yinDifference[(size_t) tau];
            break;
        }

        if (yinDifference[(size_t) tau] < bestValue)
        {
            bestValue = yinDifference[(size_t) tau];
            bestTau = tau;
        }
    }

    if (bestTau < tauMin || bestValue > 0.45f)
        return 0.0f;

    // Step 4: parabolic interpolation around the dip, which is what gives
    // sub-sample resolution and so sub-cent frequency accuracy.
    auto refined = (float) bestTau;

    if (bestTau > 1 && bestTau < tauMax)
    {
        const auto a = yinDifference[(size_t) (bestTau - 1)];
        const auto b = yinDifference[(size_t) bestTau];
        const auto c = yinDifference[(size_t) (bestTau + 1)];
        const auto denominator = 2.0f * (2.0f * b - a - c);

        if (std::abs (denominator) > 1.0e-9f)
            refined = (float) bestTau + (c - a) / denominator;
    }

    return refined > 0.0f ? (float) (decimatedRate / refined) : 0.0f;
}

float PitchCorrector::quantiseSemitones (float frequency) const
{
    if (frequency <= 0.0f)
        return 0.0f;

    const auto midi = 69.0f + 12.0f * std::log2 (frequency / 440.0f);
    const auto degrees = scaleDegrees (scale);

    // Search the degree in this octave and the neighbours, so a note just
    // under the root corrects down to the root rather than up a seventh.
    auto bestDelta = std::numeric_limits<float>::max();

    for (int octave = -1; octave <= 1; ++octave)
    {
        for (const auto degree : degrees)
        {
            const auto candidate = std::floor ((midi - (float) key) / 12.0f) * 12.0f
                                 + (float) key + (float) degree + 12.0f * (float) octave;
            const auto delta = candidate - midi;

            if (std::abs (delta) < std::abs (bestDelta))
                bestDelta = delta;
        }
    }

    return juce::jlimit (-maxCorrectionSemitones, maxCorrectionSemitones, bestDelta);
}

void PitchCorrector::runDetection()
{
    const auto frequency = detectYin();

    if (frequency >= minTrackedHz && frequency <= maxTrackedHz)
    {
        targetSemitones = quantiseSemitones (frequency);

        const auto midi = 69.0f + 12.0f * std::log2 (frequency / 440.0f);

        detectedHz.store (frequency, std::memory_order_relaxed);
        targetHz.store (frequency * std::pow (2.0f, targetSemitones / 12.0f), std::memory_order_relaxed);
        centsOffset.store (-targetSemitones * 100.0f, std::memory_order_relaxed);
        voiced.store (true, std::memory_order_relaxed);

        juce::ignoreUnused (midi);
    }
    else
    {
        // Unvoiced: hold the last correction rather than snapping to zero,
        // which would make every consonant audible as a pitch jump.
        voiced.store (false, std::memory_order_relaxed);
        detectedHz.store (0.0f, std::memory_order_relaxed);
    }
}

// ---------------------------------------------------------------------------
void PitchCorrector::process (juce::AudioBuffer<float>& buffer)
{
    if (stretcher == nullptr)
        return;

    const auto numSamples = buffer.getNumSamples();
    const auto numChannels = juce::jmin (channels, buffer.getNumChannels());

    if (numSamples <= 0 || numChannels <= 0)
        return;

    pushToDetector (buffer);

    while (samplesSinceDetection >= analysisHop)
    {
        samplesSinceDetection -= analysisHop;
        runDetection();
    }

    // --- tracking mode ------------------------------------------------------
    //
    // Detection above this point runs either way: it only looks at samples
    // that have already gone past, so it adds no delay, and the singer
    // still gets a note readout while tracking.
    const auto wasIdle = stretcherIdle;
    const auto fullyLowLatency = lowLatency && lowLatencyGain >= 0.9999f;

    if (wasIdle && ! fullyLowLatency)
    {
        // Coming back out of tracking mode. The engine has been sitting
        // unfed, so its window holds whatever was in it 20 minutes ago;
        // priming it again is what stops that arriving as a burst. The
        // crossfade below covers the few milliseconds it takes to fill.
        reset();
        lowLatencyGain = 1.0f;
    }

    stretcherIdle = fullyLowLatency;

    const auto amount = amountPercent * 0.01f;
    const auto wantEngine = (amount > 0.001f || std::abs (formantShift) > 0.001f)
                            && ! fullyLowLatency;

    // One-pole on the correction. retune 0 ms snaps instantly, which is the
    // hard-tuned sound; longer values glide and leave vibrato alone.
    const auto blockSeconds = (float) numSamples / (float) hostSampleRate;
    const auto tau = retuneMs * 0.001f;
    const auto coefficient = tau > 1.0e-5f ? std::exp (-blockSeconds / tau) : 0.0f;

    const auto desired = targetSemitones * amount;
    currentSemitones = desired + coefficient * (currentSemitones - desired);

    if (! fullyLowLatency)
    {
        stretcher->setPitchScale (std::pow (2.0, currentSemitones / 12.0));
        stretcher->setFormantScale (std::abs (formantShift) > 0.001f
                                      ? std::pow (2.0, formantShift / 12.0)
                                      : 0.0);
    }

    // --- Bypass path: a plain delay of exactly the engine's latency --------
    const auto delayLength = bypassDelay.getNumSamples();

    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto* ring = bypassDelay.getWritePointer (juce::jmin (channel, bypassDelay.getNumChannels() - 1));
        auto* dst = dryDelayed.getWritePointer (channel);
        const auto* src = buffer.getReadPointer (channel);
        auto write = bypassWrite;

        for (int i = 0; i < numSamples; ++i)
        {
            dst[i] = ring[write];
            ring[write] = src[i];

            if (++write >= delayLength)
                write = 0;
        }

        if (channel == numChannels - 1)
            bypassWrite = write;
    }

    // --- Engine path --------------------------------------------------------
    //
    // Skipped outright in tracking mode, which is where the CPU saving
    // comes from: Rubber Band is about half of this plug-in's cost, and a
    // tracking session is exactly when the buffer size is smallest.
    if (! fullyLowLatency)
    {
    const float* inputPointers[2] = { buffer.getReadPointer (0),
                                      numChannels > 1 ? buffer.getReadPointer (1)
                                                      : buffer.getReadPointer (0) };

    stretcher->process (inputPointers, (size_t) numSamples, false);

    while (stretcher->available() > 0
           && fifoFill + stretcher->available() <= outputFifo.getNumSamples())
    {
        const auto wanted = juce::jmin (stretcher->available(), retrieveBuffer.getNumSamples());

        float* retrievePointers[2] = { retrieveBuffer.getWritePointer (0),
                                       retrieveBuffer.getNumChannels() > 1
                                           ? retrieveBuffer.getWritePointer (1)
                                           : retrieveBuffer.getWritePointer (0) };

        const auto got = (int) stretcher->retrieve (retrievePointers, (size_t) wanted);

        if (got <= 0)
            break;

        for (int channel = 0; channel < outputFifo.getNumChannels(); ++channel)
            outputFifo.copyFrom (channel, fifoFill,
                                 retrieveBuffer,
                                 juce::jmin (channel, retrieveBuffer.getNumChannels() - 1),
                                 0, got);

        fifoFill += got;
    }
    }

    // Crossfade between the two paths so switching Amount off mid-phrase
    // does not click, and a second crossfade from the whole engine path to
    // the undelayed input for tracking mode. Jumping 512 samples forward in
    // time is a discontinuity like any other and would click just as loudly.
    const auto targetEngagement = wantEngine ? 1.0f : 0.0f;
    const auto targetLowLatency = lowLatency ? 1.0f : 0.0f;
    auto endLowLatencyGain = lowLatencyGain;

    for (int channel = 0; channel < numChannels; ++channel)
    {
        auto* out = buffer.getWritePointer (channel);
        const auto* dry = dryDelayed.getReadPointer (channel);
        const auto* wet = outputFifo.getReadPointer (juce::jmin (channel, outputFifo.getNumChannels() - 1));
        auto gain = engagementGain;
        auto lowGain = lowLatencyGain;

        for (int i = 0; i < numSamples; ++i)
        {
            gain += juce::jlimit (-engagementRampPerBlock, engagementRampPerBlock,
                                  targetEngagement - gain) * 0.02f;

            lowGain += juce::jlimit (-lowLatencyRampPerSample, lowLatencyRampPerSample,
                                     targetLowLatency - lowGain);

            // Read before writing: the buffer still holds the input at this
            // point, and that input is exactly the zero-latency signal.
            const auto direct = out[i];
            const auto wetSample = i < fifoFill ? wet[i] : dry[i];
            const auto engine = dry[i] + gain * (wetSample - dry[i]);

            out[i] = engine + lowGain * (direct - engine);
        }

        if (channel == numChannels - 1)
        {
            engagementGain = gain;
            endLowLatencyGain = lowGain;
        }
    }

    lowLatencyGain = endLowLatencyGain;

    // Consume what was used and shuffle the remainder down.
    const auto consumed = juce::jmin (fifoFill, numSamples);

    if (consumed > 0)
    {
        const auto remaining = fifoFill - consumed;

        for (int channel = 0; channel < outputFifo.getNumChannels(); ++channel)
        {
            auto* data = outputFifo.getWritePointer (channel);

            if (remaining > 0)
                std::memmove (data, data + consumed, sizeof (float) * (size_t) remaining);
        }

        fifoFill = remaining;
    }
}
} // namespace KVL
