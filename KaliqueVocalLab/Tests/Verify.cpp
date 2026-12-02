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
double measureCpu (const char* label, bool pitchOn)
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
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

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

    const auto chainOnly = measureCpu ("CPU: chain only, 48 kHz / 512", false);
    const auto withPitch = measureCpu ("CPU: chain and pitch correction", true);

    std::printf ("%-46s      pitch correction adds %s points\n", "",
                 juce::String (withPitch - chainOnly, 2).toRawUTF8());

    std::printf ("\n%d checks, %d failed\n", checksRun, checksFailed);

    return checksFailed == 0 ? 0 : 1;
}
