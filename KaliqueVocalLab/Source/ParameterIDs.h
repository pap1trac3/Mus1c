#pragma once

/**
    Every APVTS parameter ID in one place.

    These strings are written into FL Studio project files the moment Kalique
    automates a control, and presets.json keys map onto them, so they are a
    compatibility surface. Add IDs, never rename or repurpose them.

    The first 32 are the preset parameters and match presets.json v0.4.0.
    The five after that are plug-in state that presets deliberately do not
    carry: key and scale are a property of the song, not of a vocal sound,
    and bypass and auto-gain are workflow switches.
*/
namespace KVL::ParamID
{
    // --- v0.3.0 original twenty, unchanged -----------------------------------
    inline constexpr auto inputGain     = "inputGain";
    inline constexpr auto highPass      = "highPass";
    inline constexpr auto lowGain       = "lowGain";
    inline constexpr auto lowMidGain    = "lowMidGain";
    inline constexpr auto presenceGain  = "presenceGain";
    inline constexpr auto airGain       = "airGain";
    inline constexpr auto deesser       = "deesser";
    inline constexpr auto compThresh    = "compThresh";
    inline constexpr auto compRatio     = "compRatio";
    inline constexpr auto compAttack    = "compAttack";
    inline constexpr auto compRelease   = "compRelease";
    inline constexpr auto saturation    = "saturation";
    inline constexpr auto autotuneAmt   = "autotuneAmt";
    inline constexpr auto autotuneSpeed = "autotuneSpeed";
    inline constexpr auto reverbMix     = "reverbMix";
    inline constexpr auto reverbDecay   = "reverbDecay";
    inline constexpr auto delayMix      = "delayMix";
    inline constexpr auto delayFeedback = "delayFeedback";
    inline constexpr auto width         = "width";
    inline constexpr auto outputGain    = "outputGain";

    // --- v0.4.0 additions ----------------------------------------------------
    inline constexpr auto chorusMix        = "chorusMix";
    inline constexpr auto chorusRateHz     = "chorusRateHz";
    inline constexpr auto chorusDepth      = "chorusDepth";
    inline constexpr auto doublingMix      = "doublingMix";
    inline constexpr auto doublingDetune   = "doublingDetuneCents";
    inline constexpr auto doublingDelayMs  = "doublingDelayMs";
    inline constexpr auto reverbType       = "reverbType";
    inline constexpr auto reverbPreDelayMs = "reverbPreDelayMs";
    inline constexpr auto gateThreshold    = "gateThresholdDb";
    inline constexpr auto exciterAmount    = "exciterAmount";
    inline constexpr auto parallelCompMix  = "parallelCompMix";
    inline constexpr auto limiterCeiling   = "limiterCeilingDb";

    // --- v0.5.0: dynamic EQ --------------------------------------------------
    //
    // Deliberately NOT preset parameters. presets.json is the user's own
    // file and all 36 presets were authored against its 32 keys; adding keys
    // would mean inventing a dynamic setting for every one of them. These
    // default to 0, at which the bands behave exactly as they did in 0.4.0,
    // so every existing preset still sounds identical.
    inline constexpr auto dynLow        = "dynLow";
    inline constexpr auto dynLowMid     = "dynLowMid";
    inline constexpr auto dynPresence   = "dynPresence";
    inline constexpr auto dynAir        = "dynAir";

    // --- v0.8.0: the chorus, delay and reverb in detail ----------------------
    //
    // Not preset parameters, for the same reason as the dynamic EQ: all 36
    // presets were authored against the 32 keys in presets.json, which is
    // the user's own file. Every one of these defaults to the value the
    // effect already used, so loading any factory preset gives the sound it
    // always gave.
    inline constexpr auto chorusVoices    = "chorusVoices";
    inline constexpr auto chorusFeedback  = "chorusFeedback";
    inline constexpr auto chorusSpread    = "chorusSpread";
    inline constexpr auto chorusLowCut    = "chorusLowCut";

    inline constexpr auto delayDivision   = "delayDivision";
    inline constexpr auto delayTimeMs     = "delayTimeMs";
    inline constexpr auto delayRouting    = "delayRouting";
    inline constexpr auto delayTone       = "delayTone";
    inline constexpr auto delayWobble     = "delayWobble";
    inline constexpr auto delayDrive      = "delayDrive";

    inline constexpr auto reverbDamping   = "reverbDamping";
    inline constexpr auto reverbWidth     = "reverbWidth";
    inline constexpr auto reverbLowCut    = "reverbLowCut";
    inline constexpr auto reverbHighCut   = "reverbHighCut";
    inline constexpr auto reverbMod       = "reverbMod";

    inline constexpr auto effectDuck      = "effectDuck";

    // --- Plug-in state, not carried by presets -------------------------------
    inline constexpr auto pitchKey     = "pitchKey";
    inline constexpr auto pitchScale   = "pitchScale";
    inline constexpr auto formantShift = "formantShift";
    inline constexpr auto autoGain     = "autoGain";
    inline constexpr auto bypass       = "bypass";

    /**
        Tracking mode. Not automatable, deliberately.

        Flipping it changes the plug-in's reported latency, which makes the
        host rebuild its delay compensation. That is fine when a person
        presses a button between takes and bad if an automation lane does
        it on every bar.
    */
    inline constexpr auto lowLatency   = "lowLatency";

    /** The 32 preset parameters, in presets.json's own key order. */
    struct PresetKeyMap { const char* jsonKey; const char* paramId; };

    inline constexpr PresetKeyMap presetKeyMap[] = {
        { "airGainDb",           airGain },
        { "autotuneAmount",      autotuneAmt },
        { "autotuneSpeedMs",     autotuneSpeed },
        { "chorusDepth",         chorusDepth },
        { "chorusMix",           chorusMix },
        { "chorusRateHz",        chorusRateHz },
        { "compAttackMs",        compAttack },
        { "compRatio",           compRatio },
        { "compReleaseMs",       compRelease },
        { "compThresholdDb",     compThresh },
        { "deesserAmount",       deesser },
        { "delayFeedback",       delayFeedback },
        { "delayMix",            delayMix },
        { "doublingDelayMs",     doublingDelayMs },
        { "doublingDetuneCents", doublingDetune },
        { "doublingMix",         doublingMix },
        { "exciterAmount",       exciterAmount },
        { "gateThresholdDb",     gateThreshold },
        { "highPassHz",          highPass },
        { "inputGainDb",         inputGain },
        { "limiterCeilingDb",    limiterCeiling },
        { "lowGainDb",           lowGain },
        { "lowMidGainDb",        lowMidGain },
        { "outputGainDb",        outputGain },
        { "parallelCompMix",     parallelCompMix },
        { "presenceGainDb",      presenceGain },
        { "reverbDecaySec",      reverbDecay },
        { "reverbMix",           reverbMix },
        { "reverbPreDelayMs",    reverbPreDelayMs },
        { "reverbType",          reverbType },
        { "saturation",          saturation },
        { "width",               width }
    };

    inline constexpr int numPresetParameters = 32;
}
