#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include <memory>
#include <vector>

namespace RubberBand { class RubberBandStretcher; }

namespace KVL
{
/**
    Real pitch correction: detect, quantise, shift.

    Three separate jobs, and all three have to be real for the result to be
    worth anything:

    1. **Detection.** YIN (de Cheveigne and Kawahara, 2002) running on a
       decimated copy of the mono sum. Decimated because YIN's difference
       function is O(window * lag range): at 48 kHz over a usable vocal range
       that is about 650k operations per analysis, and at 12 kHz it is about
       60k for the same result. The decimation is anti-aliased with a 2 kHz
       low-pass, which also helps YIN by removing upper harmonics that can
       pull the estimate to a sub-multiple.

    2. **Quantisation.** The detected frequency becomes a MIDI note, the
       nearest note in the chosen key and scale becomes the target, and the
       difference is the correction in semitones.

    3. **Shifting.** Rubber Band Library in real-time mode does the actual
       work. Formants are preserved by default, so a large correction does
       not turn the singer into a chipmunk.

    Retune speed is a one-pole on the correction in the semitone domain, so
    0 ms snaps hard (the T-Pain effect) and 40 ms glides (natural). Because
    the correction is scaled by Amount before smoothing, settings below about
    70 % leave natural vibrato partly intact rather than ironing it flat.

    At Amount 0 with no formant shift the stretcher is bypassed entirely and
    the signal runs through a plain delay of exactly the same length, so the
    reported latency never changes and the host never has to re-sync.
*/
class PitchCorrector
{
public:
    enum class Scale
    {
        Major = 0,
        Minor,
        Chromatic,
        MajorPentatonic,
        MinorPentatonic
    };

    PitchCorrector();
    ~PitchCorrector();

    void prepare (double sampleRate, int maximumBlockSize, int numChannels);
    void reset();

    void setAmount (float percent) noexcept        { amountPercent = juce::jlimit (0.0f, 100.0f, percent); }
    void setRetuneMs (float ms) noexcept           { retuneMs = juce::jlimit (0.0f, 100.0f, ms); }
    void setKey (int pitchClass) noexcept          { key = juce::jlimit (0, 11, pitchClass); }
    void setScale (Scale s) noexcept               { scale = s; }
    void setFormantShiftSemitones (float s) noexcept { formantShift = juce::jlimit (-12.0f, 12.0f, s); }

    /**
        Tracking mode: no latency, and therefore no pitch correction.

        There is no third option. Rubber Band needs a window of audio before
        it can shift anything, and at 48 kHz that window is 512 samples -
        10.7 ms the singer hears in their headphones as a slap behind their
        own voice. Plug-in delay compensation does not help them: it aligns
        the recorded track with the session, long after the take.

        So this is a choice, not a free win. On, the chain adds nothing and
        the voice is immediate, but nothing is being tuned. Off, correction
        works and the 512 samples come back. Detection keeps running either
        way, so the note readout still tells the singer where they are.
    */
    void setLowLatency (bool shouldBeLowLatency) noexcept { lowLatency = shouldBeLowLatency; }
    bool isLowLatency() const noexcept             { return lowLatency; }

    /** 0 in tracking mode, otherwise the engine's constant latency. */
    int getLatencySamples() const noexcept         { return lowLatency ? 0 : latencySamples; }

    /** What the engine needs when it is running, for sizing buffers. */
    int getMaxLatencySamples() const noexcept      { return latencySamples; }

    void process (juce::AudioBuffer<float>& buffer);

    // --- UI telemetry, written on the audio thread, read on the message thread
    float getDetectedHz() const noexcept   { return detectedHz.load (std::memory_order_relaxed); }
    float getTargetHz() const noexcept     { return targetHz.load (std::memory_order_relaxed); }
    float getCentsOffset() const noexcept  { return centsOffset.load (std::memory_order_relaxed); }
    bool isVoiced() const noexcept         { return voiced.load (std::memory_order_relaxed); }

    /** Semitone offsets of a scale from its root. Shared with the UI. */
    static juce::Array<int> scaleDegrees (Scale s);
    static juce::StringArray keyNames();
    static juce::StringArray scaleNames();
    static juce::String noteName (float midiNote);

private:
    void pushToDetector (const juce::AudioBuffer<float>& buffer);
    void runDetection();
    float detectYin();
    float quantiseSemitones (float detectedFrequency) const;

    // --- Detection -----------------------------------------------------------
    static constexpr int analysisWindow = 512;     // at the decimated rate
    static constexpr int analysisHop = 128;
    static constexpr float minTrackedHz = 55.0f;
    static constexpr float maxTrackedHz = 1000.0f;
    static constexpr float yinThreshold = 0.15f;

    int decimationFactor = 4;
    double decimatedRate = 12000.0;
    int tauMin = 12, tauMax = 240;

    juce::dsp::IIR::Filter<float> antiAlias;
    std::vector<float> detectBuffer;               // ring, decimated mono
    std::vector<float> yinDifference;
    int detectWrite = 0;
    int decimateCounter = 0;
    int samplesSinceDetection = 0;

    // --- Correction ----------------------------------------------------------
    float amountPercent = 0.0f;
    float retuneMs = 20.0f;
    int key = 0;
    Scale scale = Scale::Minor;
    float formantShift = 0.0f;

    float currentSemitones = 0.0f;                 // smoothed, applied
    float targetSemitones = 0.0f;                  // raw, from quantisation

    std::atomic<float> detectedHz { 0.0f };
    std::atomic<float> targetHz { 0.0f };
    std::atomic<float> centsOffset { 0.0f };
    std::atomic<bool> voiced { false };

    // --- Shifting ------------------------------------------------------------
    std::unique_ptr<RubberBand::RubberBandStretcher> stretcher;
    juce::AudioBuffer<float> retrieveBuffer;
    juce::AudioBuffer<float> outputFifo;
    int fifoFill = 0;

    /** Matched delay used while the stretcher is bypassed. */
    juce::AudioBuffer<float> bypassDelay;
    int bypassWrite = 0;

    /** Pre-allocated: processBlock must never touch the heap. */
    juce::AudioBuffer<float> dryDelayed;

    /**
        The silence that primes the engine, allocated once.

        reset() used to build this buffer on the spot, which was fine while
        reset() was only ever called from prepareToPlay. Tracking mode calls
        it from processBlock to re-prime the engine on the way back in, and
        a heap allocation there would break the one rule this plug-in has.
    */
    juce::AudioBuffer<float> primeSilence;

    double hostSampleRate = 44100.0;
    int maxBlock = 512;
    int channels = 2;
    int latencySamples = 0;
    bool lowLatency = false;

    /** 0 is the engine path, 1 is straight through. Ramped, never switched. */
    float lowLatencyGain = 0.0f;
    float lowLatencyRampPerSample = 0.001f;
    bool stretcherIdle = false;
    bool engineActive = false;
    float engagementGain = 0.0f;                   // crossfade in and out of bypass

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchCorrector)
};
} // namespace KVL
