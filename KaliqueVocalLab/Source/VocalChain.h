#pragma once

#include <juce_dsp/juce_dsp.h>

#include "MultiVoiceChorus.h"
#include "SpectrumTap.h"

#include <array>
#include <atomic>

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

    /** Note values the delay can sync to, plus a free-running option. */
    enum class DelayDivision { Quarter = 0, QuarterTriplet, DottedEighth,
                               Eighth, EighthTriplet, Sixteenth, Free };

    /** Ping-pong follows Width unless it is told otherwise. */
    enum class DelayRouting { Auto = 0, Mono, PingPong };

    /** Beats per repeat for a division, or 0 for Free. */
    static double beatsPerRepeat (DelayDivision) noexcept;

    /** One block's worth of settings, copied in before processing. */
    struct Params
    {
        float gateThresholdDb = -60.0f;
        bool  autoGain = false;
        float inputGainDb = 0.0f;
        float highPassHz = 80.0f;
        float deesserAmount = 30.0f;
        float lowGainDb = 0.0f, lowMidGainDb = 0.0f, presenceGainDb = 0.0f, airGainDb = 0.0f;

        /** 0 = the band is a fixed filter, 100 = it only acts on loud moments. */
        float dynLow = 0.0f, dynLowMid = 0.0f, dynPresence = 0.0f, dynAir = 0.0f;
        float compThresholdDb = -18.0f, compRatio = 3.0f, compAttackMs = 5.0f, compReleaseMs = 120.0f;
        float parallelCompMix = 0.0f;
        float saturation = 10.0f;
        float exciterAmount = 0.0f;
        float chorusMix = 0.0f, chorusRateHz = 1.2f, chorusDepth = 30.0f;
        int   chorusVoices = 2;
        float chorusFeedback = 0.0f, chorusSpread = 50.0f, chorusLowCutHz = 20.0f;
        float doublingMix = 0.0f, doublingDetuneCents = 9.0f, doublingDelayMs = 12.0f;
        float reverbMix = 15.0f, reverbDecaySec = 1.8f, reverbPreDelayMs = 15.0f;
        ReverbType reverbType = ReverbType::Hall;

        /** Offsets from whatever the chosen type sets, so 0 leaves it alone. */
        float reverbDamping = 0.0f, reverbWidth = 0.0f;
        float reverbLowCutHz = 300.0f, reverbHighCutHz = 20000.0f;
        float reverbModulation = 0.0f;

        /** How far reverb and delay step aside for the dry vocal, in per cent. */
        float effectDuck = 25.0f;
        float delayMix = 10.0f, delayFeedback = 25.0f;
        DelayDivision delayDivision = DelayDivision::DottedEighth;
        DelayRouting  delayRouting = DelayRouting::Auto;
        float delayTimeMs = 375.0f, delayTone = 0.0f, delayWobble = 0.0f, delayDrive = 0.0f;
        float width = 20.0f;
        float outputGainDb = 0.0f, limiterCeilingDb = -1.0f;
        double bpm = 120.0;
    };

    VocalChain();

    /** Which of the four EQ bands an index refers to. */
    enum Band { Low = 0, LowMid, Presence, Air, numBands };

    void prepare (const juce::dsp::ProcessSpec& spec);
    void reset();

    /** The display's window onto the signal, tapped just after the EQ. */
    void setSpectrumTap (SpectrumTap* tap) noexcept { spectrumTap = tap; }

    void setParams (const Params& p) { params = p; }

    void processPreTune (juce::AudioBuffer<float>& buffer);
    void processPostTune (juce::AudioBuffer<float>& buffer);

    /** Compressor gain reduction in dB (negative), for the UI meter. */
    float getGainReductionDb() const noexcept { return gainReductionDb.load (std::memory_order_relaxed); }

    /**
        The gain each band is applying right now, in dB.

        With every Dynamic control at zero these are the knob values. Above
        zero they move with the signal, and this is what the live curve in
        the editor draws.
    */
    float getAppliedGainDb (int band) const noexcept
    {
        return juce::isPositiveAndBelow (band, (int) numBands)
                   ? appliedGainDb[(size_t) band].load (std::memory_order_relaxed)
                   : 0.0f;
    }

    /** How far the band is above its own recent average, 0 to 1. */
    float getBandExcess (int band) const noexcept
    {
        return juce::isPositiveAndBelow (band, (int) numBands)
                   ? bandExcess[(size_t) band].load (std::memory_order_relaxed)
                   : 0.0f;
    }

    /** The centre or corner frequency of a band. Shared with the editor. */
    static float bandFrequency (int band) noexcept;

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

    /**
        The response at many frequencies at once.

        Worth its own entry point because building the coefficients is what
        costs: makeHighPass and friends each allocate a reference-counted
        object, so evaluating a 160-point curve one frequency at a time
        meant 800 allocations per curve per frame. Built once here, then
        evaluated.
    */
    static void eqMagnitudesDb (const float* frequencies, float* magnitudesDb, int count,
                                double sampleRate, const EqSettings&);

private:
    using Coefficients = juce::dsp::IIR::Coefficients<float>;
    using StereoFilter = juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>, Coefficients>;

    /** Band-pass, exciter and effect-send filters: fixed frequencies. */
    void updateFixedCoefficients();

    /** @param force  rebuild even if the value has not moved, after a
                      sample-rate change or at construction. */
    void updateFilters (bool force = false);
    void updateHighPass (bool force = false);
    void updateEqBands (bool force = false);

    /**
        Works out what gain each band should apply this block.

        @param buffer  the signal entering the EQ, which is what the
                       detectors have to listen to - not the input and not
                       the output, or the band would be reacting to
                       something other than what it is about to change.
    */
    void updateDynamicGains (const juce::AudioBuffer<float>& buffer);

    void updateReverb();
    void updateDelayFilters();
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

    // --- Dynamic EQ ---------------------------------------------------------
    //
    // One detector per band, running on the mono sum rather than per
    // channel: the bands are applied identically to both channels, so a
    // per-channel detector would cost twice as much to produce an answer
    // that is then averaged away.
    std::array<juce::dsp::IIR::Filter<float>, (size_t) numBands> detector;
    std::array<float, (size_t) numBands> detectorFast {};
    std::array<float, (size_t) numBands> detectorSlow {};
    std::array<float, (size_t) numBands> appliedGain {};
    std::array<std::atomic<float>, (size_t) numBands> appliedGainDb {};
    std::array<std::atomic<float>, (size_t) numBands> bandExcess {};

    SpectrumTap* spectrumTap = nullptr;

    // --- Stage 6-9 ----------------------------------------------------------
    juce::dsp::Compressor<float> compressor;
    juce::dsp::Compressor<float> parallelCompressor;
    StereoFilter exciterHighPass;

    // --- Stage 11-12 --------------------------------------------------------
    MultiVoiceChorus chorus;

    juce::AudioBuffer<float> doublerBuffer;
    double doublerRead = 0.0;
    int doublerWrite = 0;
    double doublerWindow = 2048.0;
    double doublerOffset = 0.0;

    // --- Stage 13-14 --------------------------------------------------------
    juce::dsp::Reverb reverb;
    juce::AudioBuffer<float> preDelayBuffer;
    int preDelayWrite = 0;
    float reverbModPhase = 0.0f;
    StereoFilter reverbLowCut, reverbHighCut;
    float cachedReverbLowCut = -1.0f, cachedReverbHighCut = -1.0f;

    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Linear> delayLine
        { 96000 };
    StereoFilter delayLowCut, delayHighCut;
    float cachedDelayTone = -999.0f;
    float delayWobblePhase = 0.0f;
    float delayFeedbackState[2] { 0.0f, 0.0f };

    float duckEnvelope = 0.0f;

    // --- Scratch, allocated in prepare --------------------------------------
    juce::AudioBuffer<float> scratchA, scratchB, scratchC;

    std::atomic<float> gainReductionDb { 0.0f };

    // Cached so coefficients are rebuilt only when a value actually moves.
    float cachedHighPass = -1.0f;
    std::array<float, (size_t) numBands> cachedBandGain { 999.0f, 999.0f, 999.0f, 999.0f };
    float cachedReverbDecay = -1.0f;
    float cachedReverbDamping = -999.0f, cachedReverbWidth = -999.0f;
    int cachedReverbType = -1;

    JUCE_LEAK_DETECTOR (VocalChain)
};
} // namespace KVL
