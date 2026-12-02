#include "LookAndFeel.h"

namespace KVL
{
namespace
{
    juce::Font interfaceFont (float height, bool bold = false)
    {
        // JUCE 7 takes the height directly. FontOptions is an 8.x type and
        // does not exist here.
        juce::Font font { height };

        if (bold)
            font = font.boldened();

        return font;
    }
}

KaliqueLookAndFeel::KaliqueLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Palette::background);
    setColour (juce::Label::textColourId,                 Palette::text);
    setColour (juce::Slider::textBoxTextColourId,         Palette::text);
    setColour (juce::Slider::textBoxOutlineColourId,      juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId,   juce::Colours::transparentBlack);
    setColour (juce::ComboBox::backgroundColourId,        Palette::panelRaised);
    setColour (juce::ComboBox::textColourId,              Palette::text);
    setColour (juce::ComboBox::outlineColourId,           Palette::outline);
    setColour (juce::ComboBox::arrowColourId,             Palette::accent);
    setColour (juce::PopupMenu::backgroundColourId,       Palette::panel);
    setColour (juce::PopupMenu::textColourId,             Palette::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::accentDim);
    setColour (juce::PopupMenu::highlightedTextColourId,  Palette::text);
    setColour (juce::TextButton::buttonColourId,          Palette::panelRaised);
    setColour (juce::TextButton::textColourOffId,         Palette::text);
    setColour (juce::TextButton::textColourOnId,          Palette::background);
    setColour (juce::ToggleButton::textColourId,          Palette::text);
    setColour (juce::TooltipWindow::backgroundColourId,   Palette::panelRaised);
    setColour (juce::TooltipWindow::textColourId,         Palette::text);
    setColour (juce::TooltipWindow::outlineColourId,      Palette::outline);
    setColour (juce::TextEditor::backgroundColourId,      Palette::panelRaised);
    setColour (juce::TextEditor::textColourId,            Palette::text);
    setColour (juce::TextEditor::outlineColourId,         Palette::outline);
    setColour (juce::TextEditor::focusedOutlineColourId,  Palette::accent);
    setColour (juce::TextEditor::highlightColourId,       Palette::accentDim);
    setColour (juce::CaretComponent::caretColourId,       Palette::accent);
}

bool KaliqueLookAndFeel::isBipolar (const juce::Slider& slider)
{
    return slider.getMinimum() < -0.0001 && slider.getMaximum() > 0.0001;
}

void KaliqueLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float rotaryStartAngle,
                                           float rotaryEndAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const auto thickness = juce::jmax (3.0f, radius * 0.22f);
    const auto arcRadius = radius - thickness * 0.5f;

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                         rotaryStartAngle, rotaryEndAngle, true);
    g.setColour (Palette::outline);
    g.strokePath (track, juce::PathStrokeType (thickness, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));

    const auto angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    // Bipolar controls fill outwards from twelve o'clock, so a cut and a
    // boost of the same size are mirror images instead of two lengths.
    const auto fillFrom = isBipolar (slider)
                              ? rotaryStartAngle + 0.5f * (rotaryEndAngle - rotaryStartAngle)
                              : rotaryStartAngle;

    if (std::abs (angle - fillFrom) > 0.001f)
    {
        juce::Path fill;
        fill.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                            juce::jmin (fillFrom, angle), juce::jmax (fillFrom, angle), true);
        g.setColour (slider.isEnabled() ? Palette::accent : Palette::textDim);
        g.strokePath (fill, juce::PathStrokeType (thickness, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    }

    juce::Path pointer;
    const auto pointerLength = arcRadius - thickness * 0.9f;
    pointer.startNewSubPath (centre.x + std::sin (angle) * (pointerLength * 0.35f),
                             centre.y - std::cos (angle) * (pointerLength * 0.35f));
    pointer.lineTo (centre.x + std::sin (angle) * pointerLength,
                    centre.y - std::cos (angle) * pointerLength);

    g.setColour (Palette::text);
    g.strokePath (pointer, juce::PathStrokeType (juce::jmax (1.5f, thickness * 0.35f),
                                                 juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
}

void KaliqueLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                       int, int, int, int, juce::ComboBox& box)
{
    // Not const: removeFromRight mutates the rectangle it is called on.
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);

    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    const auto arrowArea = bounds.removeFromRight (juce::jmin (20.0f, bounds.getWidth() * 0.3f));

    juce::Path arrow;
    arrow.startNewSubPath (arrowArea.getCentreX() - 4.0f, arrowArea.getCentreY() - 2.0f);
    arrow.lineTo (arrowArea.getCentreX(), arrowArea.getCentreY() + 3.0f);
    arrow.lineTo (arrowArea.getCentreX() + 4.0f, arrowArea.getCentreY() - 2.0f);

    g.setColour (box.findColour (juce::ComboBox::arrowColourId));
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}

void KaliqueLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 30, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void KaliqueLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool shouldDrawAsHighlighted, bool shouldDrawAsDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    auto fill = button.getToggleState() ? Palette::accent : backgroundColour;

    if (shouldDrawAsDown)
        fill = fill.brighter (0.25f);
    else if (shouldDrawAsHighlighted)
        fill = fill.brighter (0.12f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (button.getToggleState() ? Palette::accent : Palette::outline);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);
}

void KaliqueLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                           bool shouldDrawAsHighlighted, bool shouldDrawAsDown)
{
    drawButtonBackground (g, button, button.findColour (juce::TextButton::buttonColourId),
                          shouldDrawAsHighlighted, shouldDrawAsDown);

    g.setColour (button.getToggleState() ? Palette::background : Palette::text);
    g.setFont (interfaceFont (13.0f, true));
    g.drawText (button.getButtonText(), button.getLocalBounds(),
                juce::Justification::centred, false);
}

void KaliqueLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    g.fillAll (Palette::panel);
    g.setColour (Palette::outline);
    g.drawRect (0, 0, width, height, 1);
}

juce::Font KaliqueLookAndFeel::getLabelFont (juce::Label& label)
{
    // The label's own font wins. Deriving one from the label's height here
    // threw away every setFont the editor had made, which silently inflated
    // the small captions until they truncated to "Low..." and "DYN...".
    return label.getFont();
}

juce::Font KaliqueLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return interfaceFont (14.0f);
}

juce::Font KaliqueLookAndFeel::getPopupMenuFont()
{
    return interfaceFont (14.0f);
}
} // namespace KVL
