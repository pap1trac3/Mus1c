#include "EQCurve.h"
#include "LookAndFeel.h"

namespace KVL
{
EQCurve::EQCurve()
{
    setInterceptsMouseClicks (false, false);
    magnitudes.fill (0.0f);
}

float EQCurve::frequencyAt (int index)
{
    // Logarithmic, because hearing is: an octave should take the same width
    // at the bottom of the plot as at the top.
    const auto proportion = (float) index / (float) (numPoints - 1);
    return minHz * std::pow (maxHz / minHz, proportion);
}

void EQCurve::refresh()
{
    if (! source)
        return;

    auto changed = false;

    for (int i = 0; i < numPoints; ++i)
    {
        const auto value = source (frequencyAt (i));

        if (std::abs (value - magnitudes[(size_t) i]) > 0.02f)
        {
            magnitudes[(size_t) i] = value;
            changed = true;
        }
    }

    if (changed)
        repaint();
}

void EQCurve::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);

    g.setColour (Palette::background);
    g.fillRoundedRectangle (bounds, 4.0f);

    const auto plot = bounds.reduced (4.0f, 6.0f);
    const auto centreY = plot.getCentreY();

    const auto yFor = [&] (float db)
    {
        return centreY - juce::jlimit (-rangeDb, rangeDb, db) / rangeDb * plot.getHeight() * 0.5f;
    };

    g.setColour (Palette::outline.withAlpha (0.7f));

    for (const auto db : { -12.0f, -6.0f, 6.0f, 12.0f })
        g.fillRect (plot.getX(), yFor (db), plot.getWidth(), 1.0f);

    // Decade marks, labelled, so the curve can be read as frequencies
    // rather than as a shape.
    g.setFont (9.0f);

    for (const auto hz : { 100.0f, 1000.0f, 10000.0f })
    {
        const auto proportion = std::log (hz / minHz) / std::log (maxHz / minHz);
        const auto x = plot.getX() + plot.getWidth() * (float) proportion;

        g.setColour (Palette::outline.withAlpha (0.7f));
        g.fillRect (x, plot.getY(), 1.0f, plot.getHeight());

        g.setColour (Palette::textDim);
        g.drawText (hz >= 1000.0f ? juce::String (hz / 1000.0f, 0) + "k" : juce::String (hz, 0),
                    juce::Rectangle<float> (x + 2.0f, plot.getBottom() - 11.0f, 26.0f, 10.0f),
                    juce::Justification::centredLeft, false);
    }

    g.setColour (Palette::text.withAlpha (0.35f));
    g.fillRect (plot.getX(), centreY, plot.getWidth(), 1.0f);

    juce::Path curve;

    for (int i = 0; i < numPoints; ++i)
    {
        const auto x = plot.getX() + plot.getWidth() * (float) i / (float) (numPoints - 1);
        const auto y = yFor (magnitudes[(size_t) i]);

        if (i == 0)
            curve.startNewSubPath (x, y);
        else
            curve.lineTo (x, y);
    }

    auto fill = curve;
    fill.lineTo (plot.getRight(), centreY);
    fill.lineTo (plot.getX(), centreY);
    fill.closeSubPath();

    g.setColour (Palette::accent.withAlpha (0.18f));
    g.fillPath (fill);

    g.setColour (Palette::accent);
    g.strokePath (curve, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));

    g.setColour (Palette::outline);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
}
} // namespace KVL
