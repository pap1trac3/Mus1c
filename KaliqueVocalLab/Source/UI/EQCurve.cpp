#include "EQCurve.h"
#include "LookAndFeel.h"
#include "../PluginProcessor.h"

namespace KVL
{
namespace
{
    constexpr float handleRadius = 5.5f;
    constexpr float analyserFloorDb = -78.0f;
    constexpr float analyserCeilingDb = -6.0f;
    constexpr float analyserFallDbPerSecond = 24.0f;

    const char* const bandNames[] = { "Low", "Low Mid", "Presence", "Air" };

    const char* const bandIds[] = { ParamID::lowGain, ParamID::lowMidGain,
                                    ParamID::presenceGain, ParamID::airGain };
}

juce::Colour EQCurve::colourBackground() const
{
    // In the minimal theme the curve sits on the drawer's own white card,
    // so it paints no ground of its own: a second panel inside a panel is
    // exactly the box-in-a-box the design set out to avoid.
    return theme != nullptr ? theme->card : Palette::background;
}

juce::Colour EQCurve::colourGrid() const
{
    return theme != nullptr ? theme->grid : Palette::outline.withAlpha (0.7f);
}

juce::Colour EQCurve::colourText() const
{
    return theme != nullptr ? theme->text : Palette::text;
}

juce::Colour EQCurve::colourMuted() const
{
    return theme != nullptr ? theme->textMuted : Palette::textDim;
}

juce::Colour EQCurve::colourAccent() const
{
    return theme != nullptr ? theme->accent : Palette::accent;
}

juce::Colour EQCurve::colourAlert() const
{
    return theme != nullptr ? theme->delay : Palette::warning;
}

EQCurve::EQCurve (KaliqueVocalLabProcessor& p) : processor (p)
{
    for (int i = 0; i < numPoints; ++i)
        frequencies[(size_t) i] = frequencyAt (i);

    staticCurve.fill (0.0f);
    liveCurve.fill (0.0f);
    analyser.fill (analyserFloorDb);
    bandGainDb.fill (0.0f);
    bandExcess.fill (0.0f);

    setMouseCursor (juce::MouseCursor::NormalCursor);
}

EQCurve::~EQCurve() = default;

// ---------------------------------------------------------------------------
float EQCurve::proportionOfHz (float hz)
{
    return (float) (std::log (juce::jlimit (minHz, maxHz, hz) / minHz) / std::log (maxHz / minHz));
}

float EQCurve::frequencyAt (int index)
{
    // Logarithmic, because hearing is: an octave should take the same width
    // at the bottom of the plot as at the top.
    const auto proportion = (float) index / (float) (numPoints - 1);
    return minHz * std::pow (maxHz / minHz, proportion);
}

juce::Rectangle<float> EQCurve::plotArea() const
{
    return getLocalBounds().toFloat().reduced (1.0f).reduced (4.0f, 6.0f);
}

float EQCurve::xForHz (float hz) const
{
    const auto plot = plotArea();
    return plot.getX() + plot.getWidth() * proportionOfHz (hz);
}

float EQCurve::yForDb (float db) const
{
    const auto plot = plotArea();
    return plot.getCentreY()
           - juce::jlimit (-rangeDb, rangeDb, db) / rangeDb * plot.getHeight() * 0.5f;
}

float EQCurve::dbForY (float y) const
{
    const auto plot = plotArea();
    const auto halfHeight = juce::jmax (1.0f, plot.getHeight() * 0.5f);

    return juce::jlimit (-rangeDb, rangeDb, (plot.getCentreY() - y) / halfHeight * rangeDb);
}

juce::Point<float> EQCurve::handleCentre (int band) const
{
    return { xForHz (VocalChain::bandFrequency (band)),
             yForDb (bandGainDb[(size_t) band]) };
}

int EQCurve::bandUnderMouse (juce::Point<float> position) const
{
    auto best = -1;
    auto bestDistance = handleRadius * 2.6f;

    for (int band = 0; band < numBands; ++band)
    {
        const auto distance = handleCentre (band).getDistanceFrom (position);

        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = band;
        }
    }

    return best;
}

juce::RangedAudioParameter* EQCurve::gainParameterFor (int band) const
{
    if (! juce::isPositiveAndBelow (band, numBands))
        return nullptr;

    return processor.getParameters().getParameter (bandIds[band]);
}

// ---------------------------------------------------------------------------
void EQCurve::refresh()
{
    const auto now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const auto elapsed = lastRefreshSeconds > 0.0
                             ? juce::jlimit (0.001, 0.25, now - lastRefreshSeconds)
                             : 1.0 / 30.0;
    lastRefreshSeconds = now;

    auto changed = false;

    const auto wasDynamic = dynamic;
    dynamic = processor.isEqDynamic();
    changed = changed || dynamic != wasDynamic;

    for (int band = 0; band < numBands; ++band)
    {
        if (auto* parameter = gainParameterFor (band))
        {
            const auto value = parameter->convertFrom0to1 (parameter->getValue());

            if (std::abs (value - bandGainDb[(size_t) band]) > 0.01f)
            {
                bandGainDb[(size_t) band] = value;
                changed = true;
            }
        }

        const auto excess = dynamic ? processor.getBandExcess (band) : 0.0f;

        if (std::abs (excess - bandExcess[(size_t) band]) > 0.01f)
        {
            bandExcess[(size_t) band] = excess;
            changed = true;
        }
    }

    // One call per curve, not one per point: each point used to rebuild all
    // five filters, which was 800 reference-counted allocations per curve
    // per frame and by some way the most expensive thing the editor did.
    std::array<float, (size_t) numPoints> wanted {};

    processor.getEqMagnitudesDb (frequencies.data(), wanted.data(), numPoints);

    for (int i = 0; i < numPoints; ++i)
    {
        if (std::abs (wanted[(size_t) i] - staticCurve[(size_t) i]) > 0.02f)
        {
            staticCurve[(size_t) i] = wanted[(size_t) i];
            changed = true;
        }
    }

    if (dynamic)
        processor.getLiveEqMagnitudesDb (frequencies.data(), wanted.data(), numPoints);

    for (int i = 0; i < numPoints; ++i)
    {
        if (std::abs (wanted[(size_t) i] - liveCurve[(size_t) i]) > 0.02f)
        {
            liveCurve[(size_t) i] = wanted[(size_t) i];
            changed = true;
        }
    }

    // --- analyser -----------------------------------------------------------
    auto& tap = processor.getSpectrumTap();
    const auto rate = processor.getSampleRate() > 1000.0 ? processor.getSampleRate() : 48000.0;
    const auto fresh = tap.pull();
    const auto fall = (float) (elapsed * analyserFallDbPerSecond);

    auto anySignal = false;

    for (int i = 0; i < numPoints; ++i)
    {
        auto& value = analyser[(size_t) i];
        auto target = analyserFloorDb;

        if (fresh)
        {
            // One plot point covers many bins at the top of the range and
            // less than one at the bottom, so take the loudest bin in the
            // point's own slice of the axis and never let the slice be
            // empty. Averaging instead would bury a narrow resonance, which
            // is the thing a producer is hunting for.
            const auto lowHz = frequencyAt (juce::jmax (0, i - 1));
            const auto highHz = frequencyAt (juce::jmin (numPoints - 1, i + 1));

            const auto firstBin = juce::jmax (1, (int) std::floor (lowHz * SpectrumTap::fftSize / rate));
            const auto lastBin = juce::jmax (firstBin,
                                             (int) std::ceil (highHz * SpectrumTap::fftSize / rate));

            auto peak = 0.0f;

            for (int bin = firstBin; bin <= lastBin && bin < SpectrumTap::numBins; ++bin)
                peak = juce::jmax (peak, tap.getMagnitude (bin));

            target = peak > 1.0e-6f ? juce::Decibels::gainToDecibels (peak) : analyserFloorDb;
        }

        value = target > value ? target : juce::jmax (target, value - fall);
        value = juce::jmax (value, analyserFloorDb);

        anySignal = anySignal || value > analyserFloorDb + 1.0f;
    }

    if (fresh || anySignal != analyserHasSignal)
        changed = true;

    analyserHasSignal = anySignal;

    if (changed)
        repaint();
}

// ---------------------------------------------------------------------------
void EQCurve::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
    const auto plot = plotArea();

    if (! minimal())
    {
        g.setColour (colourBackground());
        g.fillRoundedRectangle (bounds, 4.0f);
    }

    // --- grid ---------------------------------------------------------------
    g.setColour (colourGrid());

    for (const auto db : { -12.0f, -6.0f, 6.0f, 12.0f })
        g.fillRect (plot.getX(), yForDb (db), plot.getWidth(), 1.0f);

    g.setFont (9.0f);

    for (const auto hz : { 100.0f, 1000.0f, 10000.0f })
    {
        const auto x = xForHz (hz);

        g.setColour (colourGrid());
        g.fillRect (x, plot.getY(), 1.0f, plot.getHeight());

        g.setColour (colourMuted());
        g.drawText (hz >= 1000.0f ? juce::String (juce::roundToInt (hz / 1000.0f)) + "k"
                                  : juce::String (juce::roundToInt (hz)),
                    juce::Rectangle<float> (x + 2.0f, plot.getBottom() - 11.0f, 26.0f, 10.0f),
                    juce::Justification::centredLeft, false);
    }

    // --- analyser -----------------------------------------------------------
    if (analyserHasSignal)
    {
        const auto analyserY = [this, plot] (float db)
        {
            const auto proportion = juce::jlimit (0.0f, 1.0f,
                (db - analyserFloorDb) / (analyserCeilingDb - analyserFloorDb));

            return plot.getBottom() - plot.getHeight() * proportion;
        };

        juce::Path spectrum;
        spectrum.startNewSubPath (plot.getX(), plot.getBottom());

        for (int i = 0; i < numPoints; ++i)
        {
            const auto x = plot.getX() + plot.getWidth() * (float) i / (float) (numPoints - 1);
            spectrum.lineTo (x, analyserY (analyser[(size_t) i]));
        }

        spectrum.lineTo (plot.getRight(), plot.getBottom());
        spectrum.closeSubPath();

        // Behind the curve and well under it in weight: this is context for
        // the decision, not the decision.
        g.setColour (colourText().withAlpha (minimal() ? 0.10f : 0.13f));
        g.fillPath (spectrum);
    }

    g.setColour (colourText().withAlpha (0.35f));
    g.fillRect (plot.getX(), plot.getCentreY(), plot.getWidth(), 1.0f);

    // --- curves -------------------------------------------------------------
    const auto buildPath = [this, plot] (const std::array<float, (size_t) numPoints>& values)
    {
        juce::Path path;

        for (int i = 0; i < numPoints; ++i)
        {
            const auto x = plot.getX() + plot.getWidth() * (float) i / (float) (numPoints - 1);
            const auto y = yForDb (values[(size_t) i]);

            if (i == 0)
                path.startNewSubPath (x, y);
            else
                path.lineTo (x, y);
        }

        return path;
    };

    const auto live = buildPath (liveCurve);

    auto fill = live;
    fill.lineTo (plot.getRight(), plot.getCentreY());
    fill.lineTo (plot.getX(), plot.getCentreY());
    fill.closeSubPath();

    g.setColour (colourAccent().withAlpha (minimal() ? 0.12f : 0.18f));
    g.fillPath (fill);

    if (dynamic)
    {
        // The knobs' curve, as a dashed ghost: where the band would sit if
        // it were not moving. Drawn only when it can differ from the live
        // one, so a second line never appears without meaning something.
        const auto ghost = buildPath (staticCurve);

        g.setColour (colourText().withAlpha (0.28f));

        juce::PathStrokeType dashed (1.0f);
        const float dashes[] = { 4.0f, 3.0f };
        juce::Path dashedPath;
        dashed.createDashedStroke (dashedPath, ghost, dashes, 2);
        g.fillPath (dashedPath);
    }

    g.setColour (colourAccent());
    g.strokePath (live, juce::PathStrokeType (minimal() ? 1.4f : 1.8f,
                                              juce::PathStrokeType::curved));

    // --- handles ------------------------------------------------------------
    for (int band = 0; band < numBands; ++band)
    {
        const auto centre = handleCentre (band);
        const auto active = band == draggedBand || band == hoveredBand;
        const auto base = minimal() ? handleRadius - 1.0f : handleRadius;
        const auto radius = active ? base + 1.5f : base;

        // A ring that fills as the band's detector finds energy: when a band
        // is dynamic, this is the thing that tells you it is about to move.
        if (dynamic && bandExcess[(size_t) band] > 0.01f)
        {
            juce::Path ring;
            ring.addCentredArc (centre.x, centre.y, radius + 3.0f, radius + 3.0f, 0.0f,
                                0.0f, juce::MathConstants<float>::twoPi * bandExcess[(size_t) band],
                                true);

            g.setColour (colourAlert().withAlpha (0.85f));
            g.strokePath (ring, juce::PathStrokeType (2.0f));
        }

        g.setColour (colourBackground());
        g.fillEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f);

        g.setColour (active ? colourText() : colourAccent());
        g.drawEllipse (centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f, 2.0f);
    }

    if (hoveredBand >= 0 || draggedBand >= 0)
    {
        const auto band = draggedBand >= 0 ? draggedBand : hoveredBand;

        g.setColour (colourText());
        g.setFont (10.0f);
        g.drawText (juce::String (bandNames[band]) + "  "
                        + juce::String (bandGainDb[(size_t) band], 1) + " dB",
                    plot.reduced (4.0f, 2.0f).removeFromTop (12.0f),
                    juce::Justification::centredRight, false);
    }

    if (! minimal())
    {
        g.setColour (Palette::outline);
        g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
    }
}

// ---------------------------------------------------------------------------
void EQCurve::mouseMove (const juce::MouseEvent& event)
{
    const auto band = bandUnderMouse (event.position.toFloat());

    if (band != hoveredBand)
    {
        hoveredBand = band;
        setMouseCursor (band >= 0 ? juce::MouseCursor::UpDownResizeCursor
                                  : juce::MouseCursor::NormalCursor);
        setTooltip (band >= 0
                        ? juce::String (bandNames[band])
                              + ": drag to set the gain, double-click for flat."
                        : juce::String());
        repaint();
    }
}

void EQCurve::mouseExit (const juce::MouseEvent&)
{
    if (hoveredBand >= 0)
    {
        hoveredBand = -1;
        setMouseCursor (juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EQCurve::mouseDown (const juce::MouseEvent& event)
{
    draggedBand = bandUnderMouse (event.position.toFloat());

    if (draggedBand < 0)
        return;

    dragStartDb = bandGainDb[(size_t) draggedBand];

    // beginChangeGesture, or the host records the drag as a scatter of
    // unrelated values instead of one move.
    if (auto* parameter = gainParameterFor (draggedBand))
        parameter->beginChangeGesture();

    repaint();
}

void EQCurve::mouseDrag (const juce::MouseEvent& event)
{
    if (draggedBand < 0)
        return;

    auto* parameter = gainParameterFor (draggedBand);

    if (parameter == nullptr)
        return;

    // Relative to where the drag started, not to the absolute pointer
    // position: grabbing a handle slightly off-centre must not make the band
    // jump before it moves.
    const auto deltaDb = dbForY (event.position.y) - dbForY ((float) event.getMouseDownY());
    const auto wanted = juce::jlimit (-12.0f, 12.0f, dragStartDb + deltaDb);

    parameter->setValueNotifyingHost (parameter->convertTo0to1 (wanted));
    bandGainDb[(size_t) draggedBand] = wanted;

    repaint();
}

void EQCurve::mouseUp (const juce::MouseEvent&)
{
    if (draggedBand < 0)
        return;

    if (auto* parameter = gainParameterFor (draggedBand))
        parameter->endChangeGesture();

    draggedBand = -1;
    repaint();
}

void EQCurve::mouseDoubleClick (const juce::MouseEvent& event)
{
    const auto band = bandUnderMouse (event.position.toFloat());

    if (band < 0)
        return;

    if (auto* parameter = gainParameterFor (band))
    {
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (0.0f));
        parameter->endChangeGesture();
    }

    bandGainDb[(size_t) band] = 0.0f;
    repaint();
}
} // namespace KVL
