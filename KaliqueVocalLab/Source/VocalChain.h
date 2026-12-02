#pragma once

#include <juce_dsp/juce_dsp.h>

namespace KVL
{
/**
    Everything in the signal path except the pitch corrector.

    The chain order is fixed by the specification and is not negotiable at
    runtime, so it is written out literally rather than built from a list of
    stages: a reader can see the order by reading the function.

    The processor splits the call in two because pitch correction sits in the
    middle of the chain. processPreTune runs stages 1 to 9, the host-side
    pitch corrector runs as stage 10, and processPostTune runs 11 to 16.

    Nothing here allocates, locks or blocks once prepare has run.
*/
class VocalChain
{
public:
    enum class ReverbType { Hall = 0, Plate, Room, Spring };

    /** One block's worth of settings, copied in before processing. */
    struct Params
    {
        float gateThresholdDb = -60.0f;
        bool  autoGain = false;
        float inputGainDb = 0.0f;
        float highPassHz = 80.0f;
        float deesserAmount = 30.0f;
        float lowGainDb = 0.0f, lowMidGainDb = 0.0f, presenceGainDb = 0.0f, airGainDb = 0.0f;
        float compThresholdDb = -18.0f, compRatio = 3.0f, compAttackMs = 5.0f, compReleaseMs = 120.0f;
        float parallelCompMix = 0.0f;
        float saturation = 10.0f;
        float exciterAmount = 0.0f;
        float chorusMix = 0.0f, chorusRateHz = 1.2f, chorusDepth = 30.0f;
        float doublingMix = 0.0f, doublingDetuneCents = 9.0f, doublingDelayMs = 12.0f;
        float reverbMix = 15.0f, reverbDecaySec = 1.8f, reverbPreDelayMs = 15.0f;
        ReverbType reverbType = ReverbType::Hall;
        float delayMix = 10.0f, delayFeedback = 25.0f;
        float width = 20.0f;
        float outputGainDb = 0.0f, limiterCeilingDb = -1.0f;
        double bpm = 120.0;
    };

    VocalChain();

    void prepare (const juce::dsp::ProcessSpec& spec);
    void reset();

    void setParams (const Params& p) { params = p; }

    void processPreTune (juce::AudioBuffer<float>& buffer);
    void processPostTune (juce::AudioBuffer<float>& buffer);

    /** Compressor gain reduction in dB (negative), for the UI meter. */
    float getGainReductionDb() const noexcept { return gainReductionDb.load (std::memory_order_relaxed); }

    /** The four EQ bands plus the high pass, as a settings bundle. */
    struct EqSettings
    {
        float highPassHz = 80.0f;
        float lowGainDb = 0.0f, lowMidGainDb = 0.0f;
        float presenceGainDb = 0.0f, airGainDb = 0.0f;
    };

    /**
        Magnitude of the high pass and the four EQ bands at one frequency.

        Static, and a pure function of the settings, so the editor can draw
        the curve from the parameter values on the message thread without
        reading the live filters while the audio thread is using them - and
        without a second copy of the band definitions that could drift away
        from the ones the audio actually goes through.
    */
    static float eqMagnitudeDb (float frequency, double sampleRate, const EqSettings&);

private:
    using Coefficients = juce::dsp::IIR::Coefficients<float>;
    using StereoFilter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, Coefficients>;

    /** Band-pass, exciter and effect-send filters: fixed frequencies. */
    void updateFixedCoefficients();

    /** @param force  rebuild even if the value has not moved, after a
                      sample-rate change or at construction. */
    void updateFilters (bool force = false);
    void updateReverb();
    void processGate (juce::AudioBuffer<float>&);
    void processAutoGain (juce::AudioBuffer<float>&);
    void processDeEsser (juce::AudioBuffer<float>&);
    void processCompressors (juce::AudioBuffer<float>&);
    void processSaturation (juce::AudioBuffer<float>&);
    void processExciter (juce::AudioBuffer<float>&);
    void processDoubler (juce::AudioBuffer<float>&);
    void processReverb (juce::AudioBuffer<float>&);
    void processDelay (juce::AudioBuffer<float>&);
    void processWidth (juce::AudioBuffer<float>&);
    void processOutput (juce::AudioBuffer<float>&);

    /** Shared duck envelope so reverb and delay step aside for the vocal. */
    float duckGainFor (const juce::AudioBuffer<float>& dry);

    Params params;
    double sampleRate = 44100.0;
    int maxBlock = 512;
    int numChannels = 2;

    // --- Stage 1-5 ----------------------------------------------------------
    juce::dsp::NoiseGate<float> gate;
    juce::dsp::Gain<float> inputGain;
    StereoFilter highPass;
    StereoFilter sibilanceBand;          // de-esser detector band
    StereoFilter lowShelf, lowMidPeak, presencePeak, airShelf;

    float autoGainSmoothed = 1.0f;
    float deEsserEnvelope = 0.0f;

    // --- Stage 6-9 ----------------------------------------------------------
    juce::dsp::Compressor<float> compressor;
    juce::dsp::Compressor<float> parallelCompressor;
    StereoFilter exciterHighPass;

    // --- Stage 11-12 --------------------------------------------------------
    juce::dsp::Chorus<float> chorus;

    juce::AudioBuffer<float> doublerBuffer;
    double doublerRead = 0.0;
    int doublerWrite = 0;
    double doublerWindow = 2048.0;
    double doublerOffset = 0.0;

    // --- Stage 13-14 --------------------------------------------------------
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> preDelayBuffer;
    int preDelayWrite = 0;
    StereoFilter reverbLowCut;

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLine
        { 96000 };
    StereoFilter delayLowCut, delayHighCut;
    float delayFeedbackState[2] { 0.0f, 0.0f };

    float duckEnvelope = 0.0f;

    // --- Scratch, allocated in prepare --------------------------------------
    juce::AudioBuffer<float> scratchA, scratchB, scratchC;

    std::atomic<float> gainReductionDb { 0.0f };

    // Cached so coefficients are rebuilt only when a value actually moves.
    float cachedHighPass = -1.0f, cachedLow = 999.0f, cachedLowMid = 999.0f;
    float cachedPresence = 999.0f, cachedAir = 999.0f;
    float cachedReverbDecay = -1.0f;
    int cachedReverbType = -1;

    JUCE_LEAK_DETECTOR (VocalChain)
};
} // namespace KVL
