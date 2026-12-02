#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace KVL
{
/**
    A labelled rotary knob bound to one parameter.

    The name sits above and the value below, both drawn by the component, so
    callers position one rectangle instead of three and every knob in the
    plug-in lines up by construction.
*/
class ParameterKnob final : public juce::Component
{
public:
    ParameterKnob (juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId,
                   const juce::String& displayName,
                   const juce::String& tooltip);

    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider& getSlider() noexcept { return slider; }

private:
    juce::Slider slider;
    juce::String name;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ParameterKnob)
};

/** A titled panel: the only thing that draws a box in this interface. */
class SectionPanel final : public juce::Component
{
public:
    explicit SectionPanel (juce::String title);

    void paint (juce::Graphics&) override;

    /** The area inside the border and below the title, for child layout. */
    juce::Rectangle<int> getContentBounds() const;

private:
    juce::String heading;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SectionPanel)
};

/**
    Read-out of what the pitch corrector is actually hearing.

    This exists because a pitch corrector is otherwise unfalsifiable from the
    outside: with a note name, a target and a cents offset on screen, Kalique
    can see whether it is tracking the voice or guessing.
*/
class PitchReadout final : public juce::Component
{
public:
    // Explicit: declaring the deleted copy constructor below suppresses the
    // implicit default one.
    PitchReadout() = default;

    void setValues (float detectedHz, float targetHz, float cents, bool voiced);
    void paint (juce::Graphics&) override;

private:
    float detected = 0.0f, target = 0.0f, centsOffset = 0.0f;
    bool isVoiced = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchReadout)
};
} // namespace KVL
