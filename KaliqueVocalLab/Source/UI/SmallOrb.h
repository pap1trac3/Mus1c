#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

namespace KVL
{
/**
    One of the four effect orbs that ring the main one.

    The value is the size: a bigger orb is more effect. That is the whole
    idea, and it is why these are orbs and not sliders - four sizes can be
    compared at a glance in a way four slider positions cannot.

    Drag up to grow, down to shrink. Tap to bypass, which drops the orb to
    nothing and remembers where it was so tapping again brings it back.
*/
class SmallOrb final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    SmallOrb (juce::AudioProcessorValueTreeState&, const juce::String& parameterId,
              juce::String label, juce::Colour accent, const Theme&);

    /** Called from the editor's frame timer. */
    void advance (float secondsElapsed, bool reduceMotion);

    void setTheme (const Theme& t) { theme = &t; repaint(); }
    void setAccent (juce::Colour c) { accent = c; repaint(); }

    void paint (juce::Graphics&) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    juce::RangedAudioParameter* parameter() const;
    float currentValue() const;

    juce::AudioProcessorValueTreeState& state;
    juce::String parameterId;
    juce::String label;
    juce::Colour accent;
    const Theme* theme;

    float displayed = 0.0f;        // eased towards the parameter
    float wobblePhase = 0.0f;
    bool motionEnabled = true;
    bool hovered = false;

    float dragStart = 0.0f;
    bool dragMoved = false;
    float restoreValue = 30.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmallOrb)
};
} // namespace KVL
