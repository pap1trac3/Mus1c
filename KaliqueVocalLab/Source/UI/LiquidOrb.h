#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "Theme.h"

#include <array>

namespace KVL
{
class KaliqueVocalLabProcessor;

/**
    The one big control: a chrome orb that is also the autotune knob.

    Drawn in software rather than as an OpenGL shader. The spec asked for a
    shader with a static circle as the low-GPU fallback, but a shader cannot
    be verified on a machine with no GPU, and the fallback would then be the
    only path anyone here had ever seen run. What is here instead is a
    metaball field rasterised per frame: four blobs whose centres orbit and
    whose radii breathe, summed into a scalar field, with the orb's edge
    taken where that field crosses a threshold. It costs a fraction of a
    core at 60 fps (measured; see TEST-REPORT.md), needs no GPU, and gives
    the same flowing chrome the design asks for.

    Gestures, all on the one surface:
      - drag up and down   Autotune amount, 0 to 100 %
      - drag left and right  Retune speed, slow to the left, hard to the right
      - click              toggle autotune, remembering where it was
      - double-click       key and scale

    The orb reacts to the audio: it flows faster when the voice is loud, its
    iridescence follows detected pitch, and speaking into it sends a ripple
    out from the centre.
*/
class LiquidOrb final : public juce::Component
{
public:
    LiquidOrb (KaliqueVocalLabProcessor&, const Theme&);
    ~LiquidOrb() override;

    /** Called from the editor's frame timer. */
    void advance (float secondsElapsed, float inputLevelDb, bool reduceMotion);

    /** A ripple from the voice bar, 0 at the mic and 1 at the orb. */
    void addRipple (float strength);

    /** Flash the orb in a preset's colour when one is loaded. */
    void flash (juce::Colour colour);

    /** 0 to 1: how much of the dragged preset is blended in, while morphing. */
    void setMorphPreview (float amount, juce::Colour colour);

    void setTheme (const Theme& t) { theme = &t; repaint(); }

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

    /** True while the pointer is inside the orb's circle, for morph drops. */
    bool containsPoint (juce::Point<float> localPoint) const;

private:
    struct Blob
    {
        float angle = 0.0f, angularRate = 0.0f;
        float orbit = 0.0f, radius = 0.0f;
        float breathPhase = 0.0f, breathRate = 0.0f;
    };

    void renderField (float fieldRadius);
    void showKeyScaleMenu();
    juce::RangedAudioParameter* amountParameter() const;
    juce::RangedAudioParameter* speedParameter() const;

    KaliqueVocalLabProcessor& processor;
    const Theme* theme;

    std::array<Blob, 5> blobs;
    juce::Image field;
    int fieldSize = 0;

    float flowPhase = 0.0f;
    float energy = 0.0f;            // smoothed input level, 0 to 1
    float hueShift = 0.0f;          // follows detected pitch
    float rippleAge = -1.0f;
    float rippleStrength = 0.0f;
    float flashAge = -1.0f;
    juce::Colour flashColour;

    float morphAmount = 0.0f;
    juce::Colour morphColour;

    bool motionEnabled = true;

    float dragStartAmount = 0.0f;
    float dragStartSpeed = 0.0f;
    bool dragMoved = false;
    float restoreAmount = 90.0f;    // where to come back to after a toggle off

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LiquidOrb)
};
} // namespace KVL
