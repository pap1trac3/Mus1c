#include "Meters.h"
#include "LookAndFeel.h"

namespace KVL
{
LevelMeter::LevelMeter (juce::String labelText, Direction d)
    : label (std::move (labelText)), direction (d)
{
    setInterceptsMouseClicks (false, false);
}

float LevelMeter::normalise (float db) const
{
    if (direction == Direction::Downwards)
    {
        // Gain reduction: 0 dB is nothing happening, -20 dB is a full bar.
        return juce::jlimit (0.0f, 1.0f, -db / 20.0f);
    }

    return juce::jlimit (0.0f, 1.0f, (db - floorDb) / (ceilingDb - floorDb));
}

void LevelMeter::refresh (double secondsSinceLastRefresh)
{
    if (! source)
        return;

    const auto target = source();

    if (target > displayedDb)
        displayedDb = target;
    else
        displayedDb = juce::jmax (target, displayedDb - (float) (secondsSinceLastRefresh * 20.0));

    if (target >= peakHoldDb)
    {
        peakHoldDb = target;
        peakHoldSeconds = 0.0;
    }
    else
    {
        peakHoldSeconds += secondsSinceLastRefresh;

        if (peakHoldSeconds > 1.5)
            peakHoldDb = displayedDb;
    }

    repaint();
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    const auto labelArea = bounds.removeFromBottom (14.0f);
    g.setColour (Palette::textDim);
    g.setFont (10.0f);
    g.drawText (label, labelArea, juce::Justification::centred, false);

    const auto track = bounds.reduced (2.0f);

    g.setColour (Palette::background);
    g.fillRoundedRectangle (track, 2.0f);
    g.setColour (Palette::outline);
    g.drawRoundedRectangle (track, 2.0f, 1.0f);

    const auto proportion = normalise (displayedDb);
    const auto inner = track.reduced (2.0f);

    if (proportion > 0.001f)
    {
        auto bar = inner;
        bar = bar.removeFromBottom (inner.getHeight() * proportion);

        // Colour by headroom, not by bar height: the user needs to know they
        // are about to clip, which is a level, not a proportion of the meter.
        auto colour = Palette::good;

        if (direction == Direction::Downwards)
            colour = Palette::accent;
        else if (displayedDb > -1.0f)
            colour = Palette::danger;
        else if (displayedDb > -6.0f)
            colour = Palette::warning;

        g.setColour (colour);
        g.fillRoundedRectangle (bar, 1.5f);
    }

    const auto peak = normalise (peakHoldDb);

    if (peak > 0.001f)
    {
        const auto y = inner.getBottom() - inner.getHeight() * peak;
        g.setColour (Palette::text.withAlpha (0.8f));
        g.fillRect (inner.getX(), y - 1.0f, inner.getWidth(), 1.5f);
    }

    if (direction == Direction::Upwards)
    {
        // The only tick that matters when tracking: where clipping starts.
        const auto zeroY = inner.getBottom() - inner.getHeight() * normalise (0.0f);
        g.setColour (Palette::danger.withAlpha (0.45f));
        g.fillRect (inner.getX(), zeroY, inner.getWidth(), 1.0f);
    }
}
} // namespace KVL
