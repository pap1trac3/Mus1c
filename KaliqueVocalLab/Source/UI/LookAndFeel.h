#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace KVL
{
/** The one place the palette is defined. Nothing else names a colour. */
namespace Palette
{
    const juce::Colour background   { 0xff181818 };
    const juce::Colour panel        { 0xff222222 };
    const juce::Colour panelRaised  { 0xff2a2a2a };
    const juce::Colour outline      { 0xff343434 };
    const juce::Colour text         { 0xffe8e8e8 };
    const juce::Colour textDim      { 0xff8a8a8a };
    const juce::Colour accent       { 0xff00d4ff };
    const juce::Colour accentDim    { 0x5500d4ff };
    const juce::Colour warning      { 0xffffb020 };
    const juce::Colour danger       { 0xffff4d4d };
    const juce::Colour good         { 0xff3ddc84 };
}

/**
    The plug-in's visual identity.

    Knobs are drawn as an arc rather than a pointer on a disc: at the sizes
    this window uses, an arc reads from across a room and a pointer does not.
    Bipolar parameters fill from the centre out, so a reader can tell a cut
    from a boost without reading the number.
*/
class KaliqueLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    KaliqueLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider&) override;

    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;

    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawAsHighlighted,
                               bool shouldDrawAsDown) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawAsHighlighted, bool shouldDrawAsDown) override;

    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;

    juce::Font getLabelFont (juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;

    /** True if the slider's range straddles zero, so it should fill from the centre. */
    static bool isBipolar (const juce::Slider&);
};
} // namespace KVL
