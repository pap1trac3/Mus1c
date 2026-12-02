#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

namespace KVL
{
/**
    A thin slider with its name on the left and its value on the right.

    This is what the Details drawer is made of, and it is deliberately the
    plainest thing in the interface: the drawer exists so that the power is
    there when it is needed, not so that it competes with the orb.
*/
class MinimalSlider final : public juce::Component
{
public:
    MinimalSlider (juce::AudioProcessorValueTreeState&, const juce::String& parameterId,
                   juce::String label, const juce::String& tooltip, const Theme&);

    /** Clears the slider's look and feel before this object's own is gone. */
    ~MinimalSlider() override;

    void setTheme (const Theme& t);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** Draws the track; the slider itself handles the dragging. */
    class Look final : public juce::LookAndFeel_V4
    {
    public:
        explicit Look (const Theme& t) : theme (&t) {}

        void setTheme (const Theme& t) { theme = &t; }

        void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height,
                               float sliderPos, float minSliderPos, float maxSliderPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;

    private:
        const Theme* theme;
    };

    juce::Slider slider;
    juce::String name;
    const Theme* theme;
    Look look;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MinimalSlider)
};
} // namespace KVL
