#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "ParameterIDs.h"
#include "PitchCorrector.h"
#include "Presets.h"
#include "SpectrumTap.h"
#include "VocalChain.h"

namespace KVL
{
/**
    Kalique Vocal Lab: a 16-stage vocal chain with real pitch correction.

    The processor owns the parameter tree, the chain and the pitch corrector,
    and does nothing else. Stage order is fixed; see VocalChain for the list.

    Real-time contract, enforced by review rather than by the compiler:
    processBlock allocates nothing, takes no lock, touches no file and calls
    nothing that can block. Every buffer it uses is sized in prepareToPlay.
*/
class KaliqueVocalLabProcessor final : public juce::AudioProcessor,
                                       private juce::AudioProcessorValueTreeState::Listener,
                                       private juce::AsyncUpdater
{
public:
    KaliqueVocalLabProcessor();
    ~KaliqueVocalLabProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                          { return true; }

    const juce::String getName() const override              { return JucePlugin_Name; }
    bool acceptsMidi() const override                        { return false; }
    bool producesMidi() const override                       { return false; }
    bool isMidiEffect() const override                       { return false; }
    double getTailLengthSeconds() const override             { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override                         { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // --- Used by the editor -------------------------------------------------

    juce::AudioProcessorValueTreeState& getParameters() noexcept { return parameters; }
    PitchCorrector& getPitchCorrector() noexcept                 { return pitchCorrector; }

    /** Sets all 32 preset parameters in one undoable transaction. */
    void loadPresetById (const juce::String& id);

    /** Current values of the 32 preset parameters, for Save User Preset. */
    std::vector<std::pair<juce::String, float>> captureCurrentValues() const;

    juce::String getCurrentPresetId() const;
    void setCurrentPresetId (const juce::String& id);

    /**
        Blending one preset into another, live.

        beginMorph takes a snapshot of where the 32 preset parameters are
        now; setMorph writes a blend of that snapshot and the named preset;
        endMorph drops the snapshot. Dragging back out of the orb returns
        amount to 0 and therefore returns every value to exactly where it
        started, which is what makes the gesture safe to explore with.
    */
    void beginMorph();
    void setMorph (const juce::String& presetId, float amount);
    void endMorph();

    /**
        Interface preferences, stored in the state tree rather than as
        parameters.

        A theme choice is not automation: it has no business in a host's
        parameter list, where it would show up in automation lanes and in
        every generic editor. The state tree still saves and restores with
        the project, which is the part that matters.
    */
    juce::var getUiProperty (const juce::Identifier& name, const juce::var& fallback) const;
    void setUiProperty (const juce::Identifier& name, const juce::var& value);

    float getInputLevelDb() const noexcept  { return inputLevelDb.load (std::memory_order_relaxed); }
    float getOutputLevelDb() const noexcept { return outputLevelDb.load (std::memory_order_relaxed); }
    float getGainReductionDb() const noexcept { return chain.getGainReductionDb(); }
    /** The curve the knobs describe, ignoring any dynamic movement. */
    float getEqMagnitudeDb (float hz) const;

    /** The curve the EQ is applying right now, dynamics included. */
    float getLiveEqMagnitudeDb (float hz) const;

    /** Both curves at many frequencies, with the filters built only once. */
    void getEqMagnitudesDb (const float* frequencies, float* out, int count) const;
    void getLiveEqMagnitudesDb (const float* frequencies, float* out, int count) const;

    /** True while at least one band has its Dynamic control up. */
    bool isEqDynamic() const;

    /** How far a band is above its own recent average, 0 to 1. */
    float getBandExcess (int band) const { return chain.getBandExcess (band); }

    /** The analyser's window onto the signal just after the EQ. */
    SpectrumTap& getSpectrumTap() noexcept { return spectrumTap; }

    /** True while tracking mode is on: no latency, and no pitch correction. */
    bool isLowLatency() const;

    /** What the host is being told, in milliseconds. */
    double getLatencyMilliseconds() const;

    juce::UndoManager& getUndoManager() noexcept { return undoManager; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void pullParameters();
    static float levelDbOf (const juce::AudioBuffer<float>& buffer);

    /**
        Tells the host the latency changed, on the message thread.

        setLatencySamples reaches into the host's graph, so it is not
        something to call from processBlock. The parameter listener only
        flags it and this does the work.
    */
    void parameterChanged (const juce::String& parameterId, float newValue) override;
    void handleAsyncUpdate() override;

    void updateReportedLatency();

    /** Fills an EqSettings from the parameters, before any dynamics. */
    VocalChain::EqSettings staticEqSettings() const;

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState parameters;

    VocalChain chain;
    PitchCorrector pitchCorrector;
    SpectrumTap spectrumTap;

    /**
        Cached raw parameter pointers.

        processBlock must not look a parameter up by string, so every pointer
        is resolved once in the constructor. They are named rather than held
        in an array indexed by position: an array would silently read the
        wrong parameter if the descriptor table were ever reordered, and
        reordering it is exactly the kind of edit a future version makes.
    */
    struct RawParameters
    {
        std::atomic<float>* inputGain = nullptr;
        std::atomic<float>* highPass = nullptr;
        std::atomic<float>* lowGain = nullptr;
        std::atomic<float>* lowMidGain = nullptr;
        std::atomic<float>* presenceGain = nullptr;
        std::atomic<float>* airGain = nullptr;
        std::atomic<float>* deesser = nullptr;
        std::atomic<float>* compThresh = nullptr;
        std::atomic<float>* compRatio = nullptr;
        std::atomic<float>* compAttack = nullptr;
        std::atomic<float>* compRelease = nullptr;
        std::atomic<float>* saturation = nullptr;
        std::atomic<float>* autotuneAmt = nullptr;
        std::atomic<float>* autotuneSpeed = nullptr;
        std::atomic<float>* reverbMix = nullptr;
        std::atomic<float>* reverbDecay = nullptr;
        std::atomic<float>* delayMix = nullptr;
        std::atomic<float>* delayFeedback = nullptr;
        std::atomic<float>* width = nullptr;
        std::atomic<float>* outputGain = nullptr;

        std::atomic<float>* chorusMix = nullptr;
        std::atomic<float>* chorusRateHz = nullptr;
        std::atomic<float>* chorusDepth = nullptr;
        std::atomic<float>* doublingMix = nullptr;
        std::atomic<float>* doublingDetune = nullptr;
        std::atomic<float>* doublingDelayMs = nullptr;
        std::atomic<float>* reverbType = nullptr;
        std::atomic<float>* reverbPreDelayMs = nullptr;
        std::atomic<float>* gateThreshold = nullptr;
        std::atomic<float>* exciterAmount = nullptr;
        std::atomic<float>* parallelCompMix = nullptr;
        std::atomic<float>* limiterCeiling = nullptr;

        std::atomic<float>* chorusVoices = nullptr;
        std::atomic<float>* chorusFeedback = nullptr;
        std::atomic<float>* chorusSpread = nullptr;
        std::atomic<float>* chorusLowCut = nullptr;

        std::atomic<float>* delayDivision = nullptr;
        std::atomic<float>* delayTimeMs = nullptr;
        std::atomic<float>* delayRouting = nullptr;
        std::atomic<float>* delayTone = nullptr;
        std::atomic<float>* delayWobble = nullptr;
        std::atomic<float>* delayDrive = nullptr;

        std::atomic<float>* reverbDamping = nullptr;
        std::atomic<float>* reverbWidth = nullptr;
        std::atomic<float>* reverbLowCut = nullptr;
        std::atomic<float>* reverbHighCut = nullptr;
        std::atomic<float>* reverbMod = nullptr;

        std::atomic<float>* effectDuck = nullptr;

        std::atomic<float>* dynLow = nullptr;
        std::atomic<float>* dynLowMid = nullptr;
        std::atomic<float>* dynPresence = nullptr;
        std::atomic<float>* dynAir = nullptr;

        std::atomic<float>* pitchKey = nullptr;
        std::atomic<float>* pitchScale = nullptr;
        std::atomic<float>* formantShift = nullptr;
        std::atomic<float>* autoGain = nullptr;
        std::atomic<float>* bypass = nullptr;
        std::atomic<float>* lowLatency = nullptr;
    };

    RawParameters raw;

    /**
        The bypass path.

        Bypass crossfades to a delayed copy of the input rather than skipping
        the chain, for two reasons: the delay keeps the bypassed signal
        sample-aligned with the processed one, so A/B is honest, and the chain
        keeps running, so there is no reverb tail cut off or compressor
        envelope reset to click on the way back in.
    */
    juce::AudioBuffer<float> bypassBuffer;
    juce::AudioBuffer<float> dryBuffer;
    int bypassWrite = 0;
    juce::SmoothedValue<float> bypassMix { 0.0f };

    std::atomic<float> inputLevelDb { -100.0f };
    std::atomic<float> outputLevelDb { -100.0f };

    juce::String currentPresetId;
    std::vector<std::pair<juce::String, float>> morphBase;
    int currentProgram = 0;
    double hostBpm = 120.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaliqueVocalLabProcessor)
};
} // namespace KVL
