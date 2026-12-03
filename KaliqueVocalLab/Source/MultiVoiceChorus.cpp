#include "MultiVoiceChorus.h"

namespace KVL
{
void MultiVoiceChorus::prepare (const juce::dsp::ProcessSpec& spec)
{
    sampleRate = spec.sampleRate;
    numChannels = juce::jmax (1, (int) spec.numChannels);

    // Enough for the deepest modulation plus a whole block of slack.
    ringLength = (int) (sampleRate * 0.05) + (int) spec.maximumBlockSize + 8;
    ring.setSize (numChannels, ringLength, false, true, false);

    juce::dsp::ProcessSpec monoSpec { spec.sampleRate, spec.maximumBlockSize, 1 };

    for (auto& filter : lowCut)
        filter.prepare (monoSpec);

    cachedLowCutHz = -1.0f;
    setLowCut (20.0f);

    reset();
}

void MultiVoiceChorus::reset()
{
    ring.clear();
    writeIndex = 0;

    for (auto& filter : lowCut)
        filter.reset();

    masterPhase = 0.0f;
}

void MultiVoiceChorus::setLowCut (float hz)
{
    const auto wanted = juce::jlimit (20.0f, 2000.0f, hz);

    if (std::abs (wanted - cachedLowCutHz) < 0.5f)
        return;

    cachedLowCutHz = wanted;

    const auto coefficients = Coefficients::makeHighPass (sampleRate, wanted, 0.7071f);

    for (auto& filter : lowCut)
        filter.coefficients = coefficients;
}

float MultiVoiceChorus::readTap (int channel, float delaySamples) const noexcept
{
    auto position = (float) writeIndex - delaySamples;

    while (position < 0.0f)
        position += (float) ringLength;

    const auto index = (int) position;
    const auto fraction = position - (float) index;
    const auto* data = ring.getReadPointer (channel);

    const auto a = data[index % ringLength];
    const auto b = data[(index + 1) % ringLength];

    return a + fraction * (b - a);
}

void MultiVoiceChorus::process (const juce::AudioBuffer<float>& input,
                                juce::AudioBuffer<float>& wet)
{
    const auto numSamples = input.getNumSamples();
    const auto channels = juce::jmin (numChannels,
                                      juce::jmin (input.getNumChannels(), wet.getNumChannels()));

    if (numSamples <= 0 || channels <= 0 || ringLength <= 0)
        return;

    const auto centre = centreMs * 0.001f * (float) sampleRate;
    const auto swing = swingMs * 0.001f * (float) sampleRate * depth;
    const auto phaseStep = rateHz / (float) sampleRate;
    const auto perVoice = 1.0f / (float) voices;

    for (int i = 0; i < numSamples; ++i)
    {
        float summed[2] = { 0.0f, 0.0f };

        for (int voice = 0; voice < voices; ++voice)
        {
            // One phase for the whole chorus, with each voice reading it an
            // equal share of a cycle later. Separate per-voice phases would
            // drift apart and, worse, would leave a voice stranded
            // mid-cycle when the voice count changed.
            auto voicePhase = masterPhase + (float) voice * perVoice;
            voicePhase -= std::floor (voicePhase);

            const auto modulation = std::sin (juce::MathConstants<float>::twoPi * voicePhase);
            const auto delaySamples = juce::jmax (2.0f, centre + swing * modulation);

            // Alternate sides, and widen with spread. At spread 0 every
            // voice is centred and the result sums to mono cleanly.
            const auto side = (voice % 2 == 0) ? 1.0f : -1.0f;
            const auto left = 0.5f * (1.0f - side * spread);
            const auto right = 0.5f * (1.0f + side * spread);

            for (int channel = 0; channel < channels; ++channel)
            {
                const auto tap = readTap (channel, delaySamples);
                const auto pan = channels < 2 ? 0.5f : (channel == 0 ? left : right);

                summed[juce::jmin (channel, 1)] += tap * pan * 2.0f * perVoice;
            }
        }

        for (int channel = 0; channel < channels; ++channel)
        {
            const auto value = summed[juce::jmin (channel, 1)];

            wet.setSample (channel, i, value);
            ring.setSample (channel, writeIndex,
                            input.getSample (channel, i) + value * feedback);
        }

        if (++writeIndex >= ringLength)
            writeIndex = 0;

        // Advanced per sample, not per block. At 8 Hz and a 512-sample
        // block, stepping once per block would quantise the modulation to
        // 10.7 ms and turn a smooth sweep into a staircase.
        masterPhase += phaseStep;

        if (masterPhase >= 1.0f)
            masterPhase -= std::floor (masterPhase);
    }

    // The low cut goes on the wet only. A chorus on the bottom of a voice
    // is mud, but filtering the whole signal to avoid it would thin out the
    // thing being thickened.
    for (int channel = 0; channel < juce::jmin (channels, (int) lowCut.size()); ++channel)
    {
        auto* data = wet.getWritePointer (channel);

        for (int i = 0; i < numSamples; ++i)
            data[i] = lowCut[(size_t) channel].processSample (data[i]);
    }
}
} // namespace KVL
