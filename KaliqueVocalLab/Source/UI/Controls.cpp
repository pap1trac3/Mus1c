#include "Controls.h"
#include "LookAndFeel.h"
#include "../PitchCorrector.h"

namespace KVL
{
namespace
{
    /** Hz to a MIDI note number, which is what noteName takes. */
    float midiNoteOf (float hz)
    {
        return hz > 1.0f ? 69.0f + 12.0f * std::log2 (hz / 440.0f) : 0.0f;
    }
}

ParameterKnob::ParameterKnob (juce::AudioProcessorValueTreeState& state,
                              const juce::String& parameterId,
                              const juce::String& displayName,
                              const juce::String& tooltip)
    : name (displayName)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 15);
    slider.setTooltip (tooltip);

    if (auto* parameter = state.getParameter (parameterId))
    {
        // No formatting here: the SliderAttachment made below installs the
        // parameter's own string function on the slider, so the readout and
        // the host's automation lane always agree.
        //
        // Double-click returns to the parameter's default rather than to the
        // middle of the range, which for a skewed knob are not the same place.
        slider.setDoubleClickReturnValue (true,
            parameter->convertFrom0to1 (parameter->getDefaultValue()));
    }

    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, parameterId, slider);
}

void ParameterKnob::resized()
{
    auto bounds = getLocalBounds();
    bounds.removeFromTop (14);        // the name, painted by this component
    slider.setBounds (bounds);
}

void ParameterKnob::paint (juce::Graphics& g)
{
    g.setColour (Palette::textDim);
    g.setFont (11.0f);
    g.drawText (name, getLocalBounds().removeFromTop (14),
                juce::Justification::centred, false);
}

// ---------------------------------------------------------------------------
SectionPanel::SectionPanel (juce::String title) : heading (std::move (title))
{
    setInterceptsMouseClicks (false, true);
}

juce::Rectangle<int> SectionPanel::getContentBounds() const
{
    return getLocalBounds().reduced (8).withTrimmedTop (heading.isEmpty() ? 0 : 16);
}

void SectionPanel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (Palette::panel);
    g.fillRoundedRectangle (bounds, 6.0f);
    g.setColour (Palette::outline);
    g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

    if (heading.isNotEmpty())
    {
        g.setColour (Palette::accent);
        g.setFont (juce::Font { 10.0f }.boldened());
        g.drawText (heading.toUpperCase(),
                    getLocalBounds().reduced (10, 6).removeFromTop (14),
                    juce::Justification::centredLeft, false);
    }
}

// ---------------------------------------------------------------------------
void PitchReadout::setValues (float detectedHz, float targetHz, float cents, bool voiced)
{
    if (std::abs (detectedHz - detected) < 0.1f
        && std::abs (cents - centsOffset) < 0.5f
        && voiced == isVoiced)
        return;

    detected = detectedHz;
    target = targetHz;
    centsOffset = cents;
    isVoiced = voiced;
    repaint();
}

void PitchReadout::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().reduced (4);

    const auto noteArea = bounds.removeFromLeft (juce::jmin (76, bounds.getWidth() / 2));

    g.setColour (isVoiced ? Palette::text : Palette::textDim);
    g.setFont (juce::Font { 26.0f }.boldened());
    g.drawText (isVoiced ? PitchCorrector::noteName (midiNoteOf (detected)) : juce::String ("--"),
                noteArea, juce::Justification::centredLeft, false);

    g.setFont (11.0f);
    g.setColour (Palette::textDim);

    auto detail = bounds.removeFromTop (bounds.getHeight() / 2);
    g.drawText (isVoiced ? juce::String (detected, 1) + " Hz -> " + juce::String (target, 1) + " Hz"
                         : juce::String ("no pitch detected"),
                detail, juce::Justification::centredLeft, false);

    if (! isVoiced)
        return;

    // The number sits beside the bar, not on top of it. roundToInt, not a
    // decimal count of zero, which JUCE reads as "shortest representation"
    // and which printed "+52.5177 cents" across the bar it was covering.
    auto readout = bounds.removeFromRight (juce::jmin (62, bounds.getWidth() / 2));
    bounds.removeFromRight (4);

    g.setColour (Palette::textDim);
    g.setFont (10.0f);
    g.drawText (juce::String (centsOffset >= 0.0f ? "+" : "")
                    + juce::String (juce::roundToInt (centsOffset)) + " cents",
                readout, juce::Justification::centredRight, false);

    // Left of centre is flat, right is sharp. A bar rather than a number
    // because the eye reads "drifting sharp" instantly and reads
    // "+31 cents" only after thinking about it.
    const auto bar = bounds.toFloat().reduced (0.0f, 4.0f);

    if (bar.getWidth() < 8.0f)
        return;

    const auto centre = bar.getCentreX();
    const auto proportion = juce::jlimit (-1.0f, 1.0f, centsOffset / 50.0f);

    g.setColour (Palette::outline);
    g.fillRoundedRectangle (bar, 2.0f);

    g.setColour (std::abs (centsOffset) < 10.0f ? Palette::good : Palette::warning);

    const auto width = std::abs (proportion) * bar.getWidth() * 0.5f;
    g.fillRoundedRectangle (proportion < 0.0f ? centre - width : centre,
                            bar.getY(), juce::jmax (1.5f, width), bar.getHeight(), 2.0f);

    g.setColour (Palette::text.withAlpha (0.6f));
    g.fillRect (centre - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);
}
} // namespace KVL
