#include "MinimalSlider.h"

namespace KVL
{
void MinimalSlider::Look::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                            float sliderPos, float, float,
                                            juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    const auto centreY = bounds.getCentreY();
    const auto track = juce::Rectangle<float> (bounds.getX(), centreY - 1.5f,
                                               bounds.getWidth(), 3.0f);

    g.setColour (theme->cardBorder);
    g.fillRoundedRectangle (track, 1.5f);

    // Bipolar controls fill from the centre, so a cut and a boost of the
    // same size are mirror images rather than two different lengths.
    const auto bipolar = s.getMinimum() < -0.0001 && s.getMaximum() > 0.0001;
    const auto origin = bipolar ? bounds.getCentreX() : bounds.getX();

    g.setColour (theme->accent);
    g.fillRoundedRectangle ({ juce::jmin (origin, sliderPos), track.getY(),
                              std::abs (sliderPos - origin), track.getHeight() }, 1.5f);

    const auto knob = 9.0f;
    g.setColour (theme->card);
    g.fillEllipse (sliderPos - knob * 0.5f, centreY - knob * 0.5f, knob, knob);
    g.setColour (theme->accent);
    g.drawEllipse (sliderPos - knob * 0.5f, centreY - knob * 0.5f, knob, knob, 2.0f);
}

// ---------------------------------------------------------------------------
MinimalSlider::MinimalSlider (juce::AudioProcessorValueTreeState& state,
                              const juce::String& parameterId,
                              juce::String label, const juce::String& tooltip,
                              const Theme& t)
    : name (std::move (label)), theme (&t), look (t)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    slider.setTooltip (tooltip);
    slider.setLookAndFeel (&look);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        state, parameterId, slider);
}

MinimalSlider::~MinimalSlider()
{
    slider.setLookAndFeel (nullptr);
}

void MinimalSlider::setTheme (const Theme& t)
{
    theme = &t;
    look.setTheme (t);
    repaint();
}

void MinimalSlider::resized()
{
    auto bounds = getLocalBounds();
    bounds.removeFromLeft (72);        // the name, painted here
    bounds.removeFromRight (56);       // the value, painted here
    slider.setBounds (bounds);
}

void MinimalSlider::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    g.setColour (theme->textMuted);
    g.setFont (Fonts::body (11.0f));
    g.drawText (name, bounds.removeFromLeft (72).reduced (2, 0),
                juce::Justification::centredLeft, false);

    g.setColour (theme->text);
    g.setFont (Fonts::mono (11.0f));
    g.drawText (slider.getTextFromValue (slider.getValue()),
                bounds.removeFromRight (56).reduced (2, 0),
                juce::Justification::centredRight, false);
}
} // namespace KVL
