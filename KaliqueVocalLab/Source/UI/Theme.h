#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace KVL
{
/**
    Every colour and typeface the Minimal Liquid interface uses.

    Two palettes, one layout. Light Minimal Liquid is the default and is the
    design proper: a near-white ground, white cards, black text, and colour
    spent only on the four effect orbs. Dark Liquid is the same geometry with
    the ground inverted, for anyone working in a dark session.

    Components take a `const Theme&` and read from it. Nothing anywhere else
    names a colour, so switching palettes cannot leave one control behind.
*/
struct Theme
{
    bool isDark = false;

    juce::Colour background;
    juce::Colour blobWarm, blobCyan, blobViolet;   // the drifting pearl blobs
    float blobOpacity = 0.15f;

    juce::Colour card, cardBorder, cardShadow;
    float cardRadius = 20.0f;

    juce::Colour text, textMuted, textFaint;

    juce::Colour accent;                            // violet, the primary
    juce::Colour reverb, delay, chorus, doubling;

    juce::Colour orbHighlight, orbCyan, orbViolet, orbShade;
    juce::Colour grid;

    static Theme lightMinimalLiquid();
    static Theme darkLiquid();

    /** The colour an effect orb uses, by its index in the small-orb row. */
    juce::Colour effectColour (int index) const;
};

/**
    The embedded typefaces.

    Both are compiled into the binary rather than looked up by name: a
    plug-in cannot rely on a font being installed on someone else's machine,
    and a silent fallback to the system sans would quietly undo the design.
    Space Grotesk and Inter are both SIL OFL 1.1; the licences ship in
    Assets/ beside them.
*/
struct Fonts
{
    /** Space Grotesk Bold: preset names and anything else that shouts. */
    static juce::Font display (float height);

    /** Inter: everything that is read rather than glanced at. */
    static juce::Font body (float height, bool bold = false);

    /** Tabular figures for values that sit in a column. */
    static juce::Font mono (float height);
};

/**
    Buttons, menus and text fields in a Theme's colours.

    JUCE's stock look and feel is dark, so without this the Settings and
    Details buttons stayed near-black pills on the light ground - the one
    thing in the layout that did not belong to it.
*/
class LiquidLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    explicit LiquidLookAndFeel (const Theme&);

    void setTheme (const Theme&);

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    juce::Font getPopupMenuFont() override;
    juce::Font getLabelFont (juce::Label&) override;

private:
    const Theme* theme;
};
} // namespace KVL
