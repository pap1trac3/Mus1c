#include "Theme.h"
#include "BinaryData.h"

namespace KVL
{
Theme Theme::lightMinimalLiquid()
{
    Theme theme;
    theme.isDark = false;

    theme.background  = juce::Colour (0xfff4f4f6);
    theme.blobWarm    = juce::Colours::white;
    theme.blobCyan    = juce::Colour (0xff9fe8ff);
    theme.blobViolet  = juce::Colour (0xffc3b8ff);
    theme.blobOpacity = 0.15f;

    theme.card        = juce::Colours::white;
    theme.cardBorder  = juce::Colour (0xffe5e5ea);
    theme.cardShadow  = juce::Colours::black.withAlpha (0.07f);
    theme.cardRadius  = 20.0f;

    theme.text        = juce::Colour (0xff111111);
    theme.textMuted   = juce::Colour (0xff666666);
    theme.textFaint   = juce::Colour (0xffa0a0a8);

    theme.accent      = juce::Colour (0xff6c5cff);
    theme.reverb      = juce::Colour (0xff00c2ff);
    theme.delay       = juce::Colour (0xffff2e88);
    theme.chorus      = juce::Colour (0xff7ac200);
    theme.doubling    = theme.accent;

    // The chrome ramp: white to pale cyan to pale violet and back to white.
    // Keeping the two ends the same is what makes it read as metal rather
    // than as a two-colour gradient.
    //
    // Deeper than the cards around it on purpose. The first pass used stops
    // only a shade off white, and the liquid inside then had nothing to
    // read against - the orb came out as a pale smear with a white swirl in
    // it rather than as chrome.
    theme.orbHighlight = juce::Colours::white;
    theme.orbCyan      = juce::Colour (0xffb4e6ff);
    theme.orbViolet    = juce::Colour (0xffc2b6ff);
    theme.orbShade     = juce::Colour (0xff9c9cb4);

    theme.grid        = juce::Colour (0xffe2e2e8);

    return theme;
}

Theme Theme::darkLiquid()
{
    Theme theme;
    theme.isDark = true;

    theme.background  = juce::Colour (0xff0e0e12);
    theme.blobWarm    = juce::Colour (0xff3a3a52);
    theme.blobCyan    = juce::Colour (0xff0e5f7a);
    theme.blobViolet  = juce::Colour (0xff3d2f8c);
    theme.blobOpacity = 0.22f;

    theme.card        = juce::Colour (0xff17171d);
    theme.cardBorder  = juce::Colour (0xff26262f);
    theme.cardShadow  = juce::Colours::black.withAlpha (0.45f);
    theme.cardRadius  = 20.0f;

    theme.text        = juce::Colour (0xfff2f2f5);
    theme.textMuted   = juce::Colour (0xff8c8c99);
    theme.textFaint   = juce::Colour (0xff5a5a66);

    // The accents are lifted a little: the same violet that reads as
    // confident on white reads as muddy on near-black.
    theme.accent      = juce::Colour (0xff8a7dff);
    theme.reverb      = juce::Colour (0xff2fd2ff);
    theme.delay       = juce::Colour (0xffff5ba3);
    theme.chorus      = juce::Colour (0xff9ae02a);
    theme.doubling    = theme.accent;

    theme.orbHighlight = juce::Colour (0xffe9e9f2);
    theme.orbCyan      = juce::Colour (0xff4a7f96);
    theme.orbViolet    = juce::Colour (0xff5b4f9e);
    theme.orbShade     = juce::Colour (0xff1b1b24);

    theme.grid        = juce::Colour (0xff2b2b35);

    return theme;
}

juce::Colour Theme::effectColour (int index) const
{
    switch (index)
    {
        case 0:  return reverb;
        case 1:  return delay;
        case 2:  return chorus;
        default: return doubling;
    }
}

// ---------------------------------------------------------------------------
namespace
{
    /**
        One Typeface per face, created on first use.

        Typeface::createSystemTypefaceFor parses the whole font, so doing it
        per repaint would cost more than everything else on the screen put
        together.
    */
    juce::Typeface::Ptr typefaceFor (const char* data, int size)
    {
        return juce::Typeface::createSystemTypefaceFor (data, (size_t) size);
    }

    juce::Typeface::Ptr displayTypeface()
    {
        static juce::Typeface::Ptr face = typefaceFor (BinaryData::SpaceGroteskBold_otf,
                                                       BinaryData::SpaceGroteskBold_otfSize);
        return face;
    }

    juce::Typeface::Ptr bodyTypeface()
    {
        static juce::Typeface::Ptr face = typefaceFor (BinaryData::InterRegular_otf,
                                                       BinaryData::InterRegular_otfSize);
        return face;
    }
}

juce::Font Fonts::display (float height)
{
    juce::Font font { displayTypeface() };
    font.setHeight (height);
    return font;
}

juce::Font Fonts::body (float height, bool bold)
{
    juce::Font font { bodyTypeface() };
    font.setHeight (height);

    // Inter ships here as a single static weight, so bold is synthesised.
    // Embedding a second 600 KB face to avoid that is not a trade worth
    // making for a few labels.
    return bold ? font.boldened() : font;
}

juce::Font Fonts::mono (float height)
{
    return juce::Font (juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain);
}

// ---------------------------------------------------------------------------
LiquidLookAndFeel::LiquidLookAndFeel (const Theme& t) : theme (&t)
{
    setTheme (t);
}

void LiquidLookAndFeel::setTheme (const Theme& t)
{
    theme = &t;

    setColour (juce::PopupMenu::backgroundColourId, t.card);
    setColour (juce::PopupMenu::textColourId, t.text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, t.accent.withAlpha (0.18f));
    setColour (juce::PopupMenu::highlightedTextColourId, t.text);
    setColour (juce::PopupMenu::headerTextColourId, t.textMuted);
    setColour (juce::TooltipWindow::backgroundColourId, t.card);
    setColour (juce::TooltipWindow::textColourId, t.text);
    setColour (juce::TooltipWindow::outlineColourId, t.cardBorder);
    setColour (juce::CaretComponent::caretColourId, t.accent);
    setColour (juce::ComboBox::backgroundColourId, t.card);
    setColour (juce::ComboBox::textColourId, t.text);
    setColour (juce::ComboBox::outlineColourId, t.cardBorder);
    setColour (juce::ComboBox::arrowColourId, t.accent);
    setColour (juce::ComboBox::buttonColourId, t.card);
}

void LiquidLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                              const juce::Colour&, bool highlighted, bool down)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto radius = bounds.getHeight() * 0.5f;

    // A toggle that is on fills with the accent. Without this a latched
    // button looked exactly like an unlatched one, which for something
    // that changes the plug-in's latency is not a detail.
    auto fill = button.getToggleState() ? theme->accent : theme->card;

    if (down)
        fill = fill.interpolatedWith (theme->accent, 0.35f).withMultipliedBrightness (0.95f);
    else if (highlighted)
        fill = fill.interpolatedWith (theme->accent, 0.12f);

    g.setColour (theme->cardShadow);
    g.fillRoundedRectangle (bounds.translated (0.0f, 1.0f), radius);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, radius);

    g.setColour (button.getToggleState() || down || highlighted ? theme->accent
                                                                : theme->cardBorder);
    g.drawRoundedRectangle (bounds, radius,
                            button.getToggleState() || down || highlighted ? 1.5f : 1.0f);
}

void LiquidLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                        bool, bool down)
{
    g.setColour (button.getToggleState() ? theme->card
                                         : (down ? theme->accent : theme->text));
    g.setFont (Fonts::body (12.0f, true));
    g.drawText (button.getButtonText(), button.getLocalBounds(),
                juce::Justification::centred, false);
}

void LiquidLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                      int, int, int, int, juce::ComboBox& box)
{
    // Not const: removeFromRight mutates the rectangle it is called on.
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    const auto radius = juce::jmin (8.0f, bounds.getHeight() * 0.4f);

    g.setColour (theme->card);
    g.fillRoundedRectangle (bounds, radius);

    g.setColour (box.hasKeyboardFocus (false) ? theme->accent : theme->cardBorder);
    g.drawRoundedRectangle (bounds, radius, 1.0f);

    const auto arrowArea = bounds.removeFromRight (juce::jmin (20.0f, bounds.getWidth() * 0.3f));

    juce::Path arrow;
    arrow.startNewSubPath (arrowArea.getCentreX() - 4.0f, arrowArea.getCentreY() - 2.0f);
    arrow.lineTo (arrowArea.getCentreX(), arrowArea.getCentreY() + 3.0f);
    arrow.lineTo (arrowArea.getCentreX() + 4.0f, arrowArea.getCentreY() - 2.0f);

    g.setColour (theme->accent);
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}

void LiquidLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, theme->text);
}

juce::Font LiquidLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return Fonts::body (11.5f);
}

void LiquidLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);

    g.setColour (theme->card);
    g.fillRoundedRectangle (bounds, 10.0f);
    g.setColour (theme->cardBorder);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 10.0f, 1.0f);
}

juce::Font LiquidLookAndFeel::getPopupMenuFont()
{
    return Fonts::body (13.0f);
}

juce::Font LiquidLookAndFeel::getLabelFont (juce::Label& label)
{
    return label.getFont();
}
} // namespace KVL
