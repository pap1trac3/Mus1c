#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace KVL
{
namespace
{
    /**
        Presentation for the 32 preset parameters.

        Ranges live in presets.json, which is the single source of truth for
        them, so a preset value can never fall outside the parameter it
        drives. The numbers here are a fallback used only if the embedded JSON
        fails to parse, which would mean a broken build rather than bad input.
        Everything else - name, unit, knob taper - is presentation, which is
        code's job, not data's.

        The order matches ParamID::presetKeyMap exactly, so a test can walk
        the two side by side.
    */
    struct Descriptor
    {
        const char* jsonKey;
        const char* paramId;
        const char* label;
        const char* suffix;
        float fallbackMin, fallbackMax, fallbackDefault;
        float midpoint;       // where the knob's centre sits in the range, 0 to 1
    };

    constexpr Descriptor descriptors[] = {
        { "airGainDb",           ParamID::airGain,         "Air",            " dB",    -12.0f,  12.0f,   0.0f, 0.5f },
        { "autotuneAmount",      ParamID::autotuneAmt,     "Tune Amount",    " %",       0.0f, 100.0f,   0.0f, 0.5f },
        { "autotuneSpeedMs",     ParamID::autotuneSpeed,   "Retune Speed",   " ms",      0.0f, 100.0f,  20.0f, 0.5f },
        { "chorusDepth",         ParamID::chorusDepth,     "Chorus Depth",   " %",       0.0f, 100.0f,  30.0f, 0.5f },
        { "chorusMix",           ParamID::chorusMix,       "Chorus",         " %",       0.0f, 100.0f,   0.0f, 0.5f },
        { "chorusRateHz",        ParamID::chorusRateHz,    "Chorus Rate",    " Hz",      0.1f,   8.0f,   1.2f, 0.25f },
        { "compAttackMs",        ParamID::compAttack,      "Attack",         " ms",      0.1f, 100.0f,   5.0f, 0.2f },
        { "compRatio",           ParamID::compRatio,       "Ratio",          ":1",       1.0f,  12.0f,   3.0f, 0.35f },
        { "compReleaseMs",       ParamID::compRelease,     "Release",        " ms",     10.0f, 500.0f, 120.0f, 0.25f },
        { "compThresholdDb",     ParamID::compThresh,      "Threshold",      " dB",    -40.0f,   0.0f, -18.0f, 0.5f },
        { "deesserAmount",       ParamID::deesser,         "De-Ess",         " %",       0.0f, 100.0f,  30.0f, 0.5f },
        { "delayFeedback",       ParamID::delayFeedback,   "Delay Feedback", " %",       0.0f,  80.0f,  25.0f, 0.5f },
        { "delayMix",            ParamID::delayMix,        "Delay",          " %",       0.0f, 100.0f,  10.0f, 0.5f },
        { "doublingDelayMs",     ParamID::doublingDelayMs, "Double Delay",   " ms",      0.0f,  40.0f,  12.0f, 0.5f },
        { "doublingDetuneCents", ParamID::doublingDetune,  "Double Detune",  " cents",   0.0f,  30.0f,   9.0f, 0.5f },
        { "doublingMix",         ParamID::doublingMix,     "Double",         " %",       0.0f, 100.0f,   0.0f, 0.5f },
        { "exciterAmount",       ParamID::exciterAmount,   "Exciter",        " %",       0.0f, 100.0f,   0.0f, 0.5f },
        { "gateThresholdDb",     ParamID::gateThreshold,   "Gate",           " dB",    -80.0f, -20.0f, -60.0f, 0.5f },
        { "highPassHz",          ParamID::highPass,        "High Pass",      " Hz",     20.0f, 300.0f,  80.0f, 0.3f },
        { "inputGainDb",         ParamID::inputGain,       "Input",          " dB",    -12.0f,  12.0f,   0.0f, 0.5f },
        { "limiterCeilingDb",    ParamID::limiterCeiling,  "Ceiling",        " dB",    -12.0f,   0.0f,  -1.0f, 0.5f },
        { "lowGainDb",           ParamID::lowGain,         "Low",            " dB",    -12.0f,  12.0f,   0.0f, 0.5f },
        { "lowMidGainDb",        ParamID::lowMidGain,      "Low Mid",        " dB",    -12.0f,  12.0f,   0.0f, 0.5f },
        { "outputGainDb",        ParamID::outputGain,      "Output",         " dB",    -12.0f,  12.0f,   0.0f, 0.5f },
        { "parallelCompMix",     ParamID::parallelCompMix, "Parallel Comp",  " %",       0.0f, 100.0f,   0.0f, 0.5f },
        { "presenceGainDb",      ParamID::presenceGain,    "Presence",       " dB",    -12.0f,  12.0f,   0.0f, 0.5f },
        { "reverbDecaySec",      ParamID::reverbDecay,     "Decay",          " s",       0.3f,   5.0f,   1.8f, 0.5f },
        { "reverbMix",           ParamID::reverbMix,       "Reverb",         " %",       0.0f, 100.0f,  15.0f, 0.5f },
        { "reverbPreDelayMs",    ParamID::reverbPreDelayMs,"Pre-Delay",      " ms",      0.0f, 200.0f,  15.0f, 0.35f },
        { "reverbType",          ParamID::reverbType,      "Reverb Type",    "",         0.0f,   3.0f,   0.0f, 0.5f },
        { "saturation",          ParamID::saturation,      "Saturation",     " %",       0.0f, 100.0f,  10.0f, 0.5f },
        { "width",               ParamID::width,           "Width",          " %",       0.0f, 100.0f,  20.0f, 0.5f }
    };

    static_assert (std::size (descriptors) == (size_t) ParamID::numPresetParameters,
                   "descriptors and presets.json must describe the same 32 parameters");


    /** The JSON range for a key, or the descriptor's fallback. */
    juce::NormalisableRange<float> rangeFor (const Descriptor& descriptor)
    {
        auto minimum = descriptor.fallbackMin;
        auto maximum = descriptor.fallbackMax;

        for (const auto& range : PresetLibrary::getParameterRanges())
        {
            if (range.jsonKey == descriptor.jsonKey)
            {
                minimum = range.minValue;
                maximum = range.maxValue;
                break;
            }
        }

        juce::NormalisableRange<float> result { minimum, maximum };

        // A linear knob on a 0.1 - 100 ms attack puts every useful setting
        // in the first tenth of its travel, so those ranges get a skew that
        // places the knob's centre where the useful values are.
        if (descriptor.midpoint != 0.5f)
            result.setSkewForCentre (minimum + (maximum - minimum) * descriptor.midpoint);

        return result;
    }

    float defaultFor (const Descriptor& descriptor)
    {
        for (const auto& range : PresetLibrary::getParameterRanges())
            if (range.jsonKey == descriptor.jsonKey)
                return range.defaultValue;

        return descriptor.fallbackDefault;
    }
}

// ---------------------------------------------------------------------------
juce::AudioProcessorValueTreeState::ParameterLayout KaliqueVocalLabProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& descriptor : descriptors)
    {
        // Reverb type is a four-way switch, not a number, so it gets a choice
        // parameter: a host shows "Plate" instead of 1.0, and automation
        // cannot land between two rooms.
        if (juce::String (descriptor.paramId) == ParamID::reverbType)
        {
            layout.add (std::make_unique<juce::AudioParameterChoice> (
                juce::ParameterID { ParamID::reverbType, 1 },
                descriptor.label,
                juce::StringArray { "Hall", "Plate", "Room", "Spring" },
                (int) defaultFor (descriptor)));
            continue;
        }

        const auto range = rangeFor (descriptor);
        const auto suffix = juce::String (descriptor.suffix);

        // Formatting belongs on the parameter, not on the knob: the host
        // reads it too. Without a string function JUCE falls back to the
        // default double formatting and an automation lane in FL Studio
        // reads "38.0000000" where it should read "38 %".
        //
        // Decimals from the span of the range: 0.1 dB on a 24 dB shelf is
        // noise, and 1 Hz on a 0.1 - 8 Hz chorus rate is the whole control.
        const auto span = std::abs (range.end - range.start);
        const auto decimals = span >= 100.0f ? 0 : (span >= 10.0f ? 1 : 2);

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { descriptor.paramId, 1 },
            descriptor.label,
            range,
            defaultFor (descriptor),
            juce::AudioParameterFloatAttributes()
                .withLabel (suffix.trim())
                .withStringFromValueFunction ([decimals, suffix] (float value, int)
                {
                    // roundToInt rather than String (value, 0): JUCE reads
                    // a decimal count of zero as "shortest representation",
                    // so a knob dragged to 70.3124 Hz prints every one of
                    // those digits instead of "70 Hz".
                    return (decimals > 0 ? juce::String (value, decimals)
                                         : juce::String (juce::roundToInt (value)))
                           + suffix;
                })
                .withValueFromStringFunction ([] (const juce::String& text)
                {
                    return text.retainCharacters ("0123456789.-").getFloatValue();
                })));
    }

    // --- Chorus, delay and reverb in detail ---------------------------------
    //
    // Every default here is what the effect already did, so the factory
    // presets are untouched: 0 % feedback, a dotted eighth that follows
    // Width for its routing, a flat delay tone, no wobble or drive, no
    // reverb offsets, a 300 Hz wet low cut and the 3 dB duck the chain has
    // always used.
    struct Continuous { const char* id; const char* name; float min, max, def;
                        const char* suffix; int decimals; };

    const Continuous continuous[] = {
        { ParamID::chorusFeedback, "Chorus Feedback", 0.0f,    95.0f,     0.0f, " %",  0 },
        { ParamID::chorusSpread,   "Chorus Spread",   0.0f,   100.0f,    50.0f, " %",  0 },
        { ParamID::chorusLowCut,   "Chorus Low Cut", 20.0f,   800.0f,    20.0f, " Hz", 0 },
        { ParamID::delayTimeMs,    "Delay Time",     10.0f,  2000.0f,   375.0f, " ms", 0 },
        { ParamID::delayTone,      "Delay Tone",   -100.0f,   100.0f,     0.0f, "",    0 },
        { ParamID::delayWobble,    "Delay Wobble",    0.0f,   100.0f,     0.0f, " %",  0 },
        { ParamID::delayDrive,     "Delay Drive",     0.0f,   100.0f,     0.0f, " %",  0 },
        { ParamID::reverbDamping,  "Reverb Damping",-100.0f,   100.0f,    0.0f, "",    0 },
        { ParamID::reverbWidth,    "Reverb Width",  -100.0f,   100.0f,    0.0f, "",    0 },
        { ParamID::reverbLowCut,   "Reverb Low Cut", 20.0f,  1000.0f,   300.0f, " Hz", 0 },
        { ParamID::reverbHighCut,  "Reverb High Cut", 2000.0f, 20000.0f, 20000.0f, " Hz", 0 },
        { ParamID::reverbMod,      "Reverb Mod",      0.0f,   100.0f,     0.0f, " %",  0 },
        { ParamID::effectDuck,     "Effect Duck",     0.0f,   100.0f,    25.0f, " %",  0 }
    };

    for (const auto& entry : continuous)
    {
        juce::NormalisableRange<float> range { entry.min, entry.max };

        // The frequency controls get a skew, or every useful setting on a
        // 2 kHz to 20 kHz high cut sits in the first fifth of the travel.
        if (juce::String (entry.suffix).contains ("Hz"))
            range.setSkewForCentre (entry.min + (entry.max - entry.min) * 0.25f);

        const auto suffix = juce::String (entry.suffix);
        const auto decimals = entry.decimals;

        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { entry.id, 1 }, entry.name, range, entry.def,
            juce::AudioParameterFloatAttributes()
                .withLabel (suffix.trim())
                .withStringFromValueFunction ([decimals, suffix] (float value, int)
                {
                    return (decimals > 0 ? juce::String (value, decimals)
                                         : juce::String (juce::roundToInt (value)))
                           + suffix;
                })));
    }

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamID::chorusVoices, 1 }, "Chorus Voices",
        juce::StringArray { "2", "3", "4" }, 0));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamID::delayDivision, 1 }, "Delay Division",
        juce::StringArray { "1/4", "1/4T", "1/8 dotted", "1/8", "1/8T", "1/16", "Free" }, 2));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamID::delayRouting, 1 }, "Delay Routing",
        juce::StringArray { "Auto", "Mono", "Ping-Pong" }, 0));

    // --- Dynamic EQ ---------------------------------------------------------
    //
    // Not preset parameters: see the note in ParameterIDs.h. They default to
    // 0, where each band is the fixed filter it has always been, so loading
    // any of the 36 factory presets gives exactly the 0.4.0 sound.
    const std::pair<const char*, const char*> dynamics[] = {
        { ParamID::dynLow,      "Low Dynamic" },
        { ParamID::dynLowMid,   "Low Mid Dynamic" },
        { ParamID::dynPresence, "Presence Dynamic" },
        { ParamID::dynAir,      "Air Dynamic" }
    };

    for (const auto& entry : dynamics)
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { entry.first, 1 }, entry.second,
            juce::NormalisableRange<float> { 0.0f, 100.0f }, 0.0f,
            juce::AudioParameterFloatAttributes()
                .withLabel ("%")
                .withStringFromValueFunction ([] (float value, int)
                {
                    return juce::String (value, 0) + " %";
                })));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamID::pitchKey, 1 }, "Key",
        juce::StringArray { "C", "C#", "D", "D#", "E", "F",
                            "F#", "G", "G#", "A", "A#", "B" }, 0));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ParamID::pitchScale, 1 }, "Scale",
        juce::StringArray { "Major", "Minor", "Chromatic",
                            "Major Pentatonic", "Minor Pentatonic" }, 0));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ParamID::formantShift, 1 }, "Formant",
        juce::NormalisableRange<float> { -12.0f, 12.0f, 0.1f }, 0.0f,
        juce::AudioParameterFloatAttributes()
            .withLabel ("st")
            .withStringFromValueFunction ([] (float value, int)
            {
                return juce::String (value, 1) + " st";
            })));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamID::autoGain, 1 }, "Auto Gain", false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamID::bypass, 1 }, "Bypass", false));

    // Not automatable: flipping it changes the reported latency, and a host
    // rebuilding its delay compensation on every bar of an automation lane
    // is not something anyone wants.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ParamID::lowLatency, 1 }, "Low Latency", false,
        juce::AudioParameterBoolAttributes().withAutomatable (false)));

    return layout;
}

// ---------------------------------------------------------------------------
KaliqueVocalLabProcessor::KaliqueVocalLabProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, &undoManager, "KaliqueVocalLab", createLayout())
{
    raw.inputGain        = parameters.getRawParameterValue (ParamID::inputGain);
    raw.highPass         = parameters.getRawParameterValue (ParamID::highPass);
    raw.lowGain          = parameters.getRawParameterValue (ParamID::lowGain);
    raw.lowMidGain       = parameters.getRawParameterValue (ParamID::lowMidGain);
    raw.presenceGain     = parameters.getRawParameterValue (ParamID::presenceGain);
    raw.airGain          = parameters.getRawParameterValue (ParamID::airGain);
    raw.deesser          = parameters.getRawParameterValue (ParamID::deesser);
    raw.compThresh       = parameters.getRawParameterValue (ParamID::compThresh);
    raw.compRatio        = parameters.getRawParameterValue (ParamID::compRatio);
    raw.compAttack       = parameters.getRawParameterValue (ParamID::compAttack);
    raw.compRelease      = parameters.getRawParameterValue (ParamID::compRelease);
    raw.saturation       = parameters.getRawParameterValue (ParamID::saturation);
    raw.autotuneAmt      = parameters.getRawParameterValue (ParamID::autotuneAmt);
    raw.autotuneSpeed    = parameters.getRawParameterValue (ParamID::autotuneSpeed);
    raw.reverbMix        = parameters.getRawParameterValue (ParamID::reverbMix);
    raw.reverbDecay      = parameters.getRawParameterValue (ParamID::reverbDecay);
    raw.delayMix         = parameters.getRawParameterValue (ParamID::delayMix);
    raw.delayFeedback    = parameters.getRawParameterValue (ParamID::delayFeedback);
    raw.width            = parameters.getRawParameterValue (ParamID::width);
    raw.outputGain       = parameters.getRawParameterValue (ParamID::outputGain);
    raw.chorusMix        = parameters.getRawParameterValue (ParamID::chorusMix);
    raw.chorusRateHz     = parameters.getRawParameterValue (ParamID::chorusRateHz);
    raw.chorusDepth      = parameters.getRawParameterValue (ParamID::chorusDepth);
    raw.doublingMix      = parameters.getRawParameterValue (ParamID::doublingMix);
    raw.doublingDetune   = parameters.getRawParameterValue (ParamID::doublingDetune);
    raw.doublingDelayMs  = parameters.getRawParameterValue (ParamID::doublingDelayMs);
    raw.reverbType       = parameters.getRawParameterValue (ParamID::reverbType);
    raw.reverbPreDelayMs = parameters.getRawParameterValue (ParamID::reverbPreDelayMs);
    raw.gateThreshold    = parameters.getRawParameterValue (ParamID::gateThreshold);
    raw.exciterAmount    = parameters.getRawParameterValue (ParamID::exciterAmount);
    raw.parallelCompMix  = parameters.getRawParameterValue (ParamID::parallelCompMix);
    raw.limiterCeiling   = parameters.getRawParameterValue (ParamID::limiterCeiling);
    raw.chorusVoices     = parameters.getRawParameterValue (ParamID::chorusVoices);
    raw.chorusFeedback   = parameters.getRawParameterValue (ParamID::chorusFeedback);
    raw.chorusSpread     = parameters.getRawParameterValue (ParamID::chorusSpread);
    raw.chorusLowCut     = parameters.getRawParameterValue (ParamID::chorusLowCut);
    raw.delayDivision    = parameters.getRawParameterValue (ParamID::delayDivision);
    raw.delayTimeMs      = parameters.getRawParameterValue (ParamID::delayTimeMs);
    raw.delayRouting     = parameters.getRawParameterValue (ParamID::delayRouting);
    raw.delayTone        = parameters.getRawParameterValue (ParamID::delayTone);
    raw.delayWobble      = parameters.getRawParameterValue (ParamID::delayWobble);
    raw.delayDrive       = parameters.getRawParameterValue (ParamID::delayDrive);
    raw.reverbDamping    = parameters.getRawParameterValue (ParamID::reverbDamping);
    raw.reverbWidth      = parameters.getRawParameterValue (ParamID::reverbWidth);
    raw.reverbLowCut     = parameters.getRawParameterValue (ParamID::reverbLowCut);
    raw.reverbHighCut    = parameters.getRawParameterValue (ParamID::reverbHighCut);
    raw.reverbMod        = parameters.getRawParameterValue (ParamID::reverbMod);
    raw.effectDuck       = parameters.getRawParameterValue (ParamID::effectDuck);

    raw.dynLow           = parameters.getRawParameterValue (ParamID::dynLow);
    raw.dynLowMid        = parameters.getRawParameterValue (ParamID::dynLowMid);
    raw.dynPresence      = parameters.getRawParameterValue (ParamID::dynPresence);
    raw.dynAir           = parameters.getRawParameterValue (ParamID::dynAir);

    raw.pitchKey         = parameters.getRawParameterValue (ParamID::pitchKey);
    raw.pitchScale       = parameters.getRawParameterValue (ParamID::pitchScale);
    raw.formantShift     = parameters.getRawParameterValue (ParamID::formantShift);
    raw.autoGain         = parameters.getRawParameterValue (ParamID::autoGain);
    raw.bypass           = parameters.getRawParameterValue (ParamID::bypass);
    raw.lowLatency       = parameters.getRawParameterValue (ParamID::lowLatency);

    // A null here means a descriptor and a ParamID have gone out of step,
    // which would silently read the wrong control at runtime.
    jassert (raw.inputGain != nullptr && raw.limiterCeiling != nullptr
             && raw.dynLow != nullptr && raw.dynAir != nullptr
             && raw.pitchKey != nullptr && raw.bypass != nullptr);

    chain.setSpectrumTap (&spectrumTap);
    parameters.addParameterListener (ParamID::lowLatency, this);
}

KaliqueVocalLabProcessor::~KaliqueVocalLabProcessor()
{
    parameters.removeParameterListener (ParamID::lowLatency, this);
    cancelPendingUpdate();
}

void KaliqueVocalLabProcessor::parameterChanged (const juce::String&, float)
{
    triggerAsyncUpdate();
}

void KaliqueVocalLabProcessor::handleAsyncUpdate()
{
    updateReportedLatency();
}

void KaliqueVocalLabProcessor::updateReportedLatency()
{
    const auto trackingMode = raw.lowLatency != nullptr && *raw.lowLatency > 0.5f;

    setLatencySamples (trackingMode ? 0 : pitchCorrector.getMaxLatencySamples());
}

bool KaliqueVocalLabProcessor::isLowLatency() const
{
    return raw.lowLatency != nullptr && *raw.lowLatency > 0.5f;
}

double KaliqueVocalLabProcessor::getLatencyMilliseconds() const
{
    const auto rate = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;

    // Derived from the parameter, not from getLatencySamples. What the host
    // has been told only catches up on the next message-loop tick, and in
    // that gap the readout would still say 10.7 ms over a signal that was
    // already running flat out. This says what the audio is doing.
    const auto samples = isLowLatency() ? 0 : pitchCorrector.getMaxLatencySamples();

    return 1000.0 * (double) samples / rate;
}

// ---------------------------------------------------------------------------
void KaliqueVocalLabProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const auto channels = juce::jmax (1, getTotalNumOutputChannels());

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = (juce::uint32) samplesPerBlock;
    spec.numChannels = (juce::uint32) channels;

    chain.prepare (spec);
    pitchCorrector.prepare (sampleRate, samplesPerBlock, channels);

    pitchCorrector.setLowLatency (isLowLatency());
    updateReportedLatency();

    // Sized for the engine's full latency whatever mode we are in, so that
    // switching into tracking mode and back never needs a reallocation.
    const auto maxLatency = pitchCorrector.getMaxLatencySamples();

    bypassBuffer.setSize (channels, juce::jmax (samplesPerBlock, maxLatency) + samplesPerBlock + 8,
                          false, true, false);
    dryBuffer.setSize (channels, samplesPerBlock, false, true, false);

    bypassBuffer.clear();
    dryBuffer.clear();
    bypassWrite = 0;

    bypassMix.reset (sampleRate, 0.02);
    bypassMix.setCurrentAndTargetValue (*raw.bypass > 0.5f ? 1.0f : 0.0f);
}

void KaliqueVocalLabProcessor::releaseResources()
{
    chain.reset();
    pitchCorrector.reset();
}

bool KaliqueVocalLabProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& output = layouts.getMainOutputChannelSet();
    const auto& input = layouts.getMainInputChannelSet();

    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;

    // Mono in / stereo out is allowed on purpose: a mono vocal track whose
    // reverb, delay and doubler need somewhere to spread out.
    return input == output || (input == juce::AudioChannelSet::mono()
                               && output == juce::AudioChannelSet::stereo());
}

// ---------------------------------------------------------------------------
void KaliqueVocalLabProcessor::pullParameters()
{
    VocalChain::Params p;

    p.gateThresholdDb     = *raw.gateThreshold;
    p.autoGain            = *raw.autoGain > 0.5f;
    p.inputGainDb         = *raw.inputGain;
    p.highPassHz          = *raw.highPass;
    p.deesserAmount       = *raw.deesser;
    p.lowGainDb           = *raw.lowGain;
    p.lowMidGainDb        = *raw.lowMidGain;
    p.presenceGainDb      = *raw.presenceGain;
    p.airGainDb           = *raw.airGain;
    p.dynLow              = *raw.dynLow;
    p.dynLowMid           = *raw.dynLowMid;
    p.dynPresence         = *raw.dynPresence;
    p.dynAir              = *raw.dynAir;
    p.compThresholdDb     = *raw.compThresh;
    p.compRatio           = *raw.compRatio;
    p.compAttackMs        = *raw.compAttack;
    p.compReleaseMs       = *raw.compRelease;
    p.parallelCompMix     = *raw.parallelCompMix;
    p.saturation          = *raw.saturation;
    p.exciterAmount       = *raw.exciterAmount;
    p.chorusMix           = *raw.chorusMix;
    p.chorusRateHz        = *raw.chorusRateHz;
    p.chorusDepth         = *raw.chorusDepth;
    p.chorusVoices        = 2 + juce::jlimit (0, 2, (int) *raw.chorusVoices);
    p.chorusFeedback      = *raw.chorusFeedback;
    p.chorusSpread        = *raw.chorusSpread;
    p.chorusLowCutHz      = *raw.chorusLowCut;
    p.doublingMix         = *raw.doublingMix;
    p.doublingDetuneCents = *raw.doublingDetune;
    p.doublingDelayMs     = *raw.doublingDelayMs;
    p.reverbMix           = *raw.reverbMix;
    p.reverbDecaySec      = *raw.reverbDecay;
    p.reverbPreDelayMs    = *raw.reverbPreDelayMs;
    p.reverbType          = (VocalChain::ReverbType) juce::jlimit (0, 3, (int) *raw.reverbType);
    p.reverbDamping       = *raw.reverbDamping;
    p.reverbWidth         = *raw.reverbWidth;
    p.reverbLowCutHz      = *raw.reverbLowCut;
    p.reverbHighCutHz     = *raw.reverbHighCut;
    p.reverbModulation    = *raw.reverbMod;
    p.effectDuck          = *raw.effectDuck;
    p.delayMix            = *raw.delayMix;
    p.delayFeedback       = *raw.delayFeedback;
    p.delayDivision       = (VocalChain::DelayDivision) juce::jlimit (0, 6, (int) *raw.delayDivision);
    p.delayRouting        = (VocalChain::DelayRouting) juce::jlimit (0, 2, (int) *raw.delayRouting);
    p.delayTimeMs         = *raw.delayTimeMs;
    p.delayTone           = *raw.delayTone;
    p.delayWobble         = *raw.delayWobble;
    p.delayDrive          = *raw.delayDrive;
    p.width               = *raw.width;
    p.outputGainDb        = *raw.outputGain;
    p.limiterCeilingDb    = *raw.limiterCeiling;
    p.bpm                 = hostBpm;

    chain.setParams (p);

    pitchCorrector.setAmount (*raw.autotuneAmt);
    pitchCorrector.setRetuneMs (*raw.autotuneSpeed);
    pitchCorrector.setKey ((int) *raw.pitchKey);
    pitchCorrector.setScale ((PitchCorrector::Scale) juce::jlimit (0, 4, (int) *raw.pitchScale));
    pitchCorrector.setFormantShiftSemitones (*raw.formantShift);
    pitchCorrector.setLowLatency (*raw.lowLatency > 0.5f);
}

VocalChain::EqSettings KaliqueVocalLabProcessor::staticEqSettings() const
{
    // Read straight from the parameters, not from the running chain: the
    // editor can be open while the host is stopped, and the chain only sees
    // a parameter when a block goes through it.
    VocalChain::EqSettings eq;
    eq.highPassHz     = *raw.highPass;
    eq.lowGainDb      = *raw.lowGain;
    eq.lowMidGainDb   = *raw.lowMidGain;
    eq.presenceGainDb = *raw.presenceGain;
    eq.airGainDb      = *raw.airGain;

    return eq;
}

float KaliqueVocalLabProcessor::getEqMagnitudeDb (float hz) const
{
    const auto rate = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;

    return VocalChain::eqMagnitudeDb (hz, rate, staticEqSettings());
}

float KaliqueVocalLabProcessor::getLiveEqMagnitudeDb (float hz) const
{
    // The band gains come from the chain, which is where the detectors
    // live; the high pass comes from the parameter, because it is not
    // dynamic and the chain may not have seen a block yet.
    auto eq = staticEqSettings();
    eq.lowGainDb      = chain.getAppliedGainDb (VocalChain::Low);
    eq.lowMidGainDb   = chain.getAppliedGainDb (VocalChain::LowMid);
    eq.presenceGainDb = chain.getAppliedGainDb (VocalChain::Presence);
    eq.airGainDb      = chain.getAppliedGainDb (VocalChain::Air);

    const auto rate = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;

    return VocalChain::eqMagnitudeDb (hz, rate, eq);
}

void KaliqueVocalLabProcessor::getEqMagnitudesDb (const float* frequencies, float* out,
                                                  int count) const
{
    const auto rate = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    VocalChain::eqMagnitudesDb (frequencies, out, count, rate, staticEqSettings());
}

void KaliqueVocalLabProcessor::getLiveEqMagnitudesDb (const float* frequencies, float* out,
                                                      int count) const
{
    auto eq = staticEqSettings();
    eq.lowGainDb      = chain.getAppliedGainDb (VocalChain::Low);
    eq.lowMidGainDb   = chain.getAppliedGainDb (VocalChain::LowMid);
    eq.presenceGainDb = chain.getAppliedGainDb (VocalChain::Presence);
    eq.airGainDb      = chain.getAppliedGainDb (VocalChain::Air);

    const auto rate = getSampleRate() > 1000.0 ? getSampleRate() : 48000.0;
    VocalChain::eqMagnitudesDb (frequencies, out, count, rate, eq);
}

bool KaliqueVocalLabProcessor::isEqDynamic() const
{
    return *raw.dynLow > 0.5f || *raw.dynLowMid > 0.5f
        || *raw.dynPresence > 0.5f || *raw.dynAir > 0.5f;
}

float KaliqueVocalLabProcessor::levelDbOf (const juce::AudioBuffer<float>& buffer)
{
    const auto peak = buffer.getMagnitude (0, buffer.getNumSamples());
    return peak > 1.0e-6f ? juce::Decibels::gainToDecibels (peak) : -100.0f;
}

void KaliqueVocalLabProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                             juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto totalIn = getTotalNumInputChannels();
    const auto totalOut = getTotalNumOutputChannels();
    const auto numSamples = buffer.getNumSamples();

    for (int channel = totalIn; channel < totalOut; ++channel)
    {
        // Mono in, stereo out: copy rather than leave silence, so the
        // widening stages downstream have something to work with.
        if (totalIn > 0)
            buffer.copyFrom (channel, 0, buffer, 0, 0, numSamples);
        else
            buffer.clear (channel, 0, numSamples);
    }

    if (numSamples == 0 || totalOut == 0)
        return;

    if (auto* playHead = getPlayHead())
        if (const auto position = playHead->getPosition())
            if (const auto bpm = position->getBpm())
                hostBpm = *bpm;

    pullParameters();
    inputLevelDb.store (levelDbOf (buffer), std::memory_order_relaxed);

    // Keep a delayed copy of the input for the bypass crossfade. Written
    // before anything touches the buffer, read back after the chain has run.
    const auto ringLength = bypassBuffer.getNumSamples();
    const auto latency = juce::jlimit (0, ringLength - 1, getLatencySamples());
    const auto bypassChannels = juce::jmin (totalOut, bypassBuffer.getNumChannels());

    for (int i = 0; i < numSamples; ++i)
    {
        auto readIndex = bypassWrite - latency;

        if (readIndex < 0)
            readIndex += ringLength;

        for (int channel = 0; channel < bypassChannels; ++channel)
        {
            dryBuffer.setSample (channel, i, bypassBuffer.getSample (channel, readIndex));
            bypassBuffer.setSample (channel, bypassWrite, buffer.getSample (channel, i));
        }

        if (++bypassWrite >= ringLength)
            bypassWrite = 0;
    }

    chain.processPreTune (buffer);       // stages 1 - 9
    pitchCorrector.process (buffer);     // stage 10
    chain.processPostTune (buffer);       // stages 11 - 16

    bypassMix.setTargetValue (*raw.bypass > 0.5f ? 1.0f : 0.0f);

    if (bypassMix.isSmoothing() || bypassMix.getCurrentValue() > 0.0f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const auto mix = bypassMix.getNextValue();

            for (int channel = 0; channel < bypassChannels; ++channel)
            {
                const auto wet = buffer.getSample (channel, i);
                const auto dry = dryBuffer.getSample (channel, i);
                buffer.setSample (channel, i, wet + mix * (dry - wet));
            }
        }
    }

    outputLevelDb.store (levelDbOf (buffer), std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
int KaliqueVocalLabProcessor::getNumPrograms()
{
    return juce::jmax (1, (int) PresetLibrary::getAllPresets().size());
}

void KaliqueVocalLabProcessor::setCurrentProgram (int index)
{
    const auto& presets = PresetLibrary::getAllPresets();

    if (! juce::isPositiveAndBelow (index, (int) presets.size()))
        return;

    currentProgram = index;
    loadPresetById (presets[(size_t) index].id);
}

const juce::String KaliqueVocalLabProcessor::getProgramName (int index)
{
    const auto& presets = PresetLibrary::getAllPresets();

    if (! juce::isPositiveAndBelow (index, (int) presets.size()))
        return "Init";

    return presets[(size_t) index].getDisplayName();
}

void KaliqueVocalLabProcessor::loadPresetById (const juce::String& id)
{
    const Preset* preset = PresetLibrary::getPresetById (id);
    std::vector<Preset> userPresets;

    if (preset == nullptr)
    {
        userPresets = PresetLibrary::loadUserPresets();

        for (const auto& candidate : userPresets)
            if (candidate.id == id)
                preset = &candidate;
    }

    if (preset == nullptr)
        return;

    // One transaction so ctrl-Z steps over the whole preset, not 32 knobs.
    undoManager.beginNewTransaction ("Load preset: " + preset->name);

    for (const auto& value : preset->values)
    {
        const char* paramId = nullptr;

        for (const auto& entry : ParamID::presetKeyMap)
            if (value.first == entry.jsonKey)
                paramId = entry.paramId;

        if (paramId == nullptr)
            continue;   // a key this build does not know: ignored, not fatal

        if (auto* parameter = parameters.getParameter (paramId))
            parameter->setValueNotifyingHost (parameter->convertTo0to1 (value.second));
    }

    currentPresetId = id;
    currentProgram = juce::jmax (0, PresetLibrary::indexOfPreset (id));
}

std::vector<std::pair<juce::String, float>> KaliqueVocalLabProcessor::captureCurrentValues() const
{
    std::vector<std::pair<juce::String, float>> values;
    values.reserve ((size_t) ParamID::numPresetParameters);

    for (const auto& entry : ParamID::presetKeyMap)
        if (auto* parameter = parameters.getParameter (entry.paramId))
            values.emplace_back (entry.jsonKey,
                                 parameter->convertFrom0to1 (parameter->getValue()));

    return values;
}

juce::String KaliqueVocalLabProcessor::getCurrentPresetId() const       { return currentPresetId; }
void KaliqueVocalLabProcessor::setCurrentPresetId (const juce::String& id) { currentPresetId = id; }

// ---------------------------------------------------------------------------
void KaliqueVocalLabProcessor::beginMorph()
{
    morphBase = captureCurrentValues();
}

void KaliqueVocalLabProcessor::setMorph (const juce::String& presetId, float amount)
{
    const auto* target = PresetLibrary::getPresetById (presetId);

    if (target == nullptr || morphBase.empty())
        return;

    const auto blend = juce::jlimit (0.0f, 1.0f, amount);

    for (const auto& base : morphBase)
    {
        auto* parameter = parameters.getParameter (
            [&base]
            {
                for (const auto& entry : ParamID::presetKeyMap)
                    if (base.first == entry.jsonKey)
                        return juce::String (entry.paramId);

                return juce::String();
            }());

        if (parameter == nullptr)
            continue;

        auto wanted = base.second;

        for (const auto& value : target->values)
        {
            if (value.first == base.first)
            {
                // Linear in the parameter's own units, which for the gain
                // controls means linear in decibels - the scale a producer
                // hears a blend on.
                wanted = base.second + blend * (value.second - base.second);
                break;
            }
        }

        parameter->setValueNotifyingHost (parameter->convertTo0to1 (wanted));
    }
}

void KaliqueVocalLabProcessor::endMorph()
{
    morphBase.clear();
}

// ---------------------------------------------------------------------------
juce::var KaliqueVocalLabProcessor::getUiProperty (const juce::Identifier& name,
                                                   const juce::var& fallback) const
{
    return parameters.state.getProperty (name, fallback);
}

void KaliqueVocalLabProcessor::setUiProperty (const juce::Identifier& name, const juce::var& value)
{
    parameters.state.setProperty (name, value, nullptr);
}

// ---------------------------------------------------------------------------
void KaliqueVocalLabProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = parameters.copyState();

    // Stored alongside the parameters so a project saved by a later build
    // can be recognised rather than silently misread.
    state.setProperty ("pluginVersion", JucePlugin_VersionString, nullptr);
    state.setProperty ("presetLibraryVersion", PresetLibrary::getLibraryVersion(), nullptr);
    state.setProperty ("presetId", currentPresetId, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void KaliqueVocalLabProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr || ! xml->hasTagName (parameters.state.getType()))
        return;

    const auto state = juce::ValueTree::fromXml (*xml);

    if (! state.isValid())
        return;

    parameters.replaceState (state);
    currentPresetId = state.getProperty ("presetId", "").toString();
    currentProgram = juce::jmax (0, PresetLibrary::indexOfPreset (currentPresetId));
}

juce::AudioProcessorEditor* KaliqueVocalLabProcessor::createEditor()
{
    return new KaliqueVocalLabEditor (*this);
}
} // namespace KVL

// ---------------------------------------------------------------------------
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KVL::KaliqueVocalLabProcessor();
}
