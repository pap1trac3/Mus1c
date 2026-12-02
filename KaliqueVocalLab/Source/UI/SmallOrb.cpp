#include "SmallOrb.h"

namespace KVL
{
SmallOrb::SmallOrb (juce::AudioProcessorValueTreeState& s, const juce::String& id,
                    juce::String labelText, juce::Colour c, const Theme& t)
    : state (s), parameterId (id), label (std::move (labelText)), accent (c), theme (&t)
{
    displayed = currentValue();
    setTooltip (label + ": drag up for more, down for less. Click to bypass.");
}

juce::RangedAudioParameter* SmallOrb::parameter() const
{
    return state.getParameter (parameterId);
}

float SmallOrb::currentValue() const
{
    if (auto* p = parameter())
        return p->convertFrom0to1 (p->getValue());

    return 0.0f;
}

void SmallOrb::advance (float secondsElapsed, bool reduceMotion)
{
    motionEnabled = ! reduceMotion;

    const auto target = currentValue();
    const auto eased = juce::jlimit (0.0f, 1.0f, 9.0f * secondsElapsed);
    const auto moved = std::abs (target - displayed) > 0.05f;

    displayed += (target - displayed) * eased;

    if (motionEnabled)
        wobblePhase += secondsElapsed * 0.9f;

    if (moved || motionEnabled)
        repaint();
}

void SmallOrb::paint (juce::Graphics& g)
{
    // Not const: removeFromBottom mutates the rectangle it is called on.
    auto bounds = getLocalBounds().toFloat();
    auto textArea = bounds.removeFromBottom (26.0f);
    const auto available = juce::jmin (bounds.getWidth(), bounds.getHeight());

    // Size carries the value, but never all the way to nothing: an orb that
    // vanished at zero could not be grabbed to turn back up. A third of the
    // diameter is the floor, which still reads clearly as "off".
    const auto proportion = juce::jlimit (0.0f, 1.0f, displayed * 0.01f);
    const auto diameter = available * (0.34f + 0.66f * proportion);

    auto circle = juce::Rectangle<float> (diameter, diameter).withCentre (bounds.getCentre());

    if (motionEnabled)
    {
        // A slow breath so the orb reads as liquid rather than as a dot.
        const auto breathe = 1.0f + 0.03f * std::sin (wobblePhase);
        circle = circle.withSizeKeepingCentre (circle.getWidth() * breathe,
                                               circle.getHeight() / breathe);
    }

    const auto off = displayed < 0.5f;

    // --- halo ---------------------------------------------------------------
    if (! off)
    {
        juce::ColourGradient halo (accent.withAlpha (0.22f * proportion + 0.05f),
                                   circle.getCentreX(), circle.getCentreY(),
                                   accent.withAlpha (0.0f),
                                   circle.getCentreX(), circle.getY() - diameter * 0.4f, true);
        g.setGradientFill (halo);
        g.fillEllipse (circle.expanded (diameter * 0.32f));
    }

    // --- body ---------------------------------------------------------------
    {
        const auto top = off ? theme->cardBorder : accent.brighter (0.55f);
        const auto bottom = off ? theme->cardBorder.darker (0.08f) : accent;

        juce::ColourGradient body (top, circle.getCentreX(), circle.getY(),
                                   bottom, circle.getCentreX(), circle.getBottom(), false);
        g.setGradientFill (body);
        g.fillEllipse (circle);
    }

    {
        const auto spot = juce::Rectangle<float> (circle.getWidth() * 0.55f,
                                                  circle.getHeight() * 0.34f)
                              .withCentre ({ circle.getCentreX() - circle.getWidth() * 0.12f,
                                             circle.getCentreY() - circle.getHeight() * 0.28f });

        g.setColour (juce::Colours::white.withAlpha (off ? 0.25f : 0.45f));
        g.fillEllipse (spot);
    }

    if (hovered)
    {
        g.setColour (off ? theme->textMuted : accent.darker (0.3f));
        g.drawEllipse (circle.expanded (3.0f), 1.5f);
    }

    // --- label and value ----------------------------------------------------
    g.setColour (theme->textMuted);
    g.setFont (Fonts::body (10.0f));
    g.drawText (label.toUpperCase(), textArea.removeFromTop (12.0f),
                juce::Justification::centred, false);

    g.setColour (off ? theme->textFaint : theme->text);
    g.setFont (Fonts::mono (11.0f));
    g.drawText (off ? juce::String ("off")
                    : juce::String (juce::roundToInt (displayed)) + "%",
                textArea, juce::Justification::centred, false);
}

// ---------------------------------------------------------------------------
void SmallOrb::mouseEnter (const juce::MouseEvent&) { hovered = true;  repaint(); }
void SmallOrb::mouseExit  (const juce::MouseEvent&) { hovered = false; repaint(); }

void SmallOrb::mouseDown (const juce::MouseEvent&)
{
    dragMoved = false;
    dragStart = currentValue();

    if (auto* p = parameter())
        p->beginChangeGesture();
}

void SmallOrb::mouseDrag (const juce::MouseEvent& event)
{
    if (event.getDistanceFromDragStart() > 3)
        dragMoved = true;

    if (! dragMoved)
        return;

    auto* p = parameter();

    if (p == nullptr)
        return;

    // A drag of twice the orb's height covers the full range, so the gesture
    // has some resolution even on a 56-pixel control.
    const auto span = juce::jmax (60.0f, (float) getHeight() * 2.0f);
    const auto delta = -(float) event.getDistanceFromDragStartY() / span * 100.0f;

    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (0.0f, 100.0f, dragStart + delta)));
}

void SmallOrb::mouseUp (const juce::MouseEvent&)
{
    auto* p = parameter();

    if (p == nullptr)
        return;

    if (! dragMoved)
    {
        // Tap bypasses, and remembers the value so tapping again restores
        // it rather than leaving the user to find the number again.
        const auto current = currentValue();

        if (current > 0.5f)
        {
            restoreValue = current;
            p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
        }
        else
        {
            p->setValueNotifyingHost (p->convertTo0to1 (restoreValue));
        }
    }

    p->endChangeGesture();
}
} // namespace KVL
