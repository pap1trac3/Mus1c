/**
    Kalique Vocal Lab - offline verification harness.

    Runs the checklist from section 10 of the brief against the real
    processor, printing one PASS or FAIL line per check and exiting non-zero
    if anything failed. Every threshold in here is the one the brief names;
    where the brief names none, the threshold is stated in a comment next to
    the check so it can be argued with.

    Not a substitute for listening. It proves the plug-in does not crash,
    does not produce NaN, does not click and does snap pitch to the scale.
    Whether it sounds good is Kalique's call, not this program's.
*/

#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <cmath>
#include <cstdio>
#include <array>
#include <vector>

namespace
{
int checksRun = 0;
int checksFailed = 0;

void report (const char* name, bool passed, const juce::String& detail)
{
    ++checksRun;

    if (! passed)
        ++checksFailed;

    std::printf ("%-46s %s  %s\n", name, passed ? "PASS" : "FAIL", detail.toRawUTF8());
    std::fflush (stdout);
}

constexpr double sineLevelDb = -12.0;

float dbOf (float gain)
{
    return gain > 1.0e-7f ? juce::Decibels::gainToDecibels (gain) : -144.0f;
}

void setParameter (KVL::KaliqueVocalLabProcessor& processor, const char* id, float value)
{
    if (auto* parameter = processor.getParameters().getParameter (id))
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (value));
    else
        std::printf ("  (no such parameter: %s)\n", id);
}

/** Sets every effect that colours pitch or level out of the way. */
void makeChainTransparent (KVL::KaliqueVocalLabProcessor& processor)
{
    using namespace KVL::ParamID;

    for (const auto* id : { reverbMix, delayMix, chorusMix, doublingMix, saturation,
                            exciterAmount, parallelCompMix, deesser, width })
        setParameter (processor, id, 0.0f);

    setParameter (processor, gateThreshold, -80.0f);
    setParameter (processor, compThresh, 0.0f);
    setParameter (processor, highPass, 20.0f);
    setParameter (processor, limiterCeiling, 0.0f);

    for (const auto* id : { lowGain, lowMidGain, presenceGain, airGain, inputGain, outputGain })
        setParameter (processor, id, 0.0f);
}

/**
    Renders a generated signal through the processor.

    @param generate  called per sample with the sample index, returns the mono
                     input value. A lambda rather than a buffer so a sweep can
                     be generated without allocating one first.
*/
std::vector<float> render (KVL::KaliqueVocalLabProcessor& processor,
                           double sampleRate, int blockSize, int totalSamples,
                           const std::function<float (int)>& generate,
                           const std::function<void (int)>& beforeBlock = {})
{
    processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);

    std::vector<float> output;
    output.reserve ((size_t) totalSamples);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    for (int position = 0; position < totalSamples; position += blockSize)
    {
        const auto numSamples = juce::jmin (blockSize, totalSamples - position);
        buffer.setSize (2, blockSize, false, false, true);
        buffer.clear();

        for (int i = 0; i < numSamples; ++i)
        {
            const auto value = generate (position + i);
            buffer.setSample (0, i, value);
            buffer.setSample (1, i, value);
        }

        if (beforeBlock)
            beforeBlock (position);

        juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), 2, numSamples);
        processor.processBlock (view, midi);

        for (int i = 0; i < numSamples; ++i)
            output.push_back (view.getSample (0, i));
    }

    processor.releaseResources();
    return output;
}

bool allFinite (const std::vector<float>& samples)
{
    for (const auto value : samples)
        if (! std::isfinite (value))
            return false;

    return true;
}

float peakOf (const std::vector<float>& samples, size_t from = 0)
{
    auto peak = 0.0f;

    for (auto i = from; i < samples.size(); ++i)
        peak = juce::jmax (peak, std::abs (samples[i]));

    return peak;
}

float rmsOf (const std::vector<float>& samples, size_t from, size_t length)
{
    if (from >= samples.size())
        return 0.0f;

    const auto until = juce::jmin (from + length, samples.size());
    auto sum = 0.0;

    for (auto i = from; i < until; ++i)
        sum += (double) samples[i] * (double) samples[i];

    return until > from ? (float) std::sqrt (sum / (double) (until - from)) : 0.0f;
}

float meanOf (const std::vector<float>& samples, size_t from = 0)
{
    if (from >= samples.size())
        return 0.0f;

    auto sum = 0.0;

    for (auto i = from; i < samples.size(); ++i)
        sum += samples[i];

    return (float) (sum / (double) (samples.size() - from));
}

/**
    Fundamental frequency by autocorrelation over a window.

    Parabolic interpolation around the winning lag, because at 220 Hz and
    48 kHz one lag is about 1 Hz and the test needs to tell 233 Hz from
    236 Hz.
*/
double measureFrequency (const std::vector<float>& samples, size_t from, size_t length,
                         double sampleRate, double minHz, double maxHz)
{
    if (from + length > samples.size())
        return 0.0;

    const auto minLag = (int) (sampleRate / maxHz);
    const auto maxLag = (int) (sampleRate / minHz);

    auto bestLag = minLag;
    auto bestValue = -1.0e30;
    std::vector<double> correlation ((size_t) (maxLag + 2), 0.0);

    for (auto lag = minLag; lag <= maxLag; ++lag)
    {
        auto sum = 0.0;

        for (size_t i = 0; i + (size_t) lag < length; ++i)
            sum += (double) samples[from + i] * (double) samples[from + i + (size_t) lag];

        correlation[(size_t) lag] = sum;

        if (sum > bestValue)
        {
            bestValue = sum;
            bestLag = lag;
        }
    }

    auto refined = (double) bestLag;

    if (bestLag > minLag && bestLag < maxLag)
    {
        const auto a = correlation[(size_t) bestLag - 1];
        const auto b = correlation[(size_t) bestLag];
        const auto c = correlation[(size_t) bestLag + 1];
        const auto denominator = a - 2.0 * b + c;

        if (std::abs (denominator) > 1.0e-12)
            refined += 0.5 * (a - c) / denominator;
    }

    return refined > 0.0 ? sampleRate / refined : 0.0;
}

/**
    Peak level above 5 kHz, where a click shows up and a 1 kHz tone does not.

    Three cascaded biquads, not one: a single second-order section only
    attenuates 1 kHz by about 28 dB, so measuring a -12 dBFS test tone
    through it bottoms out at -40 dBFS - exactly the threshold being tested,
    which would make the measurement its own answer. Three sections put the
    floor near -110 dBFS, well clear of anything the plug-in does.
*/
float highFrequencyPeak (const std::vector<float>& samples, size_t from, size_t to,
                         double sampleRate)
{
    std::array<juce::IIRFilter, 3> filters;

    for (auto& filter : filters)
        filter.setCoefficients (juce::IIRCoefficients::makeHighPass (sampleRate, 5000.0));

    auto peak = 0.0f;
    const auto until = juce::jmin (to, samples.size());

    for (size_t i = 0; i < samples.size(); ++i)
    {
        auto value = samples[i];

        for (auto& filter : filters)
            filter.processSamples (&value, 1);

        if (i >= from && i < until)
            peak = juce::jmax (peak, std::abs (value));
    }

    return peak;
}

// ---------------------------------------------------------------------------
void testSineThrough (double sampleRate, int blockSize)
{
    KVL::KaliqueVocalLabProcessor processor;

    const auto amplitude = juce::Decibels::decibelsToGain ((float) sineLevelDb);
    const auto totalSamples = (int) (sampleRate * 2.0);

    const auto output = render (processor, sampleRate, blockSize, totalSamples,
        [amplitude, sampleRate] (int i)
        {
            return amplitude * std::sin (juce::MathConstants<double>::twoPi * 1000.0
                                         * (double) i / sampleRate);
        });

    // Skip the first 200 ms: latency priming and the smoothers settling are
    // not a fault, and measuring them as one would be a false failure.
    const auto settled = (size_t) (sampleRate * 0.2);

    const auto finite = allFinite (output);
    const auto peak = peakOf (output, settled);
    const auto dc = meanOf (output, settled);
    const auto measured = measureFrequency (output, settled, (size_t) (sampleRate * 0.1),
                                            sampleRate, 500.0, 2000.0);

    report ("1 kHz sine: finite output", finite, {});

    report ("1 kHz sine: level in -30..0 dBFS",
            dbOf (peak) > -30.0f && dbOf (peak) <= 0.0f,
            juce::String (dbOf (peak), 2) + " dBFS");

    // -60 dBFS of DC: below this a resting woofer does not move and no
    // downstream stage loses headroom to it.
    report ("1 kHz sine: no DC offset",
            std::abs (dc) < 0.001f,
            "mean " + juce::String (dbOf (std::abs (dc)), 1) + " dBFS");

    report ("1 kHz sine: frequency preserved",
            std::abs (measured - 1000.0) < 15.0,
            juce::String (measured, 1) + " Hz");
}

void testAllPresets()
{
    const auto& presets = KVL::PresetLibrary::getAllPresets();
    report ("Preset library: 36 presets parsed", presets.size() == 36,
            juce::String ((int) presets.size()) + " presets");

    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 512;
    const auto amplitude = juce::Decibels::decibelsToGain ((float) sineLevelDb);

    juce::StringArray nonFinite, outOfRange;

    for (const auto& preset : presets)
    {
        KVL::KaliqueVocalLabProcessor processor;
        processor.loadPresetById (preset.id);

        const auto output = render (processor, sampleRate, blockSize,
                                    (int) (sampleRate * 1.0),
            [amplitude] (int i)
            {
                // A vibrato-ish tone rather than a steady one: it moves the
                // pitch corrector, the de-esser and the compressor, so a
                // preset that only misbehaves when something modulates is
                // not given a free pass.
                const auto t = (double) i / sampleRate;
                const auto hz = 220.0 * std::pow (2.0, 0.04 * std::sin (juce::MathConstants<double>::twoPi * 5.0 * t));
                return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi * hz * t);
            });

        if (! allFinite (output))
            nonFinite.add (preset.id);

        const auto settled = (size_t) (sampleRate * 0.25);
        const auto level = dbOf (peakOf (output, settled));

        if (level < -30.0f || level > 0.0f)
            outOfRange.add (preset.id + " (" + juce::String (level, 1) + " dB)");
    }

    report ("All presets: no NaN or inf", nonFinite.isEmpty(),
            nonFinite.isEmpty() ? juce::String ("36/36 clean") : nonFinite.joinIntoString (", "));

    report ("All presets: level within -30..0 dBFS", outOfRange.isEmpty(),
            outOfRange.isEmpty() ? juce::String ("36/36 in range")
                                 : outOfRange.joinIntoString ("; "));
}

void testSampleRatesAndBlockSizes()
{
    const double rates[] = { 44100.0, 48000.0, 96000.0 };
    const int blocks[] = { 64, 128, 256, 512, 1024 };
    const auto amplitude = juce::Decibels::decibelsToGain ((float) sineLevelDb);

    juce::StringArray failures;

    for (const auto rate : rates)
    {
        for (const auto block : blocks)
        {
            KVL::KaliqueVocalLabProcessor processor;
            processor.loadPresetById (KVL::PresetLibrary::getAllPresets().front().id);

            const auto output = render (processor, rate, block, (int) (rate * 0.5),
                [amplitude, rate] (int i)
                {
                    return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi
                                                         * 220.0 * (double) i / rate);
                });

            if (! allFinite (output) || output.empty())
                failures.add (juce::String (rate, 0) + "/" + juce::String (block));
        }
    }

    report ("Sample rate and block size sweep", failures.isEmpty(),
            failures.isEmpty() ? juce::String ("15 combinations clean")
                               : failures.joinIntoString (", "));
}

void testLatency()
{
    KVL::KaliqueVocalLabProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    const auto samples = processor.getLatencySamples();
    const auto milliseconds = 1000.0 * (double) samples / 48000.0;

    processor.releaseResources();

    report ("Reported latency under 50 ms at 48 kHz",
            milliseconds < 50.0 && samples > 0,
            juce::String (samples) + " samples, " + juce::String (milliseconds, 2) + " ms");
}

void testBypassClick()
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 256;

    KVL::KaliqueVocalLabProcessor processor;
    makeChainTransparent (processor);
    setParameter (processor, KVL::ParamID::autotuneAmt, 0.0f);

    const auto amplitude = juce::Decibels::decibelsToGain ((float) sineLevelDb);
    const auto totalSamples = (int) (sampleRate * 2.0);
    const auto toggleAt = (int) (sampleRate * 1.0);

    auto* bypass = processor.getParameters().getParameter (KVL::ParamID::bypass);

    const auto output = render (processor, sampleRate, blockSize, totalSamples,
        [amplitude, sampleRate] (int i)
        {
            return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi
                                                 * 1000.0 * (double) i / sampleRate);
        },
        [bypass, toggleAt] (int position)
        {
            if (bypass != nullptr && position >= toggleAt)
                bypass->setValueNotifyingHost (1.0f);
        });

    // A click is broadband and brief. The test tone is at 1 kHz, so energy
    // above 5 kHz is either a click or the chain's own distortion - and the
    // chain's distortion is there the whole time, so it is measured away
    // from the switch and subtracted. Judging the absolute figure alone
    // would fail a plug-in for its steady-state harmonics and pass one whose
    // click was buried in them.
    const auto window = (size_t) (sampleRate * 0.05);
    const auto baseline = highFrequencyPeak (output, (size_t) (sampleRate * 0.4),
                                             (size_t) (sampleRate * 0.4) + window, sampleRate);
    const auto atSwitch = highFrequencyPeak (output, (size_t) toggleAt - window / 2,
                                             (size_t) toggleAt + window, sampleRate);

    const auto excessDb = dbOf (atSwitch) - dbOf (baseline);

    report ("Bypass switch: no click above -40 dBFS",
            dbOf (atSwitch) < -40.0f || excessDb < 3.0f,
            "HF at switch " + juce::String (dbOf (atSwitch), 1) + " dBFS, steady "
            + juce::String (dbOf (baseline), 1) + " dBFS, excess "
            + juce::String (excessDb, 1) + " dB");

    report ("Bypass switch: output matches the dry signal",
            std::abs (dbOf (peakOf (output, (size_t) (sampleRate * 1.5)))
                      - (float) sineLevelDb) < 1.5f,
            juce::String (dbOf (peakOf (output, (size_t) (sampleRate * 1.5))), 2)
            + " dBFS bypassed, " + juce::String (sineLevelDb, 1) + " dBFS in");
}

void testPitchSnap()
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 512;

    KVL::KaliqueVocalLabProcessor processor;
    makeChainTransparent (processor);

    setParameter (processor, KVL::ParamID::autotuneAmt, 100.0f);
    setParameter (processor, KVL::ParamID::autotuneSpeed, 0.0f);
    setParameter (processor, KVL::ParamID::pitchKey, 0.0f);     // C
    setParameter (processor, KVL::ParamID::pitchScale, 0.0f);   // Major

    const auto amplitude = juce::Decibels::decibelsToGain ((float) sineLevelDb);
    const auto seconds = 4.0;
    const auto totalSamples = (int) (sampleRate * seconds);

    // 220 Hz (A3) up to 233.08 Hz (A#3). A is in C major and A# is not, so
    // the correct behaviour is to stay on A until the input is nearer B,
    // never to track the sweep through the gap.
    auto phase = 0.0;

    const auto output = render (processor, sampleRate, blockSize, totalSamples,
        [&phase, amplitude, sampleRate, seconds] (int i)
        {
            const auto t = (double) i / sampleRate;
            const auto hz = 220.0 * std::pow (233.082 / 220.0, juce::jlimit (0.0, 1.0, t / seconds));
            phase += hz / sampleRate;

            if (phase >= 1.0)
                phase -= std::floor (phase);

            return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
        });

    struct Probe { double atSeconds; double inputHz; };

    // Sampled late in the sweep, where the input is furthest from A and a
    // plug-in that was only passing audio through would be obvious.
    const Probe probes[] = { { 0.8, 221.2 }, { 2.0, 226.4 }, { 3.6, 231.6 } };

    juce::StringArray results;
    auto allSnapped = true;

    for (const auto& probe : probes)
    {
        const auto from = (size_t) (sampleRate * probe.atSeconds);
        const auto measured = measureFrequency (output, from, (size_t) (sampleRate * 0.25),
                                                sampleRate, 150.0, 400.0);

        const auto centsFromA = 1200.0 * std::log2 (measured / 220.0);
        const auto centsFromB = 1200.0 * std::log2 (measured / 246.942);

        // Within 35 cents of a scale note counts as snapped: Rubber Band's
        // own shift accuracy and the autocorrelation estimate together are
        // worth a few cents, and a quarter tone is 50.
        const auto snapped = std::abs (centsFromA) < 35.0 || std::abs (centsFromB) < 35.0;
        allSnapped = allSnapped && snapped;

        results.add (juce::String (probe.inputHz, 1) + " -> " + juce::String (measured, 1)
                     + " Hz (" + juce::String (centsFromA, 0) + " cents from A)");
    }

    report ("Pitch snap: output lands on a scale note", allSnapped,
            results.joinIntoString ("; "));

    // The point of the test: the output must not simply follow the input.
    const auto lastFrom = (size_t) (sampleRate * 3.6);
    const auto lastMeasured = measureFrequency (output, lastFrom, (size_t) (sampleRate * 0.25),
                                                sampleRate, 150.0, 400.0);

    report ("Pitch snap: output is not the input",
            std::abs (lastMeasured - 231.6) > 4.0,
            "input 231.6 Hz, output " + juce::String (lastMeasured, 1) + " Hz");
}

void testPitchBypassAtZeroAmount()
{
    constexpr auto sampleRate = 48000.0;

    KVL::KaliqueVocalLabProcessor processor;
    makeChainTransparent (processor);
    setParameter (processor, KVL::ParamID::autotuneAmt, 0.0f);

    const auto amplitude = juce::Decibels::decibelsToGain ((float) sineLevelDb);

    const auto output = render (processor, sampleRate, 512, (int) (sampleRate * 1.5),
        [amplitude, sampleRate] (int i)
        {
            return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi
                                                 * 233.082 * (double) i / sampleRate);
        });

    const auto measured = measureFrequency (output, (size_t) (sampleRate * 0.5),
                                            (size_t) (sampleRate * 0.25), sampleRate,
                                            150.0, 400.0);

    // At Amount 0 an off-scale note must come out untouched: a plug-in that
    // corrects when the user asked for no correction is broken whichever
    // direction it moves the note.
    report ("Amount 0: off-scale note left alone",
            std::abs (measured - 233.082) < 2.0,
            "233.1 Hz in, " + juce::String (measured, 1) + " Hz out");
}

// ---------------------------------------------------------------------------
/**
    Renders a tone that is quiet for six seconds and then 12 dB louder, and
    reports the gain the EQ applied in each stretch.

    Six seconds of lead-in, not one: the slow envelope has a 1.5 second time
    constant, and a shorter run would measure it still climbing and read
    that as the band acting.

    @param gainId   the band's gain parameter
    @param dynId    the band's Dynamic parameter, or nullptr to leave it at 0
*/
struct DynamicResult { float quietDb = 0.0f, loudDb = 0.0f; };

DynamicResult measureBand (const char* gainId, const char* dynId,
                           float gainDb, float dynAmount, double toneHz)
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto burstSeconds = 6.0;
    constexpr auto totalSeconds = 7.0;

    KVL::KaliqueVocalLabProcessor processor;
    makeChainTransparent (processor);
    setParameter (processor, KVL::ParamID::autotuneAmt, 0.0f);
    setParameter (processor, gainId, gainDb);

    if (dynId != nullptr)
        setParameter (processor, dynId, dynAmount);

    // 12 dB is exactly the excess at which a dynamic band is defined to act
    // in full, so the loud stretch should reach the knob setting and no
    // further.
    const auto quiet = juce::Decibels::decibelsToGain (-30.0f);
    const auto loud = juce::Decibels::decibelsToGain (-18.0f);
    const auto burstAt = sampleRate * burstSeconds;

    const auto output = render (processor, sampleRate, 256, (int) (sampleRate * totalSeconds),
        [quiet, loud, burstAt, toneHz] (int i)
        {
            const auto amplitude = (double) i < burstAt ? quiet : loud;
            return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi
                                                 * toneHz * (double) i / sampleRate);
        });

    // A sine's RMS is its amplitude over root two, so the applied gain is
    // the ratio of measured RMS to that.
    const auto expectedQuiet = quiet / std::sqrt (2.0f);
    const auto expectedLoud = loud / std::sqrt (2.0f);

    const auto quietRms = rmsOf (output, (size_t) (sampleRate * 5.4), (size_t) (sampleRate * 0.5));

    // 60 to 260 ms after the step: the fast envelope is up and the slow one
    // has barely moved.
    const auto loudRms = rmsOf (output, (size_t) (sampleRate * (burstSeconds + 0.06)),
                                (size_t) (sampleRate * 0.2));

    return { dbOf (quietRms) - dbOf (expectedQuiet), dbOf (loudRms) - dbOf (expectedLoud) };
}

void testDynamicEq()
{
    // Each band is measured twice, static and dynamic, and the two are
    // compared. Comparing the dynamic run against the knob setting directly
    // would be wrong for the shelves: a high shelf cornered at 11 kHz is
    // not yet at its full gain at the 13 kHz test tone, and that shortfall
    // belongs to the shelf, not to the dynamics. Measuring the static run
    // the same way cancels it.
    const auto staticCut = measureBand (KVL::ParamID::lowMidGain, nullptr, -9.0f, 0.0f, 350.0);
    const auto dynamicCut = measureBand (KVL::ParamID::lowMidGain, KVL::ParamID::dynLowMid,
                                         -9.0f, 100.0f, 350.0);

    report ("Dynamic 0: band ignores level",
            std::abs (staticCut.quietDb + 9.0f) < 1.0f
                && std::abs (staticCut.loudDb - staticCut.quietDb) < 0.5f,
            "quiet " + juce::String (staticCut.quietDb, 1) + " dB, loud "
            + juce::String (staticCut.loudDb, 1) + " dB, knob -9.0 dB");

    report ("Dynamic cut: quiet passage left alone",
            std::abs (dynamicCut.quietDb) < 1.5f,
            juce::String (dynamicCut.quietDb, 1) + " dB applied, knob -9.0 dB");

    report ("Dynamic cut: loud passage reaches the knob",
            std::abs (dynamicCut.loudDb - staticCut.loudDb) < 2.5f,
            juce::String (dynamicCut.loudDb, 1) + " dB applied against "
            + juce::String (staticCut.loudDb, 1) + " dB static");

    const auto staticBoost = measureBand (KVL::ParamID::airGain, nullptr, 9.0f, 0.0f, 13000.0);
    const auto dynamicBoost = measureBand (KVL::ParamID::airGain, KVL::ParamID::dynAir,
                                           9.0f, 100.0f, 13000.0);

    report ("Dynamic boost: quiet passage keeps the lift",
            std::abs (dynamicBoost.quietDb - staticBoost.quietDb) < 1.5f,
            juce::String (dynamicBoost.quietDb, 1) + " dB applied against "
            + juce::String (staticBoost.quietDb, 1) + " dB static");

    report ("Dynamic boost: loud passage withdraws the lift",
            std::abs (dynamicBoost.loudDb) < 1.5f,
            juce::String (dynamicBoost.loudDb, 1) + " dB applied against "
            + juce::String (staticBoost.loudDb, 1) + " dB static");

    // --- the presets must be untouched by all of this -----------------------
    KVL::KaliqueVocalLabProcessor fresh;

    const auto allZero = *fresh.getParameters().getRawParameterValue (KVL::ParamID::dynLow) == 0.0f
                      && *fresh.getParameters().getRawParameterValue (KVL::ParamID::dynLowMid) == 0.0f
                      && *fresh.getParameters().getRawParameterValue (KVL::ParamID::dynPresence) == 0.0f
                      && *fresh.getParameters().getRawParameterValue (KVL::ParamID::dynAir) == 0.0f;

    report ("Dynamic controls default to off", allZero,
            allZero ? "every factory preset sounds as it did in 0.4.0" : "a default is not zero");
}

void testSpectrumTap()
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto toneHz = 1000.0;

    KVL::KaliqueVocalLabProcessor processor;
    makeChainTransparent (processor);
    setParameter (processor, KVL::ParamID::autotuneAmt, 0.0f);

    // The editor normally does this when it opens.
    processor.getSpectrumTap().setActive (true);

    const auto amplitude = juce::Decibels::decibelsToGain (-12.0f);

    render (processor, sampleRate, 512, (int) (sampleRate * 0.5),
        [amplitude] (int i)
        {
            return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi
                                                 * toneHz * (double) i / sampleRate);
        });

    auto& tap = processor.getSpectrumTap();
    const auto gotFrame = tap.pull();

    report ("Analyser: a frame reaches the display", gotFrame,
            gotFrame ? juce::String ("one window transformed") : juce::String ("no frame"));

    if (! gotFrame)
        return;

    auto peakBin = 0;
    auto peak = 0.0f;

    for (int bin = 1; bin < KVL::SpectrumTap::numBins; ++bin)
    {
        if (tap.getMagnitude (bin) > peak)
        {
            peak = tap.getMagnitude (bin);
            peakBin = bin;
        }
    }

    const auto peakHz = KVL::SpectrumTap::frequencyOfBin (peakBin, sampleRate);
    const auto binWidth = sampleRate / KVL::SpectrumTap::fftSize;

    report ("Analyser: the loudest bin is the tone",
            std::abs (peakHz - toneHz) <= binWidth * 1.5,
            juce::String (peakHz, 1) + " Hz, bin width " + juce::String (binWidth, 1) + " Hz");

    // A -12 dBFS sine should read as -12 dB in its own bin, not as some
    // arbitrary number: the window's coherent gain and the transform's
    // scaling are both taken out in SpectrumTap::pull.
    report ("Analyser: magnitude is calibrated",
            std::abs (dbOf (peak) + 12.0f) < 2.0f,
            juce::String (dbOf (peak), 1) + " dB for a -12 dBFS tone");
}

void testExtremeSettings()
{
    constexpr auto sampleRate = 48000.0;

    KVL::KaliqueVocalLabProcessor processor;

    // Every continuous control at its maximum at once. Nobody would mix like
    // this, but automation can get there, and it must not produce NaN or
    // exceed the ceiling.
    for (const auto& entry : KVL::ParamID::presetKeyMap)
        if (auto* parameter = processor.getParameters().getParameter (entry.paramId))
            parameter->setValueNotifyingHost (1.0f);

    setParameter (processor, KVL::ParamID::limiterCeiling, -1.0f);

    const auto output = render (processor, sampleRate, 512, (int) (sampleRate * 1.5),
        [sampleRate] (int i)
        {
            const auto t = (double) i / sampleRate;
            return 0.9f * (float) std::sin (juce::MathConstants<double>::twoPi * 180.0 * t);
        });

    const auto peak = peakOf (output, (size_t) (sampleRate * 0.25));

    report ("All controls at maximum: finite", allFinite (output), {});

    report ("All controls at maximum: ceiling held",
            dbOf (peak) <= -0.5f,
            juce::String (dbOf (peak), 2) + " dBFS against a -1 dB ceiling");
}

/**
    Wall-clock cost of one instance, reported as a share of one core.

    Measured twice, because the two figures answer different questions: with
    pitch correction off, how much does the chain cost; with it on, how much
    does Rubber Band cost on top. A single combined number hides which half
    to optimise.
*/
double measureCpu (const char* label, bool pitchOn, bool dynamicOn = false, bool analyserOn = false)
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 512;
    constexpr auto seconds = 15.0;

    KVL::KaliqueVocalLabProcessor processor;

    // The heaviest factory preset shape: all four time effects running.
    // Measuring a default state would flatter it.
    setParameter (processor, KVL::ParamID::autotuneAmt, pitchOn ? 100.0f : 0.0f);
    setParameter (processor, KVL::ParamID::reverbMix, 40.0f);
    setParameter (processor, KVL::ParamID::delayMix, 30.0f);
    setParameter (processor, KVL::ParamID::chorusMix, 40.0f);
    setParameter (processor, KVL::ParamID::doublingMix, 40.0f);
    setParameter (processor, KVL::ParamID::parallelCompMix, 40.0f);
    setParameter (processor, KVL::ParamID::exciterAmount, 40.0f);

    for (const auto* id : { KVL::ParamID::dynLow, KVL::ParamID::dynLowMid,
                            KVL::ParamID::dynPresence, KVL::ParamID::dynAir })
        setParameter (processor, id, dynamicOn ? 60.0f : 0.0f);

    processor.getSpectrumTap().setActive (analyserOn);

    processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    const auto totalBlocks = (int) (sampleRate * seconds / blockSize);
    const auto start = juce::Time::getMillisecondCounterHiRes();

    for (int block = 0; block < totalBlocks; ++block)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const auto t = (double) (block * blockSize + i) / sampleRate;
            const auto value = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * t);
            buffer.setSample (0, i, value);
            buffer.setSample (1, i, value);
        }

        processor.processBlock (buffer, midi);
    }

    const auto elapsed = (juce::Time::getMillisecondCounterHiRes() - start) * 0.001;
    const auto load = 100.0 * elapsed / seconds;

    processor.releaseResources();

    std::printf ("%-46s %s  %s\n", label, load < 5.0 ? "PASS" : "INFO",
                 (juce::String (load, 2) + " % of one core ("
                  + juce::String (elapsed, 2) + " s for " + juce::String (seconds, 0)
                  + " s of audio)").toRawUTF8());
    ++checksRun;

    return load;
}

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Chorus, delay and reverb
//
// The defaults of every control added in 0.8.0 reproduce what the effect
// did before it existed, so the first thing checked is that the delay still
// lands on a dotted eighth with nothing touched.
// ---------------------------------------------------------------------------
namespace fx
{
    /** Renders a single click through the delay and returns the echo times. */
    struct EchoTimes { int left = -1, right = -1; };

    EchoTimes measureEcho (const std::function<void (KVL::KaliqueVocalLabProcessor&)>& configure)
    {
        constexpr auto sampleRate = 48000.0;
        constexpr auto clickAt = 2048;

        KVL::KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);

        // Tracking mode so the engine's 512 samples do not have to be
        // subtracted from every figure, and no ducking so the echo is not
        // pulled down by the click that caused it.
        setParameter (processor, KVL::ParamID::lowLatency, 1.0f);
        setParameter (processor, KVL::ParamID::effectDuck, 0.0f);
        setParameter (processor, KVL::ParamID::delayMix, 100.0f);
        setParameter (processor, KVL::ParamID::delayFeedback, 0.0f);
        configure (processor);

        processor.setPlayConfigDetails (2, 2, sampleRate, 512);
        processor.prepareToPlay (sampleRate, 512);

        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;

        std::vector<float> left, right;
        const auto total = 48000 * 2;

        for (int position = 0; position < total; position += 512)
        {
            buffer.clear();

            for (int i = 0; i < 512; ++i)
                if (position + i == clickAt)
                {
                    buffer.setSample (0, i, 0.8f);
                    buffer.setSample (1, i, 0.8f);
                }

            processor.processBlock (buffer, midi);

            for (int i = 0; i < 512; ++i)
            {
                left.push_back (buffer.getSample (0, i));
                right.push_back (buffer.getSample (1, i));
            }
        }

        processor.releaseResources();

        // The direct click is at clickAt; the echo is the next peak after
        // it that clears a tenth of the direct level.
        const auto findEcho = [clickAt] (const std::vector<float>& samples)
        {
            auto best = -1;
            auto peak = 0.04f;

            for (auto i = (size_t) clickAt + 400; i < samples.size(); ++i)
            {
                if (std::abs (samples[i]) > peak)
                {
                    peak = std::abs (samples[i]);
                    best = (int) i - clickAt;
                }
            }

            return best;
        };

        return { findEcho (left), findEcho (right) };
    }

    /** Peak level of a band, for checking what a filter did. */
    float bandLevelDb (const std::vector<float>& samples, size_t from, size_t to,
                       double sampleRate, double centreHz, double q)
    {
        juce::IIRFilter filter;
        filter.setCoefficients (juce::IIRCoefficients::makeBandPass (sampleRate, centreHz, q));

        auto peak = 0.0f;

        for (size_t i = 0; i < samples.size(); ++i)
        {
            auto value = samples[i];
            filter.processSamples (&value, 1);

            if (i >= from && i < juce::jmin (to, samples.size()))
                peak = juce::jmax (peak, std::abs (value));
        }

        return dbOf (peak);
    }
}

void testDelayFeatures()
{
    using namespace KVL;

    // 120 BPM is what the offline render reports, so a beat is 500 ms:
    // a dotted eighth is 375 ms, a quarter 500, a sixteenth 125.
    constexpr auto beatSamples = 24000.0;

    const auto defaults = fx::measureEcho ([] (KaliqueVocalLabProcessor&) {});

    report ("Delay: the default is still a dotted eighth",
            std::abs (defaults.right - (int) (beatSamples * 0.75)) < 160,
            juce::String (defaults.right) + " samples, expected "
            + juce::String ((int) (beatSamples * 0.75)));

    const auto quarter = fx::measureEcho ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::delayDivision, 0.0f); });

    const auto sixteenth = fx::measureEcho ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::delayDivision, 5.0f); });

    const auto triplet = fx::measureEcho ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::delayDivision, 4.0f); });

    report ("Delay: divisions land where the grid says",
            std::abs (quarter.right - (int) beatSamples) < 160
                && std::abs (sixteenth.right - (int) (beatSamples * 0.25)) < 160
                && std::abs (triplet.right - (int) (beatSamples / 3.0)) < 160,
            "1/4 " + juce::String (quarter.right) + ", 1/16 " + juce::String (sixteenth.right)
            + ", 1/8T " + juce::String (triplet.right) + " samples");

    const auto freeTime = fx::measureEcho ([] (KaliqueVocalLabProcessor& p)
    {
        setParameter (p, ParamID::delayDivision, 6.0f);   // Free
        setParameter (p, ParamID::delayTimeMs, 200.0f);
    });

    report ("Delay: Free runs off the millisecond control",
            std::abs (freeTime.right - 9600) < 160,
            juce::String (freeTime.right) + " samples, expected 9600 for 200 ms");

    // --- routing ------------------------------------------------------------
    const auto mono = fx::measureEcho ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::delayRouting, 1.0f); });

    const auto pingPong = fx::measureEcho ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::delayRouting, 2.0f); });

    report ("Delay: Mono puts both sides on the same tap",
            std::abs (mono.left - mono.right) < 64,
            "left " + juce::String (mono.left) + ", right " + juce::String (mono.right));

    report ("Delay: Ping-Pong offsets the left side",
            pingPong.left > 0 && pingPong.right > pingPong.left + 2000,
            "left " + juce::String (pingPong.left) + ", right "
            + juce::String (pingPong.right) + " samples");

    // --- tone ---------------------------------------------------------------
    constexpr auto sampleRate = 48000.0;

    const auto repeatTone = [] (float tone)
    {
        KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);
        setParameter (processor, ParamID::lowLatency, 1.0f);
        setParameter (processor, ParamID::effectDuck, 0.0f);
        setParameter (processor, ParamID::delayMix, 100.0f);
        setParameter (processor, ParamID::delayFeedback, 0.0f);
        setParameter (processor, ParamID::delayTone, tone);

        // A burst, then silence: the tail is pure repeat with nothing of
        // the original left to confuse the measurement.
        return render (processor, sampleRate, 512, (int) (sampleRate * 1.5),
            [] (int i)
            {
                if (i > 4800)
                    return 0.0f;

                const auto t = (double) i / sampleRate;
                return 0.4f * (float) (std::sin (juce::MathConstants<double>::twoPi * 300.0 * t)
                                       + std::sin (juce::MathConstants<double>::twoPi * 5000.0 * t));
            });
    };

    const auto darkRepeat = repeatTone (-100.0f);
    const auto brightRepeat = repeatTone (100.0f);

    const auto darkTop = fx::bandLevelDb (darkRepeat, 20000, 30000, sampleRate, 5000.0, 4.0);
    const auto brightTop = fx::bandLevelDb (brightRepeat, 20000, 30000, sampleRate, 5000.0, 4.0);

    report ("Delay: Tone darkens and brightens the repeats",
            brightTop > darkTop + 6.0f,
            "5 kHz in the repeat: " + juce::String (darkTop, 1) + " dB dark against "
            + juce::String (brightTop, 1) + " dB bright");
}

void testReverbAndChorusFeatures()
{
    using namespace KVL;

    constexpr auto sampleRate = 48000.0;

    const auto renderTail = [] (const std::function<void (KaliqueVocalLabProcessor&)>& configure)
    {
        KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);
        setParameter (processor, ParamID::lowLatency, 1.0f);
        setParameter (processor, ParamID::effectDuck, 0.0f);
        setParameter (processor, ParamID::reverbMix, 100.0f);
        setParameter (processor, ParamID::reverbDecay, 3.0f);
        configure (processor);

        // Burst then silence, so the window measured is tail only.
        return render (processor, sampleRate, 512, (int) (sampleRate * 2.0),
            [] (int i)
            {
                if (i > 9600)
                    return 0.0f;

                const auto t = (double) i / sampleRate;
                return 0.35f * (float) (std::sin (juce::MathConstants<double>::twoPi * 150.0 * t)
                                        + std::sin (juce::MathConstants<double>::twoPi * 900.0 * t)
                                        + std::sin (juce::MathConstants<double>::twoPi * 7000.0 * t));
            });
    };

    // --- band limits on the wet ---------------------------------------------
    const auto openTail = renderTail ([] (KaliqueVocalLabProcessor& p)
    {
        setParameter (p, ParamID::reverbLowCut, 20.0f);
        setParameter (p, ParamID::reverbHighCut, 20000.0f);
    });

    const auto cutTail = renderTail ([] (KaliqueVocalLabProcessor& p)
    {
        setParameter (p, ParamID::reverbLowCut, 800.0f);
        setParameter (p, ParamID::reverbHighCut, 2500.0f);
    });

    const auto openLow = fx::bandLevelDb (openTail, 24000, 60000, sampleRate, 150.0, 4.0);
    const auto cutLow = fx::bandLevelDb (cutTail, 24000, 60000, sampleRate, 150.0, 4.0);
    const auto openHigh = fx::bandLevelDb (openTail, 24000, 60000, sampleRate, 7000.0, 4.0);
    const auto cutHigh = fx::bandLevelDb (cutTail, 24000, 60000, sampleRate, 7000.0, 4.0);

    report ("Reverb: the low cut takes the bottom off the tail",
            openLow > cutLow + 10.0f,
            "150 Hz in the tail: " + juce::String (openLow, 1) + " dB open against "
            + juce::String (cutLow, 1) + " dB cut");

    report ("Reverb: the high cut takes the top off the tail",
            openHigh > cutHigh + 10.0f,
            "7 kHz in the tail: " + juce::String (openHigh, 1) + " dB open against "
            + juce::String (cutHigh, 1) + " dB cut");

    // --- damping offset ------------------------------------------------------
    const auto brightRoom = renderTail ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::reverbDamping, -100.0f); });

    const auto darkRoom = renderTail ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::reverbDamping, 100.0f); });

    const auto brightDecay = fx::bandLevelDb (brightRoom, 48000, 80000, sampleRate, 7000.0, 4.0);
    const auto darkDecay = fx::bandLevelDb (darkRoom, 48000, 80000, sampleRate, 7000.0, 4.0);

    report ("Reverb: Damping shortens the top of the tail",
            brightDecay > darkDecay + 4.0f,
            "7 kHz a second in: " + juce::String (brightDecay, 1) + " dB undamped against "
            + juce::String (darkDecay, 1) + " dB damped");

    // --- modulation changes the tail, as it must ----------------------------
    const auto still = renderTail ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::reverbMod, 0.0f); });

    const auto moving = renderTail ([] (KaliqueVocalLabProcessor& p)
        { setParameter (p, ParamID::reverbMod, 100.0f); });

    auto difference = 0.0f;

    for (size_t i = 48000; i < juce::jmin (still.size(), moving.size()); ++i)
        difference = juce::jmax (difference, std::abs (still[i] - moving[i]));

    report ("Reverb: Modulation moves the tail",
            difference > 0.0005f,
            "largest difference " + juce::String (dbOf (difference), 1) + " dBFS");

    // --- ducking -------------------------------------------------------------
    //
    // Measured on the difference between the two renders, not on the output
    // level. Ducking only touches the wet, and under a loud dry vocal the
    // wet is a small part of the total: pulling it down by 12 dB moves the
    // sum by about one. Subtracting the two renders cancels the dry and
    // leaves exactly the part ducking removed.
    const auto renderWithDuck = [] (float duck)
    {
        KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);
        setParameter (processor, ParamID::lowLatency, 1.0f);
        setParameter (processor, ParamID::reverbMix, 100.0f);
        setParameter (processor, ParamID::effectDuck, duck);

        return render (processor, sampleRate, 512, (int) (sampleRate * 1.5),
            [] (int i)
            {
                const auto t = (double) i / sampleRate;
                return 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 400.0 * t);
            });
    };

    const auto unducked = renderWithDuck (0.0f);
    const auto ducked = renderWithDuck (100.0f);

    const auto from = (size_t) (sampleRate * 1.0);
    const auto length = (size_t) (sampleRate * 0.4);

    std::vector<float> removed;
    removed.reserve (length);

    for (size_t i = from; i < juce::jmin (from + length, unducked.size(), ducked.size()); ++i)
        removed.push_back (unducked[i] - ducked[i]);

    const auto unduckedRms = rmsOf (unducked, from, length);
    const auto duckedRms = rmsOf (ducked, from, length);
    const auto removedRms = rmsOf (removed, 0, removed.size());

    report ("Effect Duck: ducking pulls the wet down under the vocal",
            duckedRms < unduckedRms && dbOf (removedRms) > -40.0f,
            juce::String (dbOf (unduckedRms), 2) + " dBFS unducked, "
            + juce::String (dbOf (duckedRms), 2) + " dBFS at 100 %, the "
            + juce::String (dbOf (removedRms), 1) + " dBFS between them being the wet removed");

    // --- chorus voices and spread -------------------------------------------
    const auto chorusTail = [] (float voices, float spread, float feedback)
    {
        KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);
        setParameter (processor, ParamID::lowLatency, 1.0f);
        setParameter (processor, ParamID::chorusMix, 100.0f);
        setParameter (processor, ParamID::chorusVoices, voices);
        setParameter (processor, ParamID::chorusSpread, spread);
        setParameter (processor, ParamID::chorusFeedback, feedback);

        return render (processor, sampleRate, 512, (int) (sampleRate * 1.0),
            [] (int i)
            {
                const auto t = (double) i / sampleRate;
                return 0.3f * (float) (std::sin (juce::MathConstants<double>::twoPi * 220.0 * t)
                                       + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 660.0 * t));
            });
    };

    const auto twoVoices = chorusTail (0.0f, 50.0f, 0.0f);
    const auto fourVoices = chorusTail (2.0f, 50.0f, 0.0f);
    const auto withFeedback = chorusTail (0.0f, 50.0f, 80.0f);

    auto voiceDifference = 0.0f;
    auto feedbackDifference = 0.0f;

    for (size_t i = 24000; i < juce::jmin (twoVoices.size(), fourVoices.size()); ++i)
    {
        voiceDifference = juce::jmax (voiceDifference, std::abs (twoVoices[i] - fourVoices[i]));
        feedbackDifference = juce::jmax (feedbackDifference,
                                         std::abs (twoVoices[i] - withFeedback[i]));
    }

    report ("Chorus: voices and feedback both change the sound",
            voiceDifference > 0.001f && feedbackDifference > 0.001f,
            "four voices differ by " + juce::String (dbOf (voiceDifference), 1)
            + " dBFS, feedback by " + juce::String (dbOf (feedbackDifference), 1) + " dBFS");

    // --- everything at once stays finite and inside the ceiling -------------
    {
        KaliqueVocalLabProcessor processor;
        processor.loadPresetById ("travis-astro-rage");

        for (const auto* id : { ParamID::chorusFeedback, ParamID::delayWobble,
                                ParamID::delayDrive, ParamID::reverbMod })
            setParameter (processor, id, 100.0f);

        setParameter (processor, ParamID::chorusVoices, 2.0f);
        setParameter (processor, ParamID::reverbDamping, -100.0f);
        setParameter (processor, ParamID::reverbWidth, 100.0f);

        const auto output = render (processor, sampleRate, 512, (int) (sampleRate * 2.0),
            [] (int i)
            {
                const auto t = (double) i / sampleRate;
                return 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 180.0 * t);
            });

        const auto peak = dbOf (peakOf (output, (size_t) (sampleRate * 0.5)));

        report ("Every new control at its extreme: finite and inside the ceiling",
                allFinite (output) && peak <= -0.5f,
                juce::String (peak, 2) + " dBFS against a -1 dB ceiling");
    }
}

// ---------------------------------------------------------------------------
/**
    Tracking mode.

    The claim is narrow and worth checking precisely: the plug-in reports
    zero latency, the signal really does come out undelayed, and pitch
    correction is off while it is on. The last one is not a shortcoming to
    be glossed over - it is the trade the button makes, and a build where
    correction quietly still worked would mean the latency had not actually
    gone anywhere.
*/
void testLowLatency()
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 256;

    // --- reported latency ---------------------------------------------------
    {
        KVL::KaliqueVocalLabProcessor processor;
        processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
        processor.prepareToPlay (sampleRate, blockSize);

        const auto normal = processor.getLatencySamples();

        setParameter (processor, KVL::ParamID::lowLatency, 1.0f);
        processor.prepareToPlay (sampleRate, blockSize);
        const auto tracking = processor.getLatencySamples();

        setParameter (processor, KVL::ParamID::lowLatency, 0.0f);
        processor.prepareToPlay (sampleRate, blockSize);
        const auto restored = processor.getLatencySamples();

        report ("Tracking mode: reported latency drops to zero",
                normal > 0 && tracking == 0 && restored == normal,
                juce::String (normal) + " samples normally, " + juce::String (tracking)
                + " tracking, " + juce::String (restored) + " back again");

        processor.releaseResources();
    }

    // --- the signal really is undelayed -------------------------------------
    //
    // A single click through an otherwise transparent chain: where it comes
    // out is where the latency actually is, whatever the plug-in reports.
    const auto clickPosition = 2048;

    const auto findClick = [] (const std::vector<float>& samples, int from)
    {
        auto best = -1;
        auto peak = 0.01f;

        for (auto i = (size_t) from; i < samples.size(); ++i)
        {
            if (std::abs (samples[i]) > peak)
            {
                peak = std::abs (samples[i]);
                best = (int) i;
            }
        }

        return best;
    };

    const auto renderClick = [&] (bool tracking)
    {
        KVL::KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);
        setParameter (processor, KVL::ParamID::autotuneAmt, 0.0f);
        setParameter (processor, KVL::ParamID::lowLatency, tracking ? 1.0f : 0.0f);

        return render (processor, sampleRate, blockSize, 8192,
            [clickPosition] (int i) { return i == clickPosition ? 0.7f : 0.0f; });
    };

    const auto normalClick = findClick (renderClick (false), clickPosition - 64);
    const auto trackingClick = findClick (renderClick (true), clickPosition - 64);

    report ("Tracking mode: the click comes out undelayed",
            trackingClick >= 0 && std::abs (trackingClick - clickPosition) <= 2,
            "in at " + juce::String (clickPosition) + ", out at "
            + juce::String (trackingClick) + " tracking against "
            + juce::String (normalClick) + " normally");

    report ("Normal mode still delays by the engine's latency",
            normalClick - clickPosition > 400,
            juce::String (normalClick - clickPosition) + " samples of delay");

    // --- correction really is off -------------------------------------------
    const auto measureCorrection = [&] (bool tracking)
    {
        KVL::KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);

        setParameter (processor, KVL::ParamID::autotuneAmt, 100.0f);
        setParameter (processor, KVL::ParamID::autotuneSpeed, 0.0f);
        setParameter (processor, KVL::ParamID::pitchKey, 0.0f);     // C
        setParameter (processor, KVL::ParamID::pitchScale, 0.0f);   // Major
        setParameter (processor, KVL::ParamID::lowLatency, tracking ? 1.0f : 0.0f);

        const auto amplitude = juce::Decibels::decibelsToGain (-12.0f);

        // 233.08 Hz is A sharp, which is not in C major, so a working
        // corrector has to move it and a bypassed one cannot.
        const auto output = render (processor, sampleRate, 512, (int) (sampleRate * 2.0),
            [amplitude, rate = sampleRate] (int i)
            {
                return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi
                                                     * 233.082 * (double) i / rate);
            });

        return measureFrequency (output, (size_t) (sampleRate * 1.2),
                                 (size_t) (sampleRate * 0.25), sampleRate, 150.0, 400.0);
    };

    const auto corrected = measureCorrection (false);
    const auto untouched = measureCorrection (true);

    report ("Tracking mode: pitch correction is off, as it must be",
            std::abs (untouched - 233.082) < 2.0,
            "233.1 Hz in, " + juce::String (untouched, 1) + " Hz out tracking against "
            + juce::String (corrected, 1) + " Hz corrected");

    // --- switching does not click -------------------------------------------
    {
        KVL::KaliqueVocalLabProcessor processor;
        makeChainTransparent (processor);
        setParameter (processor, KVL::ParamID::autotuneAmt, 0.0f);

        auto* parameter = processor.getParameters().getParameter (KVL::ParamID::lowLatency);

        const auto amplitude = juce::Decibels::decibelsToGain (-12.0f);
        const auto totalSamples = (int) (sampleRate * 2.0);
        const auto toggleAt = (int) (sampleRate * 1.0);

        const auto output = render (processor, sampleRate, blockSize, totalSamples,
            [amplitude] (int i)
            {
                return amplitude * (float) std::sin (juce::MathConstants<double>::twoPi
                                                     * 1000.0 * (double) i / sampleRate);
            },
            [parameter, toggleAt] (int position)
            {
                if (parameter != nullptr && position >= toggleAt)
                    parameter->setValueNotifyingHost (1.0f);
            });

        const auto window = (size_t) (sampleRate * 0.05);
        const auto baseline = highFrequencyPeak (output, (size_t) (sampleRate * 0.4),
                                                 (size_t) (sampleRate * 0.4) + window, sampleRate);
        const auto atSwitch = highFrequencyPeak (output, (size_t) toggleAt - window / 2,
                                                 (size_t) toggleAt + window * 2, sampleRate);

        // Jumping 512 samples forward in time is a discontinuity like any
        // other; the 20 ms crossfade is what keeps it from being audible.
        report ("Tracking mode: switching it on does not click",
                dbOf (atSwitch) < -40.0f,
                "HF at the switch " + juce::String (dbOf (atSwitch), 1) + " dBFS, steady "
                + juce::String (dbOf (baseline), 1) + " dBFS");
    }

    // --- and it costs less, which is the point while tracking ---------------
    {
        constexpr auto seconds = 8.0;

        const auto cost = [&] (bool tracking)
        {
            KVL::KaliqueVocalLabProcessor processor;
            setParameter (processor, KVL::ParamID::autotuneAmt, 100.0f);
            setParameter (processor, KVL::ParamID::lowLatency, tracking ? 1.0f : 0.0f);

            processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
            processor.prepareToPlay (sampleRate, blockSize);

            juce::AudioBuffer<float> buffer (2, blockSize);
            juce::MidiBuffer midi;

            const auto totalBlocks = (int) (sampleRate * seconds / blockSize);
            const auto start = juce::Time::getMillisecondCounterHiRes();

            for (int block = 0; block < totalBlocks; ++block)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto t = (double) (block * blockSize + i) / sampleRate;
                    const auto value = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi
                                                                 * 220.0 * t);
                    buffer.setSample (0, i, value);
                    buffer.setSample (1, i, value);
                }

                processor.processBlock (buffer, midi);
            }

            const auto elapsed = (juce::Time::getMillisecondCounterHiRes() - start) * 0.001;
            processor.releaseResources();

            return 100.0 * elapsed / seconds;
        };

        const auto normal = cost (false);
        const auto tracking = cost (true);

        std::printf ("%-46s %s  %s\n", "Tracking mode: CPU while recording",
                     tracking < normal ? "PASS" : "INFO",
                     (juce::String (tracking, 2) + " % of one core against "
                      + juce::String (normal, 2) + " % with the engine running").toRawUTF8());
        ++checksRun;
    }
}

// ---------------------------------------------------------------------------
// Interface
//
// These drive the real components with synthesised pointer events, so the
// drag and tap behaviour is checked rather than assumed. They need a display
// to build the editor into; under Xvfb that is enough.
// ---------------------------------------------------------------------------
namespace ui
{
    juce::MouseEvent makeEvent (juce::Component& target, juce::Point<float> position,
                                juce::Point<float> downPosition, int clicks, bool dragged)
    {
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        const auto now = juce::Time::getCurrentTime();

        return { source, position, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 &target, &target, now, downPosition, now, clicks, dragged };
    }

    void drag (juce::Component& target, juce::Point<float> from, juce::Point<float> to)
    {
        target.mouseDown (makeEvent (target, from, from, 1, false));
        target.mouseDrag (makeEvent (target, to, from, 1, true));
        target.mouseUp (makeEvent (target, to, from, 1, true));
    }

    void tap (juce::Component& target, juce::Point<float> at)
    {
        target.mouseDown (makeEvent (target, at, at, 1, false));
        target.mouseUp (makeEvent (target, at, at, 1, false));
    }

    float valueOf (KVL::KaliqueVocalLabProcessor& processor, const char* id)
    {
        if (auto* parameter = processor.getParameters().getParameter (id))
            return parameter->convertFrom0to1 (parameter->getValue());

        return 0.0f;
    }
}

void testInterface()
{
    KVL::KaliqueVocalLabProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, 256);
    processor.prepareToPlay (48000.0, 256);
    processor.loadPresetById ("drake-toronto-clean");

    std::unique_ptr<KVL::KaliqueVocalLabEditor> editor (
        dynamic_cast<KVL::KaliqueVocalLabEditor*> (processor.createEditor()));

    if (editor == nullptr)
    {
        report ("Interface: editor builds", false, "createEditor returned nothing usable");
        return;
    }

    editor->setSize (1000, 640);

    auto* view = editor->getLiquidView();

    report ("Interface: Minimal Liquid is the default", view != nullptr,
            view != nullptr ? juce::String ("liquid view built")
                            : juce::String ("classic view built instead"));

    if (view == nullptr)
        return;

    // --- the orb is the autotune control -----------------------------------
    {
        auto& orb = view->getOrb();
        setParameter (processor, KVL::ParamID::autotuneAmt, 20.0f);

        const auto height = (float) orb.getHeight();
        const auto centre = orb.getLocalBounds().toFloat().getCentre();

        // Half the orb's height upwards is half the range, by design.
        ui::drag (orb, centre, centre.translated (0.0f, -height * 0.5f));

        const auto after = ui::valueOf (processor, KVL::ParamID::autotuneAmt);

        report ("Orb: dragging up raises autotune",
                std::abs (after - 70.0f) < 4.0f,
                "20 % before, " + juce::String (after, 1) + " % after half a sweep up");

        // --- tap toggles and remembers --------------------------------------
        ui::tap (orb, centre);
        const auto off = ui::valueOf (processor, KVL::ParamID::autotuneAmt);

        ui::tap (orb, centre);
        const auto back = ui::valueOf (processor, KVL::ParamID::autotuneAmt);

        report ("Orb: tap toggles autotune and remembers the setting",
                off < 0.5f && std::abs (back - after) < 0.5f,
                "off at " + juce::String (off, 1) + " %, back at " + juce::String (back, 1) + " %");

        // --- sideways is retune speed ---------------------------------------
        setParameter (processor, KVL::ParamID::autotuneSpeed, 60.0f);
        ui::drag (orb, centre, centre.translated (height * 0.25f, 0.0f));

        const auto speed = ui::valueOf (processor, KVL::ParamID::autotuneSpeed);

        report ("Orb: dragging right hardens the retune speed",
                speed < 60.0f,
                "60 ms before, " + juce::String (speed, 1) + " ms after a quarter sweep right");
    }

    // --- the four effect orbs ----------------------------------------------
    {
        const char* const ids[] = { KVL::ParamID::reverbMix, KVL::ParamID::delayMix,
                                    KVL::ParamID::chorusMix, KVL::ParamID::doublingMix };
        const char* const names[] = { "Reverb", "Delay", "Chorus", "Doubling" };

        juce::StringArray failures, detail;

        for (int i = 0; i < 4; ++i)
        {
            auto& orb = view->getEffectOrb (i);
            setParameter (processor, ids[i], 20.0f);

            const auto centre = orb.getLocalBounds().toFloat().getCentre();
            ui::drag (orb, centre, centre.translated (0.0f, -(float) orb.getHeight()));

            const auto raised = ui::valueOf (processor, ids[i]);

            ui::tap (orb, centre);
            const auto bypassed = ui::valueOf (processor, ids[i]);

            ui::tap (orb, centre);
            const auto restored = ui::valueOf (processor, ids[i]);

            if (! (raised > 60.0f && bypassed < 0.5f && std::abs (restored - raised) < 0.5f))
                failures.add (names[i]);

            detail.add (juce::String (names[i]) + " " + juce::String (juce::roundToInt (raised)) + "%");
        }

        report ("Small orbs: drag changes the effect, tap bypasses and restores",
                failures.isEmpty(),
                failures.isEmpty() ? detail.joinIntoString (", ")
                                   : "failed: " + failures.joinIntoString (", "));
    }

    // --- morph --------------------------------------------------------------
    {
        processor.loadPresetById ("drake-toronto-clean");
        const auto baseReverb = ui::valueOf (processor, KVL::ParamID::reverbMix);

        const auto* target = KVL::PresetLibrary::getPresetById ("travis-astro-rage");
        auto targetReverb = baseReverb;

        if (target != nullptr)
            for (const auto& value : target->values)
                if (value.first == juce::String ("reverbMix"))
                    targetReverb = value.second;

        processor.beginMorph();
        processor.setMorph ("travis-astro-rage", 0.5f);
        const auto halfway = ui::valueOf (processor, KVL::ParamID::reverbMix);

        processor.setMorph ("travis-astro-rage", 0.0f);
        const auto returned = ui::valueOf (processor, KVL::ParamID::reverbMix);

        processor.setMorph ("travis-astro-rage", 1.0f);
        const auto whole = ui::valueOf (processor, KVL::ParamID::reverbMix);
        processor.endMorph();

        const auto expected = baseReverb + 0.5f * (targetReverb - baseReverb);

        report ("Morph: halfway is halfway",
                std::abs (halfway - expected) < 0.6f,
                juce::String (baseReverb, 1) + " -> " + juce::String (halfway, 1)
                + " -> " + juce::String (targetReverb, 1) + " % reverb");

        // The gesture has to be safe to explore: dragging back out of the
        // orb must put every value exactly where it was, not approximately.
        report ("Morph: backing out restores the original exactly",
                std::abs (returned - baseReverb) < 0.05f,
                juce::String (returned, 3) + " % against " + juce::String (baseReverb, 3) + " %");

        report ("Morph: all the way is the target preset",
                std::abs (whole - targetReverb) < 0.6f,
                juce::String (whole, 1) + " % against " + juce::String (targetReverb, 1) + " %");
    }

    // --- drawer and the three toggles --------------------------------------
    {
        const auto closedHeight = editor->getHeight();

        editor->setDetailsOpen (true);
        const auto openHeight = editor->getHeight();
        const auto drawerVisible = view->isDetailsOpen();

        editor->setDetailsOpen (false);
        const auto closedAgain = editor->getHeight();

        report ("Details drawer: opens, makes room, and closes again",
                drawerVisible && openHeight > closedHeight && closedAgain == closedHeight,
                juce::String (closedHeight) + " -> " + juce::String (openHeight)
                + " -> " + juce::String (closedAgain) + " px tall");

        editor->setDarkMode (true);
        const auto darkStored = (bool) processor.getUiProperty ("uiDarkMode", false);

        editor->setReduceMotion (true);
        const auto motionStored = (bool) processor.getUiProperty ("uiReduceMotion", false);

        editor->setClassicMode (true);
        const auto classicStored = (bool) processor.getUiProperty ("uiClassicMode", false);
        const auto classicBuilt = editor->getLiquidView() == nullptr;

        editor->setClassicMode (false);
        const auto backToLiquid = editor->getLiquidView() != nullptr;

        editor->setDarkMode (false);
        editor->setReduceMotion (false);

        report ("Dark mode, Reduce Motion and Classic Mode all take effect",
                darkStored && motionStored && classicStored && classicBuilt && backToLiquid,
                "stored in the state tree and the view swapped both ways");
    }

    editor.reset();
    processor.releaseResources();
}

/**
    The interface must not change a single sample.

    Two processors fed the same audio, one with an editor open and being
    driven at frame rate and the other with none. Anything other than an
    exact match would mean the display had reached into the signal path.
*/
void testInterfaceDoesNotTouchAudio()
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 256;
    constexpr auto blocks = 160;

    const auto input = [] (int i)
    {
        const auto t = (double) i / sampleRate;
        return 0.3f * (float) (std::sin (juce::MathConstants<double>::twoPi * 196.0 * t)
                               + 0.4 * std::sin (juce::MathConstants<double>::twoPi * 880.0 * t));
    };

    const auto renderWith = [&] (bool withEditor)
    {
        KVL::KaliqueVocalLabProcessor processor;
        processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
        processor.prepareToPlay (sampleRate, blockSize);
        processor.loadPresetById ("travis-astro-rage");

        std::unique_ptr<KVL::KaliqueVocalLabEditor> editor;

        if (withEditor)
        {
            editor.reset (dynamic_cast<KVL::KaliqueVocalLabEditor*> (processor.createEditor()));

            if (editor != nullptr)
            {
                editor->setSize (1000, 640);
                editor->setDetailsOpen (true);
            }
        }

        juce::AudioBuffer<float> buffer (2, blockSize);
        juce::MidiBuffer midi;
        std::vector<float> output;
        output.reserve ((size_t) (blocks * blockSize));

        for (int block = 0; block < blocks; ++block)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto value = input (block * blockSize + i);
                buffer.setSample (0, i, value);
                buffer.setSample (1, i, value);
            }

            processor.processBlock (buffer, midi);

            for (int i = 0; i < blockSize; ++i)
                output.push_back (buffer.getSample (0, i));

            if (editor != nullptr)
                editor->refreshDisplays();
        }

        editor.reset();
        processor.releaseResources();
        return output;
    };

    const auto without = renderWith (false);
    const auto with = renderWith (true);

    auto worst = 0.0f;

    for (size_t i = 0; i < juce::jmin (without.size(), with.size()); ++i)
        worst = juce::jmax (worst, std::abs (without[i] - with[i]));

    report ("Interface changes no audio at all",
            without.size() == with.size() && worst == 0.0f,
            worst == 0.0f ? juce::String ("bit-identical over 40960 samples")
                          : "worst difference " + juce::String (dbOf (worst), 1) + " dBFS");
}

void measureFrameCost (const char* label, bool reduceMotion, bool repaintWindow)
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 256;
    constexpr auto frames = 400;

    KVL::KaliqueVocalLabProcessor processor;
    processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);
    processor.loadPresetById ("travis-astro-rage");

    std::unique_ptr<KVL::KaliqueVocalLabEditor> editor (
        dynamic_cast<KVL::KaliqueVocalLabEditor*> (processor.createEditor()));

    if (editor == nullptr)
        return;

    editor->setSize (1000, 640);
    editor->setDetailsOpen (true);
    editor->setReduceMotion (reduceMotion);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    auto position = 0;

    // The clock runs over the interface only. Audio keeps flowing so the
    // meters, analyser and orb have something to react to, but rendering
    // 16 ms of audio per frame costs about 2.5 ms on this machine and
    // counting it as interface time was overstating the figure by two
    // thirds.
    auto uiMilliseconds = 0.0;

    for (int frame = 0; frame < frames; ++frame)
    {
        for (int block = 0; block < 3; ++block)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto t = (double) (position++) / sampleRate;
                const auto value = 0.3f * (float) std::sin (juce::MathConstants<double>::twoPi
                                                            * 196.0 * t);
                buffer.setSample (0, i, value);
                buffer.setSample (1, i, value);
            }

            processor.processBlock (buffer, midi);
        }

        const auto start = juce::Time::getMillisecondCounterHiRes();

        editor->refreshDisplays();

        if (repaintWindow)
        {
            // A full software rasterisation of the whole window, which is
            // the worst case: a host repaints only what changed, and on
            // Windows and macOS hands the result to a compositor.
            const auto image = editor->createComponentSnapshot ({ 0, 0, 1000, 640 }, false);
            juce::ignoreUnused (image);
        }

        uiMilliseconds += juce::Time::getMillisecondCounterHiRes() - start;
    }

    const auto perFrame = uiMilliseconds / (double) frames;

    // A 60 Hz frame has 16.7 ms to spend.
    std::printf ("%-46s %s  %s\n", label,
                 perFrame < 16.7 ? "PASS" : "FAIL",
                 (juce::String (perFrame, 2) + " ms of a 16.7 ms budget  ("
                  + juce::String (100.0 * perFrame / 16.7, 1) + " % of a frame)").toRawUTF8());
    ++checksRun;

    if (perFrame >= 16.7)
        ++checksFailed;

    editor.reset();
    processor.releaseResources();
}

/**
    Renders the editor to a PNG with audio actually running through it.

    Not part of the test run - it is reached with `--screenshot <dir>`. The
    standalone build cannot do this job in a container with no sound card:
    with no audio device there is no signal, so the analyser is empty and
    the dynamic curve never moves, which is precisely the part worth
    looking at. Driving the processor and the editor together from here
    gives a picture of the plug-in doing its job.
*/
int writeScreenshots (const juce::String& directory)
{
    constexpr auto sampleRate = 48000.0;
    constexpr auto blockSize = 256;

    const auto outputDirectory = juce::File::getCurrentWorkingDirectory()
                                     .getChildFile (directory);
    outputDirectory.createDirectory();

    KVL::KaliqueVocalLabProcessor processor;
    processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);
    processor.loadPresetById ("sza-warm-breath");

    setParameter (processor, KVL::ParamID::dynLowMid, 80.0f);
    setParameter (processor, KVL::ParamID::dynAir, 55.0f);
    setParameter (processor, KVL::ParamID::lowMidGain, -6.0f);

    std::unique_ptr<KVL::KaliqueVocalLabEditor> editor (
        dynamic_cast<KVL::KaliqueVocalLabEditor*> (processor.createEditor()));

    if (editor == nullptr)
        return 1;

    editor->setSize (1000, 640);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    juce::Random random;

    auto phase = 0.0;
    auto position = 0;

    // Roughly voice-shaped: a 180 Hz fundamental with a falling harmonic
    // series, a wobble on the low mids so the dynamic band has something to
    // react to, and a little noise so the top of the analyser is not empty.
    const auto generate = [&] (int sample)
    {
        const auto t = (double) sample / sampleRate;
        phase += 180.0 / sampleRate;

        if (phase >= 1.0)
            phase -= std::floor (phase);

        auto value = 0.0;

        for (int harmonic = 1; harmonic <= 24; ++harmonic)
        {
            auto weight = 1.0 / (double) (harmonic * harmonic);

            if (harmonic == 2)
                weight *= 1.0 + 0.9 * std::sin (juce::MathConstants<double>::twoPi * 0.8 * t);

            value += weight * std::sin (juce::MathConstants<double>::twoPi
                                        * (double) harmonic * phase);
        }

        value += 0.02 * (random.nextDouble() * 2.0 - 1.0);

        return 0.35f * (float) value;
    };

    const auto runFrames = [&] (int frames)
    {
        for (int frame = 0; frame < frames; ++frame)
        {
            for (int block = 0; block < 8; ++block)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto value = generate (position++);
                    buffer.setSample (0, i, value);
                    buffer.setSample (1, i, value);
                }

                processor.processBlock (buffer, midi);
            }

            // Driven directly rather than through the view's timer: there is
            // no message loop running here, so the timer would never fire
            // and the snapshot would show a window never updated.
            editor->refreshDisplays();
        }
    };

    const auto capture = [&] (const juce::String& name) -> bool
    {
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), false);
        const auto file = outputDirectory.getChildFile (name + ".png");

        std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());

        if (stream == nullptr)
            return false;

        stream->setPosition (0);
        stream->truncate();

        juce::PNGImageFormat png;

        if (! png.writeImageToStream (image, *stream))
            return false;

        std::printf ("wrote %s\n", file.getFullPathName().toRawUTF8());
        return true;
    };

    auto ok = true;

    runFrames (90);
    ok = capture ("liquid-light") && ok;

    setParameter (processor, KVL::ParamID::lowLatency, 1.0f);
    runFrames (40);
    ok = capture ("liquid-tracking") && ok;
    setParameter (processor, KVL::ParamID::lowLatency, 0.0f);
    runFrames (20);

    editor->setDetailsOpen (true);
    runFrames (60);
    ok = capture ("liquid-light-details") && ok;

    if (auto* view = editor->getLiquidView())
    {
        view->setDrawerPage (1);
        runFrames (40);
        ok = capture ("liquid-fx-page") && ok;
        view->setDrawerPage (0);
        runFrames (10);
    }

    editor->setDarkMode (true);
    runFrames (40);
    ok = capture ("liquid-dark-details") && ok;

    editor->setDetailsOpen (false);
    editor->setDarkMode (false);
    runFrames (30);

    editor->setClassicMode (true);
    runFrames (40);
    ok = capture ("classic") && ok;

    if (auto* view = editor->getClassicView())
    {
        view->setTab (3);
        runFrames (30);
        ok = capture ("classic-fx") && ok;
    }

    editor->setClassicMode (false);

    editor.reset();
    processor.releaseResources();

    return ok ? 0 : 1;
}
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    if (argc >= 3 && juce::String (argv[1]) == "--screenshot")
        return writeScreenshots (juce::String (argv[2]));

    std::printf ("Kalique Vocal Lab verification\n");
    std::printf ("==============================\n\n");

    testLatency();
    testSineThrough (48000.0, 512);
    testSineThrough (44100.0, 64);
    testAllPresets();
    testSampleRatesAndBlockSizes();
    testBypassClick();
    testPitchSnap();
    testPitchBypassAtZeroAmount();
    testExtremeSettings();
    testDynamicEq();
    testSpectrumTap();
    testDelayFeatures();
    testReverbAndChorusFeatures();
    testLowLatency();
    testInterface();
    testInterfaceDoesNotTouchAudio();
    measureFrameCost ("Frame: state update only", false, false);
    measureFrameCost ("Frame: full window repaint", false, true);
    measureFrameCost ("Frame: full repaint, Reduce Motion", true, true);

    const auto chainOnly = measureCpu ("CPU: chain only, 48 kHz / 512", false);
    const auto withPitch = measureCpu ("CPU: chain and pitch correction", true);
    const auto withEverything = measureCpu ("CPU: everything, all four bands dynamic",
                                            true, true, true);

    std::printf ("%-46s      pitch correction adds %s points, "
                 "dynamic EQ and analyser add %s\n", "",
                 juce::String (withPitch - chainOnly, 2).toRawUTF8(),
                 juce::String (withEverything - withPitch, 2).toRawUTF8());

    std::printf ("\n%d checks, %d failed\n", checksRun, checksFailed);

    return checksFailed == 0 ? 0 : 1;
}
